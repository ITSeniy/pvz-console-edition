#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "mouse_input.h"

namespace pvz::net {

inline constexpr uint32_t kNetMagic = 0x50565A4Eu;  // 'PVZN'
inline constexpr uint16_t kNetProtocolVersion = 2u;
inline constexpr uint16_t kDefaultNetPort = 27015u;
inline constexpr uint16_t kDefaultDiscoveryPort = 27016u;
inline constexpr size_t kMaxRedundancyWindow = 6u;
inline constexpr size_t kMaxMouseEventsPerTick = 16u;
inline constexpr size_t kMaxUdpPacketBytes = 1400u;

enum class PacketType : uint8_t {
  Hello = 1,
  Welcome = 2,
  TickInput = 3,
  StateHash = 4,
  Ping = 5,
  Pong = 6,
  Bye = 7,
  // T38: host -> client, sent once after the Welcome and again when the
  // host's unlocks change mid-session (e.g. new minigame unlocked).
  HostUnlockSnapshot = 8,
};

struct NetGamepadState {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;

  bool operator==(const NetGamepadState& other) const = default;
};

struct NetMouseEvent {
  uint8_t kind = 0;     // pvz::MouseEventKind
  uint8_t flags = 0;    // bit 0: has_point, bit 1: down
  int8_t click = 0;     // -1, 0, 1, 2
  uint8_t reason = 0;   // pvz::MouseCancelReason
  uint32_t x_bits = 0;  // IEEE-754 float bits
  uint32_t y_bits = 0;  // IEEE-754 float bits
  int16_t delta = 0;

  static constexpr uint8_t kFlagHasPoint = 1u << 0;
  static constexpr uint8_t kFlagDown = 1u << 1;

  bool operator==(const NetMouseEvent& other) const = default;
};

NetMouseEvent ToNetMouseEvent(const pvz::MouseInputEvent& ev);
pvz::MouseInputEvent FromNetMouseEvent(const NetMouseEvent& ev);

struct NetTickInput {
  static constexpr uint8_t kFlagPcCursorMode = 1u << 0;

  uint32_t tick = 0;
  NetGamepadState gamepad{};
  uint8_t flags = kFlagPcCursorMode;
  std::vector<NetMouseEvent> mouse_events;

  bool operator==(const NetTickInput& other) const = default;
};

struct PktHello {
  uint16_t proto_ver = kNetProtocolVersion;
  std::array<uint8_t, 32> xex_sha256{};
  uint32_t client_nonce = 0;
  uint32_t unlock_flags = 0;

  bool operator==(const PktHello& other) const = default;
};

struct PktWelcome {
  uint16_t proto_ver = kNetProtocolVersion;
  std::array<uint8_t, 32> xex_sha256{};
  uint32_t session_seed = 0;
  uint32_t clock_epoch = 0;
  uint8_t input_delay = 3;
  uint16_t hash_interval = 10;
  uint8_t cursor_mode = 1;  // 1 = pc, 0 = console
  uint32_t unlock_flags = 0;
  uint8_t accepted = 1;

  bool operator==(const PktWelcome& other) const = default;
};

struct PktTickInput {
  uint8_t player_slot = 0;  // 0 = Host (P1), 1 = Client (P2)
  uint32_t ack_tick = 0;
  uint32_t base_tick = 0;
  std::vector<NetTickInput> inputs;

  bool operator==(const PktTickInput& other) const = default;
};

struct PktStateHash {
  uint32_t tick = 0;
  uint64_t state_hash = 0;

  bool operator==(const PktStateHash& other) const = default;
};

struct PktPing {
  uint32_t seq = 0;
  uint64_t timestamp_us = 0;

  bool operator==(const PktPing& other) const = default;
};

struct PktPong {
  uint32_t seq = 0;
  uint64_t timestamp_us = 0;

  bool operator==(const PktPong& other) const = default;
};

struct PktBye {
  uint8_t reason = 0;

  bool operator==(const PktBye& other) const = default;
};

// T38: host's unlock state, applied temporarily on the client in guest RAM so
// both players see the exact same unlocked plants, seed slots, shop upgrades,
// minigames, Co-op and Versus levels without overwriting the client's disk save.
// Covers the entire LawnPlayerInfo body (+0x030..+0x9EB, 2491 bytes) split into
// 2 UDP-friendly chunks (<= 1280 bytes each).
struct PktHostUnlockSnapshot {
  static constexpr size_t kProfileOffset = 0x030u;
  static constexpr size_t kProfileTotalSize = 0x9EBu - 0x030u;  // 2491 bytes
  static constexpr size_t kMaxChunkBytes = 1280u;

  uint64_t award_flags = 0;       // award/achievement flag bits
  uint64_t minigame_flags = 0;    // unlocked minigames
  uint64_t puzzle_flags = 0;      // unlocked puzzle levels
  uint32_t levels_adventure = 0;  // highest completed adventure level
  uint32_t shop_items = 0;        // purchased shop item bits
  uint32_t seed_slots = 0;        // purchased seed slot count
  uint8_t full_version = 1;       // host is a validated full edition
  uint8_t has_profile_blocks = 0; // 1 = chunk_data carries LawnPlayerInfo slice
  uint8_t chunk_index = 0;        // 0-based chunk index
  uint8_t chunk_count = 1;        // total chunks (1 or 2)
  std::vector<uint8_t> chunk_data;

  bool operator==(const PktHostUnlockSnapshot& other) const = default;
};

std::vector<uint8_t> SerializeHostUnlockSnapshot(const PktHostUnlockSnapshot& pkt);
bool DeserializeHostUnlockSnapshot(std::span<const uint8_t> data, PktHostUnlockSnapshot* out);

bool ParseHexSha256(std::string_view hex, std::array<uint8_t, 32>* out);

std::vector<uint8_t> SerializeHello(const PktHello& pkt);
std::vector<uint8_t> SerializeWelcome(const PktWelcome& pkt);
// The newest complete ticks go first. If requested, prefix_count reports
// how many older ticks remain for the next datagram.
std::vector<uint8_t> SerializeTickInput(const PktTickInput& pkt, size_t relay_overhead = 0,
                                        size_t* prefix_count = nullptr);
// Preserve edges even if more than one tick of events arrives between updates.
void QueueMouseInput(std::vector<NetMouseEvent>& queue, const NetMouseEvent& event);
std::vector<uint8_t> SerializeStateHash(const PktStateHash& pkt);
std::vector<uint8_t> SerializePing(const PktPing& pkt);
std::vector<uint8_t> SerializePong(const PktPong& pkt);
std::vector<uint8_t> SerializeBye(const PktBye& pkt);

bool DeserializeHeader(std::span<const uint8_t> data, PacketType* out_type);bool DeserializeHello(std::span<const uint8_t> data, PktHello* out);
bool DeserializeWelcome(std::span<const uint8_t> data, PktWelcome* out);
bool DeserializeTickInput(std::span<const uint8_t> data, PktTickInput* out);
bool DeserializeStateHash(std::span<const uint8_t> data, PktStateHash* out);
bool DeserializePing(std::span<const uint8_t> data, PktPing* out);
bool DeserializePong(std::span<const uint8_t> data, PktPong* out);
bool DeserializeBye(std::span<const uint8_t> data, PktBye* out);

// T38: pvz-udp-relay framing ('PVZR' + ver + token_len + token + payload),
// matching tools/pvz_udp_relay.cpp. Both ends of a relayed session wrap
// outgoing and unwrap incoming datagrams with these.
std::vector<uint8_t> WrapRelayFrame(std::string_view token, std::span<const uint8_t> payload);
// Returns the payload span when `data` is a valid relay frame for `token`;
// an empty span otherwise.
std::span<const uint8_t> UnwrapRelayFrame(std::span<const uint8_t> data,
                                          std::string_view token);

}  // namespace pvz::net
