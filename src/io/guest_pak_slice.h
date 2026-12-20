#pragma once

#include <algorithm>
#include <cstdint>

namespace pvz::io {
struct GuestPakSlice {
  uint32_t data_addr = 0;
  uint32_t size = 0;
  uint32_t pak_collection_addr = 0;
  uint32_t pak_record_addr = 0;
};

// PFILE borrows these allocations from the cache. Publish only complete
// slices so a transient failure can be retried on the next open.
template<class AllocateData, class AllocateMetadata, class Free>
GuestPakSlice AllocateGuestPakSlice(uint32_t size, AllocateData data, AllocateMetadata metadata,
                                    Free release) {
  const auto buffer = data(std::max(size, 1u));
  if (!buffer) return {};
  const auto collection = metadata();
  const auto record = collection ? metadata() : 0u;
  if (!record) {
    if (collection) release(collection);
    release(buffer);
    return {};
  }
  return {buffer, size, collection, record};
}
}  // namespace pvz::io
