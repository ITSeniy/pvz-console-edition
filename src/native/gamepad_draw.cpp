// Xbox 584109FF / 0.0.1.4 ABI binding for GamepadControls::Draw (0x8218DAE0).
// T25 source-shaped body lives in src/game/GamepadControls.cpp.
#include "native/replacement.h"
#include "native/typed.h"
#include "game/GamepadControls.h"
#include "render/native_renderer.h"
#include "pvz_pch.h"

REXCVAR_DEFINE_BOOL(pvz_native_gamepad_draw_8218DAE0, false, "Native port",
                    "Use source-shaped GamepadControls::Draw replacement")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(pvz_native_quarium_clamp_fix, true, "Native render",
                    "Prevent GamepadControls::Draw from leaking AddressU=WRAP in Zombiquarium under native render")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#ifndef PVZ_BATCH_SYNTHETIC_TEST
REX_EXTERN(sub_82149538);
REX_EXTERN(sub_82149728);
REX_EXTERN(sub_82149C08);
REX_EXTERN(sub_821774C0);
REX_EXTERN(sub_8249A0F0);
REX_EXTERN(sub_8249B408);
REX_EXTERN(__imp__sub_8218DAE0);

namespace pvz::game {

using pvz::native::GuestFn;
using pvz::native::GuestVirtual;

bool SelectorCursor::IsOverButton(CallSite site) {
  return GuestVirtual<0x4, 0, uint8_t()>::CallAt(site.lr, this) != 0;
}

void SelectorCursor::PreDraw(SelectorGraphics* g, CallSite site) {
  GuestFn<sub_821774C0, 0, void(SelectorCursor*, SelectorGraphics*)>::CallAt(site.lr, this, g);
}

void SelectorCursor::Draw(SelectorGraphics* g, CallSite site) {
  GuestVirtual<0x8, 0, void(SelectorGraphics*)>::CallAt(site.lr, this, g);
}

int32_t SelectorBoard::PixelToGridX(int32_t x, int32_t y, CallSite site) {
  return GuestFn<sub_82149538, 0, int32_t(SelectorBoard*, int32_t, int32_t)>::CallAt(site.lr, this, x, y);
}

int32_t SelectorBoard::PixelToGridY(int32_t x, int32_t y, CallSite site) {
  return GuestFn<sub_82149728, 0, int32_t(SelectorBoard*, int32_t, int32_t)>::CallAt(site.lr, this, x, y);
}

void SelectorBoard::GetCellCornerPoints(int32_t col, int32_t row,
                                        Vec2* p0, Vec2* p1, Vec2* p2, Vec2* p3,
                                        Vec2* p4, Vec2* p5, Vec2* p6, Vec2* p7,
                                        CallSite site) {
  auto& ctx = pvz::native::GuestCtx();
  uint8_t* base = pvz::native::GuestBase();
  // Exact 11-argument Xbox call ABI (r3..r10 + stack slots 84, 92, 100).
  ctx.r3.u64 = pvz::native::GuestAddress(this);
  ctx.r4.s64 = col;
  ctx.r5.s64 = row;
  ctx.r6.u64 = pvz::native::GuestAddress(p7);
  ctx.r7.u64 = pvz::native::GuestAddress(p0);
  ctx.r8.u64 = pvz::native::GuestAddress(p4);
  ctx.r9.u64 = pvz::native::GuestAddress(p2);
  ctx.r10.u64 = pvz::native::GuestAddress(p3);
  pvz::native::detail::WriteBe32(base, ctx.r1.u32 + 84, pvz::native::GuestAddress(p6));
  pvz::native::detail::WriteBe32(base, ctx.r1.u32 + 92, pvz::native::GuestAddress(p1));
  pvz::native::detail::WriteBe32(base, ctx.r1.u32 + 100, pvz::native::GuestAddress(p5));
  ctx.lr = site.lr;
  sub_82149C08(ctx, base);
}

void SelectorGraphics::DrawTrianglesTex(Image* image, const TriVertex* vertices, int32_t count, CallSite site) {
  GuestFn<sub_8249B408, 0, void(SelectorGraphics*, Image*, const TriVertex*, int32_t)>::CallAt(
      site.lr, this, image, vertices, count);
}

void SelectorGraphics::SetColorizeImages(uint32_t enable, CallSite site) {
  GuestFn<sub_8249A0F0, 0, void(SelectorGraphics*, uint32_t)>::CallAt(site.lr, this, enable);
}

namespace detail {

SelectorImages GetSelectorImages() {
  return {
      pvz::native::GlobalObject<Image>(0x82D0A308),
      pvz::native::GlobalObject<Image>(0x82D09F84),
      pvz::native::GlobalObject<Image>(0x82D0A548),
      pvz::native::GlobalObject<Image>(0x82D0A324),
      pvz::native::GlobalObject<Image>(0x82D0A6A4),
  };
}

const SelectorSites& GetSelectorSites() {
  static const SelectorSites kSites{
      {0x8218DB74},
      {0x8218DB9C},
      {0x8218DBC4},
      {0x8218DBF8},
      {0x8218DC14},
      {0x8218DC30},
      {0x8218DCF0},
      {0x8218E158},
      {0x8218E188},
      {0x8218E204},
      {0x8218E230},
      {0x8218E25C},
  };
  return kSites;
}

bool FixZombiquariumSamplerEnabled() {
  return pvz::render::IsNativeRenderActive() && REXCVAR_GET(pvz_native_quarium_clamp_fix);
}

} // namespace detail

} // namespace pvz::game

REX_HOOK_RAW(sub_8218DAE0) {
  static const bool active =
      pvz::render::IsNativeRenderActive() || REXCVAR_GET(pvz_native_gamepad_draw_8218DAE0);
  if (!active) {
    __imp__sub_8218DAE0(ctx, base);
    return;
  }
  pvz::native::WrapMethod<&pvz::game::GamepadControls::Draw, 0x5D0, 0>(ctx, base);
}
#endif // PVZ_BATCH_SYNTHETIC_TEST
