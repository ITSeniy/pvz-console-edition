#include "recomp_achievements.h"
#include <rex/system/achievement_manager.h>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
  using namespace rex::system;
  const auto file = "recomp-achievements-test.log";
  std::filesystem::remove(file);
  AchievementManager manager;
  manager.RegisterAchievement({1, "Previous"});
  manager.RegisterAchievement({2, "New"});
  manager.UnlockAchievement(1);
  pvz::recomp::Start(manager, "test", true);
  pvz::recomp::Frame();
  pvz::recomp::Presence("Main menu");
  pvz::recomp::SaveLoaded();
  pvz::recomp::Casual("cheats");
  manager.ShowAchievementNotification(1);
  manager.UnlockAchievement(2);
  manager.UnlockAchievement(2);
  pvz::recomp::Stop(manager);
  std::ifstream in(file);
  std::string log((std::istreambuf_iterator<char>(in)), {});
  std::cout << log;
  for (auto line : {"Native list: 2 achievements", "Native achievement 1 (already had it",
                    "Native achievement 2", "Now playing: Main menu", "Save loaded",
                    "Casual (cheats)", "Casual (debug)", "game closed"})
    if (!log.contains(line)) return 1;
  for (auto event : {"Native achievement 1", "Native achievement 2"})
    if (log.find(event) != log.rfind(event)) return 1;
  return log.contains("Native achievement 2 (already") || log.contains("PROBLEM");
}
