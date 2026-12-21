#include "net/lobby.h"
#include "net/lobby_input.h"
#include "net/lobby_form.h"
#include "net/lobby_lookup.h"
#include "net/net_input_bridge.h"
#include "net/steam_loader.h"
#include <rex/logging.h>
#include <charconv>
#include <chrono>
#include <utility>
#include <vector>
#include <mutex>

namespace pvz::net {
namespace {
using Clock = std::chrono::steady_clock;
using A = LobbyAction;
struct Request { A action; LobbySettings settings; };
// Only shutdown can cross the game thread while an update owns the sockets.
std::mutex lifecycle;
bool stopped = false;
std::vector<Request> requests;

// Only the logical update thread touches sockets, lookup results and Steam.
// A lookup retains its own settings even if the user hides the menu.
struct Lobby {
  LobbyView view;
  LobbyLookup lookup;
  UdpSocket probe;
  Clock::time_point probe_expiry{};

  void ClearProbe() {
    probe.Close();
    view.mapped.clear();
    view.mapped_port = 0;
  }

  Request operation{};
  LanAdvertiser advertiser;
  LanDiscovery discovery;
  Clock::time_point started;
  bool waiting = false, visible = false, seed_pending = false;

  void Fail(LobbyError error, std::string_view detail) {
    view.error = error;
    REXLOG_WARN("PvZ lobby error {}: {}", int(error), detail);
  }

  void StartUdp(Endpoint endpoint) {
    const auto& s = operation.settings;
    const bool host = operation.action == A::Host;
    auto cfg = BuildSessionConfig(false);
    cfg.role = host ? NetRole::Host : NetRole::Client;
    if (host) {
      cfg.host_port = s.port;
      cfg.input_delay = uint8_t(s.delay);
    } else cfg.local_bind_port = s.bind;
    if (s.use_relay) {
      cfg.relay_endpoint = endpoint;
      cfg.relay_token = s.room;
    } else if (!host) cfg.remote_endpoint = endpoint;
    std::string reason;
    if (probe.IsOpen() && host && !s.use_relay && probe.LocalPort() == s.port &&
        Clock::now() < probe_expiry) {
      auto transport = std::make_unique<UdpNetTransport>(std::move(probe));
      waiting = StartSessionAsync(cfg, std::move(transport), &reason);
    } else {
      ClearProbe();
      waiting = StartSessionAsync(cfg, &reason);
    }
    if (!waiting) {
      ClearProbe();
      Fail(LobbyError::Connection, reason);
      return;
    }
    REXLOG_INFO("PvZ lobby {} waiting relay {}", host ? "host" : "client", s.use_relay);
    if (host && !s.use_relay) {
      std::string error;
      if (!advertiser.Start(s.port, s.name, GetDiscoveryPort(), &error))
        Fail(LobbyError::Lan, error);
    }
  }

  void Execute(Request request) {
    const auto action = request.action;
    if (action == A::StopDiscovery) { discovery.Stop(); return; }
    if (action == A::Cancel) {
      lookup.Cancel();
      ClearProbe();
      if (waiting) CancelPendingHandshake();
      waiting = false;
      advertiser.Stop();
      view.error = LobbyError::None;
      REXLOG_INFO("PvZ lobby cancelled");
      return;
    }
    if (action == A::Invite) { InviteSteamFriend(); return; }
    if (IsSessionActive() || IsHandshakePending() || lookup.Pending()) return;
    view.error = LobbyError::None;
    if (action != A::Host || request.settings.use_relay) ClearProbe();
    discovery.Stop();
    if (action == A::Discover) {
      view.games.clear();
      std::string reason;
      if (!discovery.Start(GetDiscoveryPort(), &reason)) Fail(LobbyError::Lan, reason);
      return;
    }
    if (action == A::SteamInit) {
      SteamLoader::Init(GetSteamAppIdCvar());
      auto* steam = SteamLoader::Api();
      view.steam_ready = steam != nullptr;
      if (steam) view.persona = steam->GetPersonaName() + " " + std::to_string(steam->GetSteamID());
      else REXLOG_WARN("PvZ Steam unavailable: {}", SteamLoader::LastError());
      return;
    }
    operation = std::move(request);
    const auto& s = operation.settings;
    if (action == A::SteamHost || action == A::SteamJoin) {
      uint64_t id = 0;
      if (action == A::SteamJoin) {
        const auto end = s.steam_id.data() + s.steam_id.size();
        const auto [ptr, ec] = std::from_chars(s.steam_id.data(), end, id);
        if (!id || ec != std::errc{} || ptr != end) {
          view.error = LobbyError::SteamId;
          return;
        }
      }
      std::string reason;
      waiting = StartSteamSessionAsync(action == A::SteamHost, id, uint8_t(s.steam_delay), &reason);
      if (!waiting) Fail(LobbyError::Connection, reason);
      return;
    }
    view.probing = action == A::Stun;
    if ((view.probing && !ValidEndpoint(s.stun)) ||
        (!view.probing && (s.use_relay ? !ValidEndpoint(s.relay) :
                           action == A::Join && !ValidEndpoint(s.address)))) {
      view.error = LobbyError::Address;
      return;
    }
    try {
      if (view.probing) {
        lookup.Start(s.stun, s.port);
      } else if (s.use_relay && s.room.empty()) {
        view.error = LobbyError::Room;
      } else if (action == A::Host && !s.use_relay) {
        StartUdp({});
      } else {
        lookup.Start(s.use_relay ? s.relay : s.address);
      }
    } catch (const std::exception& e) { Fail(view.probing ? LobbyError::Stun : LobbyError::Resolve, e.what()); }
  }

  void Update(PPCContext& ctx, uint8_t* base) {
    if (!visible || Clock::now() >= probe_expiry) ClearProbe();
    if (auto result = lookup.Poll()) {
      if (!result->error.empty()) Fail(view.probing ? LobbyError::Stun : LobbyError::Resolve, result->error);
      else if (view.probing) {
        if (visible) {
          probe = std::move(result->probe);
          view.mapped = FormatEndpoint(result->endpoint);
          view.mapped_port = probe.LocalPort();
          probe_expiry = Clock::now() + std::chrono::seconds(25);
        }
      } else StartUdp(result->endpoint);
    }
    if (waiting) {
      PollPendingHandshake(ctx, base);
      if (IsHandshakePending()) {
        if (advertiser.IsRunning()) advertiser.Tick();
      } else {
        waiting = false;
        ClearProbe();
        advertiser.Stop();
        seed_pending = IsSessionActive();
        if (!seed_pending) Fail(LobbyError::Connection, LastSessionError());
      }
    }
    if (discovery.IsRunning()) view.games = discovery.Poll(0);
    const bool active = IsSessionActive();
    if (active && !view.active) started = Clock::now();
    if (!active && view.active && visible) SetLobbyVisible(false);
    view.active = active;
    if (!visible) return;
    if (active && lobby_modal) SetLobbyVisible(false);
    view.resolving = lookup.Pending();
    view.cancelling = view.resolving && lookup.Cancelled();
    view.pending = IsHandshakePending();
    view.advertising = advertiser.IsRunning() ? advertiser.AnnouncePort() : 0;
    view.host = GetSessionRole() == NetRole::Host;
    view.steam = GetSessionTransportLabel() == "steam-sdr";
    view.relayed = GetSessionRelayed();
    view.lobby_id = view.pending && view.steam ? GetPendingSteamLobbyId() : 0;
    if (active) {
      view.stats = GetSessionStats();
      view.guest = IsClientProfileOverridden();
      view.delay = GetSessionInputDelay();
      view.seconds = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - started).count();
    }
  }
};
Lobby lobby;
}  // namespace

void PostLobbyAction(LobbyAction action, const LobbySettings& settings) {
  requests.push_back({action, settings});
}

const LobbyView& ReadLobby() { return lobby.view; }

void PumpLobby(PPCContext& ctx, uint8_t* base) {
  const bool showing = lobby_visible.load();
  if (!showing && !lobby.visible && !lobby.waiting && !lobby.lookup.Pending() &&
      !lobby.view.active && !IsSessionActive() && requests.empty()) return;
  std::lock_guard lock(lifecycle);
  if (stopped) return;
  if (showing != lobby.visible) {
    lobby.visible = showing;
    REXLOG_INFO("PvZ lobby visible {}", showing);
    if (showing && IsSessionActive()) {
      // A release may arrive while input is captured. Terminate any drag on
      // both machines via the normal synchronized mouse stream.
      CaptureLocalMouseEvent({MouseEventKind::Cancel, {}, 0, false, 0, MouseCancelReason::ModeChanged});
    } else if (showing) {
      auto local = LocalIpv4();
      lobby.view.local = local ? FormatEndpoint(*local) : "-";
      if (local) lobby.view.local.resize(lobby.view.local.rfind(':'));
    }
  }
  for (auto& command : requests) lobby.Execute(std::move(command));
  requests.clear();
  if (!showing && lobby.discovery.IsRunning()) lobby.discovery.Stop();
  lobby.Update(ctx, base);
}

bool TakeLobbySeed() { return std::exchange(lobby.seed_pending, false); }

void StopLobby() {
  std::lock_guard lock(lifecycle);
  stopped = true;
  lobby.lookup.Cancel();
  lobby.ClearProbe();
  lobby.advertiser.Stop();
  lobby.discovery.Stop();
}
}  // namespace pvz::net
