#pragma once

#include <atomic>
#include <cstdint>
#include <rex/ppc/context.h>
#include <rex/ui/virtual_key.h>

namespace pvz::achievements {
// Window input publishes only commands. Widget addresses stay on the guest thread.
inline std::atomic_bool requested{false}, visible{false}, close_requested{false};
inline std::atomic_int steps{0};

inline bool Key(rex::ui::VirtualKey key, bool shortcut) {
  using K = rex::ui::VirtualKey;
  if (!visible.load()) {
    if (shortcut) requested.store(true);
    return shortcut;
  }
  if (shortcut || key == K::kEscape) close_requested.store(true);
  else if (key == K::kLeft || key == K::kUp || key == K::kPrior || key == K::kW) --steps;
  else if (key == K::kRight || key == K::kDown || key == K::kNext || key == K::kS ||
           key == K::kReturn) ++steps;
  return true;
}

void Show(PPCContext& ctx, uint8_t* base, uint32_t app, uint32_t manager);
void Update(PPCContext& ctx, uint8_t* base, uint32_t manager);
void Removed(PPCContext& ctx, uint8_t* base, uint32_t dialog);
void Notify(PPCContext& ctx, uint8_t* base, uint32_t manager,
            uint32_t (*top_root)(uint32_t, uint8_t*));
bool Pad(uint32_t button, uint32_t player);
bool Scroll(uint32_t root, int delta);
bool Release(uint8_t* base, uint32_t button, uint32_t action);
}  // namespace pvz::achievements
