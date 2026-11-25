#include "io/save_storage.h"

#include "portable_hash.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <system_error>

namespace pvz::io {

namespace {

void WriteBe32(uint8_t* dst, uint32_t v) {
  dst[0] = uint8_t((v >> 24) & 0xFFu);
  dst[1] = uint8_t((v >> 16) & 0xFFu);
  dst[2] = uint8_t((v >> 8) & 0xFFu);
  dst[3] = uint8_t(v & 0xFFu);
}

void WriteBe64(uint8_t* dst, uint64_t v) {
  WriteBe32(dst, uint32_t(v >> 32));
  WriteBe32(dst + 4, uint32_t(v & 0xFFFFFFFFu));
}

void WriteBe16(uint8_t* dst, uint16_t v) {
  dst[0] = uint8_t((v >> 8) & 0xFFu);
  dst[1] = uint8_t(v & 0xFFu);
}

}  // namespace

std::array<uint8_t, 20> ComputeSha1(std::span<const uint8_t> data) {
  pvz::PortableHasher hasher(pvz::HashAlgorithm::kSha1);
  if (!data.empty()) {
    hasher.Update(data.data(), data.size());
  }
  const auto digest = hasher.Digest();
  std::array<uint8_t, 20> out{};
  const size_t copy_len = std::min<size_t>(out.size(), digest.size());
  std::memcpy(out.data(), digest.data(), copy_len);
  return out;
}

std::array<uint8_t, kContentHeaderSize> BuildContentHeader328(
    std::u16string_view display_name,
    std::string_view file_name,
    uint32_t device_id,
    uint32_t content_type,
    uint32_t title_id,
    uint64_t xuid) {
  // Matches rex::system::xam::XCONTENT_AGGREGATE_DATA (0x148 = 328 bytes):
  //   0x000: be32 device_id
  //   0x004: be32 content_type
  //   0x008: be16 display_name[128] (256 bytes)
  //   0x108: char file_name[42] + padding[2] (44 bytes -> total 0x134)
  //   0x134: 4 bytes alignment padding before be64 xuid
  //   0x138: be64 xuid
  //   0x140: be32 title_id
  //   0x144: 4 bytes tail struct padding
  std::array<uint8_t, kContentHeaderSize> hdr{};
  WriteBe32(hdr.data() + 0x000, device_id);
  WriteBe32(hdr.data() + 0x004, content_type);

  const size_t disp_count = std::min<size_t>(display_name.size(), 127u);
  for (size_t i = 0; i < disp_count; ++i) {
    WriteBe16(hdr.data() + 0x008 + i * 2u, uint16_t(display_name[i]));
  }

  const size_t file_count = std::min<size_t>(file_name.size(), 42u);
  if (file_count > 0) {
    std::memcpy(hdr.data() + 0x108, file_name.data(), file_count);
  }

  WriteBe64(hdr.data() + 0x138, xuid);
  WriteBe32(hdr.data() + 0x140, title_id);
  return hdr;
}

std::string SaveStorage::FormatSettingIdHex(uint32_t setting_id) {
  char buf[16]{};
  std::snprintf(buf, sizeof(buf), "%08X", setting_id);
  return std::string(buf);
}

std::filesystem::path SaveStorage::ProfileDir() const {
  return vfs_.UserDataRoot() / "584109FF" / "profile" / "User";
}

std::filesystem::path SaveStorage::ProfileSettingWritePath(uint32_t setting_id) const {
  return ProfileDir() / FormatSettingIdHex(setting_id);
}

std::filesystem::path SaveStorage::SaveContainerDir() const {
  return vfs_.UserDataRoot() / kDefaultOfflineXuid / "584109FF" / "00000001" / kSaveContainerName;
}

static std::string SanitizeSaveFileName(std::string_view raw) {
  std::string norm = NormalizeAssetPath(raw);
  if (const size_t slash = norm.rfind('/'); slash != std::string::npos) {
    norm.erase(0, slash + 1);
  }
  return norm.empty() ? std::string(kSaveGameFileName) : norm;
}

std::filesystem::path SaveStorage::SaveFileWritePath(std::string_view save_file_name) const {
  return SaveContainerDir() / SanitizeSaveFileName(save_file_name);
}

std::filesystem::path SaveStorage::ThumbnailWritePath() const {
  return SaveContainerDir() / kThumbnailFileName;
}

std::filesystem::path SaveStorage::HeaderWritePath() const {
  std::string hdr_name(kSaveContainerName);
  hdr_name += ".header";
  return vfs_.UserDataRoot() / kDefaultOfflineXuid / "584109FF" / "Headers" / "00000001" / hdr_name;
}

bool SaveStorage::ReadProfileSetting(uint32_t setting_id,
                                     std::vector<uint8_t>& out_bytes) const {
  out_bytes.clear();
  const std::string rel = "584109FF/profile/User/" + FormatSettingIdHex(setting_id);
  const auto resolved = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), rel);
  if (!resolved) return false;
  return AssetVfs::ReadHostFile(*resolved, out_bytes);
}

bool SaveStorage::WriteProfileSetting(uint32_t setting_id,
                                      std::span<const uint8_t> bytes) const {
  const std::string rel = "584109FF/profile/User/" + FormatSettingIdHex(setting_id);
  auto existing = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), rel);
  const auto target = existing ? *existing : ProfileSettingWritePath(setting_id);
  const bool ok = AssetVfs::WriteHostFileAtomic(target, bytes.data(), bytes.size());
  if (ok) const_cast<AssetVfs&>(vfs_).InvalidateDirectoryCache();
  return ok;
}

bool SaveStorage::WriteSaveGame(std::span<const uint8_t> payload,
                                std::span<const uint8_t> thumbnail_bytes,
                                std::u16string_view display_name,
                                uint32_t device_id,
                                std::string_view save_file_name) const {
  const auto sha = ComputeSha1(payload);
  std::vector<uint8_t> save_file;
  save_file.resize(20u + payload.size());
  std::memcpy(save_file.data(), sha.data(), 20u);
  if (!payload.empty()) {
    std::memcpy(save_file.data() + 20u, payload.data(), payload.size());
  }

  const auto save_path = SaveFileWritePath(save_file_name);
  if (!AssetVfs::WriteHostFileAtomic(save_path, save_file.data(), save_file.size())) {
    return false;
  }

  if (!thumbnail_bytes.empty()) {
    if (!AssetVfs::WriteHostFileAtomic(ThumbnailWritePath(),
                                       thumbnail_bytes.data(),
                                       thumbnail_bytes.size())) {
      return false;
    }
  }

  // Always write/preserve the 328-byte Xenia header for Xenia compatibility.
  const auto header = BuildContentHeader328(
      display_name, kSaveContainerName, device_id, kContentTypeSavedGame, kTitleId, 0u);
  if (!AssetVfs::WriteHostFileAtomic(HeaderWritePath(), header.data(), header.size())) {
    return false;
  }

  const_cast<AssetVfs&>(vfs_).InvalidateDirectoryCache();
  return true;
}

bool SaveStorage::ReadSaveGame(std::vector<uint8_t>& out_payload,
                               SaveLoadStatus* out_status,
                               std::string_view save_file_name) const {
  out_payload.clear();
  auto set_status = [&](SaveLoadStatus st) {
    if (out_status) *out_status = st;
  };

  std::string rel = std::string(kDefaultOfflineXuid) + "/584109FF/00000001/" +
                    std::string(kSaveContainerName) + "/" + SanitizeSaveFileName(save_file_name);
  const auto resolved = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), rel);
  if (!resolved) {
    set_status(SaveLoadStatus::kNotFound);
    return false;
  }

  std::vector<uint8_t> raw;
  if (!AssetVfs::ReadHostFile(*resolved, raw)) {
    set_status(SaveLoadStatus::kIoError);
    return false;
  }

  if (raw.size() < 20u || raw.size() < kSaveMinFileBytes) {
    set_status(SaveLoadStatus::kCorrupt);
    return false;
  }

  const std::span<const uint8_t> payload_span(raw.data() + 20u, raw.size() - 20u);
  const auto actual_sha = ComputeSha1(payload_span);
  if (std::memcmp(raw.data(), actual_sha.data(), 20u) != 0) {
    set_status(SaveLoadStatus::kCorrupt);
    return false;
  }

  out_payload.assign(payload_span.begin(), payload_span.end());
  set_status(SaveLoadStatus::kOk);
  return true;
}

bool SaveStorage::DeleteSaveGame(std::string_view save_file_name,
                                 bool delete_container) const {
  std::error_code ec;
  const std::string base_rel =
      std::string(kDefaultOfflineXuid) + "/584109FF/00000001/" + std::string(kSaveContainerName);
  const std::string fname = SanitizeSaveFileName(save_file_name);

  if (auto p = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), base_rel + "/" + fname)) {
    std::filesystem::remove(*p, ec);
  }
  if (delete_container) {
    if (auto p = vfs_.ResolveCaseInsensitive(
            vfs_.UserDataRoot(), base_rel + "/" + std::string(kThumbnailFileName))) {
      std::filesystem::remove(*p, ec);
    }
    if (auto container = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), base_rel)) {
      std::filesystem::remove(*container, ec);
    }
    const std::string hdr_rel = std::string(kDefaultOfflineXuid) +
                                "/584109FF/Headers/00000001/" +
                                std::string(kSaveContainerName) + ".header";
    if (auto hdr = vfs_.ResolveCaseInsensitive(vfs_.UserDataRoot(), hdr_rel)) {
      std::filesystem::remove(*hdr, ec);
    }
  }
  const_cast<AssetVfs&>(vfs_).InvalidateDirectoryCache();
  return true;
}

}  // namespace pvz::io
