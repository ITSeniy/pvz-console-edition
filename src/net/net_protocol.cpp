#include "net/net_protocol.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace pvz::net {

namespace {

class Writer {
 public:
  void U8(uint8_t v) { buf_.push_back(v); }
  void I8(int8_t v) { buf_.push_back(static_cast<uint8_t>(v)); }
  void U16(uint16_t v) {
    buf_.push_back(static_cast<uint8_t>(v >> 8));
    buf_.push_back(static_cast<uint8_t>(v & 0xFF));
  }
  void I16(int16_t v) { U16(static_cast<uint16_t>(v)); }
  void U32(uint32_t v) {
    buf_.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    buf_.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf_.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf_.push_back(static_cast<uint8_t>(v & 0xFF));
  }
  void U64(uint64_t v) {
    U32(static_cast<uint32_t>(v >> 32));
    U32(static_cast<uint32_t>(v & 0xFFFFFFFFu));
  }
  void Bytes(std::span<const uint8_t> b) { buf_.insert(buf_.end(), b.begin(), b.end()); }
  void Header(PacketType type) {
    U32(kNetMagic);
    U8(static_cast<uint8_t>(type));
  }
  std::vector<uint8_t> Finish() { return std::move(buf_); }

 private:
  std::vector<uint8_t> buf_;
};

class Reader {
 public:
  explicit Reader(std::span<const uint8_t> data) : data_(data) {}

  bool Remaining(size_t n) const { return pos_ + n <= data_.size(); }
  bool AtEnd() const { return pos_ == data_.size(); }

  bool U8(uint8_t* out) {
    if (!Remaining(1)) return false;
    *out = data_[pos_++];
    return true;
  }
  bool I8(int8_t* out) {
    uint8_t v = 0;
    if (!U8(&v)) return false;
    *out = static_cast<int8_t>(v);
    return true;
  }
  bool U16(uint16_t* out) {
    if (!Remaining(2)) return false;
    *out = static_cast<uint16_t>((uint16_t(data_[pos_]) << 8) | uint16_t(data_[pos_ + 1]));
    pos_ += 2;
    return true;
  }
  bool I16(int16_t* out) {
    uint16_t v = 0;
    if (!U16(&v)) return false;
    *out = static_cast<int16_t>(v);
    return true;
  }
  bool U32(uint32_t* out) {
    if (!Remaining(4)) return false;
    *out = (uint32_t(data_[pos_]) << 24) | (uint32_t(data_[pos_ + 1]) << 16) |
           (uint32_t(data_[pos_ + 2]) << 8) | uint32_t(data_[pos_ + 3]);
    pos_ += 4;
    return true;
  }
  bool U64(uint64_t* out) {
    uint32_t hi = 0, lo = 0;
    if (!U32(&hi) || !U32(&lo)) return false;
    *out = (uint64_t(hi) << 32) | uint64_t(lo);
    return true;
  }
  bool Bytes(std::span<uint8_t> out) {
    if (!Remaining(out.size())) return false;
    std::memcpy(out.data(), data_.data() + pos_, out.size());
    pos_ += out.size();
    return true;
  }
  bool ExpectHeader(PacketType expected) {
    uint32_t magic = 0;
    uint8_t type = 0;
    if (!U32(&magic) || !U8(&type)) return false;
    return magic == kNetMagic && type == static_cast<uint8_t>(expected);
  }

 private:
  std::span<const uint8_t> data_;
  size_t pos_ = 0;
};

int HexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

}  // namespace

NetMouseEvent ToNetMouseEvent(const pvz::MouseInputEvent& ev) {
  NetMouseEvent out{};
  out.kind = static_cast<uint8_t>(ev.kind);
  out.flags = 0;
  if (ev.point.has_value()) {
    out.flags |= NetMouseEvent::kFlagHasPoint;
    out.x_bits = std::bit_cast<uint32_t>(ev.point->x);
    out.y_bits = std::bit_cast<uint32_t>(ev.point->y);
  }
  if (ev.down) out.flags |= NetMouseEvent::kFlagDown;
  out.click = static_cast<int8_t>(std::clamp(ev.click, -128, 127));
  out.reason = static_cast<uint8_t>(ev.reason);
  out.delta = static_cast<int16_t>(std::clamp(ev.delta, -32768, 32767));
  return out;
}

pvz::MouseInputEvent FromNetMouseEvent(const NetMouseEvent& ev) {
  pvz::MouseInputEvent out{};
  out.kind = static_cast<pvz::MouseEventKind>(ev.kind);
  if ((ev.flags & NetMouseEvent::kFlagHasPoint) != 0) {
    out.point = pvz::Point{std::bit_cast<float>(ev.x_bits), std::bit_cast<float>(ev.y_bits)};
  }
  out.down = (ev.flags & NetMouseEvent::kFlagDown) != 0;
  out.click = ev.click;
  out.reason = static_cast<pvz::MouseCancelReason>(ev.reason);
  out.delta = ev.delta;
  return out;
}

bool ParseHexSha256(std::string_view hex, std::array<uint8_t, 32>* out) {
  if (!out || hex.size() != 64) return false;
  for (size_t i = 0; i < 32; ++i) {
    const int hi = HexVal(hex[i * 2]);
    const int lo = HexVal(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    (*out)[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

std::vector<uint8_t> SerializeHello(const PktHello& pkt) {
  Writer w;
  w.Header(PacketType::Hello);
  w.U16(pkt.proto_ver);
  w.Bytes(pkt.xex_sha256);
  w.U32(pkt.client_nonce);
  w.U32(pkt.unlock_flags);
  return w.Finish();
}

std::vector<uint8_t> SerializeWelcome(const PktWelcome& pkt) {
  Writer w;
  w.Header(PacketType::Welcome);
  w.U16(pkt.proto_ver);
  w.Bytes(pkt.xex_sha256);
  w.U32(pkt.session_seed);
  w.U32(pkt.clock_epoch);
  w.U8(pkt.input_delay);
  w.U16(pkt.hash_interval);
  w.U8(pkt.cursor_mode);
  w.U32(pkt.unlock_flags);
  w.U8(pkt.accepted);
  return w.Finish();
}

void QueueMouseInput(std::vector<NetMouseEvent>& queue, const NetMouseEvent& event) {
  const auto move = static_cast<uint8_t>(pvz::MouseEventKind::Move);
  // Preserve drag paths while space permits. Compact only under pressure.
  if (queue.size() >= kMaxMouseEventsPerTick) {
    if (event.kind == move && queue.back().kind == move) {
      queue.back() = event;
      return;
    }
    const auto duplicate = std::adjacent_find(queue.begin(), queue.end(),
        [move](const auto& a, const auto& b) { return a.kind == move && b.kind == move; });
    if (duplicate != queue.end()) queue.erase(duplicate);
    if (queue.size() >= pvz::MouseInputStream::kCapacity) {
      queue.clear();
      queue.push_back(ToNetMouseEvent({pvz::MouseEventKind::Cancel, {}, 0, false, 0,
                                      pvz::MouseCancelReason::Overflow}));
    }
  }
  queue.push_back(event);
}

std::vector<uint8_t> SerializeTickInput(const PktTickInput& pkt, size_t relay_overhead,
                                        size_t* prefix_count) {
  if (prefix_count) *prefix_count = pkt.inputs.size();
  // 15 bytes of header, 14 per tick, 14 per mouse event. Keep the newest
  // contiguous suffix, including when a relay wraps the datagram.
  size_t first = pkt.inputs.size();
  if (relay_overhead > kMaxUdpPacketBytes) return {};
  size_t available = kMaxUdpPacketBytes - relay_overhead;
  size_t used = 15;
  while (first && pkt.inputs.size() - first < kMaxRedundancyWindow) {
    used += 14 + 14 * std::min(pkt.inputs[first - 1].mouse_events.size(), kMaxMouseEventsPerTick);
    if (used > available) break;
    --first;
  }
  if (first == pkt.inputs.size()) return {};
  if (prefix_count) *prefix_count = first;
  Writer w;
  w.Header(PacketType::TickInput);
  w.U8(pkt.player_slot);
  w.U32(pkt.ack_tick);
  w.U32(pkt.base_tick + static_cast<uint32_t>(first));
  w.U8(static_cast<uint8_t>(pkt.inputs.size() - first));
  for (size_t i = first; i < pkt.inputs.size(); ++i) {
    const auto& ti = pkt.inputs[i];
    w.U16(ti.gamepad.buttons);
    w.U8(ti.gamepad.left_trigger);
    w.U8(ti.gamepad.right_trigger);
    w.I16(ti.gamepad.thumb_lx);
    w.I16(ti.gamepad.thumb_ly);
    w.I16(ti.gamepad.thumb_rx);
    w.I16(ti.gamepad.thumb_ry);
    w.U8(ti.flags);
    const size_t mcount = std::min(ti.mouse_events.size(), kMaxMouseEventsPerTick);
    w.U8(static_cast<uint8_t>(mcount));
    for (size_t j = 0; j < mcount; ++j) {
      const auto& m = ti.mouse_events[j];
      w.U8(m.kind);
      w.U8(m.flags);
      w.I8(m.click);
      w.U8(m.reason);
      w.U32(m.x_bits);
      w.U32(m.y_bits);
      w.I16(m.delta);
    }
  }
  return w.Finish();
}

std::vector<uint8_t> SerializeStateHash(const PktStateHash& pkt) {
  Writer w;
  w.Header(PacketType::StateHash);
  w.U32(pkt.tick);
  w.U64(pkt.state_hash);
  return w.Finish();
}

std::vector<uint8_t> SerializePing(const PktPing& pkt) {
  Writer w;
  w.Header(PacketType::Ping);
  w.U32(pkt.seq);
  w.U64(pkt.timestamp_us);
  return w.Finish();
}

std::vector<uint8_t> SerializePong(const PktPong& pkt) {
  Writer w;
  w.Header(PacketType::Pong);
  w.U32(pkt.seq);
  w.U64(pkt.timestamp_us);
  return w.Finish();
}

std::vector<uint8_t> SerializeRetry(PktRetry pkt) {
  Writer w;
  w.Header(PacketType::Retry);
  w.U8(pkt.profile);
  w.U32(pkt.tick);
  return w.Finish();
}

bool DeserializeRetry(std::span<const uint8_t> data, PktRetry* out) {
  Reader r(data);
  uint8_t kind;
  uint32_t tick;
  if (!out || !r.ExpectHeader(PacketType::Retry) || !r.U8(&kind) || kind > 1 ||
      !r.U32(&tick) || !r.AtEnd()) return false;
  *out = {kind != 0, tick};
  return true;
}

std::vector<uint8_t> SerializeBye(const PktBye& pkt) {
  Writer w;
  w.Header(PacketType::Bye);
  w.U8(pkt.reason);
  return w.Finish();
}

std::vector<uint8_t> SerializeHostUnlockSnapshot(const PktHostUnlockSnapshot& pkt) {
  Writer w;
  w.Header(PacketType::HostUnlockSnapshot);
  w.U64(pkt.award_flags);
  w.U64(pkt.minigame_flags);
  w.U64(pkt.puzzle_flags);
  w.U32(pkt.levels_adventure);
  w.U32(pkt.shop_items);
  w.U32(pkt.seed_slots);
  w.U8(pkt.full_version);
  w.U8(pkt.has_profile_blocks ? 1u : 0u);
  if (pkt.has_profile_blocks) {
    const size_t n = std::min(pkt.chunk_data.size(), PktHostUnlockSnapshot::kMaxChunkBytes);
    w.U8(pkt.chunk_index);
    w.U8(pkt.chunk_count);
    w.U16(static_cast<uint16_t>(n));
    w.Bytes(std::span<const uint8_t>(pkt.chunk_data.data(), n));
  }
  return w.Finish();
}

bool DeserializeHostUnlockSnapshot(std::span<const uint8_t> data, PktHostUnlockSnapshot* out) {
  if (!out) return false;
  Reader r(data);
  PktHostUnlockSnapshot tmp{};
  if (!r.ExpectHeader(PacketType::HostUnlockSnapshot) || !r.U64(&tmp.award_flags) ||
      !r.U64(&tmp.minigame_flags) || !r.U64(&tmp.puzzle_flags) ||
      !r.U32(&tmp.levels_adventure) || !r.U32(&tmp.shop_items) ||
      !r.U32(&tmp.seed_slots) || !r.U8(&tmp.full_version) ||
      !r.U8(&tmp.has_profile_blocks)) {
    return false;
  }
  if (tmp.has_profile_blocks > 1u) return false;
  if (tmp.has_profile_blocks) {
    uint16_t n = 0;
    if (!r.U8(&tmp.chunk_index) || !r.U8(&tmp.chunk_count) || !r.U16(&n)) return false;
    if (tmp.chunk_count == 0u || tmp.chunk_count > 4u || tmp.chunk_index >= tmp.chunk_count ||
        n > PktHostUnlockSnapshot::kMaxChunkBytes) {
      return false;
    }
    tmp.chunk_data.resize(n);
    if (!r.Bytes(tmp.chunk_data)) return false;
  }
  if (!r.AtEnd()) return false;
  *out = std::move(tmp);
  return true;
}

bool DeserializeHeader(std::span<const uint8_t> data, PacketType* out_type) {
  if (!out_type || data.size() < 5) return false;
  Reader r(data);
  uint32_t magic = 0;
  uint8_t type = 0;
  if (!r.U32(&magic) || !r.U8(&type) || magic != kNetMagic) return false;
  if (type < static_cast<uint8_t>(PacketType::Hello) ||
      type > static_cast<uint8_t>(PacketType::Retry)) {
    return false;
  }
  *out_type = static_cast<PacketType>(type);
  return true;
}

bool DeserializeHello(std::span<const uint8_t> data, PktHello* out) {
  if (!out) return false;
  Reader r(data);
  PktHello tmp{};
  if (!r.ExpectHeader(PacketType::Hello) || !r.U16(&tmp.proto_ver) ||
      !r.Bytes(tmp.xex_sha256) || !r.U32(&tmp.client_nonce) || !r.U32(&tmp.unlock_flags) ||
      !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

bool DeserializeWelcome(std::span<const uint8_t> data, PktWelcome* out) {
  if (!out) return false;
  Reader r(data);
  PktWelcome tmp{};
  if (!r.ExpectHeader(PacketType::Welcome) || !r.U16(&tmp.proto_ver) ||
      !r.Bytes(tmp.xex_sha256) || !r.U32(&tmp.session_seed) || !r.U32(&tmp.clock_epoch) ||
      !r.U8(&tmp.input_delay) || !r.U16(&tmp.hash_interval) || !r.U8(&tmp.cursor_mode) ||
      !r.U32(&tmp.unlock_flags) || !r.U8(&tmp.accepted) || !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

bool DeserializeTickInput(std::span<const uint8_t> data, PktTickInput* out) {
  if (!out) return false;
  Reader r(data);
  PktTickInput tmp{};
  uint8_t count = 0;
  if (!r.ExpectHeader(PacketType::TickInput) || !r.U8(&tmp.player_slot) ||
      !r.U32(&tmp.ack_tick) || !r.U32(&tmp.base_tick) || !r.U8(&count)) {
    return false;
  }
  if (tmp.player_slot > 1 || count > kMaxRedundancyWindow) return false;
  tmp.inputs.resize(count);
  for (uint8_t i = 0; i < count; ++i) {
    auto& ti = tmp.inputs[i];
    ti.tick = tmp.base_tick + i;
    uint8_t mcount = 0;
    if (!r.U16(&ti.gamepad.buttons) || !r.U8(&ti.gamepad.left_trigger) ||
        !r.U8(&ti.gamepad.right_trigger) || !r.I16(&ti.gamepad.thumb_lx) ||
        !r.I16(&ti.gamepad.thumb_ly) || !r.I16(&ti.gamepad.thumb_rx) ||
        !r.I16(&ti.gamepad.thumb_ry) || !r.U8(&ti.flags) || !r.U8(&mcount)) {
      return false;
    }
    if (mcount > kMaxMouseEventsPerTick) return false;
    ti.mouse_events.resize(mcount);
    for (uint8_t j = 0; j < mcount; ++j) {
      auto& m = ti.mouse_events[j];
      if (!r.U8(&m.kind) || !r.U8(&m.flags) || !r.I8(&m.click) || !r.U8(&m.reason) ||
          !r.U32(&m.x_bits) || !r.U32(&m.y_bits) || !r.I16(&m.delta)) {
        return false;
      }
      if (m.kind > static_cast<uint8_t>(pvz::MouseEventKind::Key)) return false;
      if (m.reason > static_cast<uint8_t>(pvz::MouseCancelReason::Overflow)) return false;
    }
  }
  if (!r.AtEnd()) return false;
  *out = std::move(tmp);
  return true;
}

bool DeserializeStateHash(std::span<const uint8_t> data, PktStateHash* out) {
  if (!out) return false;
  Reader r(data);
  PktStateHash tmp{};
  if (!r.ExpectHeader(PacketType::StateHash) || !r.U32(&tmp.tick) ||
      !r.U64(&tmp.state_hash) || !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

bool DeserializePing(std::span<const uint8_t> data, PktPing* out) {
  if (!out) return false;
  Reader r(data);
  PktPing tmp{};
  if (!r.ExpectHeader(PacketType::Ping) || !r.U32(&tmp.seq) ||
      !r.U64(&tmp.timestamp_us) || !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

bool DeserializePong(std::span<const uint8_t> data, PktPong* out) {
  if (!out) return false;
  Reader r(data);
  PktPong tmp{};
  if (!r.ExpectHeader(PacketType::Pong) || !r.U32(&tmp.seq) ||
      !r.U64(&tmp.timestamp_us) || !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

bool DeserializeBye(std::span<const uint8_t> data, PktBye* out) {
  if (!out) return false;
  Reader r(data);
  PktBye tmp{};
  if (!r.ExpectHeader(PacketType::Bye) || !r.U8(&tmp.reason) || !r.AtEnd()) {
    return false;
  }
  *out = tmp;
  return true;
}

// Relay framing, byte-for-byte the wire format tools/pvz_udp_relay.cpp parses:
// 'PVZR' + ver(1) + token_len(1) + token + payload.
constexpr uint32_t kRelayMagic = 0x525A5650u;  // 'PVZR' little-endian
constexpr uint8_t kRelayVersion = 1u;

std::vector<uint8_t> WrapRelayFrame(std::string_view token, std::span<const uint8_t> payload) {
  std::vector<uint8_t> frame;
  frame.reserve(6 + token.size() + payload.size());
  frame.push_back(static_cast<uint8_t>(kRelayMagic & 0xFFu));
  frame.push_back(static_cast<uint8_t>((kRelayMagic >> 8) & 0xFFu));
  frame.push_back(static_cast<uint8_t>((kRelayMagic >> 16) & 0xFFu));
  frame.push_back(static_cast<uint8_t>((kRelayMagic >> 24) & 0xFFu));
  frame.push_back(kRelayVersion);
  frame.push_back(static_cast<uint8_t>(token.size()));
  frame.insert(frame.end(), token.begin(), token.end());
  frame.insert(frame.end(), payload.begin(), payload.end());
  return frame;
}

std::span<const uint8_t> UnwrapRelayFrame(std::span<const uint8_t> data,
                                          std::string_view token) {
  if (token.empty() || token.size() > 255u) return {};
  if (data.size() < 6 + token.size()) return {};
  const uint32_t magic = static_cast<uint32_t>(data[0]) | (uint32_t(data[1]) << 8) |
                         (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
  if (magic != kRelayMagic || data[4] != kRelayVersion) return {};
  if (static_cast<size_t>(data[5]) != token.size()) return {};
  if (!std::equal(token.begin(), token.end(), data.begin() + 6)) return {};
  return data.subspan(6 + token.size());
}

}  // namespace pvz::net
