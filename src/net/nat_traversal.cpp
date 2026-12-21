#include "net/nat_traversal.h"

#include <chrono>
#include <cstring>
#include <thread>
#include <random>

namespace pvz::net {

namespace {

uint64_t SteadyMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

}  // namespace

std::array<uint8_t, 20> BuildStunBindingRequest(std::array<uint8_t, 12> txid) {
  std::array<uint8_t, 20> out{};
  out[0] = static_cast<uint8_t>(kStunBindingRequest >> 8);
  out[1] = static_cast<uint8_t>(kStunBindingRequest & 0xFF);
  out[2] = 0;  // message length: attributes absent
  out[3] = 0;
  out[4] = static_cast<uint8_t>(kStunMagicCookie >> 24);
  out[5] = static_cast<uint8_t>(kStunMagicCookie >> 16);
  out[6] = static_cast<uint8_t>(kStunMagicCookie >> 8);
  out[7] = static_cast<uint8_t>(kStunMagicCookie);
  std::memcpy(out.data() + 8, txid.data(), 12);
  return out;
}

bool ParseStunBindingResponse(std::span<const uint8_t> data,
                              const std::array<uint8_t, 12>& txid, Endpoint* mapped) {
  if (data.size() < 20) return false;
  const uint16_t type = static_cast<uint16_t>((data[0] << 8) | data[1]);
  const uint16_t length = static_cast<uint16_t>((data[2] << 8) | data[3]);
  if (type != kStunBindingResponse) return false;
  if ((length & 3) || data.size() != size_t(20 + length)) return false;
  static constexpr uint8_t kCookie[4] = {0x21, 0x12, 0xA4, 0x42};
  if (std::memcmp(data.data() + 4, kCookie, 4) != 0) return false;
  if (std::memcmp(data.data() + 8, txid.data(), 12) != 0) return false;

  Endpoint candidate{};
  size_t pos = 20;
  const size_t end = 20 + length;
  while (pos + 4 <= end) {
    const uint16_t attr = static_cast<uint16_t>((data[pos] << 8) | data[pos + 1]);
    const uint16_t attr_len = static_cast<uint16_t>((data[pos + 2] << 8) | data[pos + 3]);
    if (pos + 4 + attr_len > end) return false;
    if (attr == kStunAttrXorMappedAddress) {
      if (attr_len != 8) return false;
      const uint8_t family = data[pos + 5];
      const uint16_t port_raw = static_cast<uint16_t>((data[pos + 6] << 8) | data[pos + 7]);
      if (family != 0x01) return false;  // IPv4 only for the game
      const uint32_t port = uint32_t(port_raw) ^ (kStunMagicCookie >> 16);
      uint32_t ip = 0;
      for (int i = 0; i < 4; ++i) {
        ip |= uint32_t(data[pos + 8 + i] ^ static_cast<uint8_t>(kStunMagicCookie >> (24 - i * 8)))
              << (24 - i * 8);
      }
      if (!ip || !port) return false;
      candidate.ip = {static_cast<uint8_t>(ip >> 24), static_cast<uint8_t>(ip >> 16),
                      static_cast<uint8_t>(ip >> 8), static_cast<uint8_t>(ip)};
      candidate.port = static_cast<uint16_t>(port);
    }
    pos += 4 + attr_len + ((4 - attr_len % 4) % 4);  // skip padding
  }
  if (!candidate.IsValid()) return false;
  if (mapped) *mapped = candidate;
  return true;
}

StunResult StunQuery(UdpSocket& socket, const Endpoint& stun_server, int timeout_ms,
                     int attempts, std::stop_token stop) {
  StunResult result;
  if (!socket.IsOpen()) {
    result.error = "socket not bound";
    return result;
  }
  std::array<uint8_t, 12> txid{};
  std::random_device random;
  for (auto& byte : txid) byte = static_cast<uint8_t>(random());
  const auto request = BuildStunBindingRequest(txid);
  std::array<uint8_t, 512> buf{};
  for (int attempt = 0; attempt < attempts && !result.ok && !stop.stop_requested(); ++attempt) {
    if (!socket.SendTo(stun_server, request)) {
      result.error = "send failed";
      continue;
    }
    const uint64_t deadline = SteadyMs() + static_cast<uint64_t>(timeout_ms);
    while (!stop.stop_requested() && SteadyMs() < deadline) {
      Endpoint from{};
      const int n = socket.RecvFrom(buf, &from);
      if (n < 0) {
        result.error = "recv error";
        break;
      }
      if (n == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        continue;
      }
      if (from != stun_server) continue;
      Endpoint mapped{};
      if (ParseStunBindingResponse(std::span<const uint8_t>(buf.data(), static_cast<size_t>(n)),
                                   txid, &mapped)) {
        result.ok = true;
        result.mapped = mapped;
        result.error.clear();
        break;
      }
    }
  }
  if (stop.stop_requested()) result.error = "cancelled";
  if (!result.ok && result.error.empty()) result.error = "no STUN response";
  return result;
}

bool UdpPunch(UdpSocket& socket, const Endpoint& peer, int attempts, int timeout_ms) {
  if (!socket.IsOpen()) return false;
  std::array<uint8_t, 8> punch{};
  punch[0] = static_cast<uint8_t>(kPunchMagic);
  punch[1] = static_cast<uint8_t>(kPunchMagic >> 8);
  punch[2] = static_cast<uint8_t>(kPunchMagic >> 16);
  punch[3] = static_cast<uint8_t>(kPunchMagic >> 24);
  punch[4] = 1;  // version
  std::array<uint8_t, 256> buf{};
  for (int attempt = 0; attempt < attempts; ++attempt) {
    socket.SendTo(peer, punch);
    const uint64_t deadline = SteadyMs() + static_cast<uint64_t>(timeout_ms);
    while (SteadyMs() < deadline) {
      Endpoint from{};
      const int n = socket.RecvFrom(buf, &from);
      if (n < 0) return false;
      if (n > 0 && from.ip == peer.ip && from.port == peer.port) return true;
      if (n == 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
  }
  return false;
}

}  // namespace pvz::net
