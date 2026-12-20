// T38: NAT traversal for internet play. Two pieces:
// 1. STUN (RFC 5389) binding over the game's UDP socket: sends a Binding
//    Request to a server, parses XOR-MAPPED-ADDRESS and reports the public
//    endpoint the peer should target.
// 2. UDP hole punching: both peers repeatedly send small PUNCH packets to
//    each other's (STUN-learned) public endpoints until one gets through;
//    the first inbound packet from the peer completes the punch.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <stop_token>
#include <string>

#include "udp_socket.h"

namespace pvz::net {

inline constexpr uint16_t kStunDefaultPort = 3478;
// Punch packet: 'PVZP' + version. Any packet from the peer completes a punch;
// this one is cheap and unambiguous for logging and negative tests.
inline constexpr uint32_t kPunchMagic = 0x505A5650;  // 'PVZP' little-endian

// RFC 5389 magic cookie and the Binding Request / Success Response types.
inline constexpr uint32_t kStunMagicCookie = 0x2112A442;
inline constexpr uint16_t kStunBindingRequest = 0x0001;
inline constexpr uint16_t kStunBindingResponse = 0x0101;
inline constexpr uint16_t kStunAttrXorMappedAddress = 0x0020;

struct StunResult {
  Endpoint mapped;  // public endpoint as seen by the STUN server
  bool ok = false;
  std::string error;
};

// Builds a minimal Binding Request (header + magic cookie + 12-byte txid).
std::array<uint8_t, 20> BuildStunBindingRequest(std::array<uint8_t, 12> txid);

// Parses a Binding Success Response and extracts XOR-MAPPED-ADDRESS.
// `txid` must match the request; mismatches are rejected.
bool ParseStunBindingResponse(std::span<const uint8_t> data,
                              const std::array<uint8_t, 12>& txid, Endpoint* mapped);

// Sends one Binding Request from `socket` (must be bound to local_port's
// socket) and waits up to timeout_ms for the response. Retries once per
// attempt. `socket` must already be bound.
StunResult StunQuery(UdpSocket& socket, const Endpoint& stun_server, int timeout_ms = 1500,
                     int attempts = 2, std::stop_token stop = {});

// Sends a PUNCH packet to `peer` and waits for any inbound packet from it.
// Returns true as soon as anything arrives from `peer` (the hole is open),
// false after the attempts are exhausted.
bool UdpPunch(UdpSocket& socket, const Endpoint& peer, int attempts = 8,
              int timeout_ms = 250);

}  // namespace pvz::net
