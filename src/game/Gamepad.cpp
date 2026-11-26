// src/game/Gamepad.cpp — Xbox 584109FF / 0.0.1.4 Sexy::Gamepad::Update.
// Pure C++23 source-shaped implementation over src/native/typed.h.
#include "game/Gamepad.h"

#include <cmath>
#include <cstdint>

namespace pvz::game {

namespace {

constexpr float kRadialDeadzone = 9000.0f;
constexpr float kVibrationStep = 0.01f;
constexpr float kVibrationScale = 65535.0f;
constexpr uint8_t kTriggerThreshold = 30;
constexpr uint32_t kErrorDeviceNotConnected = 1167u;

int32_t TruncFloatToInt32(float v) noexcept {
  if (std::isnan(v)) return static_cast<int32_t>(0x80000000u);
  if (v >= 2147483647.0f) return 2147483647;
  return static_cast<int32_t>(v);
}

uint16_t FloatToMotorSpeed(float v) noexcept {
  if (std::isnan(v)) return 0;
  return static_cast<uint16_t>(static_cast<int64_t>(v));
}

void UpdateDigitalEdge(Gamepad* pad, uint32_t index, bool pressed, CallSite site) {
  auto* listener = pad->listener.get();
  const uint32_t user = pad->user_index;
  if (!pad->state.button_down[index] && pressed) {
    pad->state.button_down[index] = 1;
    pad->state.hold_ticks[index] = 0;
    pad->state.repeat_count[index] = 0;
    if (listener) listener->ButtonDown(static_cast<int32_t>(index), user, 0u, site);
  } else if (pad->state.button_down[index] == 1 && !pressed) {
    pad->state.button_down[index] = 0;
    if (listener) listener->ButtonUp(static_cast<int32_t>(index), user, 0u, site);
  }
}

void UpdateStickAxisPair(Gamepad* pad, int32_t raw_x, int32_t raw_y,
                         int32_t out_slot_x, int32_t out_slot_y,
                         int32_t axis_id_x, int32_t axis_id_y,
                         CallSite site_x, CallSite site_y) {
  pad->state.axes[out_slot_x] = raw_x;
  pad->state.axes[out_slot_y] = raw_y;
  const float fx = static_cast<float>(raw_x);
  const float fy = static_cast<float>(raw_y);
  const float mag = std::sqrt(fx * fx + fy * fy) - kRadialDeadzone;
  if (mag > 0.0f) {
    auto* listener = pad->listener.get();
    if (listener) {
      const uint32_t user = pad->user_index;
      listener->AxisMove(axis_id_x, user, TruncFloatToInt32(fx * mag), site_x);
      listener->AxisMove(axis_id_y, user, TruncFloatToInt32(fy * mag), site_y);
    }
  } else {
    pad->state.axes[out_slot_x] = 0;
    pad->state.axes[out_slot_y] = 0;
  }
}

}  // namespace

void GamepadState::Reset() noexcept {
  connected = 0;
  for (auto& axis : axes) axis = 0;
  for (uint32_t i = 0; i < 20; ++i) {
    button_down[i] = 0;
    hold_ticks[i] = 0;
    repeat_count[i] = 0;
    repeat_delay[i] = 100;
  }
  for (uint32_t i = 0; i < 4; ++i) {
    repeat_delay[i] = 25;
    repeat_delay[16 + i] = 25;
  }
}

void Gamepad::Update(uint32_t repeat_steps) {
  const uint32_t user = user_index;
  if (static_cast<int32_t>(user) == -1) return;

  const auto& sites = detail::GetGamepadUpdateSites();
  const uint32_t poll_res = detail::QueryXInputState(user, &xinput, sites.xinput_get_state);

  if (poll_res == 0u) {
    state.connected = 1;

    const uint32_t ticks = repeat_steps ? repeat_steps : 1u;
    for (uint32_t tick = 0; tick < ticks; ++tick) {
      for (uint32_t i = 0; i < 20; ++i) {
        if (!state.button_down[i] || repeat_steps == 0u) continue;
        const int32_t next_hold = static_cast<int32_t>(state.hold_ticks[i]) + 1;
        state.hold_ticks[i] = next_hold;
        if (next_hold <= static_cast<int32_t>(state.repeat_delay[i])) continue;

        int32_t next_rep = static_cast<int32_t>(state.repeat_count[i]) + 1;
        if (next_rep >= 6) next_rep = 6;
        state.repeat_count[i] = next_rep;
        state.hold_ticks[i] = next_rep;

        auto* l = listener.get();
        if (l) {
          detail::TraceGamepadRepeatEvent(this, i, 1u);
          l->ButtonDown(static_cast<int32_t>(i), user, 1u, sites.repeat_primary);
          detail::TraceGamepadRepeatResult(this, i);
        }
        if (i >= 16u && i <= 19u && l) {
          detail::TraceGamepadRepeatEvent(this, i - 16u, 3u);
          l->ButtonDown(static_cast<int32_t>(i - 16u), user, 3u, sites.repeat_dpad);
          detail::TraceGamepadRepeatResult(this, i);
        }
      }
    }

    const uint16_t raw_buttons = xinput.buttons;
    for (uint32_t i = 4; i <= 15; ++i) {
      if (i == 12 || i == 13) continue;
      const bool pressed = (raw_buttons & static_cast<uint32_t>(button_map[i - 4])) != 0u;
      UpdateDigitalEdge(this, i, pressed, sites.digital_button);
    }

    UpdateDigitalEdge(this, 12, xinput.left_trigger > kTriggerThreshold, sites.left_trigger);
    UpdateDigitalEdge(this, 13, xinput.right_trigger > kTriggerThreshold, sites.right_trigger);

    UpdateStickAxisPair(this, static_cast<int16_t>(xinput.thumb_lx),
                        static_cast<int16_t>(xinput.thumb_ly), 0, 1, 0, 1,
                        sites.left_axis_x, sites.left_axis_y);
    UpdateStickAxisPair(this, static_cast<int16_t>(xinput.thumb_rx),
                        static_cast<int16_t>(xinput.thumb_ry), 4, 5, 4, 5,
                        sites.right_axis_x, sites.right_axis_y);

    for (uint32_t k = 0; k < 4; ++k) {
      const uint32_t btn = 16u + k;
      const bool pressed = (raw_buttons & (1u << k)) != 0u;
      auto* l = listener.get();
      if (!state.button_down[btn] && pressed) {
        state.button_down[btn] = 1;
        state.hold_ticks[btn] = 0;
        state.repeat_count[btn] = 0;
        if (l) {
          l->ButtonDown(static_cast<int32_t>(btn), user, 0u, sites.dpad_raw_down[k]);
          l->ButtonDown(static_cast<int32_t>(k), user, 2u, sites.dpad_mapped[k]);
        }
      } else if (state.button_down[btn] == 1 && !pressed) {
        state.button_down[btn] = 0;
        if (l) {
          l->ButtonUp(static_cast<int32_t>(btn), user, 0u, sites.dpad_raw_up[k]);
          l->ButtonUp(static_cast<int32_t>(k), user, 2u, sites.dpad_mapped[k]);
        }
      }
    }

    const int32_t threshold = detail::GetDigitalStickThreshold();
    const int32_t lx_dead = state.axes[0];
    const int32_t ly_dead = state.axes[1];
    UpdateDigitalEdge(this, 0, ly_dead > threshold, sites.stick_dir[0]);
    UpdateDigitalEdge(this, 1, ly_dead < -threshold, sites.stick_dir[1]);
    UpdateDigitalEdge(this, 2, lx_dead < -threshold, sites.stick_dir[2]);
    UpdateDigitalEdge(this, 3, lx_dead > threshold, sites.stick_dir[3]);
  } else if (poll_res == kErrorDeviceNotConnected) {
    auto* l = listener.get();
    for (uint32_t i = 0; i < 20; ++i) {
      if (state.button_down[i] != 0 && l) {
        l->ButtonUp(static_cast<int32_t>(i), user, 0u, sites.disconnect_up);
      }
    }
    state.Reset();
  }

  float rem = vibration_remaining;
  if (rem > 0.0f) {
    rem -= kVibrationStep;
    if (!(rem > 0.0f)) rem = 0.0f;
    vibration_remaining = rem;
    const float ratio = rem / static_cast<float>(vibration_duration);
    auto* vib = pvz::native::StackLocal<XInputVibrationView>(16);
    vib->left_motor_speed = FloatToMotorSpeed(static_cast<float>(vibration_left) * ratio * kVibrationScale);
    vib->right_motor_speed = FloatToMotorSpeed(static_cast<float>(vibration_right) * ratio * kVibrationScale);
    detail::ApplyXInputVibration(user, vib, sites.xinput_set_state);
  }
}

}  // namespace pvz::game
