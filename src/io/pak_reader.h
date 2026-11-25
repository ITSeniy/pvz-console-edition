#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pvz::io {

// Normalizes asset paths from Xbox prefixes (`game:\`, `d:\`, `pvzsave:\`),
// converts `\` to `/`, collapses duplicate slashes, and strips leading slashes.
std::string NormalizeAssetPath(std::string_view path);

// Returns ASCII lowercase copy for case-insensitive lookups.
std::string LowerAscii(std::string_view s);

// Returns true when `data` starts with the Xbox XCTD container magic (0x0FF512ED).
bool IsXctdBuffer(std::span<const uint8_t> data);

// Decompresses an Xbox XCTD container into raw bytes.
bool DecompressXctd(std::span<const uint8_t> compressed,
                    std::vector<uint8_t>& out,
                    std::string* error = nullptr);

struct PakEntry {
  std::string normalized_name;
  std::string key;
  size_t offset = 0;
  uint32_t size = 0;
  uint64_t filetime = 0;
};

class PakArchive {
 public:
  bool LoadFromFile(const std::filesystem::path& path, std::string* error = nullptr);
  bool LoadFromBytes(std::vector<uint8_t> raw_or_pak, std::string* error = nullptr);

  const PakEntry* Find(std::string_view normalized_or_raw_path) const;
  std::span<const uint8_t> Bytes(const PakEntry& entry) const;

  const std::vector<uint8_t>& RawPakBytes() const { return data_; }
  const std::vector<PakEntry>& Entries() const { return entries_; }

 private:
  bool ParsePlainPak(std::string* error);

  std::vector<uint8_t> data_;
  std::vector<PakEntry> entries_;
  std::unordered_map<std::string, size_t> index_;
};

class PakMountSet {
 public:
  struct LookupResult {
    size_t archive_index = 0;
    size_t entry_index = 0;
    const PakEntry* entry = nullptr;
    std::span<const uint8_t> bytes;
  };

  struct FindEntry {
    std::string name;
    bool is_directory = false;
    uint32_t size = 0;
    uint64_t filetime = 0;
  };

  bool Mount(const std::filesystem::path& pak_path, std::string* error = nullptr);
  void Clear();

  std::optional<LookupResult> Find(std::string_view path) const;
  std::vector<FindEntry> FindMatching(std::string_view pattern) const;
  size_t ArchiveCount() const { return archives_.size(); }

 private:
  struct MountedArchive {
    std::string source_key;
    PakArchive archive;
  };
  std::vector<MountedArchive> archives_;
};

}  // namespace pvz::io
