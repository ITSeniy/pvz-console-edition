#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace pvz::net {

inline constexpr uint32_t kDefaultAppGlobalAddr = 0x82D0BC88u;
inline constexpr uint32_t kDefaultRngAddr = 0x828924E8u;

// Fast allocation-free 64-bit FNV-1a hash of the live deterministic game state:
// LawnApp (game_mode, game_scene), MT19937 (625 words), Board (paused, sun, sun_p2,
// live slots of plants/zombies/projectiles/coins), GamepadControls P1/P2
// (user_index, cursor_x/y, state, selected_packet).
uint64_t ComputeNetStateHash(const uint8_t* base);

// Testable variant that bounds-checks all reads against a synthetic guest buffer.
uint64_t ComputeNetStateHashBounded(const uint8_t* base, size_t memory_size,
                                    uint32_t app_global_addr = kDefaultAppGlobalAddr,
                                    uint32_t rng_addr = kDefaultRngAddr);

// Writes a diagnostic JSON dump in the state_dump.cpp schema for a detected desync.
bool WriteNetDesyncDump(const uint8_t* base, uint32_t tick, uint64_t local_hash,
                        uint64_t remote_hash, const std::string& path,
                        size_t memory_size = 0,
                        uint32_t app_global_addr = kDefaultAppGlobalAddr,
                        uint32_t rng_addr = kDefaultRngAddr);

}  // namespace pvz::net
