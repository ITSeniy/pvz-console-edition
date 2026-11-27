#pragma once
#include "game_edition.h"
#include "io/asset_vfs.h"
#include "ui/pvz_ui_assets.h"
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/windowed_app_context.h>
#include <rex/logging.h>
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

// First launch without game data: import the player's own XBLA package
// before the runtime loads default.xex (ReXApp::OnFinalizePaths).
// Styled as an in-game PvZ `LawnDialog` stone tombstone dialog; automatically
// upgrades to live `dialog_*.ptx` + PopCap bitmap fonts as soon as `main.pak`
// is mounted (or already present).
class ImportDialog final : public rex::ui::ImGuiDialog {
 public:
  using ChooseFile = std::function<std::filesystem::path()>;
  ImportDialog(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
      rex::ui::WindowedAppContext& app, std::filesystem::path game_data_root, ChooseFile choose,
      std::function<void()> finish, std::function<void()> quit, std::string auto_answer = {})
      : ImGuiDialog(drawer), ui_assets_(immediate), app_(app), root_(std::move(game_data_root)),
        choose_(std::move(choose)), finish_(std::move(finish)), quit_(std::move(quit)),
        auto_answer_(std::move(auto_answer)) {
    TryMountExistingPak();
    imgui_drawer()->AddDialog(this);
  }
  ~ImportDialog() override { *alive_ = false; }
  void Hide() { imgui_drawer()->RemoveDialog(this); }

 private:
  enum class Step { Intro, Working, Edition, Done };
  struct State {
    std::mutex mutex;
    Step step = Step::Intro;
    std::string error, package_sha256;
    bool disc = false;  // owning the disc implies the full game
  };

  void TryMountExistingPak() {
    auto& vfs = pvz::io::AssetVfs::Global();
    if (vfs.Paks().ArchiveCount() > 0) return;
    const auto pak = root_ / "main.pak";
    if (std::filesystem::exists(pak)) {
      vfs.Paks().Mount(pak);
    }
  }

  void Choose() {
    // The Win32 file dialog runs its own message loop; leave ImGui's frame first.
    app_.CallInUIThreadDeferred([this, alive = alive_] {
      if (!*alive) return;
      const auto package = choose_();
      if (package.empty()) return;
      { std::lock_guard lock(state_->mutex); state_->step = Step::Working; state_->error.clear(); }
      REXLOG_INFO("PvZ first-run import: checking game package");
      std::thread([state = state_, package, root = root_] {
        const auto result = pvz::ImportGamePackage(package, root);
        REXLOG_INFO("PvZ first-run import: {}", result.ok ? "game files extracted" : result.error);
        if (result.ok) {
          const auto pak = root / "main.pak";
          if (std::filesystem::exists(pak)) {
            pvz::io::AssetVfs::Global().Paks().Mount(pak);
          }
        }
        std::lock_guard lock(state->mutex);
        state->step = result.ok ? Step::Edition : Step::Intro;
        state->error = result.error;
        state->package_sha256 = result.package_sha256;
        state->disc = result.disc;
      }).detach();
    });
  }

  void Record(bool full) {
    std::string sha;
    { std::lock_guard lock(state_->mutex); sha = state_->package_sha256; state_->step = Step::Done; }
    const bool disc = [&] { std::lock_guard lock(state_->mutex); return state_->disc; }();
    const auto edition = pvz::RecordImport(root_, sha, full, disc);
    REXLOG_INFO("PvZ first-run import: {} ({})", edition.full ? "full" : "trial", edition.reason);
    if (full != edition.full) {
      std::lock_guard lock(state_->mutex);
      state_->step = Step::Edition;
      state_->error = "The import receipt cannot be written to the game folder.";
      return;
    }
    // finish destroys this dialog; call a copy, not the member.
    app_.CallInUIThreadDeferred([finish = finish_, alive = alive_] { if (*alive) finish(); });
  }

  void OnDraw(ImGuiIO& io) override {
    Step step;
    std::string error;
    { std::lock_guard lock(state_->mutex); step = state_->step; error = state_->error; }
    if (step == Step::Done) return;

    // Replay-only (pvz_import_answer): choose the file and answer unattended.
    if (!auto_answer_.empty() && step == Step::Intro && !auto_started_) { auto_started_ = true; Choose(); }
    bool disc = false;
    { std::lock_guard lock(state_->mutex); disc = state_->disc; }
    if (step == Step::Edition && disc && error.empty()) { Record(true); return; }
    if (!auto_answer_.empty() && step == Step::Edition && error.empty()) { Record(auto_answer_ == "full"); return; }

    // Invisible fullscreen window to capture input cleanly.
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##pvz_import_modal", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::End();
    ImGui::PopStyleVar(2);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const float k = std::clamp(H / 720.0f, 0.75f, 2.5f);

    // Subtle dark backdrop so the stone tombstone dialog stands out clearly.
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(8, 12, 18, 220));

    const float dlg_w = std::min(W - 40.0f * k, 620.0f * k);
    const float dlg_h = (step == Step::Working) ? 240.0f * k : 395.0f * k;
    const ImVec2 p0((W - dlg_w) * 0.5f, (H - dlg_h) * 0.5f + 16.0f * k);
    const ImVec2 p1(p0.x + dlg_w, p0.y + dlg_h);

    const std::string_view title =
        (step == Step::Working) ? "IMPORTING GAME FILES"
      : (step == Step::Edition) ? "GAME FILES READY"
                                : "GAME FILES REQUIRED";
    pvz::ui::DrawPvzLawnDialogFrame(dl, ui_assets_, p0, p1, k, title, true);

    const float pad_x = 46.0f * k;
    const float text_w = dlg_w - pad_x * 2.0f;
    const float body_x = p0.x + pad_x;
    float body_y = p0.y + 84.0f * k;
    const ImU32 cream = IM_COL32(236, 232, 208, 255);
    const ImU32 muted = IM_COL32(182, 188, 210, 235);
    const ImU32 err_col = IM_COL32(255, 118, 102, 255);
    const ImVec2 mouse = io.MousePos;

    auto draw_btn = [&](ImVec2 b0, ImVec2 b1, std::string_view label) -> bool {
      const bool hover = (mouse.x >= b0.x && mouse.x <= b1.x && mouse.y >= b0.y && mouse.y <= b1.y);
      const bool down = hover && ImGui::IsMouseDown(ImGuiMouseButton_Left);
      pvz::ui::DrawPvzStoneButton(dl, ui_assets_, b0, b1, label, 0.90f * k, hover, down);
      return hover && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    };

    const float btn_h = 46.0f * k;
    const float btn_y0 = p1.y - 68.0f * k;
    const float btn_y1 = btn_y0 + btn_h;

    if (step == Step::Intro) {
      pvz::ui::DrawPvzBodyText(
          dl, ui_assets_, ImVec2(body_x, body_y), text_w,
          "This port needs the game files from your own copy of Plants vs. Zombies for Xbox 360 (TitleID 584109FF).",
          cream, 0.96f * k, 4);
      body_y += 66.0f * k;
      pvz::ui::DrawPvzBodyText(
          dl, ui_assets_, ImVec2(body_x, body_y), text_w,
          "Choose the XBLA package (from 584109FF/000D0000) or an Xbox 360 disc image (.iso). Files are verified and copied once.",
          muted, 0.90f * k, 4);
      if (!error.empty()) {
        body_y += 74.0f * k;
        pvz::ui::DrawPvzBodyText(dl, ui_assets_, ImVec2(body_x, body_y), text_w, error, err_col, 0.90f * k, 3);
      }
      const float gap = 18.0f * k;
      const float w1 = 290.0f * k;
      const float w2 = 150.0f * k;
      const float bx0 = p0.x + (dlg_w - (w1 + gap + w2)) * 0.5f;
      if (draw_btn(ImVec2(bx0, btn_y0), ImVec2(bx0 + w1, btn_y1), "Choose Game Package")) {
        Choose();
      }
      if (draw_btn(ImVec2(bx0 + w1 + gap, btn_y0), ImVec2(bx0 + w1 + gap + w2, btn_y1), "Quit") ||
          ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        quit_();
      }
    } else if (step == Step::Working) {
      pvz::ui::DrawPvzBodyText(
          dl, ui_assets_, ImVec2(body_x, body_y + 18.0f * k), text_w,
          "Checking and copying the game files... Please wait.",
          cream, 1.00f * k, 3);
    } else {
      pvz::ui::DrawPvzBodyText(
          dl, ui_assets_, ImVec2(body_x, body_y), text_w,
          "Is this the full version that you bought? The trial and the full version use the same package, so only your answer tells them apart.",
          cream, 0.94f * k, 5);
      body_y += 88.0f * k;
      pvz::ui::DrawPvzBodyText(
          dl, ui_assets_, ImVec2(body_x, body_y), text_w,
          "You can also unlock the full version later from the main menu.",
          muted, 0.88f * k, 2);
      if (!error.empty()) {
        body_y += 42.0f * k;
        pvz::ui::DrawPvzBodyText(dl, ui_assets_, ImVec2(body_x, body_y), text_w, error, err_col, 0.90f * k, 3);
      }
      const float gap = 18.0f * k;
      const float bw = 236.0f * k;
      const float bx0 = p0.x + (dlg_w - (bw * 2.0f + gap)) * 0.5f;
      if (draw_btn(ImVec2(bx0, btn_y0), ImVec2(bx0 + bw, btn_y1), "Yes, Full Version")) {
        Record(true);
      }
      if (draw_btn(ImVec2(bx0 + bw + gap, btn_y0), ImVec2(bx0 + bw * 2.0f + gap, btn_y1), "No, Play Trial")) {
        Record(false);
      }
    }
  }

  pvz::ui::GameUiTextureCache ui_assets_;
  rex::ui::WindowedAppContext& app_;
  std::filesystem::path root_;
  ChooseFile choose_;
  std::function<void()> finish_, quit_;
  std::string auto_answer_;
  bool auto_started_ = false;
  std::shared_ptr<State> state_ = std::make_shared<State>();
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};
