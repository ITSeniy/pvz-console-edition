#include "render_scale.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

REXCVAR_DEFINE_STRING(pvz_render_scale, "auto", "PvZ",
    "Render resolution scale: auto, 1-4, or fractional scale under --pvz_native_render=true");
REXCVAR_DEFINE_STRING(pvz_native_resolution, "", "PvZ",
    "Native render resolution under --pvz_native_render=true: empty (use pvz_render_scale), auto (track window), or <W>x<H>")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
constexpr uint32_t kLogicalW = 1280;
constexpr uint32_t kLogicalH = 720;
int running_scale = 1;
double running_native_scale = 1.0;
std::string running_setting = "auto";
bool native_resolution_auto = false;
std::atomic<uint32_t> target_width{kLogicalW};
std::atomic<uint32_t> target_height{kLogicalH};

std::string ToLowerAscii(std::string_view s) {
  std::string out(s);
  for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return out;
}

bool ParseScale(std::string_view text, double& out_scale) noexcept {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  if (text.empty()) return false;
  double val = 0.0;
  const auto* end = text.data() + text.size();
  auto [ptr, ec] = std::from_chars(text.data(), end, val);
  if (ec != std::errc{} || ptr != end || !std::isfinite(val)) return false;
  if (val < 0.25 || val > 8.0) return false;
  out_scale = val;
  return true;
}

bool ParseResolution(std::string_view text, uint32_t& out_w, uint32_t& out_h) noexcept {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  const size_t sep = text.find_first_of("xX");
  if (sep == std::string_view::npos || sep == 0 || sep + 1 >= text.size()) return false;
  const std::string_view lhs = text.substr(0, sep);
  const std::string_view rhs = text.substr(sep + 1);
  uint32_t w = 0, h = 0;
  auto [p1, e1] = std::from_chars(lhs.data(), lhs.data() + lhs.size(), w);
  auto [p2, e2] = std::from_chars(rhs.data(), rhs.data() + rhs.size(), h);
  if (e1 != std::errc{} || e2 != std::errc{} || p1 != lhs.data() + lhs.size() || p2 != rhs.data() + rhs.size()) return false;
  if (w < 64u || w > 16384u || h < 64u || h > 16384u) return false;
  out_w = w;
  out_h = h;
  return true;
}

void StoreTarget(uint32_t w, uint32_t h) noexcept {
  target_width.store(std::clamp(w, 64u, 16384u), std::memory_order_release);
  target_height.store(std::clamp(h, 64u, 16384u), std::memory_order_release);
}

double InscribedScaleFor(uint32_t w, uint32_t h) noexcept {
  const uint32_t vp_h = (uint64_t(w) * 9u <= uint64_t(h) * 16u)
      ? std::clamp(static_cast<uint32_t>((uint64_t(w) * 9u + 8u) / 16u), 1u, h)
      : h;
  return double(vp_h) / double(kLogicalH);
}

#ifdef _WIN32
// The current mode's height of the display the window opens on (the SDK's
// monitor cvar: 0 or 1 the primary display, n the n-th). Display modes are
// physical pixels whatever the DPI awareness.
int MonitorHeight() {
  struct Search { int wanted, index = 0; HMONITOR found = nullptr; } search{
      std::max(rex::cvar::Query<int32_t>("monitor"), 1)};
  EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
    auto& s = *reinterpret_cast<Search*>(data);
    if (++s.index != s.wanted) return TRUE;
    s.found = monitor;
    return FALSE;
  }, reinterpret_cast<LPARAM>(&search));
  const auto monitor = search.found && search.wanted > 1 ? search.found :
      MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFOEXW info{}; info.cbSize = sizeof(info);
  DEVMODEW mode{}; mode.dmSize = sizeof(mode);
  if (!GetMonitorInfoW(monitor, &info) || !EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode))
    return 720;
  return int(mode.dmPelsHeight);
}
#else
int MonitorHeight() {
  if (!SDL_WasInit(SDL_INIT_VIDEO)) return 720;
  SDL_DisplayID display = 0;
  const int wanted = std::max(rex::cvar::Query<int32_t>("monitor"), 1);
  int count = 0;
  if (SDL_DisplayID* displays = SDL_GetDisplays(&count)) {
    if (wanted > 1 && wanted <= count) display = displays[wanted - 1];
    SDL_free(displays);
  }
  if (!display) display = SDL_GetPrimaryDisplay();
  const SDL_DisplayMode* mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
  if (!mode || mode->h <= 0) return 720;
  const double density = mode->pixel_density > 0.0f ? double(mode->pixel_density) : 1.0;
  return std::max(int(std::lround(double(mode->h) * density)), 1);
}
#endif
}

int pvz::ResolveRenderScale(std::string_view setting, int output_height) {
  if (setting != "auto") {
    double dscale = 1.0;
    if (ParseScale(setting, dscale)) {
      return std::clamp(static_cast<int>(std::llround(dscale)), 1, 4);
    }
    const int scale = setting.size() == 1 ? setting[0] - '0' : 1;
    return std::clamp(scale, 1, 4);
  }
  // A few lines over 720 (1366x768) stay at 1x; from 900 lines up the next
  // whole multiple renders, scaled down to the output.
  const double ratio = double(std::max(output_height, 720)) / 720.0;
  return std::clamp(int(std::ceil(ratio - 0.1)), 1, 4);
}

void pvz::ApplyRenderScale() {
  const auto setting = REXCVAR_GET(pvz_render_scale);
  const auto native_res_raw = REXCVAR_GET(pvz_native_resolution);
  const auto native_res = ToLowerAscii(native_res_raw);
  const bool native_present = rex::cvar::Query<bool>("pvz_native_render");
  const bool native_shadow = rex::cvar::Query<bool>("pvz_native_render_shadow");
  // Fullscreen switches the display to window_width x window_height; windowed
  // and borderless show the frame on the display at its own mode (a window
  // can be maximised).
  const auto display = rex::cvar::Query<std::string>("pvz_display_mode");
  const int window_width = rex::cvar::Query<int32_t>("window_width");
  const int window_height = rex::cvar::Query<int32_t>("window_height");
  const int height = display == "fullscreen" ? (window_height ? window_height : 720) : MonitorHeight();
  running_scale = ResolveRenderScale(setting, height);
  running_setting = setting;
  const bool applied = rex::cvar::SetFlagByName("resolution_scale", std::to_string(running_scale));

  native_resolution_auto = false;
  running_native_scale = double(running_scale);

  if (native_shadow && !native_present && native_res.empty()) {
    StoreTarget(kLogicalW, kLogicalH);
    running_native_scale = 1.0;
  } else if (native_res == "auto") {
    native_resolution_auto = true;
    const uint32_t init_w = window_width > 0 ? uint32_t(window_width) : kLogicalW;
    const uint32_t init_h = window_height > 0 ? uint32_t(window_height) : kLogicalH;
    StoreTarget(init_w, init_h);
    running_native_scale = InscribedScaleFor(init_w, init_h);
  } else if (!native_res.empty() && native_res != "off") {
    uint32_t w = 0, h = 0;
    if (ParseResolution(native_res, w, h)) {
      StoreTarget(w, h);
      running_native_scale = InscribedScaleFor(w, h);
    } else {
      REXLOG_WARN("PvZ invalid pvz_native_resolution='{}'; falling back to 1280x720", native_res_raw);
      StoreTarget(kLogicalW, kLogicalH);
      running_native_scale = 1.0;
    }
  } else if (setting != "auto") {
    double dscale = 1.0;
    if (ParseScale(setting, dscale)) {
      const uint32_t w = static_cast<uint32_t>(std::llround(double(kLogicalW) * dscale));
      const uint32_t h = static_cast<uint32_t>(std::llround(double(kLogicalH) * dscale));
      StoreTarget(w, h);
      running_native_scale = dscale;
    } else {
      StoreTarget(kLogicalW, kLogicalH);
      running_native_scale = 1.0;
    }
  } else if (native_present) {
    native_resolution_auto = true;
    const uint32_t init_w = window_width > 0 ? uint32_t(window_width) : kLogicalW;
    const uint32_t init_h = window_height > 0 ? uint32_t(window_height) : kLogicalH;
    StoreTarget(init_w, init_h);
    running_native_scale = InscribedScaleFor(init_w, init_h);
  } else {
    StoreTarget(kLogicalW, kLogicalH);
    running_native_scale = 1.0;
  }

  REXLOG_INFO("PvZ render scale: {} (native_res='{}', auto={}) -> native {}x{}, Xenos {}x{} (applied {}, now {})",
      setting, native_res_raw, native_resolution_auto,
      target_width.load(), target_height.load(),
      1280 * running_scale, 720 * running_scale, applied, rex::cvar::Query<int32_t>("resolution_scale"));
}

void pvz::NotifyWindowPixelSize(uint32_t pixel_width, uint32_t pixel_height) {
  if (!native_resolution_auto || !rex::cvar::Query<bool>("pvz_native_render")) return;
  if (pixel_width == 0 || pixel_height == 0) return;
  StoreTarget(pixel_width, pixel_height);
  running_native_scale = InscribedScaleFor(pixel_width, pixel_height);
}

void pvz::GetTargetRenderSize(uint32_t& out_w, uint32_t& out_h) {
  out_w = target_width.load(std::memory_order_acquire);
  out_h = target_height.load(std::memory_order_acquire);
}

int pvz::RunningRenderScale() { return running_scale; }
double pvz::RunningNativeRenderScale() { return running_native_scale; }
std::string pvz::RunningRenderScaleSetting() { return running_setting; }
bool pvz::IsNativeResolutionAuto() { return native_resolution_auto; }
