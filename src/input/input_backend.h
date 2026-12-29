#pragma once

#include <cstdint>
#include <memory>

#include <rex/input/input.h>
#include <rex/system/interfaces/input.h>

#include "input_activity.h"

std::unique_ptr<rex::system::IInputSystem> CreatePvzInputSystem(bool tool_mode);

namespace pvz::input {
rex::X_RESULT GetState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state);
rex::X_RESULT SetVibration(uint32_t user_index, rex::input::X_INPUT_VIBRATION* vibration);
rex::X_RESULT GetCapabilities(uint32_t user_index, uint32_t flags,
                              rex::input::X_INPUT_CAPABILITIES* out_caps);
}  // namespace pvz::input

namespace pvz {
void PublishReplayPad(PadSample sample, uint32_t device = 0);
void ObserveNetPadActivity(uint32_t slot, PadSample sample);
void BeginLocalPlayers(bool mouse_first);
void PrepareAdventurePads();
void SetAdventureMouseJoin(bool available);
bool AdventureMouseJoinAvailable();
void ResetLocalPlayers();
bool LocalPlayersActive();
bool LocalMouseAssigned();
int MouseUserIndex();
// T38 dual-mouse: player 2's mouse slot (-1 when no second mouse joined).
int MouseUserIndex2();
void ObserveLocalMouse();
bool ObserveNetworkMouse(unsigned slot);
// The device a local player (0, 1) uses: none yet, the mouse, or a pad.
enum class PadKind { None, Mouse, Xbox, PlayStation };
PadKind LocalPlayerPad(int user);
}  // namespace pvz
