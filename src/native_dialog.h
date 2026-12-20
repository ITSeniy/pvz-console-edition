#pragma once
#include "guest_call.h"
#include "guest_memory.h"
#include "widget_tree.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <array>
#include <utility>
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
  if (!button) return 0;
  GuestCall(ctx, b, sub_82188E20, button, x, y, width, height);
  GuestCall(ctx, b, sub_82493E10, d, button);
  return button;
}

inline void Detach(PPCContext& ctx, uint8_t* b, uint32_t d, uint32_t button) {
  if (!button) return;
  // The mouse bridge may have focused a child directly. Clear it while
  // the button can still receive the guest LostFocus callback.
  const auto manager = Read(b, button + 0x20);
  if (manager && Read(b, manager + 0xA8) == button)
    GuestCall(ctx, b, __imp__sub_824A5F48, manager, 0);
  if (Read(b, button + 0x24) == d) GuestCall(ctx, b, sub_824930D0, d, button);
}

inline void Remove(PPCContext& ctx, uint8_t* b, uint32_t d, uint32_t& slot) {
  // LostFocus and RemovedFromManager can call back into the owner.
  const auto button = std::exchange(slot, 0u);
  if (!button) return;
  Detach(ctx, b, d, button);
  GuestCall(ctx, b, sub_82187918, button, 1);
}

// Sample the actual guest tree around a blocking modal call. No guest
// pointers are dereferenced after removal, even when the allocator reuses IDs.
class TraceModal {
  uint8_t* base_;
  uint32_t manager_;
  const char* name_;
  unsigned before_ = 0;
  unsigned Count(uint32_t focus, bool& found) const {
    unsigned count = 0;
    guest::VisitWidgets(base_, manager_, [&](uint32_t w) {
      ++count;
      if (w == focus) found = true;
      return true;
    });
    return count;
  }
 public:
  TraceModal(uint8_t* b, uint32_t manager, const char* name)
      : base_(b), manager_(manager), name_(name) {
    if (!rex::cvar::Query<bool>("pvz_input_trace")) manager_ = 0;
    bool ignored = false;
    if (manager_) before_ = Count(0, ignored);
  }
  ~TraceModal() {
    if (!manager_) return;
    const auto focus = Read(base_, manager_ + 0xA8);
    bool live = !focus;
    const auto after = Count(focus, live);
    REXLOG_INFO("PvZ UI return {} widgets {} -> {} focus {:08X} valid {}", name_, before_, after, focus, live);
  }
};

template <size_t N>
void TraceRows(uint8_t* b, uint32_t d, const char* name, const std::array<uint32_t, N>& rows) {
  if (!rex::cvar::Query<bool>("pvz_input_trace")) return;
  std::array<unsigned, N> matches{};
  int budget = 128;
  guest::VisitChildren(b, d, budget, [&](uint32_t w) {
    for (size_t i = 0; i < N; ++i)
      if (w == rows[i] && Read(b, w + 0x24) == d && Read(b, w + 0x20) == Read(b, d + 0x20)) ++matches[i];
    return true;
  });
  const bool unique = std::all_of(matches.begin(), matches.end(), [](unsigned n) { return n == 1; }) &&
      std::all_of(rows.begin(), rows.end(), [&](uint32_t w) { return std::count(rows.begin(), rows.end(), w) == 1; });
  REXLOG_INFO("PvZ UI rows {} count {} unique {}", name, N, unique);
}
}  // namespace pvz::dialog
