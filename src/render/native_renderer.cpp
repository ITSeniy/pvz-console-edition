#include "native_renderer.h"
#include "render_scale.h"

#include <rex/cvar.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <atomic>
#include <memory>
#include <mutex>

#ifdef _WIN32
#include "d3d12_backend.h"
#else
#include "vulkan_backend.h"
#endif

REXCVAR_DEFINE_BOOL(pvz_native_render, true, "PvZ",
                    "T23 Stage B: display the native GPU backend frame on screen (under ImGui and toasts)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(pvz_native_render_shadow, false, "PvZ",
                    "T23 Stage A: render in parallel to an offscreen 1280x720 native GPU target from the render seam")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pvz_native_render_shadow_dir, "", "Diagnostics",
                      "T23 Stage A: optional output directory for native shadow step captures")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(pvz_native_render_inject_error, false, "Diagnostics",
                    "T23 Stage A negative control: shift native rendered geometry by +1px horizontally")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace pvz::render {

namespace {
std::mutex g_mutex;
std::unique_ptr<ISeamSink> g_backend;
bool g_init_attempted = false;
std::atomic_bool g_backend_ready{false};
std::atomic<rex::ui::Presenter*> g_native_presenter{nullptr};
std::atomic<uint32_t> g_target_width{kLogicalScreenWidth};
std::atomic<uint32_t> g_target_height{kLogicalScreenHeight};
}  // namespace

bool IsShadowEnabled() {
  static const bool enabled = REXCVAR_GET(pvz_native_render_shadow);
  return enabled;
}

bool IsPresentEnabled() {
  static const bool enabled = REXCVAR_GET(pvz_native_render);
  return enabled;
}

bool IsNativeRenderActive() {
  return IsShadowEnabled() || IsPresentEnabled();
}

bool IsBypassXenos() {
  return CanBypassXenos(IsPresentEnabled(), IsShadowEnabled(),
                        g_backend_ready.load(std::memory_order_acquire), GetNativePresenter() != nullptr);
}

bool IsErrorInjectionEnabled() {
  static const bool enabled = REXCVAR_GET(pvz_native_render_inject_error);
  return enabled;
}

std::string ShadowCaptureDirectory() {
  return REXCVAR_GET(pvz_native_render_shadow_dir);
}

void SetNativePresenter(rex::ui::Presenter* presenter) {
  g_native_presenter.store(presenter, std::memory_order_release);
}

rex::ui::Presenter* GetNativePresenter() {
  return g_native_presenter.load(std::memory_order_acquire);
}

void SetTargetResolution(uint32_t width, uint32_t height) {
  const uint32_t clamped_w = (width >= 64u && width <= 16384u) ? width : kLogicalScreenWidth;
  const uint32_t clamped_h = (height >= 64u && height <= 16384u) ? height : kLogicalScreenHeight;
  g_target_width.store(clamped_w, std::memory_order_release);
  g_target_height.store(clamped_h, std::memory_order_release);
}

TargetViewport GetTargetViewport() {
  uint32_t w = kLogicalScreenWidth;
  uint32_t h = kLogicalScreenHeight;
  pvz::GetTargetRenderSize(w, h);
  return ComputeInscribed16x9Viewport(w, h);
}

ISeamSink* GetNativeRenderSink() {
  if (!IsNativeRenderActive()) return nullptr;
  std::lock_guard lock(g_mutex);
  if (g_backend) return g_backend.get();
  if (g_init_attempted) return nullptr;

  auto* runtime = rex::Runtime::instance();
  auto* graphics = runtime ? static_cast<rex::graphics::GraphicsSystem*>(runtime->graphics_system()) : nullptr;
  auto* provider = graphics ? graphics->provider() : nullptr;
  if (!provider) return nullptr;

  g_init_attempted = true;
  const bool inject_error = IsErrorInjectionEnabled();
#ifdef _WIN32
  g_backend = CreateD3D12Backend(provider, inject_error);
#else
  g_backend = CreateVulkanBackend(provider, inject_error);
#endif
  if (!g_backend) {
    REXLOG_ERROR("T23: failed to initialize native GPU backend");
  } else {
    g_backend_ready.store(true, std::memory_order_release);
    REXLOG_INFO("T23: initialized native GPU backend (present={}, shadow={}, inject_error={})",
                IsPresentEnabled(), IsShadowEnabled(), inject_error);
  }
  return g_backend.get();
}

bool ReadbackShadowRgb(uint32_t& out_width, uint32_t& out_height, std::vector<uint8_t>& out_rgb) {
  ISeamSink* sink = GetNativeRenderSink();
  if (!sink) return false;
  return sink->ReadbackOutputRgb(out_width, out_height, out_rgb);
}

void ShutdownNativeRenderer() {
  std::lock_guard lock(g_mutex);
  g_backend_ready.store(false, std::memory_order_release);
  if (g_backend) {
    g_backend->Shutdown();
    g_backend.reset();
  }
  g_init_attempted = false;
}

}  // namespace pvz::render
