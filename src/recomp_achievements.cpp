#include "recomp_achievements.h"
#include <rex/system/achievement_manager.h>
#include <rl_achievements.h>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <string>

namespace pvz::recomp {
namespace {
// The SDK has one channel per process. Unlock callbacks can run on a different
// thread from the frame pump, even after the callback has been removed.
std::mutex channel;
std::atomic_bool active{false};
rex::system::AchievementListenerHandle listener = 0;
std::string activity;

bool Enabled(const char* key) {
  const char* value = std::getenv(key);
  return value && *value;
}
}

void Start(rex::system::AchievementManager& manager, const char* version, bool assisted) {
  if (!Enabled("RL_SESSION") && !Enabled("RL_ACH_TEST")) return;
  const auto catalog = manager.ListAchievements();
  rl_ach_set_info("pvz-console-edition", version);
  for (const auto& a : catalog)
    rl_ach_native_define(a.id, a.label.c_str(), a.description.c_str(), a.gamerscore);
  // A missing connection at startup is retried by rl_ach_frame.
  rl_ach_init("x360", nullptr, nullptr);
  if (assisted) rl_ach_casual("debug");
  for (const auto& a : catalog)
    if (manager.IsUnlocked(a.id)) rl_ach_native_earlier(a.id);
  active = true;
  listener = manager.RegisterUnlockCallback([](const auto& event) {
    std::lock_guard lock(channel);
    if (active) rl_ach_native(event.achievement.id);
  });
}

void Stop(rex::system::AchievementManager& manager) {
  if (!active.exchange(false)) return;
  manager.UnregisterCallback(listener);
  std::lock_guard lock(channel);
  rl_ach_shutdown();
  activity = {};
}

void Frame() {
  if (!active) return;
  std::lock_guard lock(channel);
  if (active) rl_ach_frame();
}

void SaveLoaded() {
  if (!active) return;
  std::lock_guard lock(channel);
  if (active) rl_ach_save_loaded();
}

void Casual(const char* reason) {
  if (!active) return;
  std::lock_guard lock(channel);
  if (active) rl_ach_casual(reason);
}

void Presence(const char* text) {
  if (!active) return;
  std::lock_guard lock(channel);
  if (!active || activity == text) return;
  activity = text;
  rl_ach_presence(text);
}

bool Quiet() {
  if (!active) return false;
  std::lock_guard lock(channel);
  return active && rl_ach_connected() && rl_ach_quiet_toasts();
}
}
