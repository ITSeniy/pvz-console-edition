#pragma once

#include <rex/system/achievement_manager.h>
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>

namespace pvz::achievements {
inline bool CanDisplay(bool paused, int32_t tutorial, int32_t remaining, uint32_t queued) {
  return !paused && tutorial <= 0 && remaining <= 0 && !queued;
}

struct Notice {
  uint32_t id;
  uint64_t time;
};

// Only the game thread observes the profile and consumes events. SDK callbacks
// can be dispatched on other threads, including while a listener is removed.
class Notices {
 public:
  void Subscribe(rex::system::AchievementManager& manager) {
    if (handle_) return;
    // A prior dispatch may still hold the previous inbox after Unsubscribe.
    inbox_ = std::make_shared<Inbox>();
    profile_ = 0;
    handle_ = manager.RegisterNotificationCallback([inbox = inbox_](const auto& event) {
      std::lock_guard lock(inbox->mutex);
      if (!inbox->active) return;
      inbox->events.push_back({event.achievement.id, event.unlocked_at_filetime});
      inbox->pending = true;
    });
  }

  void Unsubscribe(rex::system::AchievementManager& manager) {
    if (!handle_) return;
    manager.UnregisterCallback(handle_);
    handle_ = 0;
    std::lock_guard lock(inbox_->mutex);
    inbox_->active = false;
    inbox_->events.clear();
    inbox_->pending = false;
  }

  bool Pending(uint64_t profile) {
    if (!profile || !inbox_) return false;
    if (profile_ && profile != profile_) {
      std::lock_guard lock(inbox_->mutex);
      inbox_->events.clear();
      inbox_->pending = false;
    }
    profile_ = profile;
    return inbox_->pending.load();
  }

  std::optional<Notice> Take() {
    if (!inbox_) return std::nullopt;
    std::lock_guard lock(inbox_->mutex);
    if (inbox_->events.empty()) return std::nullopt;
    const auto item = inbox_->events.front();
    inbox_->events.pop_front();
    inbox_->pending = !inbox_->events.empty();
    return item;
  }

 private:
  struct Inbox {
    std::mutex mutex;
    std::deque<Notice> events;
    bool active = true;
    std::atomic_bool pending{false};
  };
  std::shared_ptr<Inbox> inbox_;
  rex::system::AchievementListenerHandle handle_ = 0;
  uint64_t profile_ = 0;
};

inline Notices notices;
}  // namespace pvz::achievements
