#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include <span>

namespace pvz::io {
// Xbox SaveGame v8. SyncBytes prefixes each raw region with its LE size.
// Board::Board (8212C540) registers [473,22610) as the first region.
// LawnApp::UpdatePlayerProfile (821A5568) reads the level at Board + 21988.
inline uint32_t SavedAdventureLevel(std::span<const uint8_t> payload) {
  constexpr size_t start = 473, end = 22610, level = 21988;
  constexpr size_t data = 4 + 12 + 4;
  if (payload.size() < data + end - start) return 0;
  auto word = [&](size_t offset) {
    uint32_t n;
    std::memcpy(&n, payload.data() + offset, sizeof(n));
    return std::byteswap(n);
  };
  if (word(0) != std::byteswap(12u) || word(4) != 0xFEEDDEAD || word(8) != 8 ||
      word(16) != std::byteswap(uint32_t(end - start))) return 0;
  return word(data + level - start);
}

inline bool StaleAdventureBoard(uint32_t current, uint32_t flags, uint32_t saved) {
  if (!current || current > 50 || !saved || saved > 50) return false;
  // Keep the original recovery of a more advanced first-run save. Once the
  // boss has been beaten, a higher number can belong to the previous run.
  return saved < current || ((flags & 1u) && saved > current);
}
}  // namespace pvz::io
