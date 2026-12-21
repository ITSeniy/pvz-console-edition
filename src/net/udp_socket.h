#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace pvz::net {

struct Endpoint {
  std::array<uint8_t, 4> ip{0, 0, 0, 0};
  uint16_t port = 0;

  bool operator==(const Endpoint& other) const = default;
  bool IsValid() const { return port != 0; }
};

std::optional<Endpoint> ParseEndpoint(std::string_view text);
// Parses ip:port or resolves a DNS hostname:port (IPv4).
std::optional<Endpoint> ResolveEndpoint(std::string_view text);
std::string FormatEndpoint(const Endpoint& ep);
// Best-effort local IPv4 address usable by LAN peers (route probe, no packets).
std::optional<Endpoint> LocalIpv4();

class UdpSocket {
 public:
  UdpSocket();
  ~UdpSocket();

  UdpSocket(const UdpSocket&) = delete;
  UdpSocket& operator=(const UdpSocket&) = delete;
  UdpSocket(UdpSocket&& other) noexcept;
  UdpSocket& operator=(UdpSocket&& other) noexcept;

  bool Bind(uint16_t port, std::string* error = nullptr, bool reuse_address = false);
  // Enables SO_BROADCAST for LAN discovery announcements. No-op on failure.
  bool SetBroadcast(bool enable, std::string* error = nullptr);
  void Close();
  bool IsOpen() const;
  uint16_t LocalPort() const;

  bool SendTo(const Endpoint& to, std::span<const uint8_t> data, std::string* error = nullptr);

  // Returns >0 bytes received, 0 if no packet available (non-blocking), or -1 on error.
  int RecvFrom(std::span<uint8_t> buffer, Endpoint* from, std::string* error = nullptr);

  // Returns true if the socket is readable within timeout_ms.
  bool PollReadable(int timeout_ms) const;

 private:
  intptr_t handle_ = -1;
};

}  // namespace pvz::net
