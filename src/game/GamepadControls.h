// Source-shaped GamepadControls declarations for Xbox 584109FF / 0.0.1.4.
// Member layout and Draw() behavior strictly follow Xbox GamepadControls::Draw
// (generated/default/pvz_recomp.55.cpp:1645-2879).
#pragma once
#include "native/typed.h"
#include "xbox/Board.h"
#include "xbox/CursorObject.h"
#include "xbox/GamepadControls.h"
#include "xbox/LawnApp.h"
#include <cstddef>
#include <cstdint>

namespace pvz::game {

using pvz::native::CallSite;
using pvz::native::GuestPtr;

struct Image;

struct Vec2 {
  rex::be<float> x;
  rex::be<float> y;
};
static_assert(sizeof(Vec2) == 8);

struct TriVertex {
  rex::be<float> x;
  rex::be<float> y;
  rex::be<float> z;
  rex::be<float> rhw;
  rex::be<uint32_t> color;
  rex::be<uint32_t> specular;
  rex::be<float> u;
  rex::be<float> v;
};
static_assert(sizeof(TriVertex) == 32);

struct XdkDevice {
  uint8_t pad_000[0x18];
  rex::be<uint64_t> dirty_flags; // +0x18
  uint8_t pad_020[0x460];
  rex::be<uint32_t> sampler_state_0; // +0x480

  void SetAddressU(uint32_t mode) noexcept {
    constexpr uint32_t kAddressUMask = 0x1C00u;
    const uint32_t cur = static_cast<uint32_t>(sampler_state_0);
    sampler_state_0 = (cur & ~kAddressUMask) | ((mode << 10) & kAddressUMask);
    dirty_flags = static_cast<uint64_t>(dirty_flags) | 0x80000000ULL;
  }
};
static_assert(offsetof(XdkDevice, dirty_flags) == 0x18);
static_assert(offsetof(XdkDevice, sampler_state_0) == 0x480);

struct DestWrapper {
  uint8_t pad_000[0x60];
  GuestPtr<XdkDevice> device; // +0x60
};
static_assert(offsetof(DestWrapper, device) == 0x60);

struct DestSurface {
  uint8_t pad_000[0x30];
  GuestPtr<DestWrapper> wrapper; // +0x30
};
static_assert(offsetof(DestSurface, wrapper) == 0x30);

struct DestImage {
  uint8_t pad_000[0x70];
  GuestPtr<DestSurface> surface; // +0x70
};
static_assert(offsetof(DestImage, surface) == 0x70);

struct SelectorGraphics {
  GuestPtr<void> vtable; // +0x0
  GuestPtr<DestImage> dest_image; // +0x4
  rex::be<float> trans_x; // +0x8
  rex::be<float> trans_y; // +0xC

  void DrawTrianglesTex(Image* image, const TriVertex* vertices, int32_t count, CallSite site);
  void SetColorizeImages(uint32_t enable, CallSite site);
};
static_assert(offsetof(SelectorGraphics, dest_image) == 0x4);
static_assert(offsetof(SelectorGraphics, trans_x) == 0x8);
static_assert(offsetof(SelectorGraphics, trans_y) == 0xC);

struct SelectorCursor {
  GuestPtr<void> vtable; // +0x0
  uint8_t pad_004[0x48];
  rex::be<int32_t> cursor_type; // +0x4C

  bool IsOverButton(CallSite site);
  void PreDraw(SelectorGraphics* g, CallSite site);
  void Draw(SelectorGraphics* g, CallSite site);
};
static_assert(offsetof(SelectorCursor, cursor_type) == 0x4C);

struct SelectorBoard {
  uint8_t pad_000[0xF4];
  GuestPtr<pvz::xbox::LawnApp> app; // +0xF4
  uint8_t pad_0F8[0xC0];
  GuestPtr<SelectorCursor> cursors[2]; // +0x1B8

  int32_t PixelToGridX(int32_t x, int32_t y, CallSite site);
  int32_t PixelToGridY(int32_t x, int32_t y, CallSite site);
  void GetCellCornerPoints(int32_t col, int32_t row,
                           Vec2* p0, Vec2* p1, Vec2* p2, Vec2* p3,
                           Vec2* p4, Vec2* p5, Vec2* p6, Vec2* p7,
                           CallSite site);
};
static_assert(offsetof(SelectorBoard, app) == offsetof(pvz::xbox::Board, app));
static_assert(offsetof(SelectorBoard, cursors) == offsetof(pvz::xbox::Board, cursors));

struct GamepadControls {
  GuestPtr<void> vtable; // +0x0
  GuestPtr<void> listener_vtable; // +0x4
  uint8_t pad_008[0x18];
  GuestPtr<pvz::xbox::LawnApp> app; // +0x20
  uint8_t pad_024[0x20];
  GuestPtr<SelectorBoard> board; // +0x44
  uint8_t flag_48; // +0x48
  uint8_t pad_049[0x1F];
  rex::be<int32_t> state; // +0x68
  uint8_t pad_06C[0x8];
  rex::be<float> target_x; // +0x74
  rex::be<float> target_y; // +0x78
  uint8_t pad_07C[0x20];
  rex::be<int32_t> player_index; // +0x9C
  rex::be<int32_t> user_index; // +0xA0
  rex::be<float> selector_scale; // +0xA4
  uint8_t pad_0A8[0x50];

  void Draw(SelectorGraphics* g, uint32_t second);
};
static_assert(sizeof(GamepadControls) == sizeof(pvz::xbox::GamepadControls));
static_assert(offsetof(GamepadControls, app) == offsetof(pvz::xbox::GamepadControls, app));
static_assert(offsetof(GamepadControls, board) == offsetof(pvz::xbox::GamepadControls, board));
static_assert(offsetof(GamepadControls, flag_48) == offsetof(pvz::xbox::GamepadControls, flag_48));
static_assert(offsetof(GamepadControls, state) == offsetof(pvz::xbox::GamepadControls, state));
static_assert(offsetof(GamepadControls, target_x) == offsetof(pvz::xbox::GamepadControls, target_x));
static_assert(offsetof(GamepadControls, target_y) == offsetof(pvz::xbox::GamepadControls, target_y));
static_assert(offsetof(GamepadControls, player_index) == offsetof(pvz::xbox::GamepadControls, player_index));
static_assert(offsetof(GamepadControls, user_index) == offsetof(pvz::xbox::GamepadControls, user_index));

struct SelectorImages {
  Image* portal_primary;
  Image* portal_secondary;
  Image* p2_primary;
  Image* p1_primary;
  Image* overlay;
};

struct SelectorSites {
  CallSite cursor_is_over_button;
  CallSite cursor_pre_draw;
  CallSite cursor_draw;
  CallSite pixel_to_grid_x_1;
  CallSite pixel_to_grid_x_2;
  CallSite pixel_to_grid_y;
  CallSite get_cell_corner_points;
  CallSite draw_portal_1;
  CallSite draw_portal_2;
  CallSite draw_normal_1;
  CallSite draw_normal_2;
  CallSite set_colorize_images;
};

namespace detail {
SelectorImages GetSelectorImages();
const SelectorSites& GetSelectorSites();
bool FixZombiquariumSamplerEnabled();
} // namespace detail

} // namespace pvz::game
