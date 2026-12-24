#pragma once
// T23: Lifecycle & CVar facade for the in-process native render backend.
// Portable header (no Windows.h, D3D12, or Vulkan headers).

#include "seam_sink.h"
#include "xenos_common.h"
#include <cstdint>
#include <string>
#include <vector>

namespace rex::ui {
class Presenter;
}

namespace pvz::render {

// True when --pvz_native_render_shadow=true is enabled (Stage A offscreen shadow mode).
bool IsShadowEnabled();

// True when --pvz_native_render=true is enabled (Stage B on-screen presentation mode).
bool IsPresentEnabled();

// True when either shadow or on-screen native rendering is enabled.
bool IsNativeRenderActive();

constexpr bool CanBypassXenos(bool present, bool shadow, bool backend_ready, bool presenter_ready) {
  return present && !shadow && backend_ready && presenter_ready;
}

// With Xenos bypassed nobody consumes the guest D3D command segment, but D3D
// still appends to it. Its write pointer addresses the last word written, so an
// empty segment starts at start - 4 (as in 822B5040). The limit is soft: D3D
// checks it before a packet, leaving slack for one. Past it, reuse the segment;
// otherwise the stream runs over neighbouring memory, including VdGlobalXamDevice.
constexpr uint32_t BypassedCommandWrite(uint32_t write, uint32_t limit, uint32_t start) {
  return start && start <= limit && write > limit ? start - 4 : write;
}

// The original renderer remains authoritative until both native components are ready.
bool IsBypassXenos();

// True when --pvz_native_render_inject_error=true is enabled (negative control: +1px X shift).
bool IsErrorInjectionEnabled();

// Optional explicit directory for shadow step captures (empty = derive "<step_dir>-shadow").
std::string ShadowCaptureDirectory();

// Registers the dedicated SDK Presenter owned by PvzApp for Stage B (--pvz_native_render=true).
void SetNativePresenter(rex::ui::Presenter* presenter);
rex::ui::Presenter* GetNativePresenter();

// Sets/queries the desired target output resolution (window or explicit WxH / fractional scale)
// and computes its inscribed 16:9 viewport.
void SetTargetResolution(uint32_t width, uint32_t height);
TargetViewport GetTargetViewport();

// Returns the lazily initialized in-process backend sink when native rendering is enabled,
// or nullptr if disabled or the graphics provider is not yet available.
ISeamSink* GetNativeRenderSink();

// Reads back the latest presented 1280x720 RGB24 frame from the native backend.
bool ReadbackShadowRgb(uint32_t& out_width, uint32_t& out_height, std::vector<uint8_t>& out_rgb);

// Shuts down and releases the native backend resources (safe to call even if never initialized).
void ShutdownNativeRenderer();

}  // namespace pvz::render
