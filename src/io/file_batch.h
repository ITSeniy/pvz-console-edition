#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

namespace pvz::io {

// Publish related files only after all writes have closed successfully.
// Uses same-volume renames. On a publication error restore the previous
// versions in reverse order. A failed rollback leaves its backup on disk.
class FileBatch {
  struct Entry {
    std::filesystem::path target, dir, pending, backup;
    bool existed = false;
    bool published = false;
  };
  inline static std::mutex mutex_;
  std::unique_lock<std::mutex> lock_{mutex_};
  std::vector<Entry> entries_;
  std::filesystem::path scratch_;
  bool committed_ = false;

 public:
  FileBatch() = default;
  explicit FileBatch(const std::filesystem::path& scratch) : scratch_(scratch) {}

  bool Stage(const std::filesystem::path& target, const void* data, size_t size) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    if (ec) return false;
    auto status = fs::symlink_status(target, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) return false;
    if (fs::exists(status) && !fs::is_regular_file(status)) return false;
    for (const auto& entry : entries_) if (target == entry.target) return false;

    static std::atomic_uint64_t seq{0};
    const auto parent = scratch_.empty() ? target.parent_path() : scratch_;
    auto dir = parent / (".pvz-stage-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
        "-" + std::to_string(seq++));
    if (!fs::create_directory(dir, ec)) return false;
    auto& e = entries_.emplace_back(Entry{target, dir, dir / "new", dir / "old", fs::exists(status)});
    std::ofstream out(e.pending, std::ios::binary);
    if (size) out.write(static_cast<const char*>(data), std::streamsize(size));
    out.close();
    if (!out) return false;
    return !e.existed || fs::copy_file(target, e.backup, ec);
  }

  bool Commit() { return CommitIf([] { return true; }); }

  // Keep the backups until the caller has verified the published files.
  template <typename Verify>
  bool CommitIf(Verify verify) {
    std::error_code ec;
    for (auto& e : entries_) {
      std::filesystem::rename(e.pending, e.target, ec);
      if (ec) return false;
      e.published = true;
    }
    if (!verify()) return false;
    committed_ = true;
    return true;
  }

  ~FileBatch() {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
      auto& e = *it;
      if (!committed_ && e.published) {
        if (e.existed) fs::rename(e.backup, e.target, ec);
        else fs::remove(e.target, ec);
        if (ec) continue;
      }
      fs::remove(e.pending, ec);
      fs::remove(e.backup, ec);
      fs::remove(e.dir, ec);
    }
  }
};
}  // namespace pvz::io
