#pragma once

#include <cstdint>
#include <span>

#include <rex/input/input.h>

#include "mouse_input.h"
#include "net/lockstep_session.h"

namespace pvz::net {

// True if --pvz_net_host or --pvz_net_join is configured.
bool IsNetConfigured();

// Fast atomic check: true only while a network lockstep session is active.
// When false (offline default), all hooks have zero overhead.
bool IsSessionActive();

// Starts UDP socket and performs blocking HELLO/WELCOME handshake before module launch.
// Returns true if net is not configured or handshake succeeded.
bool InitAndHandshake();

// Cleanly closes the session (sends PKT_BYE and logs summary statistics).
void Shutdown();

// Agreed deterministic parameters from PKT_WELCOME.
uint32_t SessionSeed();
uint32_t ClockEpoch();

// Called from sub_8247FFC0 hook around each logical update step.
void OnBeforeLogicalTick(uint64_t step, uint8_t* base);
void OnAfterLogicalTick(uint64_t step, uint8_t* base);

// Called from src/input/xinput_seam.cpp when IsSessionActive() is true.
// Returns true and fills out_state for user_index 0/1; false for >=2 or inactive.
bool TryGetNetGamepadState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state);

// Called from src/mouse_bridge.cpp Publish* functions.
// Returns true if the event was intercepted by the net bridge (so mouse_bridge
// should NOT push it directly to the local MouseInputStream).
bool CaptureLocalMouseEvent(const pvz::MouseInputEvent& ev);
bool CaptureLocalMouseBatch(std::span<const pvz::MouseInputEvent> events);

// Current session statistics snapshot.
SessionStats GetSessionStats();

}  // namespace pvz::net
