#pragma once
// Shared input policy of the T21/T22 render diagnostics (see .cpp).
#include <cstddef>
#include <cstdint>

namespace pvz::native {
// True when pvz_render_seam_trace or pvz_capture_steps is set.
bool RenderDiagnosticPolicy();
struct DiagnosticPolicyCounts { uint64_t initial_seeds, particle_reseeds; size_t particle_ids; };
DiagnosticPolicyCounts RenderDiagnosticCounts();
void ValidateRenderDiagnosticSeed();
}
