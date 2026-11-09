// Xbox 584109FF / 0.0.1.4. Witnesses: xbox-layouts.csv, T18.
#pragma once
#include "Types.h"
#include "DataObjects.h"

namespace pvz::xbox {
struct MoreGamesAd {
  GuestPtr vtable;
  GuestPtr first;
  GuestPtr second;
  DataString text;
};
static_assert(offsetof(MoreGamesAd, vtable) == 0);
static_assert(offsetof(MoreGamesAd, first) == 4);
static_assert(offsetof(MoreGamesAd, second) == 8);
static_assert(offsetof(MoreGamesAd, text) == 0xC);
static_assert(sizeof(MoreGamesAd) == 0x28);
} // namespace pvz::xbox
