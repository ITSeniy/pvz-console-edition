// Source-shaped Sexy::Gamepad declarations for Xbox 584109FF / 0.0.1.4.
// Member layout and Update() behavior strictly follow Xbox Sexy::Gamepad::Update
// (generated/default/pvz_recomp.92.cpp:21080 / 0x82580D88) and T07b 100 Hz repeat.
#pragma once

#include "native/typed.h"

#include <cstddef>
#include <cstdint>

namespace pvz::game {

using pvz::native::CallSite;
using pvz::native::GuestPtr;

#ifdef PVZ_NATIVE_REPLACEMENT_TEST
template <class T>
struct BeValue {
  uint8_t raw[sizeof(T)]{};
  BeValue() = default;
  BeValue(T v) noexcept { *this = v; }
  operator T() const noexcept {
    if constexpr (sizeof(T) == 2) {
      uint16_t u = (uint16_t(raw[0]) << 8) | uint16_t(raw[1]);
      T out{};
      std::memcpy(&out, &u, 2);
      return out;
    } else {
      uint32_t u = (uint32_t(raw[0]) << 24) | (uint32_t(raw[1]) << 16) |
                   (uint32_t(raw[2]) << 8) | uint32_t(raw[3]);
      T out{};
      std::memcpy(&out, &u, 4);
      return out;
    }
  }
  BeValue& operator=(T v) noexcept {
    if constexpr (sizeof(T) == 2) {
      uint16_t u = 0;
      std::memcpy(&u, &v, 2);
      raw[0] = uint8_t(u >> 8);
      raw[1] = uint8_t(u);
    } else {
      uint32_t u = 0;
      std::memcpy(&u, &v, 4);
      raw[0] = uint8_t(u >> 24);
      raw[1] = uint8_t(u >> 16);
      raw[2] = uint8_t(u >> 8);
      raw[3] = uint8_t(u);
    }
    return *this;
  }
};
#else
template <class T>
using BeValue = rex::be<T>;
#endif

struct GamepadListener {
  GuestPtr<void> vtable;

  void ButtonDown(int32_t button, uint32_t user_index, uint32_t flags, CallSite site);
  void ButtonUp(int32_t button, uint32_t user_index, uint32_t flags, CallSite site);
  void AxisMove(int32_t axis, uint32_t user_index, int32_t value, CallSite site);
};

struct XInputStateView {
  BeValue<uint32_t> packet_number;
  BeValue<uint16_t> buttons;
  uint8_t left_trigger;
  uint8_t right_trigger;
  BeValue<int16_t> thumb_lx;
  BeValue<int16_t> thumb_ly;
  BeValue<int16_t> thumb_rx;
  BeValue<int16_t> thumb_ry;
};
static_assert(sizeof(XInputStateView) == 16);

struct XInputVibrationView {
  BeValue<uint16_t> left_motor_speed;
  BeValue<uint16_t> right_motor_speed;
};
static_assert(sizeof(XInputVibrationView) == 4);

struct GamepadState {
  uint8_t connected;                 // +0x0C (offset 0 here)
  uint8_t pad_001[3];                // +0x0D..0x0F
  BeValue<int32_t> axes[6];          // +0x10..0x27 (0:lx, 1:ly, 4:rx, 5:ry)
  uint8_t button_down[20];           // +0x28..0x3B
  BeValue<int32_t> hold_ticks[20];   // +0x3C..0x8B
  BeValue<int32_t> repeat_count[20]; // +0x8C..0xDB
  BeValue<int32_t> repeat_delay[20]; // +0xDC..0x12B

  void Reset() noexcept;
};
static_assert(sizeof(GamepadState) == 288);

struct Gamepad {
  GuestPtr<void> vtable;              // +0x00
  BeValue<uint32_t> user_index;       // +0x04
  GuestPtr<GamepadListener> listener; // +0x08
  GamepadState state;                 // +0x0C..0x12B
  uint8_t pad_12c[0x10];              // +0x12C..0x13B
  BeValue<uint32_t> button_map[16];   // +0x13C..0x17B
  XInputStateView xinput;             // +0x17C..0x18B
  BeValue<float> vibration_left;      // +0x18C
  BeValue<float> vibration_right;     // +0x190
  BeValue<float> vibration_duration;  // +0x194
  BeValue<float> vibration_remaining; // +0x198

  void Update(uint32_t repeat_steps);
};

static_assert(offsetof(Gamepad, user_index) == 0x04);
static_assert(offsetof(Gamepad, listener) == 0x08);
static_assert(offsetof(Gamepad, state) == 0x0C);
static_assert(offsetof(Gamepad, button_map) == 0x13C);
static_assert(offsetof(Gamepad, xinput) == 0x17C);
static_assert(offsetof(Gamepad, vibration_left) == 0x18C);
static_assert(offsetof(Gamepad, vibration_right) == 0x190);
static_assert(offsetof(Gamepad, vibration_duration) == 0x194);
static_assert(offsetof(Gamepad, vibration_remaining) == 0x198);

struct GamepadUpdateSites {
  CallSite xinput_get_state;
  CallSite xinput_set_state;
  CallSite repeat_primary;
  CallSite repeat_dpad;
  CallSite digital_button;
  CallSite left_trigger;
  CallSite right_trigger;
  CallSite left_axis_x;
  CallSite left_axis_y;
  CallSite right_axis_x;
  CallSite right_axis_y;
  std::array<CallSite, 4> dpad_raw_down;
  std::array<CallSite, 4> dpad_raw_up;
  std::array<CallSite, 4> dpad_mapped;
  std::array<CallSite, 4> stick_dir;
  CallSite disconnect_up;
};

namespace detail {
uint32_t QueryXInputState(uint32_t user_index, XInputStateView* out_state, CallSite site);
uint32_t ApplyXInputVibration(uint32_t user_index, XInputVibrationView* vibration, CallSite site);
int32_t GetDigitalStickThreshold();
const GamepadUpdateSites& GetGamepadUpdateSites();
void TraceGamepadRepeatEvent(const Gamepad* pad, uint32_t button, uint32_t flags);
void TraceGamepadRepeatResult(const Gamepad* pad, uint32_t button);
}  // namespace detail

}  // namespace pvz::game
