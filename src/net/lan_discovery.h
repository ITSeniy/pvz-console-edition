// T38: LAN game discovery. The host periodically announces its game with a UDP
// broadcast and answers unicast probes; a client collects announcements for a
// short window and lists the games. Wire format (little-endian):
//   magic 'PVZD' (4 bytes), proto_ver u8, packet type u8, game_port u16,
//   name_len u8, name bytes (UTF-8, trimmed to kMaxNameBytes).
// Types: 1 = announce, 2 = probe (payload-less request).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "udp_socket.h"

namespace pvz::net {

inline constexpr uint32_t kLanDiscoveryMagic = 0x445A5650;  // 'PVZD' little-endian
inline constexpr uint8_t kLanDiscoveryVersion = 1;
inline constexpr uint8_t kLanPacketAnnounce = 1;
inline constexpr uint8_t kLanPacketProbe = 2;
inline constexpr size_t kMaxLanNameBytes = 60;

struct LanGameInfo {
  Endpoint sender;       // where the announce came from (control endpoint)
  uint16_t game_port{};  // the UDP port the host's lockstep session listens on
  std::string name;
};

// Serializes an announce packet; returns an empty vector for oversized names.
std::vector<uint8_t> SerializeLanAnnounce(uint16_t game_port, std::string_view name);
// Serializes a probe packet (no payload beyond the fixed header).
std::vector<uint8_t> SerializeLanProbe();
// Parses an announce; false for probes, foreign packets and malformed input.
bool ParseLanAnnounce(std::span<const uint8_t> data, LanGameInfo* out);
bool ParseLanProbe(std::span<const uint8_t> data);

// Host side: answers probes and broadcasts announces until Stop.
class LanAdvertiser {
 public:
  ~LanAdvertiser();
  LanAdvertiser() = default;
  LanAdvertiser(const LanAdvertiser&) = delete;
  LanAdvertiser& operator=(const LanAdvertiser&) = delete;

  bool Start(uint16_t game_port, std::string name, uint16_t announce_port,
             std::string* error = nullptr);
  void Stop();
  bool IsRunning() const { return socket_.IsOpen(); }
  uint16_t AnnouncePort() const { return socket_.LocalPort(); }

  // Sends a broadcast announce when due and answers unicast probes.
  // Call every frame or from a timer (a few times per second is enough).
  void Tick();

 private:
  UdpSocket socket_;
  uint16_t game_port_ = 0;
  std::string name_;
  uint64_t next_broadcast_ms_ = 0;
};

// Client side: listens for announces (broadcast and unicast probes) and can
// send a unicast probe to a specific endpoint (a LAN broadcast address or a
// known host for tests).
class LanDiscovery {
 public:
  ~LanDiscovery();
  LanDiscovery() = default;
  LanDiscovery(const LanDiscovery&) = delete;
  LanDiscovery& operator=(const LanDiscovery&) = delete;

  bool Start(uint16_t announce_port, std::string* error = nullptr);
  void Stop();
  bool IsRunning() const { return socket_.IsOpen(); }

  // Sends one unicast probe (used for directed queries and loopback tests).
  bool SendProbe(const Endpoint& to, std::string* error = nullptr);

  // Drains the socket for up to listen_ms and returns the deduplicated games
  // heard (a game heard again replaces its older entry).
  std::vector<LanGameInfo> Poll(int listen_ms);

 private:
  struct Key {
    std::array<uint8_t, 4> ip{};
    uint16_t port{};
    bool operator==(const Key& other) const = default;
  };
  UdpSocket socket_;
  std::vector<LanGameInfo> games_;
};

}  // namespace pvz::net
