// src/game/Dialog.cpp — Xbox 584109FF / 0.0.1.4 Dialog methods.
// Method names and structure follow PC SexyAppFramework/Dialog.cpp (MIT) where shared;
// offsets, call sites and behavior are strictly Xbox (verified in T17 / b008_dialog.cpp).
#include "game/Dialog.h"

namespace pvz::game {

uint8_t Dialog::IsModal() {
  return modal;
}

void Dialog::MouseDown3(int32_t, int32_t, int32_t) {}

void Dialog::MouseUp2(int32_t, int32_t) {}

void Dialog::ButtonDownTick(int32_t) {}

#ifndef PVZ_BATCH_SYNTHETIC_TEST

namespace {
uint32_t MeasureButtonLabel(Dialog* self, bool use_no_font, CallSite site) {
  auto* yes = self->yes_button.get();
  auto* button = use_no_font ? self->no_button.get() : yes;
  // Xbox deliberately measures the yes-label through the no-button's font too.
  return button->font.get()->StringWidth(&yes->label, site) + 40;
}
} // namespace

// Xbox body 824A7F28; PC schema: Dialog::SetColor
void Dialog::SetColor(int32_t index, const Color* color) {
  const auto& sites = detail::Sites();
  widget.SetColorBase(index, color, sites.set_color_base);
  if (index != 3 && index != 4) return;
  if (auto* yes = yes_button.get()) {
    yes->widget.SetColorVirtual(index - 3, color,
                                index == 3 ? sites.set_color_yes_1 : sites.set_color_yes_2);
  }
  if (auto* no = no_button.get()) {
    no->widget.SetColorVirtual(index - 3, color, sites.set_color_no);
  }
}

// Xbox body 824A7FE8; Xbox-specific Dialog::SetButtonDisabled
void Dialog::SetButtonDisabled(bool disabled) {
  const auto& sites = detail::Sites();
  if (auto* yes = yes_button.get()) yes->widget.SetDisabled(disabled, sites.set_disabled_yes);
  if (auto* no = no_button.get()) no->widget.SetDisabled(disabled, sites.set_disabled_no);
}

// Xbox body 824A8060; PC schema: Dialog::SetHeaderFont
void Dialog::SetHeaderFont(Font* font) {
  const auto& sites = detail::Sites();
  if (auto* old = header_font.get()) old->Delete(sites.set_header_font_del);
  header_font = font->Duplicate(sites.set_header_font_dup);
}

// Xbox body 824A80D0; PC schema: Dialog::SetLinesFont
void Dialog::SetLinesFont(Font* font) {
  const auto& sites = detail::Sites();
  if (auto* old = body_font.get()) old->Delete(sites.set_body_font_del);
  body_font = font->Duplicate(sites.set_body_font_dup);
}

// Xbox body 824A8140; PC schema: Dialog::RemovedFromManager
void Dialog::RemovedFromManager(WidgetManager* mgr) {
  const auto& sites = detail::Sites();
  widget.RemovedFromManagerBase(mgr, sites.removed_base);
  if (auto* yes = yes_button.get()) mgr->RemoveWidget(&yes->widget, sites.removed_yes);
  if (auto* no = no_button.get()) mgr->RemoveWidget(&no->widget, sites.removed_no);
}

// Xbox body 824A81A0; PC schema: Dialog::AddedToManager
void Dialog::AddedToManager(WidgetManager* mgr) {
  const auto& sites = detail::Sites();
  widget.AddedToManagerBase(mgr, sites.added_base);
  if (auto* yes = yes_button.get()) mgr->AddWidget(&yes->widget, sites.added_yes);
  if (auto* no = no_button.get()) mgr->AddWidget(&no->widget, sites.added_no);
}

// Xbox body 824A8200; PC schema: Dialog::OrderInManagerChanged
void Dialog::OrderInManagerChanged() {
  const auto& sites = detail::Sites();
  widget.OrderInManagerChangedBase(sites.order_base);
  auto* mgr = widget.manager.get();
  if (auto* yes = yes_button.get()) mgr->PutInfront(&yes->widget, &widget, sites.order_yes);
  if (auto* no = no_button.get()) mgr->PutInfront(&no->widget, &widget, sites.order_no);
}

// Xbox body 824A8260; PC schema: Dialog::Resize
void Dialog::Resize(int32_t x_pos, int32_t y_pos, int32_t w, int32_t h) {
  const auto& sites = detail::Sites();
  widget.ResizeBase(x_pos, y_pos, w, h, sites.resize_base);
  auto* yes = yes_button.get();
  if (!yes) return;

  int32_t btn_width = int32_t(widget.width) - 2 * int32_t(button_spacing) - int32_t(field_194) -
                      int32_t(content_insets.values[2]) - int32_t(content_insets.values[0]) -
                      int32_t(background_insets.values[2]) - int32_t(background_insets.values[0]);
  if (btn_width >= 200) btn_width = 200;

  const bool pair = no_button.get() != nullptr;
  if (btn_width <= int32_t(MeasureButtonLabel(this, false,
          pair ? sites.resize_width_yes_1 : sites.resize_width_single_1))) {
    btn_width = int32_t(MeasureButtonLabel(this, false,
        pair ? sites.resize_width_yes_2 : sites.resize_width_single_2));
  }
  if (pair && btn_width <= int32_t(MeasureButtonLabel(this, true, sites.resize_width_no_1))) {
    btn_width = int32_t(MeasureButtonLabel(this, true, sites.resize_width_no_2));
  }

  const int32_t available = int32_t(widget.width) - 2 * int32_t(button_spacing) -
                            int32_t(background_insets.values[0]) - int32_t(content_insets.values[0]) -
                            int32_t(content_insets.values[2]) - int32_t(background_insets.values[2]);
  const int32_t btn_x = int32_t(widget.x) + (available / 2) - (btn_width / 2) +
                        int32_t(background_insets.values[0]) + int32_t(content_insets.values[0]) +
                        int32_t(button_spacing);
  const int32_t btn_h = int32_t(button_height);
  const int32_t btn_y = pair
      ? int32_t(widget.y) + int32_t(widget.height) + int32_t(content_insets.values[3]) +
            2 * btn_h - int32_t(background_insets.values[3]) - int32_t(button_spacing)
      : int32_t(widget.y) + int32_t(content_insets.values[3]) - int32_t(widget.height) -
            int32_t(background_insets.values[3]) - btn_h;

  yes->widget.ResizeVirtual(btn_x, btn_y, btn_width, btn_h,
                            pair ? sites.resize_yes_pair : sites.resize_yes_single);
  if (pair) {
    no_button.get()->widget.ResizeVirtual(
        btn_x, int32_t(yes_button.get()->widget.y) + btn_h + int32_t(button_spacing),
        btn_width, btn_h, sites.resize_no);
  }
}

// Xbox body 824A8588; PC schema: Dialog::MouseDown
void Dialog::MouseDown(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button) {
  const auto& sites = detail::Sites();
  if (button == 1) {
    widget.manager.get()->app.get()->SetCursor(2u, sites.mouse_down_cursor);
    dragging = 1;
    drag_x = static_cast<uint32_t>(x_pos);
    drag_y = static_cast<uint32_t>(y_pos);
  }
  widget.MouseDownBase(x_pos, y_pos, clicks, button, sites.mouse_down_base);
}

// Xbox body 824A8730; PC schema: Dialog::MouseUp
void Dialog::MouseUp(int32_t x_pos, int32_t y_pos, int32_t clicks, int32_t button) {
  const auto& sites = detail::Sites();
  if (dragging) {
    widget.manager.get()->app.get()->SetCursor(0u, sites.mouse_up_cursor);
    dragging = 0;
  }
  widget.MouseUpBase(x_pos, y_pos, clicks, button, sites.mouse_up_base);
}

// Xbox body 824A87A8; PC schema: Dialog::WaitForResult
uint32_t Dialog::WaitForResult(bool auto_kill) {
  const auto& sites = detail::Sites();
  waiting = 1;
  for (;;) {
    auto* app = detail::CurrentApp();
    if (!app->ProcessMessages(0, sites.wait_process) || !widget.manager ||
        uint32_t(result) != 0x7FFFFFFFu) {
      break;
    }
    if (detail::CurrentApp()->field_800) break;
  }
  waiting = 0;
  if (auto_kill) {
    detail::CurrentApp()->KillDialog(widget.id, sites.wait_kill);
  }
  return result;
}

// Xbox body 824A8850; PC schema: Dialog::ButtonPress
void Dialog::ButtonPress(int32_t button_id) {
  if (button_id != 1000 && button_id != 1001) return;
  listener.get()->ButtonPress(widget.id, button_id, CallSite{pvz::native::CallerLr()});
}

// Xbox body 824A8888; PC schema: Dialog::ButtonDepress
void Dialog::ButtonDepress(int32_t button_id) {
  if (button_id != 1000 && button_id != 1001) return;
  result = static_cast<uint32_t>(button_id);
  listener.get()->ButtonDepress(widget.id, button_id, CallSite{pvz::native::CallerLr()});
}

// Xbox body 824A88D0; Xbox-specific Dialog::KeyDown
void Dialog::KeyDown(int32_t key, uint32_t, uint32_t flags) {
  if (!(flags & 1u) && key == 7) {
    auto* sub = reinterpret_cast<ButtonListenerSubobject*>(&button_listener_vtable);
    sub->ButtonDepress(1001, CallSite{pvz::native::CallerLr()});
  }
}

// Xbox body 824A8908; Xbox-specific Dialog::GotFocus
void Dialog::GotFocus() {
  const auto& sites = detail::Sites();
  widget.GotFocusBase(sites.got_focus_base);
  Widget* target = yes_button ? &yes_button.get()->widget
                              : (no_button ? &no_button.get()->widget : nullptr);
  if (target) widget.manager.get()->SetFocus(target, sites.got_focus_set);
}

// Xbox body 824A8960; PC schema: Dialog::~Dialog
void Dialog::Destroy() {
  const auto& sites = detail::Sites();
  *pvz::native::StackLocal<GuestPtr<Dialog>>(0x84) = this;
  const auto& addrs = detail::Addresses();
  widget.vtable = addrs.widget_vtable;
  widget.listener_vtable = addrs.listener_vtable;
  button_listener_vtable = addrs.button_listener_vtable;

  if (auto* p = yes_button.get()) p->widget.Delete(sites.dtor_del[0]);
  if (auto* p = no_button.get()) p->widget.Delete(sites.dtor_del[1]);
  if (auto* p = header_font.get()) p->Delete(sites.dtor_del[2]);
  if (auto* p = body_font.get()) p->Delete(sites.dtor_del[3]);

  body.Destroy(sites.dtor_str_body);
  footer.Destroy(sites.dtor_str_footer);
  header.Destroy(sites.dtor_str_header);
  widget.DestroyBase(sites.dtor_base);
}

// Xbox body 824A8B28; PC schema: Dialog::Dialog
Dialog* Dialog::Construct(Image* background_img, Image* button_img, int32_t id,
                          uint8_t is_modal, const DataString* header_str,
                          const DataString* body_str, const DataString* footer_str,
                          int32_t mode) {
  const auto& sites = detail::Sites();
  const auto& addrs = detail::Addresses();

  *pvz::native::StackLocal<GuestPtr<Dialog>>(0x224) = this;
  *pvz::native::StackLocal<uint8_t>(0x50) = is_modal;

  widget.ConstructBase(sites.ctor_base);
  button_listener_vtable = addrs.button_listener_init_vtable;
  widget.vtable = addrs.widget_vtable;
  widget.listener_vtable = addrs.listener_vtable;
  button_listener_vtable = addrs.button_listener_vtable;

  *pvz::native::StackLocal<GuestPtr<void>>(0x54) = pvz::native::GuestAddress(&header);
  *pvz::native::StackLocal<GuestPtr<void>>(0x54) =
      pvz::native::GuestAddress(&button_listener_vtable);
  header.Init(0, 0, sites.ctor_str_header_init);
  *pvz::native::StackLocal<GuestPtr<void>>(0x54) = pvz::native::GuestAddress(&footer);
  footer.Init(0, 0, sites.ctor_str_footer_init);
  *pvz::native::StackLocal<GuestPtr<void>>(0x54) = pvz::native::GuestAddress(&body);
  body.Init(0, 0, sites.ctor_str_body_init);
  background_insets.InitZero(sites.ctor_insets_bg);
  content_insets.InitZero(sites.ctor_insets_content);

  constexpr uint32_t narrow_offsets[4]{0xC0, 0xA0, 0x60, 0x80};
  constexpr uint32_t wide_offsets[4]{0xE0, 0x100, 0x120, 0x140};
  for (uint32_t i = 0; i < 4; ++i) {
    auto* narrow = pvz::native::StackLocal<NarrowString>(narrow_offsets[i]);
    auto* wide = pvz::native::StackLocal<WideString>(wide_offsets[i]);
    const char* key = pvz::native::GuestObject<const char>(addrs.keys[i]);
    DataString* narrow_as_str = reinterpret_cast<DataString*>(narrow);
    narrow_as_str->AssignCString(key, sites.ctor_narrow_init[i]);
    wide->FromNarrow(narrow, sites.ctor_wide_conv[i]);
    auto* global_str = pvz::native::GuestObject<DataString>(addrs.globals[i]);
    global_str->Assign(reinterpret_cast<const DataString*>(wide), 0, 0xFFFFFFFFu,
                       sites.ctor_global_assign[i]);
    reinterpret_cast<DataString*>(wide)->Destroy(sites.ctor_wide_dtor[i]);
    narrow->Destroy(sites.ctor_narrow_dtor[i]);
  }

  background = background_img;
  widget.id = id;
  field_d8 = 0;
  result = 0x7FFFFFFFu;
  modal = *pvz::native::StackLocal<uint8_t>(0x50);

  auto* temp_insets = pvz::native::StackLocal<Insets>(0x160);
  Insets* set_insets = temp_insets->Set(24, 24, 24, 24, sites.ctor_insets_set);
  for (uint32_t i = 0; i < 4; ++i) {
    content_insets.values[i] = set_insets->values[i];
  }

  field_150 = 0;
  field_154 = 0;
  header_spacing = 10;
  button_spacing = 0;
  field_194 = 8;
  auto* app = detail::CurrentApp();
  listener = app ? pvz::native::GuestAddress(app) + 4u : 0u;
  alpha = 255;

  header.Assign(header_str, 0, 0xFFFFFFFFu, sites.ctor_assign_header);
  footer.Assign(footer_str, 0, 0xFFFFFFFFu, sites.ctor_assign_footer);
  button_mode = mode;

  if (mode == 1 || mode == 2 || mode == 3) {
    void* yes_mem = detail::GuestAlloc(0x188,
        mode == 3 ? sites.ctor_alloc_yes_footer : sites.ctor_alloc_yes_pair);
    *pvz::native::StackLocal<GuestPtr<void>>(0x54) = pvz::native::GuestAddress(yes_mem);
    auto* yes = static_cast<DialogButton*>(yes_mem);
    if (yes) {
      yes->Construct(button_img, 1000, &button_listener_vtable,
                     mode == 3 ? sites.ctor_btn_yes_footer : sites.ctor_btn_yes_pair);
    }
    yes_button = yes;

    if (mode == 3) {
      yes->label.Assign(&footer, 0, 0xFFFFFFFFu, sites.ctor_yes_label_footer);
      no_button = nullptr;
      yes->widget.SetDialogParent(this, sites.ctor_yes_parent_footer);
    } else {
      void* no_mem = detail::GuestAlloc(0x188, sites.ctor_alloc_no);
      *pvz::native::StackLocal<GuestPtr<void>>(0x54) = pvz::native::GuestAddress(no_mem);
      auto* no = static_cast<DialogButton*>(no_mem);
      if (no) {
        no->Construct(button_img, 1001, &button_listener_vtable, sites.ctor_btn_no);
      }
      no_button = no;

      yes->widget.SetDialogParent(this, sites.ctor_yes_parent_pair);
      no->widget.SetDialogParent(this, sites.ctor_no_parent_pair);
      yes->widget.SetGamepadNav(nullptr, nullptr, nullptr, &no->widget, sites.ctor_nav_yes);
      no->widget.SetGamepadNav(nullptr, nullptr, &yes->widget, nullptr, sites.ctor_nav_no);

      const bool yes_no = int32_t(button_mode) == 1;
      yes->label.Assign(
          pvz::native::GuestObject<const DataString>(addrs.globals[yes_no ? 0 : 2]),
          0, 0xFFFFFFFFu, yes_no ? sites.ctor_yes_label_yesno : sites.ctor_yes_label_ok);
      no->label.Assign(
          pvz::native::GuestObject<const DataString>(addrs.globals[yes_no ? 1 : 3]),
          0, 0xFFFFFFFFu, sites.ctor_no_label);
    }
  } else {
    yes_button = nullptr;
    no_button = nullptr;
    field_ec = nullptr;
  }

  body.Assign(body_str, 0, 0xFFFFFFFFu, sites.ctor_assign_body);
  button_height = button_img ? uint32_t(button_img->height) : 24u;
  widget.flag_76 = 1;
  widget.dirty = 1;
  header_font = nullptr;
  body_font = nullptr;
  dragging = 0;
  widget.field_5c = 1;

  if (!button_img) {
    auto* table = pvz::native::GuestObject<rex::be<uint32_t>>(addrs.default_colors + 0x24);
    for (uint32_t i = 0; i < 6; ++i) {
      table[i] = 0;
    }
  }
  widget.SetColors(pvz::native::GuestObject<const void>(addrs.default_colors), 7,
                   sites.ctor_set_colors);
  waiting = 0;
  return this;
}

// Xbox body 824A92D8; PC schema: Dialog::EnsureFonts
void Dialog::EnsureFonts() {
  const auto& sites = detail::Sites();
  const auto& addrs = detail::Addresses();
  *pvz::native::StackLocal<rex::be<uint32_t>>(0x50) = 0;
  for (uint32_t i = 0; i < 2; ++i) {
    if (i == 0 ? header_font.get() : body_font.get()) continue;
    auto* text = pvz::native::StackLocal<NarrowString>(i == 0 ? 0x60u : 0x80u);
    auto* font = static_cast<Font*>(detail::GuestAlloc(0x20, sites.ensure_alloc[i]));
    *pvz::native::StackLocal<GuestPtr<Font>>(0x54) = font;
    if (font) {
      reinterpret_cast<DataString*>(text)->AssignCString(
          pvz::native::GuestObject<const char>(addrs.font_names[i]), sites.ensure_narrow[i]);
      *pvz::native::StackLocal<rex::be<uint32_t>>(0x50) = (i == 0) ? 1u : 2u;
      font->InitSysFont(detail::CurrentApp(), text, i == 0 ? 14u : 12u, 0, 0, 0, 0,
                        sites.ensure_sysfont[i]);
    }
    if (i == 0) {
      header_font = font;
    } else {
      body_font = font;
    }
    if (font) text->Destroy(sites.ensure_narrow_dtor[i]);
  }
}

// Xbox body 824A94E0; PC schema: Dialog::GetPreferredHeight
uint32_t Dialog::GetPreferredHeight(int32_t w) {
  const auto& sites = detail::Sites();
  EnsureFonts();
  uint32_t h = uint32_t(content_insets.values[3]) + uint32_t(content_insets.values[1]) +
               uint32_t(background_insets.values[3]) + uint32_t(background_insets.values[1]);
  bool has_text = false;
  if (uint32_t(header.length)) {
    h -= header_font.get()->GetAscent(sites.pref_hdr_ascent);
    h += header_font.get()->GetHeight(sites.pref_hdr_height);
    has_text = true;
  }
  if (uint32_t(body.length)) {
    if (has_text) h += uint32_t(header_spacing);
    auto* g = pvz::native::StackLocal<Graphics>(0x50);
    g->Construct(nullptr, sites.pref_gfx_ctor);
    g->SetFont(body_font.get(), sites.pref_gfx_font);
    const uint32_t line_spacing = body_font.get()->GetLineSpacingOffset(sites.pref_body_spacing);
    const uint32_t body_width = uint32_t(w) - uint32_t(content_insets.values[2]) -
                                uint32_t(content_insets.values[0]) -
                                uint32_t(background_insets.values[2]) -
                                uint32_t(background_insets.values[0]) - 4u;
    h += GetWordWrappedHeight(g, body_width, &body, line_spacing + uint32_t(field_154),
                              sites.pref_wrap_height);
    has_text = true;
    g->Destroy(sites.pref_gfx_dtor);
  }
  if (uint32_t(footer.length) && int32_t(button_mode) != 3) {
    if (has_text) h += 8;
    h += header_font.get()->GetLineSpacingOffset(sites.pref_ftr_spacing);
    has_text = true;
  }
  if (auto* yes = yes_button.get(); yes && yes->widget.visible) {
    if (has_text) h += 8;
    h += uint32_t(button_height) + 8u;
  }
  if (auto* no = no_button.get(); no && no->widget.visible) {
    if (has_text) h += 8;
    h += uint32_t(button_height) + 8u;
  }
  return h;
}

// Xbox body 824A96D8; PC schema: Dialog::Draw
void Dialog::Draw(Graphics* g) {
  const auto& sites = detail::Sites();
  const auto& addrs = detail::Addresses();
  EnsureFonts();

  const bool inject = detail::DrawInjectErrorEnabled();
  auto* box = pvz::native::StackLocal<Rect>(0x50);
  box->x = int32_t(uint32_t(background_insets.values[0]) + uint32_t(inject && background.get()));
  box->y = int32_t(uint32_t(background_insets.values[1]));
  box->width = int32_t(uint32_t(widget.width) - uint32_t(background_insets.values[0]) -
                       uint32_t(background_insets.values[2]));
  box->height = int32_t(uint32_t(widget.height) - uint32_t(background_insets.values[3]) -
                        uint32_t(background_insets.values[1]));

  auto* c70 = pvz::native::StackLocal<Color>(0x70);
  auto* c80 = pvz::native::StackLocal<Color>(0x80);
  auto* c90 = pvz::native::StackLocal<Color>(0x90);

  g->SetColorizeImages(1, background.get() ? sites.draw_colorize_bg : sites.draw_colorize_nobg);
  if (auto* bg = background.get()) {
    c70->FromRgba(0xFFFFFFFFu, alpha, sites.draw_bg_rgba);
    g->SetColor(pvz::native::GuestAddress(c70), sites.draw_bg_set_color);
    g->DrawImageBox(box, bg, sites.draw_bg_box);
  } else {
    const uint32_t a1 = alpha;
    Color* def1 = c70->FromInts(pvz::native::GuestObject<const uint32_t>(addrs.color_bg),
                                sites.draw_nobg_ints_1);
    Color* got1 = GetColorAt(c80, 6, def1, sites.draw_nobg_getcolor_1);
    c90->FromRgba(got1->Pack(sites.draw_nobg_pack_1), a1, sites.draw_nobg_rgba_1);
    g->SetColor(pvz::native::GuestAddress(c90), sites.draw_nobg_set_1);
    g->DrawRect(12 + int32_t(inject), 12, int32_t(widget.width) - 25,
                int32_t(widget.height) - 25, sites.draw_nobg_rect);

    const uint32_t a2 = alpha;
    Color* def2 = c90->FromInts(pvz::native::GuestObject<const uint32_t>(addrs.color_outline),
                                sites.draw_nobg_ints_2);
    Color* got2 = GetColorAt(c80, 5, def2, sites.draw_nobg_getcolor_2);
    c70->FromRgba(got2->Pack(sites.draw_nobg_pack_2), a2, sites.draw_nobg_rgba_2);
    g->SetColor(pvz::native::GuestAddress(c70), sites.draw_nobg_set_2);
    g->FillRect(13, 13, int32_t(widget.width) - 26, int32_t(widget.height) - 26,
                sites.draw_nobg_fill_1);

    c90->FromComponents(0, 0, 0, uint32_t(int32_t(uint32_t(alpha) << 7) / 255),
                        sites.draw_nobg_rgba_3);
    g->SetColor(pvz::native::GuestAddress(c90), sites.draw_nobg_set_3);
    g->FillRect(int32_t(widget.width) - 12, 24, 12, int32_t(widget.height) - 36,
                sites.draw_nobg_fill_2);
    g->FillRect(24, int32_t(widget.height) - 12, int32_t(widget.width) - 24, 12,
                sites.draw_nobg_fill_3);
  }

  uint32_t y_pos = uint32_t(content_insets.values[1]) + uint32_t(background_insets.values[1]);
  if (uint32_t(header.length)) {
    y_pos -= header_font.get()->GetAscent(sites.draw_hdr_ascent);
    y_pos += header_font.get()->GetAscentPadding(sites.draw_hdr_pad);
    g->SetFont(header_font.get(), sites.draw_hdr_font);
    Color* colors = widget.colors_begin.get();
    if ((int32_t(widget.colors_end.address() - widget.colors_begin.address()) >> 4) == 0) {
      pvz::native::GuestTrap(22);
    }
    const uint32_t a_hdr = alpha;
    c90->FromRgba(colors[0].Pack(sites.draw_hdr_pack), a_hdr, sites.draw_hdr_rgba);
    g->SetColor(pvz::native::GuestAddress(c90), sites.draw_hdr_set);
    DrawTextLine(c90, g, y_pos, &header, sites.draw_hdr_text);
    y_pos -= header_font.get()->GetAscentPadding(sites.draw_hdr_pad_2);
    y_pos += header_font.get()->GetHeight(sites.draw_hdr_height) + uint32_t(header_spacing);
  }

  g->SetFont(body_font.get(), sites.draw_body_font);
  Color* colors = widget.colors_begin.get();
  if (uint32_t(int32_t(widget.colors_end.address() - widget.colors_begin.address()) >> 4) <= 1) {
    pvz::native::GuestTrap(22);
  }
  const uint32_t a_body = alpha;
  c90->FromRgba(colors[1].Pack(sites.draw_body_pack), a_body, sites.draw_body_rgba);
  g->SetColor(pvz::native::GuestAddress(c90), sites.draw_body_set);

  auto* body_rect = pvz::native::StackLocal<Rect>(0x60);
  body_rect->x = int32_t(uint32_t(background_insets.values[0]) + uint32_t(content_insets.values[0]) + 2u);
  body_rect->y = int32_t(y_pos);
  body_rect->width = int32_t(uint32_t(widget.width) - uint32_t(content_insets.values[2]) -
                             uint32_t(background_insets.values[0]) - uint32_t(content_insets.values[0]) -
                             uint32_t(background_insets.values[2]) - 4u);
  body_rect->height = 0;

  const uint32_t alignment = field_150;
  const uint32_t line_spacing = body_font.get()->GetLineSpacingOffset(sites.draw_body_spacing);
  y_pos += DrawWordWrapped(g, body_rect, &body, line_spacing + uint32_t(field_154), alignment,
                           sites.draw_body_draw);

  if (uint32_t(footer.length) && int32_t(button_mode) != 3) {
    y_pos += header_font.get()->GetLineSpacingOffset(sites.draw_ftr_spacing) + 8u;
    g->SetFont(header_font.get(), sites.draw_ftr_font);
    colors = widget.colors_begin.get();
    if (uint32_t(int32_t(widget.colors_end.address() - widget.colors_begin.address()) >> 4) <= 2) {
      pvz::native::GuestTrap(22);
    }
    const uint32_t a_ftr = alpha;
    c90->FromRgba(colors[2].Pack(sites.draw_ftr_pack), a_ftr, sites.draw_ftr_rgba);
    g->SetColor(pvz::native::GuestAddress(c90), sites.draw_ftr_set);
    DrawTextLine(c90, g, y_pos, &footer, sites.draw_ftr_text);
  }
}

// Xbox body 824A9B50; deleting destructor
Dialog* Dialog::DeletingDestructor(uint32_t flags) {
  const auto& sites = detail::Sites();
  Destroy();
  if (flags & 1u) detail::GuestFree(this, sites.del_dtor_free);
  return this;
}

#endif // PVZ_BATCH_SYNTHETIC_TEST

} // namespace pvz::game
