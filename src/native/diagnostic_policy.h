#pragma once
// Shared input policy of the T21/T22 render diagnostics (see .cpp).
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace pvz::native {
// Validate init-only options before guest dispatch. A broken diagnostic run
// must never look like a successful trace to an automated comparison.
void PrepareRenderDiagnostics();
[[noreturn]] void FailRenderDiagnostic(std::string_view message);

// True when pvz_render_seam_trace or pvz_capture_steps is set.
bool RenderDiagnosticPolicy();
struct DiagnosticPolicyCounts { uint64_t initial_seeds, particle_reseeds; size_t particle_ids; };
DiagnosticPolicyCounts RenderDiagnosticCounts();
void ValidateRenderDiagnosticSeed();
}
