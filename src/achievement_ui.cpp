#include "achievement_ui.h"
#include "achievement_notifications.h"
#include "guest_layout.h"
#include "net/net_input_bridge.h"
#include <rex/cvar.h>
#include "game_settings.h"
#include "guest_call.h"
#include "pc_menus.h"
#include "pc_text_runtime.h"
#include "widget_tree.h"
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/string/utf8.h>
#include <rex/system/kernel_state.h>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

REX_EXTERN(sub_821C59E0); // MessageWidget::SetLabel
REX_EXTERN(sub_821258D8); // DataString::assign
REX_EXTERN(sub_821256C0); // DataString destructor
REX_EXTERN(sub_82188F80); // MakeDialogButton
REX_EXTERN(sub_82188E20); // DialogButton::Resize
REX_EXTERN(sub_82187918); // DialogButton destructor
REX_EXTERN(sub_82493E10); // AddWidget
REX_EXTERN(sub_824930D0); // RemoveWidget
REX_EXTERN(sub_821B21D0); // LawnDialog::Resize
REX_EXTERN(__imp__sub_821B1F78); // LawnDialog::RemovedFromManager

namespace pvz::achievements {
namespace {
using guest::Read;
using guest::Write;
constexpr uint32_t kDialogId = 43;
constexpr uint32_t kLawnDialog = 0x820C0604;

struct Viewer {
  uint32_t manager = 0, dialog = 0;
  std::array<uint32_t, 2> arrows{};
  std::vector<rex::system::AchievementInfo> entries;
  size_t page = 0;
};
thread_local Viewer* viewer = nullptr;
thread_local uint64_t last_profile = 0;
thread_local size_t last_page = 0;

// DefaultPlayerInfo::profile_id survives a scene change and guest address reuse.
// Reserve zero for transitions with no current player.
uint64_t Profile(uint8_t* b, uint32_t app) {
  const auto player = Read(b, app + 0x9FC);
  return player ? uint64_t(Read(b, player + 0x2C)) + 1 : 0;
}

std::u16string Number(unsigned n) {
  const auto text = std::to_string(n);
  return {text.begin(), text.end()};
}

std::u16string Text(std::string_view source) {
  auto text = rex::string::to_utf16(source);
  if (RunningLanguage() == Language::Jp) {
    // Words missing from the original Japanese dialog fonts.
    for (const auto& [from, to] : std::array<std::pair<std::u16string_view, std::u16string_view>, 9>{{
        {u"枝葉", u"えだは"}, {u"栄養", u"えいよう"}, {u"肥料", u"ひりょう"},
        {u"邪悪", u"じゃあく"}, {u"凶暴", u"きょうぼう"}, {u"いっぺんに", u"まとめて"},
        {u"合計", u"ごうけい"}, {u"！", u"!"}, {u"？", u"?"}}}) {
      for (auto pos = text.find(from); pos != text.npos; pos = text.find(from, pos + to.size()))
        text.replace(pos, from.size(), to);
    }
    std::replace(text.begin(), text.end(), u'１', u'1');
    std::replace(text.begin(), text.end(), u'５', u'5');
  }
  std::replace(text.begin(), text.end(), u'\u00A0', u' ');
  return text;
}

std::u16string Page(const Viewer& v) {
  auto& manager = rex::system::kernel_state()->achievements();
  const auto& item = v.entries[v.page];
  const bool earned = manager.IsUnlocked(item.id);
  unsigned score = 0, total = 0, count = 0;
  for (const auto& entry : v.entries) {
    total += entry.gamerscore;
    if (manager.IsUnlocked(entry.id)) { score += entry.gamerscore; ++count; }
  }
  constexpr Localized locked{u"Locked", u"Gesperrt", u"Bloqueado", u"Bloqué", u"Bloccato", u"未解除"};
  constexpr Localized unlocked{u"Unlocked", u"Freigeschaltet", u"Desbloqueado", u"Débloqué", u"Sbloccato", u"解除"};
  const auto state = (earned ? unlocked : locked)(RunningLanguage());
  const auto& description = earned || item.unachieved_description.empty()
      ? item.description : item.unachieved_description;
  REXLOG_INFO("PvZ achievement page {}/{} id {} unlocked {} {}/{} {}/{}G", v.page + 1,
              v.entries.size(), item.id, earned, count, v.entries.size(), score, total);
  return Number(v.page + 1) + u"/" + Number(v.entries.size()) + u"     " +
      Number(score) + u"/" + Number(total) + u"G\n" + Text(item.label) + u"  " +
      Number(item.gamerscore) + u"G\n" + std::u16string(state) + u"\n" + Text(description);
}

// The guest owns the destination string. Reserve scratch above nested PPC frames.
void Assign(PPCContext& ctx, uint8_t* b, uint32_t dest, std::u16string_view text) {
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

void Setup(PPCContext& ctx, uint8_t* b, Viewer& v) {
  const auto d = v.dialog;
  GuestCall(ctx, b, sub_821B21D0, d, 140, 90, 520, 420);
  // Reserve the paging row when LawnDialog centers its wrapped body.
  Write(b, d + 0x178, Read(b, d + 0x178) + 56);
  constexpr std::array labels{
    Localized{u"Previous", u"Zurück", u"Anterior", u"Précédent", u"Indietro", u"前へ"},
    Localized{u"Next", u"Weiter", u"Siguiente", u"Suite", u"Avanti", u"次へ"}};
  for (size_t i = 0; i < labels.size(); ++i) {
    const auto temp = ctx.r1.u32 - 0x60;
    Write(b, temp + 0x14, 0);
    Write(b, temp + 0x18, 7);
    Write(b, temp + 4, 0);
    Assign(ctx, b, temp, labels[i](RunningLanguage()));
    auto& button = v.arrows[i];
    button = GuestCall(ctx, b, sub_82188F80, 1100 + i, d + 0xD4, d, temp);
    GuestCall(ctx, b, sub_821256C0, temp);
    GuestCall(ctx, b, sub_82188E20, button, 65 + 216*i, 265, 184, 46);
    GuestCall(ctx, b, sub_82493E10, d, button);
  }
}
}  // namespace

void Show(PPCContext& ctx, uint8_t* b, uint32_t app, uint32_t manager) {
  if (viewer) return;
  Viewer v{manager};
  v.entries = rex::system::kernel_state()->achievements().ListAchievements();
  if (v.entries.empty()) return;
  std::sort(v.entries.begin(), v.entries.end(), [](auto& a, auto& b) { return a.id < b.id; });
  const auto profile = Profile(b, app);
  if (profile && profile == last_profile && last_page < v.entries.size()) v.page = last_page;
  steps = 0;
  close_requested = false;
  viewer = &v;
  visible = true;
  NativeDialog(ctx, b, app, kDialogId, {PortText({u"Achievements"}, u"ACHIEVEMENTS"),
               Page(v), PortText({u"Back"}, u"BACK"), u""}, 3);
  last_profile = profile;
  last_page = v.page;
  visible = false;
  viewer = nullptr;
  REXLOG_INFO("PvZ achievement dialog closed");
}

void Update(PPCContext& ctx, uint8_t* b, uint32_t manager) {
  if (!viewer || manager != viewer->manager) return;
  auto& v = *viewer;
  if (v.dialog && !guest::LiveWidget(b, manager, v.dialog)) return;
  if (!v.dialog) {
    guest::VisitWidgets(b, manager, [&](uint32_t w) {
      if (Read(b, w) == kLawnDialog && Read(b, w + 0x6C) == kDialogId && b[w + 0x1A0])
        v.dialog = w;
      return !v.dialog;
    });
    if (!v.dialog) return;
    Setup(ctx, b, v);
  }
  if (close_requested.exchange(false)) {
    Write(b, v.dialog + 0x190, 1001);
    return;
  }
  if (const int delta = steps.exchange(0)) {
    const int count = int(v.entries.size());
    v.page = (int(v.page) + delta % count + count) % count;
    Assign(ctx, b, v.dialog + 0x128, Page(v));
  }
}

void Notify(PPCContext& ctx, uint8_t* b, uint32_t manager, uint32_t (*top_root)(uint32_t, uint8_t*)) {
  const auto app = Read(b, 0x82D0BC88);
  if (!app || Read(b, app + 0x36C) != manager || !notices.Pending(Profile(b, app))) return;
  if (viewer || net::IsSessionActive()) return;
  const auto root = top_root(manager, b);
  if (!root || Read(b, root) != layout::kBoard ||
      Read(b, app + 0x900) != root || layout::BoardApp(b, root) != app) return;
  const auto widget = Read(b, root + 0x1A0);
  if (!widget) return;
  const auto remaining = int32_t(Read(b, widget + 0x124));
  const auto pending = Read(b, widget + 0x434);
  const auto tutorial = int32_t(Read(b, root + 0x5620));
  const auto scene = layout::GameScene(b, app);
  if (rex::cvar::Query<bool>("pvz_input_trace")) {
    static thread_local unsigned tick = 0;
    if (tick++ % 120 == 0)
      REXLOG_INFO("PvZ achievement pending scene {} tutorial {} paused {} remaining {} queued {}",
                  scene, tutorial, layout::BoardPaused(b, root), remaining, pending);
  }
  if (scene != layout::kScenePlaying ||
      !CanDisplay(layout::BoardPaused(b, root), tutorial, remaining, pending)) return;
  const auto event = notices.Take();
  if (!event) return;
  const auto info = rex::system::kernel_state()->achievements().FindAchievement(event->id);
  if (!info) return;
  constexpr Localized unlocked{u"Unlocked", u"Freigeschaltet", u"Desbloqueado",
                               u"Débloqué", u"Sbloccato", u"実績解除"};
  auto text = std::u16string(unlocked(RunningLanguage())) + u": " + Text(info->label) +
              u"  " + Number(info->gamerscore) + u"G";
  // MessageWidget copies into a fixed 128-code-unit buffer, including the NUL.
  if (text.size() > 127) {
    text.resize(127);
    if (text.back() >= 0xD800 && text.back() <= 0xDBFF) text.pop_back();
  }
  const auto temp = ctx.r1.u32 - 0x60;
  Write(b, temp + 0x14, 0);
  Write(b, temp + 0x18, 7);
  Write(b, temp + 4, 0);
  Assign(ctx, b, temp, text);
  GuestCall(ctx, b, sub_821C59E0, widget, temp, 9);
  GuestCall(ctx, b, sub_821256C0, temp);
  // SOUND_CHIME from ExtractLoadingSoundsResources (821FD840).
  const auto sound = Read(b, 0x82D0A354);
  if (int32_t(sound) >= 0)
    GuestCall(ctx, b, rex::runtime::ResolveIndirectFunction(Read(b, Read(b, app) + 0xE0)), app, sound, 1, 0);
  REXLOG_INFO("PvZ achievement notice id {} time {} type {} ticks {} chime {}", event->id,
              event->time, Read(b, widget + 0x128), Read(b, widget + 0x124), int32_t(sound));
}

bool Pad(uint32_t button, uint32_t player) {
  if (!viewer || player != 0) return false;
  if (button == 0 || button == 2) --steps;
  else if (button == 1 || button == 3) ++steps;
  else if (button == 5 || button == 7) close_requested = true;
  else return false;
  return true;
}

bool Scroll(uint32_t root, int delta) {
  if (!viewer || !root || viewer->dialog != root) return false;
  steps += delta;
  return true;
}

bool Release(uint8_t* b, uint32_t button, uint32_t action) {
  if (!viewer || !button || action != 6) return false;
  for (size_t i = 0; i < viewer->arrows.size(); ++i) {
    if (button != viewer->arrows[i]) continue;
    if (b[button + 0x74] && !b[button + 0x72]) steps += i ? 1 : -1;
    b[button + 0x74] = 0;
    return true;
  }
  return false;
}

REX_HOOK_RAW(sub_821B1F78) {
  const auto d = ctx.r3.u32;
  if (viewer && viewer->dialog == d) {
    for (auto& button : viewer->arrows) {
      if (!button) continue;
      if (Read(base, button + 0x24) == d) GuestCall(ctx, base, sub_824930D0, d, button);
      GuestCall(ctx, base, sub_82187918, button, 1);
      button = 0;
    }
    viewer->dialog = 0;
    REXLOG_DEBUG("PvZ achievement buttons removed");
  }
  __imp__sub_821B1F78(ctx, base);
}
}  // namespace pvz::achievements
