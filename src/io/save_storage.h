#pragma once

#include "io/asset_vfs.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pvz::io {

inline constexpr uint32_t kTitleId = 0x584109FFu;
inline constexpr uint32_t kContentTypeSavedGame = 1u;
inline constexpr uint32_t kProfileSettingSummary = 0x63E83FFFu;
inline constexpr uint32_t kProfileSettingStats = 0x63E83FFEu;
inline constexpr uint32_t kProfileSettingExtra = 0x63E83FFDu;
inline constexpr uint32_t kSaveMinFileBytes = 22187u;
inline constexpr size_t kContentHeaderSize = 328u;
inline constexpr std::string_view kDefaultOfflineXuid = "B13EBABEBABEBABE";
inline constexpr std::string_view kSaveContainerName = "pvz_savegame.dat";
inline constexpr std::string_view kSaveGameFileName = "game_0.dat";
inline constexpr std::string_view kThumbnailFileName = "__thumbnail.png";
inline constexpr std::u16string_view kDefaultSaveDisplayName = u"PLANTS VS. ZOMBIES";

enum class SaveLoadStatus {
  kOk = 0,
  kNotFound = 1,
  kIoError = 2,
  kCorrupt = 3,
};

// Computes 20-byte SHA-1 digest using pvz::PortableHasher.
std::array<uint8_t, 20> ComputeSha1(std::span<const uint8_t> data);

// Builds a 328-byte Xenia/XAM XCONTENT_AGGREGATE_DATA header (`pvz_savegame.dat.header`).
std::array<uint8_t, kContentHeaderSize> BuildContentHeader328(
    std::u16string_view display_name = kDefaultSaveDisplayName,
    std::string_view file_name = kSaveContainerName,
    uint32_t device_id = 1u,
    uint32_t content_type = kContentTypeSavedGame,
    uint32_t title_id = kTitleId,
    uint64_t xuid = 0u);

class SaveStorage {
 public:
  explicit SaveStorage(const AssetVfs& vfs) : vfs_(vfs) {}

  std::filesystem::path ProfileDir() const;
  std::filesystem::path ProfileSettingWritePath(uint32_t setting_id) const;
  std::filesystem::path SaveContainerDir() const;
  std::filesystem::path SaveFileWritePath(
      std::string_view save_file_name = kSaveGameFileName) const;
  std::filesystem::path ThumbnailWritePath() const;
  std::filesystem::path HeaderWritePath() const;

  static std::string FormatSettingIdHex(uint32_t setting_id);

  // Reads an arbitrary title profile setting blob (e.g. 63E83FFF/E/D).
  // Returns true + populates `out_bytes` if found on disk, or false if absent.
  bool ReadProfileSetting(uint32_t setting_id, std::vector<uint8_t>& out_bytes) const;

  struct ProfileBlock {
    uint32_t id;
    std::span<const uint8_t> bytes;
  };
  bool WriteProfileSettings(std::span<const ProfileBlock> blocks) const;

  // Atomically writes a profile setting blob (or empty blob to clear).
  bool WriteProfileSetting(uint32_t setting_id, std::span<const uint8_t> bytes) const;

  // Writes `<save_file_name>` (default `game_0.dat`: 20-byte SHA-1 prefix + payload),
  // optional `__thumbnail.png`, and the 328-byte Xenia `pvz_savegame.dat.header`.
  bool WriteSaveGame(std::span<const uint8_t> payload,
                     std::span<const uint8_t> thumbnail_bytes = {},
                     std::u16string_view display_name = kDefaultSaveDisplayName,
                     uint32_t device_id = 1u,
                     std::string_view save_file_name = kSaveGameFileName) const;

  // Reads `<save_file_name>`, checks >= kSaveMinFileBytes and 20-byte SHA-1 integrity,
  // and writes payload ([20..EOF]) into `out_payload`.
  bool ReadSaveGame(std::vector<uint8_t>& out_payload,
                    SaveLoadStatus* out_status = nullptr,
                    std::string_view save_file_name = kSaveGameFileName) const;

  // Deletes a specific `<save_file_name>` inside the container; if `delete_container`
  // is true, also deletes `__thumbnail.png`, container dir (if empty), and `.header`.
  bool DeleteSaveGame(std::string_view save_file_name = kSaveGameFileName,
                      bool delete_container = true) const;

 private:
  const AssetVfs& vfs_;
};

}  // namespace pvz::io
