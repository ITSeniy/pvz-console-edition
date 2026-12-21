// One diagnostic input policy for the render-boundary tools T21 (command
// stream, pvz_render_seam_trace) and T22 (step frames, pvz_capture_steps).
// Both are off in normal play and in T14/T12 runs; this file then only
// forwards to the original Xbox bodies with an unchanged context.
//
// Xbox evidence (unchanged from the T21/T22 reports):
// * 82482114 seeds the separate CRT generator 825F9810 from host ticks;
//   the call returns to 82482118.
// * Particle noise reseeds from a heap address times a tick at
//   8228170C/8228176C (returns 82281714/82281784): the address is replaced
//   by the particle's first-encounter number, the multiply is kept.
// * TitleScreen::Draw (sine returns to 822188E8) and the StartButton pulse
//   (82218174) take the logical step instead of loading-dependent counters.
#include "diagnostic_policy.h"
#include "render_seam_trace.h"
#include "render_trace.h"
#include "guest_memory.h"
#include "net/net_input_bridge.h"
#include <rex/hook.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <cstdlib>
#include <atomic>
#include <charconv>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>

REXCVAR_DECLARE(std::string, pvz_deterministic_seed);
REXCVAR_DECLARE(bool, pvz_replay_frame_locked);
namespace pvz {
extern std::atomic<uint64_t> replay_step;
void PrepareFrameReplay();
}

namespace {
std::mutex mutex;
std::map<uint32_t, uint32_t> particle_ids;
std::atomic<uint64_t> initial_seeds{0}, particle_reseeds{0};
uint32_t Seed() {
  static const uint32_t seed = [] {
    const auto text = REXCVAR_GET(pvz_deterministic_seed);
    uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size())
      throw std::runtime_error("render diagnostics require a decimal u32 pvz_deterministic_seed");
    return value;
  }();
  return seed;
}
}

namespace pvz::native {
[[noreturn]] void FailRenderDiagnostic(std::string_view message) {
  REXLOG_ERROR("PvZ render diagnostic failed: {}", message);
  rex::FlushLogging();
  std::_Exit(2);
}

void PrepareRenderDiagnostics() {
  try {
    const bool locked = REXCVAR_GET(pvz_replay_frame_locked);
    if ((RenderTracing() || RenderDiagnosticPolicy()) && !locked)
      FailRenderDiagnostic("requires --pvz_replay_frame_locked=true");
    if (locked) PrepareFrameReplay();
    if (RenderDiagnosticPolicy()) ValidateRenderDiagnosticSeed();
    if (StepCaptureEnabled()) ValidateStepCapture();
    PrepareRenderSeamTrace();
    if (RenderTracing()) OpenGraphicsTrace();
  } catch (const std::exception& e) {
    FailRenderDiagnostic(e.what());
  }
}

bool RenderDiagnosticPolicy() {
  static const bool enabled = RenderSeamTracing() || StepCaptureEnabled();
  return enabled;
}
DiagnosticPolicyCounts RenderDiagnosticCounts() {
  std::lock_guard lock(mutex);
  return {initial_seeds.load(), particle_reseeds.load(), particle_ids.size()};
}
void ValidateRenderDiagnosticSeed() { Seed(); }
}

REX_EXTERN(__imp__sub_825F9810);
REX_HOOK_RAW(sub_825F9810) {
  const bool net_active = pvz::net::IsSessionActive();
  if (pvz::native::RenderDiagnosticPolicy() || net_active) {
    const auto caller = uint32_t(ctx.lr);
    if (caller == 0x82482118) {
      ctx.r3.u64 = net_active ? pvz::net::SessionSeed() : Seed();
      ++initial_seeds;
    } else if (caller == 0x82281714 || caller == 0x82281784) {
      std::lock_guard lock(mutex);
      const auto particle = ctx.r31.u32;
      const auto id = particle_ids.try_emplace(particle, uint32_t(particle_ids.size() + 1)).first->second;
      uint32_t multiplier = pvz::guest::Read(base, particle + 0x24);
      if (caller == 0x82281714) {
        --multiplier;
        if (multiplier == UINT32_MAX) multiplier = pvz::guest::Read(base, particle + 0x20) - 1;
      }
      ctx.r3.u64 = multiplier * id;
      ++particle_reseeds;
    }
  }
  __imp__sub_825F9810(ctx, base);
}

REX_EXTERN(__imp__sub_825F9350);
REX_HOOK_RAW(sub_825F9350) {
  if (pvz::native::RenderDiagnosticPolicy()) {
    const auto step = pvz::replay_step.load();
    if (ctx.lr == 0x822188E8) {
      ctx.f1.f64 = float(step) * pvz::guest::Float(base, 0x820B5664);
    } else if (ctx.lr == 0x82218174) {
      const auto increment = pvz::guest::Float(base, 0x820B53F4);
      const auto period = pvz::guest::Float(base, 0x820B53F8);
      ctx.f1.f64 = float(std::fmod(double(step) * increment, period));
    }
  }
  __imp__sub_825F9350(ctx, base);
}
