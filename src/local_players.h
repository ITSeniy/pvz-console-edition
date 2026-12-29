#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

namespace pvz {
// Device numbers follow the input system's enumeration for this match.
inline constexpr std::array<std::string_view, 7> kLocalLayouts{
    "auto", "mouse_pad1", "pad1_mouse", "pad1_pad2", "pad2_pad1", "mouse_pad2", "pad2_mouse"};

// Stable physical IDs survive re-enumeration and disconnection. Never promote
// the other player when a controller is unplugged.
class LocalPlayers {
 public:
  using Key = uint64_t;
  static constexpr Key none = 0, mouse = std::numeric_limits<Key>::max();
  // T38 dual-mouse: second physical mouse (or the same mouse owned by player 2
  // after the first mouse is taken). Key slot; never auto-promotes on unplug.
  static constexpr Key mouse2 = std::numeric_limits<Key>::max() - 1;
  static constexpr bool IsMouse(Key key) { return key == mouse || key == mouse2; }
  static constexpr Key NetworkPad(unsigned slot) { return 0x4E45545041440000ULL + slot; }

  // A peer owns its slot regardless of which device it used to join. Its
  // mouse may replace its virtual pad, never a physical pad or another peer.
  bool ObserveNetworkDevice(unsigned slot, bool pointer) {
    if (slot > 1) return false;
    const auto key = pointer ? (slot ? mouse2 : mouse) : NetworkPad(slot);
    if (!active_) return true;
    auto& owner = players_[slot];
    if (owner == key) return true;
    if (owner && owner != NetworkPad(slot)) return false;
    if (User(key) >= 0) return false;
    owner = key;
    return true;
  }
  void Reset() { active_ = false; players_ = {}; adventure_pad_ = none; last_ = none; }
  // Adventure has no lobby. Separate physical pads before polling START,
  // while keeping solo mouse/keyboard ownership until a second pad joins.
  void PrepareAdventure(Key first) {
    if (!active_ && !adventure_pad_ && first && !IsMouse(first)) adventure_pad_ = first;
  }
  bool WaitingPad(Key key) const {
    return !active_ && adventure_pad_ && key && !IsMouse(key) && key != adventure_pad_;
  }
  bool JoinAdventure(Key key) {
    if (!WaitingPad(key)) return false;
    Begin(adventure_pad_);
    return Observe(key) == 1;
  }
  // With a mouse on the lawn the first pad is still polled as P1 for
  // solo handover. Only START makes it a second player.
  bool JoinMouseAdventure(Key key) {
    if (active_ || !key || IsMouse(key)) return false;
    Begin(mouse);
    return Observe(key) == 1;
  }
  void Begin(Key first) { active_ = true; players_ = {first ? first : mouse, none}; }
  // Resolve both slots together. A missing device leaves automatic assignment
  // intact, including the last pad which operated the main menu.
  bool BeginConfigured(std::string_view layout, const std::array<Key, 2>& pads, bool mouse_enabled) {
    if (active_ || layout == "auto") return false;
    const auto device = [&](std::string_view name) {
      if (name == "mouse" && mouse_enabled) return mouse;
      if (name == "pad1") return pads[0];
      if (name == "pad2") return pads[1];
      return none;
    };
    const auto split = layout.find('_');
    if (split == layout.npos) return false;
    const auto first = device(layout.substr(0, split)), second = device(layout.substr(split + 1));
    if (!first || !second || first == second) return false;
    Begin(first);
    players_[1] = second;
    return true;
  }
  bool Active() const { return active_; }
  int User(Key key) const {
    for (int i = 0; i < 2; ++i) if (key && players_[i] == key) return i;
    return -1;
  }
  int Observe(Key key) {
    last_ = key;
    if (!active_) return 0;
    if (const auto user = User(key); user >= 0) return user;
    if (!players_[1] && key && key != players_[0]) { players_[1] = key; return 1; }
    return -1;
  }
  // T38: player 2's mouse joins on first input when slot 1 is free. Never
  // steals slot 0 from another device.
  int ObserveMouse2() {
    if (!active_) return 1;
    if (const auto user = User(mouse2); user >= 0) return user;
    if (!players_[1] && players_[0] != mouse2) { players_[1] = mouse2; return 1; }
    return -1;
  }
  bool Accepts(int user, Key key) const {
    if (user < 0 || user > 1 || !key) return false;
    if (!active_) return user == (WaitingPad(key) ? 1 : 0);
    return players_[user] ? players_[user] == key : user == 1 && key != players_[0];
  }
  Key FirstDevice() const { return last_; }
  Key Player(int user) const { return players_[user]; }
 private:
  bool active_ = false;
  std::array<Key, 2> players_{};
  Key last_ = none;
  Key adventure_pad_ = none;
};
}
