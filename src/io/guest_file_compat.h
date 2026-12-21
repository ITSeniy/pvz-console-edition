#pragma once

#include "guest_memory.h"

#include <charconv>
#include <cstdint>
#include <string_view>

namespace pvz::io {

// Only the stock NtQueryInformationFile dispatch lacks XCTD information.
// Preserve the guest query for other callers and custom file providers.
inline bool NeedsXctdHeaderProbe(uint8_t* base, uint32_t lr, uint32_t file) {
  if (lr != 0x822D15E4 || !file) return false;
  const auto table = guest::Read(base, file);
  return table && guest::Read(base, table + 32) == 0x8275A1EC;
}

// EraseFile -> DeleteFileA. These legacy names have no mounted device.
// StorageManager deletes actual saves separately through its container.
inline bool IsLegacySaveName(std::string_view path) {
  if (path.size() != 10 && path.size() != 11) return false;
  if (!path.starts_with("game_") || !path.ends_with(".dat")) return false;
  const auto slot = path.substr(5, path.size() - 9);
  if (slot.size() == 2 && slot.front() == '0') return false;
  unsigned index = 0;
  const auto end = slot.data() + slot.size();
  const auto result = std::from_chars(slot.data(), end, index);
  return result.ec == std::errc{} && result.ptr == end && index <= 0x5B;
}

}  // namespace pvz::io
