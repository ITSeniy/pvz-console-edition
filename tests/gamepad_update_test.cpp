#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

union PPCRegister {
  uint64_t u64;
  int64_t s64;
  uint32_t u32;
  int32_t s32;
  double f64;
};

struct PPCContext {
  PPCRegister r1{}, r3{}, r4{}, r5{}, r6{}, r7{}, r8{}, r9{}, r10{}, ctr{};
  uint64_t lr = 0;
};

#include "game/Gamepad.cpp"

namespace {

void Require(bool ok, const char* msg) {
  if (!ok) {
    std::cerr << "FAILED: " << msg << "\n";
    std::abort();
  }
}

struct Event {
  enum Kind { Down, Up, Axis, Vib } kind;
  int32_t a = 0;
  uint32_t b = 0;
  uint32_t c = 0;
};

std::vector<Event> g_events;
uint32_t g_mock_poll_result = 0;
uint16_t g_mock_buttons = 0;
uint8_t g_mock_lt = 0;
uint8_t g_mock_rt = 0;
int16_t g_mock_lx = 0;
int16_t g_mock_ly = 0;
int16_t g_mock_rx = 0;
int16_t g_mock_ry = 0;
uint32_t g_mock_packet = 1;
uint16_t g_last_vib_left = 0;
uint16_t g_last_vib_right = 0;

}  // namespace

namespace pvz::game {

void GamepadListener::ButtonDown(int32_t button, uint32_t user_index, uint32_t flags, CallSite) {
  g_events.push_back({Event::Down, button, user_index, flags});
}

void GamepadListener::ButtonUp(int32_t button, uint32_t user_index, uint32_t flags, CallSite) {
  g_events.push_back({Event::Up, button, user_index, flags});
}

void GamepadListener::AxisMove(int32_t axis, uint32_t user_index, int32_t value, CallSite) {
  g_events.push_back({Event::Axis, axis, user_index, static_cast<uint32_t>(value)});
}

namespace detail {

uint32_t QueryXInputState(uint32_t, XInputStateView* out_state, CallSite) {
  if (g_mock_poll_result != 0) return g_mock_poll_result;
  out_state->packet_number = g_mock_packet++;
  out_state->buttons = g_mock_buttons;
  out_state->left_trigger = g_mock_lt;
  out_state->right_trigger = g_mock_rt;
  out_state->thumb_lx = g_mock_lx;
  out_state->thumb_ly = g_mock_ly;
  out_state->thumb_rx = g_mock_rx;
  out_state->thumb_ry = g_mock_ry;
  return 0;
}

uint32_t ApplyXInputVibration(uint32_t user_index, XInputVibrationView* vibration, CallSite) {
  g_last_vib_left = vibration->left_motor_speed;
  g_last_vib_right = vibration->right_motor_speed;
  g_events.push_back({Event::Vib, static_cast<int32_t>(g_last_vib_left), user_index,
                      static_cast<uint32_t>(g_last_vib_right)});
  return 0;
}

int32_t GetDigitalStickThreshold() { return 24575; }

const GamepadUpdateSites& GetGamepadUpdateSites() {
  static const GamepadUpdateSites kSites{};
  return kSites;
}

void TraceGamepadRepeatEvent(const Gamepad*, uint32_t, uint32_t) {}
void TraceGamepadRepeatResult(const Gamepad*, uint32_t) {}

}  // namespace detail

}  // namespace pvz::game

int main() {
  std::array<uint8_t, 0x2000> mem{};
  PPCContext ctx{};
  ctx.r1.u32 = 0x1800;
  pvz::native::GuestScope scope(ctx, mem.data(), nullptr, nullptr);

  constexpr uint32_t kListenerAddr = 0x100;
  constexpr uint32_t kPadAddr = 0x200;
  auto* pad = reinterpret_cast<pvz::game::Gamepad*>(mem.data() + kPadAddr);
  pad->user_index = 0u;
  pad->listener = kListenerAddr;
  pad->state.Reset();
  constexpr uint32_t map[16]{0x20, 0x10, 0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200,
                             0,    0,    0x40,   0x80,   1,      2,      4,     8};
  for (int i = 0; i < 16; ++i) pad->button_map[i] = map[i];

  // 1. Digital button edge (A = 0x1000 -> button 6 via button_map[2]) + trigger + D-pad mapping.
  g_events.clear();
  g_mock_buttons = 0x1001;  // A (0x1000 -> button 6) + D-pad Up (0x0001 -> button 16 & 0)
  g_mock_lt = 50;
  pad->Update(0);
  Require(pad->state.connected == 1, "connected should be 1");
  Require(pad->state.button_down[6] == 1, "A button (6) should be down");
  Require(pad->state.button_down[12] == 1, "left trigger 12 should be down");
  Require(pad->state.button_down[16] == 1, "dpad 16 should be down");

  // Zero-tick repeat must not advance hold_ticks.
  pad->Update(0);
  Require(pad->state.hold_ticks[16] == 0, "repeat_steps=0 must not advance hold_ticks");

  // 2. 100 Hz repeat: 26 ticks exceeds repeat_delay[16] == 25.
  g_events.clear();
  pad->Update(26);
  Require(pad->state.repeat_count[16] == 1, "repeat_count[16] should increment to 1");
  Require(pad->state.hold_ticks[16] == 1, "hold_ticks[16] should reset to repeat_count");
  bool saw_rep_16 = false, saw_rep_0 = false;
  for (const auto& ev : g_events) {
    if (ev.kind == Event::Down && ev.a == 16 && ev.c == 1) saw_rep_16 = true;
    if (ev.kind == Event::Down && ev.a == 0 && ev.c == 3) saw_rep_0 = true;
  }
  Require(saw_rep_16 && saw_rep_0, "expected repeat events for 16 (flags=1) and 0 (flags=3)");

  // 3. Radial deadzone & digital stick threshold.
  g_events.clear();
  g_mock_buttons = 0;
  g_mock_lt = 0;
  g_mock_lx = 3000;
  g_mock_ly = 4000;
  pad->Update(0);
  Require(pad->state.axes[0] == 0 && pad->state.axes[1] == 0, "deadzone should zero axes");

  g_events.clear();
  g_mock_lx = 26000;
  g_mock_ly = 0;
  pad->Update(0);
  Require(pad->state.axes[0] == 26000, "outside deadzone should keep lx");
  Require(pad->state.button_down[3] == 1, "lx > 24575 should trigger stick right (3)");

  // 4. Disconnect releases held buttons and resets state.
  g_events.clear();
  g_mock_poll_result = 1167;
  pad->Update(0);
  Require(pad->state.connected == 0, "disconnect should clear connected");
  Require(pad->state.button_down[3] == 0, "disconnect should release button 3");
  Require(pad->state.repeat_delay[0] == 25 && pad->state.repeat_delay[4] == 100 &&
              pad->state.repeat_delay[16] == 25,
          "disconnect should reset repeat delays");

  // 5. Vibration timer step (0.01f per Update).
  g_events.clear();
  pad->vibration_left = 1.0f;
  pad->vibration_right = 0.5f;
  pad->vibration_duration = 0.1f;
  pad->vibration_remaining = 0.1f;
  pad->Update(0);
  Require(std::fabs(static_cast<float>(pad->vibration_remaining) - 0.09f) < 0.001f,
          "vibration_remaining should decrement by 0.01");
  Require(g_last_vib_left > 58000 && g_last_vib_right > 29000,
          "vibration motor speeds should scale with remaining/duration");

  std::cout << "gamepad_update_test passed\n";
  return 0;
}
