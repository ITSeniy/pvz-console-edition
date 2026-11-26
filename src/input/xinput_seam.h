#pragma once

#include <cstdint>
#include <rex/input/input.h>
#include <rex/system/xtypes.h>

namespace pvz::input::seam {

struct AuditStats {
  uint64_t native_get_state = 0;
  uint64_t xdk_get_state = 0;
  uint64_t native_set_state = 0;
  uint64_t xdk_set_state = 0;
  uint64_t native_keyboard_ui = 0;
  uint64_t xdk_keyboard_ui = 0;
};

using GetStateFn = rex::X_RESULT (*)(uint32_t user_index, rex::input::X_INPUT_STATE* out_state);
using SetVibrationFn = rex::X_RESULT (*)(uint32_t user_index, rex::input::X_INPUT_VIBRATION* vib);

uint32_t NativeXInputGetState(uint8_t* base, uint32_t user_index, uint32_t state_addr,
                              GetStateFn get_state);
uint32_t NativeXInputSetState(uint8_t* base, uint32_t user_index, uint32_t vib_addr,
                              SetVibrationFn set_vibration);
uint32_t NativeXShowKeyboardUI(uint32_t user_index);

AuditStats GetAuditStats();
void ResetAuditStats();

}  // namespace pvz::input::seam
