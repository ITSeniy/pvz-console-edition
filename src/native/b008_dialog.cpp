// B008. Complete Xbox 584109FF / 0.0.1.4 translations; T17 evidence manifest.
// T25: method bodies live in src/game/Dialog.cpp; this TU binds Xbox addresses,
// call sites, and signature-generated PPC ABI wrappers.
#include "native/replacement.h"
#include "native/typed.h"
#include "game/Dialog.h"
#include "pvz_pch.h"
#include <array>

#ifndef PVZ_BATCH_SYNTHETIC_TEST
PVZ_NATIVE_BATCH(b008)
REX_EXTERN(sub_82125760);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_821264E0);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82472958);
REX_EXTERN(sub_824729F8);
REX_EXTERN(sub_82472BD8);
REX_EXTERN(sub_82473040);
REX_EXTERN(sub_824730D0);
REX_EXTERN(sub_82473C60);
REX_EXTERN(sub_82473D68);
REX_EXTERN(sub_82473E88);
REX_EXTERN(sub_82473FF8);
REX_EXTERN(sub_82475EB8);
REX_EXTERN(sub_824918B8);
REX_EXTERN(sub_82491928);
REX_EXTERN(sub_824919C8);
REX_EXTERN(sub_82491A90);
REX_EXTERN(sub_824922F0);
REX_EXTERN(sub_824923C8);
REX_EXTERN(sub_824930D0);
REX_EXTERN(sub_82493C50);
REX_EXTERN(sub_82493E10);
REX_EXTERN(sub_8249A0B8);
REX_EXTERN(sub_8249A0C0);
REX_EXTERN(sub_8249A100);
REX_EXTERN(sub_8249B650);
REX_EXTERN(sub_8249B730);
REX_EXTERN(sub_8249DBE0);
REX_EXTERN(sub_8249DD50);
REX_EXTERN(sub_8249E3C0);
REX_EXTERN(sub_824A5F48);
REX_EXTERN(sub_824A8960);
REX_EXTERN(sub_824A92D8);
REX_EXTERN(sub_824DCF20);
REX_EXTERN(sub_824DD5E0);
REX_EXTERN(sub_8254C4A0);
REX_EXTERN(sub_8254C4B8);
REX_EXTERN(sub_82581B18);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825F8F50);
REXCVAR_DECLARE(bool, pvz_native_dialog_824A96D8_inject_error);

namespace pvz::game {

using pvz::native::GuestFn;
using pvz::native::GuestVirtual;
using pvz::native::GuestVirtualHiddenRet;

void DataString::Init(uint32_t mode, uint32_t zero, CallSite site) {
  GuestFn<sub_82125760, 0, void(DataString*, uint32_t, uint32_t)>::CallAt(site.lr, this, mode, zero);
}
void DataString::Destroy(CallSite site) {
  GuestFn<sub_82125760, 0, void(DataString*, uint32_t, uint32_t)>::CallAt(site.lr, this, 1u, 0u);
}
void DataString::Assign(const DataString* src, uint32_t start, uint32_t count, CallSite site) {
  GuestFn<sub_821257D8, 0, void(DataString*, const DataString*, uint32_t, uint32_t)>::CallAt(
      site.lr, this, src, start, count);
}
void DataString::AssignCString(const char* src, CallSite site) {
  GuestFn<sub_821264E0, 0, void(DataString*, const char*)>::CallAt(site.lr, this, src);
}

void NarrowString::Destroy(CallSite site) {
  GuestFn<sub_821269C0, 0, void(NarrowString*, uint32_t, uint32_t)>::CallAt(site.lr, this, 1u, 0u);
}
void WideString::FromNarrow(const NarrowString* src, CallSite site) {
  GuestFn<sub_82581B18, 0, void(WideString*, const NarrowString*)>::CallAt(site.lr, this, src);
}
void WideString::Destroy(CallSite site) {
  GuestFn<sub_82125760, 0, void(WideString*, uint32_t, uint32_t)>::CallAt(site.lr, this, 1u, 0u);
}

void Color::FromRgba(uint32_t argb, uint32_t alpha, CallSite site) {
  GuestFn<sub_824918B8, 0, void(Color*, uint32_t, uint32_t)>::CallAt(site.lr, this, argb, alpha);
}
void Color::FromComponents(uint32_t r, uint32_t g, uint32_t b, uint32_t a, CallSite site) {
  GuestFn<sub_82491928, 0, void(Color*, uint32_t, uint32_t, uint32_t, uint32_t)>::CallAt(
      site.lr, this, r, g, b, a);
}
Color* Color::FromInts(const uint32_t* rgb, CallSite site) {
  return GuestFn<sub_824919C8, 0, Color*(Color*, const uint32_t*)>::CallAt(site.lr, this, rgb);
}
uint32_t Color::Pack(CallSite site) const {
  return GuestFn<sub_82491A90, 0, uint32_t(const Color*)>::CallAt(site.lr, this);
}

void Insets::InitZero(CallSite site) {
  GuestFn<sub_8254C4A0, 0, void(Insets*)>::CallAt(site.lr, this);
}
Insets* Insets::Set(int32_t left, int32_t top, int32_t right, int32_t bottom, CallSite site) {
  return GuestFn<sub_8254C4B8, 0, Insets*(Insets*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, left, top, right, bottom);
}

void Font::Delete(CallSite site) {
  GuestVirtual<0x0, 0, void(uint32_t)>::CallAt(site.lr, this, 1u);
}
uint32_t Font::GetAscent(CallSite site) {
  return GuestVirtual<0x8, 0, uint32_t()>::CallAt(site.lr, this);
}
uint32_t Font::GetAscentPadding(CallSite site) {
  return GuestVirtual<0x4, 0, uint32_t()>::CallAt(site.lr, this);
}
uint32_t Font::GetHeight(CallSite site) {
  return GuestVirtual<0x10, 0, uint32_t()>::CallAt(site.lr, this);
}
uint32_t Font::GetLineSpacingOffset(CallSite site) {
  return GuestVirtual<0x18, 0, uint32_t()>::CallAt(site.lr, this);
}
uint32_t Font::StringWidth(const DataString* str, CallSite site) {
  return GuestVirtual<0x1C, 0, uint32_t(const DataString*)>::CallAt(site.lr, this, str);
}
Font* Font::Duplicate(CallSite site) {
  return GuestVirtual<0x2C, 0, Font*()>::CallAt(site.lr, this);
}
void Font::InitSysFont(App* app, const NarrowString* face, uint32_t size,
                       uint32_t bold, uint32_t italics, uint32_t underline, uint32_t flags,
                       CallSite site) {
  GuestFn<sub_824DD5E0, 0,
          void(Font*, App*, const NarrowString*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>::
      CallAt(site.lr, this, app, face, size, bold, italics, underline, flags);
}

void Graphics::Construct(Image* image, CallSite site) {
  GuestFn<sub_8249DBE0, 0, void(Graphics*, Image*)>::CallAt(site.lr, this, image);
}
void Graphics::Destroy(CallSite site) {
  GuestFn<sub_8249DD50, 0, void(Graphics*)>::CallAt(site.lr, this);
}
void Graphics::SetFont(Font* font, CallSite site) {
  GuestFn<sub_8249A0B8, 0, void(Graphics*, Font*)>::CallAt(site.lr, this, font);
}
void Graphics::SetColor(uint32_t packed_color, CallSite site) {
  GuestFn<sub_8249A0C0, 0, void(Graphics*, uint32_t)>::CallAt(site.lr, this, packed_color);
}
void Graphics::SetColorizeImages(uint32_t enable, CallSite site) {
  GuestFn<sub_8249A100, 0, void(Graphics*, uint32_t)>::CallAt(site.lr, this, enable);
}
void Graphics::DrawRect(int32_t x, int32_t y, int32_t width, int32_t height, CallSite site) {
  GuestFn<sub_8249B730, 0, void(Graphics*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x, y, width, height);
}
void Graphics::FillRect(int32_t x, int32_t y, int32_t width, int32_t height, CallSite site) {
  GuestFn<sub_8249B650, 0, void(Graphics*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x, y, width, height);
}
void Graphics::DrawImageBox(const Rect* rect, Image* image, CallSite site) {
  GuestFn<sub_8249E3C0, 0, void(Graphics*, const Rect*, Image*)>::CallAt(site.lr, this, rect, image);
}

void Widget::ConstructBase(CallSite site) {
  GuestFn<sub_82473E88, 0, void(Widget*)>::CallAt(site.lr, this);
}
void Widget::DestroyBase(CallSite site) {
  GuestFn<sub_82473C60, 0, void(Widget*)>::CallAt(site.lr, this);
}
void Widget::SetColorBase(int32_t index, const Color* color, CallSite site) {
  GuestFn<sub_82473FF8, 0, void(Widget*, int32_t, const Color*)>::CallAt(site.lr, this, index, color);
}
void Widget::SetColors(const void* colors_table, int32_t count, CallSite site) {
  GuestFn<sub_82473D68, 0, void(Widget*, const void*, int32_t)>::CallAt(site.lr, this, colors_table, count);
}
void Widget::RemovedFromManagerBase(WidgetManager* mgr, CallSite site) {
  GuestFn<sub_824923C8, 0, void(Widget*, WidgetManager*)>::CallAt(site.lr, this, mgr);
}
void Widget::AddedToManagerBase(WidgetManager* mgr, CallSite site) {
  GuestFn<sub_824922F0, 0, void(Widget*, WidgetManager*)>::CallAt(site.lr, this, mgr);
}
void Widget::OrderInManagerChangedBase(CallSite site) {
  GuestFn<sub_82472958, 0, void(Widget*)>::CallAt(site.lr, this);
}
void Widget::ResizeBase(int32_t x_pos, int32_t y_pos, int32_t w, int32_t h, CallSite site) {
  GuestFn<sub_824729F8, 0, void(Widget*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x_pos, y_pos, w, h);
}
void Widget::MouseDownBase(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button, CallSite site) {
  GuestFn<sub_82473040, 0, void(Widget*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x_pos, y_pos, clicks, button);
}
void Widget::MouseUpBase(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button, CallSite site) {
  GuestFn<sub_824730D0, 0, void(Widget*, int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x_pos, y_pos, clicks, button);
}
void Widget::GotFocusBase(CallSite site) {
  GuestFn<sub_82472BD8, 0, void(Widget*)>::CallAt(site.lr, this);
}

void Widget::SetColorVirtual(int32_t index, const Color* color, CallSite site) {
  GuestVirtual<0x64, 0, void(int32_t, const Color*)>::CallAt(site.lr, this, index, color);
}
void Widget::ResizeVirtual(int32_t x_pos, int32_t y_pos, int32_t w, int32_t h, CallSite site) {
  GuestVirtual<0x7C, 0, void(int32_t, int32_t, int32_t, int32_t)>::CallAt(
      site.lr, this, x_pos, y_pos, w, h);
}
void Widget::SetDisabled(bool value, CallSite site) {
  GuestVirtual<0x124, 0, void(bool)>::CallAt(site.lr, this, value);
}
void Widget::SetGamepadNav(Widget* up, Widget* down, Widget* left, Widget* right, CallSite site) {
  GuestVirtual<0xB0, 0, void(Widget*, Widget*, Widget*, Widget*)>::CallAt(
      site.lr, this, up, down, left, right);
}
void Widget::SetDialogParent(Dialog* dlg, CallSite site) {
  GuestVirtual<0xB4, 0, void(Dialog*)>::CallAt(site.lr, this, dlg);
}
void Widget::Delete(CallSite site) {
  GuestVirtual<0x0, 0, void(uint32_t)>::CallAt(site.lr, this, 1u);
}

void DialogButton::Construct(Image* image, int32_t id, void* button_listener, CallSite site) {
  GuestFn<sub_824DCF20, 0, void(DialogButton*, Image*, int32_t, void*)>::CallAt(
      site.lr, this, image, id, button_listener);
}

void WidgetManager::RemoveWidget(Widget* widget, CallSite site) {
  GuestFn<sub_824930D0, 0, void(WidgetManager*, Widget*)>::CallAt(site.lr, this, widget);
}
void WidgetManager::AddWidget(Widget* widget, CallSite site) {
  GuestFn<sub_82493E10, 0, void(WidgetManager*, Widget*)>::CallAt(site.lr, this, widget);
}
void WidgetManager::PutInfront(Widget* widget, Widget* target, CallSite site) {
  GuestFn<sub_82493C50, 0, void(WidgetManager*, Widget*, Widget*)>::CallAt(site.lr, this, widget, target);
}
void WidgetManager::SetFocus(Widget* widget, CallSite site) {
  GuestFn<sub_824A5F48, 0, void(WidgetManager*, Widget*)>::CallAt(site.lr, this, widget);
}

void DialogListener::ButtonPress(int32_t dialog_id, int32_t button_id, CallSite site) {
  GuestVirtual<0x0, 0, void(int32_t, int32_t)>::CallAt(site.lr, this, dialog_id, button_id);
}
void DialogListener::ButtonDepress(int32_t dialog_id, int32_t button_id, CallSite site) {
  GuestVirtual<0x4, 0, void(int32_t, int32_t)>::CallAt(site.lr, this, dialog_id, button_id);
}

void ButtonListenerSubobject::ButtonDepress(int32_t button_id, CallSite site) {
  GuestVirtual<0x8, 0, void(int32_t)>::CallAt(site.lr, this, button_id);
}

void App::SetCursor(uint32_t cursor, CallSite site) {
  GuestFn<sub_82475EB8, 0, void(App*, uint32_t)>::CallAt(site.lr, this, cursor);
}
uint8_t App::ProcessMessages(uint32_t wait_for_messages, CallSite site) {
  return GuestVirtual<0x184, 0, uint8_t(uint32_t)>::CallAt(site.lr, this, wait_for_messages);
}
void App::KillDialog(int32_t dialog_id, CallSite site) {
  GuestVirtual<0x140, 0, void(int32_t)>::CallAt(site.lr, this, dialog_id);
}

Color* Dialog::GetColorAt(Color* out_color, int32_t index, const Color* default_color, CallSite site) {
  return GuestVirtualHiddenRet<0x68, 0, Color*(int32_t, const Color*)>::CallAt(
      site.lr, this, out_color, index, default_color);
}
void Dialog::DrawTextLine(Color* color_arg, Graphics* g, uint32_t y_pos, const DataString* str, CallSite site) {
  GuestVirtualHiddenRet<0xFC, 0, void(Graphics*, uint32_t, const DataString*)>::CallAt(
      site.lr, this, color_arg, g, y_pos, str);
}
uint32_t Dialog::DrawWordWrapped(Graphics* g, const Rect* rect, const DataString* str,
                                 uint32_t line_spacing, uint32_t alignment, CallSite site) {
  return GuestVirtual<0x104, 0, uint32_t(Graphics*, const Rect*, const DataString*, uint32_t, uint32_t)>::
      CallAt(site.lr, this, g, rect, str, line_spacing, alignment);
}
uint32_t Dialog::GetWordWrappedHeight(Graphics* g, uint32_t width, const DataString* str,
                                      uint32_t line_spacing, CallSite site) {
  return GuestVirtual<0x108, 0, uint32_t(Graphics*, uint32_t, const DataString*, uint32_t)>::
      CallAt(site.lr, this, g, width, str, line_spacing);
}

namespace detail {
void EnsureDialogFonts(Dialog* dialog, CallSite site) {
  GuestFn<sub_824A92D8, 0, void(Dialog*)>::CallAt(site.lr, dialog);
}
void DestroyDialog(Dialog* dialog, CallSite site) {
  GuestFn<sub_824A8960, 0, void(Dialog*)>::CallAt(site.lr, dialog);
}
App* CurrentApp() {
  return pvz::native::GlobalObject<App>(0x828923E8);
}
void* GuestAlloc(uint32_t size, CallSite site) {
  return GuestFn<sub_825DDB78, 0, void*(uint32_t)>::CallAt(site.lr, size);
}
void GuestFree(void* ptr, CallSite site) {
  GuestFn<sub_825F8F50, 0, void(void*)>::CallAt(site.lr, ptr);
}
bool DrawInjectErrorEnabled() {
  return REXCVAR_GET(pvz_native_dialog_824A96D8_inject_error);
}

const DialogAddresses& Addresses() {
  static const DialogAddresses kAddresses{
      0x820644BC,
      0x82064484,
      0x82060CD8,
      0x82064464,
      {0x820641BC, 0x820641C0, 0x820641C4, 0x820641C8},
      {0x828A33C0, 0x828A3388, 0x828A336C, 0x828A33A4},
      {0x820641D0, 0x820641E4},
      0x827D2E90,
      0x827D2E84,
      0x827D2E48,
  };
  return kAddresses;
}

const DialogSites& Sites() {
  static const DialogSites kSites{
      {0x824A7F44},
      {0x824A7F74},
      {0x824A7FB8},
      {0x824A7FE0},
      {0x824A8024},
      {0x824A8048},
      {0x824A809C},
      {0x824A80B0},
      {0x824A810C},
      {0x824A8120},
      {0x824A8160},
      {0x824A8174},
      {0x824A8188},
      {0x824A81C0},
      {0x824A81D4},
      {0x824A81E8},
      {0x824A8218},
      {0x824A8230},
      {0x824A8248},
      {0x824A8274},
      {0x824A82F0},
      {0x824A8318},
      {0x824A84B8},
      {0x824A84E0},
      {0x824A833C},
      {0x824A8368},
      {0x824A8418},
      {0x824A857C},
      {0x824A857C},
      {0x824A85C0},
      {0x824A85E8},
      {0x824A876C},
      {0x824A878C},
      {0x824A87E0},
      {0x824A8840},
      {0x824A8920},
      {0x824A8940},
      {{0x824A89C4}, {0x824A89E4}, {0x824A8A04}, {0x824A8A24}},
      {0x824A8A34},
      {0x824A8A44},
      {0x824A8A54},
      {0x824A8A5C},
      {0x824A8B64},
      {0x824A8BB4},
      {0x824A8BCC},
      {0x824A8BE4},
      {0x824A8BEC},
      {0x824A8BF4},
      {{0x824A8C08}, {0x824A8C60}, {0x824A8CB4}, {0x824A8D08}},
      {{0x824A8C14}, {0x824A8C6C}, {0x824A8CC0}, {0x824A8D14}},
      {{0x824A8C34}, {0x824A8C88}, {0x824A8CDC}, {0x824A8D30}},
      {{0x824A8C44}, {0x824A8C98}, {0x824A8CEC}, {0x824A8D40}},
      {{0x824A8C54}, {0x824A8CA8}, {0x824A8CFC}, {0x824A8D50}},
      {0x824A8D8C},
      {0x824A8E00},
      {0x824A8E14},
      {0x824A8E3C},
      {0x824A8EB4},
      {0x824A8E58},
      {0x824A8ED0},
      {0x824A8E7C},
      {0x824A8E98},
      {0x824A8EE8},
      {0x824A8F04},
      {0x824A8F28},
      {0x824A8F40},
      {0x824A8F64},
      {0x824A8F88},
      {0x824A8FAC},
      {0x824A8FBC},
      {0x824A8FD4},
      {0x824A8FE8},
      {0x824A9058},
      {{0x824A9314}, {0x824A9394}},
      {{0x824A932C}, {0x824A93AC}},
      {{0x824A9358}, {0x824A93D8}},
      {{0x824A9380}, {0x824A93FC}},
      {0x824A94FC},
      {0x824A953C},
      {0x824A9558},
      {0x824A9588},
      {0x824A9594},
      {0x824A95AC},
      {0x824A95F0},
      {0x824A9600},
      {0x824A9638},
      {0x824A96F0},
      {0x824A9740},
      {0x824A9774},
      {0x824A9750},
      {0x824A975C},
      {0x824A976C},
      {0x824A9790},
      {0x824A97AC},
      {0x824A97B0},
      {0x824A97C0},
      {0x824A97CC},
      {0x824A97EC},
      {0x824A9800},
      {0x824A981C},
      {0x824A9820},
      {0x824A9830},
      {0x824A983C},
      {0x824A985C},
      {0x824A9880},
      {0x824A988C},
      {0x824A98AC},
      {0x824A98CC},
      {0x824A98F8},
      {0x824A9914},
      {0x824A9924},
      {0x824A9944},
      {0x824A9954},
      {0x824A9960},
      {0x824A9984},
      {0x824A9998},
      {0x824A99B4},
      {0x824A99CC},
      {0x824A99F8},
      {0x824A9A08},
      {0x824A9A14},
      {0x824A9A74},
      {0x824A9A9C},
      {0x824A9ACC},
      {0x824A9AE0},
      {0x824A9B08},
      {0x824A9B18},
      {0x824A9B24},
      {0x824A9B48},
      {0x824A9B70},
      {0x824A9B80},
  };
  return kSites;
}
} // namespace detail

} // namespace pvz::game
#endif // PVZ_BATCH_SYNTHETIC_TEST

namespace {
using pvz::native::Range;
using pvz::native::RegisterOutput;
const std::array<RegisterOutput, 0> noOutputs{};
const std::array r3out{RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const auto NoRanges = [](const PPCContext&) { return std::array<Range, 0>{}; };
constexpr uint32_t kButtonListenerOffset = offsetof(pvz::xbox::Dialog, button_listener_vtable);
} // namespace

#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b008, P, dialog_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly, O, \
                               R)
#define SNAP(A, P, METHOD, FRAME, OFFSET)                                                                    \
  namespace {                                                                                                \
  void Wrap_##A(PPCContext& c, uint8_t* b) { pvz::native::WrapMethod<METHOD, FRAME, OFFSET>(c, b); }         \
  }                                                                                                          \
  PVZ_NATIVE_BATCH_REPLACEMENT(b008, P, dialog_##A, sub_##A, Wrap_##A, pvz::native::Safety::SnapshotsOnly,   \
                               noOutputs, NoRanges)
#endif

LEAF(824A87A0, true, pvz::native::WrapMethod<&pvz::game::Dialog::IsModal>, r3out, NoRanges, Modal)
LEAF(824A88C0, true, pvz::native::WrapMethod<&pvz::game::Dialog::MouseDown3>, r3out, NoRanges, Identity)
LEAF(824A88C8, true, pvz::native::WrapMethod<&pvz::game::Dialog::MouseUp2>, r3out, NoRanges, Identity)
LEAF(824A8900, true, pvz::native::WrapMethod<&pvz::game::Dialog::ButtonDownTick>, r3out, NoRanges, Identity)
#ifndef PVZ_BATCH_SYNTHETIC_TEST
SNAP(824A7F28, true, &pvz::game::Dialog::SetColor, 0x70, 0)
SNAP(824A7FE8, false, &pvz::game::Dialog::SetButtonDisabled, 0x70, 0)
SNAP(824A8060, true, &pvz::game::Dialog::SetHeaderFont, 0x70, 0)
SNAP(824A80D0, true, &pvz::game::Dialog::SetLinesFont, 0x70, 0)
SNAP(824A8140, true, &pvz::game::Dialog::AddedToManager, 0x70, 0)
SNAP(824A81A0, true, &pvz::game::Dialog::RemovedFromManager, 0x70, 0)
SNAP(824A8200, false, &pvz::game::Dialog::OrderInManagerChanged, 0x60, 0)
SNAP(824A8260, true, &pvz::game::Dialog::Resize, 0x90, 0)
SNAP(824A8588, false, &pvz::game::Dialog::MouseDown, 0x80, 0)
// 824A85F0 is the existing mouse drag hook; never registered here.
SNAP(824A8730, false, &pvz::game::Dialog::MouseUp, 0x80, 0)
SNAP(824A87A8, true, &pvz::game::Dialog::WaitForResult, 0x70, 0)
SNAP(824A8850, false, &pvz::game::Dialog::ButtonPress, 0, kButtonListenerOffset)
SNAP(824A8888, true, &pvz::game::Dialog::ButtonDepress, 0, kButtonListenerOffset)
SNAP(824A88D0, true, &pvz::game::Dialog::KeyDown, 0, 0)
SNAP(824A8908, true, &pvz::game::Dialog::GotFocus, 0x60, 0)
SNAP(824A8960, true, &pvz::game::Dialog::Destroy, 0x70, 0)
SNAP(824A8B28, true, &pvz::game::Dialog::Construct, 0x210, 0)
SNAP(824A92D8, true, &pvz::game::Dialog::EnsureFonts, 0xE0, 0)
SNAP(824A94E0, true, &pvz::game::Dialog::GetPreferredHeight, 0x120, 0)
SNAP(824A96D8, false, &pvz::game::Dialog::Draw, 0xE0, 0)
SNAP(824A9B50, false, &pvz::game::Dialog::DeletingDestructor, 0x70, 0)
#endif
#undef LEAF
#undef SNAP
