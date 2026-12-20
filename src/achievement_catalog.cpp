#include "achievement_catalog.h"

#include <algorithm>
#include <mutex>
#include <utility>

namespace pvz {
void RestoreAchievementZero(rex::system::AchievementManager& manager,
                            const rex::system::util::XdbfGameData& db,
                            rex::system::XLanguage language) {
  if (!db.is_valid() || manager.FindAchievement(0)) return;
  const auto entries = db.GetAchievements();
  const auto zero = std::find_if(entries.begin(), entries.end(),
                                 [](const auto& entry) { return entry.id == 0; });
  if (zero == entries.end()) return;

  const auto locale = db.GetExistingLanguage(language);
  rex::system::AchievementInfo info;
  info.id = zero->id;
  info.label = db.GetStringTableEntry(locale, zero->label_id);
  info.description = db.GetStringTableEntry(locale, zero->description_id);
  info.unachieved_description = db.GetStringTableEntry(locale, zero->unachieved_id);
  info.image_id = zero->image_id;
  info.gamerscore = zero->gamerscore;
  info.flags = zero->flags;

  // ReXGlue 0.10.0 filters ID 0 in both ReplaceAchievements and
  // RegisterAchievement. Only the catalog needs repair. Keep the SDK's own
  // unlock state, callbacks and save path. Remove when the SDK accepts zero.
  std::lock_guard lock(manager.mutex_);
  auto& catalog = manager.achievements_;
  if (std::none_of(catalog.begin(), catalog.end(), [](const auto& item) { return item.id == 0; })) {
    catalog.insert(catalog.begin(), std::move(info));
  }
}
}  // namespace pvz
