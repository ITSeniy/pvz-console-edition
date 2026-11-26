#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

#include "input/xinput_seam.h"

namespace {

using rex::X_RESULT;

void Require(bool ok, const char* msg) {
  if (!ok) {
    std::cerr << "FAILED: " << msg << "\n";
    std::abort();
  }
}

X_RESULT MockGetState(uint32_t user_index, rex::input::X_INPUT_STATE* out) {
  if (user_index != 0) return X_ERROR_DEVICE_NOT_CONNECTED;
  *out = {};
  out->packet_number = 42u;
  out->gamepad.buttons = rex::input::X_INPUT_GAMEPAD_A | rex::input::X_INPUT_GAMEPAD_START;
  out->gamepad.left_trigger = 128;
  out->gamepad.thumb_lx = int16_t(-12345);
  return X_ERROR_SUCCESS;
}

uint16_t g_last_left = 0;
uint16_t g_last_right = 0;

X_RESULT MockSetVibration(uint32_t user_index, rex::input::X_INPUT_VIBRATION* vib) {
  if (user_index != 0) return X_ERROR_DEVICE_NOT_CONNECTED;
  g_last_left = vib->left_motor_speed;
  g_last_right = vib->right_motor_speed;
  return X_ERROR_SUCCESS;
}

}  // namespace

int main() {
  using namespace pvz::input::seam;
  ResetAuditStats();
  std::array<uint8_t, 0x1000> mem{};

  // 1. GetState success writes big-endian X_INPUT_STATE.
  const uint32_t r0 = NativeXInputGetState(mem.data(), 0, 0x100, &MockGetState);
  Require(r0 == 0u, "GetState user 0 should succeed");
  const auto* state = reinterpret_cast<const rex::input::X_INPUT_STATE*>(mem.data() + 0x100);
  Require(static_cast<uint32_t>(state->packet_number) == 42u, "packet_number mismatch");
  Require(static_cast<uint16_t>(state->gamepad.buttons) ==
              (rex::input::X_INPUT_GAMEPAD_A | rex::input::X_INPUT_GAMEPAD_START),
          "buttons mismatch");
  Require(state->gamepad.left_trigger == 128, "left_trigger mismatch");
  Require(static_cast<int16_t>(state->gamepad.thumb_lx) == -12345, "thumb_lx mismatch");

  // 2. GetState disconnected & invalid addr.
  Require(NativeXInputGetState(mem.data(), 1, 0x100, &MockGetState) == 1167u,
          "disconnected user should return 1167");
  Require(NativeXInputGetState(mem.data(), 0, 0, &MockGetState) == 87u,
          "null guest addr should return 87");

  // 3. SetState reads big-endian X_INPUT_VIBRATION.
  auto* vib = reinterpret_cast<rex::input::X_INPUT_VIBRATION*>(mem.data() + 0x200);
  vib->left_motor_speed = 0x1234;
  vib->right_motor_speed = 0xABCD;
  Require(NativeXInputSetState(mem.data(), 0, 0x200, &MockSetVibration) == 0u,
          "SetState user 0 should succeed");
  Require(g_last_left == 0x1234 && g_last_right == 0xABCD, "vibration values mismatch");
  Require(NativeXInputSetState(mem.data(), 2, 0x200, &MockSetVibration) == 1167u,
          "SetState disconnected should return 1167");

  // 4. XShowKeyboardUI returns ERROR_CANCELLED (1223).
  Require(NativeXShowKeyboardUI(0) == 1223u, "XShowKeyboardUI should return 1223");

  const auto stats = GetAuditStats();
  Require(stats.native_get_state == 3 && stats.native_set_state == 2 &&
              stats.native_keyboard_ui == 1,
          "native audit counts mismatch");
  Require(stats.xdk_get_state == 0 && stats.xdk_set_state == 0 && stats.xdk_keyboard_ui == 0,
          "xdk audit counts must be 0");

  std::cout << "xinput_seam_test passed\n";
  return 0;
}
