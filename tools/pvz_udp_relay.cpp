// T38: standalone UDP relay for PvZ network play when hole punching fails
// (symmetric NAT on both sides). Listens on one UDP port, forwards datagrams
// between a registered host and a client. Either role may arrive first.
//
// Usage: pvz-udp-relay <listen_port> <token> [--peer a.b.c.d:port]...
// Optional --peer entries reserve seats for specific source endpoints.
#include <array>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
#define CLOSE_SOCKET closesocket
#define LAST_ERROR WSAGetLastError()
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
#define INVALID_SOCKET (-1)
#define CLOSE_SOCKET ::close
#define LAST_ERROR errno
#endif

namespace {

constexpr uint8_t kRelayVersion = 1;
// Frame: 'PVZR' + ver + token_len + token + payload.
constexpr uint32_t kRelayMagic = 0x525A5650;  // 'PVZR' little-endian

uint64_t NowMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <listen_port> <token> [--peer a.b.c.d:port]...\n", argv[0]);
    return 2;
  }
  const uint16_t listen_port = static_cast<uint16_t>(std::strtoul(argv[1], nullptr, 10));
  const std::string token = argv[2];
  if (listen_port == 0 || token.empty() || token.size() > 255) {
    std::fprintf(stderr, "invalid port or token\n");
    return 2;
  }
  std::vector<std::string> pinned_peers;
  for (int i = 3; i < argc; ++i) {
    if (std::strcmp(argv[i], "--peer") == 0 && i + 1 < argc) pinned_peers.emplace_back(argv[++i]);
  }

#ifdef _WIN32
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    std::fprintf(stderr, "WSAStartup failed\n");
    return 1;
  }
#endif
  SocketHandle sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock == INVALID_SOCKET) {
    std::fprintf(stderr, "socket failed (%d)\n", LAST_ERROR);
    return 1;
  }
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(listen_port);
  addr.sin_addr.s_addr = INADDR_ANY;
  if (::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    std::fprintf(stderr, "bind failed (%d)\n", LAST_ERROR);
    return 1;
  }
  std::fprintf(stderr, "pvz-udp-relay: listening on UDP %u, token set (%zu peers pinned)\n",
               listen_port, pinned_peers.size());

  // Parse pinned peers (optional, for a relay behind a strict firewall).
  struct Peer {
    sockaddr_in addr{};
    uint64_t last_seen_ms = 0;
    bool present = false;
  };
  Peer peers[2];
  std::vector<sockaddr_in> reserved;
  for (const auto& peer : pinned_peers) {
    const auto colon = peer.find_last_of(':');
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    char* end = nullptr;
    const auto port = std::strtoul(peer.c_str() + (colon == std::string::npos ? 0 : colon + 1), &end, 10);
    if (reserved.size() == 2 || colon == std::string::npos || *end || !port || port > 65535 ||
        inet_pton(AF_INET, peer.substr(0, colon).c_str(), &endpoint.sin_addr) != 1) {
      std::fprintf(stderr, "invalid --peer endpoint or too many peers\n");
      return 2;
    }
    endpoint.sin_port = htons(static_cast<uint16_t>(port));
    reserved.push_back(endpoint);
  }
  auto same_addr = [](const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_family == b.sin_family && a.sin_port == b.sin_port &&
           a.sin_addr.s_addr == b.sin_addr.s_addr;
  };

  std::array<uint8_t, 2048> buf{};
  while (true) {
    sockaddr_in from{};
#ifdef _WIN32
    int from_len = sizeof(from);
#else
    socklen_t from_len = sizeof(from);
#endif
    const int n = ::recvfrom(sock, reinterpret_cast<char*>(buf.data()),
                             static_cast<int>(buf.size()), 0,
                             reinterpret_cast<sockaddr*>(&from), &from_len);
    if (n < 0) {
      const auto error = LAST_ERROR;
#ifdef _WIN32
      if (error == WSAECONNRESET || error == WSAEMSGSIZE || error == WSAEINTR) continue;
#else
      if (error == EINTR || error == ECONNREFUSED) continue;
#endif
      break;
    }
    // Parse and verify the token header.
    if (n < 6) continue;
    const uint32_t magic = static_cast<uint32_t>(buf[0]) | (uint32_t(buf[1]) << 8) |
                           (uint32_t(buf[2]) << 16) | (uint32_t(buf[3]) << 24);
    if (magic != kRelayMagic || buf[4] != kRelayVersion) continue;
    const uint8_t token_len = buf[5];
    if (token_len != token.size() || n < 6 + token_len) continue;
    if (std::memcmp(buf.data() + 6, token.data(), token_len) != 0) continue;

    const auto* payload = buf.data() + 6 + token_len;
    const int size = n - 6 - token_len;
    const bool reg = size == 4 && std::memcmp(payload, "REG", 4) == 0;
    const bool packet = size >= 5 && std::memcmp(payload, "PVZN", 4) == 0;
    const bool unregister = size == 4 && std::memcmp(payload, "UNR", 4) == 0;
    if (!reg && !packet && !unregister) continue;
    const bool hello = packet && payload[4] == 1;
    const bool bye = size == 6 && payload[4] == 7;
    const auto now = NowMs();
    for (auto& peer : peers) {
      if (peer.present && now - peer.last_seen_ms >= 30000) peer = {};
    }

    int slot = -1;
    for (int i = 0; i < 2; ++i) {
      if (peers[i].present && same_addr(peers[i].addr, from)) {
        slot = i;
        break;
      }
    }
    if (unregister) {
      if (slot >= 0) peers[slot] = {};
      continue;
    }
    if (slot < 0) {
      // Late input and duplicate BYEs cannot claim a seat in a new match.
      if (!reg && !hello) continue;
      slot = reg ? 0 : 1;
      if (peers[slot].present) continue;
      size_t seats_needed = 0;
      for (const auto& addr : reserved) {
        if (!same_addr(addr, from) && !same_addr(addr, peers[1 - slot].addr)) ++seats_needed;
      }
      if (seats_needed > (peers[1 - slot].present ? 0u : 1u)) continue;
      peers[slot] = {from, now, true};
      std::fprintf(stderr, "pvz-udp-relay: peer %d joined (%s:%u)\n", slot,
                   inet_ntoa(from.sin_addr), ntohs(from.sin_port));
    }
    peers[slot].last_seen_ms = now;
    if (reg) continue;

    const int other = 1 - slot;
    // The receiving session closes without sending its own BYE. Release
    // both endpoints and preserve the redundant final datagram.
    if (peers[other].present) {
      for (int copy = 0; copy < (bye ? 2 : 1); ++copy) {
        const int sent = ::sendto(sock, reinterpret_cast<const char*>(buf.data()), n, 0,
                                  reinterpret_cast<const sockaddr*>(&peers[other].addr),
                                  sizeof(peers[other].addr));
        if (sent < 0) {
          std::fprintf(stderr, "pvz-udp-relay: forward failed (%d)\n", LAST_ERROR);
        }
      }
    }
    if (bye) peers[0] = peers[1] = {};
  }
  CLOSE_SOCKET(sock);
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
