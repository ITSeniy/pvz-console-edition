#pragma once

#include "guest_layout.h"
#include "widget_tree.h"
#include <array>
#include <string_view>

namespace pvz {
// Indexed in LawnApp preference order. The typing checks also include
// alternate spellings, so their offsets are not consecutive.
struct Cheat {
  std::u16string_view name;
  uint32_t check;
  int height;
};
inline constexpr std::array kCheats{
    Cheat{u"mustache", 2684, 0}, Cheat{u"trickedout", 2692, 0}, Cheat{u"future", 2700, 0},
    Cheat{u"pinata", 2704, 1000}, Cheat{u"dance", 2708, 500}, Cheat{u"daisies", 2712, 100},
    Cheat{u"sukhbir", 2716, 0}};
inline constexpr uint32_t kCheatPreferences = 0xAA0;

struct CheatState {
  bool enabled = false;
  bool allowed = false;
  bool operator==(const CheatState&) const = default;
};

inline CheatState ReadCheat(uint8_t* base, uint32_t app, size_t index) {
  if (!app || index >= kCheats.size()) return {};
  const auto profile = guest::Read(base, app + 0x9FC);
  const int height = profile ? int32_t(guest::Read(base, profile + 0x2E8)) : 0;
  const int required = kCheats[index].height;
  return {base[app + kCheatPreferences + index] != 0, !required || height >= required};
}

// Recheck the current profile on activation, even for a previously enabled row.
template<class Evaluate>
bool ToggleCheat(uint8_t* base, uint32_t manager, uint32_t app, size_t index, Evaluate evaluate) {
  const auto state = ReadCheat(base, app, index);
  if (!state.allowed) return false;
  const auto board = guest::Read(base, app + 0x900);
  if (board) {
    if (!manager || !guest::LiveWidget(base, manager, board) ||
        guest::Read(base, board) != layout::kBoard || layout::BoardApp(base, board) != app) return false;
    const auto check = guest::Read(base, app + kCheats[index].check);
    if (!check) return false;
    evaluate(board, check);
  } else {
    // Board's constructor copies these preferences when a match starts.
    base[app + kCheatPreferences + index] = !state.enabled;
  }
  return true;
}
}  // namespace pvz
