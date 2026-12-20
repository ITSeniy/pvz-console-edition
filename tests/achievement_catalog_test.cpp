#include "achievement_catalog.h"
#include "achievement_notifications.h"

#include <chrono>
#include <filesystem>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

namespace {
using namespace rex::system;
using namespace rex::system::util;

// Minimal big-endian title database with one achievement and a localized XSTR.
struct Title {
  XbdfHeader header{0x58444246, 1, 2, 2, 0, 0};
  XbdfEntry table{1, 0x58414348, 0, 50};
  XbdfEntry strings{3, 3, 50, 42};
  XdbfSectionHeader xach{0x58414348, 1, 50, 1};
  XdbfAchievementTableEntry achievement{0, 1, 2, 3, 7, 25, 0, 8};
  XdbfSectionHeader xstr{0x58535452, 1, 42, 4};
  XdbfStringTableEntry title{0x8000, 3};
  char game[3]{'P', 'v', 'Z'};
  XdbfStringTableEntry label{1, 3};
  char name[3]{'N', 'e', 'u'};
  XdbfStringTableEntry description{2, 3};
  char earned[3]{'W', 'i', 'n'};
  XdbfStringTableEntry unachieved{3, 3};
  char locked[3]{'T', 'r', 'y'};
};
static_assert(sizeof(Title) == 24 + 2 * 18 + 50 + 42);
}  // namespace

int main() {
  using pvz::achievements::CanDisplay;
  CHECK(CanDisplay(false, 0, 0, 0));
  CHECK(CanDisplay(false, 0, -1, 0));
  CHECK(!CanDisplay(true, 0, 0, 0));
  CHECK(!CanDisplay(false, 21, 0, 0));
  CHECK(!CanDisplay(false, 0, 1, 0));
  CHECK(!CanDisplay(false, 0, 0, 1));

  namespace fs = std::filesystem;
  const auto dir = fs::temp_directory_path() /
      ("pvz-achievements-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  CHECK(fs::create_directory(dir));
  const auto save = dir / "584109FF.toml";
  Title title;
  const XdbfGameData db(reinterpret_cast<const uint8_t*>(&title), sizeof(title));
  uint64_t timestamp = 0;
  {
    AchievementManager manager;
    manager.SetUnlockSavePath(save);
    CHECK(manager.RegisterAchievement({1, "Existing"}));
    title.achievement.id = 1;
    pvz::RestoreAchievementZero(manager, db, XLanguage::kGerman);
    CHECK(!manager.FindAchievement(0));
    title.achievement.id = 0;
    pvz::RestoreAchievementZero(manager, db, XLanguage::kGerman);
    pvz::RestoreAchievementZero(manager, db, XLanguage::kEnglish);
    const auto list = manager.ListAchievements();
    CHECK(list.size() == 2 && list[0].id == 0 && list[1].label == "Existing");
    const auto zero = manager.FindAchievement(0);
    CHECK(zero && zero->label == "Neu" && zero->description == "Win");
    CHECK(zero->unachieved_description == "Try" && zero->gamerscore == 25);
    CHECK(zero->image_id == 7 && zero->flags == 8);
    CHECK(!manager.IsUnlocked(0) && !fs::exists(save));
    pvz::achievements::Notices queue;
    queue.Subscribe(manager);
    queue.Subscribe(manager);
    CHECK(!queue.Pending(10));
    int unlocks = 0, notifications = 0;
    manager.RegisterUnlockCallback([&](const AchievementEvent& e) {
      if (e.achievement.id == 0) ++unlocks;
    });
    manager.RegisterNotificationCallback([&](const AchievementEvent& e) {
      if (e.achievement.id == 0 && e.achievement.gamerscore == 25) ++notifications;
    });
    CHECK(manager.UnlockAchievement(0, AchievementNotification::kShow) == AchievementUnlockResult::kUnlocked);
    CHECK(manager.UnlockAchievement(0, AchievementNotification::kShow) == AchievementUnlockResult::kAlreadyUnlocked);
    CHECK(unlocks == 1 && notifications == 1 && fs::exists(save));
    timestamp = manager.GetUnlockTime(0);
    CHECK(timestamp != 0 && !manager.IsUnlocked(1));
    CHECK(manager.ShowAchievementNotification(1));
    CHECK(!queue.Pending(0) && queue.Pending(10));
    const auto first = queue.Take();
    const auto second = queue.Take();
    CHECK(first && first->id == 0 && first->time == timestamp);
    CHECK(second && second->id == 1 && !manager.IsUnlocked(1));
    CHECK(!queue.Pending(10) && !queue.Take());
    CHECK(manager.UnlockAchievement(1, AchievementNotification::kSuppress) ==
          AchievementUnlockResult::kUnlocked);
    CHECK(!queue.Pending(10));
    CHECK(manager.ShowAchievementNotification(0) && queue.Pending(10));
    CHECK(!queue.Pending(0) && !queue.Pending(11) && !queue.Take());
    CHECK(manager.ShowAchievementNotification(1) && queue.Pending(11));
    queue.Unsubscribe(manager);
    CHECK(manager.ShowAchievementNotification(0) && !queue.Pending(11) && !queue.Take());
  }
  AchievementManager restored;
  restored.SetUnlockSavePath(save);
  restored.LoadUnlockState();
  pvz::RestoreAchievementZero(restored, db, XLanguage::kGerman);
  CHECK(restored.IsUnlocked(0) && restored.GetUnlockTime(0) == timestamp);
  CHECK(restored.UnlockAchievement(0) == AchievementUnlockResult::kAlreadyUnlocked);
  CHECK(restored.ShowAchievementNotification(0));
  CHECK(fs::remove(save) && fs::remove(dir));
  return 0;
}
