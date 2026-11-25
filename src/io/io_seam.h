#pragma once

#include <cstdint>
#include <filesystem>

namespace pvz::io {

struct IoSeamStats {
  uint64_t pak_mounts = 0;
  uint64_t pak_read_file_hits = 0;
  uint64_t pak_read_file_misses = 0;
  uint64_t pak_fopen_hits = 0;
  uint64_t pak_fopen_misses = 0;
  uint64_t pak_find_ops = 0;
  uint64_t loose_reads = 0;
  uint64_t file_exists_checks = 0;
  uint64_t mkdir_ops = 0;
  uint64_t profile_reads = 0;
  uint64_t profile_writes = 0;
  uint64_t save_writes = 0;
  uint64_t save_loads = 0;
  uint64_t save_deletes = 0;
  uint64_t device_selectors = 0;
  uint64_t license_checks = 0;
  uint64_t xdk_bypasses = 0;
};

void ConfigureIoSeamRoots(const std::filesystem::path& game_data_root,
                          const std::filesystem::path& user_data_root,
                          const std::filesystem::path& exe_root);
void ShutdownIoSeam();
bool NativeIoEnabled();
IoSeamStats SnapshotIoSeamStats();

}  // namespace pvz::io
