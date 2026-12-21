#pragma once

#include "guest_memory.h"

#include <cstdint>

namespace pvz::io {

// Only the stock NtQueryInformationFile dispatch lacks XCTD information.
// Preserve the guest query for other callers and custom file providers.
inline bool NeedsXctdHeaderProbe(uint8_t* base, uint32_t lr, uint32_t file) {
  if (lr != 0x822D15E4 || !file) return false;
  const auto table = guest::Read(base, file);
  return table && guest::Read(base, table + 32) == 0x8275A1EC;
}

}  // namespace pvz::io
