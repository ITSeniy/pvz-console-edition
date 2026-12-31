#include "recomplauncher.h"
#include "game_edition.h"
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>

REXCVAR_DEFINE_BOOL(pvz_prepare, false, "PvZ", "Import a game package without opening the game");

namespace pvz {
namespace {
namespace fs = std::filesystem;

void Progress(const char* line) {
  std::puts(line);
  std::fflush(stdout);
}

int Prepare(const fs::path& input) {
  const fs::path root = "assets";
  Progress("progress 0.01 Checking your copy");
  const auto installed = ImportedPackageSha256(root);
  const bool ready = !installed.empty() && GameFilesReady(root);
  const bool confirmed = rex::cvar::Query<std::string>("pvz_import_answer") == "full";
  if (input.empty()) {
    if (!ready) {
      Progress("wrong-input game Choose your Xbox 360 package or disc image again.");
      return 2;
    }
    if (confirmed && !EvaluateGameEdition(root).full) {
      if (!RecordFullEdition(root, installed).full) {
        Progress("Could not save your ownership declaration. Check folder permissions.");
        return 1;
      }
    }
    Progress("progress 1 Already built");
    return 0;
  }

  GameImport importer;
  const auto check = importer.Prepare(input);
  if (!check.ok) {
    std::printf("wrong-input game %s\n", check.error.c_str());
    return 2;
  }
  // An update must retain a declaration made in the game after Easy Setup.
  if (ready && check.package_sha256 == installed &&
      (!(confirmed || check.disc) || EvaluateGameEdition(root).full)) {
    Progress("progress 1 Already built");
    return 0;
  }
  Progress("progress 0.6 Installing verified game files");
  // Easy Setup owns a same-volume scratch directory and clears it even when
  // the user cancels by killing the process. Never put pending files in saves.
  fs::path scratch = ".recomplauncher-tmp";
  if (!fs::is_directory(fs::symlink_status(scratch))) scratch.clear();
  const auto result = importer.Install(root, confirmed, scratch);
  if (!result.receipt_written) {
    std::puts(result.reason.c_str());
    return 1;
  }
  Progress("progress 1 Game files ready");
  return 0;
}

fs::path LauncherRoot() {
#ifdef _WIN32
  const auto* data = _wgetenv(L"RECOMPLAUNCHER_DATA");
#else
  const auto* data = std::getenv("RECOMPLAUNCHER_DATA");
#endif
  // The launcher provides {install}/recompdata. Keep paths relative for SDKs
  // that convert absolute Windows paths through the active ANSI code page.
  if (data && *data) {
    auto path = fs::absolute(data).lexically_normal();
    if (path.filename().empty()) path = path.parent_path();
    return path.filename() == "recompdata" ? path.parent_path() : path;
  }
  // Skip Easy Setup and older launchers can supply only RECOMPLAUNCHER=1.
  auto dir = rex::filesystem::GetExecutableFolder();
#ifdef __APPLE__
  if (dir.filename() == "MacOS") return dir.parent_path().parent_path().parent_path();
#elif defined(_WIN32)
  if (dir.filename() == "build") return dir.parent_path();
#endif
  return dir;
}

void DefaultFlag(std::string_view key, std::string_view value) {
  if (rex::cvar::GetFlagSource(key) == rex::cvar::Source::kDefault)
    rex::cvar::SetFlagFromCommandLine(key, value);
}

bool EnvironmentIs(const char* key, std::string_view expected) {
  const auto* value = std::getenv(key);
  return value && value == expected;
}
}  // namespace

bool LauncherBigPicture() {
  return EnvironmentIs("RECOMPLAUNCHER", "1") && EnvironmentIs("RECOMPLAUNCHER_MODE", "bigpicture");
}

bool LauncherPlayStationPad() {
  return EnvironmentIs("RECOMPLAUNCHER", "1") && EnvironmentIs("RECOMPLAUNCHER_PAD", "playstation");
}

void InitializeLauncher() {
  const bool preparing = rex::cvar::Query<bool>("pvz_prepare");
  if (!preparing && !EnvironmentIs("RECOMPLAUNCHER", "1")) return;
  try {
    fs::path input;
    if (preparing) {
      const auto package = rex::cvar::Query<std::string>("pvz_unlock_package");
      if (!package.empty())
        input = fs::absolute(fs::path(std::u8string(package.begin(), package.end())));
    }
    fs::current_path(LauncherRoot());
    if (preparing) std::exit(Prepare(input));

    // Share existing imports, saves and Xbox unlocks with Start.bat/start.sh.
    DefaultFlag("game_data_root", "assets");
    DefaultFlag("user_data_root", "runtime-data/user");
    DefaultFlag("cache_root", "recompdata/cache");
    DefaultFlag("pvz_mouse_cursor", "true");
    if (LauncherBigPicture() && rex::cvar::GetFlagSource("fullscreen") == rex::cvar::Source::kDefault)
      DefaultFlag("pvz_display_mode", "borderless");
    fs::create_directories("recompdata/logs");
    DefaultFlag("log_file", "recompdata/logs/pvz.log");
    DefaultFlag("log_flush_interval", "1");
  } catch (const fs::filesystem_error&) {
    std::fputs("Cannot access the game folder. Check the installation and its permissions.\n", stderr);
    std::exit(1);
  }
}
}  // namespace pvz
