#include "io/asset_vfs.h"
#include "io/adventure_save.h"
#include "guest_memory.h"
#include "io/pak_reader.h"
#include "io/guest_file_compat.h"
#include "io/guest_pak_slice.h"
#include "io/save_storage.h"
#include "portable_hash.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << "CHECK failed at line " << __LINE__ << ": " #expr << "\n";  \
      std::abort();                                                            \
    }                                                                          \
  } while (false)

namespace {

std::string ToHexLower(std::span<const unsigned char> digest) {
  constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(digest.size() * 2);
  for (unsigned char b : digest) {
    out.push_back(kHex[b >> 4]);
    out.push_back(kHex[b & 0x0F]);
  }
  return out;
}

uint32_t ReadBe32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

void TestGuestFileDispatch() {
  using namespace pvz::io;
  std::array<uint8_t, 128> mem{};
  CHECK(!NeedsXctdHeaderProbe(mem.data(), 0x822D15E4, 0));
  CHECK(!NeedsXctdHeaderProbe(mem.data(), 0x822D15E4, 4));
  pvz::guest::Write(mem.data(), 4, 64);
  pvz::guest::Write(mem.data(), 96, 0x8275A1EC);
  CHECK(NeedsXctdHeaderProbe(mem.data(), 0x822D15E4, 4));
  CHECK(!NeedsXctdHeaderProbe(mem.data(), 0x822D15E0, 4));
  pvz::guest::Write(mem.data(), 96, 0x822CDBB0);
  CHECK(!NeedsXctdHeaderProbe(mem.data(), 0x822D15E4, 4));
}

void TestLegacySaveNames() {
  using pvz::io::IsLegacySaveName;
  for (int i = 0; i <= 91; ++i) {
    CHECK(IsLegacySaveName("game_" + std::to_string(i) + ".dat"));
  }
  for (auto path : {"", "game_.dat", "game_92.dat", "game_100.dat", "game_-1.dat",
                    "game_00.dat", "game_+1.dat", "game_0a.dat", "Game_0.dat", "game_76.datX",
                    "../game_0.dat", "game:\\game_0.dat", "pvz_savegame.dat/game_0.dat"}) {
    CHECK(!IsLegacySaveName(path));
  }
}

void TestGuestPakAllocation() {
  pvz::io::GuestPakCache cache;
  unsigned attempts = 0;
  auto upload = [&] { return ++attempts == 1 ? 0u : attempts * 4096; };
  CHECK(!cache.GetOrUpload(0, 3, upload) && cache.Size() == 0);
  for (int i = 0; i < 10000; ++i) CHECK(cache.GetOrUpload(0, 3, upload) == 8192);
  CHECK(cache.GetOrUpload(1, 3, upload) == 12288);
  CHECK(cache.GetOrUpload(0, 4, upload) == 16384);
  CHECK(cache.Size() == 3 && attempts == 4);

  std::array<uint8_t, 1024> memory;
  memory.fill(0x55);
  const auto original = memory;
  std::array<uint8_t, 4> payload{1, 2, 3, 4};
  auto* base = memory.data();
  CHECK(!pvz::io::OpenGuestPFile(base, payload, [](uint32_t) { return 0u; }));
  CHECK(memory == original);

  // Simulate repeated guest delete/reuse and two independently open files.
  auto open = [&](uint32_t slot, std::span<const uint8_t> bytes) {
    uint32_t end = 0;
    const auto file = pvz::io::OpenGuestPFile(base, bytes, [&](uint32_t size) {
      CHECK(end == 0 && size < 256);
      end = slot + size;
      return slot;
    });
    CHECK(file == slot && pvz::guest::Read(base, file + 4) == 0);
    const auto record = pvz::guest::Read(base, file);
    CHECK(record >= file + 24 && record + 48 <= end);
    CHECK(pvz::guest::Read(base, record + 40) == 0);
    CHECK(pvz::guest::Read(base, record + 44) == bytes.size());
    const auto collection = pvz::guest::Read(base, record);
    CHECK(collection >= record + 48 && collection + 12 <= end);
    const auto data = pvz::guest::Read(base, collection + 8);
    CHECK(data >= collection + 12 && data < end && data + bytes.size() <= end);
    CHECK(std::equal(bytes.begin(), bytes.end(), base + data));
    CHECK(base[file - 1] == 0x55 && base[end] == 0x55);
    return data;
  };
  open(128, {});
  const auto first = open(384, payload);
  pvz::guest::Write(base, 388, 2);
  for (int i = 0; i < 10000; ++i) {
    payload[0] = uint8_t(i);
    open(128, payload);
  }
  CHECK(base[first] == 1 && pvz::guest::Read(base, 388) == 2);
  CHECK(cache.Size() == 3);
}

void TestNormalization() {
  using pvz::io::LowerAscii;
  using pvz::io::NormalizeAssetPath;
  CHECK(NormalizeAssetPath(R"(d:\images\gameIcon.dat)") == "images/gameIcon.dat");
  CHECK(NormalizeAssetPath(R"(GAME:\MAIN.PAK)") == "MAIN.PAK");
  CHECK(NormalizeAssetPath(R"(pvzsave:\B13E\\game_0.dat)") == "B13E/game_0.dat");
  CHECK(NormalizeAssetPath(R"(./pc//dualshock\a_button.ptx)") == "pc/dualshock/a_button.ptx");
  CHECK(LowerAscii("Properties/Resources.XML") == "properties/resources.xml");
}

void TestCaseInsensitiveResolver() {
  const auto tmp_root =
      std::filesystem::temp_directory_path() / "pvz_native_io_vfs_test";
  std::error_code ec;
  std::filesystem::remove_all(tmp_root, ec);

  const auto file_a = tmp_root / "SubDir" / "MixedCaseFile.DAT";
  const auto file_b = tmp_root / "pc" / "DualShock" / "ButtonA.ptx";
  const std::vector<uint8_t> payload_a{0x11, 0x22, 0x33, 0x44};
  const std::vector<uint8_t> payload_b{0xAA, 0xBB, 0xCC};
  CHECK(pvz::io::AssetVfs::WriteHostFileAtomic(file_a, payload_a.data(), payload_a.size()));
  CHECK(pvz::io::AssetVfs::WriteHostFileAtomic(file_b, payload_b.data(), payload_b.size()));

  pvz::io::AssetVfs vfs;
  vfs.Configure(tmp_root, tmp_root / "user", {});
  CHECK(vfs.ResolveGameFile(R"(game:\subdir\mixedcasefile.dat)").has_value());
  CHECK(vfs.ResolveGameFile(R"(d:\PC\DUALSHOCK\buttona.PTX)").has_value());

  const auto read_a = vfs.ReadFileBytes(R"(subdir\MIXEDCASEFILE.dat)");
  CHECK(read_a.has_value() && *read_a == payload_a);
  const auto read_b = vfs.ReadFileBytes(R"(pc/dualshock/buttona.ptx)");
  CHECK(read_b.has_value() && *read_b == payload_b);
  CHECK(!vfs.FileExists("missing/file.dat"));

  std::filesystem::remove_all(tmp_root, ec);
}

void TestPakAndXctdDecoding(const std::filesystem::path& assets_dir) {
  std::error_code ec;
  const auto main_pak = assets_dir / "main.pak";
  const auto en_pak = assets_dir / "en.pak";
  if (!std::filesystem::exists(main_pak, ec)) {
    std::cout << "Skipping asset-backed PAK checks (missing " << main_pak.string() << ")\n";
    return;
  }

  pvz::io::PakArchive main_arch;
  std::string error;
  if (!main_arch.LoadFromFile(main_pak, &error)) {
    std::cerr << "main.pak load failed: " << error << "\n";
    std::abort();
  }
  CHECK(!main_arch.Entries().empty());

  pvz::PortableHasher sha256(pvz::HashAlgorithm::kSha256);
  sha256.Update(main_arch.RawPakBytes().data(), main_arch.RawPakBytes().size());
  const std::string actual_sha = ToHexLower(sha256.Digest());
  constexpr std::string_view kExpectedMainPakSha256 =
      "c43eb9e1aa5686c25e5b44ff11841b1619f3934bc3a0ccc8a87417c85cf29f04";
  if (actual_sha != kExpectedMainPakSha256) {
    std::cerr << "Decoded main.pak SHA-256 mismatch: got " << actual_sha
              << " expected " << kExpectedMainPakSha256 << "\n";
    std::abort();
  }

  const auto* icon_entry = main_arch.Find(R"(IMAGES\GAMEICON.DAT)");
  CHECK(icon_entry != nullptr && icon_entry->size > 0);
  const auto* res_entry = main_arch.Find("properties/resources.xml");
  CHECK(res_entry != nullptr && res_entry->size > 0);

  for (const char* lang_pak : {"jp.pak", "de.pak", "es.pak", "fr.pak", "it.pak", "en.pak"}) {
    const auto p = assets_dir / lang_pak;
    if (!std::filesystem::exists(p, ec)) continue;
    pvz::io::PakArchive arch;
    if (!arch.LoadFromFile(p, &error)) {
      std::cerr << lang_pak << " load failed: " << error << "\n";
      std::abort();
    }
    CHECK(!arch.Entries().empty());
  }

  if (std::filesystem::exists(en_pak, ec)) {
    pvz::io::PakMountSet mounts;
    CHECK(mounts.Mount(main_pak, &error));
    CHECK(mounts.Mount(en_pak, &error));
    CHECK(mounts.ArchiveCount() == 2);
    CHECK(mounts.Find(R"(d:\properties\resources.xml)").has_value());
    CHECK(mounts.Find(R"(images\gameIcon.dat)").has_value());
    const auto matches = mounts.FindMatching("properties/*.xml");
    CHECK(!matches.empty());
  }
}

void TestSaveAndProfileStorage() {
  const auto tmp_root =
      std::filesystem::temp_directory_path() / "pvz_native_io_save_test";
  std::error_code ec;
  std::filesystem::remove_all(tmp_root, ec);

  pvz::io::AssetVfs vfs;
  vfs.Configure(tmp_root / "assets", tmp_root / "user", {});
  const pvz::io::SaveStorage storage(vfs);

  std::vector<uint8_t> prof_f(850), prof_e(1000), prof_d(160);
  for (size_t i = 0; i < prof_f.size(); ++i) prof_f[i] = uint8_t((i * 7 + 3) & 0xFF);
  for (size_t i = 0; i < prof_e.size(); ++i) prof_e[i] = uint8_t((i * 11 + 5) & 0xFF);
  for (size_t i = 0; i < prof_d.size(); ++i) prof_d[i] = uint8_t((i * 13 + 9) & 0xFF);

  CHECK(storage.WriteProfileSetting(pvz::io::kProfileSettingSummary, prof_f));
  CHECK(storage.WriteProfileSetting(pvz::io::kProfileSettingStats, prof_e));
  CHECK(storage.WriteProfileSetting(pvz::io::kProfileSettingExtra, prof_d));

  std::vector<uint8_t> out_f, out_e, out_d;
  CHECK(storage.ReadProfileSetting(pvz::io::kProfileSettingSummary, out_f) && out_f == prof_f);
  CHECK(storage.ReadProfileSetting(pvz::io::kProfileSettingStats, out_e) && out_e == prof_e);
  CHECK(storage.ReadProfileSetting(pvz::io::kProfileSettingExtra, out_d) && out_d == prof_d);

  CHECK(storage.WriteProfileSetting(pvz::io::kProfileSettingSummary, {}));
  CHECK(storage.ReadProfileSetting(pvz::io::kProfileSettingSummary, out_f) && out_f.empty());

  auto bad = storage.ProfileSettingWritePath(99);
  std::filesystem::create_directory(bad);
  const pvz::io::SaveStorage::ProfileBlock blocks[] = {
      {pvz::io::kProfileSettingStats, prof_f}, {99, prof_e}};
  CHECK(!storage.WriteProfileSettings(blocks));
  CHECK(storage.ReadProfileSetting(pvz::io::kProfileSettingStats, out_e) && out_e == prof_e);
  CHECK(std::filesystem::is_directory(bad));
  std::vector<uint8_t> save_payload(23000, 0x5A);
  for (size_t i = 0; i < save_payload.size(); ++i) save_payload[i] = uint8_t(i ^ 0xA5);
  const std::vector<uint8_t> thumb{0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};

  CHECK(storage.WriteSaveGame(save_payload, thumb));
  const auto header = storage.HeaderWritePath();
  std::filesystem::rename(header, header.string() + ".bak");
  std::filesystem::create_directory(header);
  auto changed = save_payload;
  changed[0] ^= 1;
  CHECK(!storage.WriteSaveGame(changed, thumb));
  std::vector<uint8_t> original;
  CHECK(storage.ReadSaveGame(original) && original == save_payload);
  CHECK(std::filesystem::remove(header));
  std::filesystem::rename(header.string() + ".bak", header);
#ifdef _WIN32
  // Allow the backup copy, then deny the last rename after the two metadata
  // files have already been published. Both must be rolled back.
  std::vector<uint8_t> header_before, recovered;
  CHECK(pvz::io::AssetVfs::ReadHostFile(header, header_before));
  HANDLE locked = CreateFileW(storage.SaveFileWritePath().c_str(), GENERIC_READ,
                              FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(locked != INVALID_HANDLE_VALUE);
  const std::vector<uint8_t> other_thumb{1, 2, 3};
  CHECK(!storage.WriteSaveGame(changed, other_thumb, u"Changed"));
  CHECK(!storage.DeleteSaveGame(pvz::io::kSaveGameFileName, false));
  CHECK(CloseHandle(locked));
  CHECK(storage.ReadSaveGame(original) && original == save_payload);
  CHECK(pvz::io::AssetVfs::ReadHostFile(header, recovered) && recovered == header_before);
  CHECK(pvz::io::AssetVfs::ReadHostFile(storage.ThumbnailWritePath(), recovered) && recovered == thumb);
#endif
  std::filesystem::create_directory(storage.SaveFileWritePath("blocked.dat"));
  CHECK(!storage.DeleteSaveGame("blocked.dat", false));
  CHECK(std::filesystem::remove(storage.SaveFileWritePath("blocked.dat")));
  CHECK(storage.DeleteSaveGame("missing.dat", false));
  CHECK(std::filesystem::exists(storage.SaveFileWritePath()));
  CHECK(std::filesystem::exists(storage.ThumbnailWritePath()));
  CHECK(std::filesystem::exists(storage.HeaderWritePath()));
  CHECK(std::filesystem::file_size(storage.HeaderWritePath()) == pvz::io::kContentHeaderSize);

  std::vector<uint8_t> hdr_bytes;
  CHECK(pvz::io::AssetVfs::ReadHostFile(storage.HeaderWritePath(), hdr_bytes));
  CHECK(hdr_bytes.size() == 328);
  CHECK(ReadBe32(hdr_bytes.data() + 0x000) == 1u);
  CHECK(ReadBe32(hdr_bytes.data() + 0x004) == 1u);
  CHECK(hdr_bytes[0x008] == 0x00 && hdr_bytes[0x009] == 'P');
  CHECK(std::string_view(reinterpret_cast<const char*>(hdr_bytes.data() + 0x108), 16) ==
        "pvz_savegame.dat");
  CHECK(ReadBe32(hdr_bytes.data() + 0x140) == pvz::io::kTitleId);

  std::vector<uint8_t> raw_game0;
  CHECK(pvz::io::AssetVfs::ReadHostFile(storage.SaveFileWritePath(), raw_game0));
  CHECK(raw_game0.size() == 20 + save_payload.size());
  const auto expected_sha = pvz::io::ComputeSha1(save_payload);
  CHECK(std::memcmp(raw_game0.data(), expected_sha.data(), 20) == 0);

  std::vector<uint8_t> loaded;
  pvz::io::SaveLoadStatus st = pvz::io::SaveLoadStatus::kCorrupt;
  CHECK(storage.ReadSaveGame(loaded, &st) && st == pvz::io::SaveLoadStatus::kOk);
  CHECK(loaded == save_payload);

  raw_game0[32] ^= 0xFF;
  CHECK(pvz::io::AssetVfs::WriteHostFileAtomic(
      storage.SaveFileWritePath(), raw_game0.data(), raw_game0.size()));
  CHECK(!storage.ReadSaveGame(loaded, &st) && st == pvz::io::SaveLoadStatus::kCorrupt);

  const std::vector<uint8_t> short_save(200, 0x00);
  CHECK(pvz::io::AssetVfs::WriteHostFileAtomic(
      storage.SaveFileWritePath(), short_save.data(), short_save.size()));
  CHECK(!storage.ReadSaveGame(loaded, &st) && st == pvz::io::SaveLoadStatus::kCorrupt);

  CHECK(storage.DeleteSaveGame());
  CHECK(!std::filesystem::exists(storage.SaveFileWritePath()));
  CHECK(!std::filesystem::exists(storage.ThumbnailWritePath()));
  CHECK(!std::filesystem::exists(storage.HeaderWritePath()));
  CHECK(!storage.ReadSaveGame(loaded, &st) && st == pvz::io::SaveLoadStatus::kNotFound);

  // Per-slot save file test (game_18.dat) + delete_container=false preserves siblings/header.
  CHECK(storage.WriteSaveGame(save_payload, thumb, pvz::io::kDefaultSaveDisplayName, 1u, "game_0.dat"));
  CHECK(storage.WriteSaveGame(save_payload, thumb, pvz::io::kDefaultSaveDisplayName, 1u, R"(pvzsave:\game_18.dat)"));
  CHECK(std::filesystem::exists(storage.SaveFileWritePath("game_18.dat")));
  CHECK(storage.ReadSaveGame(loaded, &st, "game_18.dat") && loaded == save_payload);
  CHECK(storage.DeleteSaveGame(R"(pvzsave:\game_18.dat)", /*delete_container=*/false));
  CHECK(!std::filesystem::exists(storage.SaveFileWritePath("game_18.dat")));
  CHECK(std::filesystem::exists(storage.SaveFileWritePath("game_0.dat")));
  CHECK(std::filesystem::exists(storage.HeaderWritePath()));

  std::filesystem::remove_all(tmp_root, ec);
}

}  // namespace

static void TestAdventureResume() {
  using namespace pvz::io;
  std::vector<uint8_t> data(22157);
  pvz::guest::Write(data.data(), 0, 0x0C000000);
  pvz::guest::Write(data.data(), 4, 0xFEEDDEAD);
  pvz::guest::Write(data.data(), 8, 8);
  pvz::guest::Write(data.data(), 16, 0x79560000);
  pvz::guest::Write(data.data(), 21535, 45);
  CHECK(SavedAdventureLevel(data) == 45);
  CHECK(StaleAdventureBoard(1, 1, 45));
  CHECK(StaleAdventureBoard(45, 0, 25));
  CHECK(!StaleAdventureBoard(45, 1, 45));
  CHECK(!StaleAdventureBoard(1, 0, 45));
  CHECK(!StaleAdventureBoard(0, 1, 45));
  CHECK(!StaleAdventureBoard(45, 1, 0));
  CHECK(!StaleAdventureBoard(45, 1, 51));
  CHECK(!SavedAdventureLevel(std::span(data).first(data.size() - 1)));
  for (auto index : {0, 4, 8, 16}) {
    data[index] ^= 1;
    CHECK(!SavedAdventureLevel(data));
    data[index] ^= 1;
  }
}

int main(int argc, char** argv) {
  TestAdventureResume();
  TestGuestFileDispatch();
  TestLegacySaveNames();
  TestGuestPakAllocation();
  TestNormalization();
  TestCaseInsensitiveResolver();
  const std::filesystem::path assets_dir =
      (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::path("assets");
  TestPakAndXctdDecoding(assets_dir);
  TestSaveAndProfileStorage();
  std::cout << "native_io_test passed\n";
  return 0;
}
