#pragma once
#include <rex/ppc/context.h>
#include <cstdint>

namespace pvz::net {
#ifdef _WIN32
void SetLobbyWindow(void* window);
#endif
bool ShowLobby(PPCContext& ctx, uint8_t* b, uint32_t app, uint32_t manager);
void UpdateLobby(PPCContext& ctx, uint8_t* b, uint32_t manager);
void LobbyRemoved(PPCContext& ctx, uint8_t* b, uint32_t dialog);
bool IsLobbyStatus(uint32_t widget);
// Pointer events return focus to the mouse. A stale pointer snapshot must
// not override a more recent keyboard or controller selection.
void LobbyPointer();
uint32_t LobbySelection(uint32_t manager);
bool LobbyPad(uint32_t button, uint32_t player);
bool LobbyRelease(uint8_t* b, uint32_t button, uint32_t action);
}  // namespace pvz::net
