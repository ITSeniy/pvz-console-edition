#include "io/io_seam.h"

#include "game_edition.h"
#include "guest_memory.h"
#include "io/asset_vfs.h"
#include "io/guest_pak_slice.h"
#include "io/save_storage.h"
#include "net/net_input_bridge.h"
#include "native/guest_call.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

REXCVAR_DEFINE_BOOL(pvz_native_io,
                    true,
                    "PvZ",
                    "Use portable native C++23 PAK/VFS/save/profile I/O without XDK storage/file calls");

// Generated guest functions chained or invoked by the native I/O seam.
REX_EXTERN(__imp__sub_824B2AC8);  // PakInterface::AddPakFile
REX_EXTERN(__imp__sub_824B2428);  // PakInterface::IsPakLoaded
REX_EXTERN(__imp__sub_824B24A0);  // PakInterface::HasPakError
REX_EXTERN(__imp__sub_824B3738);  // PakInterface::ParsePakCollection
REX_EXTERN(__imp__sub_824B2500);  // PakInterface::ClosePakFile
REX_EXTERN(__imp__sub_824B2D20);  // PakInterface::ReadFile
REX_EXTERN(__imp__sub_824B2BD0);  // PakInterface::FOpen(path, mode)
REX_EXTERN(__imp__sub_824B2E50);  // PakInterface::FindFirst(std::string*, WIN32_FIND_DATAA*)
REX_EXTERN(__imp__sub_824B3320);  // PakInterface::FindFirstFile(path, WIN32_FIND_DATAA*)
REX_EXTERN(__imp__sub_824B3408);  // PakInterface::FindNextFile(hFind, WIN32_FIND_DATAA*)
REX_EXTERN(__imp__sub_824B2988);  // PakInterface::FindClose(hFind)
REX_EXTERN(__imp__sub_8216F8B8);  // StorageManager read loose gameIcon.dat into PFILE
REX_EXTERN(__imp__sub_8216FDA0);  // StorageManager::Save
REX_EXTERN(__imp__sub_821706E0);  // StorageManager::Load
REX_EXTERN(__imp__sub_82170B80);  // StorageManager::SelectDevice
REX_EXTERN(__imp__sub_82170C68);  // StorageManager::Delete
REX_EXTERN(__imp__sub_82182C38);  // Loose file read helper -> PFILE*
REX_EXTERN(__imp__sub_82284348);  // Loose file read helper -> PFILE*
REX_EXTERN(__imp__sub_824EC180);  // XMLParser loose/pak fopen -> PFILE*
REX_EXTERN(__imp__sub_82556910);  // EncodingParser loose/pak fopen -> PFILE*
REX_EXTERN(__imp__sub_82494788);  // Sexy::FileExists
REX_EXTERN(__imp__sub_82497150);  // Sexy::MkDir
REX_EXTERN(__imp__sub_82657790);  // XUserReadProfileSettings
REX_EXTERN(__imp__sub_826577F8);  // XUserWriteProfileSettings
REX_EXTERN(__imp__sub_821AFCA0);  // LawnApp::CheckLicense

// Chained hook targets compiled with COMPILE_DEFINITIONS in controller_assets.cpp & game_settings.cpp.
REX_EXTERN(pvz_controller_readfile);
REX_EXTERN(pvz_settings_check_license);

// Guest helpers invoked inside seam implementations.
REX_EXTERN(sub_825DDB78);  // operator new(size)
REX_EXTERN(sub_825F91C8);  // malloc(size)
REX_EXTERN(sub_825F9538);  // free(ptr)
REX_EXTERN(sub_824B6338);  // Sexy::Buffer::GetDataPtr()
REX_EXTERN(sub_824B5F78);  // Sexy::Buffer::GetDataLenBytes()
REX_EXTERN(sub_824B6F18);  // Sexy::Buffer::WriteBytes(ptr, len)
REX_EXTERN(sub_821AFD38);  // LawnApp::OnFullLicenseUnlocked()
REX_EXTERN(sub_822C9E48);  // XUserGetSigninState

namespace {

constexpr uint32_t kErrorIoPending = 997u;
constexpr uint32_t kErrorInsufficientBuffer = 122u;
constexpr uint32_t kInvalidHandleValue = 0xFFFFFFFFu;
constexpr uint32_t kNativeFindHandleTag = 0x50490000u;

struct AtomicIoStats {
  std::atomic<uint64_t> pak_mounts{0};
  std::atomic<uint64_t> pak_read_file_hits{0};
  std::atomic<uint64_t> pak_read_file_misses{0};
  std::atomic<uint64_t> pak_fopen_hits{0};
  std::atomic<uint64_t> pak_fopen_misses{0};
  std::atomic<uint64_t> pak_find_ops{0};
  std::atomic<uint64_t> loose_reads{0};
  std::atomic<uint64_t> file_exists_checks{0};
  std::atomic<uint64_t> mkdir_ops{0};
  std::atomic<uint64_t> profile_reads{0};
  std::atomic<uint64_t> profile_writes{0};
  std::atomic<uint64_t> save_writes{0};
  std::atomic<uint64_t> save_loads{0};
  std::atomic<uint64_t> save_deletes{0};
  std::atomic<uint64_t> device_selectors{0};
  std::atomic<uint64_t> license_checks{0};
  std::atomic<uint64_t> xdk_bypasses{0};
};

AtomicIoStats g_stats;
std::once_flag g_roots_once;
std::mutex g_state_mutex;

using pvz::io::GuestPakSlice;

struct ActiveFind {
  std::vector<pvz::io::PakMountSet::FindEntry> entries;
  size_t cursor = 0;
};

std::unordered_set<uint32_t> g_native_pak_collections;
std::unordered_map<std::string, GuestPakSlice> g_guest_pak_cache;
std::unordered_map<std::string, GuestPakSlice> g_guest_loose_cache;
std::unordered_map<uint32_t, ActiveFind> g_active_finds;
uint32_t g_next_find_id = 1;

void EnsureRootsConfigured() {
  std::call_once(g_roots_once, [] {
    if (pvz::io::AssetVfs::Global().GameDataRoot().empty()) {
      std::filesystem::path game_root = rex::cvar::Query<std::string>("game_data_root");
      if (game_root.empty()) {
        game_root = rex::filesystem::GetExecutableFolder() / "assets";
      }
      std::filesystem::path user_root = rex::cvar::Query<std::string>("user_data_root");
      if (user_root.empty()) {
        user_root = rex::filesystem::GetExecutableFolder() / "user";
      }
      pvz::io::AssetVfs::Global().Configure(
          game_root, user_root, rex::filesystem::GetExecutableFolder());
    }
  });
}

std::string ReadGuestCString(const uint8_t* base, uint32_t addr, size_t max_len = 1024) {
  if (!addr) return {};
  std::string s;
  for (size_t i = 0; i < max_len; ++i) {
    const char ch = static_cast<char>(base[addr + i]);
    if (!ch) break;
    s.push_back(ch);
  }
  return s;
}

std::string ReadGuestStdString(uint8_t* base, uint32_t addr) {
  if (!addr) return {};
  const uint32_t len = pvz::guest::Read(base, addr + 20);
  const uint32_t cap = pvz::guest::Read(base, addr + 24);
  const uint32_t ptr = (cap >= 16) ? pvz::guest::Read(base, addr + 4) : (addr + 4);
  const size_t safe_len = std::min<size_t>(len, 4096);
  std::string out;
  out.reserve(safe_len);
  for (size_t i = 0; i < safe_len; ++i) {
    const char ch = static_cast<char>(base[ptr + i]);
    if (!ch) break;
    out.push_back(ch);
  }
  return out;
}

GuestPakSlice CreateGuestPakSliceLocked(const uint8_t* bytes, uint32_t size, uint8_t* base) {
  auto* mem = rex::system::kernel_memory();
  const auto slice = pvz::io::AllocateGuestPakSlice(size,
      [mem](uint32_t count) {
        return mem->SystemHeapAlloc(count, 0x1000, rex::memory::kSystemHeapPhysical);
      },
      [mem] { return mem->SystemHeapAlloc(64, 16, rex::memory::kSystemHeapDefault); },
      [mem](uint32_t addr) { mem->SystemHeapFree(addr); });
  if (!slice.data_addr) return {};
  const auto data_addr = slice.data_addr;
  const auto pak_coll_addr = slice.pak_collection_addr;
  const auto pak_rec_addr = slice.pak_record_addr;
  if (size > 0 && bytes) {
    std::memcpy(mem->TranslateVirtual<uint8_t*>(data_addr), bytes, size);
  }

  // Synthesize a minimal PakCollection (+8 = mDataPtr) and PakRecord (+0 = PakCollection*,
  // +40 = mStartPos (0), +44 = mSize) so PFILE::mRecord reads via 0x824B2708 work natively.
  std::memset(base + pak_coll_addr, 0, 64);
  std::memset(base + pak_rec_addr, 0, 64);
  pvz::guest::Write(base, pak_coll_addr + 8, data_addr);
  pvz::guest::Write(base, pak_rec_addr + 0, pak_coll_addr);
  pvz::guest::Write(base, pak_rec_addr + 40, 0u);
  pvz::guest::Write(base, pak_rec_addr + 44, size);
  return slice;
}

GuestPakSlice GetOrUploadPakSlice(const pvz::io::PakMountSet::LookupResult& found,
                                  uint8_t* base) {
  const std::string cache_key =
      std::to_string(found.archive_index) + ":" + std::to_string(found.entry_index);
  std::lock_guard lock(g_state_mutex);
  if (const auto it = g_guest_pak_cache.find(cache_key); it != g_guest_pak_cache.end()) {
    return it->second;
  }
  GuestPakSlice slice =
      CreateGuestPakSliceLocked(found.bytes.data(), found.entry->size, base);
  if (slice.data_addr) g_guest_pak_cache.emplace(cache_key, slice);
  return slice;
}

GuestPakSlice GetOrUploadLooseSlice(std::string_view key,
                                    std::span<const uint8_t> bytes,
                                    uint8_t* base) {
  if (bytes.size() > UINT32_MAX) return {};
  const std::string norm_key = pvz::io::LowerAscii(pvz::io::NormalizeAssetPath(key));
  std::lock_guard lock(g_state_mutex);
  if (const auto it = g_guest_loose_cache.find(norm_key); it != g_guest_loose_cache.end()) {
    return it->second;
  }
  GuestPakSlice slice =
      CreateGuestPakSliceLocked(bytes.data(), uint32_t(bytes.size()), base);
  if (slice.data_addr) g_guest_loose_cache.emplace(norm_key, slice);
  return slice;
}

uint32_t AllocatePakRecordPFile(PPCContext& ctx,
                                uint8_t* base,
                                uint32_t pak_record_addr) {
  if (!pak_record_addr) return 0;
  pvz::native::Frame frame(ctx, base, 96);
  pvz::native::Call(ctx, base, sub_825DDB78, 0x824B2CA4, {24u});
  const uint32_t pfile = ctx.r3.u32;
  if (!pfile) return 0;
  std::memset(base + pfile, 0, 24);
  pvz::guest::Write(base, pfile + 0, pak_record_addr);
  return pfile;
}

void WriteBe64(uint8_t* base, uint32_t addr, uint64_t value) {
  pvz::guest::Write(base, addr + 0, uint32_t(value >> 32));
  pvz::guest::Write(base, addr + 4, uint32_t(value & 0xFFFFFFFFu));
}

void PopulateWin32FindData(uint8_t* base,
                           uint32_t find_data_addr,
                           const pvz::io::PakMountSet::FindEntry& item) {
  std::memset(base + find_data_addr, 0, 320);
  // FILE_ATTRIBUTE_DIRECTORY = 0x10, FILE_ATTRIBUTE_NORMAL = 0x80
  pvz::guest::Write(base, find_data_addr + 0, item.is_directory ? 0x10u : 0x80u);
  WriteBe64(base, find_data_addr + 4, item.filetime);
  WriteBe64(base, find_data_addr + 12, item.filetime);
  WriteBe64(base, find_data_addr + 20, item.filetime);
  pvz::guest::Write(base, find_data_addr + 28, 0u);
  pvz::guest::Write(base, find_data_addr + 32, item.size);
  const size_t copy_len = std::min<size_t>(item.name.size(), 259u);
  if (copy_len > 0) {
    std::memcpy(base + find_data_addr + 44, item.name.data(), copy_len);
  }
  base[find_data_addr + 44 + copy_len] = 0;
}

void CompleteProfileIo(uint32_t overlapped, uint32_t result = 0) {
  if (overlapped) rex::system::kernel_state()->CompleteOverlapped(overlapped, result);
}

}  // namespace

namespace pvz::io {

void ConfigureIoSeamRoots(const std::filesystem::path& game_data_root,
                          const std::filesystem::path& user_data_root,
                          const std::filesystem::path& exe_root) {
  AssetVfs::Global().Configure(game_data_root, user_data_root, exe_root);
  // When guest I/O owns the PAK index, the host notification/UI cache
  // still needs read-only access. Mount before launching the guest.
  if (!REXCVAR_GET(pvz_native_io)) {
    auto& paks = AssetVfs::Global().Paks();
    std::string error;
    if (!paks.Mount(game_data_root / "main.pak", &error))
      REXLOG_WARN("PvZ UI: main.pak unavailable: {}", error);
    const auto language = rex::cvar::Query<std::string>("pvz_language");
    if (language != "en") paks.Mount(game_data_root / (language + ".pak"));
  }
}

void ShutdownIoSeam() {
  if (REXCVAR_GET(pvz_native_io)) {
    const auto s = SnapshotIoSeamStats();
    REXLOG_INFO(
        "PvZ native I/O stats: pak_mounts={} pak_hits={} pak_misses={} fopen_hits={} "
        "fopen_misses={} find_ops={} loose_reads={} exists={} mkdir={} profile_r={} "
        "profile_w={} save_w={} save_l={} save_d={} dev_sel={} lic={} xdk_bypasses={}",
        s.pak_mounts, s.pak_read_file_hits, s.pak_read_file_misses, s.pak_fopen_hits,
        s.pak_fopen_misses, s.pak_find_ops, s.loose_reads, s.file_exists_checks,
        s.mkdir_ops, s.profile_reads, s.profile_writes, s.save_writes, s.save_loads,
        s.save_deletes, s.device_selectors, s.license_checks, s.xdk_bypasses);
  }
}

bool NativeIoEnabled() {
  return REXCVAR_GET(pvz_native_io);
}

IoSeamStats SnapshotIoSeamStats() {
  return IoSeamStats{
      g_stats.pak_mounts.load(std::memory_order_relaxed),
      g_stats.pak_read_file_hits.load(std::memory_order_relaxed),
      g_stats.pak_read_file_misses.load(std::memory_order_relaxed),
      g_stats.pak_fopen_hits.load(std::memory_order_relaxed),
      g_stats.pak_fopen_misses.load(std::memory_order_relaxed),
      g_stats.pak_find_ops.load(std::memory_order_relaxed),
      g_stats.loose_reads.load(std::memory_order_relaxed),
      g_stats.file_exists_checks.load(std::memory_order_relaxed),
      g_stats.mkdir_ops.load(std::memory_order_relaxed),
      g_stats.profile_reads.load(std::memory_order_relaxed),
      g_stats.profile_writes.load(std::memory_order_relaxed),
      g_stats.save_writes.load(std::memory_order_relaxed),
      g_stats.save_loads.load(std::memory_order_relaxed),
      g_stats.save_deletes.load(std::memory_order_relaxed),
      g_stats.device_selectors.load(std::memory_order_relaxed),
      g_stats.license_checks.load(std::memory_order_relaxed),
      g_stats.xdk_bypasses.load(std::memory_order_relaxed),
  };
}

}  // namespace pvz::io

// ---------------------------------------------------------------------------
// Seam Hooks
// ---------------------------------------------------------------------------

// PakInterface::AddPakFile(PakInterface*, std::string* path, PakCollection*)
REX_HOOK_RAW(sub_824B2AC8) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2AC8(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string pak_name = ReadGuestStdString(base, ctx.r4.u32);
  const uint32_t pak_collection = ctx.r5.u32;
  const auto resolved = pvz::io::AssetVfs::Global().ResolveGameFile(pak_name);
  if (!resolved) {
    REXLOG_WARN("PvZ native PAK missing: {}", pak_name);
    ctx.r3.u64 = 0;
    return;
  }

  std::string error;
  if (!pvz::io::AssetVfs::Global().Paks().Mount(*resolved, &error)) {
    REXLOG_ERROR("PvZ native PAK mount failed ({}): {}", resolved->string(), error);
    ctx.r3.u64 = 0;
    return;
  }

  if (pak_collection) {
    std::memset(base + pak_collection, 0, 48);
    pvz::guest::Write(base, pak_collection + 40, kInvalidHandleValue);
  }
  {
    std::lock_guard lock(g_state_mutex);
    g_native_pak_collections.insert(pak_collection);
  }
  g_stats.pak_mounts.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_824B2428) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2428(ctx, base);
    return;
  }
  bool owned = false;
  {
    std::lock_guard lock(g_state_mutex);
    owned = g_native_pak_collections.contains(ctx.r4.u32);
  }
  if (!owned) {
    __imp__sub_824B2428(ctx, base);
    return;
  }
  ctx.r3.u64 = 1;  // 1 = async read/decompression completed
}

REX_HOOK_RAW(sub_824B24A0) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B24A0(ctx, base);
    return;
  }
  bool owned = false;
  {
    std::lock_guard lock(g_state_mutex);
    owned = g_native_pak_collections.contains(ctx.r4.u32);
  }
  if (!owned) {
    __imp__sub_824B24A0(ctx, base);
    return;
  }
  ctx.r3.u64 = 0;  // 0 = read/decompression complete
}

REX_HOOK_RAW(sub_824B3738) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B3738(ctx, base);
    return;
  }
  bool owned = false;
  {
    std::lock_guard lock(g_state_mutex);
    owned = g_native_pak_collections.contains(ctx.r4.u32);
  }
  if (!owned) {
    __imp__sub_824B3738(ctx, base);
    return;
  }
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_824B2500) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2500(ctx, base);
    return;
  }
  bool owned = false;
  {
    std::lock_guard lock(g_state_mutex);
    owned = g_native_pak_collections.contains(ctx.r4.u32);
  }
  if (!owned) {
    __imp__sub_824B2500(ctx, base);
    return;
  }
  ctx.r3.u64 = 1;
}

// PakInterface::ReadFile chain: controller_assets.cpp runs first (`pvz_controller_readfile`),
// then forwards every path to `pvz_io_readfile_next` (optional read audit only).
REX_HOOK_RAW(sub_824B2D20) {
  pvz_controller_readfile(ctx, base);
}

REX_HOOK_RAW(pvz_io_readfile_next) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2D20(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string path = ReadGuestCString(base, ctx.r4.u32);
  const uint32_t out_data_ptr = ctx.r5.u32;
  const uint32_t out_size_ptr = ctx.r6.u32;

  if (auto found = pvz::io::AssetVfs::Global().Paks().Find(path)) {
    const auto slice = GetOrUploadPakSlice(*found, base);
    if (out_data_ptr) pvz::guest::Write(base, out_data_ptr, slice.data_addr);
    if (out_size_ptr) pvz::guest::Write(base, out_size_ptr, slice.size);
    if (slice.data_addr) g_stats.pak_read_file_hits.fetch_add(1, std::memory_order_relaxed);
    else g_stats.pak_read_file_misses.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = slice.data_addr ? 1 : 0;
    return;
  }

  if (out_data_ptr) pvz::guest::Write(base, out_data_ptr, 0u);
  if (out_size_ptr) pvz::guest::Write(base, out_size_ptr, 0u);
  g_stats.pak_read_file_misses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = 0;
}

// PakInterface::FOpen(PakInterface*, const char* path, const char* mode)
REX_HOOK_RAW(sub_824B2BD0) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2BD0(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string path = ReadGuestCString(base, ctx.r4.u32);
  const std::string mode = ReadGuestCString(base, ctx.r5.u32, 16);
  const bool read_mode = mode.empty() || mode == "r" || mode == "rb" || mode == "rt";
  if (!read_mode) {
    __imp__sub_824B2BD0(ctx, base);
    return;
  }

  if (auto pak_hit = pvz::io::AssetVfs::Global().Paks().Find(path)) {
    const auto slice = GetOrUploadPakSlice(*pak_hit, base);
    g_stats.pak_fopen_hits.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = AllocatePakRecordPFile(ctx, base, slice.pak_record_addr);
    return;
  }

  if (auto loose = pvz::io::AssetVfs::Global().ReadFileBytes(path, /*check_pak=*/false)) {
    const auto slice = GetOrUploadLooseSlice(path, *loose, base);
    g_stats.loose_reads.fetch_add(1, std::memory_order_relaxed);
    g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = AllocatePakRecordPFile(ctx, base, slice.pak_record_addr);
    return;
  }

  g_stats.pak_fopen_misses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = 0;
}

// PakInterface::FindFirstFile(PakInterface*, const char* pattern, WIN32_FIND_DATAA*)
REX_HOOK_RAW(sub_824B3320) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B3320(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string pattern = ReadGuestCString(base, ctx.r4.u32);
  const uint32_t find_data_addr = ctx.r5.u32;

  auto entries = pvz::io::AssetVfs::Global().Paks().FindMatching(pattern);
  if (entries.empty()) {
    // Also check loose files under game_data_root matching directory + exact/simple pattern.
    const std::string norm = pvz::io::NormalizeAssetPath(pattern);
    if (norm.find('*') == std::string::npos && norm.find('?') == std::string::npos) {
      if (auto resolved = pvz::io::AssetVfs::Global().ResolveGameFile(norm)) {
        std::error_code ec;
        pvz::io::PakMountSet::FindEntry fe;
        fe.name = resolved->filename().string();
        fe.is_directory = std::filesystem::is_directory(*resolved, ec);
        if (!fe.is_directory) {
          fe.size = uint32_t(std::filesystem::file_size(*resolved, ec));
        }
        entries.push_back(std::move(fe));
      }
    }
  }

  g_stats.pak_find_ops.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  if (entries.empty()) {
    ctx.r3.u64 = kInvalidHandleValue;
    return;
  }

  if (find_data_addr) {
    PopulateWin32FindData(base, find_data_addr, entries[0]);
  }
  std::lock_guard lock(g_state_mutex);
  const uint32_t handle = kNativeFindHandleTag | (g_next_find_id++ & 0xFFFFu);
  g_active_finds[handle] = ActiveFind{std::move(entries), 1};
  ctx.r3.u64 = handle;
}

REX_HOOK_RAW(sub_824B3408) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B3408(ctx, base);
    return;
  }
  const uint32_t handle = ctx.r4.u32;
  const uint32_t find_data_addr = ctx.r5.u32;
  if ((handle & 0xFFFF0000u) != kNativeFindHandleTag) {
    __imp__sub_824B3408(ctx, base);
    return;
  }
  std::lock_guard lock(g_state_mutex);
  const auto it = g_active_finds.find(handle);
  if (it == g_active_finds.end() || it->second.cursor >= it->second.entries.size()) {
    ctx.r3.u64 = 0;
    return;
  }
  if (find_data_addr) {
    PopulateWin32FindData(base, find_data_addr, it->second.entries[it->second.cursor]);
  }
  ++it->second.cursor;
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_824B2988) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824B2988(ctx, base);
    return;
  }
  const uint32_t handle = ctx.r4.u32;
  if ((handle & 0xFFFF0000u) != kNativeFindHandleTag) {
    __imp__sub_824B2988(ctx, base);
    return;
  }
  std::lock_guard lock(g_state_mutex);
  g_active_finds.erase(handle);
  ctx.r3.u64 = 1;
}

static void HandleLoosePFileOpen(PPCContext& ctx, uint8_t* base, std::string_view path) {
  EnsureRootsConfigured();
  g_stats.loose_reads.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  if (auto pak_hit = pvz::io::AssetVfs::Global().Paks().Find(path)) {
    const auto slice = GetOrUploadPakSlice(*pak_hit, base);
    ctx.r3.u64 = AllocatePakRecordPFile(ctx, base, slice.pak_record_addr);
    return;
  }
  if (auto data = pvz::io::AssetVfs::Global().ReadFileBytes(path, /*check_pak=*/false)) {
    const auto slice = GetOrUploadLooseSlice(path, *data, base);
    ctx.r3.u64 = AllocatePakRecordPFile(ctx, base, slice.pak_record_addr);
    return;
  }
  ctx.r3.u64 = 0;
}

REX_HOOK_RAW(sub_8216F8B8) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_8216F8B8(ctx, base);
    return;
  }
  HandleLoosePFileOpen(ctx, base, "images/gameIcon.dat");
}

REX_HOOK_RAW(sub_82182C38) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82182C38(ctx, base);
    return;
  }
  HandleLoosePFileOpen(ctx, base, ReadGuestCString(base, ctx.r3.u32));
}

REX_HOOK_RAW(sub_82284348) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82284348(ctx, base);
    return;
  }
  HandleLoosePFileOpen(ctx, base, ReadGuestCString(base, ctx.r3.u32));
}

REX_HOOK_RAW(sub_824EC180) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_824EC180(ctx, base);
    return;
  }
  const std::string path = ReadGuestCString(base, ctx.r3.u32);
  const std::string mode = ReadGuestCString(base, ctx.r4.u32, 16);
  if (!mode.empty() && mode != "r" && mode != "rb" && mode != "rt") {
    __imp__sub_824EC180(ctx, base);
    return;
  }
  HandleLoosePFileOpen(ctx, base, path);
}

REX_HOOK_RAW(sub_82556910) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82556910(ctx, base);
    return;
  }
  const std::string path = ReadGuestCString(base, ctx.r3.u32);
  const std::string mode = ReadGuestCString(base, ctx.r4.u32, 16);
  if (!mode.empty() && mode != "r" && mode != "rb" && mode != "rt") {
    __imp__sub_82556910(ctx, base);
    return;
  }
  HandleLoosePFileOpen(ctx, base, path);
}

REX_HOOK_RAW(sub_82494788) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82494788(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string path = ReadGuestStdString(base, ctx.r3.u32);
  g_stats.file_exists_checks.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = pvz::io::AssetVfs::Global().FileExists(path, /*check_pak=*/false) ? 1 : 0;
}

REX_HOOK_RAW(sub_82497150) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82497150(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const std::string path = ReadGuestStdString(base, ctx.r3.u32);
  std::error_code ec;
  const auto target = pvz::io::AssetVfs::Global().ResolveUserPath(path);
  std::filesystem::create_directories(target, ec);
  g_stats.mkdir_ops.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
}

// StorageManager::SelectDevice(StorageManager*, int playerIdx, int minBytes)
REX_HOOK_RAW(sub_82170B80) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82170B80(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t mgr = ctx.r3.u32;
  std::memset(base + mgr + 3132, 0, 28);
  pvz::guest::Write(base, mgr + 4, 1u);     // valid host content device_id = 1
  base[mgr + 3160] = 1;                     // selector active/completed
  pvz::guest::Write(base, mgr + 3164, 0u);  // error status = 0
  pvz::guest::Write(base, mgr + 3184, 0u);  // playerIndex = 0
  g_stats.device_selectors.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = 1;
}

// StorageManager::Save(StorageManager*)
REX_HOOK_RAW(sub_8216FDA0) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_8216FDA0(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t mgr = ctx.r3.u32;
  const uint32_t device_id = pvz::guest::Read(base, mgr + 4);
  if (device_id == 0) {
    ctx.r3.u64 = 0;
    return;
  }

  std::memset(base + mgr + 3132, 0, 28);
  pvz::guest::Write(base, mgr + 3164, 0u);

  const uint32_t save_buf = pvz::guest::Read(base, mgr + 3092);
  uint32_t payload_ptr = 0;
  uint32_t payload_bytes = 0;
  if (save_buf) {
    pvz::native::Frame frame(ctx, base, 96);
    pvz::native::Call(ctx, base, sub_824B6338, 0x8216FFC8, {save_buf});
    payload_ptr = ctx.r3.u32;
    pvz::native::Call(ctx, base, sub_824B5F78, 0x8216FFDC, {save_buf});
    payload_bytes = ctx.r3.u32;
  }
  if (!payload_ptr || payload_bytes == 0) {
    pvz::guest::Write(base, mgr + 3164, 2u);
    ctx.r3.u64 = 0;
    return;
  }

  std::vector<uint8_t> thumb;
  if (auto icon = pvz::io::AssetVfs::Global().ReadFileBytes("images/gameIcon.dat", true)) {
    thumb = std::move(*icon);
  }

  std::string save_file_name = ReadGuestStdString(base, mgr + 3100);
  if (save_file_name.empty()) save_file_name = std::string(pvz::io::kSaveGameFileName);

  // T38: while playing as a network client with the host's temporary unlock
  // snapshot in guest RAM, never overwrite the client's local game_0.dat on disk.
  if (pvz::net::IsClientProfileOverridden()) {
    REXLOG_INFO("PvZ native I/O: skipping disk save '{}' during client network session",
                save_file_name);
    ctx.r3.u64 = 1;
    return;
  }

  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  const std::span<const uint8_t> payload_span(base + payload_ptr, payload_bytes);
  const bool ok = storage.WriteSaveGame(
      payload_span, thumb, pvz::io::kDefaultSaveDisplayName, device_id, save_file_name);
  g_stats.save_writes.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  if (!ok) {
    pvz::guest::Write(base, mgr + 3164, 2u);
    ctx.r3.u64 = 0;
    return;
  }
  if (rex::cvar::Query<bool>("pvz_input_trace")) {
    const auto s = pvz::io::SnapshotIoSeamStats();
    REXLOG_INFO("PvZ native I/O save write '{}' ok ({} B, xdk_bypasses={})",
                save_file_name, payload_bytes, s.xdk_bypasses);
  }
  ctx.r3.u64 = 1;
}

// StorageManager::Load(StorageManager*)
REX_HOOK_RAW(sub_821706E0) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_821706E0(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t mgr = ctx.r3.u32;
  std::memset(base + mgr + 3132, 0, 28);
  pvz::guest::Write(base, mgr + 3164, 0u);

  std::string save_file_name = ReadGuestStdString(base, mgr + 3100);
  if (save_file_name.empty()) save_file_name = std::string(pvz::io::kSaveGameFileName);

  // T38: while playing as a network client with the host's temporary unlock
  // snapshot in guest RAM, never overwrite the client's local game_0.dat on disk.
  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  std::vector<uint8_t> payload;
  pvz::io::SaveLoadStatus status = pvz::io::SaveLoadStatus::kOk;
  const bool ok = storage.ReadSaveGame(payload, &status, save_file_name);
  g_stats.save_loads.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  if (!ok) {
    const uint32_t code =
        (status == pvz::io::SaveLoadStatus::kNotFound) ? 1u
        : (status == pvz::io::SaveLoadStatus::kCorrupt) ? 3u
                                                        : 2u;
    pvz::guest::Write(base, mgr + 3164, code);
    ctx.r3.u64 = 0;
    return;
  }

  const uint32_t load_buf = pvz::guest::Read(base, mgr + 3096);
  if (!load_buf) {
    pvz::guest::Write(base, mgr + 3164, 2u);
    ctx.r3.u64 = 0;
    return;
  }

  {
    pvz::native::Frame frame(ctx, base, 96);
    pvz::native::Call(ctx, base, sub_825F91C8, 0x82170700, {uint32_t(payload.size())});
    const uint32_t scratch = ctx.r3.u32;
    if (!scratch) {
      pvz::guest::Write(base, mgr + 3164, 2u);
      ctx.r3.u64 = 0;
      return;
    }
    std::memcpy(base + scratch, payload.data(), payload.size());
    pvz::native::Call(ctx, base, sub_824B6F18, 0x8217090C,
                      {load_buf, scratch, uint32_t(payload.size())});
    pvz::native::Call(ctx, base, sub_825F9538, 0x821709B4, {scratch});
  }
  ctx.r3.u64 = 1;
}

// StorageManager::Delete(StorageManager*)
REX_HOOK_RAW(sub_82170C68) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82170C68(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t mgr = ctx.r3.u32;
  if (pvz::guest::Read(base, mgr + 4) == 0) {
    ctx.r3.u64 = 1;
    return;
  }
  std::memset(base + mgr + 3132, 0, 28);
  const std::string save_file_name = ReadGuestStdString(base, mgr + 3100);
  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  if (pvz::net::IsClientProfileOverridden()) {
    pvz::guest::Write(base, mgr + 3164, 0u);
    ctx.r3.u64 = 1;
    return;
  }
  if (!storage.DeleteSaveGame(save_file_name, /*delete_container=*/false)) {
    pvz::guest::Write(base, mgr + 3164, 2u);
    ctx.r3.u64 = 0;
    return;
  }
  pvz::guest::Write(base, mgr + 3164, 0u);
  g_stats.save_deletes.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = 1;
}

// XUserReadProfileSettings(titleId, userIdx, numIds, ids*, cbResults*, results*, overlapped*)
REX_HOOK_RAW(sub_82657790) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_82657790(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t num_ids = ctx.r5.u32;
  const uint32_t ids_ptr = ctx.r6.u32;
  const uint32_t cb_results_ptr = ctx.r7.u32;
  const uint32_t results_ptr = ctx.r8.u32;
  const uint32_t overlapped_ptr = ctx.r9.u32;

  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  struct SettingBlob {
    uint32_t id = 0;
    bool present = false;
    std::vector<uint8_t> bytes;
  };
  std::vector<SettingBlob> items(num_ids);
  uint32_t total_size = 8u + num_ids * 40u;
  for (uint32_t i = 0; i < num_ids; ++i) {
    items[i].id = pvz::guest::Read(base, ids_ptr + i * 4u);
    if (!pvz::net::TryReadHostProfileSetting(items[i].id, &items[i].bytes, &items[i].present)) {
      items[i].present = storage.ReadProfileSetting(items[i].id, items[i].bytes);
    }
    if (items[i].present) {
      total_size += uint32_t(items[i].bytes.size());
    }
  }

  g_stats.profile_reads.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);

  const uint32_t caller_buf_size = cb_results_ptr ? pvz::guest::Read(base, cb_results_ptr) : 0u;
  if (cb_results_ptr) pvz::guest::Write(base, cb_results_ptr, total_size);
  if (!results_ptr || caller_buf_size < total_size) {
    ctx.r3.u64 = kErrorInsufficientBuffer;
    return;
  }

  std::memset(base + results_ptr, 0, total_size);
  const uint32_t settings_arr = results_ptr + 8u;
  pvz::guest::Write(base, results_ptr + 0, num_ids);
  pvz::guest::Write(base, results_ptr + 4, settings_arr);

  uint32_t data_cursor = settings_arr + num_ids * 40u;
  for (uint32_t i = 0; i < num_ids; ++i) {
    const uint32_t entry = settings_arr + i * 40u;
    pvz::guest::Write(base, entry + 0, items[i].present ? 2u : 0u);  // SOURCE_TITLE / NO_DATA
    pvz::guest::Write(base, entry + 16, items[i].id);
    base[entry + 24] = 6u;  // BINARY
    if (items[i].present) {
      const uint32_t sz = uint32_t(items[i].bytes.size());
      pvz::guest::Write(base, entry + 32, sz);
      pvz::guest::Write(base, entry + 36, sz > 0 ? data_cursor : 0u);
      if (sz > 0) {
        std::memcpy(base + data_cursor, items[i].bytes.data(), sz);
        data_cursor += sz;
      }
    }
  }

  CompleteProfileIo(overlapped_ptr);
  ctx.r3.u64 = overlapped_ptr ? kErrorIoPending : 0u;
}

// XUserWriteProfileSettings(userIdx, numSettings, settings*, overlapped*)
REX_HOOK_RAW(sub_826577F8) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_826577F8(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t num_settings = ctx.r4.u32;
  const uint32_t settings_ptr = ctx.r5.u32;
  const uint32_t overlapped_ptr = ctx.r6.u32;

  if (pvz::net::IsClientProfileOverridden()) {
    CompleteProfileIo(overlapped_ptr);
    ctx.r3.u64 = overlapped_ptr ? kErrorIoPending : 0u;
    return;
  }

  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  std::vector<pvz::io::SaveStorage::ProfileBlock> blocks;
  for (uint32_t i = 0; i < num_settings; ++i) {
    const uint32_t entry = settings_ptr + i * 40u;
    const uint32_t setting_id = pvz::guest::Read(base, entry + 16);
    const uint8_t type = base[entry + 24];
    if (type != 6u) continue;  // Only binary title-specific settings are persisted here.
    const uint32_t size = pvz::guest::Read(base, entry + 32);
    const uint32_t ptr = pvz::guest::Read(base, entry + 36);
    const std::span<const uint8_t> blob =
        (ptr && size > 0) ? std::span<const uint8_t>(base + ptr, size)
                          : std::span<const uint8_t>{};
    blocks.push_back({setting_id, blob});
  }
  if (!storage.WriteProfileSettings(blocks)) {
    constexpr uint32_t write_fault = 29;
    CompleteProfileIo(overlapped_ptr, write_fault);
    ctx.r3.u64 = overlapped_ptr ? kErrorIoPending : write_fault;
    REXLOG_ERROR("PvZ profile write failed, settings={}", num_settings);
    return;
  }

  g_stats.profile_writes.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);
  if (rex::cvar::Query<bool>("pvz_input_trace")) {
    const auto s = pvz::io::SnapshotIoSeamStats();
    REXLOG_INFO(
        "PvZ native I/O profile write ok (settings={}, pak_hits={}, pak_misses={}, "
        "fopen_hits={}, fopen_misses={}, find_ops={}, loose={}, exists={}, xdk_bypasses={})",
        num_settings, s.pak_read_file_hits, s.pak_read_file_misses, s.pak_fopen_hits,
        s.pak_fopen_misses, s.pak_find_ops, s.loose_reads, s.file_exists_checks,
        s.xdk_bypasses);
  }
  CompleteProfileIo(overlapped_ptr);
  ctx.r3.u64 = overlapped_ptr ? kErrorIoPending : 0u;
}

// LawnApp::CheckLicense chain: game_settings.cpp runs outer observation wrapper
// (`pvz_settings_check_license`), which calls `pvz_io_check_license_next`.
REX_HOOK_RAW(sub_821AFCA0) {
  pvz_settings_check_license(ctx, base);
}

REX_HOOK_RAW(pvz_io_check_license_next) {
  if (!REXCVAR_GET(pvz_native_io)) {
    __imp__sub_821AFCA0(ctx, base);
    return;
  }
  EnsureRootsConfigured();
  const uint32_t app = ctx.r3.u32;
  const uint8_t silent = ctx.r4.u8;
  g_stats.license_checks.fetch_add(1, std::memory_order_relaxed);
  g_stats.xdk_bypasses.fetch_add(1, std::memory_order_relaxed);

  if (base[app + 2649]) {
    ctx.r3.u64 = 1;
    return;
  }

  const bool full =
      rex::cvar::Query<bool>("pvz_full_version") ||
      ((rex::cvar::Query<uint32_t>("license_mask") & 1u) != 0) ||
      pvz::EvaluateGameEdition(pvz::io::AssetVfs::Global().GameDataRoot(),
                               rex::cvar::Query<bool>("pvz_test_unlock"))
          .full;
  if (full && !silent) {
    pvz::native::Frame frame(ctx, base, 96);
    pvz::native::Call(ctx, base, sub_821AFD38, 0x821AFD24, {app});
  }
  ctx.r3.u64 = full ? 1 : 0;
}
