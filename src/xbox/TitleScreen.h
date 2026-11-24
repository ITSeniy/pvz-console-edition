// Xbox 360 584109FF / 0.0.1.4. Evidence: docs/native-port/data/xbox-layouts.csv.
// Declarative guest bytes only: no host pointers, methods, ownership or vptr.
#pragma once
#include "Types.h"

namespace pvz::xbox {
struct TitleScreen {
  GuestPtr vtable; // +0x0
  uint8_t pad_004[0x44];
  rex::be<int32_t> width;  // +0x48
  rex::be<int32_t> height; // +0x4C
  uint8_t pad_050[0x18];
  GuestPtr vtable_68; // +0x68
  uint8_t pad_06C[0x68];
  GuestPtr listener_vtable;      // +0xD4
  GuestPtr start_button;         // +0xD8
  rex::be<float> progress;       // +0xDC
  rex::be<float> full_width;     // +0xE0
  rex::be<float> rate;           // +0xE4
  rex::be<float> start_fraction; // +0xE8
  uint8_t pad_0EC;
  uint8_t loading_done; // +0xED
  uint8_t pad_0EE[0x2];
  rex::be<int32_t> ticks; // +0xF0
  uint8_t drawn_once;     // +0xF4
  uint8_t needs_setup;    // +0xF5
  uint8_t pad_0F6[0x2];
  rex::be<float> last_fraction; // +0xF8
  rex::be<int32_t> state;       // +0xFC
  rex::be<int32_t> timer;       // +0x100
  rex::be<int32_t> timer_total; // +0x104
  uint8_t ready;                // +0x108
  uint8_t pad_109[0x3];
  rex::be<int32_t> fade; // +0x10C
  uint8_t flag_110;      // +0x110
  uint8_t flag_111;      // +0x111
  uint8_t flag_112;      // +0x112
  uint8_t flag_113;      // +0x113
  uint8_t flag_114;      // +0x114
  uint8_t pad_115[0x3];
  GuestPtr app; // +0x118
};
static_assert(offsetof(TitleScreen, vtable_68) == 0x68);
static_assert(offsetof(TitleScreen, listener_vtable) == 0xD4);
static_assert(offsetof(TitleScreen, ticks) == 0xF0);
static_assert(offsetof(TitleScreen, last_fraction) == 0xF8);
static_assert(offsetof(TitleScreen, ready) == 0x108);
static_assert(offsetof(TitleScreen, fade) == 0x10C);
static_assert(offsetof(TitleScreen, app) == 0x118);
static_assert(sizeof(TitleScreen) == 0x11C);

struct TitleStartButton {
  GuestPtr vtable; // +0x0
  uint8_t pad_004[0x3C];
  rex::be<int32_t> x; // +0x40
  rex::be<int32_t> y; // +0x44
  uint8_t pad_048[0x4];
  rex::be<int32_t> height; // +0x4C
  uint8_t pad_050[0x18];
  GuestPtr vtable_68; // +0x68
  uint8_t pad_06C[0x4];
  uint8_t flag_70; // +0x70
  uint8_t pad_071;
  uint8_t flag_72; // +0x72
  uint8_t pad_073[0x61];
  rex::be<uint32_t> color_d4[4]; // +0xD4
  rex::be<uint32_t> color_e4[4]; // +0xE4
  GuestPtr title;                // +0xF4
  GuestPtr font;                 // +0xF8
  uint8_t label[0x4];            // +0xFC
  rex::be<uint16_t> field_100;   // +0x100
  uint8_t pad_102[0xE];
  rex::be<uint32_t> field_110;       // +0x110
  rex::be<uint32_t> field_114;       // +0x114
  rex::be<uint32_t> player_index;    // +0x118
  rex::be<uint32_t> animation_state; // +0x11C
  rex::be<float> field_120;          // +0x120
};
static_assert(offsetof(TitleStartButton, flag_70) == 0x70);
static_assert(offsetof(TitleStartButton, color_d4) == 0xD4);
static_assert(offsetof(TitleStartButton, title) == 0xF4);
static_assert(offsetof(TitleStartButton, field_110) == 0x110);
static_assert(offsetof(TitleStartButton, field_120) == 0x120);
static_assert(sizeof(TitleStartButton) == 0x124);

// Fields of classes outside this batch, read through named offsets until their owners are ported.
inline constexpr uint32_t kLawnAppLawnMenuHidden = 0x3B1; // byte
inline constexpr uint32_t kLawnAppWidgetManager = 0x36C;  // pointer
inline constexpr uint32_t kLawnAppLoadingStream = 0x408;  // pointer
inline constexpr uint32_t kLawnAppFastLoad = 0x5D2;       // byte
inline constexpr uint32_t kLawnAppProfileMgr = 0x7C0;     // pointer
inline constexpr uint32_t kLawnAppLoadedThreads = 0x9F4;  // pointer
inline constexpr uint32_t kLawnAppCurrentPlayer = 0x9FC;  // pointer
inline constexpr uint32_t kLawnAppAudioStream = 0xA10;    // pointer
inline constexpr uint32_t kLawnAppPendingDialogs = 0xA54; // pointer
inline constexpr uint32_t kLawnAppSkipTitleBars = 0x9C9;  // byte
inline constexpr uint32_t kPlayerInfoHasName = 0x96;      // byte
inline constexpr uint32_t kPlayerInfoSlot = 0x38;         // int
} // namespace pvz::xbox
