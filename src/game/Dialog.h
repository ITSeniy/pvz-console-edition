// Source-shaped Dialog and guest interface declarations for Xbox 584109FF / 0.0.1.4.
// Method names follow PC SexyAppFramework/Dialog.{h,cpp} (MIT) where shared;
// offsets, signatures and behavior follow Xbox bodies (see docs/native-port/reports/T17.md).
#pragma once
#include "native/typed.h"
#include "xbox/Dialog.h"
#include <cstddef>
#include <cstdint>

namespace pvz::game {

using pvz::native::CallSite;
using pvz::native::GuestPtr;

constexpr int32_t DialogButtonY(int32_t y, int32_t height, int32_t content_bottom,
                                int32_t background_bottom, int32_t button_height,
                                int32_t spacing, bool pair) {
  const int32_t bottom = y + height - content_bottom - background_bottom;
  return bottom - button_height - (pair ? button_height + spacing : 0);
}

struct Font;
struct Graphics;
struct Image;
struct WidgetManager;
struct Dialog;
struct DialogButton;
struct DialogListener;
struct App;

struct DataString {
  GuestPtr<void> proxy;
  uint8_t storage[16];
  rex::be<uint32_t> length;
  rex::be<uint32_t> capacity;

  void Init(uint32_t mode, uint32_t zero, CallSite site);
  void Destroy(CallSite site);
  void Assign(const DataString* src, uint32_t start, uint32_t count, CallSite site);
  void AssignCString(const char* src, CallSite site);
};
static_assert(sizeof(DataString) == sizeof(pvz::xbox::DataString));

struct NarrowString {
  uint8_t storage[0x20];
  void Destroy(CallSite site);
};

struct WideString {
  uint8_t storage[0x20];
  void FromNarrow(const NarrowString* src, CallSite site);
  void Destroy(CallSite site);
};

struct Color {
  rex::be<uint32_t> rgba[4];

  void FromRgba(uint32_t argb, uint32_t alpha, CallSite site);
  void FromComponents(uint32_t r, uint32_t g, uint32_t b, uint32_t a, CallSite site);
  Color* FromInts(const uint32_t* rgb, CallSite site);
  uint32_t Pack(CallSite site) const;
};
static_assert(sizeof(Color) == 16);

struct Rect {
  rex::be<int32_t> x;
  rex::be<int32_t> y;
  rex::be<int32_t> width;
  rex::be<int32_t> height;
};
static_assert(sizeof(Rect) == 16);

struct Insets {
  rex::be<uint32_t> values[4];
  void InitZero(CallSite site);
  Insets* Set(int32_t left, int32_t top, int32_t right, int32_t bottom, CallSite site);
};

struct Image {
  uint8_t pad_000[0x28];
  rex::be<uint32_t> height;
};
static_assert(offsetof(Image, height) == 0x28);

struct Font {
  GuestPtr<void> vtable;

  void Delete(CallSite site);
  uint32_t GetAscent(CallSite site);
  uint32_t GetAscentPadding(CallSite site);
  uint32_t GetHeight(CallSite site);
  uint32_t GetLineSpacingOffset(CallSite site);
  uint32_t StringWidth(const DataString* str, CallSite site);
  Font* Duplicate(CallSite site);
  void InitSysFont(App* app, const NarrowString* face, uint32_t size,
                   uint32_t bold, uint32_t italics, uint32_t underline, uint32_t flags,
                   CallSite site);
};

struct Graphics {
  uint8_t opaque[0x80];

  void Construct(Image* image, CallSite site);
  void Destroy(CallSite site);
  void SetFont(Font* font, CallSite site);
  void SetColor(uint32_t packed_color, CallSite site);
  void SetColorizeImages(uint32_t enable, CallSite site);
  void DrawRect(int32_t x, int32_t y, int32_t width, int32_t height, CallSite site);
  void FillRect(int32_t x, int32_t y, int32_t width, int32_t height, CallSite site);
  void DrawImageBox(const Rect* rect, Image* image, CallSite site);
};

struct Widget {
  GuestPtr<void> vtable;
  uint8_t pad_004[0x14];
  GuestPtr<void> children_head;
  uint8_t pad_01C[0x4];
  GuestPtr<WidgetManager> manager;
  GuestPtr<Widget> parent;
  uint8_t flag_28;
  uint8_t pad_029[0xB];
  rex::be<int32_t> update_count;
  rex::be<int32_t> last_update_count;
  uint8_t pad_03C[0x4];
  rex::be<int32_t> x;
  rex::be<int32_t> y;
  rex::be<int32_t> width;
  rex::be<int32_t> height;
  uint8_t dirty;
  uint8_t flag_51;
  uint8_t pad_052[0x2];
  rex::be<int32_t> rect_54[2];
  rex::be<uint32_t> field_5c;
  uint8_t pad_060[8];
  GuestPtr<void> listener_vtable;
  rex::be<int32_t> id;
  uint8_t visible;
  uint8_t flag_71;
  uint8_t disabled;
  uint8_t flag_73;
  uint8_t is_down;
  uint8_t is_over;
  uint8_t flag_76;
  uint8_t pad_077;
  uint8_t colors_header[0xC];
  GuestPtr<Color> colors_begin;
  GuestPtr<Color> colors_end;
  uint8_t pad_08C[4];
  rex::be<int32_t> mouse_insets[4];
  uint8_t flag_a0;
  uint8_t wants_focus;
  uint8_t gamepad_focus;
  uint8_t pad_0A3[0x1];
  rex::be<uint32_t> field_a4;
  GuestPtr<void> field_a8;
  GuestPtr<void> field_ac;
  GuestPtr<void> field_b0;
  GuestPtr<void> navigation_1;
  GuestPtr<void> field_b8;
  GuestPtr<void> field_bc;
  rex::be<int32_t> user_index;
  GuestPtr<void> animation;
  GuestPtr<void> animation_queue[3];

  void ConstructBase(CallSite site);
  void DestroyBase(CallSite site);
  void SetColorBase(int32_t index, const Color* color, CallSite site);
  void SetColors(const void* colors_table, int32_t count, CallSite site);
  void AddedToManagerBase(WidgetManager* mgr, CallSite site);
  void RemovedFromManagerBase(WidgetManager* mgr, CallSite site);
  void OrderInManagerChangedBase(CallSite site);
  void ResizeBase(int32_t x_pos, int32_t y_pos, int32_t w, int32_t h, CallSite site);
  void MouseDownBase(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button, CallSite site);
  void MouseUpBase(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button, CallSite site);
  void GotFocusBase(CallSite site);

  void SetColorVirtual(int32_t index, const Color* color, CallSite site);
  void ResizeVirtual(int32_t x_pos, int32_t y_pos, int32_t w, int32_t h, CallSite site);
  void SetDisabled(bool value, CallSite site);
  void SetGamepadNav(Widget* up, Widget* down, Widget* left, Widget* right, CallSite site);
  void SetDialogParent(Dialog* dlg, CallSite site);
  void Delete(CallSite site);
};
static_assert(sizeof(Widget) == sizeof(pvz::xbox::Widget));
static_assert(offsetof(Widget, field_5c) == offsetof(pvz::xbox::DialogWidgetFlags, field_5c));

struct DialogButton {
  Widget widget;
  DataString label;
  uint8_t unknown_f0[4];
  GuestPtr<Font> font;

  void Construct(Image* image, int32_t id, void* button_listener, CallSite site);
};
static_assert(offsetof(DialogButton, label) == offsetof(pvz::xbox::DialogButtonMetrics, label));
static_assert(offsetof(DialogButton, font) == offsetof(pvz::xbox::DialogButtonMetrics, font));

struct WidgetManager {
  uint8_t pad_000[0x70];
  GuestPtr<App> app;

  void AddWidget(Widget* widget, CallSite site);
  void RemoveWidget(Widget* widget, CallSite site);
  void PutInfront(Widget* widget, Widget* target, CallSite site);
  void SetFocus(Widget* widget, CallSite site);
};
static_assert(offsetof(WidgetManager, app) == offsetof(pvz::xbox::WidgetManagerInput, app));

struct DialogListener {
  GuestPtr<void> vtable;
  void ButtonPress(int32_t dialog_id, int32_t button_id, CallSite site);
  void ButtonDepress(int32_t dialog_id, int32_t button_id, CallSite site);
};

struct ButtonListenerSubobject {
  GuestPtr<void> vtable;
  void ButtonDepress(int32_t button_id, CallSite site);
};

struct App {
  uint8_t unknown_000[0x800];
  uint8_t field_800;

  void SetCursor(uint32_t cursor, CallSite site);
  uint8_t ProcessMessages(uint32_t wait_for_messages, CallSite site);
  void KillDialog(int32_t dialog_id, CallSite site);
};
static_assert(offsetof(App, field_800) == offsetof(pvz::xbox::DialogAppState, field_800));

struct Dialog {
  Widget widget;
  GuestPtr<void> button_listener_vtable;
  rex::be<uint32_t> field_d8;
  GuestPtr<DialogListener> listener;
  GuestPtr<Image> background;
  GuestPtr<DialogButton> yes_button;
  GuestPtr<DialogButton> no_button;
  GuestPtr<void> field_ec;
  DataString header;
  DataString footer;
  DataString body;
  rex::be<int32_t> button_mode;
  GuestPtr<Font> header_font;
  GuestPtr<Font> body_font;
  rex::be<uint32_t> field_150;
  rex::be<uint32_t> field_154;
  rex::be<uint32_t> button_height;
  Insets background_insets;
  Insets content_insets;
  rex::be<uint32_t> header_spacing;
  uint8_t dragging;
  uint8_t unknown_181[3];
  rex::be<uint32_t> drag_x;
  rex::be<uint32_t> drag_y;
  uint8_t modal;
  uint8_t unknown_18d[3];
  rex::be<uint32_t> result;
  rex::be<uint32_t> field_194;
  rex::be<uint32_t> button_spacing;
  rex::be<uint32_t> alpha;
  uint8_t waiting;

  // Virtual helpers on Dialog itself
  Color* GetColorAt(Color* out_color, int32_t index, const Color* default_color, CallSite site);
  void DrawTextLine(Color* color_arg, Graphics* g, uint32_t y_pos, const DataString* str, CallSite site);
  uint32_t DrawWordWrapped(Graphics* g, const Rect* rect, const DataString* str,
                           uint32_t line_spacing, uint32_t alignment, CallSite site);
  uint32_t GetWordWrappedHeight(Graphics* g, uint32_t width, const DataString* str,
                                uint32_t line_spacing, CallSite site);

  // All 25 B008 methods
  uint8_t IsModal();
  void MouseDown3(int32_t x, int32_t y, int32_t clicks);
  void MouseUp2(int32_t x, int32_t y);
  void ButtonDownTick(int32_t id);

  void SetColor(int32_t index, const Color* color);
  void SetButtonDisabled(bool disabled);
  void SetHeaderFont(Font* font);
  void SetLinesFont(Font* font);
  void RemovedFromManager(WidgetManager* manager);
  void AddedToManager(WidgetManager* manager);
  void OrderInManagerChanged();
  void Resize(int32_t x, int32_t y, int32_t width, int32_t height);
  void MouseDown(int32_t x, int32_t y, int32_t clicks, int32_t button);
  void MouseUp(int32_t x, int32_t y, int32_t clicks, int32_t button);
  uint32_t WaitForResult(bool auto_kill);
  void ButtonPress(int32_t id);
  void ButtonDepress(int32_t id);
  void KeyDown(int32_t key, uint32_t arg2, uint32_t flags);
  void GotFocus();
  void Destroy();
  Dialog* Construct(Image* background_img, Image* button_img, int32_t id, uint8_t is_modal,
                    const DataString* header_str, const DataString* body_str,
                    const DataString* footer_str, int32_t mode);
  void EnsureFonts();
  uint32_t GetPreferredHeight(int32_t width);
  void Draw(Graphics* g);
  Dialog* DeletingDestructor(uint32_t flags);
};

static_assert(std::is_standard_layout_v<Dialog>);
static_assert(sizeof(Dialog) == sizeof(pvz::xbox::Dialog));
static_assert(offsetof(Dialog, button_listener_vtable) == offsetof(pvz::xbox::Dialog, button_listener_vtable));
static_assert(offsetof(Dialog, listener) == offsetof(pvz::xbox::Dialog, listener));
static_assert(offsetof(Dialog, yes_button) == offsetof(pvz::xbox::Dialog, yes_button));
static_assert(offsetof(Dialog, no_button) == offsetof(pvz::xbox::Dialog, no_button));
static_assert(offsetof(Dialog, header) == offsetof(pvz::xbox::Dialog, header));
static_assert(offsetof(Dialog, footer) == offsetof(pvz::xbox::Dialog, footer));
static_assert(offsetof(Dialog, body) == offsetof(pvz::xbox::Dialog, body));
static_assert(offsetof(Dialog, button_mode) == offsetof(pvz::xbox::Dialog, button_mode));
static_assert(offsetof(Dialog, header_font) == offsetof(pvz::xbox::Dialog, header_font));
static_assert(offsetof(Dialog, body_font) == offsetof(pvz::xbox::Dialog, body_font));
static_assert(offsetof(Dialog, button_height) == offsetof(pvz::xbox::Dialog, button_height));
static_assert(offsetof(Dialog, background_insets) == offsetof(pvz::xbox::Dialog, background_insets));
static_assert(offsetof(Dialog, content_insets) == offsetof(pvz::xbox::Dialog, content_insets));
static_assert(offsetof(Dialog, dragging) == offsetof(pvz::xbox::Dialog, dragging));
static_assert(offsetof(Dialog, modal) == offsetof(pvz::xbox::Dialog, modal));
static_assert(offsetof(Dialog, result) == offsetof(pvz::xbox::Dialog, result));
static_assert(offsetof(Dialog, waiting) == offsetof(pvz::xbox::Dialog, waiting));

// Guest runtime & address bindings provided by b008_dialog.cpp.
namespace detail {
App* CurrentApp();
void EnsureDialogFonts(Dialog* dialog, CallSite site);
void DestroyDialog(Dialog* dialog, CallSite site);
void* GuestAlloc(uint32_t size, CallSite site);
void GuestFree(void* ptr, CallSite site);
bool DrawInjectErrorEnabled();

struct DialogAddresses {
  uint32_t widget_vtable;
  uint32_t listener_vtable;
  uint32_t button_listener_init_vtable;
  uint32_t button_listener_vtable;
  uint32_t keys[4];
  uint32_t globals[4];
  uint32_t font_names[2];
  uint32_t color_bg;
  uint32_t color_outline;
  uint32_t default_colors;
};
const DialogAddresses& Addresses();

struct DialogSites {
  CallSite set_color_base;
  CallSite set_color_yes_1;
  CallSite set_color_yes_2;
  CallSite set_color_no;
  CallSite set_disabled_yes;
  CallSite set_disabled_no;
  CallSite set_header_font_del;
  CallSite set_header_font_dup;
  CallSite set_body_font_del;
  CallSite set_body_font_dup;
  CallSite added_base;
  CallSite added_yes;
  CallSite added_no;
  CallSite removed_base;
  CallSite removed_yes;
  CallSite removed_no;
  CallSite order_base;
  CallSite order_yes;
  CallSite order_no;
  CallSite resize_base;
  CallSite resize_width_yes_1;
  CallSite resize_width_yes_2;
  CallSite resize_width_single_1;
  CallSite resize_width_single_2;
  CallSite resize_width_no_1;
  CallSite resize_width_no_2;
  CallSite resize_yes_pair;
  CallSite resize_yes_single;
  CallSite resize_no;
  CallSite mouse_down_cursor;
  CallSite mouse_down_base;
  CallSite mouse_up_cursor;
  CallSite mouse_up_base;
  CallSite wait_process;
  CallSite wait_kill;
  CallSite got_focus_base;
  CallSite got_focus_set;
  CallSite dtor_del[4];
  CallSite dtor_str_body;
  CallSite dtor_str_footer;
  CallSite dtor_str_header;
  CallSite dtor_base;
  CallSite ctor_base;
  CallSite ctor_str_header_init;
  CallSite ctor_str_footer_init;
  CallSite ctor_str_body_init;
  CallSite ctor_insets_bg;
  CallSite ctor_insets_content;
  CallSite ctor_narrow_init[4];
  CallSite ctor_wide_conv[4];
  CallSite ctor_global_assign[4];
  CallSite ctor_wide_dtor[4];
  CallSite ctor_narrow_dtor[4];
  CallSite ctor_insets_set;
  CallSite ctor_assign_header;
  CallSite ctor_assign_footer;
  CallSite ctor_alloc_yes_footer;
  CallSite ctor_alloc_yes_pair;
  CallSite ctor_btn_yes_footer;
  CallSite ctor_btn_yes_pair;
  CallSite ctor_yes_label_footer;
  CallSite ctor_yes_parent_footer;
  CallSite ctor_alloc_no;
  CallSite ctor_btn_no;
  CallSite ctor_yes_parent_pair;
  CallSite ctor_no_parent_pair;
  CallSite ctor_nav_yes;
  CallSite ctor_nav_no;
  CallSite ctor_yes_label_yesno;
  CallSite ctor_yes_label_ok;
  CallSite ctor_no_label;
  CallSite ctor_assign_body;
  CallSite ctor_set_colors;
  CallSite ensure_alloc[2];
  CallSite ensure_narrow[2];
  CallSite ensure_sysfont[2];
  CallSite ensure_narrow_dtor[2];
  CallSite pref_ensure;
  CallSite pref_hdr_ascent;
  CallSite pref_hdr_height;
  CallSite pref_gfx_ctor;
  CallSite pref_gfx_font;
  CallSite pref_body_spacing;
  CallSite pref_wrap_height;
  CallSite pref_gfx_dtor;
  CallSite pref_ftr_spacing;
  CallSite draw_ensure;
  CallSite draw_colorize_bg;
  CallSite draw_colorize_nobg;
  CallSite draw_bg_rgba;
  CallSite draw_bg_set_color;
  CallSite draw_bg_box;
  CallSite draw_nobg_ints_1;
  CallSite draw_nobg_getcolor_1;
  CallSite draw_nobg_pack_1;
  CallSite draw_nobg_rgba_1;
  CallSite draw_nobg_set_1;
  CallSite draw_nobg_rect;
  CallSite draw_nobg_ints_2;
  CallSite draw_nobg_getcolor_2;
  CallSite draw_nobg_pack_2;
  CallSite draw_nobg_rgba_2;
  CallSite draw_nobg_set_2;
  CallSite draw_nobg_fill_1;
  CallSite draw_nobg_rgba_3;
  CallSite draw_nobg_set_3;
  CallSite draw_nobg_fill_2;
  CallSite draw_nobg_fill_3;
  CallSite draw_hdr_ascent;
  CallSite draw_hdr_pad;
  CallSite draw_hdr_font;
  CallSite draw_hdr_pack;
  CallSite draw_hdr_rgba;
  CallSite draw_hdr_set;
  CallSite draw_hdr_text;
  CallSite draw_hdr_pad_2;
  CallSite draw_hdr_height;
  CallSite draw_body_font;
  CallSite draw_body_pack;
  CallSite draw_body_rgba;
  CallSite draw_body_set;
  CallSite draw_body_spacing;
  CallSite draw_body_draw;
  CallSite draw_ftr_spacing;
  CallSite draw_ftr_font;
  CallSite draw_ftr_pack;
  CallSite draw_ftr_rgba;
  CallSite draw_ftr_set;
  CallSite draw_ftr_text;
  CallSite del_dtor_destroy;
  CallSite del_dtor_free;
};
const DialogSites& Sites();
} // namespace detail

} // namespace pvz::game
