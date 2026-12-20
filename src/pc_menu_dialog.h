#pragma once
#include "pc_menus.h"
#include "mouse_bridge.h"
#include "pc_text_runtime.h"
#include "audio/audio_seam.h"
#include "audio/native_audio.h"
#include "ui/pvz_ui_assets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/overlay/achievement_icon_cache.h>
#include <rex/system/achievement_manager.h>
#include <imgui.h>

// One UI-thread-owned dialog. Guest code exchanges only value snapshots and
// commands; it never touches ImGui or the achievement manager.
class PcMenuDialog final : public rex::ui::ImGuiDialog {
 public:
  PcMenuDialog(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
      rex::Runtime* runtime, rex::system::AchievementManager* achievements)
      : ImGuiDialog(drawer), achievements_(achievements), icons_(immediate, runtime),
        ui_assets_(immediate) {}
  ~PcMenuDialog() override { pvz::SetHostMenuOpen(false); }
  void Show() {
    active_ = true; selection_ = 0;
    ach_scroll_ = 0.0f; ach_scroll_target_ = 0.0f;
    if (text_.back.empty()) text_ = Texts();
    imgui_drawer()->AddDialog(this);
    pvz::SetHostMenuOpen(true);
    pvz::PublishPointer(std::nullopt);
    pvz::RefreshHostSettings();
  }
 private:
  // The menus' words in the game's language, read once the game has loaded
  // its LawnStrings. ImGui's font has Latin-1 and Japanese.
  struct MenuTexts {
    std::string achievements, unlocked, back;
  };
  static MenuTexts Texts() {
    using pvz::PortText;
    using pvz::Utf8;
    return {
        Utf8(PortText({u"Achievements"}, u"ACHIEVEMENTS")),
        Utf8(PortText({u"unlocked", u"freigeschaltet", u"desbloqueados", u"débloqués", u"sbloccati", u"解除"})),
        Utf8(PortText({u"Back"}, u"BACK"))};
  }
  // A registered dialog keeps the presenter painting from the UI thread on
  // every refresh, so the closed menu leaves the drawer (see achievement_toast.h).
  void Hide() {
    active_ = false; pvz::SetHostMenuOpen(false); pvz::RefreshHostSettings();
    imgui_drawer()->RemoveDialog(this);
  }
  void OnDraw(ImGuiIO& io) override {
    if (!active_) return;
    const auto pad = pvz::TakeHostMenuButtons();
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);
    if ((pad & ((1u << 7) | (1u << 5))) || escape) {
      if (pvz::audio::IsNativeAudioEnabled()) {
        pvz::audio::NativeAudioEngine::Instance().PlaySoundByName("buttonclick", 0.9);
      }
      Hide();
      return;
    }
    DrawAchievementsUnderground(io, pad);
  }

  // Full-screen underground hole Achievements screen ("Acheesements" / Console
  // Leaderboard pit style), rendered 100% from in-game main.pak textures and
  // PopCap bitmap fonts with mouse wheel, drag, keyboard, and gamepad scrolling.
  void DrawAchievementsUnderground(ImGuiIO& io, uint32_t pad) {
    // Invisible fullscreen input-capture window so mouse/wheel don't leak to guest.
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##pvz_achievements_pit", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::End();
    ImGui::PopStyleVar(2);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const float k = std::clamp(H / 720.0f, 0.65f, 3.0f);

    // Load underground pit strata textures from main.pak.
    auto* tex_top = ui_assets_.GetPtx("images/leaderboard_fill.ptx");
    auto* tex_hole = ui_assets_.GetPtx("images/hole.ptx");
    auto* tex_pipe = ui_assets_.GetPtx("images/hole_pipe.ptx");
    auto* tex_worm = ui_assets_.GetPtx("images/hole_worm.ptx");
    auto* tex_gems = ui_assets_.GetPtx("images/hole_gems.ptx");
    auto* tex_bjorn = ui_assets_.GetPtx("images/hole_bjorn.ptx");
    auto* tex_tiki = ui_assets_.GetPtx("images/hole_tiki.ptx");
    auto* tex_rocks = ui_assets_.GetPtx("images/hole_heavyrocks.ptx");
    auto* tex_china = ui_assets_.GetPtx("images/hole_china.ptx");

    auto* tex_header = ui_assets_.GetPtx("images/leaderboard_header_large.ptx");
    auto* tex_row_unlocked = ui_assets_.GetPtx("images/leaderboard_selector.ptx");
    auto* tex_row_locked = ui_assets_.GetPtx("images/leaderboard_selector_buried.ptx");
    if (!tex_row_locked) tex_row_locked = tex_row_unlocked;

    const auto* font_big = ui_assets_.GetFont("HouseofTerror28");
    const auto* font_title = ui_assets_.GetFont("DwarvenTodcraft18");
    const auto* font_body = ui_assets_.GetFont("BrianneTod16");
    if (!font_big) font_big = font_title;

    const auto entries = achievements_->ListAchievements();
    unsigned earned = 0, total = 0, unlocked = 0;
    for (const auto& a : entries) {
      total += a.gamerscore;
      if (achievements_->IsUnlocked(a.id)) { earned += a.gamerscore; ++unlocked; }
    }

    // Build the vertical underground strata stack (each tile stretches to full width W
    // preserving its native aspect ratio).
    const std::array<rex::ui::ImmediateTexture*, 11> strata = {
        tex_top, tex_hole, tex_pipe, tex_hole, tex_worm,
        tex_hole, tex_gems, tex_bjorn, tex_tiki, tex_rocks, tex_china};

    float strata_total_h = 0.0f;
    for (auto* t : strata) {
      if (t && t->width > 0) {
        strata_total_h += W * (static_cast<float>(t->height) / static_cast<float>(t->width));
      }
    }

    // Layout metrics for the achievement list inside the shaft.
    const float list_top_y = 198.0f * k;
    const float row_h = 92.0f * k;
    const float row_gap = 12.0f * k;
    const float list_bottom_y = list_top_y + static_cast<float>(entries.size()) * (row_h + row_gap) + 80.0f * k;
    const float world_h = std::max(strata_total_h, list_bottom_y);
    const float max_scroll = std::max(0.0f, world_h - H);

    // Handle scrolling: mouse wheel, keyboard arrows/PgUp/PgDn, gamepad D-pad, and drag.
    if (std::abs(io.MouseWheel) > 0.001f) {
      ach_scroll_target_ -= io.MouseWheel * 125.0f * k;
    }
    if (pad & 1u) {
      if (selection_ > 0) --selection_;
      ach_scroll_target_ -= (row_h + row_gap);
    }
    if (pad & 2u) {
      if (!entries.empty() && selection_ + 1 < entries.size()) ++selection_;
      ach_scroll_target_ += (row_h + row_gap);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W)) {
      ach_scroll_target_ -= (row_h + row_gap);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_S)) {
      ach_scroll_target_ += (row_h + row_gap);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) ach_scroll_target_ -= H * 0.75f;
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) ach_scroll_target_ += H * 0.75f;
    if (ImGui::IsKeyPressed(ImGuiKey_Home)) ach_scroll_target_ = 0.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_End)) ach_scroll_target_ = max_scroll;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) {
      ach_scroll_target_ -= io.MouseDelta.y;
      ach_scroll_ -= io.MouseDelta.y;
    }

    ach_scroll_target_ = std::clamp(ach_scroll_target_, 0.0f, max_scroll);
    const float dt = std::clamp(io.DeltaTime, 0.001f, 0.05f);
    const float blend = 1.0f - std::exp(-18.0f * dt);
    ach_scroll_ += (ach_scroll_target_ - ach_scroll_) * blend;
    ach_scroll_ = std::clamp(ach_scroll_, 0.0f, max_scroll);

    // 1. Draw the scrolling underground shaft strata (grass -> dirt -> pipe -> worm -> gems -> bjorn -> tiki -> rocks -> China).
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    float sy = -ach_scroll_;
    for (auto* t : strata) {
      if (!t || t->width == 0) continue;
      const float th = W * (static_cast<float>(t->height) / static_cast<float>(t->width));
      if (sy + th >= -2.0f && sy <= H + 2.0f) {
        dl->AddImage(reinterpret_cast<ImTextureID>(t), ImVec2(0.0f, sy), ImVec2(W, sy + th + 1.0f),
                     ImVec2(0, 0), ImVec2(1, 1), white);
      }
      sy += th;
    }
    // Fill any extra bottom depth with dirt tiles if needed.
    if (tex_hole && tex_hole->width > 0) {
      const float th = W * (static_cast<float>(tex_hole->height) / static_cast<float>(tex_hole->width));
      while (sy < H + 2.0f) {
        dl->AddImage(reinterpret_cast<ImTextureID>(tex_hole), ImVec2(0.0f, sy), ImVec2(W, sy + th + 1.0f),
                     ImVec2(0, 0), ImVec2(1, 1), white);
        sy += th;
      }
    }

    // 2. Cracked stone header slab at the top of the pit (scrolls naturally with the lawn).
    const float shaft_w = std::min(W * 0.72f, 820.0f * k);
    const float shaft_x0 = (W - shaft_w) * 0.5f;
    const float shaft_x1 = shaft_x0 + shaft_w;
    const float hdr_y0 = 76.0f * k - ach_scroll_;
    const float hdr_h = 92.0f * k;
    if (hdr_y0 + hdr_h >= -10.0f && hdr_y0 <= H + 10.0f) {
      if (tex_header) {
        pvz::ui::DrawNineSlice(dl, tex_header, ImVec2(shaft_x0, hdr_y0), ImVec2(shaft_x1, hdr_y0 + hdr_h),
                               26.0f, 18.0f, 26.0f, 18.0f, 0.85f * k, white);
      }
      if (font_big) {
        const float hs = 1.05f * k;
        const float tw = font_big->MeasureWidth(text_.achievements, hs);
        const float tx = shaft_x0 + (shaft_w - tw) * 0.5f;
        const float ty = hdr_y0 + 12.0f * k;
        font_big->DrawText(dl, ImVec2(tx + 2.0f * k, ty + 2.0f * k), text_.achievements,
                           IM_COL32(20, 14, 10, 220), hs);
        font_big->DrawText(dl, ImVec2(tx, ty), text_.achievements,
                           IM_COL32(255, 224, 96, 255), hs);
      }
      if (font_title) {
        char stats[96];
        std::snprintf(stats, sizeof(stats), "%u / %zu %s   -   %uG / %uG",
                      unlocked, entries.size(), text_.unlocked.c_str(), earned, total);
        const float ss = 0.85f * k;
        const float sw = font_title->MeasureWidth(stats, ss);
        const float sx = shaft_x0 + (shaft_w - sw) * 0.5f;
        const float s_y = hdr_y0 + 54.0f * k;
        font_title->DrawText(dl, ImVec2(sx + 1.5f * k, s_y + 1.5f * k), stats,
                             IM_COL32(18, 12, 8, 200), ss);
        font_title->DrawText(dl, ImVec2(sx, s_y), stats,
                             IM_COL32(236, 240, 220, 255), ss);
      }
    }

    // 3. Achievement rows on cracked stone slabs (clean stone for unlocked, buried stone for locked).
    const ImVec2 mouse = io.MousePos;
    for (size_t i = 0; i < entries.size(); ++i) {
      const float ry0 = list_top_y + static_cast<float>(i) * (row_h + row_gap) - ach_scroll_;
      const float ry1 = ry0 + row_h;
      if (ry1 < -20.0f || ry0 > H + 20.0f) continue;

      const auto& a = entries[i];
      const bool done = achievements_->IsUnlocked(a.id);
      const bool hovered = (mouse.x >= shaft_x0 && mouse.x <= shaft_x1 && mouse.y >= ry0 && mouse.y <= ry1);
      if (hovered) selection_ = i;

      auto* slab = done ? tex_row_unlocked : tex_row_locked;
      if (slab) {
        const ImU32 slab_tint = done
            ? (hovered ? IM_COL32(255, 252, 232, 255) : IM_COL32(246, 246, 246, 255))
            : (hovered ? IM_COL32(215, 212, 208, 255) : IM_COL32(192, 188, 184, 255));
        pvz::ui::DrawNineSlice(dl, slab, ImVec2(shaft_x0, ry0), ImVec2(shaft_x1, ry1),
                               42.0f, 14.0f, 42.0f, 14.0f, 0.80f * k, slab_tint);
      }

      // 64x64 Xbox achievement icon on the left.
      const float icon_sz = 64.0f * k;
      const float ix0 = shaft_x0 + 22.0f * k;
      const float iy0 = ry0 + (row_h - icon_sz) * 0.5f;
      if (auto* icon = icons_.GetIcon(a)) {
        const ImU32 icon_tint = done ? white : IM_COL32(118, 114, 110, 200);
        dl->AddImage(reinterpret_cast<ImTextureID>(icon),
                     ImVec2(ix0, iy0), ImVec2(ix0 + icon_sz, iy0 + icon_sz),
                     ImVec2(0, 0), ImVec2(1, 1), icon_tint);
      }

      // Gamerscore badge on the right in DwarvenTodcraft18.
      float right_limit = shaft_x1 - 24.0f * k;
      if (font_title && a.gamerscore > 0) {
        char gbuf[24];
        std::snprintf(gbuf, sizeof(gbuf), "%uG", a.gamerscore);
        const float gs = 0.92f * k;
        const float gw = font_title->MeasureWidth(gbuf, gs);
        const float gx = right_limit - gw;
        const float gy = ry0 + 16.0f * k;
        font_title->DrawText(dl, ImVec2(gx + 1.5f * k, gy + 1.5f * k), gbuf,
                             IM_COL32(18, 14, 10, 200), gs);
        font_title->DrawText(dl, ImVec2(gx, gy), gbuf,
                             done ? IM_COL32(255, 224, 96, 255) : IM_COL32(150, 148, 142, 230), gs);
        right_limit = gx - 14.0f * k;
      }

      // Achievement title + description in real PopCap bitmap fonts.
      const float tx0 = ix0 + icon_sz + 18.0f * k;
      const float text_w = std::max(80.0f * k, right_limit - tx0);
      if (font_title) {
        const float ts = 0.92f * k;
        const float ty = ry0 + 15.0f * k;
        font_title->DrawText(dl, ImVec2(tx0 + 1.5f * k, ty + 1.5f * k), a.label,
                             IM_COL32(16, 14, 12, 210), ts);
        font_title->DrawText(dl, ImVec2(tx0, ty), a.label,
                             done ? IM_COL32(255, 236, 130, 255) : IM_COL32(226, 224, 218, 235), ts);
      }
      if (font_body) {
        const float bs = 0.92f * k;
        const float by = ry0 + 44.0f * k;
        const std::string& desc = done ? a.description : a.unachieved_description;
        font_body->DrawTextWrapped(dl, ImVec2(tx0, by), text_w, desc,
                                   done ? IM_COL32(28, 24, 20, 245) : IM_COL32(42, 40, 38, 225), bs, 2);
      }
    }

    // 4. Fixed native PvZ stone "Back" button in top-left corner.
    const float btn_w = 156.0f * k;
    const float btn_h = 46.0f * k;
    const ImVec2 bp0(24.0f * k, 18.0f * k);
    const ImVec2 bp1(bp0.x + btn_w, bp0.y + btn_h);
    const bool back_hover = (mouse.x >= bp0.x && mouse.x <= bp1.x && mouse.y >= bp0.y && mouse.y <= bp1.y);
    const bool back_down = back_hover && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    pvz::ui::DrawPvzStoneButton(dl, ui_assets_, bp0, bp1, text_.back, 0.92f * k, back_hover, back_down);
    if (back_hover && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
      if (pvz::audio::IsNativeAudioEnabled()) {
        pvz::audio::NativeAudioEngine::Instance().PlaySoundByName("buttonclick", 0.9);
      }
      Hide();
      return;
    }
  }
  rex::system::AchievementManager* achievements_;
  rex::ui::AchievementIconCache icons_;
  pvz::ui::GameUiTextureCache ui_assets_;
  float ach_scroll_ = 0.0f;
  float ach_scroll_target_ = 0.0f;
  MenuTexts text_;
  bool active_ = false;
  size_t selection_ = 0;
};
