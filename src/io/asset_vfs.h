#pragma once

#include "io/pak_reader.h"

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pvz::io {

class AssetVfs {
 public:
  void Configure(std::filesystem::path game_data_root,
                 std::filesystem::path user_data_root,
                 std::filesystem::path exe_root);

  const std::filesystem::path& GameDataRoot() const { return game_data_root_; }
  const std::filesystem::path& UserDataRoot() const { return user_data_root_; }
  const std::filesystem::path& ExeRoot() const { return exe_root_; }

  PakMountSet& Paks() { return paks_; }
  const PakMountSet& Paks() const { return paks_; }

  // Case-insensitively resolves `relative_or_xbox_path` beneath `root`.
  std::optional<std::filesystem::path> ResolveCaseInsensitive(
      const std::filesystem::path& root,
      std::string_view relative_or_xbox_path) const;

  // Resolves read-only game or bundled executable assets (`game_data_root` then `exe_root`).
  std::optional<std::filesystem::path> ResolveGameFile(std::string_view path) const;

  // Resolves a path rooted in `user_data_root` (creating nothing on disk).
  std::filesystem::path ResolveUserPath(std::string_view path) const;

  // Reads bytes from mounted `.pak`s (when `check_pak` is true) or loose game files.
  std::optional<std::vector<uint8_t>> ReadFileBytes(std::string_view path,
                                                    bool check_pak = true) const;

  // Checks if `path` exists in mounted `.pak`s or as a loose file.
  bool FileExists(std::string_view path, bool check_pak = true) const;

  // Reads an exact host file into `out`.
  static bool ReadHostFile(const std::filesystem::path& file_path,
                           std::vector<uint8_t>& out);

  // Writes `data` atomically (`tmp` + `rename`) creating parent directories.
  static bool WriteHostFileAtomic(const std::filesystem::path& file_path,
                                  const void* data,
                                  size_t size);

  void InvalidateDirectoryCache();

  static AssetVfs& Global();

 private:
  std::filesystem::path game_data_root_;
  std::filesystem::path user_data_root_;
  std::filesystem::path exe_root_;
  PakMountSet paks_;

  mutable std::mutex cache_mutex_;
  // Map: lower(dir_path) -> (lower(child_name) -> actual child name).
  mutable std::unordered_map<std::string, std::unordered_map<std::string, std::string>> dir_cache_;
};

}  // namespace pvz::io
