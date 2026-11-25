#include "io/asset_vfs.h"

#include <atomic>
#include <cctype>
#include <fstream>
#include <system_error>

namespace pvz::io {

namespace {

bool StartsWithIgnoreCase(std::string_view text, std::string_view prefix) {
  if (text.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(text[i])) !=
        std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

bool HasXboxDevicePrefix(std::string_view path) {
  while (!path.empty() && std::isspace(static_cast<unsigned char>(path.front()))) {
    path.remove_prefix(1);
  }
  return StartsWithIgnoreCase(path, "d:") ||
         StartsWithIgnoreCase(path, "game:") ||
         StartsWithIgnoreCase(path, "pvzsave:");
}

std::vector<std::string> SplitSegments(std::string_view normalized) {
  std::vector<std::string> parts;
  size_t pos = 0;
  while (pos < normalized.size()) {
    const size_t next = normalized.find('/', pos);
    const std::string_view seg = (next == std::string_view::npos)
        ? normalized.substr(pos)
        : normalized.substr(pos, next - pos);
    if (!seg.empty() && seg != ".") {
      parts.emplace_back(seg);
    }
    if (next == std::string_view::npos) break;
    pos = next + 1;
  }
  return parts;
}

}  // namespace

void AssetVfs::Configure(std::filesystem::path game_data_root,
                         std::filesystem::path user_data_root,
                         std::filesystem::path exe_root) {
  game_data_root_ = std::move(game_data_root);
  user_data_root_ = std::move(user_data_root);
  exe_root_ = std::move(exe_root);
  InvalidateDirectoryCache();
}

void AssetVfs::InvalidateDirectoryCache() {
  std::lock_guard lock(cache_mutex_);
  dir_cache_.clear();
}

std::optional<std::filesystem::path> AssetVfs::ResolveCaseInsensitive(
    const std::filesystem::path& root,
    std::string_view relative_or_xbox_path) const {
  if (root.empty()) return std::nullopt;
  const std::string norm = NormalizeAssetPath(relative_or_xbox_path);
  if (norm.empty()) {
    std::error_code ec;
    if (std::filesystem::exists(root, ec)) return root;
    return std::nullopt;
  }

  std::filesystem::path current = root;
  const auto segments = SplitSegments(norm);
  if (segments.empty()) {
    std::error_code ec;
    if (std::filesystem::exists(root, ec)) return root;
    return std::nullopt;
  }

  // Consult the cached directory map first so repeated probe misses avoid host syscalls.
  for (size_t idx = 0; idx < segments.size(); ++idx) {
    const std::string dir_key = LowerAscii(current.generic_string());
    const std::string seg_key = LowerAscii(segments[idx]);
    std::string resolved_child;
    bool dir_cached = false;

    {
      std::lock_guard lock(cache_mutex_);
      if (const auto dir_it = dir_cache_.find(dir_key); dir_it != dir_cache_.end()) {
        dir_cached = true;
        if (const auto child_it = dir_it->second.find(seg_key); child_it != dir_it->second.end()) {
          resolved_child = child_it->second;
        }
      }
    }

    if (!dir_cached) {
      std::unordered_map<std::string, std::string> entries;
      std::error_code iter_ec;
      for (const auto& entry : std::filesystem::directory_iterator(
               current, std::filesystem::directory_options::skip_permission_denied, iter_ec)) {
        const std::string filename = entry.path().filename().string();
        entries.try_emplace(LowerAscii(filename), filename);
      }
      if (const auto child_it = entries.find(seg_key); child_it != entries.end()) {
        resolved_child = child_it->second;
      }
      {
        std::lock_guard lock(cache_mutex_);
        dir_cache_[dir_key] = std::move(entries);
      }
    }

    if (resolved_child.empty()) return std::nullopt;
    current /= resolved_child;
  }

  return current;
}

std::optional<std::filesystem::path> AssetVfs::ResolveGameFile(std::string_view path) const {
  if (!HasXboxDevicePrefix(path)) {
    const std::filesystem::path input_path(path);
    if (input_path.is_absolute()) {
      std::error_code ec;
      if (std::filesystem::exists(input_path, ec)) return input_path;
    }
  }
  const std::string norm = NormalizeAssetPath(path);
  if (auto found = ResolveCaseInsensitive(game_data_root_, norm)) {
    return found;
  }
  if (!exe_root_.empty()) {
    if (auto found = ResolveCaseInsensitive(exe_root_, norm)) {
      return found;
    }
  }
  return std::nullopt;
}

std::filesystem::path AssetVfs::ResolveUserPath(std::string_view path) const {
  const std::string norm = NormalizeAssetPath(path);
  const auto parts = SplitSegments(norm);
  std::filesystem::path out = user_data_root_;
  for (const auto& part : parts) {
    out /= part;
  }
  return out;
}

std::optional<std::vector<uint8_t>> AssetVfs::ReadFileBytes(std::string_view path,
                                                            bool check_pak) const {
  if (check_pak) {
    if (auto pak_res = paks_.Find(path)) {
      return std::vector<uint8_t>(pak_res->bytes.begin(), pak_res->bytes.end());
    }
  }
  if (auto host = ResolveGameFile(path)) {
    std::vector<uint8_t> data;
    if (ReadHostFile(*host, data)) return data;
  }
  if (auto host_user = ResolveCaseInsensitive(user_data_root_, path)) {
    std::vector<uint8_t> data;
    if (ReadHostFile(*host_user, data)) return data;
  }
  return std::nullopt;
}

bool AssetVfs::FileExists(std::string_view path, bool check_pak) const {
  if (check_pak && paks_.Find(path).has_value()) return true;
  if (ResolveGameFile(path).has_value()) return true;
  if (ResolveCaseInsensitive(user_data_root_, path).has_value()) return true;
  return false;
}

bool AssetVfs::ReadHostFile(const std::filesystem::path& file_path,
                            std::vector<uint8_t>& out) {
  std::ifstream in(file_path, std::ios::binary | std::ios::ate);
  if (!in) return false;
  const std::streamoff sz = in.tellg();
  if (sz < 0) return false;
  out.resize(size_t(sz));
  if (sz == 0) return true;
  in.seekg(0, std::ios::beg);
  return bool(in.read(reinterpret_cast<char*>(out.data()), sz));
}

bool AssetVfs::WriteHostFileAtomic(const std::filesystem::path& file_path,
                                   const void* data,
                                   size_t size) {
  std::error_code ec;
  if (file_path.has_parent_path()) {
    std::filesystem::create_directories(file_path.parent_path(), ec);
    if (ec) return false;
  }

  static std::atomic<uint64_t> tmp_seq{0};
  const uint64_t seq = tmp_seq.fetch_add(1, std::memory_order_relaxed);
  std::filesystem::path tmp = file_path;
  tmp += ".tmp." + std::to_string(seq);

  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    if (size > 0 && !out.write(static_cast<const char*>(data), std::streamsize(size))) {
      out.close();
      std::filesystem::remove(tmp, ec);
      return false;
    }
    out.flush();
    if (!out.good()) {
      out.close();
      std::filesystem::remove(tmp, ec);
      return false;
    }
  }

  std::filesystem::rename(tmp, file_path, ec);
  if (ec) {
    std::filesystem::remove(file_path, ec);
    ec.clear();
    std::filesystem::rename(tmp, file_path, ec);
  }
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  AssetVfs::Global().InvalidateDirectoryCache();
  return true;
}

AssetVfs& AssetVfs::Global() {
  static AssetVfs instance;
  return instance;
}

}  // namespace pvz::io
