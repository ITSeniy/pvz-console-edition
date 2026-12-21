#pragma once
// T21 diagnostic integration. The public T14 API stays in render_trace.h.
#include <cstdint>

namespace pvz::native {
bool RenderSeamTracing();
void PrepareRenderSeamTrace();
}
