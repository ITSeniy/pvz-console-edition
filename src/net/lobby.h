#pragma once
#include "net/lan_discovery.h"
#include "net/lockstep_session.h"

struct PPCContext;

namespace pvz::net {
enum class LobbyAction { Host, Join, Stun, Discover, StopDiscovery, Cancel, SteamInit,
                         SteamHost, SteamJoin, Invite };
struct LobbySettings {
  std::string name = "PvZ Host", address = "127.0.0.1:27015", relay, room, stun, steam_id;
  uint16_t port = kDefaultNetPort, bind = 0;
  int delay = 3, steam_delay = 3;
  bool use_relay = false;
};

enum class LobbyError { None, Connection, Lan, SteamId, Address, Room, Resolve, Stun };
struct LobbyView {
  LobbyError error = LobbyError::None;
  std::string local, mapped, persona;
  std::vector<LanGameInfo> games;
  uint64_t lobby_id = 0;
  uint16_t advertising = 0, mapped_port = 0;
  bool resolving = false, cancelling = false, probing = false, steam_ready = false;
  bool active = false, pending = false, host = false, steam = false, relayed = false;
  bool guest = false;
  int delay = 0;
  uint64_t seconds = 0;
  SessionStats stats;
};

// Called by the guest thread. A view is valid until the next PumpLobby.
void PostLobbyAction(LobbyAction action, const LobbySettings& settings = {});
const LobbyView& ReadLobby();
void PumpLobby(PPCContext& ctx, uint8_t* base);
bool TakeLobbySeed();
void StopLobby();
}
