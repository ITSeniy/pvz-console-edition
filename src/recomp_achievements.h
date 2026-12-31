#pragma once

namespace rex::system { class AchievementManager; }

namespace pvz::recomp {
void Start(rex::system::AchievementManager& manager, const char* version, bool assisted);
void Stop(rex::system::AchievementManager& manager);
void Frame();
void SaveLoaded();
void Casual(const char* reason);
void Presence(const char* activity);
bool Quiet();
}
