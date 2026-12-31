// pvz - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <rex/rex_app.h>
#include <rex/filesystem.h>
#include <rex/embedded_metadata.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include "mouse_bridge.h"
#include "input_backend.h"
#include "display_sync.h"
#include "linux_desktop.h"
#include "hitch_profiler.h"
#include "game_settings.h"
#include "key_bindings.h"
#include "render_scale.h"
#include "native_layers.h"
#include "native/diagnostic_policy.h"
#include "achievement_notifications.h"
#include <rex/ui/overlay/achievement_notification.h>
#include "achievement_catalog.h"
#include "game_edition.h"
#include "recomplauncher.h"
#include "recomp_achievements.h"
#include "import_text.h"
#include <rex/string/utf8.h>
#include "pc_menus.h"
#include "audio/audio_seam.h"
#include "audio/native_audio.h"
#include "io/io_seam.h"
#include "net/net_input_bridge.h"
#include "net/lobby.h"
#include "net/net_lobby_ui.h"
#include "render/native_renderer.h"
#include <rex/ui/graphics_provider.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/windowed_app_context.h>
#include <imgui.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <commdlg.h>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <SDL3/SDL_messagebox.h>
#endif

std::jthread StartFrameCapture(rex::Runtime* runtime);
std::jthread StartInputReplay();

class PvzApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    pvz::InitializeLauncher();
    return std::unique_ptr<PvzApp>(new PvzApp(ctx, "pvz-console-edition",
        PPCImageConfig));
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    pvz::native::PrepareRenderDiagnostics();
    config.gpu_plugin = "xenos";
    config.input_factory = CreatePvzInputSystem;
  }

  void OnConfigurePaths(rex::PathConfig& paths) override {
#ifdef __APPLE__
    // Finder launches the bundle without the shell launcher's path overrides.
    // Share its profile in a checkout, and keep a moved app's data outside the bundle.
    const auto exe = rex::filesystem::GetExecutableFolder();
    const auto build = exe.parent_path().parent_path().parent_path();
    const auto root = build.parent_path().parent_path().parent_path();
    const bool in_tree = build.parent_path().filename() == "build" &&
        std::filesystem::is_regular_file(root / "pvz_manifest.toml");
    if (in_tree && rex::cvar::Query<std::string>("user_data_root").empty()) {
      paths.user_data_root = root / "runtime-data/user";
      if (rex::cvar::Query<std::string>("cache_root").empty())
        paths.cache_root = root / "runtime-data/cache";
    }
    const auto base = in_tree ? root : paths.user_data_root;
    if (paths.game_data_root.empty()) paths.game_data_root = base / "assets";
    if (rex::cvar::Query<std::string>("log_file").empty()) {
      std::filesystem::create_directories(base / "logs");
      rex::cvar::SetFlagByName("log_file", (base / "logs/pvz.log").string());
    }
    if (std::filesystem::current_path() == "/") {
      std::filesystem::create_directories(base);
      std::filesystem::current_path(base);
    }
#else
    // Started without the launcher: keep the game files in their own folder,
    // not in the working directory.
    if (paths.game_data_root.empty())
      paths.game_data_root = rex::filesystem::GetExecutableFolder() / "assets";
#endif
    std::filesystem::create_directories(paths.user_data_root);
    const auto config = paths.user_data_root / "pvz.toml";
    const auto defaults = rex::filesystem::GetExecutableFolder() / "pc_defaults.toml";
    if (!std::filesystem::exists(config) && std::filesystem::exists(defaults))
      std::filesystem::copy_file(defaults, config);
    paths.config_path = config;
  }

  std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override { return nullptr; }
  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog() override {
    return nullptr;
  }
  // First launch without game data: import the player's own package before
  // the runtime loads default.xex. Existing data continues immediately.
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
      std::function<void(rex::PathConfig)> resume) override {
    if (window()) {
      window()->SetTitle("Plants vs. Zombies - Console Edition");
      ApplyWindowIcon();
    }
    // The GPU plugin (and its resolution_scale) is loaded now; the GPU reads
    // the scale when the runtime is constructed after this.
    pvz::ApplyRenderScale();
    if (!std::getenv("PVZ_TEST_IMPORT_DIALOG") && pvz::GameFilesReady(defaults.game_data_root))
      return defaults;

    // The guest cannot draw until the XEX and its resources are installed.
    // Enter the platform picker after the SDK starts pumping window events.
    import_root_ = defaults.game_data_root;
    resume_import_ = [defaults, resume = std::move(resume)] { resume(defaults); };
    app_context().CallInUIThreadDeferred([this, alive = host_settings_alive_] {
      if (*alive) BeginImport();
    });
    return std::nullopt;
  }
  bool OnWindowCloseRequested() override {
    // The SDK may exit directly from OnClosing without calling OnShutdown.
    if (runtime() && runtime()->kernel_state()) pvz::recomp::Stop(achievements());
    StopPackageWork();
    pvz::layers::StopLog();
    return true;
  }
  void OnMouseMove(rex::ui::MouseEvent& event) override { CapturePointer(event); }
  void OnWindowPixelSizeChanged(uint32_t pixel_width, uint32_t pixel_height) override {
    pvz::NotifyWindowPixelSize(pixel_width, pixel_height);
    pvz::RefreshDisplaySyncRate();
    ReXApp::OnWindowPixelSizeChanged(pixel_width, pixel_height);
  }
  void OnPostSetup() override {
    // The SDK titles the window with the internal app name and its build stamp.
    if (window()) {
      window()->SetTitle("Plants vs. Zombies - Console Edition");
      app_context().CallInUIThreadSynchronous([this] { ApplyWindowIcon(); });
    }
    // Keep the SDK presenter attached on initialization failure.
    auto* sink = pvz::render::GetNativeRenderSink();
    if (pvz::render::IsPresentEnabled() && sink) {
      app_context().CallInUIThreadSynchronous([this] {
        auto* graphics = runtime() ? runtime()->graphics_system() : nullptr;
        auto* provider = graphics ? graphics->provider() : nullptr;
        if (!provider || !window()) return;
        native_presenter_ = provider->CreatePresenter();
        if (!native_presenter_) {
          REXLOG_ERROR("T23 Stage B: failed to create native Presenter");
          return;
        }
        window()->SetPresenter(native_presenter_.get());
        if (immediate_drawer()) immediate_drawer()->SetPresenter(native_presenter_.get());
#ifdef __APPLE__
        // The SDK continuously repaints while any ImGui dialog is registered,
        // including hidden overlays. On Metal FIFO these extra presents can
        // consume every other refresh. Drive ImGui from guest frames instead.
        if (imgui_drawer()) {
          imgui_drawer()->SetPresenter(nullptr);
          native_presenter_->AddUIDrawerFromUIThread(imgui_drawer(), 64);
        }
#else
        if (imgui_drawer()) imgui_drawer()->SetPresenter(native_presenter_.get());
#endif
        pvz::render::SetNativePresenter(native_presenter_.get());
        pvz::NotifyWindowPixelSize(window()->GetActualPhysicalWidth(), window()->GetActualPhysicalHeight());
        REXLOG_INFO("T23 Stage B: attached native Presenter to window and ImGui stack");
      });
    }
    if (pvz::render::IsPresentEnabled() && !native_presenter_)
      REXLOG_WARN("T23: native output unavailable, keeping SDK presenter and Xenos rendering");
    if (pvz::audio::IsNativeAudioEnabled()) {
      pvz::audio::NativeAudioEngine::Instance().Initialize();
    }
    pvz::layers::StartLog();
#ifdef _WIN32
    pvz::net::SetLobbyWindow(window()->GetNativeWindowHandle());
#endif
    pvz::SetHostSettingsCallback([this, alive = host_settings_alive_] {
      if (!alive->load()) return;
      app_context().CallInUIThreadDeferred([this, alive] {
        if (alive->load()) ApplyHostSettings();
      });
    });
    pvz::SetHostMenuCallback([this, alive = host_settings_alive_](pvz::HostMenu menu) {
      if (!alive->load()) return;
      auto show = [this, alive, menu] {
        if (!alive->load()) return;
        if (menu == pvz::HostMenu::Quit) { window()->RequestClose(); return; }
        if (menu == pvz::HostMenu::Unlock) { ChooseGamePackage(); return; }
      };
      // A frame replay must finish opening the host overlay (including its
      // pointer cancellation) before the current logical update continues.
      if (rex::cvar::Query<bool>("pvz_replay_frame_locked"))
        app_context().CallInUIThreadSynchronous(show);
      else app_context().CallInUIThreadDeferred(show);
    });
  }
  void OnMouseDown(rex::ui::MouseEvent& event) override { CaptureButton(event, true); }
  void OnMouseUp(rex::ui::MouseEvent& event) override { CaptureButton(event, false); }
  void OnMouseWheel(rex::ui::MouseEvent& event) override {
    if (auto point = CapturePointer(event)) pvz::PublishWheel(*point, event.scroll_y());
  }
  void OnWindowFocusChanged(bool focused) override {
    if (focused) pvz::RefreshDisplaySyncRate();
    if (pvz::net::IsSessionActive()) {
      if (!focused) pvz::ResetKeyboardInput();
      return;
    }
    if (!focused && rex::cvar::Query<std::string>("pvz_input_replay").empty()) {
      pvz::PublishPointer(std::nullopt);
      pvz::PublishFocusLost();
    }
  }

#ifdef _WIN32
  bool ConstructRuntime(const rex::PathConfig& paths) override {
    // ReXGlue 0.10 names its shared section Local\xenia_memory_<host tick>.
    // Two processes can sample the same tick and map each other's guest heap.
    // Serialize only setup, including the deferred path after first-run import.
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\PvZConsoleEdition.GuestMemoryInit");
    if (!mutex) {
      REXLOG_ERROR("Cannot create guest memory startup mutex: {}", GetLastError());
      return false;
    }
    const DWORD wait = WaitForSingleObject(mutex, 30000);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
      const auto error = wait == WAIT_FAILED ? GetLastError() : wait;
      CloseHandle(mutex);
      REXLOG_ERROR("Cannot acquire guest memory startup mutex: {}", error);
      return false;
    }
    const auto release = [](HANDLE handle) {
      ReleaseMutex(handle);
      CloseHandle(handle);
    };
    std::unique_ptr<void, decltype(release)> guard(mutex, release);
    return ReXApp::ConstructRuntime(paths);
  }
#else
  bool ConstructRuntime(const rex::PathConfig& paths) override {
    const char* runtime_dir = std::getenv("XDG_RUNTIME_DIR");
    std::error_code ec;
    const auto lock_dir = (runtime_dir && *runtime_dir)
        ? std::filesystem::path(runtime_dir)
        : std::filesystem::temp_directory_path(ec);
    const auto lock_path = (lock_dir.empty() ? std::filesystem::path("/tmp") : lock_dir) /
        "pvz-console-edition-guest-memory.lock";
    const int fd = open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd >= 0) {
      while (flock(fd, LOCK_EX) != 0 && errno == EINTR) {}
    }
    struct Guard {
      int fd;
      ~Guard() {
        if (fd >= 0) {
          flock(fd, LOCK_UN);
          close(fd);
        }
      }
    } guard{fd};
    return ReXApp::ConstructRuntime(paths);
  }
#endif

  void OnLoadXexImage(std::string&) override {
    REXLOG_INFO("PvZ guest memory mapping {}", runtime()->memory()->file_name().string());
    pvz::ApplyGameLanguage(runtime()->game_data_root());
  }
  void OnPostLaunchModule(rex::system::XThread*) override {
    frame_capture_ = StartFrameCapture(runtime());
    input_replay_ = StartInputReplay();
    if (const auto* preview = std::getenv("PVZ_TEST_ACHIEVEMENT_TOAST")) {
      const bool pair = std::string_view(preview) == "pair";
      achievement_preview_ = std::jthread([this, pair](std::stop_token stop) {
        std::mutex mutex;
        std::unique_lock lock(mutex);
        std::condition_variable_any delay;
        delay.wait_for(lock, stop, std::chrono::seconds(6), [] { return false; });
        if (stop.stop_requested()) return;
        if (const auto zero = achievements().FindAchievement(0)) {
          REXLOG_INFO("PvZ achievement preview: ID 0, {}G, unlocked={}, {}",
                      zero->gamerscore, achievements().IsUnlocked(0), zero->label);
          achievements().ShowAchievementNotification(0);
          if (pair) achievements().ShowAchievementNotification(1);
        }
      });
    }
  }
  void OnPreLaunchModule() override {
    if (pvz::LauncherBigPicture()) pvz::PublishControllerActivity();
    // Keep the SDK bindings configurable. Route both keys through the replay input path.
    rex::ui::UnregisterBind("bind_settings");
    rex::ui::UnregisterBind("bind_achievements");
    REXLOG_INFO("PvZ achievement shortcut {}", rex::cvar::GetFlagByName("bind_achievements"));
    const auto language =
        static_cast<rex::system::XLanguage>(rex::cvar::Query<uint32_t>("user_language"));
    pvz::RestoreAchievementZero(achievements(), runtime()->kernel_state()->title_xdbf(), language);
    pvz::recomp::Start(achievements(), PVZ_APP_VERSION,
        rex::cvar::Query<bool>("pvz_test_unlock") ||
        !rex::cvar::Query<std::string>("pvz_input_replay").empty());
    pvz::achievements::notices.Subscribe(achievements());
    const auto catalog = achievements().ListAchievements();
    uint32_t score = 0, ids = 0;
    for (const auto& item : catalog) {
      score += item.gamerscore;
      if (item.id < 12) ids |= 1u << item.id;
    }
    if (catalog.size() != 12 || ids != 0xfff || score != 200) {
      REXLOG_WARN("Unexpected PvZ achievement catalog: {} entries, {}G, ID mask {:#x}",
                  catalog.size(), score, ids);
    } else {
      REXLOG_INFO("PvZ achievements: {} entries, {}G, IDs 0-11", catalog.size(), score);
    }
    pvz::io::ConfigureIoSeamRoots(
        runtime()->game_data_root(),
        runtime()->user_data_root(),
        rex::filesystem::GetExecutableFolder());
    pvz::ConfigureGameSettings(runtime()->user_data_root() / "pvz.toml", runtime()->game_data_root());
    if (!pvz::net::InitAndHandshake()) {
      REXLOG_ERROR("PvZ net initialization failed; exiting");
      std::_Exit(1);
    }
  }
  void OnShutdown() override {
    if (runtime() && runtime()->kernel_state()) pvz::recomp::Stop(achievements());
    StopPackageWork();
    achievement_preview_.request_stop();
    if (achievement_preview_.joinable()) achievement_preview_.join();
    if (runtime() && runtime()->kernel_state())
      pvz::achievements::notices.Unsubscribe(achievements());
#ifdef _WIN32
    pvz::net::SetLobbyWindow(nullptr);
#endif
    pvz::net::StopLobby();
    pvz::net::Shutdown();
    pvz::layers::StopLog();
    pvz::io::ShutdownIoSeam();
    pvz::StopHitchProfiler();
    pvz::SetHostSettingsCallback({});
    pvz::SetHostMenuCallback({});
#ifdef _WIN32
    if (!display_device_.empty()) ChangeDisplaySettingsExW(display_device_.c_str(), nullptr, nullptr, 0, nullptr);
#endif
    input_replay_.request_stop();
    if (input_replay_.joinable()) input_replay_.join();
    frame_capture_.request_stop();
    if (frame_capture_.joinable()) frame_capture_.join();
    pvz::render::SetNativePresenter(nullptr);
    pvz::render::ShutdownNativeRenderer();
    if (native_presenter_) {
#ifdef __APPLE__
      if (imgui_drawer()) native_presenter_->RemoveUIDrawerFromUIThread(imgui_drawer());
#else
      if (imgui_drawer()) imgui_drawer()->SetPresenter(nullptr);
#endif
      if (immediate_drawer()) immediate_drawer()->SetPresenter(nullptr);
      if (window()) window()->SetPresenter(nullptr);
      native_presenter_.reset();
    }
    pvz::PublishPointer(std::nullopt);
    pvz::RemoveDisplaySync();
  }

 private:
  std::unique_ptr<rex::ui::Presenter> native_presenter_;
  std::shared_ptr<std::atomic_bool> host_settings_alive_ = std::make_shared<std::atomic_bool>(true);
  std::string applied_display_;
  std::wstring display_device_;
  std::optional<bool> applied_vsync_;
  bool icon_applied_ = false;
  std::jthread package_worker_;
  std::filesystem::path import_root_;
  std::function<void()> resume_import_;

  void StopPackageWork() {
    host_settings_alive_->store(false);
    if (package_worker_.joinable()) package_worker_.join();
  }

  // The worker never waits on the UI. A close can join it even during a
  // publication, and queued completions cannot resume a closing app.
  template <typename Work, typename Done>
  void RunPackageWork(Work work, Done done) {
    package_worker_ = std::jthread([this, alive = host_settings_alive_, work, done] {
      auto result = work();
      if (!*alive) return;
      app_context().CallInUIThreadDeferred([alive, done, result = std::move(result)] {
        if (*alive) done(result);
      });
    });
  }

  enum class Choice { Cancel, Yes, No };
  Choice ImportPrompt(std::u16string_view message, bool retry) {
#ifdef _WIN32
    const auto owner = static_cast<HWND>(window()->GetNativeWindowHandle());
    const std::wstring wide(message.begin(), message.end());
    const int answer = MessageBoxW(owner, wide.c_str(), L"Plants vs. Zombies", retry ?
        MB_RETRYCANCEL | MB_ICONERROR : MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (answer == IDYES || answer == IDRETRY) return Choice::Yes;
    if (answer == IDNO) return Choice::No;
#else
    const auto language = pvz::ConfiguredLanguage();
    const auto body = rex::string::to_utf8(message);
    const auto label = [language](pvz::Localized text) { return rex::string::to_utf8(text(language)); };
    const auto cancel = label({u"Cancel", u"Abbrechen", u"Cancelar", u"Annuler", u"Annulla", u"キャンセル"});
    const auto yes = retry ? label({u"Retry", u"Erneut", u"Reintentar", u"Réessayer", u"Riprova", u"再試行"})
                           : label({u"Yes", u"Ja", u"Sí", u"Oui", u"Sì", u"はい"});
    const auto no = label({u"No", u"Nein", u"No", u"Non", u"No", u"いいえ"});
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, cancel.c_str()},
        {retry ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0u, 1, yes.c_str()},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, no.c_str()}};
    SDL_MessageBoxData dialog{retry ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION,
        nullptr, "Plants vs. Zombies", body.c_str(), retry ? 2 : 3, buttons, nullptr};
    int answer = 0;
    if (SDL_ShowMessageBox(&dialog, &answer)) {
      if (answer == 1) return Choice::Yes;
      if (answer == 2) return Choice::No;
    } else REXLOG_ERROR("PvZ first-run prompt unavailable. Use --pvz_import_answer=full or trial.");
#endif
    return Choice::Cancel;
  }

  void ImportFailed(const std::string& error, const pvz::Localized* hint = nullptr) {
    REXLOG_ERROR("PvZ first-run import failed: {}", error);
    const auto lang = pvz::ConfiguredLanguage();
    const auto message = hint && lang != pvz::Language::En ? std::u16string((*hint)(lang)) : rex::string::to_utf16(error);
    if (rex::cvar::Query<std::string>("pvz_import_answer").empty() &&
        ImportPrompt(message, true) == Choice::Yes) {
      app_context().CallInUIThreadDeferred([this, alive = host_settings_alive_] {
        if (*alive) BeginImport();
      });
      return;
    }
    window()->RequestClose();
  }

  void BeginImport() {
    ApplyWindowIcon();
    const auto answer = rex::cvar::Query<std::string>("pvz_import_answer");
    if (!answer.empty() && answer != "full" && answer != "trial" && answer != "cancel") {
      ImportFailed("Use full, trial or cancel for --pvz_import_answer.");
      return;
    }
    if (!answer.empty() && rex::cvar::Query<std::string>("pvz_unlock_package").empty()) {
      ImportFailed("Specify the file with --pvz_unlock_package.");
      return;
    }
    std::string error;
    const auto package = ChooseGamePackageFile(error);
    if (!error.empty()) { ImportFailed(error); return; }
    if (package.empty()) { window()->RequestClose(); return; }
    window()->SetTitle("Plants vs. Zombies - " + rex::string::to_utf8(pvz::setup::kChecking(pvz::ConfiguredLanguage())));
    REXLOG_INFO("PvZ first-run import: checking game package");
    auto setup = std::make_shared<pvz::GameImport>();
    RunPackageWork([setup, package] { return setup->Prepare(package); },
        [this, setup, answer](const pvz::PackageCheck& check) {
      if (!check.ok) { ImportFailed(check.error, &pvz::setup::kInvalid); return; }
      Choice choice = Choice::Yes;
      if (answer == "cancel") choice = Choice::Cancel;
      else if (!check.disc) {
        if (answer.empty()) choice = ImportPrompt(pvz::setup::kEdition(pvz::ConfiguredLanguage()), false);
        else if (answer == "trial") choice = Choice::No;
      }
      if (choice == Choice::Cancel) {
        REXLOG_INFO("PvZ first-run import cancelled");
        window()->RequestClose();
        return;
      }
      window()->SetTitle("Plants vs. Zombies - " + rex::string::to_utf8(pvz::setup::kInstalling(pvz::ConfiguredLanguage())));
      REXLOG_INFO("PvZ first-run import: installing {}", check.disc ? "disc" : "XBLA");
      RunPackageWork([setup, root = import_root_, choice] { return setup->Install(root, choice == Choice::Yes); },
          [this](const pvz::GameEdition& edition) {
        if (!edition.receipt_written) { ImportFailed(edition.reason, &pvz::setup::kWrite); return; }
        REXLOG_INFO("PvZ first-run import: {} ({})", edition.full ? "full" : "trial", edition.reason);
        auto resume = std::move(resume_import_);
        resume();
      });
    });
  }

  // XBLA package file chosen by the player (or pvz_unlock_package in replays).
  std::filesystem::path ChooseGamePackageFile(std::string& error) {
    std::filesystem::path package = rex::cvar::Query<std::string>("pvz_unlock_package");
#ifdef _WIN32
    if (package.empty() && window()) {
      std::array<wchar_t, 4096> file{};
      OPENFILENAMEW dialog{};
      dialog.lStructSize = sizeof(dialog);
      dialog.hwndOwner = static_cast<HWND>(window()->GetNativeWindowHandle());
      dialog.lpstrFilter = L"Xbox LIVE Arcade package or Xbox 360 disc image\0*.*\0";
      dialog.lpstrFile = file.data();
      dialog.nMaxFile = DWORD(file.size());
      const auto prompt = pvz::setup::kChoose(pvz::ConfiguredLanguage());
      const std::wstring title(prompt.begin(), prompt.end());
      dialog.lpstrTitle = title.c_str();
      dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
      // The game may hide the Windows cursor; the dialog needs it.
      window()->SetCursorVisibility(rex::ui::Window::CursorVisibility::kVisible);
      if (GetOpenFileNameW(&dialog)) package = file.data();
      else if (CommDlgExtendedError()) error = "Cannot open the file picker. Use --pvz_unlock_package=<file>.";
      if (runtime()) ApplyHostSettings();
    }
#else
    if (package.empty() && window()) {
      window()->SetCursorVisibility(rex::ui::Window::CursorVisibility::kVisible);
      const auto title = rex::string::to_utf8(pvz::setup::kChoose(pvz::ConfiguredLanguage()));
#ifdef __APPLE__
      error = "Cannot open the file picker. Use --pvz_unlock_package=<file>.";
      const std::vector<std::vector<const char*>> pickers = {{
          "/usr/bin/osascript", "-e", "on run argv",
          "-e", "POSIX path of (choose file with prompt (item 1 of argv))",
          "-e", "end run", title.c_str(), nullptr}};
#else
      error = "Install zenity or kdialog, or specify the file with --pvz_unlock_package=<file>.";
      const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
      const bool prefer_kde = (std::getenv("KDE_FULL_SESSION") != nullptr) ||
          (desktop && std::string_view(desktop).find("KDE") != std::string_view::npos);
      std::vector<std::vector<const char*>> pickers = {
          {"zenity", "--file-selection", "--title", title.c_str(), nullptr},
          {"kdialog", "--title", title.c_str(), "--getopenfilename", ".", nullptr}};
      if (prefer_kde) std::swap(pickers[0], pickers[1]);
#endif
      for (const auto& argv : pickers) {
        int fds[2]{-1, -1};
        if (pipe(fds) != 0) continue;
        const pid_t pid = fork();
        if (pid < 0) {
          close(fds[0]);
          close(fds[1]);
          continue;
        }
        if (pid == 0) {
          close(fds[0]);
          dup2(fds[1], STDOUT_FILENO);
          close(fds[1]);
          const int devnull = open("/dev/null", O_WRONLY);
          if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
          }
          execvp(argv[0], const_cast<char* const*>(argv.data()));
          _exit(127);
        }
        close(fds[1]);
        std::string chosen;
        char chunk[512];
        for (;;) {
          const ssize_t got = read(fds[0], chunk, sizeof(chunk));
          if (got > 0) chosen.append(chunk, size_t(got));
          else if (got == 0) break;
          else if (errno != EINTR) break;
        }
        close(fds[0]);
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        // 127: this picker is not installed. Any other status is the player's answer.
        if (!WIFEXITED(status) || WEXITSTATUS(status) > 1) continue;
        error.clear();
        if (WEXITSTATUS(status) == 1) break;
        while (!chosen.empty() && (chosen.back() == '\n' || chosen.back() == '\r')) chosen.pop_back();
        package = chosen;
        break;
      }
      if (runtime()) ApplyHostSettings();
    }
#endif
    return package;
  }
  // In-game "Unlock Full Game": the player already confirmed ownership in
  // the native prompt. Files imported at first launch were checked then, so
  // only the declaration changes. Without such an import (development
  // assets), the package is picked and checked here, off the UI thread.
  void ChooseGamePackage() {
    const auto root = runtime()->game_data_root();
    const auto imported = pvz::ImportedPackageSha256(root);
    std::string error;
    std::filesystem::path package;
    if (imported.empty()) {
      package = ChooseGamePackageFile(error);
      if (package.empty()) { pvz::PostUnlockResult({false, error}); return; }
    }
    RunPackageWork([root, imported, package]() -> pvz::UnlockResult {
      auto hash = imported;
      if (hash.empty()) {
        const auto check = pvz::InspectGamePackage(package);
        if (!check.ok) return {false, check.error};
        hash = check.package_sha256;
      }
      const auto edition = pvz::RecordFullEdition(root, hash);
      REXLOG_INFO("PvZ in-game unlock receipt: {}", edition.reason);
      if (edition.full) return {true, {}};
      if (pvz::GameFilesReady(root)) return {false, "The import receipt cannot be written to the game folder.", true};
      return {false, "The game files changed. Import the game again."};
    }, pvz::PostUnlockResult);
  }
  void ApplyWindowIcon() {
    if (!window() || icon_applied_) return;
    const auto icon = rex::FindEmbeddedMetadataAsset("icons/app.ico");
#ifdef __linux__
    const auto png = rex::FindEmbeddedMetadataAsset("icons/game.png");
    if (!pvz::ApplyLinuxWindowIcon(
            icon ? icon->bytes.data() : nullptr, icon ? icon->bytes.size() : 0,
            png ? png->bytes.data() : nullptr, png ? png->bytes.size() : 0)) {
      return;
    }
#else
    if (icon) window()->SetIcon(icon->bytes.data(), icon->bytes.size());
#endif
    icon_applied_ = true;
  }
  void ApplyHostSettings() {
    if (!window()) return;
    ApplyWindowIcon();
    window()->SetCursorVisibility(pvz::HostCursorVisible() ? rex::ui::Window::CursorVisibility::kVisible :
        rex::ui::Window::CursorVisibility::kHidden);
    const bool vsync = rex::cvar::Query<bool>("pvz_vsync");
    if (applied_vsync_ != vsync) {
      // Recreate the swap chain with the matching tearing capability.
#ifdef _WIN32
      // The display-sync binding also supplies the actual DXGI Present interval.
      rex::cvar::SetFlagByName("d3d12_allow_variable_refresh_rate_and_tearing", vsync ? "false" : "true");
#else
      rex::cvar::SetFlagByName("vulkan_allow_present_mode_immediate", vsync ? "false" : "true");
      rex::cvar::SetFlagByName("vulkan_allow_present_mode_fifo_relaxed", vsync ? "false" : "true");
#ifdef __APPLE__
      // ReXGlue falls back to FIFO when the faster present modes are disabled.
      // Leave guest GPU waits independent of the Metal display refresh.
      rex::cvar::SetFlagByName("vulkan_allow_present_mode_mailbox", vsync ? "false" : "true");
#endif
#endif
      // Keep the same presentation path for both settings. The native swap
      // hook supplies the frame clock; SDK guest VSync waits are disabled.
      rex::cvar::SetFlagByName("host_present_from_non_ui_thread", "true");
      auto* graphics = runtime()->graphics_system();
#ifndef __APPLE__
      const bool installed = graphics && pvz::InstallDisplaySync(graphics->provider(), window()->GetNativeWindowHandle(), vsync);
#endif
      if (auto* presenter = native_presenter_ ? native_presenter_.get() : (graphics ? graphics->presenter() : nullptr)) {
        window()->SetPresenter(nullptr);
        window()->SetPresenter(presenter);
      }
      applied_vsync_ = vsync;
#ifdef __APPLE__
      REXLOG_INFO("PvZ MoltenVK presentation: {}", vsync ? "FIFO" : "prefer immediate");
#else
      if (!installed) REXLOG_WARN("PvZ display synchronization binding unavailable for this presenter");
#ifdef _WIN32
      constexpr const char* kTearing = "DXGI tearing";
#else
      constexpr const char* kTearing = "Vulkan immediate";
#endif
      REXLOG_INFO("PvZ display synchronization: {} ({} {}, frames paced by {})", vsync, kTearing, !vsync,
          vsync ? std::string("display refresh") : std::to_string(rex::cvar::Query<int32_t>("pvz_frame_limit")) + " FPS timer");
#endif
    }
    const auto mode = rex::cvar::Query<std::string>("pvz_display_mode");
    if (applied_display_ == mode) return;
#ifdef _WIN32
    if (!display_device_.empty()) {
      ChangeDisplaySettingsExW(display_device_.c_str(), nullptr, nullptr, 0, nullptr);
      display_device_.clear();
    }
    if (mode == "fullscreen") {
      const auto handle = static_cast<HWND>(window()->GetNativeWindowHandle());
      MONITORINFOEXW monitor{}; monitor.cbSize = sizeof(monitor);
      if (handle && GetMonitorInfoW(MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST), &monitor)) {
        DEVMODEW display{}; display.dmSize = sizeof(display);
        display.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        display.dmPelsWidth = rex::cvar::Query<int32_t>("window_width");
        display.dmPelsHeight = rex::cvar::Query<int32_t>("window_height");
        if (!display.dmPelsWidth || !display.dmPelsHeight) {
          display.dmPelsWidth = window()->GetActualPhysicalWidth();
          display.dmPelsHeight = window()->GetActualPhysicalHeight();
        }
        // With VSync the game draws one frame per refresh, up to its 100 FPS
        // limit: pick the fastest advertised rate up to 100 Hz for this size,
        // so each frame is one 10 ms simulation step at 100 Hz. Otherwise the
        // monitor keeps its rate.
        DEVMODEW candidate{}; candidate.dmSize = sizeof(candidate);
        for (DWORD index = 0; EnumDisplaySettingsW(monitor.szDevice, index, &candidate); ++index)
          if (candidate.dmPelsWidth == display.dmPelsWidth && candidate.dmPelsHeight == display.dmPelsHeight &&
              candidate.dmDisplayFrequency >= 60 && candidate.dmDisplayFrequency <= 100 &&
              (!(display.dmFields & DM_DISPLAYFREQUENCY) || candidate.dmDisplayFrequency > display.dmDisplayFrequency)) {
            display.dmFields |= DM_DISPLAYFREQUENCY; display.dmDisplayFrequency = candidate.dmDisplayFrequency;
          }
        if (ChangeDisplaySettingsExW(monitor.szDevice, &display, nullptr, CDS_FULLSCREEN, nullptr) == DISP_CHANGE_SUCCESSFUL)
          display_device_ = monitor.szDevice;
      }
    }
#endif
    window()->SetFullscreen(mode != "windowed");
    REXLOG_INFO("PvZ display mode: {} (desktop mode retained: {})", mode, display_device_.empty());
    applied_display_ = mode;
  }
  std::jthread frame_capture_;
  std::jthread input_replay_;
  std::jthread achievement_preview_;
  std::optional<pvz::Point> CapturePointer(const rex::ui::MouseEvent& event) {
    // A replay owns the mouse snapshot, so physical clicks cannot alter the
    // diagnostic scenario while it runs. Keyboard/gamepad still work.
    if (!rex::cvar::Query<std::string>("pvz_input_replay").empty()) return std::nullopt;
    // ImGui updates WantCaptureMouse only while it draws a dialog. A closed
    // host dialog would otherwise leave it set and block the game.
    if (!window()->HasFocus() || (imgui_drawer() && imgui_drawer()->HasDialogs() &&
        imgui_drawer()->GetIO().WantCaptureMouse)) {
      pvz::PublishPointer(std::nullopt);
      return std::nullopt;
    }
    auto point = pvz::MapPointer(float(event.x()), float(event.y()),
        float(window()->GetActualPhysicalWidth()), float(window()->GetActualPhysicalHeight()),
        rex::cvar::Query<bool>("present_letterbox"),
        float(rex::cvar::Query<double>("pvz_mouse_canvas_width")),
        float(rex::cvar::Query<double>("pvz_mouse_canvas_height")));
    pvz::PublishPointer(point);
    return point;
  }
  void CaptureButton(rex::ui::MouseEvent& event, bool down) {
    auto point = CapturePointer(event);
    if (!point || !rex::cvar::Query<bool>("pvz_mouse_cursor")) return;
    int click = 0;
    if (event.button() == rex::ui::MouseEvent::Button::kLeft) click = 1;
    if (event.button() == rex::ui::MouseEvent::Button::kRight) click = -1;
    if (event.button() == rex::ui::MouseEvent::Button::kMiddle) click = 2;
    if (click) pvz::PublishButton(*point, click, down);
  }

};
