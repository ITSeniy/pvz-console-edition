#pragma once

#include <rex/system/achievement_manager.h>
#include <rex/system/util/xdbf_utils.h>

namespace pvz {
// Called after the SDK loads the title catalog and before guest execution.
void RestoreAchievementZero(rex::system::AchievementManager& manager,
                            const rex::system::util::XdbfGameData& db,
                            rex::system::XLanguage language);
}  // namespace pvz
