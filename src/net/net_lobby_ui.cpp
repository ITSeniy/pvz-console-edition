#include "net/net_lobby_ui.h"
#include "net/lobby_form.h"
#include "net/lobby_text.h"
#include "net/lobby_input.h"
#include "net/net_input_bridge.h"
#include "native_dialog.h"
#include "pc_menus.h"
#include "pc_text_runtime.h"
#include "widget_tree.h"
#include <rex/logging.h>
#include <rex/runtime.h>
#include <array>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

REX_EXTERN(sub_825DDB78); // guest operator new
REX_EXTERN(sub_821B1508); // LawnDialog constructor

namespace pvz::net {
#ifdef _WIN32
static std::atomic<void*> clipboard_owner{};
void SetLobbyWindow(void* window) { clipboard_owner = window; }
#endif
namespace {
using guest::Read;
using guest::Write;
using K = rex::ui::VirtualKey;
using A = LobbyAction;
using Text = std::u16string;
namespace tr = labels;

Text ErrorText(LobbyError error) {
  switch (error) {
    case LobbyError::Connection: return PortText(tr::kFailed);
    case LobbyError::Lan: return PortText(tr::kLanFailed);
    case LobbyError::SteamId: return PortText(tr::kBadId);
    case LobbyError::Address: return PortText(tr::kBadAddress);
    case LobbyError::Room: return PortText(tr::kBadRoom);
    case LobbyError::Resolve: return PortText(tr::kResolve);
    case LobbyError::Stun: return PortText(tr::kProbe);
    case LobbyError::None: return {};
  }
  return {};
}

using Labels = std::array<Text, 6>;
enum class Page { Home, Host, Join, Relay, Lan, Steam, Probe, Wait, Edit };
constexpr uint32_t kId = 43;
constexpr uint32_t kLawnDialog = 0x820C0604;

using tr::Plain;
Text Num(uint64_t number) { return Plain(std::to_string(number)); }

std::string Clipboard(const std::string* copy = nullptr) {
  std::string out;
#ifdef _WIN32
  if (!OpenClipboard(static_cast<HWND>(clipboard_owner.load()))) return {};
  if (copy) {
    if (auto h = GlobalAlloc(GMEM_MOVEABLE, copy->size() + 1)) {
      if (auto p = GlobalLock(h)) {
        std::memcpy(p, copy->c_str(), copy->size() + 1);
        GlobalUnlock(h);
        if (EmptyClipboard() && SetClipboardData(CF_TEXT, h)) h = nullptr;
      }
      if (h) GlobalFree(h);
    }
  } else if (auto h = GetClipboardData(CF_TEXT)) {
    if (auto p = static_cast<const char*>(GlobalLock(h))) {
      out.assign(p, strnlen(p, std::min<size_t>(GlobalSize(h), 96)));
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
#else
  if (copy) SDL_SetClipboardText(copy->c_str());
  else if (char* p = SDL_GetClipboardText()) { out = p; SDL_free(p); }
#endif
  return out;
}

struct Menu {
  uint32_t manager = 0, dialog = 0;
  std::array<uint32_t, 6> buttons{};
  Page page = Page::Home, parent = Page::Home;
  Field field = Field::None;
  size_t selected = 0, game = 0;
  int pressed = -1;
  bool replace = false, navigating = false;
  std::string edit;
  Text body, warning;
  Labels labels{};
  LobbySettings settings;


  void Go(Page next) {
    page = next;
    selected = 0;
    warning.clear();
    REXLOG_INFO("PvZ lobby page {}", int(next));
  }
  void Edit(Field target, std::string value) {
    parent = page;
    field = target;
    replace = true;
    edit = std::move(value);
    Go(Page::Edit);
  }
  void Back() {
    if (page == Page::Edit) Go(parent);
    else if (page == Page::Home || page == Page::Wait) SetLobbyVisible(false);
    else {
      if (page == Page::Lan) PostLobbyAction(A::StopDiscovery);
      Go(page == Page::Probe ? Page::Host : Page::Home);
    }
  }
  void Accept() {
    if (SetField(settings, field, edit)) Go(parent);
    else {
      warning = PortText(tr::kInvalid);
      replace = true;
      REXLOG_INFO("PvZ lobby rejected field {}", int(field));
    }
  }
  void Select(size_t i) {
    auto& s = settings;
    const auto& status = ReadLobby();
    auto send = [&](A action) { PostLobbyAction(action, s); };
    if (i >= labels.size() || labels[i].empty()) return;
    REXLOG_INFO("PvZ lobby action {} row {}", int(page), i);
    switch (page) {
      case Page::Home:
        if (i == 0) Go(Page::Host);
        if (i == 1) Go(Page::Join);
        if (i == 2) { game = 0; Go(Page::Lan); send(A::Discover); }
        if (i == 3) Go(Page::Relay);
        if (i == 4) { Go(Page::Steam); send(A::SteamInit); }
        if (i == 5) SetLobbyVisible(false);
        break;
      case Page::Host:
        if (i == 0) send(A::Host);
        if (i == 1) Edit(Field::Name, s.name);
        if (i == 2) Edit(Field::Port, std::to_string(s.port));
        if (i == 3) s.delay = s.delay % 12 + 1;
        if (i == 4) Go(Page::Probe);
        if (i == 5) Back();
        break;
      case Page::Join:
        if (i == 0) send(A::Join);
        if (i == 1) Edit(Field::Address, s.address);
        if (i == 2) Edit(Field::Bind, std::to_string(s.bind));
        if (i == 3) Back();
        break;
      case Page::Relay:
        if (i == 0) s.use_relay = !s.use_relay;
        if (i == 1) Edit(Field::Relay, s.relay);
        if (i == 2) Edit(Field::Room, s.room);
        if (i == 3) Back();
        break;
      case Page::Lan:
        if (i == 0) { game = 0; send(A::Discover); }
        if (i == 1) Back();
        if (i == 2 && !status.games.empty()) game = (game + 1) % status.games.size();
        if (i == 3 && game < status.games.size()) {
          auto ep = status.games[game].sender;
          ep.port = status.games[game].game_port;
          s.address = FormatEndpoint(ep);
          s.use_relay = false;
          send(A::StopDiscovery);
          Go(Page::Join);
        }
        break;
      case Page::Probe:
        if (i == 0) send(A::Stun);
        if (i == 1) Edit(Field::Stun, s.stun);
        if (i == 2) Back();
        break;
      case Page::Steam:
        if (!status.steam_ready) { if (!i) send(A::SteamInit); else Back(); break; }
        if (i == 0) send(A::SteamHost);
        if (i == 1) Edit(Field::Steam, s.steam_id);
        if (i == 2) send(A::SteamJoin);
        if (i == 3) s.steam_delay = s.steam_delay % 12 + 1;
        if (i == 4) Back();
        break;
      case Page::Wait:
        if (i == 0) send(A::Cancel);
        if (i == 1) SetLobbyVisible(false);
        if (i == 2 && status.lobby_id) { auto id = std::to_string(status.lobby_id); Clipboard(&id); }
        if (i == 3 && status.lobby_id) send(A::Invite);
        break;
      case Page::Edit:
        if (i == 0) Accept();
        if (i == 1) Back();
        if (i == 2) { edit.clear(); warning.clear(); replace = false; }
        if (i == 3) Paste();
        break;
    }
  }
  void Paste() {
    auto value = Clipboard();
    if (value.empty() || value.size() > 95) { warning = PortText(tr::kNoPaste); return; }
    edit = value;
    replace = false;
    warning.clear();
  }
  void Key(LobbyKey k) {
    navigating = true;
    if (k.key == K::kEscape) { Back(); return; }
    if (k.key == K::kReturn || (page != Page::Edit && k.key == K::kSpace)) { Select(selected); return; }
    const bool vertical = k.key == K::kUp || k.key == K::kDown;
    if (vertical || k.key == K::kLeft || k.key == K::kRight || k.key == K::kTab) {
      const bool prev = k.key == K::kLeft || k.key == K::kUp || (k.key == K::kTab && k.shift);
      const size_t step = vertical ? 2 : 1;
      for (size_t i = 0; i < labels.size(); ++i) {
        selected = (selected + (prev ? labels.size() - step : step)) % labels.size();
        if (!labels[selected].empty()) break;
      }
      return;
    }
    if (page == Page::Edit) {
      if (k.key == K::kShift || k.key == K::kControl) return;
      selected = 0;
      if (k.ctrl && k.key == K::kV) { Paste(); return; }
      if (k.ctrl && k.key == K::kA) { replace = true; return; }
      if (k.key == K::kBack || k.key == K::kDelete) {
        warning.clear();
        if (replace || k.key == K::kDelete) edit.clear();
        else if (!edit.empty()) edit.pop_back();
        replace = false;
        return;
      }
      int code = int(k.key);
      char c = 0;
      if (code >= '0' && code <= '9') c = char(code);
      if (code >= 'A' && code <= 'Z') c = char(code + (k.shift ? 0 : 32));
      if (code >= 96 && code <= 105) c = char(code - 96 + '0');
      if (k.key == K::kOemPeriod || k.key == K::kDecimal) c = '.';
      if (k.key == K::kOem1) c = ':';
      if (k.key == K::kOemMinus) c = k.shift ? '_' : '-';
      if (k.key == K::kSpace) c = ' ';
      if (!c) return;
      warning.clear();
      if (replace) edit.clear();
      replace = false;
      if (edit.size() < 95) edit += c;
      return;
    }
  }

  void Refresh(PPCContext& ctx, uint8_t* b) {
    auto& s = settings;
    const auto& v = ReadLobby();
    const auto back = PortText({u"Back"}, u"BACK");
    const auto cancel = PortText({u"Cancel"}, u"BUTTON_CANCEL");
    const auto host = PortText({u"Host",u"Erstellen",u"Crear",u"Créer",u"Crea",u"ホスト"});
    const auto join = PortText({u"Join",u"Beitreten",u"Unirse",u"Rejoindre",u"Entra",u"さんか"});
    const auto hide = PortText({u"Hide",u"Ausblenden",u"Ocultar",u"Masquer",u"Nascondi",u"とじる"});
    const auto delay = PortText(tr::kDelay);
    const auto route = s.use_relay ? u"Relay  " + Plain(s.relay, 25) : PortText(tr::kDirect);
    Text text;
    Labels rows;
    switch (page) {
      case Page::Home:
        text = route + u"\n" + Plain(v.local) + u":" + Num(s.port);
        rows = {host, join, u"LAN", u"Relay", u"Steam", hide};
        break;
      case Page::Host:
        text = Plain(s.name, 24) + u"\n" + Plain(v.local) + u":" + Num(s.port) + u"\n" + route;
        rows = {host, PortText(tr::kRoom), PortText(tr::kPort) + u" " + Num(s.port), delay + u" " + Num(s.delay), u"STUN", back};
        break;
      case Page::Join:
        text = s.use_relay ? route + u"\n" + Plain(s.room) : Plain(s.address);
        rows = {join, PortText(tr::kAddress), PortText(tr::kPort) + u" " + Num(s.bind), back};
        break;
      case Page::Relay:
        text = route + u"\n" + Plain(s.room);
        rows = {s.use_relay ? PortText(tr::kOn) : PortText(tr::kOff), PortText(tr::kAddress), PortText(tr::kCode), back};
        break;
      case Page::Lan:
        text = u"LAN";
        rows = {PortText(tr::kRefresh), back};
        if (game < v.games.size()) {
          const auto& g = v.games[game];
          auto ep = g.sender;
          ep.port = g.game_port;
          text += u"  " + Num(game+1) + u"/" + Num(v.games.size()) + u"\n" +
                  Plain(g.name, 24) + u"\n" + Plain(FormatEndpoint(ep));
          rows[2] = PortText(tr::kNext);
          rows[3] = join;
        } else text += u"...";
        break;
      case Page::Steam:
        if (!v.steam_ready) {
          text = u"Steam\n" + PortText(tr::kSteam);
          rows = {PortText(tr::kRetry), back};
        } else {
          text = Plain(v.persona) + u"\nID  " + Plain(s.steam_id);
          rows = {host, PortText(tr::kId), join, delay + u" " + Num(s.steam_delay), back};
        }
        break;
      case Page::Probe:
        text = u"STUN\n" + Plain(s.stun) + u"\n";
        if (v.mapped_port == s.port) text += Plain(v.mapped);
        rows = {PortText(tr::kPublic), PortText(tr::kServer), back};
        break;
      case Page::Wait:
        rows = {cancel, hide};
        if (v.resolving) text = v.cancelling ? PortText(tr::kCanceling) : v.probing ? u"STUN..." : u"DNS...";
        else if (v.steam) {
          text = v.host ? PortText(v.lobby_id ? tr::kWait : tr::kCreate) : PortText(tr::kConnect);
          if (v.lobby_id) {
            text += u"\nID  " + Num(v.lobby_id);
            rows[2] = PortText(tr::kCopy);
            rows[3] = PortText(tr::kInvite);
          }
        } else {
          text = v.host ? PortText(tr::kWait) : PortText(tr::kConnect);
          if (v.relayed) text += u"\n" + route + u"\n" + Plain(s.room);
          else if (v.host) {
            text += u"\n" + Plain(v.local) + u":" + Num(s.port);
            if (v.advertising) text += u"   LAN " + Num(v.advertising);
            if (!v.mapped.empty()) text += u"\nSTUN " + Plain(v.mapped);
          } else text += u"\n" + Plain(s.address);
        }
        break;
      case Page::Edit: {
        Text title;
        switch (field) {
          case Field::Name: title = PortText(tr::kRoom); break;
          case Field::Port: title = u"UDP " + PortText(tr::kPort); break;
          case Field::Address: title = PortText(tr::kAddress); break;
          case Field::Bind: title = PortText(tr::kBind); break;
          case Field::Relay: title = u"Relay " + PortText(tr::kAddress); break;
          case Field::Room: title = PortText(tr::kCode); break;
          case Field::Stun: title = u"STUN " + PortText(tr::kAddress); break;
          case Field::Steam: title = u"Steam ID"; break;
          case Field::None: break;
        }
        text = title + u"\n" +
               (edit.size() > 32 ? u"..." + Plain(edit.substr(edit.size()-32)) : Plain(edit)) +
               (replace ? u"\n" + PortText(tr::kReplace) : u"");
        rows = {u"OK", cancel, PortText(tr::kClear), PortText(tr::kPaste)};
        break;
      }
    }
    const auto error = warning.empty() && page != Page::Edit ? ErrorText(v.error) : warning;
    if (!error.empty()) text += u"\n" + error;
    if (text != body) {
      dialog::Assign(ctx, b, dialog + 0x128, text);
      body = std::move(text);
    }
    if (rows[selected].empty()) selected = 0;
    for (size_t i = 0; i < buttons.size(); ++i) {
      const auto w = buttons[i];
      if (!rows[i].empty() && labels[i] != rows[i]) dialog::Assign(ctx, b, w + 0xD4, rows[i]);
      b[w + 0x70] = !rows[i].empty();
      b[w + 0x72] = rows[i].empty();
    }
    labels = std::move(rows);
    if (navigating && Read(b, manager + 0xA8) != buttons[selected])
      GuestCall(ctx, b, __imp__sub_824A5F48, manager, buttons[selected]);
  }
};
thread_local Menu menu;

// A local status widget must never enter LawnApp's modal loop or take
// controller focus from the board. The guest draws it as a disabled child.
thread_local uint32_t panel = 0;
void UpdateStatus(PPCContext& ctx, uint8_t* b, uint32_t manager) {
  const bool show = lobby_visible && IsSessionActive() && !lobby_modal;
  if (!panel && !show) return;
  if (panel && !guest::LiveWidget(b, manager, panel)) panel = 0;
  if (!show) {
    if (!panel) return;
    auto d = std::exchange(panel, 0u);
    GuestCall(ctx, b, sub_824930D0, manager, d);
    GuestCall(ctx, b, rex::runtime::ResolveIndirectFunction(Read(b, Read(b, d))), d, 1);
    REXLOG_INFO("PvZ lobby status closed");
    return;
  }
  const auto& v = ReadLobby();
  if (!v.active) return;
  if (!panel) {
    const auto app = Read(b, 0x82D0BC88);
    if (!app || Read(b, app + 0x36C) != manager || !Read(b, app + 0x9FC)) return;
    // LawnApp's own factory allocates 448 bytes and calls 821B1508.
    const auto d = GuestCall(ctx, b, sub_825DDB78, 448);
    if (!d) return;
    const auto title = ctx.r1.u32 - 0x60, blank = ctx.r1.u32 - 0x80;
    dialog::Init(ctx, b, title, PortText(tr::kNetwork));
    dialog::Init(ctx, b, blank, u"");
    GuestCall(ctx, b, sub_821B1508, d, app, kId, 0, title, blank, blank, 0);
    GuestCall(ctx, b, sub_821256C0, title);
    GuestCall(ctx, b, sub_821256C0, blank);
    GuestCall(ctx, b, sub_821B21D0, d, 140, 90, 520, 420);
    b[d + 0x72] = 1;
    Write(b, d + 0x60, 99);
    GuestCall(ctx, b, sub_82493E10, manager, d);
    panel = d;
    REXLOG_INFO("PvZ lobby status opened");
  }
  const auto& stats = v.stats;
  Text summary = v.host ? PortText(tr::kHost) : PortText(tr::kClient);
  summary += v.steam ? u"   Steam" : v.relayed ? u"   Relay" : u"   " + PortText(tr::kDirect);
  summary += u"   " + Num(v.seconds) + u"s\n" + PortText(tr::kDelay) + u" " + Num(v.delay) + u"   RTT " +
             Num(stats.rtt_us_avg / 1000) + u" ms (" + Num(stats.rtt_us_min / 1000) +
             u"-" + Num(stats.rtt_us_max / 1000) + u")\n" + PortText(tr::kTicks) + u" " + Num(stats.ticks_completed) +
             u"   " + PortText(tr::kResends) + u" " + Num(stats.resends) + u"\n" + PortText(tr::kDesync) + u" " + Num(stats.desync_count);
  if (v.guest) summary += u"\n" + PortText(tr::kProtected);
  summary += u"\n\n" + PortText(tr::kShortcuts);
  dialog::Assign(ctx, b, panel + 0x128, summary);
}
}  // namespace

bool ShowLobby(PPCContext& ctx, uint8_t* b, uint32_t app, uint32_t manager) {
  if (!lobby_visible || IsSessionActive() || lobby_modal) return false;
  auto& m = menu;
  if (m.settings.stun.empty()) m.settings.stun = GetStunServer();
  m.manager = manager;
  m.body.clear();
  m.labels = {};
  m.pressed = -1;
  m.navigating = true;
  m.Go(Page::Home);
  lobby_modal = true;
  dialog::TraceModal trace(b, manager, "F9");
  NativeDialog(ctx, b, app, kId, {PortText(tr::kNetwork), u"UDP", PortText({u"Close", u"Schließen", u"Cerrar", u"Fermer", u"Chiudi", u"とじる"}), u""}, 3);
  SetLobbyVisible(false);
  lobby_modal = false;
  m.dialog = 0;
  REXLOG_INFO("PvZ lobby closed");
  return true;
}

void UpdateLobby(PPCContext& ctx, uint8_t* b, uint32_t manager) {
  auto& m = menu;
  UpdateStatus(ctx, b, manager);
  if (!lobby_modal || manager != m.manager) return;
  if (!m.dialog) {
    guest::VisitWidgets(b, manager, [&](uint32_t w) {
      if (Read(b, w) == kLawnDialog && Read(b, w + 0x6C) == kId && b[w + 0x1A0])
        m.dialog = w;
      return !m.dialog;
    });
    if (!m.dialog) return;
    GuestCall(ctx, b, sub_821B21D0, m.dialog, 140, 60, 520, 480);
    Write(b, m.dialog + 0x178, Read(b, m.dialog + 0x178) + 175);
    for (size_t i = 0; i < m.buttons.size(); ++i)
      m.buttons[i] = dialog::Button(ctx, b, m.dialog, 1200+i, u" ", 44+212*(i%2), 211+55*(i/2), 204, 46);
    dialog::TraceRows(b, m.dialog, "F9", m.buttons);
    if (std::find(m.buttons.begin(), m.buttons.end(), 0u) != m.buttons.end()) {
      SetLobbyVisible(false);
      Write(b, m.dialog + 0x190, 1001);
      return;
    }
  } else if (!guest::LiveWidget(b, manager, m.dialog)) return;
  const auto& status = ReadLobby();
  if (status.pending || status.resolving) {
    if (m.page != Page::Wait) {
      m.parent = m.page;
      m.Go(Page::Wait);
      m.pressed = -1;
    }
  } else if (m.page == Page::Wait) {
    m.Go(m.parent);
    m.pressed = -1;
  }
  std::vector<LobbyKey> keys;
  { std::lock_guard lock(lobby_input_mutex); keys.swap(lobby_keys); }
  if (!m.buttons[0]) return;
  if (lobby_visible && !IsSessionActive()) {
    m.Refresh(ctx, b);
    const auto pressed = std::exchange(m.pressed, -1);
    if (pressed >= 0) {
      m.Select(pressed);
      m.Refresh(ctx, b);
    }
    for (auto k : keys) {
      if (!lobby_visible) break;
      // A burst can enter a page and navigate it in the same update.
      const auto page = m.page;
      m.Key(k);
      if (page != m.page) m.Refresh(ctx, b);
    }
    if (!keys.empty()) m.Refresh(ctx, b);
  }
  if (!lobby_visible || IsSessionActive()) {
    for (auto& w : m.buttons) dialog::Remove(ctx, b, m.dialog, w);
    Write(b, m.dialog + 0x190, 1001);
  }
}

void LobbyRemoved(PPCContext& ctx, uint8_t* b, uint32_t d) {
  if (d == panel) panel = 0;
  if (!lobby_modal || menu.dialog != d) return;
  for (auto& w : menu.buttons) dialog::Remove(ctx, b, d, w);
  REXLOG_INFO("PvZ lobby buttons released");
  menu.dialog = 0;
}

bool IsLobbyStatus(uint32_t widget) { return panel && panel == widget; }

void LobbyPointer() {
  if (lobby_modal) menu.navigating = false;
}

uint32_t LobbySelection(uint32_t manager) {
  return lobby_modal && menu.manager == manager && menu.navigating && menu.dialog
             ? menu.buttons[menu.selected] : 0;
}

bool LobbyPad(uint32_t button, uint32_t player) {
  if (!lobby_modal) return false;
  if (player != 0 || !menu.dialog || !menu.buttons[0] || menu.labels[0].empty()) return true;
  menu.navigating = true;
  if (button == 5 || button == 7) menu.Back();
  else if (button == 6) menu.Select(menu.selected);
  else if (const auto key = LobbyDirection(button); key != K::kNone) menu.Key({key});
  return true;
}

bool LobbyRelease(uint8_t* b, uint32_t w, uint32_t action) {
  if (!lobby_modal || !w || action != 6) return false;
  for (size_t i = 0; i < menu.buttons.size(); ++i) {
    if (w != menu.buttons[i]) continue;
    if (b[w + 0x74] && !b[w + 0x72]) menu.pressed = int(i);
    b[w + 0x74] = 0;
    return true;
  }
  return false;
}
}  // namespace pvz::net
