#pragma once
#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <cstdint>
#include <rex/ppc/context.h>

namespace pvz {
enum class HostMenu { Quit, Unlock };
void SetHostMenuCallback(std::function<void(HostMenu)> callback);
void RequestHostMenu(HostMenu menu);
// Outcome of HostMenu::Unlock; the next WidgetManager update applies it.
struct UnlockResult { bool full = false; std::string message; bool write_failed = false; };
void PostUnlockResult(UnlockResult result);
uint32_t NativeDialog(PPCContext& ctx, uint8_t* base, uint32_t app, uint32_t id,
                      std::array<std::u16string, 4> text, uint32_t mode);
void ActivateCheat(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t app, size_t index);
void UpdatePcMenus(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t settings_root);
// Reopens More Ways to Play or Extras when the main menu returns from a
// screen started there. Runs every WidgetManager update, for any input.
void RestoreMenuPanel(PPCContext& ctx, uint8_t* base, uint32_t manager);
}
