// T07b + T35: Xbox 584109FF / 0.0.1.4 ABI binding for Sexy::Gamepad::Update (0x82580D88).
// Source-shaped body lives in src/game/Gamepad.cpp.
#include "game/Gamepad.h"
#include "guest_memory.h"
#include "native/typed.h"
#include "pvz_funcs.h"

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include <array>
#include <chrono>

REXCVAR_DEFINE_BOOL(pvz_gamepad_repeat_fix, true, "PvZ",
                    "Advance gamepad repeat counters once per logical game update (100 Hz)");
REXCVAR_DEFINE_BOOL(pvz_gamepad_repeat_trace, false, "Diagnostics",
                    "Trace raw pad edges, repeat deliveries, focus and accumulated logic ticks");

REX_EXTERN(sub_822CB588);
REX_EXTERN(sub_822CB598);
REX_EXTERN(__imp__sub_82580D88);

namespace {

using pvz::guest::Read;

struct Clock {
  uint32_t pad = 0, manager = 0, step = 0;
};
std::array<Clock, 4> clocks;

uint32_t Manager(uint8_t* base) {
  const auto app = Read(base, 0x82D0BC88);
  return app ? Read(base, app + 0x36C) : 0;
}

uint32_t Step(uint8_t* base) {
  const auto manager = Manager(base);
  return manager ? Read(base, manager + 0x38) : 0;
}

int64_t Milliseconds() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

uint32_t RepeatSteps(uint32_t pad, uint8_t* base) {
  const auto user = Read(base, pad + 4);
  if (user >= clocks.size()) return 0;
  const auto manager = Manager(base);
  const auto step = Step(base);
  auto& clock = clocks[user];
  // A new/reconnected pad starts at the CURRENT step: disconnected time is
  // never charged to a newly pressed button. Counter rewind resets epoch.
  const bool reset = clock.pad != pad || clock.manager != manager || !base[pad + 12];
  const auto elapsed = reset ? 0u : step - clock.step;
  static const bool trace = REXCVAR_GET(pvz_gamepad_repeat_trace);
  static unsigned observed = 0;
  if (trace && (observed++ < 64 || elapsed > 32)) {
    REXLOG_INFO("PvZ repeat clock user {} manager {:08X} step {} previous {} elapsed {} reset {}",
                user, manager, step, clock.step, elapsed, reset);
  }
  clock = {pad, manager, step};
  return elapsed <= 0x7FFFFFFFu ? elapsed : 0u;
}

struct Snapshot {
  uint32_t pad = 0;
  bool native = false;
  std::array<uint8_t, 20> held{};
  std::array<uint32_t, 20> counts{}, repeats{};
};

Snapshot Before(uint32_t pad, uint8_t* base, bool native) {
  static const bool trace = REXCVAR_GET(pvz_gamepad_repeat_trace);
  Snapshot before;
  if (trace) {
    before.pad = pad;
    before.native = native;
    for (unsigned i = 0; i < 20; ++i) {
      before.held[i] = base[pad + 0x28 + i];
      before.counts[i] = Read(base, pad + 0x3C + 4 * i);
      before.repeats[i] = Read(base, pad + 0x8C + 4 * i);
    }
  }
  return before;
}

void After(const Snapshot& before, uint8_t* base) {
  if (!before.pad) return;
  const auto pad = before.pad;
  static unsigned completed = 0;
  if (completed++ < 64) {
    REXLOG_INFO("PvZ repeat poll completed pad {:08X} step {}", pad, Step(base));
  }
  const auto manager = Manager(base);
  const auto focus = manager ? Read(base, manager + 0xA8) : 0;
  bool changed = false;
  for (unsigned i = 0; i < 20; ++i) {
    if (before.held[i] != base[pad + 0x28 + i]) {
      changed = true;
      REXLOG_INFO("PvZ repeat edge ms {} step {} user {} button {} down {} focus {:08X} id {}",
                  Milliseconds(), Step(base), Read(base, pad + 4), i,
                  unsigned(base[pad + 0x28 + i]), focus, focus ? Read(base, focus + 0x6C) : 0);
    } else if (!before.native && before.held[i] &&
               (Read(base, pad + 0x8C + 4 * i) > before.repeats[i] ||
                Read(base, pad + 0x3C + 4 * i) < before.counts[i])) {
      changed = true;
      REXLOG_INFO("PvZ repeat original ms {} step {} user {} source {} focus {:08X} id {}",
                  Milliseconds(), Step(base), Read(base, pad + 4), i, focus,
                  focus ? Read(base, focus + 0x6C) : 0);
    }
  }
  if (changed) {
    const auto app = Read(base, 0x82D0BC88);
    const auto board = app ? Read(base, app + 0x900) : 0;
    const auto user = Read(base, pad + 4);
    if (board && Read(base, board) == 0x820B728C && user < 2) {
      const auto controls = Read(base, board + 0x1B0 + 4 * user);
      if (controls) {
        REXLOG_INFO(
            "PvZ repeat field ms {} step {} user {} mode {} scene {} paused {} x {} y {} packet {} state {}",
            Milliseconds(), Step(base), user, Read(base, app + 0x9CC), Read(base, app + 0x9D0),
            unsigned(base[board + 0x1D9]), pvz::guest::Float(base, controls + 0x58),
            pvz::guest::Float(base, controls + 0x5C), Read(base, controls + 0xBC),
            Read(base, controls + 0x68));
      }
    }
  }
}

}  // namespace

namespace pvz::game {

using pvz::native::GuestFn;
using pvz::native::GuestVirtual;

void GamepadListener::ButtonDown(int32_t button, uint32_t user_index, uint32_t flags,
                                 CallSite site) {
  GuestVirtual<0x0, 0, void(int32_t, uint32_t, uint32_t)>::CallAt(site.lr, this, button, user_index,
                                                                  flags);
}

void GamepadListener::ButtonUp(int32_t button, uint32_t user_index, uint32_t flags,
                               CallSite site) {
  GuestVirtual<0x4, 0, void(int32_t, uint32_t, uint32_t)>::CallAt(site.lr, this, button, user_index,
                                                                  flags);
}

void GamepadListener::AxisMove(int32_t axis, uint32_t user_index, int32_t value, CallSite site) {
  GuestVirtual<0x8, 0, void(int32_t, uint32_t, int32_t)>::CallAt(site.lr, this, axis, user_index,
                                                                 value);
}

namespace detail {

uint32_t QueryXInputState(uint32_t user_index, XInputStateView* out_state, CallSite site) {
  return GuestFn<sub_822CB588, 0, uint32_t(uint32_t, XInputStateView*)>::CallAt(site.lr, user_index,
                                                                                out_state);
}

uint32_t ApplyXInputVibration(uint32_t user_index, XInputVibrationView* vibration, CallSite site) {
  return GuestFn<sub_822CB598, 0, uint32_t(uint32_t, XInputVibrationView*)>::CallAt(
      site.lr, user_index, vibration);
}

int32_t GetDigitalStickThreshold() {
  return static_cast<int32_t>(Read(pvz::native::GuestBase(), 0x827D5840));
}

const GamepadUpdateSites& GetGamepadUpdateSites() {
  static const GamepadUpdateSites kSites{
      {0x82580DB8},
      {0x82581880},
      {0x82580E60},
      {0x82580EE4},
      {0x82580F8C},
      {0x82581018},
      {0x82581094},
      {0x82581128},
      {0x82581158},
      {0x82581204},
      {0x82581234},
      {{ {0x8258128C}, {0x82581358}, {0x82581424}, {0x825814F0} }},
      {{ {0x825812E4}, {0x825813B0}, {0x8258147C}, {0x82581548} }},
      {{ {0x8258130C}, {0x825813D8}, {0x825814A4}, {0x82581570} }},
      {{ {0x825815F4}, {0x8258167C}, {0x82581704}, {0x82581784} }},
      {0x825817CC},
  };
  return kSites;
}

void TraceGamepadRepeatEvent(const Gamepad* pad, uint32_t button, uint32_t flags) {
  static const bool trace = REXCVAR_GET(pvz_gamepad_repeat_trace);
  if (!trace) return;
  uint8_t* base = pvz::native::GuestBase();
  REXLOG_INFO("PvZ repeat event ms {} step {} user {} button {} flags {} source {} repeat_count {}",
              Milliseconds(), Step(base), static_cast<uint32_t>(pad->user_index), button, flags,
              button, static_cast<int32_t>(pad->state.repeat_count[button]));
}

void TraceGamepadRepeatResult(const Gamepad* pad, uint32_t button) {
  static const bool trace = REXCVAR_GET(pvz_gamepad_repeat_trace);
  if (!trace) return;
  uint8_t* base = pvz::native::GuestBase();
  const auto manager = Manager(base);
  const auto focus = manager ? Read(base, manager + 0xA8) : 0;
  REXLOG_INFO("PvZ repeat result ms {} step {} user {} source {} focus {:08X} id {}",
              Milliseconds(), Step(base), static_cast<uint32_t>(pad->user_index), button, focus,
              focus ? Read(base, focus + 0x6C) : 0);
}

}  // namespace detail

}  // namespace pvz::game

REX_HOOK_RAW(sub_82580D88) {
  static const bool enabled = REXCVAR_GET(pvz_gamepad_repeat_fix);
  static const bool trace = REXCVAR_GET(pvz_gamepad_repeat_trace);
  if (!enabled) {
    if (!trace) {
      __imp__sub_82580D88(ctx, base);
      return;
    }
    const auto before = Before(ctx.r3.u32, base, false);
    __imp__sub_82580D88(ctx, base);
    After(before, base);
    return;
  }

  const uint32_t pad_addr = ctx.r3.u32;
  const uint32_t repeat_steps = RepeatSteps(pad_addr, base);
  const auto poll_before = Before(pad_addr, base, true);

  pvz::native::GuestScope scope(ctx, base);
  pvz::native::TypedFrame frame(ctx, base, 0x40);
  auto* pad = pvz::native::GuestObject<pvz::game::Gamepad>(pad_addr);
  pad->Update(repeat_steps);

  After(poll_before, base);
}
