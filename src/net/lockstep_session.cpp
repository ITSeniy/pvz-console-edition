#include "net/lockstep_session.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace pvz::net {

namespace {

uint64_t NowMicros(std::chrono::steady_clock::time_point origin,
                   std::chrono::steady_clock::time_point now) {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(now - origin).count());
}

std::string Hex64(uint64_t v) {
  std::ostringstream oss;
  oss << std::hex << std::setfill('0') << std::setw(16) << v;
  return oss.str();
}

}  // namespace

LockstepSession::~LockstepSession() {
  if (state_ == SessionState::Playing || state_ == SessionState::Desynced ||
      state_ == SessionState::Handshake) {
    Shutdown(0);
  }
}

void LockstepSession::Log(int level, std::string_view msg) const {
  if (log_cb_) log_cb_(level, msg);
}

bool LockstepSession::Start(const SessionConfig& config, std::string* error) {
  if (config.role == NetRole::None) {
    if (error) *error = "NetRole::None cannot start a session";
    return false;
  }
  config_ = config;
  config_.input_delay = std::clamp<uint8_t>(config_.input_delay, 1u, 16u);
  config_.redundancy_window = std::clamp<size_t>(config_.redundancy_window, 1u, kMaxRedundancyWindow);

  local_buf_.Clear();
  remote_buf_.Clear();
  local_hashes_.clear();
  remote_hashes_.clear();
  current_inputs_ = {};
  stats_ = {};
  current_tick_ = 0;
  highest_remote_tick_ = 0;
  has_remote_tick_ = false;
  last_sent_newest_tick_ = 0;
  has_sent_tick_ = false;
  unlock_mismatch_ = false;
  unlock_snapshot_sent_ = false;
  has_host_unlock_snapshot_ = false;
  has_profile_snapshot_to_resend_ = false;
  host_profile_chunks_mask_ = 0;
  for (auto& c : host_profile_chunks_) c.clear();
  ping_seq_ = 0;
  rtt_us_sum_ = 0.0;

  session_seed_ = config_.session_seed;
  clock_epoch_ = config_.clock_epoch;
  input_delay_ = config_.input_delay;
  hash_interval_ = config_.hash_interval;
  cursor_mode_ = config_.cursor_mode;

  const uint16_t bind_port =
      (config_.role == NetRole::Host) ? config_.host_port : config_.local_bind_port;
  if (!socket_.Bind(bind_port, error)) {
    state_ = SessionState::Disconnected;
    return false;
  }

  local_slot_ = (config_.role == NetRole::Host) ? 0u : 1u;
  remote_slot_ = (config_.role == NetRole::Host) ? 1u : 0u;
  peer_ = (config_.role == NetRole::Client) ? config_.remote_endpoint : Endpoint{};
  // A relayed client talks to the relay; the host learns the same address from
  // the first forwarded HELLO.
  if (RelayEnabled() && config_.role == NetRole::Client && !peer_.IsValid()) {
    peer_ = config_.relay_endpoint;
  }

  start_time_ = Clock::now();
  last_recv_time_ = start_time_;
  last_hello_time_ = start_time_ - std::chrono::seconds(1);
  last_relay_reg_time_ = start_time_ - std::chrono::seconds(1);
  last_ping_time_ = start_time_;
  state_ = SessionState::Handshake;

  if (config_.role == NetRole::Host) {
    Log(0, "PvZ net host listening on UDP port " + std::to_string(socket_.LocalPort()));
    if (RelayEnabled()) {
      // Register host endpoint with the UDP relay immediately.
      const std::array<uint8_t, 4> reg_payload{'R', 'E', 'G', 0};
      socket_.SendTo(config_.relay_endpoint, WrapRelayFrame(config_.relay_token, reg_payload));
      last_relay_reg_time_ = start_time_;
    }
  } else {
    Log(0, "PvZ net client connecting to " + FormatEndpoint(peer_) + " from UDP port " +
               std::to_string(socket_.LocalPort()));
    SendHello();
    last_hello_time_ = start_time_;
  }
  return true;
}

void LockstepSession::PreseedNeutralDelayTicks() {
  for (uint32_t t = 0; t < input_delay_; ++t) {
    NetTickInput neutral{};
    neutral.tick = t;
    neutral.flags = cursor_mode_ ? NetTickInput::kFlagPcCursorMode : 0u;
    local_buf_.Put(t, neutral);
    remote_buf_.Put(t, neutral);
  }
}

bool LockstepSession::SendPacket(std::span<const uint8_t> data, bool is_tick_input) {
  if (!peer_.IsValid() || !socket_.IsOpen()) return false;
  if (is_tick_input && drop_next_tick_packets_ > 0) {
    --drop_next_tick_packets_;
    return true;
  }
  if (RelayEnabled()) {
    if (config_.relay_token.size() > 255u) return false;
    const auto frame = WrapRelayFrame(config_.relay_token, data);
    if (!socket_.SendTo(config_.relay_endpoint, frame)) return false;
  } else if (!socket_.SendTo(peer_, data)) {
    return false;
  }
  ++stats_.packets_sent;
  stats_.bytes_sent += data.size();
  return true;
}

void LockstepSession::SendHello() {
  PktHello hello{};
  hello.proto_ver = kNetProtocolVersion;
  hello.xex_sha256 = config_.xex_sha256;
  hello.client_nonce = client_nonce_;
  hello.unlock_flags = config_.unlock_flags;
  const auto bytes = SerializeHello(hello);
  SendPacket(bytes);
}

void LockstepSession::SendWelcome(const Endpoint& to, uint8_t accepted) {
  PktWelcome welcome{};
  welcome.proto_ver = kNetProtocolVersion;
  welcome.xex_sha256 = config_.xex_sha256;
  welcome.session_seed = session_seed_;
  welcome.clock_epoch = clock_epoch_;
  welcome.input_delay = input_delay_;
  welcome.hash_interval = hash_interval_;
  welcome.cursor_mode = cursor_mode_;
  welcome.unlock_flags = config_.unlock_flags;
  welcome.accepted = accepted;
  const auto bytes = SerializeWelcome(welcome);
  // Relayed sessions must wrap even these low-level replies so the peer can
  // unwrap them; `to` is the relay when relay mode is on.
  const bool sent = RelayEnabled()
                        ? socket_.SendTo(config_.relay_endpoint,
                                         WrapRelayFrame(config_.relay_token, bytes))
                        : socket_.SendTo(to, bytes);
  if (sent) {
    ++stats_.packets_sent;
    stats_.bytes_sent += bytes.size();
  }
}

void LockstepSession::SendTickWindow(uint32_t newest_tick) {
  const uint32_t window = static_cast<uint32_t>(config_.redundancy_window);
  const uint32_t base_tick = (newest_tick + 1u >= window) ? (newest_tick + 1u - window) : 0u;

  PktTickInput pkt{};
  pkt.player_slot = local_slot_;
  pkt.ack_tick = has_remote_tick_ ? highest_remote_tick_ : 0u;

  uint32_t actual_base = base_tick;
  bool found_first = false;
  for (uint32_t t = base_tick; t <= newest_tick; ++t) {
    const auto* item = local_buf_.Get(t);
    if (!item) continue;
    if (!found_first) {
      actual_base = t;
      found_first = true;
    }
    pkt.inputs.push_back(*item);
  }
  if (!found_first) return;
  pkt.base_tick = actual_base;

  const auto bytes = SerializeTickInput(pkt);
  SendPacket(bytes, /*is_tick_input=*/true);
  last_sent_newest_tick_ = newest_tick;
  has_sent_tick_ = true;
}

void LockstepSession::MaybeSendPing(Clock::time_point now) {
  if (state_ != SessionState::Playing && state_ != SessionState::Desynced) return;
  if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_ping_time_).count() < 500) {
    return;
  }
  last_ping_time_ = now;
  PktPing ping{};
  ping.seq = ++ping_seq_;
  ping.timestamp_us = NowMicros(start_time_, now);
  const auto bytes = SerializePing(ping);
  SendPacket(bytes);
}

void LockstepSession::PollOnce(int poll_timeout_ms) {
  if (!socket_.IsOpen()) return;
  if (poll_timeout_ms > 0) {
    socket_.PollReadable(poll_timeout_ms);
  }
  DrainIncoming();

  const auto now = Clock::now();
  if (state_ == SessionState::Handshake && config_.role == NetRole::Client) {
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_hello_time_).count() >=
        50) {
      SendHello();
      last_hello_time_ = now;
    }
  } else if (state_ == SessionState::Handshake && config_.role == NetRole::Host && RelayEnabled()) {
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_relay_reg_time_).count() >=
        100) {
      const std::array<uint8_t, 4> reg_payload{'R', 'E', 'G', 0};
      socket_.SendTo(config_.relay_endpoint, WrapRelayFrame(config_.relay_token, reg_payload));
      last_relay_reg_time_ = now;
    }
  }
  MaybeSendPing(now);
}

bool LockstepSession::SendHostUnlockSnapshot(const PktHostUnlockSnapshot& snapshot) {
  if (config_.role != NetRole::Host || !peer_.IsValid() || !socket_.IsOpen()) return false;
  host_unlock_snapshot_ = snapshot;
  has_profile_snapshot_to_resend_ = true;
  bool ok = true;
  if (snapshot.has_profile_blocks && snapshot.chunk_data.size() > PktHostUnlockSnapshot::kMaxChunkBytes) {
    const size_t total = snapshot.chunk_data.size();
    const uint8_t count = static_cast<uint8_t>(
        (total + PktHostUnlockSnapshot::kMaxChunkBytes - 1u) / PktHostUnlockSnapshot::kMaxChunkBytes);
    for (uint8_t i = 0; i < count; ++i) {
      PktHostUnlockSnapshot part = snapshot;
      part.chunk_index = i;
      part.chunk_count = count;
      const size_t off = i * PktHostUnlockSnapshot::kMaxChunkBytes;
      const size_t len = std::min(PktHostUnlockSnapshot::kMaxChunkBytes, total - off);
      part.chunk_data.assign(snapshot.chunk_data.begin() + off,
                             snapshot.chunk_data.begin() + off + len);
      const auto bytes = SerializeHostUnlockSnapshot(part);
      ok = SendPacket(bytes) && ok;
      SendPacket(bytes);
    }
  } else {
    const auto bytes = SerializeHostUnlockSnapshot(snapshot);
    ok = SendPacket(bytes);
    SendPacket(bytes);
  }
  if (ok) {
    unlock_snapshot_sent_ = true;
    Log(0, "PvZ net host unlock snapshot sent (" + std::to_string(snapshot.chunk_data.size()) +
               " profile bytes, profile_blocks=" + std::to_string(snapshot.has_profile_blocks) + ")");
  }
  return ok;
}

bool LockstepSession::WaitForHostUnlockSnapshot(uint32_t timeout_ms,
                                                const std::atomic<bool>* stop_flag) {
  if (config_.role != NetRole::Client) return true;
  const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
  while (!has_host_unlock_snapshot_) {
    if (stop_flag && stop_flag->load(std::memory_order_relaxed)) return false;
    if (state_ == SessionState::Disconnected) return false;
    PollOnce(10);
    if (has_host_unlock_snapshot_) return true;
    if (Clock::now() >= deadline) {
      Log(1, "PvZ net timed out waiting for host unlock snapshot after " +
                 std::to_string(timeout_ms) + " ms");
      return false;
    }
  }
  return true;
}

bool LockstepSession::WaitForHandshake(uint32_t timeout_ms, const std::atomic<bool>* stop_flag) {
  const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
  while (state_ == SessionState::Handshake) {
    if (stop_flag && stop_flag->load(std::memory_order_relaxed)) {
      state_ = SessionState::Disconnected;
      return false;
    }
    PollOnce(10);
    if (state_ == SessionState::Playing) return true;
    if (state_ == SessionState::Disconnected) return false;
    if (Clock::now() >= deadline) {
      Log(2, "PvZ net handshake timed out after " + std::to_string(timeout_ms) + " ms");
      state_ = SessionState::Disconnected;
      return false;
    }
  }
  return state_ == SessionState::Playing;
}

bool LockstepSession::BeginTick(uint32_t tick, const NetGamepadState& local_pad,
                                std::vector<NetMouseEvent> local_mouse, uint8_t flags,
                                const std::atomic<bool>* stop_flag) {
  if (state_ != SessionState::Playing && state_ != SessionState::Desynced) {
    return false;
  }

  const uint32_t target_tick = tick + input_delay_;
  NetTickInput entry{};
  entry.tick = target_tick;
  entry.gamepad = local_pad;
  entry.flags = flags;
  if (!local_mouse.empty()) {
    if (local_mouse.size() > kMaxMouseEventsPerTick) {
      local_mouse.resize(kMaxMouseEventsPerTick);
    }
    entry.mouse_events = std::move(local_mouse);
  }
  local_buf_.Put(target_tick, std::move(entry));
  SendTickWindow(target_tick);

  // Drain any packets already queued.
  DrainIncoming();

  auto last_resend = Clock::now();
  bool stalled = false;
  while (!remote_buf_.Has(tick)) {
    if (stop_flag && stop_flag->load(std::memory_order_relaxed)) {
      return false;
    }
    if (state_ == SessionState::Disconnected) return false;

    if (!stalled) {
      stalled = true;
      ++stats_.wait_stalls;
    }

    socket_.PollReadable(2);
    DrainIncoming();
    if (remote_buf_.Has(tick)) break;
    if (state_ == SessionState::Disconnected) return false;

    const auto now = Clock::now();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_resend).count() >= 20) {
      SendTickWindow(target_tick);
      ++stats_.resends;
      last_resend = now;
    }
    MaybeSendPing(now);

    const uint32_t effective_timeout_ms =
        (!has_remote_tick_ && config_.initial_tick_timeout_ms > 0u)
            ? config_.initial_tick_timeout_ms
            : config_.disconnect_timeout_ms;
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_recv_time_).count() >=
        static_cast<int64_t>(effective_timeout_ms)) {
      Log(1, "PvZ net peer timed out after " + std::to_string(effective_timeout_ms) +
                 " ms at tick " + std::to_string(tick) + "; transitioning to Disconnected");
      state_ = SessionState::Disconnected;
      return false;
    }
  }

  const auto* local_entry = local_buf_.Get(tick);
  const auto* remote_entry = remote_buf_.Get(tick);
  if (!local_entry || !remote_entry) {
    Log(2, "PvZ net missing buffered input at tick " + std::to_string(tick));
    state_ = SessionState::Disconnected;
    return false;
  }

  current_tick_ = tick;
  current_inputs_[local_slot_] = *local_entry;
  current_inputs_[remote_slot_] = *remote_entry;
  return true;
}

void LockstepSession::EndTick(uint32_t tick, uint64_t state_hash) {
  ++stats_.ticks_completed;
  if (state_ != SessionState::Playing && state_ != SessionState::Desynced) return;

  if (hash_interval_ > 0 && (tick % hash_interval_) == 0) {
    local_hashes_[tick] = state_hash;
    PktStateHash pkt{};
    pkt.tick = tick;
    pkt.state_hash = state_hash;
    const auto bytes = SerializeStateHash(pkt);
    SendPacket(bytes);
    CompareHashIfReady(tick);

    // Keep hash maps bounded.
    if (tick > 256u) {
      const uint32_t cutoff = tick - 256u;
      std::erase_if(local_hashes_, [cutoff](const auto& kv) { return kv.first < cutoff; });
      std::erase_if(remote_hashes_, [cutoff](const auto& kv) { return kv.first < cutoff; });
    }
  }

  MaybeSendPing(Clock::now());
  DrainIncoming();
}

void LockstepSession::Shutdown(uint8_t bye_reason) {
  if (socket_.IsOpen() && peer_.IsValid() &&
      (state_ == SessionState::Playing || state_ == SessionState::Desynced)) {
    const auto bytes = SerializeBye(PktBye{bye_reason});
    for (int i = 0; i < 2; ++i) {
      SendPacket(bytes);
    }
  }
  socket_.Close();
  state_ = SessionState::Disconnected;
}

void LockstepSession::DrainIncoming() {
  std::array<uint8_t, kMaxUdpPacketBytes> buffer{};
  for (int i = 0; i < 128; ++i) {
    Endpoint from{};
    const int n = socket_.RecvFrom(buffer, &from);
    if (n <= 0) break;
    ++stats_.packets_received;
    stats_.bytes_received += static_cast<uint64_t>(n);
    auto payload = std::span<const uint8_t>(buffer.data(), static_cast<size_t>(n));
    if (RelayEnabled()) {
      // Only the relay may speak to us in relay mode; unwrap its frame so the
      // rest of the state machine keeps seeing plain game packets.
      if (from != config_.relay_endpoint) continue;
      payload = UnwrapRelayFrame(payload, config_.relay_token);
      if (payload.empty()) continue;
    }
    HandlePacket(payload, from);
  }
}

void LockstepSession::HandlePacket(std::span<const uint8_t> data, const Endpoint& from) {
  PacketType type{};
  if (!DeserializeHeader(data, &type)) return;

  const auto now = Clock::now();
  switch (type) {
    case PacketType::Hello: {
      if (config_.role != NetRole::Host) return;
      PktHello hello{};
      if (!DeserializeHello(data, &hello)) return;
      const bool version_ok = (hello.proto_ver == kNetProtocolVersion);
      const bool xex_ok = (hello.xex_sha256 == config_.xex_sha256);
      if (!version_ok || !xex_ok) {
        Log(2, "PvZ net host rejected client from " + FormatEndpoint(from) +
                   (version_ok ? " (xex_sha256 mismatch)" : " (protocol version mismatch)"));
        SendWelcome(from, 0);
        return;
      }
      if (state_ == SessionState::Handshake) {
        peer_ = from;
        last_recv_time_ = now;
        if (hello.unlock_flags != config_.unlock_flags) {
          unlock_mismatch_ = true;
          Log(1, "PvZ net warning: unlock_flags mismatch (host=" +
                     std::to_string(config_.unlock_flags) +
                     " client=" + std::to_string(hello.unlock_flags) + ")");
        }
        PreseedNeutralDelayTicks();
        state_ = SessionState::Playing;
        Log(0, "PvZ net host accepted client " + FormatEndpoint(from) + " seed=" +
                   std::to_string(session_seed_) + " epoch=" + std::to_string(clock_epoch_) +
                   " delay=" + std::to_string(input_delay_) +
                   " hash_interval=" + std::to_string(hash_interval_));
        // T38: push the host's unlock snapshot immediately only if pre-populated.
        if (!unlock_snapshot_sent_ && config_.unlock_snapshot.has_profile_blocks) {
          SendHostUnlockSnapshot(config_.unlock_snapshot);
        }
      }
      if (from == peer_) {
        last_recv_time_ = now;
        SendWelcome(from, 1);
      }
      break;
    }

    case PacketType::Welcome: {
      if (config_.role != NetRole::Client) return;
      if (from != peer_) return;
      PktWelcome welcome{};
      if (!DeserializeWelcome(data, &welcome)) return;
      last_recv_time_ = now;
      if (!welcome.accepted || welcome.proto_ver != kNetProtocolVersion ||
          welcome.xex_sha256 != config_.xex_sha256) {
        Log(2, "PvZ net client rejected by host " + FormatEndpoint(from));
        state_ = SessionState::Disconnected;
        return;
      }
      if (state_ == SessionState::Handshake) {
        session_seed_ = welcome.session_seed;
        clock_epoch_ = welcome.clock_epoch;
        input_delay_ = std::clamp<uint8_t>(welcome.input_delay, 1u, 16u);
        hash_interval_ = welcome.hash_interval;
        cursor_mode_ = welcome.cursor_mode;
        if (welcome.unlock_flags != config_.unlock_flags) {
          unlock_mismatch_ = true;
          Log(1, "PvZ net warning: unlock_flags mismatch (local=" +
                     std::to_string(config_.unlock_flags) +
                     " host=" + std::to_string(welcome.unlock_flags) + ")");
        }
        PreseedNeutralDelayTicks();
        state_ = SessionState::Playing;
        Log(0, "PvZ net client connected to " + FormatEndpoint(from) + " seed=" +
                   std::to_string(session_seed_) + " epoch=" + std::to_string(clock_epoch_) +
                   " delay=" + std::to_string(input_delay_) +
                   " hash_interval=" + std::to_string(hash_interval_));
      }
      break;
    }

    case PacketType::HostUnlockSnapshot: {
      if (config_.role != NetRole::Client) return;
      if (from != peer_) return;
      PktHostUnlockSnapshot snapshot{};
      if (!DeserializeHostUnlockSnapshot(data, &snapshot)) {
        Log(1, "PvZ net malformed host unlock snapshot from " + FormatEndpoint(from));
        return;
      }
      last_recv_time_ = now;
      if (snapshot.has_profile_blocks && snapshot.chunk_count > 1u && snapshot.chunk_count <= 4u) {
        host_profile_chunks_[snapshot.chunk_index] = snapshot.chunk_data;
        host_profile_chunks_mask_ |= static_cast<uint8_t>(1u << snapshot.chunk_index);
        const uint8_t full_mask = static_cast<uint8_t>((1u << snapshot.chunk_count) - 1u);
        if ((host_profile_chunks_mask_ & full_mask) == full_mask) {
          PktHostUnlockSnapshot combined = snapshot;
          combined.chunk_index = 0;
          combined.chunk_count = 1;
          combined.chunk_data.clear();
          for (uint8_t i = 0; i < snapshot.chunk_count; ++i) {
            combined.chunk_data.insert(combined.chunk_data.end(), host_profile_chunks_[i].begin(),
                                       host_profile_chunks_[i].end());
          }
          host_unlock_snapshot_ = std::move(combined);
          has_host_unlock_snapshot_ = true;
          Log(0, "PvZ net host unlock snapshot reassembled (" +
                     std::to_string(host_unlock_snapshot_.chunk_data.size()) + " profile bytes)");
          if (unlock_snapshot_cb_) unlock_snapshot_cb_(host_unlock_snapshot_);
        }
      } else {
        host_unlock_snapshot_ = std::move(snapshot);
        has_host_unlock_snapshot_ = true;
        Log(0, "PvZ net host unlock snapshot received (profile_blocks=" +
                   std::to_string(host_unlock_snapshot_.has_profile_blocks) + ", adventure=" +
                   std::to_string(host_unlock_snapshot_.levels_adventure) + ")");
        if (unlock_snapshot_cb_) unlock_snapshot_cb_(host_unlock_snapshot_);
      }
      break;
    }

    case PacketType::TickInput: {
      if (from != peer_) return;
      PktTickInput pkt{};
      if (!DeserializeTickInput(data, &pkt)) return;
      if (pkt.player_slot != remote_slot_) return;
      last_recv_time_ = now;
      for (const auto& item : pkt.inputs) {
        if (!remote_buf_.Has(item.tick)) {
          remote_buf_.Put(item.tick, item);
        }
        if (!has_remote_tick_ || item.tick > highest_remote_tick_) {
          highest_remote_tick_ = item.tick;
          has_remote_tick_ = true;
        }
      }
      break;
    }

    case PacketType::StateHash: {
      if (from != peer_) return;
      PktStateHash pkt{};
      if (!DeserializeStateHash(data, &pkt)) return;
      last_recv_time_ = now;
      remote_hashes_[pkt.tick] = pkt.state_hash;
      CompareHashIfReady(pkt.tick);
      break;
    }

    case PacketType::Ping: {
      if (from != peer_) return;
      PktPing ping{};
      if (!DeserializePing(data, &ping)) return;
      last_recv_time_ = now;
      const auto bytes = SerializePong(PktPong{ping.seq, ping.timestamp_us});
      SendPacket(bytes);
      break;
    }

    case PacketType::Pong: {
      if (from != peer_) return;
      PktPong pong{};
      if (!DeserializePong(data, &pong)) return;
      last_recv_time_ = now;
      const uint64_t now_us = NowMicros(start_time_, now);
      if (now_us >= pong.timestamp_us) {
        const double rtt_us = static_cast<double>(now_us - pong.timestamp_us);
        if (stats_.rtt_samples == 0) {
          stats_.rtt_us_min = rtt_us;
          stats_.rtt_us_max = rtt_us;
        } else {
          stats_.rtt_us_min = std::min(stats_.rtt_us_min, rtt_us);
          stats_.rtt_us_max = std::max(stats_.rtt_us_max, rtt_us);
        }
        rtt_us_sum_ += rtt_us;
        ++stats_.rtt_samples;
        stats_.rtt_us_avg = rtt_us_sum_ / static_cast<double>(stats_.rtt_samples);
      }
      break;
    }

    case PacketType::Bye: {
      if (from != peer_) return;
      PktBye bye{};
      if (!DeserializeBye(data, &bye)) return;
      last_recv_time_ = now;
      Log(0, "PvZ net peer closed session (reason=" + std::to_string(bye.reason) + ")");
      state_ = SessionState::Disconnected;
      break;
    }
  }
}

void LockstepSession::CompareHashIfReady(uint32_t tick) {
  const auto it_local = local_hashes_.find(tick);
  const auto it_remote = remote_hashes_.find(tick);
  if (it_local == local_hashes_.end() || it_remote == remote_hashes_.end()) return;

  const uint64_t lh = it_local->second;
  const uint64_t rh = it_remote->second;
  local_hashes_.erase(it_local);
  remote_hashes_.erase(it_remote);
  ++stats_.hashes_checked;

  if (lh != rh) {
    ++stats_.desync_count;
    Log(2, "PvZ net desync at tick " + std::to_string(tick) + ": local=" + Hex64(lh) +
               " remote=" + Hex64(rh));
    if (state_ == SessionState::Playing) {
      state_ = SessionState::Desynced;
    }
    if (desync_cb_) {
      desync_cb_(tick, lh, rh);
    }
  }
}

}  // namespace pvz::net
