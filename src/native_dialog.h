#pragma once
#include "guest_call.h"
#include "guest_memory.h"
#include <algorithm>
#include <string_view>

REX_EXTERN(sub_821258D8); // DataString::assign
REX_EXTERN(sub_821256C0); // DataString destructor
REX_EXTERN(sub_82188F80); // MakeDialogButton
REX_EXTERN(sub_82188E20); // DialogButton::Resize
REX_EXTERN(sub_82187918); // DialogButton destructor
REX_EXTERN(sub_82493E10); // AddWidget
REX_EXTERN(__imp__sub_824A5F48); // WidgetManager::SetFocus
REX_EXTERN(sub_824930D0); // RemoveWidget
REX_EXTERN(sub_821B21D0); // LawnDialog::Resize

namespace pvz::dialog {
using guest::Read;
using guest::Write;
// The guest owns the destination string. Reserve scratch above nested PPC frames.
inline void Assign(PPCContext& ctx, uint8_t* b, uint32_t dest, std::u16string_view text) {
  const auto chars = ctx.r1.u32 - 0x480;
  size_t n = std::min<size_t>(text.size(), 511);
  if (n && text[n - 1] >= 0xD800 && text[n - 1] <= 0xDBFF) --n;
  for (size_t i = 0; i <= n; ++i) {
    const auto c = i == n ? char16_t{} : text[i];
    b[chars + 2*i] = uint8_t(c >> 8);
    b[chars + 2*i + 1] = uint8_t(c);
  }
  GuestCall<0x500>(ctx, b, sub_821258D8, dest, chars, n);
}

inline void Init(PPCContext& ctx, uint8_t* b, uint32_t temp, std::u16string_view text) {
  Write(b, temp + 0x14, 0);
  Write(b, temp + 0x18, 7);
  Write(b, temp + 4, 0);
  Assign(ctx, b, temp, text);
}

inline uint32_t Button(PPCContext& ctx, uint8_t* b, uint32_t d, uint32_t id,
                       std::u16string_view text, int x, int y, int width, int height) {
  const auto temp = ctx.r1.u32 - 0x60;
  Init(ctx, b, temp, text);
  const auto button = GuestCall(ctx, b, sub_82188F80, id, d + 0xD4, d, temp);
  GuestCall(ctx, b, sub_821256C0, temp);
  GuestCall(ctx, b, sub_82188E20, button, x, y, width, height);
  GuestCall(ctx, b, sub_82493E10, d, button);
  return button;
}

inline void Remove(PPCContext& ctx, uint8_t* b, uint32_t d, uint32_t& button) {
  if (!button) return;
  // The mouse bridge may have focused a child directly. Clear it while
  // the button can still receive the guest LostFocus callback.
  const auto manager = Read(b, button + 0x20);
  if (manager && Read(b, manager + 0xA8) == button)
    GuestCall(ctx, b, __imp__sub_824A5F48, manager, 0);
  if (Read(b, button + 0x24) == d) GuestCall(ctx, b, sub_824930D0, d, button);
  GuestCall(ctx, b, sub_82187918, button, 1);
  button = 0;
}
}  // namespace pvz::dialog
