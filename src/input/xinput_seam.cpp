#include "input/xinput_seam.h"
#include "native_log.h"

#include <array>
#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

#ifndef PVZ_XINPUT_SEAM_TEST
#include <rex/hook.h>
#include <rex/memory.h>
#include <rex/ppc/context.h>
#include "input/input_backend.h"
#include "net/net_input_bridge.h"
#endif

REXCVAR_DEFINE_BOOL(pvz_native_input, true, "PvZ",
                    "T35 route XInputGetState/XInputSetState/XShowKeyboardUI through native SDL3 InputSystem");
REXCVAR_DEFINE_STRING(pvz_input_seam_trace, "", "Diagnostics",
                      "T35 deterministic JSONL log of input seam calls");
REXCVAR_DEFINE_BOOL(pvz_input_audit, false, "Diagnostics",
                    "T35 audit summary of native vs XDK input seam calls");

#ifndef PVZ_XINPUT_SEAM_TEST
namespace pvz {
extern std::atomic<uint64_t> replay_step;
}  // namespace pvz

REX_EXTERN(__imp__sub_822CB588);  // XInputGetState
REX_EXTERN(__imp__sub_822CB598);  // XInputSetState
REX_EXTERN(__imp__sub_822CA118);  // XShowKeyboardUI
#endif

namespace {

constexpr uint32_t kErrorSuccess = 0u;
constexpr uint32_t kErrorInvalidParameter = 87u;
constexpr uint32_t kErrorDeviceNotConnected = 1167u;
constexpr uint32_t kErrorCancelled = 1223u;

struct AtomicAudit {
  std::atomic<uint64_t> native_get_state{0};
  std::atomic<uint64_t> xdk_get_state{0};
  std::atomic<uint64_t> native_set_state{0};
  std::atomic<uint64_t> xdk_set_state{0};
  std::atomic<uint64_t> native_keyboard_ui{0};
  std::atomic<uint64_t> xdk_keyboard_ui{0};
};

AtomicAudit g_audit;
std::mutex g_trace_mutex;
std::ofstream g_trace_file;
bool g_trace_opened = false;

// Pad arrivals and losses as the game sees them, through either path.
void NotePad(uint32_t user, uint32_t result) {
  static std::array<std::atomic<uint32_t>, 4> last{
      kErrorDeviceNotConnected, kErrorDeviceNotConnected, kErrorDeviceNotConnected, kErrorDeviceNotConnected};
  if (user >= last.size() || last[user].exchange(result, std::memory_order_relaxed) == result) return;
  if (result == kErrorSuccess) REXLOG_INFO("PvZ layer input: player {} connected", user + 1);
  else if (result == kErrorDeviceNotConnected) REXLOG_INFO("PvZ layer input: player {} disconnected", user + 1);
  else REXLOG_WARN("PvZ layer input: player {} read failed ({})", user + 1, result);
}

void LogAuditOnExit() {
  if (!REXCVAR_GET(pvz_input_audit)) return;
  const auto s = pvz::input::seam::GetAuditStats();
  REXLOG_INFO(
      "PvZ input seam audit: native(get={}, set={}, kbd={}) xdk(get={}, set={}, kbd={})",
      s.native_get_state, s.native_set_state, s.native_keyboard_ui,
      s.xdk_get_state, s.xdk_set_state, s.xdk_keyboard_ui);
}

struct AuditReporter {
  ~AuditReporter() { LogAuditOnExit(); }
} g_audit_reporter;

void WriteTraceLine(const char* op, bool native, uint32_t user, uint32_t result,
                    uint16_t extra1 = 0, uint16_t extra2 = 0) {
  const std::string& path = REXCVAR_GET(pvz_input_seam_trace);
  if (path.empty()) return;
  std::lock_guard lock(g_trace_mutex);
  if (!g_trace_opened) {
    g_trace_file.open(path, std::ios::out | std::ios::trunc);
    g_trace_opened = true;
  }
  if (!g_trace_file.is_open()) return;
  uint64_t step = 0;
#ifndef PVZ_XINPUT_SEAM_TEST
  step = pvz::replay_step.load(std::memory_order_relaxed);
#endif
  g_trace_file << "{\"step\":" << step << ",\"op\":\"" << op
               << "\",\"native\":" << (native ? "true" : "false")
               << ",\"user\":" << user << ",\"result\":" << result
               << ",\"a\":" << extra1 << ",\"b\":" << extra2 << "}\n";
}

}  // namespace

namespace pvz::input::seam {

uint32_t NativeXInputGetState(uint8_t* base, uint32_t user_index, uint32_t state_addr,
                              GetStateFn get_state) {
  g_audit.native_get_state.fetch_add(1, std::memory_order_relaxed);
  if (!base || !state_addr || !get_state) {
    WriteTraceLine("XInputGetState", true, user_index, kErrorInvalidParameter);
    return kErrorInvalidParameter;
  }
  rex::input::X_INPUT_STATE state{};
  using rex::X_RESULT;
  const X_RESULT res = get_state(user_index, &state);
  if (res == X_ERROR_SUCCESS) {
    std::memcpy(base + state_addr, &state, sizeof(state));
    WriteTraceLine("XInputGetState", true, user_index, kErrorSuccess,
                   static_cast<uint16_t>(state.gamepad.buttons),
                   static_cast<uint16_t>(state.packet_number));
    return kErrorSuccess;
  }
  const uint32_t code =
      (res == X_ERROR_DEVICE_NOT_CONNECTED) ? kErrorDeviceNotConnected : uint32_t(res);
  WriteTraceLine("XInputGetState", true, user_index, code);
  return code;
}

uint32_t NativeXInputSetState(uint8_t* base, uint32_t user_index, uint32_t vib_addr,
                              SetVibrationFn set_vibration) {
  g_audit.native_set_state.fetch_add(1, std::memory_order_relaxed);
  if (!base || !vib_addr || !set_vibration) {
    WriteTraceLine("XInputSetState", true, user_index, kErrorInvalidParameter);
    return kErrorInvalidParameter;
  }
  rex::input::X_INPUT_VIBRATION vib{};
  std::memcpy(&vib, base + vib_addr, sizeof(vib));
  using rex::X_RESULT;
  const X_RESULT res = set_vibration(user_index, &vib);
  const uint32_t code = (res == X_ERROR_SUCCESS)
                            ? kErrorSuccess
                            : ((res == X_ERROR_DEVICE_NOT_CONNECTED) ? kErrorDeviceNotConnected
                                                                     : uint32_t(res));
  WriteTraceLine("XInputSetState", true, user_index, code,
                 static_cast<uint16_t>(vib.left_motor_speed),
                 static_cast<uint16_t>(vib.right_motor_speed));
  return code;
}

uint32_t NativeXShowKeyboardUI(uint32_t user_index) {
  g_audit.native_keyboard_ui.fetch_add(1, std::memory_order_relaxed);
  WriteTraceLine("XShowKeyboardUI", true, user_index, kErrorCancelled);
  return kErrorCancelled;
}

AuditStats GetAuditStats() {
  return AuditStats{
      g_audit.native_get_state.load(std::memory_order_relaxed),
      g_audit.xdk_get_state.load(std::memory_order_relaxed),
      g_audit.native_set_state.load(std::memory_order_relaxed),
      g_audit.xdk_set_state.load(std::memory_order_relaxed),
      g_audit.native_keyboard_ui.load(std::memory_order_relaxed),
      g_audit.xdk_keyboard_ui.load(std::memory_order_relaxed),
  };
}

void ResetAuditStats() {
  g_audit.native_get_state.store(0, std::memory_order_relaxed);
  g_audit.xdk_get_state.store(0, std::memory_order_relaxed);
  g_audit.native_set_state.store(0, std::memory_order_relaxed);
  g_audit.xdk_set_state.store(0, std::memory_order_relaxed);
  g_audit.native_keyboard_ui.store(0, std::memory_order_relaxed);
  g_audit.xdk_keyboard_ui.store(0, std::memory_order_relaxed);
}

}  // namespace pvz::input::seam

#ifndef PVZ_XINPUT_SEAM_TEST
namespace {
rex::X_RESULT NetAwareGetState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state) {
  using rex::X_RESULT;
  if (pvz::net::IsSessionActive()) {
    return pvz::net::TryGetNetGamepadState(user_index, out_state)
               ? X_ERROR_SUCCESS
               : X_ERROR_DEVICE_NOT_CONNECTED;
  }
  return pvz::input::GetState(user_index, out_state);
}
}  // namespace

REX_HOOK_RAW(sub_822CB588) {
  const uint32_t user = ctx.r3.u32;
  const uint32_t state_addr = ctx.r4.u32;
  if (pvz::net::IsSessionActive() || REXCVAR_GET(pvz_native_input)) {
    ctx.r3.u64 = pvz::input::seam::NativeXInputGetState(base, user, state_addr,
                                                        &NetAwareGetState);
  } else {
    g_audit.xdk_get_state.fetch_add(1, std::memory_order_relaxed);
    __imp__sub_822CB588(ctx, base);
    WriteTraceLine("XInputGetState", false, user, ctx.r3.u32);
  }
  NotePad(user, ctx.r3.u32);
  static std::atomic<uint64_t> audit_tick{0};
  if (REXCVAR_GET(pvz_input_audit) && (++audit_tick % 500u) == 0u) {
    LogAuditOnExit();
  }
}

REX_HOOK_RAW(sub_822CB598) {
  const uint32_t user = ctx.r3.u32;
  const uint32_t vib_addr = ctx.r4.u32;
  if (REXCVAR_GET(pvz_native_input)) {
    ctx.r3.u64 = pvz::input::seam::NativeXInputSetState(base, user, vib_addr,
                                                        &pvz::input::SetVibration);
    return;
  }
  g_audit.xdk_set_state.fetch_add(1, std::memory_order_relaxed);
  __imp__sub_822CB598(ctx, base);
  WriteTraceLine("XInputSetState", false, user, ctx.r3.u32);
}

REX_HOOK_RAW(sub_822CA118) {
  const uint32_t user = ctx.r3.u32;
  if (REXCVAR_GET(pvz_native_input)) {
    ctx.r3.u64 = pvz::input::seam::NativeXShowKeyboardUI(user);
    return;
  }
  g_audit.xdk_keyboard_ui.fetch_add(1, std::memory_order_relaxed);
  __imp__sub_822CA118(ctx, base);
  WriteTraceLine("XShowKeyboardUI", false, user, ctx.r3.u32);
}
#endif
