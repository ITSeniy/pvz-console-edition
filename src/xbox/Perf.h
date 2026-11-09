// Partial Xbox performance layouts. T18 Xbox instruction witnesses in xbox-layouts.csv.
#pragma once
#include "Types.h"
namespace pvz::xbox {
struct HesitationBracket {
  char label[0x100];
  rex::be<int32_t> start;
};
struct HesitationState {
  uint8_t unknown_0[8];
  uint8_t timer[0x1C]; // Opaque timer passed to 824B7D88, never interpreted here.
  rex::be<int32_t> depth;
  uint8_t enabled;
};
struct PerfMap {
  GuestPtr proxy;
  uint8_t unknown_4[0x14];
  GuestPtr head;
};
struct PerfNode {
  GuestPtr left;
  uint8_t unknown_4[0xC];
  GuestPtr name;
  uint8_t unknown_14[0x14];
  rex::be<double> total;
  rex::be<double> longest;
  uint8_t unknown_38[4];
  rex::be<int32_t> calls;
};
static_assert(offsetof(HesitationBracket, label) == 0);
static_assert(offsetof(HesitationBracket, start) == 0x100);
static_assert(sizeof(HesitationBracket) == 0x104);
static_assert(offsetof(HesitationState, timer) == 8);
static_assert(offsetof(HesitationState, depth) == 0x24);
static_assert(offsetof(HesitationState, enabled) == 0x28);
static_assert(sizeof(HesitationState) == 0x2C);
static_assert(offsetof(PerfMap, proxy) == 0);
static_assert(offsetof(PerfMap, head) == 0x18);
static_assert(sizeof(PerfMap) == 0x1C);
static_assert(offsetof(PerfNode, left) == 0);
static_assert(offsetof(PerfNode, name) == 0x10);
static_assert(offsetof(PerfNode, total) == 0x28);
static_assert(offsetof(PerfNode, longest) == 0x30);
static_assert(offsetof(PerfNode, calls) == 0x3C);
static_assert(sizeof(PerfNode) == 0x40);
} // namespace pvz::xbox
