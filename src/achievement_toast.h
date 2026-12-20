#pragma once
#include "audio/audio_seam.h"
#include "audio/native_audio.h"
#include "pc_text_runtime.h"
#include "ui/pvz_ui_assets.h"
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/overlay/achievement_icon_cache.h>
#include <rex/ui/overlay/achievement_notification.h>
#include <rex/ui/windowed_app_context.h>
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

// 100% in-game Suburban Almanac achievement toast:
// - Terracotta Almanac card outer frame, recessed portrait window, and
//   hand-drawn cream parchment sheet sliced directly from `images/almanac_plantcard.ptx`
// - Day-lawn backdrop from `images/almanac_groundday.ptx` behind the icon
// - Real in-game PopCap bitmap fonts (`DwarvenTodcraft18Yellow`, `DwarvenTodcraft18`,
//   `BrianneTod16`) loaded from `main.pak`
// - In-game `chime` SFX
// Zero custom ImGui shapes or system fonts.
class AchievementToast final : public rex::ui::AchievementNotificationDialog {
 public:
  AchievementToast(rex::ui::WindowedAppContext& app, rex::ui::ImGuiDrawer* drawer,
      rex::ui::ImmediateDrawer* immediate, rex::Runtime* runtime)
      : AchievementNotificationDialog(drawer), app_(app), icons_(immediate, runtime),
        ui_textures_(immediate) {
    drawer->RemoveDialog(this);
  }
  ~AchievementToast() override { *alive_ = false; }

  void Push(const rex::system::AchievementEvent& event) override {
    {
      std::lock_guard lock(mutex_);
      queue_.push_back(PendingToast{event, std::nullopt, false});
    }
    app_.CallInUIThread([this, alive = alive_] {
      if (!*alive) return;
      if (!registered_.exchange(true)) {
        imgui_drawer()->AddDialog(this);
      }
    });
  }

 private:
  using Clock = std::chrono::steady_clock;
  static constexpr float kSlideInSec = 0.32f;
  static constexpr float kHoldSec = 4.00f;
  static constexpr float kSlideOutSec = 0.35f;
  static constexpr float kTotalSec = kSlideInSec + kHoldSec + kSlideOutSec;

  struct PendingToast {
    rex::system::AchievementEvent event;
    std::optional<Clock::time_point> started;
    bool sound_played = false;
  };

  static ImU32 ScaleAlpha(ImU32 col, float alpha) {
    const uint32_t a = static_cast<uint32_t>(
        std::clamp(((col >> IM_COL32_A_SHIFT) & 0xFFu) * alpha, 0.0f, 255.0f));
    return (col & ~(0xFFu << IM_COL32_A_SHIFT)) | (a << IM_COL32_A_SHIFT);
  }

  static std::string HeaderText() {
    constexpr pvz::Localized kHeader{
        u"ACHIEVEMENT UNLOCKED",
        u"ERFOLG FREIGESCHALTET",
        u"LOGRO DESBLOQUEADO",
        u"SUCCÈS DÉVERROUILLÉ",
        u"OBIETTIVO SBLOCCATO",
        u"実績解除"};
    return pvz::Utf8(pvz::PortText(kHeader, {}));
  }

  // Composes a horizontal terracotta Almanac card solely from the beveled outer
  // borders and solid clay band of `images/almanac_plantcard.ptx` (no cutout
  // stretching, no synthetic ImGui rectangles).
  static void DrawAlmanacTerracottaCard(ImDrawList* dl,
                                        rex::ui::ImmediateTexture* card_tex,
                                        const pvz::ui::AlmanacCardMetrics& m,
                                        ImVec2 p0,
                                        ImVec2 p1,
                                        float k,
                                        ImU32 tint) {
    const auto tid = reinterpret_cast<ImTextureID>(card_tex);
    const float bl = 15.0f * k;
    const float br = 20.0f * k;
    const float bt = 14.0f * k;
    const float bb = 17.0f * k;

    const float x0 = p0.x, x1 = p0.x + bl, x2 = p1.x - br, x3 = p1.x;
    const float y0 = p0.y, y1 = p0.y + bt, y2 = p1.y - bb, y3 = p1.y;

    // 4 corners from the real card's 4 corners.
    dl->AddImage(tid, ImVec2(x0, y0), ImVec2(x1, y1), ImVec2(0.000f, 0.000f), ImVec2(0.058f, 0.036f), tint);
    dl->AddImage(tid, ImVec2(x2, y0), ImVec2(x3, y1), ImVec2(0.920f, 0.000f), ImVec2(1.000f, 0.036f), tint);
    dl->AddImage(tid, ImVec2(x0, y2), ImVec2(x1, y3), ImVec2(0.000f, 0.958f), ImVec2(0.058f, 1.000f), tint);
    dl->AddImage(tid, ImVec2(x2, y2), ImVec2(x3, y3), ImVec2(0.920f, 0.958f), ImVec2(1.000f, 1.000f), tint);

    // Top & bottom beveled edges.
    dl->AddImage(tid, ImVec2(x1, y0), ImVec2(x2, y1), ImVec2(0.058f, 0.000f), ImVec2(0.920f, 0.036f), tint);
    dl->AddImage(tid, ImVec2(x1, y2), ImVec2(x2, y3), ImVec2(0.058f, 0.958f), ImVec2(0.920f, 1.000f), tint);

    // Left & right beveled edges (sampled along the clean parchment-level outer rim).
    dl->AddImage(tid, ImVec2(x0, y1), ImVec2(x1, y2), ImVec2(0.000f, m.parchment_uv0.y), ImVec2(0.058f, m.parchment_uv1.y), tint);
    dl->AddImage(tid, ImVec2(x2, y1), ImVec2(x3, y2), ImVec2(0.920f, m.parchment_uv0.y), ImVec2(1.000f, m.parchment_uv1.y), tint);

    // Interior fill sampled from the measured solid terracotta clay band.
    dl->AddImage(tid, ImVec2(x1, y1), ImVec2(x2, y2), m.clay_uv0, m.clay_uv1, tint);
  }

  void OnDraw(ImGuiIO& io) override {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    auto* almanac_card = ui_textures_.GetPtx("images/almanac_plantcard.ptx");
    auto* portrait_bg = ui_textures_.GetPtx("images/almanac_groundday.ptx");
    const auto* title_font = ui_textures_.GetFont("DwarvenTodcraft18");
    const auto* body_font = ui_textures_.GetFont("BrianneTod16");
    const auto* header_font = title_font ? title_font : body_font;

    // Wait until game assets are mounted; never draw non-game fallback boxes.
    const auto& card_m = ui_textures_.GetAlmanacCardMetrics();
    if (!almanac_card || !card_m.valid || !title_font || !body_font) return;

    rex::system::AchievementEvent ev{};
    float elapsed = 0.0f;
    bool should_play_sound = false;
    bool empty_now = false;

    {
      std::lock_guard lock(mutex_);
      const auto now = Clock::now();
      while (!queue_.empty()) {
        auto& front = queue_.front();
        if (!front.started) {
          front.started = now;
        }
        elapsed = std::chrono::duration<float>(now - *front.started).count();
        if (elapsed >= kTotalSec) {
          queue_.pop_front();
          continue;
        }
        ev = front.event;
        if (!front.sound_played) {
          front.sound_played = true;
          should_play_sound = true;
        }
        break;
      }
      empty_now = queue_.empty();
    }

    if (empty_now) {
      if (registered_.exchange(false)) {
        imgui_drawer()->RemoveDialog(this);
      }
      return;
    }

    if (should_play_sound && pvz::audio::IsNativeAudioEnabled()) {
      pvz::audio::NativeAudioEngine::Instance().PlaySoundByName("chime", 1.0);
    }

    // Smooth ease-out slide in from the right, hold, ease-in fade out.
    float slide = 0.0f;
    float alpha = 1.0f;
    if (elapsed < kSlideInSec) {
      const float t = std::clamp(elapsed / kSlideInSec, 0.0f, 1.0f);
      const float inv = 1.0f - t;
      slide = inv * inv * inv;
      alpha = std::min(1.0f, t * 2.2f);
    } else if (elapsed > kSlideInSec + kHoldSec) {
      const float t = std::clamp((elapsed - kSlideInSec - kHoldSec) / kSlideOutSec, 0.0f, 1.0f);
      slide = t * t * 0.45f;
      alpha = 1.0f - t;
    }

    const float k = std::clamp(io.DisplaySize.y / 720.0f, 0.85f, 2.5f);
    const float card_w = 420.0f * k;
    const float card_h = 122.0f * k;
    const float margin = 20.0f * k;

    const float x0 = io.DisplaySize.x - margin - card_w + slide * (card_w + margin * 2.0f);
    const float y0 = io.DisplaySize.y - margin - card_h;
    const float x1 = x0 + card_w;
    const float y1 = y0 + card_h;

    const ImU32 white_a = ScaleAlpha(IM_COL32(255, 255, 255, 255), alpha);

    // 1. Real Almanac terracotta outer card (borders, cracks & shadow from main.pak).
    DrawAlmanacTerracottaCard(dl, almanac_card, card_m, ImVec2(x0, y0), ImVec2(x1, y1), k, white_a);

    // 2. Header row directly on the terracotta strip in PvZ's DwarvenTodcraft18
    //    tinted Almanac gold with a soft drop shadow.
    const float header_y = y0 + 10.0f * k;
    const float header_scale = 0.78f * k;
    const ImU32 gold_a = ScaleAlpha(IM_COL32(255, 224, 96, 255), alpha);
    const ImU32 shadow_a = ScaleAlpha(IM_COL32(42, 18, 4, 210), alpha);
    const std::string header = HeaderText();
    if (header_font) {
      header_font->DrawText(dl, ImVec2(x0 + 19.5f * k, header_y + 1.5f * k), header, shadow_a, header_scale);
      header_font->DrawText(dl, ImVec2(x0 + 18.0f * k, header_y), header, gold_a, header_scale);
      if (ev.achievement.gamerscore > 0) {
        char gbuf[24];
        std::snprintf(gbuf, sizeof(gbuf), "%uG", ev.achievement.gamerscore);
        const float gw = header_font->MeasureWidth(gbuf, header_scale);
        header_font->DrawText(dl, ImVec2(x1 - 20.5f * k - gw, header_y + 1.5f * k), gbuf, shadow_a, header_scale);
        header_font->DrawText(dl, ImVec2(x1 - 22.0f * k - gw, header_y), gbuf, gold_a, header_scale);
      }
    }

    // 3. Content row: portrait window on the left + hand-drawn Almanac parchment on the right.
    const float row_y0 = y0 + 35.0f * k;
    const float row_y1 = y1 - 15.0f * k;
    const float row_h = row_y1 - row_y0;

    // Portrait: Almanac day-lawn + achievement icon framed by the exact recessed
    // cutout window measured from `almanac_plantcard.ptx`.
    const float frame_sz = row_h;
    const float fx0 = x0 + 16.0f * k;
    const float fy0 = row_y0;
    const float fx1 = fx0 + frame_sz;
    const float fy1 = row_y1;
    const float inset = 5.0f * k;

    if (portrait_bg) {
      dl->AddImage(reinterpret_cast<ImTextureID>(portrait_bg),
                   ImVec2(fx0 + inset, fy0 + inset), ImVec2(fx1 - inset, fy1 - inset),
                   ImVec2(0, 0), ImVec2(1, 1), white_a);
    }
    if (auto* icon = icons_.GetIcon(ev.achievement)) {
      dl->AddImage(reinterpret_cast<ImTextureID>(icon),
                   ImVec2(fx0 + inset, fy0 + inset), ImVec2(fx1 - inset, fy1 - inset),
                   ImVec2(0, 0), ImVec2(1, 1), white_a);
    }
    pvz::ui::DrawSubNineSlice(dl, almanac_card,
                              ImVec2(fx0, fy0), ImVec2(fx1, fy1),
                              card_m.cutout_uv0, card_m.cutout_uv1,
                              card_m.cutout_border_px, card_m.cutout_border_px,
                              card_m.cutout_border_px, card_m.cutout_border_px,
                              0.60f * k, white_a);

    // 4. Hand-drawn Almanac cream parchment sheet measured directly from `almanac_plantcard.ptx`.
    const float px0 = fx1 + 8.0f * k;
    const float py0 = row_y0;
    const float px1 = x1 - 18.0f * k;
    const float py1 = row_y1;
    pvz::ui::DrawSubNineSlice(dl, almanac_card,
                              ImVec2(px0, py0), ImVec2(px1, py1),
                              card_m.parchment_uv0, card_m.parchment_uv1,
                              10.0f, 10.0f, 10.0f, 10.0f, 0.70f * k, white_a);

    // 5. Achievement title + description in real PvZ Almanac bitmap fonts & ink colors.
    const float tx0 = px0 + 12.0f * k;
    const float text_w = std::max(40.0f * k, px1 - tx0 - 10.0f * k);
    dl->PushClipRect(ImVec2(px0 + 6.0f * k, py0 + 5.0f * k),
                     ImVec2(px1 - 6.0f * k, py1 - 5.0f * k), true);

    const float title_scale = 0.80f * k;
    const float body_scale = 0.82f * k;
    float ty = py0 + 8.0f * k;

    if (title_font && !ev.achievement.label.empty()) {
      title_font->DrawText(dl, ImVec2(tx0, ty), ev.achievement.label,
                           ScaleAlpha(IM_COL32(96, 48, 18, 255), alpha), title_scale);
      ty += title_font->LineHeight(title_scale) + 1.0f * k;
    }
    if (body_font && !ev.achievement.description.empty()) {
      body_font->DrawTextWrapped(dl, ImVec2(tx0, ty), text_w, ev.achievement.description,
                                 ScaleAlpha(IM_COL32(40, 50, 90, 255), alpha), body_scale, 2);
    }
    dl->PopClipRect();
  }

  rex::ui::WindowedAppContext& app_;
  rex::ui::AchievementIconCache icons_;
  pvz::ui::GameUiTextureCache ui_textures_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
  std::mutex mutex_;
  std::deque<PendingToast> queue_;
  std::atomic<bool> registered_{false};
};
