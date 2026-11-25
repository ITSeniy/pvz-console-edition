#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace pvz {
// Computes integer Xenos resolution_scale (1..4) from pvz_render_scale.
int ResolveRenderScale(std::string_view setting, int output_height);
// Before the GPU starts: configures Xenos resolution_scale and native render target resolution
// (supporting fractional scales like "1.5" and --pvz_native_resolution=auto|<W>x<H>).
void ApplyRenderScale();
// Notifies native resolution auto-tracking when the host window pixel size is initialized or resized.
void NotifyWindowPixelSize(uint32_t pixel_width, uint32_t pixel_height);
// The integer Xenos scale (1..4), fractional native scale, and setting strings this launch uses.
int RunningRenderScale();
double RunningNativeRenderScale();
void GetTargetRenderSize(uint32_t& out_w, uint32_t& out_h);
std::string RunningRenderScaleSetting();
bool IsNativeResolutionAuto();
}
