#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace pvz {
struct GameEdition {
  bool full = false;
  std::string reason;
  bool receipt_written = false;
};
// This validates content plus an ownership declaration, not an Xbox license.
GameEdition EvaluateGameEdition(const std::filesystem::path& game_data_root, bool test_unlock = false);
// Checks an XBLA LIVE/PIRS package: TitleID and the supported content hashes.
// Errors are short sentences for the in-game dialog.
// An Xbox 360 disc image is accepted too: the game's package is read from
// it, and owning the disc implies the full game (`disc`).
struct PackageCheck {
  bool ok = false;
  std::string error;
  std::string package_sha256;
  bool disc = false;
};
PackageCheck InspectGamePackage(const std::filesystem::path& package);
bool GameFilesReady(const std::filesystem::path& game_data_root);
// Keep the verified bytes until the player confirms the edition. Cancelling
// at the prompt discards them without changing the existing installation.
class GameImport {
 public:
  PackageCheck Prepare(const std::filesystem::path& package);
  GameEdition Install(const std::filesystem::path& root, bool full,
                      const std::filesystem::path& scratch = {}) const;

 private:
  struct File { std::filesystem::path path; std::vector<unsigned char> content; };
  std::vector<File> files_;
  PackageCheck check_;
};
// Writes the import receipt (same format as scripts/import_game.py) and
// re-evaluates the edition. Full needs the owner's full-copy declaration.
GameEdition RecordImport(const std::filesystem::path& game_data_root, const std::string& package_sha256,
    bool owner_confirmed_full, bool disc = false);
GameEdition RecordFullEdition(const std::filesystem::path& game_data_root, const std::string& package_sha256);
// Package hash from an existing receipt, or empty without a valid import.
std::string ImportedPackageSha256(const std::filesystem::path& game_data_root);
}
