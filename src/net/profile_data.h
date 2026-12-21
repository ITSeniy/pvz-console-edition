#pragma once

#include "guest_memory.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <span>

namespace pvz::net {

// Xbox360PlayerInfo owns the prefix, including overlapped I/O, heap pointers
// and the last XUser result. Only the LawnPlayerInfo fields are transferable.
// See SyncPlayerData, SyncSummary and ResetPlayer in b006_profiles.cpp.
struct ProfileData {
  static constexpr uint32_t kBegin = 0x218;
  static constexpr uint32_t kEnd = 0xA04;
  std::array<uint8_t, kEnd - kBegin> bytes{};

  void Capture(const uint8_t* base, uint32_t player) {
    std::memcpy(bytes.data(), base + player + kBegin, bytes.size());
  }
  void Apply(uint8_t* base, uint32_t player) const {
    std::memcpy(base + player + kBegin, bytes.data(), bytes.size());
  }
};

inline bool ProfileIdle(uint8_t* base, uint32_t player) {
  if (!player || guest::Read(base, player) != 0x820C5620 ||
      guest::Read(base, player + 44) != 0 || guest::Read(base, player + 48) != 3) return false;
  const auto state = guest::Read(base, player + 56);
  return state == 0 || state == UINT32_MAX;
}

inline constexpr std::array<uint32_t, 3> kPvzProfileSettingIds = {
    0x63E83FFFu, 0x63E83FFEu, 0x63E83FFDu};
inline constexpr std::array<size_t, 3> kProfileSizes = {850, 1000, 160};

inline bool ValidProfileSection(size_t index, std::span<const uint8_t> bytes) {
  if (index >= kProfileSizes.size() || bytes.size() != kProfileSizes[index]) return false;
  return index != 0 || (bytes[0] == 0 && bytes[1] == 0 && bytes[2] == 0 && bytes[3] == 0x13);
}

}  // namespace pvz::net
