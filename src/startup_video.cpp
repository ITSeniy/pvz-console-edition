#include "pvz_pch.h"
#include "game_settings.h"
#include "guest_memory.h"
#include "display_sync.h"
#include "hitch_profiler.h"
#include "native/render_seam_trace.h"
#include "render/native_renderer.h"
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

REX_EXTERN(__imp__sub_822DB228); // WMV player creation
REX_EXTERN(__imp__sub_822DAC58); // WMV render/status
REX_EXTERN(__imp__sub_822B2138); // D3DDevice swap, the sole VdSwap caller
REX_EXTERN(__imp__sub_822B5E20); // D3DDevice_InsertCallback (used by XMV triple-buffer retirement)
namespace {
std::atomic_bool skip_requested{false}, intro_active{false};
struct FrameClock {
  using Clock = std::chrono::steady_clock;
  Clock::time_point next{}, report = Clock::now(), previous{};
  unsigned frames = 0;
  double longest = 0;
#ifdef _WIN32
  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  ~FrameClock() { if (timer) CloseHandle(timer); }
#endif
  void Wait() {
    int32_t limit = rex::cvar::Query<int32_t>("pvz_frame_limit");
    if (rex::cvar::Query<bool>("pvz_fps_cap_60")) limit = std::min(limit, 60);
    const auto interval = std::chrono::nanoseconds(1000000000 / std::max(limit, 1));
    auto now = Clock::now();
    // During the 30 FPS XMV intro video, sub_822DAC58 already paces frames to
    // the movie audio clock; adding multi-refresh WaitForDisplayRefresh stalls
    // on top turns 33.3 ms frames into 36–42 ms judder on high-Hz monitors.
    if (intro_active.load(std::memory_order_relaxed)) {
      next = now;
    } else if (pvz::WaitForDisplayRefresh()) {
      next = Clock::now();
    } else if (next == Clock::time_point{} || now > next + interval * 2) {
      next = now;
    } else if (now < next) {
#ifdef _WIN32
      LARGE_INTEGER due{};
      due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(next - now).count() / 100;
      if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
      else
#endif
        std::this_thread::sleep_until(next);
    }
    next += interval;
    ++frames;
    // A stalled game thread shows up as one long present interval; name it
    // in the log so freezes can be matched with what the game was doing.
    const auto presented = Clock::now();
    if (previous != Clock::time_point{}) {
      const double frame = std::chrono::duration<double, std::milli>(presented - previous).count();
      longest = std::max(longest, frame);
      if (frame >= 100) REXLOG_INFO("PvZ frame hitch: {:.0f} ms", frame);
    }
    previous = presented;
    const double elapsed = std::chrono::duration<double>(presented - report).count();
    if (elapsed >= 10) {
      if (rex::cvar::Query<bool>("pvz_input_trace"))
        REXLOG_INFO("PvZ frame pacing: {} presents / {:.3f}s = {:.2f} FPS (timer limit {}), longest {:.0f} ms", frames, elapsed,
            frames / elapsed, rex::cvar::Query<int32_t>("pvz_frame_limit"), longest);
      frames = 0; longest = 0; report = presented;
    }
  }
};
}
bool pvz::RequestIntroSkip() {
  if (!intro_active.load()) return false;
  skip_requested.store(true); return true;
}
REX_HOOK_RAW(sub_822DB228) {
  const bool startup = ctx.lr == 0x8219FE2C;
  if (startup) skip_requested.store(false);
  __imp__sub_822DB228(ctx, base);
  if (!startup) return;
  // The guest skips its playback loop on a failed creation. Never leave
  // the frame limiter disabled or consume title-screen clicks in that case.
  intro_active.store(ctx.r3.s32 >= 0);
  if (ctx.r3.s32 < 0) REXLOG_WARN("PvZ startup intro initialization failed: {:08X}", ctx.r3.u32);
  else REXLOG_INFO("PvZ startup intro initialized");
}
REX_HOOK_RAW(sub_822DAC58) {
  constexpr uint32_t kEndOfMovie = 0x16660026;
  if (ctx.lr != 0x8219FEF0) {
    __imp__sub_822DAC58(ctx, base);
    return;
  }
  const bool skip = rex::cvar::Query<bool>("pvz_skip_intro");
  if (skip || skip_requested.exchange(false)) {
    intro_active.store(false);
    ctx.r3.u64 = kEndOfMovie;  // Return through the guest's normal cleanup.
    REXLOG_INFO("PvZ startup intro skipped ({})", skip ? "setting" : "click");
    return;
  }
  __imp__sub_822DAC58(ctx, base);
  // 8219FF14 releases the player on end-of-movie and negative status.
  if (ctx.r3.s32 < 0 || ctx.r3.u32 == kEndOfMovie) {
    intro_active.store(false);
    if (ctx.r3.s32 < 0) REXLOG_WARN("PvZ startup intro playback failed: {:08X}", ctx.r3.u32);
    else REXLOG_INFO("PvZ startup intro completed");
  }
}
REX_HOOK_RAW(sub_822B2138) {
  // Pace front-buffer submissions, regardless of the native D3D wrapper.
  // The finished frame goes out at once; the wait then holds the next update
  // until the refresh, so input is read late and a frame never sits ready.
  pvz::NoteFrameReady();
  pvz::NotePresent();
  pvz::NoteGuestFrame();
  if (!pvz::render::IsBypassXenos()) {
    __imp__sub_822B2138(ctx, base);
  } else {
    ctx.r3.u64 = 0;
  }
  static thread_local FrameClock clock; clock.Wait();
}
REX_HOOK_RAW(sub_822B5E20) {
  if (!pvz::native::RenderSeamTracing() && pvz::render::IsBypassXenos() && ctx.r5.u32) {
    // Under IsBypassXenos(), Xenos CP never executes PM4 callbacks; fire the synchronous
    // GPU frame-completion callback immediately so XMV's 3-slot queue does not stall at step 4.
    const uint32_t device = ctx.r3.u32;
    const uint32_t ret_wptr = device ? pvz::guest::Read(base, device + 48) : 0;
    const uint64_t saved_lr = ctx.lr;
    const uint32_t cb_flags = ctx.r4.u32;
    const uint32_t cb_fn = ctx.r5.u32;
    const uint32_t cb_ctx = ctx.r6.u32;
    ctx.r3.u64 = cb_ctx;
    ctx.r4.u64 = cb_flags;
    ctx.ctr.u64 = cb_fn;
    REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
    ctx.lr = saved_lr;
    ctx.r3.u64 = ret_wptr;
    return;
  }
  __imp__sub_822B5E20(ctx, base);
}

