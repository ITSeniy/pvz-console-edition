// src/game/GamepadControls.cpp — Xbox 584109FF / 0.0.1.4 GamepadControls::Draw.
// Behavior, stack locals, and call sites strictly match Xbox GamepadControls::Draw
// (generated/default/pvz_recomp.55.cpp:1645-2879), plus T27 Zombiquarium fix.
#include "game/GamepadControls.h"
#include <cmath>

namespace pvz::game {

#ifndef PVZ_BATCH_SYNTHETIC_TEST

namespace {

TriVertex MakeVertex(float x, float y, float u, float v) noexcept {
  TriVertex out{};
  out.x = x;
  out.y = y;
  out.z = 0.0f;
  out.rhw = 1.0f;
  out.color = 0u;
  out.specular = 0u;
  out.u = u;
  out.v = v;
  return out;
}

} // namespace

void GamepadControls::Draw(SelectorGraphics* g, uint32_t second) {
  if (int32_t(user_index) == -1) return;

  auto* brd = board.get();
  const int32_t entry_mode = int32_t(brd->app.get()->game_mode);
  if (entry_mode == 25 || entry_mode == 20) return;
  if (flag_48 == 0) return;

  const auto& sites = detail::GetSelectorSites();

  auto* cursor = brd->cursors[int32_t(player_index)].get();
  if (int32_t(cursor->cursor_type) == 7) {
    if (cursor->IsOverButton(sites.cursor_is_over_button)) {
      cursor->PreDraw(g, sites.cursor_pre_draw);
      cursor->Draw(g, sites.cursor_draw);
    }
  }

  const int32_t gx = static_cast<int32_t>(float(target_x));
  const int32_t gy = static_cast<int32_t>(float(target_y));
  const int32_t col =
      brd->PixelToGridX(gx, gy, sites.pixel_to_grid_x_1) > 0
          ? brd->PixelToGridX(gx, gy, sites.pixel_to_grid_x_2)
          : 0;
  const int32_t row = brd->PixelToGridY(gx, gy, sites.pixel_to_grid_y);

  const float anim = float(selector_scale);
  float y_off = float(anim - 5.0f);
  float x_off = -8.0f;
  const float shadow_shift = float(2.0f - anim);
  if (int32_t(app.get()->game_mode) == 44) {
    x_off = -3.0f;
    y_off = float(y_off + 33.0f);
  }

  // Matches stack frame offsets 144..204 (0x90..0xCC) and TriVertex[36] at 208 (0xD0).
  auto* p0 = pvz::native::StackLocal<Vec2>(144);
  auto* p1 = pvz::native::StackLocal<Vec2>(152);
  auto* p2 = pvz::native::StackLocal<Vec2>(160);
  auto* p3 = pvz::native::StackLocal<Vec2>(168);
  auto* p4 = pvz::native::StackLocal<Vec2>(176);
  auto* p5 = pvz::native::StackLocal<Vec2>(184);
  auto* p6 = pvz::native::StackLocal<Vec2>(192);
  auto* p7 = pvz::native::StackLocal<Vec2>(200);
  *p0 = {0.0f, 0.0f};
  *p1 = {0.0f, 0.0f};
  *p2 = {0.0f, 0.0f};
  *p3 = {0.0f, 0.0f};
  *p4 = {0.0f, 0.0f};
  *p5 = {0.0f, 0.0f};
  *p6 = {0.0f, 0.0f};
  *p7 = {0.0f, 0.0f};

  brd->GetCellCornerPoints(col, row, p0, p1, p2, p3, p4, p5, p6, p7, sites.get_cell_corner_points);

  float v_top = 0.0f;
  float v_bot = 1.0f;
  float y7 = float(p7->y);
  float y3 = float(p3->y);
  float y1 = float(p1->y);
  float y6 = float(p6->y);
  float y0 = float(p0->y);
  float y2 = float(p2->y);
  float y4 = float(p4->y);
  float y5 = float(p5->y);

  if (second == 0) {
    v_bot = 0.5f;
    y6 = float(std::fma(y6 - y3, 0.5f, y3));
    y2 = float(std::fma(y2 - y0, 0.5f, y0));
    y4 = float(std::fma(y4 - y7, 0.5f, y7));
    y5 = float(std::fma(y5 - y1, 0.5f, y1));
  } else {
    v_top = 0.5f;
    v_bot = 1.0f;
    y3 = float(std::fma(y6 - y3, 0.5f, y3));
    y7 = float(std::fma(y4 - y7, 0.5f, y7));
    y0 = float(std::fma(y2 - y0, 0.5f, y0));
    y1 = float(std::fma(y5 - y1, 0.5f, y1));
  }

  auto* verts = pvz::native::StackLocal<TriVertex>(208);
  for (int i = 0; i < 36; ++i) {
    verts[i] = MakeVertex(0.0f, 0.0f, 0.0f, 1.0f);
  }

  const TriVertex v0 = MakeVertex(float(float(p7->x) + x_off), float(y7 + y_off), 0.0f, v_top);
  const TriVertex v1 = MakeVertex(float(float(p4->x) + x_off), float(y4 + y_off), 0.0f, v_bot);
  const TriVertex v2 = MakeVertex(float(float(p6->x) + x_off), float(y6 + y_off), 0.5f, v_bot);
  const TriVertex v4 = MakeVertex(float(float(p3->x) + x_off), float(y3 + y_off), 0.5f, v_top);
  const TriVertex v6 = MakeVertex(float(float(p1->x) + x_off), float(y1 + y_off), 0.5f, v_top);
  const TriVertex v7 = MakeVertex(float(float(p5->x) + x_off), float(y5 + y_off), 0.5f, v_bot);
  const TriVertex v8 = MakeVertex(float(float(p2->x) + x_off), float(y2 + y_off), 1.0f, v_bot);
  const TriVertex v10 = MakeVertex(float(float(p0->x) + x_off), float(y0 + y_off), 1.0f, v_top);

  verts[0] = v0;
  verts[1] = v1;
  verts[2] = v2;
  verts[3] = v2;
  verts[4] = v4;
  verts[5] = v0;
  verts[6] = v6;
  verts[7] = v7;
  verts[8] = v8;
  verts[9] = v8;
  verts[10] = v10;
  verts[11] = v6;

  auto* dev = g->dest_image.get()->surface.get()->wrapper.get()->device.get();
  const int32_t draw_mode = int32_t(app.get()->game_mode);

  if (draw_mode == 24) {
    // Xbox bug: the original function clears AddressU = WRAP before checking
    // mGameMode == 24 and returns early without restoring CLAMP, causing
    // subsequent hover-scaled draws (Menu button edge at x=1047) to wrap.
    if (!detail::FixZombiquariumSamplerEnabled()) {
      dev->SetAddressU(0u);
    }
    return;
  }

  dev->SetAddressU(0u);

  const auto imgs = detail::GetSelectorImages();
  if (draw_mode == 21 && int32_t(state) == 3) {
    g->trans_y = float(float(g->trans_y) + shadow_shift);
    g->trans_x = float(float(g->trans_x) + shadow_shift);
    g->DrawTrianglesTex(imgs.portal_primary, verts, 4, sites.draw_portal_1);
    g->trans_x = float(float(g->trans_x) - shadow_shift);
    g->trans_y = float(float(g->trans_y) - shadow_shift);
    g->DrawTrianglesTex(imgs.portal_secondary, verts, 4, sites.draw_portal_2);
    dev->SetAddressU(2u);
    g->SetColorizeImages(0u, sites.set_colorize_images);
    return;
  }

  Image* main_img = (int32_t(player_index) == 1) ? imgs.p2_primary : imgs.p1_primary;
  g->trans_y = float(float(g->trans_y) + shadow_shift);
  g->trans_x = float(float(g->trans_x) + shadow_shift);
  g->DrawTrianglesTex(imgs.overlay, verts, 4, sites.draw_normal_1);
  g->trans_x = float(float(g->trans_x) - shadow_shift);
  g->trans_y = float(float(g->trans_y) - shadow_shift);
  g->DrawTrianglesTex(main_img, verts, 4, sites.draw_normal_2);
  dev->SetAddressU(2u);
  g->SetColorizeImages(0u, sites.set_colorize_images);
}

#endif // PVZ_BATCH_SYNTHETIC_TEST

} // namespace pvz::game
