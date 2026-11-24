// Xbox 360 584109FF / 0.0.1.4. Evidence: docs/native-port/data/xbox-layouts.csv.
// Declarative guest bytes only: no host pointers, methods, ownership or vptr.
#pragma once
#include "Types.h"

namespace pvz::xbox {
struct CutScene {
  GuestPtr app;                // +0x0
  GuestPtr board;              // +0x4
  rex::be<int32_t> time;       // +0x8
  rex::be<int32_t> field_0c;   // +0xC
  rex::be<int32_t> field_10;   // +0x10
  rex::be<int32_t> field_14;   // +0x14
  rex::be<int32_t> field_18;   // +0x18
  rex::be<int32_t> field_1c;   // +0x1C
  rex::be<int32_t> offset;     // +0x20
  rex::be<int32_t> field_24;   // +0x24
  rex::be<int32_t> pending_id; // +0x28
};
static_assert(sizeof(CutScene) == 0x2C);

// Fields of classes outside this batch, read through named offsets until their owners are ported.
inline constexpr uint32_t kBoardScrollOffset = 0x648;         // int
inline constexpr uint32_t kBoardSeedBankWidget = 0x1A4;       // pointer
inline constexpr uint32_t kBoardSecondSeedBankWidget = 0x1A8; // pointer
inline constexpr uint32_t kBoardCursorObject = 0x1D4;         // pointer
inline constexpr uint32_t kBoardFadeValue = 0x55E8;           // int
inline constexpr uint32_t kBoardStormMode = 0x55E4;           // int
inline constexpr uint32_t kBoardShakeFlag = 0x638;            // byte
inline constexpr uint32_t kBoardShakeAmount = 0x668;          // int
inline constexpr uint32_t kCutSceneAppMenu = 0x924;           // pointer
inline constexpr uint32_t kCutSceneAppMenu2 = 0x928;          // pointer
inline constexpr uint32_t kCutSceneAppMenu3 = 0x91C;          // pointer
inline constexpr uint32_t kCutSceneAppBoard = 0x900;          // pointer
inline constexpr uint32_t kCutSceneAppLevel = 0x9CC;          // int
inline constexpr uint32_t kCutSceneAppDialogHost = 0xB14;     // pointer
inline constexpr uint32_t kCutSceneAppChallenge = 0x938;      // pointer
} // namespace pvz::xbox
