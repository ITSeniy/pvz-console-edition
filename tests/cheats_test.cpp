#include "cheats.h"
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <vector>

void check(bool value, std::source_location at = std::source_location::current()) {
  if (!value) {
    std::cerr << "Cheat check failed at " << at.line() << '\n';
    std::exit(1);
  }
}

int main() {
  using namespace pvz;
  using guest::Write;
  std::vector<uint8_t> memory(0x5000);
  auto* base = memory.data();
  constexpr uint32_t manager = 0x100, app = 0x1000, profile = 0x2000, board = 0x3000;
  constexpr std::array heights{0, 0, 0, 1000, 500, 100, 0};
  constexpr std::array offsets{2684, 2692, 2700, 2704, 2708, 2712, 2716};
  int calls = 0;
  uint32_t matched = 0;
  auto toggle = [&](size_t i) {
    return ToggleCheat(base, manager, app, i, [&](uint32_t target, uint32_t match) {
      check(target == board);
      ++calls;
      matched = match;
    });
  };
  check(!toggle(7) && !ReadCheat(base, 0, 0).allowed);
  check(!toggle(3));
  Write(base, app + 0x9FC, profile);
  for (size_t i = 0; i < heights.size(); ++i) {
    if (heights[i]) {
      Write(base, profile + 0x2E8, heights[i] - 1);
      check(!toggle(i) && !ReadCheat(base, app, i).allowed);
    }
    Write(base, profile + 0x2E8, heights[i]);
    check(toggle(i) && base[app + 0xAA0 + i] == 1);
    check(toggle(i) && !ReadCheat(base, app, i).enabled);
    Write(base, app + offsets[i], 0x4000 + uint32_t(i));
  }
  check(calls == 0);

  // A stale or foreign board cannot be treated as a pre-match preference.
  Write(base, app + 0x900, board);
  Write(base, board, layout::kBoard);
  check(!toggle(0));
  Write(base, manager + 0x18, 0x400);
  Write(base, 0x400, 0x500);
  Write(base, 0x500, 0x400);
  Write(base, 0x508, board);
  check(!toggle(0));
  Write(base, board + 0xF4, app);
  check(!toggle(5) && calls == 0);
  Write(base, profile + 0x2E8, 1000);
  for (size_t i = 0; i < offsets.size(); ++i) {
    check(toggle(i) && matched == 0x4000 + i && calls == int(i + 1));
    check(!ReadCheat(base, app, i).enabled); // Only the guest applies the effect.
  }
  Write(base, app + offsets[0], 0);
  check(!toggle(0) && calls == 7);
}
