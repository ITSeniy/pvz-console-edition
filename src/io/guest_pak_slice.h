#pragma once

#include "guest_memory.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <utility>

namespace pvz::io {

// Xbox FClose (824B2630) deletes the PFILE itself. Keep both synthetic
// objects and the bytes in that same allocation, so closing the file also
// releases them. FRead (824B2708) follows record -> collection -> data.
template<class Allocate>
uint32_t OpenGuestPFile(uint8_t* base, std::span<const uint8_t> bytes, Allocate allocate) {
  constexpr uint32_t record_offset = 32;  // 24-byte PFILE plus padding
  constexpr uint32_t collection_offset = record_offset + 64;
  constexpr uint32_t data_offset = collection_offset + 64;
  if (bytes.size() > UINT32_MAX - data_offset) return 0;
  const auto size = static_cast<uint32_t>(bytes.size());
  const uint32_t file = allocate(data_offset + std::max(size, 1u));
  if (!file) return 0;
  const auto record = file + record_offset;
  const auto collection = file + collection_offset;
  std::memset(base + file, 0, data_offset);
  guest::Write(base, file, record);
  guest::Write(base, record, collection);
  guest::Write(base, record + 44, size);
  guest::Write(base, collection + 8, file + data_offset);
  if (size) std::memcpy(base + file + data_offset, bytes.data(), size);
  return file;
}

// Direct ReadFile returns a borrowed pointer without a close operation.
// Pin at most one buffer per mounted entry. Callers serialize access.
class GuestPakCache {
 public:
  template<class Upload>
  uint32_t GetOrUpload(size_t archive, size_t entry, Upload upload) {
    auto [it, inserted] = addresses_.try_emplace({archive, entry}, 0u);
    if (!inserted) return it->second;
    const auto address = upload();
    if (address) it->second = address;
    else addresses_.erase(it);
    return address;
  }

  size_t Size() const { return addresses_.size(); }

 private:
  std::map<std::pair<size_t, size_t>, uint32_t> addresses_;
};
}  // namespace pvz::io
