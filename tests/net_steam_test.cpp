#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <deque>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "net/lockstep_session.h"
#include "net/net_protocol.h"
#include "net/steam_loader.h"
#include "net/steam_transport.h"

namespace {

using namespace pvz::net;

void Require(bool cond, const char* msg) {
  if (!cond) throw std::runtime_error(msg);
}

struct MockLobby {
  uint64_t lobby_id = 0;
  uint64_t owner_steam_id = 0;
  std::unordered_map<std::string, std::string> data;
};

struct MockConnection {
  uint32_t host_conn = 0;
  uint32_t client_conn = 0;
  uint64_t host_steam_id = 0;
  uint64_t client_steam_id = 0;
  bool accepted = false;
  bool closed = false;
  std::deque<std::vector<uint8_t>> host_rx;
  std::deque<std::vector<uint8_t>> client_rx;
};

struct MockSteamNetwork {
  uint64_t next_lobby_id = 0x0186000000000100ull;
  uint32_t next_listen_socket = 1;
  uint32_t next_conn = 100;
  std::unordered_map<uint64_t, MockLobby> lobbies;
  std::vector<std::shared_ptr<MockConnection>> connections;
};

class MockSteamApi final : public ISteamApi {
 public:
  MockSteamApi(MockSteamNetwork* net, uint64_t steam_id, std::string persona)
      : net_(net), steam_id_(steam_id), persona_(std::move(persona)) {}

  bool Init(uint32_t, std::string*) override {
    initialized_ = true;
    return true;
  }
  void Shutdown() override { initialized_ = false; }
  bool IsInitialized() const override { return initialized_; }

  void RunCallbacks(SteamEvents* out_events) override {
    if (!out_events) return;
    *out_events = std::move(pending_events_);
    pending_events_ = {};
  }

  uint64_t GetSteamID() override { return steam_id_; }
  std::string GetPersonaName() override { return persona_; }
  void ActivateGameOverlayInviteDialog(uint64_t lobby_id) override {
    last_invite_lobby_ = lobby_id;
  }

  uint64_t CreateLobby(SteamLobbyType, int) override {
    const uint64_t id = net_->next_lobby_id++;
    net_->lobbies[id] = MockLobby{id, steam_id_, {}};
    pending_events_.lobby_created.push_back(SteamLobbyCreatedEvent{1, id, id});
    return id;
  }

  uint64_t JoinLobby(uint64_t lobby_id) override {
    const auto it = net_->lobbies.find(lobby_id);
    if (it == net_->lobbies.end()) {
      pending_events_.lobby_entered.push_back(SteamLobbyEnterEvent{lobby_id, 2, 1});
      return 1;
    }
    pending_events_.lobby_entered.push_back(SteamLobbyEnterEvent{lobby_id, 1, 1});
    return 1;
  }

  void LeaveLobby(uint64_t lobby_id) override {
    left_lobbies_.push_back(lobby_id);
  }

  uint64_t GetLobbyOwner(uint64_t lobby_id) override {
    const auto it = net_->lobbies.find(lobby_id);
    return (it != net_->lobbies.end()) ? it->second.owner_steam_id : 0;
  }

  bool SetLobbyData(uint64_t lobby_id, const char* key, const char* value) override {
    auto it = net_->lobbies.find(lobby_id);
    if (it == net_->lobbies.end()) return false;
    it->second.data[key] = value;
    return true;
  }

  std::string GetLobbyData(uint64_t lobby_id, const char* key) override {
    const auto it = net_->lobbies.find(lobby_id);
    if (it == net_->lobbies.end()) return {};
    const auto dit = it->second.data.find(key);
    return (dit != it->second.data.end()) ? dit->second : std::string{};
  }

  void InitRelayNetworkAccess() override { relay_init_called_ = true; }

  uint32_t CreateListenSocketP2P(int) override { return listener_ = net_->next_listen_socket++; }

  uint32_t ConnectP2P(uint64_t remote_steam_id, int) override {
    auto c = std::make_shared<MockConnection>();
    c->host_conn = net_->next_conn++;
    c->client_conn = net_->next_conn++;
    c->host_steam_id = remote_steam_id;
    c->client_steam_id = steam_id_;
    net_->connections.push_back(c);

    if (peer_api_ && peer_api_->steam_id_ == remote_steam_id) {
      peer_api_->pending_events_.conn_status.push_back(SteamConnectionStatusEvent{
          c->host_conn, steam_id_, SteamConnectionState::Connecting, SteamConnectionState::None, 0, peer_api_->listener_});
    }
    return c->client_conn;
  }

  int AcceptConnection(uint32_t conn) override {
    for (auto& c : net_->connections) {
      if (c->host_conn == conn) {
        c->accepted = true;
        pending_events_.conn_status.push_back(SteamConnectionStatusEvent{
            c->host_conn, c->client_steam_id, SteamConnectionState::Connected,
            SteamConnectionState::Connecting, 0});
        if (peer_api_) {
          peer_api_->pending_events_.conn_status.push_back(SteamConnectionStatusEvent{
              c->client_conn, c->host_steam_id, SteamConnectionState::Connected,
              SteamConnectionState::Connecting, 0});
        }
        return 1;
      }
    }
    return 2;
  }

  bool CloseConnection(uint32_t conn, int, const char*, bool) override {
    for (auto& c : net_->connections) {
      if (c->host_conn == conn || c->client_conn == conn) {
        c->closed = true;
        return true;
      }
    }
    return false;
  }

  bool CloseListenSocket(uint32_t) override { return true; }

  int SendMessageToConnection(uint32_t conn, std::span<const uint8_t> data, int) override {
    for (auto& c : net_->connections) {
      if (c->closed) continue;
      if (c->host_conn == conn) {
        c->client_rx.emplace_back(data.begin(), data.end());
        return 1;
      }
      if (c->client_conn == conn) {
        c->host_rx.emplace_back(data.begin(), data.end());
        return 1;
      }
    }
    return 2;
  }

  int ReceiveMessageOnConnection(uint32_t conn, std::span<uint8_t> out_buffer) override {
    for (auto& c : net_->connections) {
      std::deque<std::vector<uint8_t>>* q = nullptr;
      if (c->host_conn == conn) q = &c->host_rx;
      else if (c->client_conn == conn) q = &c->client_rx;
      if (!q) continue;
      if (q->empty()) return 0;
      const auto& front = q->front();
      const size_t n = std::min(out_buffer.size(), front.size());
      std::memcpy(out_buffer.data(), front.data(), n);
      q->pop_front();
      return static_cast<int>(n);
    }
    return -1;
  }

  SteamEvents& Pending() { return pending_events_; }
  void SetPeer(MockSteamApi* peer) { peer_api_ = peer; }

  uint32_t listener_ = 0;
  bool relay_init_called_ = false;
  uint64_t last_invite_lobby_ = 0;
  std::vector<uint64_t> left_lobbies_;

 private:
  MockSteamNetwork* net_ = nullptr;
  MockSteamApi* peer_api_ = nullptr;
  uint64_t steam_id_ = 0;
  std::string persona_;
  bool initialized_ = false;
  SteamEvents pending_events_{};
};

void TestMissingDllGracefulDegradation() {
  DynamicSteamApi steam;
  std::string err;
  if (steam.Init(0, &err)) {
    // When a real steam_api64.dll + steam_appid.txt + running Steam client are
    // present next to the test binary, verify live C-ABI init and clean shutdown.
    std::puts("Steam runtime initialized");
    Require(steam.IsInitialized(), "Steam must report initialized on success");
    Require(steam.GetSteamID() != 0, "Live SteamID64 must be non-zero");
    steam.Shutdown();
    Require(!steam.IsInitialized(), "Steam must report uninitialized after Shutdown");
  } else {
    std::printf("Steam runtime unavailable: %s\n", err.c_str());
    Require(!steam.IsInitialized(), "Steam must remain uninitialized");
    Require(!err.empty(), "Error message must explain missing Steam library");
  }
}

void TestSteamTransportLobbyAndDatagrams() {
  MockSteamNetwork net;
  MockSteamApi host_api(&net, 0x0110000100000001ull, "HostPlayer");
  MockSteamApi client_api(&net, 0x0110000100000002ull, "ClientPlayer");
  host_api.SetPeer(&client_api);
  client_api.SetPeer(&host_api);
  Require(host_api.Init(0, nullptr) && client_api.Init(0, nullptr), "MockSteamApi init");

  SteamTransportConfig hcfg{};
  hcfg.is_host = true;
  SteamNetTransport host_t(&host_api, hcfg);
  std::string err;
  Require(host_t.Open(&err), "Host SteamNetTransport Open");
  host_t.Tick();
  Require(host_t.LobbyId() != 0, "Host lobby created");
  Require(host_t.TransportLabel() == "steam-sdr", "TransportLabel is steam-sdr");
  Require(host_t.StatusText() == "Waiting for friend...", "Host status text");

  SteamTransportConfig ccfg{};
  ccfg.is_host = false;
  ccfg.target_lobby_id = host_t.LobbyId();
  SteamNetTransport client_t(&client_api, ccfg);
  host_api.Pending().conn_status.push_back({99, 0, SteamConnectionState::ClosedByPeer});
  host_api.Pending().conn_status.push_back({98, 0, SteamConnectionState::Connected});
  host_t.Tick();
  Require(host_t.IsOpen() && !host_t.IsReadyToSend(), "stale Steam connections ignored");
  Require(client_t.Open(&err), "Client SteamNetTransport Open");
  client_api.Pending().lobby_entered.push_back(client_api.Pending().lobby_entered.front());
  client_api.Pending().lobby_entered.push_back({ccfg.target_lobby_id + 1, 2});

  for (int i = 0; i < 10 && (!host_t.IsReadyToSend() || !client_t.IsReadyToSend()); ++i) {
    client_t.Tick();
    host_t.Tick();
  }
  Require(host_t.IsReadyToSend() && client_t.IsReadyToSend(), "Both Steam P2P peers connected");

  Require(net.connections.size() == 1, "duplicate lobby entry cannot open a second connection");
  const std::vector<uint8_t> ping{'P', 'V', 'Z', 1, 2, 3};
  Require(client_t.Send(ping, &err), "Client sends datagram");
  Require(host_t.PollReadable(0), "Host sees readable datagram");
  std::array<uint8_t, 64> rx{};
  const int n = host_t.Recv(rx, &err);
  Require(n == static_cast<int>(ping.size()), "Host received exact byte count");
  Require(std::equal(ping.begin(), ping.end(), rx.begin()), "Host payload matches");

  Require(client_t.Send(ping), "send full packet");
  Require(host_t.Recv(std::span(rx).first(3), &err) < 0 && host_t.IsReadyToSend(),
          "short buffer must never receive a truncated packet");
  for (int i = 0; i < 300; ++i) Require(client_t.Send(ping), "queue messages");
  for (int i = 0; i < 10; ++i) host_t.Tick();
  Require(!net.connections.front()->host_rx.empty(), "bound the receive queue");
  for (int i = 0; i < 300; ++i) Require(host_t.Recv(rx) == int(ping.size()), "drain burst");
  const uint64_t created_lobby = host_t.LobbyId();
  host_api.Pending().conn_status.push_back(
      {net.connections.front()->host_conn, 0, SteamConnectionState::ProblemDetectedLocally});
  host_t.Tick();
  Require(!host_t.IsOpen() && host_t.HasFailed(), "disconnect active Steam peer");
  host_t.Close();
  client_t.Close();
  Require(!host_api.left_lobbies_.empty() && host_api.left_lobbies_.back() == created_lobby,
          "Host left lobby on Close");

  // Cancel a request before a callback. Deliver its completion during the next Open.
  Require(host_t.Open(), "open pending lobby");
  const auto cancelled = host_api.Pending().lobby_created.back().lobby_id;
  host_t.Close();
  Require(host_t.Open(), "reopen host");
  const auto expected = host_api.Pending().lobby_created.back().lobby_id;
  std::reverse(host_api.Pending().lobby_created.begin(), host_api.Pending().lobby_created.end());
  host_t.Tick();
  Require(host_t.LobbyId() == expected && host_api.left_lobbies_.back() == cancelled,
          "late cancelled lobby released without replacing active lobby");
  SteamTransportConfig direct{};
  direct.target_host_steam_id = host_api.GetSteamID();
  SteamNetTransport second(&client_api, direct);
  Require(second.Open(), "direct SteamID connection");
  client_api.Pending().lobby_entered.push_back({created_lobby, 1});
  for (int i = 0; i < 5; ++i) {
    host_t.Tick();
    second.Tick();
  }
  Require(second.IsReadyToSend() && host_t.IsReadyToSend() && net.connections.size() == 2,
          "second match ignores previous lobby entry");
  Require(second.Send(ping) && host_t.Recv(rx) == int(ping.size()), "new match datagram");
  Require(host_t.Open() && net.connections.back()->closed, "reopen closes previous connection");
  host_t.Close();
}

void TestLockstepSessionOverSteamSdr() {
  MockSteamNetwork net;
  MockSteamApi host_api(&net, 0x0110000100000011ull, "Host");
  MockSteamApi client_api(&net, 0x0110000100000022ull, "Client");
  host_api.SetPeer(&client_api);
  client_api.SetPeer(&host_api);
  Require(host_api.Init(0, nullptr) && client_api.Init(0, nullptr), "MockSteamApi init");

  SteamTransportConfig hcfg{};
  hcfg.is_host = true;
  auto host_t = std::make_unique<SteamNetTransport>(&host_api, hcfg);
  std::string err;
  Require(host_t->Open(&err), "Host transport open");
  host_t->Tick();
  const uint64_t lobby_id = host_t->LobbyId();
  Require(lobby_id != 0, "Lobby ID assigned");

  SteamTransportConfig ccfg{};
  ccfg.is_host = false;
  ccfg.target_lobby_id = lobby_id;
  auto client_t = std::make_unique<SteamNetTransport>(&client_api, ccfg);
  Require(client_t->Open(&err), "Client transport open");

  std::array<uint8_t, 32> sha{};
  Require(ParseHexSha256("27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea",
                         &sha),
          "ParseHexSha256");

  SessionConfig h_scfg{};
  h_scfg.role = NetRole::Host;
  h_scfg.xex_sha256 = sha;
  h_scfg.session_seed = 777u;
  h_scfg.clock_epoch = 1792195200u;
  h_scfg.input_delay = 2u;
  h_scfg.hash_interval = 1u;

  SessionConfig c_scfg{};
  c_scfg.role = NetRole::Client;
  c_scfg.xex_sha256 = sha;
  c_scfg.input_delay = 2u;
  c_scfg.hash_interval = 1u;

  LockstepSession host, client;
  Require(host.Start(h_scfg, std::move(host_t), &err), "Host session Start");
  Require(client.Start(c_scfg, std::move(client_t), &err), "Client session Start");
  Require(host.TransportLabel() == "steam-sdr" && client.TransportLabel() == "steam-sdr",
          "Session transport label is steam-sdr");

  for (int i = 0;
       i < 50 && (host.State() != SessionState::Playing || client.State() != SessionState::Playing);
       ++i) {
    client.PollOnce(0);
    host.PollOnce(0);
  }
  Require(host.State() == SessionState::Playing && client.State() == SessionState::Playing,
          "Lockstep handshake completed over Steam SDR");
  Require(client.SessionSeed() == 777u, "SessionSeed synced");

  // HostUnlockSnapshot over Steam SDR
  PktHostUnlockSnapshot snap{};
  snap.full_version = 1;
  snap.has_profile_blocks = 1;
  snap.chunk_data.assign(2010u, 0x5Au);
  Require(host.SendHostUnlockSnapshot(snap), "Host sends unlock snapshot");
  for (int i = 0; i < 20 && !client.HasReceivedHostUnlockSnapshot(); ++i) {
    client.PollOnce(0);
  }
  Require(client.HasReceivedHostUnlockSnapshot(), "Client received unlock snapshot");
  Require(client.HostUnlockSnapshot().chunk_data == snap.chunk_data,
          "Unlock snapshot payload matches");

  // 100 ticks of dual-mouse + gamepad inputs + STATE_HASH verification
  std::atomic<bool> stop{false};
  for (uint32_t t = 0; t < 100; ++t) {
    NetGamepadState hpad{static_cast<uint16_t>(t & 0xFFFFu), 0, 0, 100, -100, 0, 0};
    NetGamepadState cpad{static_cast<uint16_t>((t * 3u) & 0xFFFFu), 0, 0, -200, 200, 0, 0};
    std::vector<NetMouseEvent> hmouse{
        ToNetMouseEvent(pvz::MouseInputEvent{pvz::MouseEventKind::Move,
                                             pvz::Point{100.0f + float(t), 200.0f}})};
    std::vector<NetMouseEvent> cmouse{
        ToNetMouseEvent(pvz::MouseInputEvent{pvz::MouseEventKind::Move,
                                             pvz::Point{300.0f + float(t), 400.0f}})};

    // Note: in-process single-thread test pumps both peers:
    // Pre-send by calling BeginTick when remote already has future input, or pump in 2 steps:
    Require(host.BeginTick(t, hpad, hmouse, NetTickInput::kFlagPcCursorMode, &stop),
            "Host BeginTick");
    Require(client.BeginTick(t, cpad, cmouse, NetTickInput::kFlagPcCursorMode, &stop),
            "Client BeginTick");

    if (t >= 2) {
      Require(host.CurrentInput(1).mouse_events.size() == 1u &&
                  client.CurrentInput(1).mouse_events.size() == 1u,
              "Dual-mouse slot 1 synchronized on both peers");
    }

    const uint64_t tick_hash = 0xCAFE000000000000ull ^ static_cast<uint64_t>(t);
    host.EndTick(t, tick_hash);
    client.EndTick(t, tick_hash);
  }
  host.PollOnce(0);
  client.PollOnce(0);

  Require(host.Stats().desync_count == 0 && client.Stats().desync_count == 0,
          "Zero desyncs over 100 ticks");
  Require(host.Stats().hashes_checked == 100 && client.Stats().hashes_checked == 100,
          "All 100 STATE_HASHes verified");

  // Desync detection at tick 100
  Require(host.BeginTick(100, NetGamepadState{}, {}, 0, &stop), "Host tick 100");
  Require(client.BeginTick(100, NetGamepadState{}, {}, 0, &stop), "Client tick 100");
  host.EndTick(100, 0x1111111111111111ull);
  client.EndTick(100, 0x2222222222222222ull);
  host.PollOnce(0);
  client.PollOnce(0);
  Require(host.Stats().desync_count == 1 && client.Stats().desync_count == 1,
          "Desync detected on both peers");
  Require(host.State() == SessionState::Desynced && client.State() == SessionState::Desynced,
          "Both sessions transitioned to Desynced");

  host.Shutdown();
  client.Shutdown();
  Require(host.State() == SessionState::Disconnected &&
              client.State() == SessionState::Disconnected,
          "Clean shutdown");
}

}  // namespace

int main(int argc, char** argv) try {
  if (argc == 3 && std::strcmp(argv[1], "+connect_lobby") == 0) {
    Require(ExtractConnectLobbyFromCommandLine() == argv[2], "Steam lobby from process arguments");
    return 0;
  }
  TestMissingDllGracefulDegradation();
  TestSteamTransportLobbyAndDatagrams();
  TestLockstepSessionOverSteamSdr();
  return 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "net_steam_test: %s\n", e.what());
  return 1;
}
