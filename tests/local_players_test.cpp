#include "local_players.h"
#include <cstdlib>
#include <iostream>
void check(bool x) { if (!x) std::exit(1); }
int main() {
  pvz::LocalPlayers players;
  constexpr auto mouse = pvz::LocalPlayers::mouse;
  // Pad arriving second can start the game and become P1.
  players.Observe(22); players.Begin(players.FirstDevice());
  check(players.Accepts(0, 22) && !players.Accepts(0, 11));
  check(players.Observe(11) == 1 && players.User(11) == 1);
  check(!players.Accepts(1, mouse) && players.Observe(mouse) == -1);
  // Repeated enumeration/neutral polls and disconnects leave ownership intact.
  check(players.User(22) == 0 && players.User(11) == 1);
  check(!players.Accepts(0, 11) && !players.Accepts(1, 33));
  players.Reset(); players.Begin(mouse);
  check(players.User(mouse) == 0 && players.Accepts(1, 11));
  check(players.Observe(11) == 1 && !players.Accepts(1, 22));
  players.Reset(); players.Observe(11); players.Begin(11);
  check(players.Observe(mouse) == 1 && players.User(mouse) == 1);
  check(!players.Accepts(0, mouse) && !players.Accepts(1, 22));
  players.Reset();
  check(players.Accepts(0, mouse) && players.Accepts(0, 22) && !players.Accepts(1, 22));
  // Adventure preserves the pad that opened the board, including when it
  // was enumerated second. Mouse and keyboard stay available before START.
  players.PrepareAdventure(22);
  players.PrepareAdventure(11);
  check(!players.Active() && players.Accepts(0, mouse) && players.Accepts(0, 22));
  check(!players.Accepts(0, 11) && players.Accepts(1, 11));
  check(!players.JoinAdventure(mouse) && !players.JoinAdventure(22));
  check(players.JoinAdventure(11) && players.Active());
  check(players.User(22) == 0 && players.User(11) == 1 && !players.Accepts(1, 33));
  players.Reset();
  check(!players.WaitingPad(11) && players.Accepts(0, 11) && !players.Accepts(1, 11));
  check(!players.JoinMouseAdventure(mouse) && !players.JoinMouseAdventure(0));
  check(players.JoinMouseAdventure(11) && players.Accepts(0, mouse));
  check(!players.Accepts(0, 11) && players.Accepts(1, 11));
  check(!players.JoinMouseAdventure(22) && !players.Accepts(1, 22));
  players.Reset();
  check(!players.FirstDevice() && players.Accepts(0, 11));
  players.Observe(22);
  check(!players.BeginConfigured("pad1_pad2", {11, 0}, true));
  check(!players.BeginConfigured("pad1_mouse", {11, 22}, false));
  check(!players.BeginConfigured("pad1_pad1", {11, 22}, true));
  check(!players.BeginConfigured("auto", {11, 22}, true));
  check(!players.Active() && players.FirstDevice() == 22);
  for (auto layout : pvz::kLocalLayouts) {
    if (layout == "auto") continue;
    players.Reset();
    check(players.BeginConfigured(layout, {11, 22}, true));
    check(players.Accepts(0, layout.starts_with("mouse") ? mouse : layout.starts_with("pad1") ? 11 : 22));
    check(players.Accepts(1, layout.ends_with("mouse") ? mouse : layout.ends_with("pad1") ? 11 : 22));
    check(!players.BeginConfigured("pad1_mouse", {33, 44}, true));
    check(!players.Accepts(0, 33) && !players.Accepts(1, 44));
  }
  // T38 dual-mouse: player 2 can join with the second mouse slot when slot 1 is free;
  // it never steals slot 1 from an existing gamepad or slot 0 from player 1's mouse.
  players.Reset(); players.Begin(mouse);
  check(players.Observe(22) == 1);
  const auto mouse2 = pvz::LocalPlayers::mouse2;
  check(players.ObserveMouse2() == -1 && players.User(mouse2) == -1);
  players.Reset(); players.Begin(mouse);
  check(players.ObserveMouse2() == 1 && players.User(mouse2) == 1);
  check(players.ObserveMouse2() == 1);
  check(pvz::LocalPlayers::IsMouse(players.Player(0)) && pvz::LocalPlayers::IsMouse(players.Player(1)));
  check(!pvz::LocalPlayers::IsMouse(0) && !pvz::LocalPlayers::IsMouse(22));
  check(!players.Accepts(1, 11));
  players.Reset(); players.Begin(pvz::LocalPlayers::NetworkPad(0));
  check(players.ObserveNetworkDevice(1, false));
  check(players.ObserveNetworkDevice(1, true) && players.User(mouse2) == 1);
  check(players.ObserveNetworkDevice(0, true) && players.User(mouse) == 0);
  check(!players.ObserveNetworkDevice(0, false) && players.User(mouse) == 0);
  check(!players.ObserveNetworkDevice(2, true));
  players.Reset(); players.Begin(11); players.Observe(22);
  check(!players.ObserveNetworkDevice(0, true) && !players.ObserveNetworkDevice(1, true));
  std::cout << "First press, two pads, mixed input, retained identity and dual-mouse passed\n";
}
