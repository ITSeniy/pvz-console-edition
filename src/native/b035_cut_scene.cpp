// B035. Complete Xbox 584109FF / 0.0.1.4 translation of CutScene::AnimateBoard, T20.
// Reading aid only: research/pvz-pc Lawn/CutScene.cpp (MIT). Behaviour comes from the Xbox body.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/CutScene.h"
#include "xbox/TitleScreen.h"
#include "native/guest_call.h"
#include <array>
#include <bit>
PVZ_NATIVE_BATCH(b035)
REX_EXTERN(sub_821323F8);
REX_EXTERN(sub_82135550);
REX_EXTERN(sub_8214B058);
REX_EXTERN(sub_821799E8);
REX_EXTERN(sub_82179C20);
REX_EXTERN(sub_82179C98);
REX_EXTERN(sub_82179DA0);
REX_EXTERN(sub_8217B578);
REX_EXTERN(sub_821960A0);
REX_EXTERN(sub_821A8258);
REX_EXTERN(sub_821A8988);
REX_EXTERN(sub_821A89F0);
REX_EXTERN(sub_821A8EE0);
REX_EXTERN(sub_821A8F48);
REX_EXTERN(sub_821A9000);
REX_EXTERN(sub_821A99A0);
REX_EXTERN(sub_821A9CD8);
REX_EXTERN(sub_821B0040);
REX_EXTERN(sub_821C8960);
REX_EXTERN(sub_821DFA98);
REX_EXTERN(sub_821E2550);
REX_EXTERN(sub_821E3220);
REX_EXTERN(sub_8227B4C8);
REX_EXTERN(sub_8227FC10);
REX_EXTERN(sub_824A5F48);
REX_EXTERN(sub_824AC940);
namespace {
using namespace pvz::xbox;
using pvz::guest::Float;
using pvz::guest::Read;
using pvz::guest::Write;
using pvz::native::Call;
using pvz::native::Frame;

const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}
template <class Function> void Go(PPCContext& c, uint8_t* b, Function f, uint32_t lr) {
  c.lr = lr;
  f(c, b);
}
void VCall(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t slot, uint32_t lr,
           std::initializer_list<uint32_t> args) {
  pvz::native::Args(ctx, args);
  ctx.ctr.u64 = Read(base, Read(base, self) + slot);
  ctx.lr = lr;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}
// TodAnimateCurve's six integer arguments in guest registers r3..r8.
uint32_t Curve(PPCContext& c, uint8_t* b, uint32_t lr, std::initializer_list<uint32_t> args) {
  Call(c, b, sub_8227B4C8, lr, args);
  return c.r3.u32;
}
template <class Function>
void Spawn(PPCContext& c, uint8_t* b, Function f, uint32_t lr, uint32_t app, uint32_t r6, uint32_t r7,
           double f1, double f2) {
  c.r3.u64 = app;
  c.r6.u64 = r6;
  c.r7.u64 = r7;
  c.f1.f64 = f1;
  c.f2.f64 = f2;
  Go(c, b, f, lr);
}
void ResizeMenus(PPCContext& c, uint8_t* b, uint32_t self, uint32_t height, uint32_t lr924, uint32_t lr928,
                 uint32_t lr91c) {
  const auto resize = [&](uint32_t offset, uint32_t lr) {
    const uint32_t widget = Read(b, Read(b, self) + offset);
    if (widget)
      VCall(c, b, widget, 0x80, lr, {widget, Read(b, widget + 0x40), height});
  };
  resize(kCutSceneAppMenu, lr924);
  resize(kCutSceneAppMenu2, lr928);
  resize(kCutSceneAppMenu3, lr91c);
}
void AnimateBoard(PPCContext& c, uint8_t* b) {
  c.fpscr.disableFlushMode();
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0xE0);
  const uint32_t sp = c.r1.u32;
  auto& s = At<CutScene>(b, self);
  constexpr uint32_t kFloats = 0x820B5310;
  const uint32_t offset = uint32_t(s.offset);
  const uint32_t end1 = offset + Read(b, 0x82819040);
  const uint32_t mid = offset + Read(b, 0x82D0BD2C);
  const uint32_t pendingTime = Read(b, 0x82D0BD08);
  const uint32_t startTime = Read(b, 0x82D0BD10);
  const uint32_t end2 = offset + Read(b, 0x82D0BD30);
  const uint32_t begin = offset + 0x5DC;
  const uint32_t f30Bits = Read(b, 0x820B5290);
  if (int32_t(offset) > 0) {
    if (Read(b, self + 8) == Read(b, 0x82819044)) {
      Call(c, b, sub_821A99A0, 0x8217B7B0, {uint32_t(s.app)});
      uint32_t app = s.app;
      VCall(c, b, app, 0x14C, 0x8217B7C4, {app});
      if (c.r3.s32 == 0)
        Call(c, b, sub_824A5F48, 0x8217B7DC,
             {Read(b, uint32_t(s.app) + kLawnAppWidgetManager), uint32_t(s.board)});
      app = s.app;
      if (int32_t(Read(b, app + kCutSceneAppLevel)) == 0x48) {
        Call(c, b, sub_821A9000, 0x8217B7F4, {app, Read(b, app + 0xA14)});
        const uint32_t reanim = c.r3.u32;
        c.f1.f64 = Float(b, kFloats + 0x54);
        Call(c, b, sub_821E2550, 0x8217B810, {reanim, 0x820B9C80, 3, 0});
        const uint32_t f0Bits = Read(b, kFloats + 0x264);
        Write(b, reanim + 0x48, f30Bits);
        Write(b, reanim + 0x54, f0Bits);
      }
    }
    if (Read(b, self + 8) == pendingTime) {
      const uint32_t pending = uint32_t(s.pending_id);
      if (int32_t(pending) != -1) {
        Call(c, b, sub_821A9CD8, 0x8217B83C, {uint32_t(s.app), pending});
        s.pending_id = -1;
      }
    }
    if (Read(b, self + 8) == startTime) {
      Call(c, b, sub_82179C98, 0x8217B858, {self});
      if (uint8_t(c.r3.u32))
        s.time = int32_t(end2);
    }
  }
  c.r7.u64 = 0xDC; // The Xbox body keeps r7 across this call and reuses it below.
  Call(c, b, sub_82179DA0, 0x8217B874, {self});
  uint32_t scroll = uint8_t(c.r3.u32) ? c.r7.u32 : 0;
  if (!(int32_t(s.time) > int32_t(begin))) {
    const uint32_t board = s.board;
    VCall(c, b, board, 0x80, 0x8217B8AC, {board, scroll, 0});
  }
  if (int32_t(s.time) > int32_t(begin) && int32_t(s.time) <= int32_t(end1)) {
    const uint32_t width = 0x49C - Read(b, uint32_t(s.app) + 0x108);
    scroll = Curve(c, b, 0x8217B8E0, {begin, end1, uint32_t(s.time), uint32_t(-int32_t(scroll)), width, 4});
    const uint32_t y = Curve(c, b, 0x8217B900, {begin, end1, uint32_t(s.time), 0, 0x320, 4});
    Write(b, uint32_t(s.board) + kBoardScrollOffset, uint32_t(-int32_t(y)));
    const uint32_t board = s.board;
    VCall(c, b, board, 0x80, 0x8217B928, {board, uint32_t(-int32_t(scroll)), 0});
  }
  Call(c, b, sub_821323F8, 0x8217B930, {uint32_t(s.board)});
  constexpr uint32_t kGlobals = 0x82D0BD14;
  if (uint8_t(c.r3.u32)) {
    const uint32_t from = uint32_t(s.offset) + Read(b, kGlobals),
                   to = uint32_t(s.offset) + Read(b, kGlobals + 4);
    if (int32_t(s.time) > int32_t(from) && int32_t(s.time) <= int32_t(to)) {
      const uint32_t h = Curve(c, b, 0x8217B97C, {from, to, uint32_t(s.time), 0x2D0, 0, 4});
      ResizeMenus(c, b, self, h, 0x8217B9AC, 0x8217B9D8, 0x8217BA04);
    }
    const uint32_t from2 = uint32_t(s.offset) + Read(b, kGlobals + 8);
    const uint32_t to2 = uint32_t(s.offset) + Read(b, kGlobals + 0xC);
    if (int32_t(s.time) > int32_t(from2) && int32_t(s.time) <= int32_t(to2)) {
      const uint32_t h = Curve(c, b, 0x8217BA44, {from2, to2, uint32_t(s.time), 0, 0x2D0, 4});
      ResizeMenus(c, b, self, h, 0x8217BA74, 0x8217BAA0, 0x8217BACC);
    }
  }
  if (int32_t(s.time) > int32_t(mid)) {
    const uint32_t width = 0x49C - Read(b, uint32_t(s.app) + 0x108);
    const uint32_t x = Curve(c, b, 0x8217BAF8, {mid, end2, uint32_t(s.time), width, 0, 4});
    const uint32_t y = Curve(c, b, 0x8217BB18, {mid, end2, uint32_t(s.time), 0x320, 0, 4});
    Write(b, uint32_t(s.board) + kBoardScrollOffset, uint32_t(-int32_t(y)));
    const uint32_t board = s.board;
    VCall(c, b, board, 0x80, 0x8217BB40, {board, uint32_t(-int32_t(x)), 0});
  }
  c.r5.u64 = 0; // The callee leaves r5 alone, so the zero below is the Xbox value on this path.
  Call(c, b, sub_821323F8, 0x8217BB50, {uint32_t(s.board)});
  uint32_t delay = c.r5.u32;
  if (!uint8_t(c.r3.u32)) {
    const uint32_t sum =
        uint32_t(s.field_1c) + uint32_t(s.field_18) + uint32_t(s.field_10) + uint32_t(s.field_0c);
    delay = sum - Read(b, 0x82D0BD14) + Read(b, 0x82D0BD30);
  }
  const uint32_t seedStart = uint32_t(s.offset) + Read(b, 0x82D0BD24) + delay;
  const uint32_t seedEnd = uint32_t(s.offset) + Read(b, 0x82D0BD28) + delay;
  Call(c, b, sub_821A89F0, 0x8217BBB4, {uint32_t(s.app)});
  bool idle = !uint8_t(c.r3.u32);
  if (idle) {
    Call(c, b, sub_82179C20, 0x8217BBCC, {self});
    idle = !uint8_t(c.r3.u32);
  }
  if (idle && int32_t(s.time) > int32_t(seedStart) && int32_t(s.time) <= int32_t(seedEnd)) {
    Call(c, b, sub_824AC940, 0x8217BBF8, {Read(b, 0x82D0A7AC)});
    const uint32_t depart = uint32_t(-c.r3.s32);
    const uint32_t y = Curve(c, b, 0x8217BC14, {seedStart, seedEnd, uint32_t(s.time), depart, 0, 4});
    const uint32_t board = s.board;
    const uint32_t bank = Read(b, board + kBoardSeedBankWidget);
    Write(b, bank + 0x24, 0);
    Write(b, bank + 0x28, y);
    const uint32_t second = Read(b, board + kBoardSecondSeedBankWidget);
    if (second) {
      const int32_t level = int32_t(Read(b, uint32_t(s.app) + kCutSceneAppLevel));
      const bool vs = level >= 0x4D && level <= 0x59;
      Write(b, second + 0x28, y);
      Write(b, second + 0x24, vs ? 0x1E0 : 0x193);
    }
  }
  const uint32_t fadeStart = uint32_t(s.offset) + Read(b, 0x82D0BD34);
  const uint32_t fadeEnd = uint32_t(s.offset) + Read(b, 0x82D0BD38);
  if (int32_t(s.time) > int32_t(fadeStart)) {
    const int32_t level = int32_t(Read(b, uint32_t(s.app) + kCutSceneAppLevel));
    if (level != 0x4A) {
      const bool zenLevel = level == 0x13;
      const uint32_t x = zenLevel ? 0x40u : 0u;
      const uint32_t x1 =
          Curve(c, b, zenLevel ? 0x8217BCCC : 0x8217BD1C, {fadeStart, fadeEnd, uint32_t(s.time), x, x, 4});
      const uint32_t alpha = Curve(c, b, zenLevel ? 0x8217BCEC : 0x8217BD3C,
                                   {fadeStart, fadeEnd, uint32_t(s.time), 0xFF, 0x80, 3});
      Write(b, Read(b, uint32_t(s.board) + kBoardSeedBankWidget) + 0x44, alpha);
      const uint32_t bank = Read(b, uint32_t(s.board) + kBoardSeedBankWidget);
      const uint32_t keepY = Read(b, bank + 0x28);
      Write(b, bank + 0x24, x1);
      Write(b, bank + 0x28, keepY);
      if (!zenLevel && Read(b, uint32_t(s.board) + kBoardSecondSeedBankWidget)) {
        const int32_t current = int32_t(Read(b, uint32_t(s.app) + kCutSceneAppLevel));
        const bool vs = current >= 0x4D && current <= 0x59;
        const uint32_t alpha2 =
            Curve(c, b, 0x8217BDA8, {fadeStart, fadeEnd, uint32_t(s.time), 0xFF, 0x80, 3});
        const uint32_t x2 = vs ? 0x1E0u : 0x193u;
        Write(b, Read(b, uint32_t(s.board) + kBoardSecondSeedBankWidget) + 0x44, alpha2);
        const uint32_t second = Read(b, uint32_t(s.board) + kBoardSecondSeedBankWidget);
        const uint32_t y2 = Read(b, second + 0x28);
        Write(b, second + 0x24, x2);
        Write(b, second + 0x28, y2);
      }
    }
  }
  if (int32_t(s.field_0c) > 0) {
    const uint32_t flashStart = uint32_t(s.offset) + Read(b, 0x82D0BD3C);
    const uint32_t flashEnd = uint32_t(s.offset) + Read(b, 0x82D0BD40);
    const uint32_t flash = Curve(c, b, 0x8217BE24, {flashStart, flashEnd, uint32_t(s.time), 0, 0x3E8, 1});
    Write(b, uint32_t(s.board) + kBoardFadeValue, flash);
    if (uint32_t(s.time) == flashStart) {
      Call(c, b, sub_821A8258, 0x8217BE44, {uint32_t(s.app), 0x21});
      const int32_t storm = int32_t(Read(b, uint32_t(s.board) + kBoardStormMode));
      const uint32_t app = s.app;
      if (storm == 1) {
        const double zero = Float(b, 0x820B5244);
        Spawn(c, b, sub_821A8EE0, 0x8217BE74, app, 0x186A1, 2, zero, zero);
        Spawn(c, b, sub_821A8F48, 0x8217BF70, uint32_t(s.app), 0x186A2, 0x14, Float(b, kFloats + 0x250),
              Float(b, kFloats + 0x8C8));
      } else if (storm == 2) {
        const double zero = Float(b, 0x820B5244);
        Spawn(c, b, sub_821A8EE0, 0x8217BEAC, app, 0x186A1, 2, zero, Float(b, kFloats + 0x8CC));
        Spawn(c, b, sub_821A8EE0, 0x8217BEC8, uint32_t(s.app), 0x186A1, 2, zero, Float(b, kFloats + 0x6D0));
        const double x = Float(b, kFloats + 0x250);
        Spawn(c, b, sub_821A8F48, 0x8217BEE8, uint32_t(s.app), 0x186A2, 0x14, x, Float(b, kFloats + 0x8D0));
        Spawn(c, b, sub_821A8F48, 0x8217BF70, uint32_t(s.app), 0x186A2, 0x14, x, Float(b, kFloats + 0x8D4));
      } else if (storm == 4) {
        const double x = Float(b, kFloats + 0x1E8);
        Spawn(c, b, sub_821A8EE0, 0x8217BF18, app, 0x186A1, 2, x, Float(b, kFloats + 0x8D8));
        Spawn(c, b, sub_821A8EE0, 0x8217BF34, uint32_t(s.app), 0x186A1, 2, x, Float(b, kFloats + 0x4AC));
        const double x2 = Float(b, kFloats + 0x23C);
        Spawn(c, b, sub_821A8F48, 0x8217BF54, uint32_t(s.app), 0x186A2, 0x14, x2,
              std::bit_cast<float>(f30Bits));
        Spawn(c, b, sub_821A8F48, 0x8217BF70, uint32_t(s.app), 0x186A2, 0x14, x2, Float(b, kFloats + 0x8DC));
      }
    }
    if (uint32_t(s.time) == flashEnd)
      Call(c, b, sub_8227FC10, 0x8217BF8C, {Read(b, uint32_t(s.app) + kCutSceneAppChallenge), 0x21});
  }
  if (int32_t(s.field_10) > 0 &&
      uint32_t(s.time) == uint32_t(s.field_0c) + Read(b, 0x82D0BD44) + uint32_t(s.offset)) {
    b[uint32_t(s.board) + kBoardShakeFlag] = 1;
    Call(c, b, sub_8217B578, 0x8217BFCC, {self});
  }
  if (uint32_t(s.time) == mid)
    Call(c, b, sub_821799E8, 0x8217BFE0, {self});
  Call(c, b, sub_82179C20, 0x8217BFE8, {self});
  if (!uint8_t(c.r3.u32)) {
    constexpr uint32_t kTable = 0x82D0BDA0;
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t startAt =
          Read(b, kTable + i * 4) + uint32_t(s.field_10) + uint32_t(s.field_0c) + uint32_t(s.offset);
      const uint32_t endAt = startAt + 0xFA;
      if (!(int32_t(s.time) > int32_t(startAt)))
        continue;
      Write(b, sp + 0x50, 0);
      c.r6.u64 = uint32_t(s.board);
      Call(c, b, sub_8214B058, 0x8217C044, {c.r6.u32, sp + 0x50});
      while (uint8_t(c.r3.u32)) {
        const uint32_t item = Read(b, sp + 0x50);
        if (int32_t(Read(b, item + 0x30)) == int32_t(i)) {
          b[item + 0x4D] = 1;
          const uint32_t y =
              Curve(c, b, 0x8217C09C, {startAt, endAt, uint32_t(s.time), 0xFFFFFFB0u, 0xFFFFFFEBu, 4});
          const int64_t wide = int64_t(int32_t(y));
          Write(b, sp + 0x58, uint32_t(uint64_t(wide) >> 32));
          Write(b, sp + 0x5C, uint32_t(wide));
          Write(b, item + 0x24, std::bit_cast<uint32_t>(float(double(wide))));
          break;
        }
        Call(c, b, sub_8214B058, 0x8217C06C, {c.r6.u32, sp + 0x50});
      }
    }
  }
  const uint32_t shake = Read(b, uint32_t(s.board) + kBoardShakeAmount);
  if (int32_t(shake) > 0) {
    const uint32_t limit =
        uint32_t(s.field_10) + uint32_t(s.field_0c) + Read(b, 0x82D0BD54) + uint32_t(s.offset);
    if (int32_t(s.time) > int32_t(limit)) {
      if (int32_t(shake) > 0xC8)
        Write(b, uint32_t(s.board) + kBoardShakeAmount, 0xC8);
      const uint32_t p = uint32_t(s.board) + kBoardShakeAmount;
      Write(b, p, Read(b, p) - 1);
    }
  }
  const auto levelCheck = [&](bool extra, uint32_t adventureLevel) {
    const uint32_t app = s.app;
    if (!Read(b, app + kCutSceneAppBoard))
      return false;
    const int32_t level = int32_t(Read(b, app + kCutSceneAppLevel));
    if (extra)
      return true;
    if (level != 0 && level != 1)
      return false;
    return int32_t(Read(b, Read(b, app + 0x9FC) + 0x21C)) == int32_t(adventureLevel);
  };
  {
    const uint32_t app = s.app;
    const int32_t level = Read(b, app + kCutSceneAppBoard) ? int32_t(Read(b, app + kCutSceneAppLevel)) : -1;
    if (levelCheck(level == 0x30, 0x28)) {
      if (uint32_t(s.time) == end1 - 0x3E8 || uint32_t(s.time) == end2) {
        const uint32_t cursor = Read(b, uint32_t(s.board) + kBoardCursorObject);
        Write(b, cursor + 0x74, 6);
        Write(b, Read(b, uint32_t(s.board) + kBoardCursorObject) + 0x78, 0x136);
      }
    }
  }
  if (int32_t(s.field_1c) > 0 &&
      uint32_t(s.time) == uint32_t(s.field_24) + Read(b, 0x82D0BD4C) + uint32_t(s.offset)) {
    const uint32_t cursor = Read(b, uint32_t(s.board) + kBoardCursorObject);
    Call(c, b, sub_82135550, 0x8217C218, {Read(b, cursor + 0x20), 0x19, 0, 0, 1});
  }
  {
    const uint32_t app = s.app;
    const int32_t level = Read(b, app + kCutSceneAppBoard) ? int32_t(Read(b, app + kCutSceneAppLevel)) : -1;
    if (levelCheck(level == 0x24 || level == 0x58, 0x32) && uint32_t(s.time) == seedStart)
      Call(c, b, sub_821C8960, 0x8217C2AC, {Read(b, app + 0xA10), 0});
  }
  const uint32_t musicTime = uint32_t(s.field_24) + uint32_t(s.field_18) + uint32_t(s.field_1c) +
                             uint32_t(s.field_10) + uint32_t(s.field_0c) + Read(b, 0x82D0BD4C) +
                             uint32_t(s.offset);
  if (int32_t(s.field_14) > 0 && uint32_t(s.time) == musicTime) {
    const uint32_t app = s.app;
    if (Read(b, app + kCutSceneAppDialogHost)) {
      b[Read(b, app + kCutSceneAppDialogHost) + 0x108] = 0;
      Call(c, b, sub_821960A0, 0x8217C31C, {Read(b, app + kCutSceneAppDialogHost), 0});
      Call(c, b, sub_821960A0, 0x8217C328, {Read(b, app + kCutSceneAppDialogHost), 0});
      Call(c, b, sub_821B0040, 0x8217C330, {app});
    }
    const uint32_t threads = Read(b, Read(b, uint32_t(s.app) + 0x9F4) + 8);
    Call(c, b, sub_821E3220, 0x8217C344, {threads});
    const uint32_t reanim = c.r3.u32;
    Write(b, reanim + 0x7C, threads);
    Write(b, reanim + 0x84, 0xDBBA0);
    c.f1.f64 = Float(b, 0x820B8C1C);
    c.f2.f64 = Float(b, kFloats + 0x8E0);
    c.r6.u64 = 9;
    Go(c, b, sub_821DFA98, 0x8217C368);
    const uint32_t sound = Read(b, 0x82D09F5C);
    const uint32_t appNow = s.app;
    VCall(c, b, appNow, 0xE0, 0x8217C388, {appNow, sound, 1});
    Call(c, b, sub_821A8988, 0x8217C394, {uint32_t(s.app)});
    if (!uint8_t(c.r3.u32)) {
      const uint32_t audio = Read(b, uint32_t(s.app) + 0xA10);
      if (int32_t(Read(b, audio + 0x24)) != -1) {
        Write(b, audio + 0x64, 0x96);
        Write(b, audio + 0x68, 0x96);
      }
    }
  }
  if (int32_t(s.field_14) == 0 && uint32_t(s.time) == musicTime - 0x7D0) {
    Call(c, b, sub_821A8988, 0x8217C3E4, {uint32_t(s.app)});
    if (!uint8_t(c.r3.u32)) {
      const uint32_t audio = Read(b, uint32_t(s.app) + 0xA10);
      if (int32_t(Read(b, audio + 0x24)) != -1) {
        Write(b, audio + 0x64, 0xC8);
        Write(b, audio + 0x68, 0xC8);
      }
    }
  }
}
} // namespace
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b035, P, cut_scene_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,       \
                               noOutputs, NoRanges)
SNAP(8217B728, true, AnimateBoard)
#undef SNAP
