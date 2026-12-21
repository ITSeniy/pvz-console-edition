#include "net/udp_socket.h"

#include <charconv>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace pvz::net {

namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;

bool EnsureWinsock() {
  static const bool initialized = [] {
    WSADATA data{};
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return initialized;
}

int LastSocketError() { return WSAGetLastError(); }
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;

bool EnsureWinsock() { return true; }
int LastSocketError() { return errno; }
#endif

NativeSocket ToNative(intptr_t handle) { return static_cast<NativeSocket>(handle); }
intptr_t FromNative(NativeSocket sock) { return static_cast<intptr_t>(sock); }

sockaddr_in ToSockAddr(const Endpoint& ep) {
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(ep.port);
  std::memcpy(&addr.sin_addr, ep.ip.data(), 4);
  return addr;
}

Endpoint FromSockAddr(const sockaddr_in& addr) {
  Endpoint ep{};
  std::memcpy(ep.ip.data(), &addr.sin_addr, 4);
  ep.port = ntohs(addr.sin_port);
  return ep;
}

}  // namespace

std::optional<Endpoint> ParseEndpoint(std::string_view text) {
  const auto colon = text.rfind(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 >= text.size()) {
    return std::nullopt;
  }
  const auto host = text.substr(0, colon);
  const auto port_str = text.substr(colon + 1);

  uint16_t port = 0;
  const auto [ptr, ec] = std::from_chars(port_str.data(), port_str.data() + port_str.size(), port);
  if (ec != std::errc{} || ptr != port_str.data() + port_str.size() || port == 0) {
    return std::nullopt;
  }

  Endpoint ep{};
  ep.port = port;
  if (host == "localhost") {
    ep.ip = {127, 0, 0, 1};
    return ep;
  }

  // Parse dotted IPv4 manually so it works without Winsock startup.
  size_t pos = 0;
  for (int octet = 0; octet < 4; ++octet) {
    const auto dot = (octet < 3) ? host.find('.', pos) : host.size();
    if (dot == std::string_view::npos || dot <= pos) return std::nullopt;
    const auto part = host.substr(pos, dot - pos);
    uint32_t value = 0;
    const auto [p, err] = std::from_chars(part.data(), part.data() + part.size(), value);
    if (err != std::errc{} || p != part.data() + part.size() || value > 255u) {
      return std::nullopt;
    }
    ep.ip[octet] = static_cast<uint8_t>(value);
    pos = dot + 1;
  }
  if (pos != host.size() + 1) return std::nullopt;
  return ep;
}

std::optional<Endpoint> ResolveEndpoint(std::string_view text) {
  if (auto parsed = ParseEndpoint(text); parsed) return parsed;
  const auto colon = text.rfind(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 >= text.size()) {
    return std::nullopt;
  }
  const std::string host(text.substr(0, colon));
  const auto port_str = text.substr(colon + 1);
  uint16_t port = 0;
  const auto [ptr, ec] =
      std::from_chars(port_str.data(), port_str.data() + port_str.size(), port);
  if (ec != std::errc{} || ptr != port_str.data() + port_str.size() || port == 0) {
    return std::nullopt;
  }
  if (!EnsureWinsock()) return std::nullopt;
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* res = nullptr;
  if (::getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
    return std::nullopt;
  }
  Endpoint ep{};
  bool found = false;
  for (addrinfo* cur = res; cur != nullptr; cur = cur->ai_next) {
    if (cur->ai_family == AF_INET && cur->ai_addrlen >= sizeof(sockaddr_in)) {
      const auto* sin = reinterpret_cast<const sockaddr_in*>(cur->ai_addr);
      const uint32_t addr = ntohl(sin->sin_addr.s_addr);
      ep.ip[0] = static_cast<uint8_t>((addr >> 24) & 0xFFu);
      ep.ip[1] = static_cast<uint8_t>((addr >> 16) & 0xFFu);
      ep.ip[2] = static_cast<uint8_t>((addr >> 8) & 0xFFu);
      ep.ip[3] = static_cast<uint8_t>(addr & 0xFFu);
      ep.port = port;
      found = true;
      break;
    }
  }
  ::freeaddrinfo(res);
  return found ? std::optional<Endpoint>(ep) : std::nullopt;
}

std::string FormatEndpoint(const Endpoint& ep) {
  return std::to_string(ep.ip[0]) + "." + std::to_string(ep.ip[1]) + "." +
         std::to_string(ep.ip[2]) + "." + std::to_string(ep.ip[3]) + ":" +
         std::to_string(ep.port);
}

UdpSocket::UdpSocket() : handle_(FromNative(kInvalidSocket)) {}

UdpSocket::~UdpSocket() { Close(); }

UdpSocket::UdpSocket(UdpSocket&& other) noexcept : handle_(other.handle_) {
  other.handle_ = FromNative(kInvalidSocket);
}

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    other.handle_ = FromNative(kInvalidSocket);
  }
  return *this;
}

bool UdpSocket::Bind(uint16_t port, std::string* error, bool reuse_address) {
  Close();
  if (!EnsureWinsock()) {
    if (error) *error = "WSAStartup failed";
    return false;
  }

  const NativeSocket sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock == kInvalidSocket) {
    if (error) *error = "socket() failed: " + std::to_string(LastSocketError());
    return false;
  }

  // Set non-blocking mode.
#ifdef _WIN32
  u_long non_blocking = 1;
  if (ioctlsocket(sock, FIONBIO, &non_blocking) != 0) {
    if (error) *error = "ioctlsocket(FIONBIO) failed: " + std::to_string(LastSocketError());
    closesocket(sock);
    return false;
  }
  // Suppress WSAECONNRESET from ICMP port unreachable on UDP sockets.
  BOOL new_behavior = FALSE;
  DWORD bytes_returned = 0;
  constexpr DWORD kSioUdpConnReset = IOC_IN | IOC_VENDOR | 12;
  WSAIoctl(sock, kSioUdpConnReset, &new_behavior, sizeof(new_behavior), nullptr, 0,
           &bytes_returned, nullptr, nullptr);
#else
  const int flags = fcntl(sock, F_GETFL, 0);
  if (flags < 0 || fcntl(sock, F_SETFL, flags | O_NONBLOCK) < 0) {
    if (error) *error = "fcntl(O_NONBLOCK) failed: " + std::to_string(LastSocketError());
    ::close(sock);
    return false;
  }
#endif

  // Only LAN discovery shares a port. A second host must not steal game packets.
  int enabled = 1;
  if (reuse_address) {
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
  }
#ifdef _WIN32
  else {
    setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
  }
#endif

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(port);
  if (::bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
    if (error) *error = "bind() failed: " + std::to_string(LastSocketError());
#ifdef _WIN32
    closesocket(sock);
#else
    ::close(sock);
#endif
    return false;
  }

  handle_ = FromNative(sock);
  return true;
}

bool UdpSocket::SetBroadcast(bool enable, std::string* error) {
  if (!IsOpen()) {
    if (error) *error = "socket not open";
    return false;
  }
  const int value = enable ? 1 : 0;
  if (setsockopt(ToNative(handle_), SOL_SOCKET, SO_BROADCAST,
                 reinterpret_cast<const char*>(&value), sizeof(value)) != 0) {
    if (error) *error = "setsockopt(SO_BROADCAST) failed: " + std::to_string(LastSocketError());
    return false;
  }
  return true;
}

void UdpSocket::Close() {
  if (!IsOpen()) return;
  const NativeSocket sock = ToNative(handle_);
  handle_ = FromNative(kInvalidSocket);
#ifdef _WIN32
  closesocket(sock);
#else
  ::close(sock);
#endif
}

bool UdpSocket::IsOpen() const { return ToNative(handle_) != kInvalidSocket; }

uint16_t UdpSocket::LocalPort() const {
  if (!IsOpen()) return 0;
  sockaddr_in addr{};
#ifdef _WIN32
  int len = sizeof(addr);
#else
  socklen_t len = sizeof(addr);
#endif
  if (getsockname(ToNative(handle_), reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
    return 0;
  }
  return ntohs(addr.sin_port);
}

bool UdpSocket::SendTo(const Endpoint& to, std::span<const uint8_t> data, std::string* error) {
  if (!IsOpen() || !to.IsValid()) {
    if (error) *error = "socket not open or invalid endpoint";
    return false;
  }
  const sockaddr_in addr = ToSockAddr(to);
  const auto sent = ::sendto(
      ToNative(handle_), reinterpret_cast<const char*>(data.data()),
#ifdef _WIN32
      static_cast<int>(data.size()),
#else
      data.size(),
#endif
      0, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
  if (sent < 0) {
    if (error) *error = "sendto() failed: " + std::to_string(LastSocketError());
    return false;
  }
  return static_cast<size_t>(sent) == data.size();
}

int UdpSocket::RecvFrom(std::span<uint8_t> buffer, Endpoint* from, std::string* error) {
  if (!IsOpen() || buffer.empty()) return -1;
  sockaddr_in addr{};
#ifdef _WIN32
  int addr_len = sizeof(addr);
  const int received = ::recvfrom(ToNative(handle_), reinterpret_cast<char*>(buffer.data()),
                                  static_cast<int>(buffer.size()), 0,
                                  reinterpret_cast<sockaddr*>(&addr), &addr_len);
  if (received == SOCKET_ERROR) {
    const int err = WSAGetLastError();
    if (err == WSAEWOULDBLOCK || err == WSAECONNRESET) return 0;
    if (error) *error = "recvfrom() failed: " + std::to_string(err);
    return -1;
  }
#else
  socklen_t addr_len = sizeof(addr);
  const ssize_t received = ::recvfrom(ToNative(handle_), buffer.data(), buffer.size(), 0,
                                      reinterpret_cast<sockaddr*>(&addr), &addr_len);
  if (received < 0) {
    const int err = errno;
    if (err == EAGAIN || err == EWOULDBLOCK || err == EINTR) return 0;
    if (error) *error = "recvfrom() failed: " + std::to_string(err);
    return -1;
  }
#endif
  if (from) *from = FromSockAddr(addr);
  return static_cast<int>(received);
}

std::optional<Endpoint> LocalIpv4() {
  if (!EnsureWinsock()) return std::nullopt;
  const NativeSocket sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
  if (sock == INVALID_SOCKET) return std::nullopt;
#else
  if (sock < 0) return std::nullopt;
#endif
  // A UDP connect() only sets the default destination/route, so this reports
  // the address LAN peers would see without sending a packet.
  sockaddr_in probe{};
  probe.sin_family = AF_INET;
  probe.sin_port = htons(9);
  probe.sin_addr.s_addr = htonl(0x0AFFFFFFu);  // 10.255.255.255
  ::connect(sock, reinterpret_cast<const sockaddr*>(&probe), sizeof(probe));
  sockaddr_in local{};
#ifdef _WIN32
  int len = sizeof(local);
#else
  socklen_t len = sizeof(local);
#endif
  std::optional<Endpoint> result;
  if (::getsockname(sock, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
    const auto ep = FromSockAddr(local);
    if (ep.ip != std::array<uint8_t, 4>{0, 0, 0, 0}) result = ep;
  }
#ifdef _WIN32
  closesocket(sock);
#else
  ::close(sock);
#endif
  return result;
}

bool UdpSocket::PollReadable(int timeout_ms) const {
  if (!IsOpen()) return false;
#ifdef _WIN32
  WSAPOLLFD pfd{};
  pfd.fd = ToNative(handle_);
  pfd.events = POLLRDNORM;
  const int res = WSAPoll(&pfd, 1, timeout_ms);
  return res > 0 && (pfd.revents & POLLRDNORM) != 0;
#else
  pollfd pfd{};
  pfd.fd = ToNative(handle_);
  pfd.events = POLLIN;
  const int res = ::poll(&pfd, 1, timeout_ms);
  return res > 0 && (pfd.revents & POLLIN) != 0;
#endif
}

}  // namespace pvz::net
