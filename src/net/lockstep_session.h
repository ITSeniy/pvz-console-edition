#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "net/net_protocol.h"
#include "net/net_transport.h"
#include "net/udp_socket.h"

namespace pvz::net {

enum class NetRole : uint8_t {
  None = 0,
  Host = 1,
  Client = 2,
};

enum class SessionState : uint8_t {
  Idle = 0,
  Handshake = 1,
  Playing = 2,
  Desynced = 3,
  Disconnected = 4,
};

template <typename T, size_t Capacity = 256>
class InputRingBuffer {
 public:
  static constexpr size_t kCapacity = Capacity;

  void Put(uint32_t tick, const T& value) {
    auto& slot = slots_[tick % Capacity];
    slot.tick = tick;
    slot.occupied = true;
    slot.value = value;
  }

  void Put(uint32_t tick, T&& value) {
    auto& slot = slots_[tick % Capacity];
    slot.tick = tick;
    slot.occupied = true;
    slot.value = std::move(value);
  }

  bool Has(uint32_t tick) const {
    const auto& slot = slots_[tick % Capacity];
    return slot.occupied && slot.tick == tick;
  }

  const T* Get(uint32_t tick) const {
    const auto& slot = slots_[tick % Capacity];
    if (!slot.occupied || slot.tick != tick) return nullptr;
    return &slot.value;
  }

  void Clear() {
    for (auto& slot : slots_) {
      slot.occupied = false;
      slot.tick = 0;
    }
  }

 private:
  struct Slot {
    uint32_t tick = 0;
    bool occupied = false;
    T value{};
  };
  std::array<Slot, Capacity> slots_{};
};

struct SessionConfig {
  // T38: snapshot of the host's unlocks, delivered to the client in a
  // HostUnlockSnapshot packet right after the handshake completes.
  PktHostUnlockSnapshot unlock_snapshot{};
  NetRole role = NetRole::None;
  uint16_t host_port = 0;
  // T38: explicit local bind port for the client (needed so UDP hole
  // punching done before the session reuses the same NAT mapping). 0 = ephemeral.
  uint16_t local_bind_port = 0u;
  Endpoint remote_endpoint{};
  std::array<uint8_t, 32> xex_sha256{};
  uint32_t session_seed = 42u;
  uint32_t clock_epoch = 1792195200u;
  uint8_t input_delay = 3u;
  uint16_t hash_interval = 10u;
  uint8_t cursor_mode = 1u;  // 1 = pc, 0 = console
  uint32_t unlock_flags = 0u;
  uint32_t disconnect_timeout_ms = 5000u;
  uint32_t initial_tick_timeout_ms = 0u;  // 0 = use disconnect_timeout_ms
  uint32_t handshake_timeout_ms = 60000u;
  size_t redundancy_window = 6u;
  // T38: when set, every datagram is wrapped in the pvz-udp-relay frame and
  // sent to relay_endpoint instead of straight to the peer; incoming relayed
  // datagrams are unwrapped. relay_token doubles as the room code.
  Endpoint relay_endpoint{};
  std::string relay_token{};
};

struct SessionStats {
  uint64_t ticks_completed = 0;
  uint64_t packets_sent = 0;
  uint64_t packets_received = 0;
  uint64_t bytes_sent = 0;
  uint64_t bytes_received = 0;
  uint64_t resends = 0;
  uint64_t wait_stalls = 0;
  uint64_t desync_count = 0;
  uint64_t hashes_checked = 0;
  uint32_t rtt_samples = 0;
  double rtt_us_min = 0.0;
  double rtt_us_max = 0.0;
  double rtt_us_avg = 0.0;
};

class LockstepSession {
 public:
  // level: 0 = info, 1 = warn, 2 = error
  using LogCallback = std::function<void(int level, std::string_view message)>;
  using DesyncCallback =
      std::function<void(uint32_t tick, uint64_t local_hash, uint64_t remote_hash)>;
  // T38: client-side, fired when a HostUnlockSnapshot arrives from the host.
  using UnlockSnapshotCallback = std::function<void(const PktHostUnlockSnapshot&)>;

  LockstepSession() = default;
  ~LockstepSession();

  LockstepSession(const LockstepSession&) = delete;
  LockstepSession& operator=(const LockstepSession&) = delete;

  void SetLogCallback(LogCallback cb) { log_cb_ = std::move(cb); }
  void SetDesyncCallback(DesyncCallback cb) { desync_cb_ = std::move(cb); }
  void SetUnlockSnapshotCallback(UnlockSnapshotCallback cb) {
    unlock_snapshot_cb_ = std::move(cb);
  }

  bool Start(const SessionConfig& config, std::string* error = nullptr);
  bool Start(const SessionConfig& config, std::unique_ptr<INetTransport> transport,
             std::string* error = nullptr);
  bool WaitForHandshake(uint32_t timeout_ms, const std::atomic<bool>* stop_flag = nullptr);
  // Non-blocking step for unit tests / polling during handshake or play.
  void PollOnce(int poll_timeout_ms = 0);

  // Lockstep barrier before logical tick `tick`.
  bool BeginTick(uint32_t tick, const NetGamepadState& local_pad,
                 std::vector<NetMouseEvent> local_mouse, uint8_t flags,
                 const std::atomic<bool>* stop_flag = nullptr);

  // Called after logical tick `tick` completes.
  void EndTick(uint32_t tick, uint64_t state_hash);

  void Shutdown(uint8_t bye_reason = 0);

  // Test helper: drops the next `count` outgoing PKT_TICK_INPUT packets.
  void SetDropNextOutgoingTickPackets(uint32_t count) { drop_next_tick_packets_ = count; }

  SessionState State() const { return state_; }
  NetRole Role() const { return config_.role; }
  uint8_t LocalSlot() const { return local_slot_; }
  uint8_t RemoteSlot() const { return remote_slot_; }
  uint16_t LocalPort() const { return transport_ ? transport_->LocalPort() : 0; }
  Endpoint PeerEndpoint() const { return peer_; }
  bool RelayEnabled() const { return config_.relay_endpoint.IsValid(); }
  std::string TransportLabel() const {
    return transport_ ? transport_->TransportLabel() : std::string{};
  }
  INetTransport* Transport() const { return transport_.get(); }

  uint32_t SessionSeed() const { return session_seed_; }
  uint32_t ClockEpoch() const { return clock_epoch_; }
  uint8_t InputDelay() const { return input_delay_; }
  uint16_t HashInterval() const { return hash_interval_; }
  uint8_t CursorMode() const { return cursor_mode_; }
  // T38: Host sends serialized XUser settings to the client after the handshake.
  bool SendHostUnlockSnapshot(const PktHostUnlockSnapshot& snapshot);
  // T38: Client waits briefly for Host's profile snapshot before first post-load tick.
  bool WaitForHostUnlockSnapshot(uint32_t timeout_ms, const std::atomic<bool>* stop_flag = nullptr);
  bool HasReceivedHostUnlockSnapshot() const { return has_host_unlock_snapshot_; }

  // T38: last HostUnlockSnapshot received from the host (client side).
  const PktHostUnlockSnapshot& HostUnlockSnapshot() const { return host_unlock_snapshot_; }
  bool UnlockFlagsMismatch() const { return unlock_mismatch_; }

  const NetTickInput& CurrentInput(uint8_t slot) const { return current_inputs_[slot & 1u]; }
  uint32_t NextTick() const { return next_tick_; }
  uint32_t CurrentTick() const { return current_tick_; }
  const SessionStats& Stats() const { return stats_; }

 private:
  using Clock = std::chrono::steady_clock;

  void Log(int level, std::string_view msg) const;
  void PreseedNeutralDelayTicks();
  bool SendPacket(std::span<const uint8_t> data, bool is_tick_input = false);
  void SendHello();
  void SendWelcome(uint8_t accepted);
  void SendTickWindow(uint32_t newest_tick);
  void MaybeSendPing(Clock::time_point now);
  void DrainIncoming();
  void HandlePacket(std::span<const uint8_t> data);
  void CompareHashIfReady(uint32_t tick);

  SessionConfig config_{};
  std::unique_ptr<INetTransport> transport_{};
  Endpoint peer_{};
  SessionState state_ = SessionState::Idle;
  uint8_t local_slot_ = 0;
  uint8_t remote_slot_ = 1;

  uint32_t session_seed_ = 42u;
  uint32_t clock_epoch_ = 1792195200u;
  uint8_t input_delay_ = 3u;
  uint16_t hash_interval_ = 10u;
  uint8_t cursor_mode_ = 1u;
  uint32_t client_nonce_ = 0x50565A31u;
  bool unlock_mismatch_ = false;

  InputRingBuffer<NetTickInput, 256> local_buf_{};
  InputRingBuffer<NetTickInput, 256> remote_buf_{};
  std::array<NetTickInput, 2> current_inputs_{};
  uint32_t next_tick_ = 0;
  uint32_t current_tick_ = 0;
  uint32_t highest_remote_tick_ = 0;
  bool has_remote_tick_ = false;
  Clock::time_point next_profile_request_{};
  Clock::time_point next_profile_reply_{};

  std::unordered_map<uint32_t, uint64_t> local_hashes_{};
  std::unordered_map<uint32_t, uint64_t> remote_hashes_{};

  Clock::time_point start_time_{};
  Clock::time_point last_recv_time_{};
  Clock::time_point last_hello_time_{};
  Clock::time_point last_ping_time_{};
  uint32_t ping_seq_ = 0;
  double rtt_us_sum_ = 0.0;

  uint32_t drop_next_tick_packets_ = 0;
  SessionStats stats_{};
  LogCallback log_cb_;
  DesyncCallback desync_cb_;
  UnlockSnapshotCallback unlock_snapshot_cb_;
  PktHostUnlockSnapshot host_unlock_snapshot_{};
  std::array<std::vector<uint8_t>, 4> host_profile_chunks_{};
  uint8_t host_profile_chunks_mask_ = 0;
  bool unlock_snapshot_sent_ = false;
  bool has_host_unlock_snapshot_ = false;
  uint8_t host_profile_chunk_count_ = 0;
  Clock::time_point last_relay_reg_time_{};
};

}  // namespace pvz::net
