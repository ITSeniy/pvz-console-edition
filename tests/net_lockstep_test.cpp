#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "guest_layout.h"
#include "net/lockstep_session.h"
#include "net/net_protocol.h"
#include "net/state_hash.h"
#include "net/udp_socket.h"

namespace {

using namespace pvz::net;

void Require(bool cond, const char* msg) {
  if (!cond) throw std::runtime_error(msg);
}

void WriteBe32(std::vector<uint8_t>& mem, uint32_t addr, uint32_t v) {
  mem[addr] = static_cast<uint8_t>((v >> 24) & 0xFF);
  mem[addr + 1] = static_cast<uint8_t>((v >> 16) & 0xFF);
  mem[addr + 2] = static_cast<uint8_t>((v >> 8) & 0xFF);
  mem[addr + 3] = static_cast<uint8_t>(v & 0xFF);
}

void TestProtocolRoundTrip() {
  {
    PktTickInput pkt{};
    pkt.base_tick = 40;
    pkt.inputs.resize(6);
    for (auto& ti : pkt.inputs) ti.mouse_events.resize(16);
    for (size_t overhead : {0, 261}) {
      auto window = pkt;
      size_t end = 46;
      while (!window.inputs.empty()) {
        size_t remaining = 0;
        auto bytes = SerializeTickInput(window, overhead, &remaining);
        PktTickInput out{};
        Require(bytes.size() + overhead <= kMaxUdpPacketBytes, "Tick payload fits transport");
        Require(DeserializeTickInput(bytes, &out) && !out.inputs.empty() &&
                out.base_tick + out.inputs.size() == end && out.inputs.back().mouse_events.size() == 16,
                "Contiguous complete ticks survive packet splitting");
        Require(remaining < window.inputs.size() && remaining + 40 == out.base_tick, "Resend prefix");
        end = out.base_tick;
        window.inputs.resize(remaining);
      }
      Require(end == 40, "Full resend window survives");
    }
    std::vector<NetMouseEvent> queue;
    for (unsigned i = 0; i < 16; ++i) QueueMouseInput(queue, {.x_bits = i});
    QueueMouseInput(queue, {.kind = uint8_t(pvz::MouseEventKind::Button)});
    Require(queue.size() == 16 && queue[14].x_bits == 15 && !queue.back().flags, "Keep release");
  }
  std::array<uint8_t, 32> sha{};
  Require(ParseHexSha256("27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea",
                         &sha),
          "ParseHexSha256 valid");
  Require(!ParseHexSha256("short", &sha), "ParseHexSha256 rejects short");

  // PKT_HELLO
  {
    PktHello in{kNetProtocolVersion, sha, 0x12345678u, 0x3u};
    const auto bytes = SerializeHello(in);
    PacketType type{};
    Require(DeserializeHeader(bytes, &type) && type == PacketType::Hello, "Hello header");
    PktHello out{};
    Require(DeserializeHello(bytes, &out) && out == in, "Hello round-trip");
    Require(!DeserializeHello(std::span<const uint8_t>(bytes.data(), bytes.size() - 1), &out),
            "Hello rejects truncated");
    auto bad_magic = bytes;
    bad_magic[0] ^= 0xFF;
    Require(!DeserializeHello(bad_magic, &out), "Hello rejects bad magic");
    auto trailing = bytes;
    trailing.push_back(0);
    Require(!DeserializeHello(trailing, &out), "Hello rejects trailing byte");
  }

  // PKT_WELCOME
  {
    PktWelcome in{kNetProtocolVersion, sha, 42u, 1792195200u, 3u, 10u, 1u, 1u, 1u};
    const auto bytes = SerializeWelcome(in);
    PacketType type{};
    Require(DeserializeHeader(bytes, &type) && type == PacketType::Welcome, "Welcome header");
    PktWelcome out{};
    Require(DeserializeWelcome(bytes, &out) && out == in, "Welcome round-trip");
    Require(!DeserializeWelcome(std::span<const uint8_t>(bytes.data(), 10), &out),
            "Welcome rejects truncated");
  }

  // PKT_TICK_INPUT (gamepad + mouse events)
  {
    PktTickInput in{};
    in.player_slot = 0;
    in.ack_tick = 99;
    in.base_tick = 100;
    for (uint32_t i = 0; i < 4; ++i) {
      NetTickInput ti{};
      ti.tick = 100 + i;
      ti.gamepad = NetGamepadState{static_cast<uint16_t>(0x1000u + i), 128, 255, -12000, 12000,
                                   300, -400};
      ti.flags = NetTickInput::kFlagPcCursorMode;
      if (i == 1) {
        pvz::MouseInputEvent ev1{pvz::MouseEventKind::Button, pvz::Point{412.5f, 299.25f}, 1,
                                 true};
        pvz::MouseInputEvent ev2{pvz::MouseEventKind::Wheel, pvz::Point{412.5f, 299.25f}};
        ev2.delta = 120;
        ti.mouse_events.push_back(ToNetMouseEvent(ev1));
        ti.mouse_events.push_back(ToNetMouseEvent(ev2));
      }
      in.inputs.push_back(std::move(ti));
    }
    const auto bytes = SerializeTickInput(in);
    PacketType type{};
    Require(DeserializeHeader(bytes, &type) && type == PacketType::TickInput, "TickInput header");
    PktTickInput out{};
    Require(DeserializeTickInput(bytes, &out) && out == in, "TickInput round-trip");

    // Verify exact float round-trip in MouseInputEvent
    const auto m = FromNetMouseEvent(out.inputs[1].mouse_events[0]);
    Require(m.kind == pvz::MouseEventKind::Button && m.point.has_value() && m.point->x == 412.5f &&
                m.point->y == 299.25f && m.click == 1 && m.down,
            "MouseInputEvent exact round-trip");

    // Corrupt slot / oversized count
    auto bad_slot = bytes;
    bad_slot[5] = 2;
    Require(!DeserializeTickInput(bad_slot, &out), "TickInput rejects player_slot=2");
    auto bad_count = bytes;
    bad_count[14] = 9;
    Require(!DeserializeTickInput(bad_count, &out), "TickInput rejects count>6");
    Require(!DeserializeTickInput(std::span<const uint8_t>(bytes.data(), bytes.size() - 2), &out),
            "TickInput rejects truncated");
  }

  // PKT_STATE_HASH, PING, PONG, BYE
  {
    const PktStateHash h{1234u, 0xCAFEBABEDEADBEEFull};
    const auto hb = SerializeStateHash(h);
    PktStateHash ho{};
    Require(DeserializeStateHash(hb, &ho) && ho == h, "StateHash round-trip");

    const PktPing ping{7u, 9876543210ull};
    const auto pb = SerializePing(ping);
    PktPing po{};
    Require(DeserializePing(pb, &po) && po == ping, "Ping round-trip");

    const PktPong pong{7u, 9876543210ull};
    const auto pob = SerializePong(pong);
    PktPong poo{};
    Require(DeserializePong(pob, &poo) && poo == pong, "Pong round-trip");

    const PktBye bye{2u};
    const auto bb = SerializeBye(bye);
    PktBye bo{};
    Require(DeserializeBye(bb, &bo) && bo == bye, "Bye round-trip");
  }
}

void TestUdpSocketLoopback() {
  const auto ep = ParseEndpoint("127.0.0.1:27015");
  Require(ep.has_value() && ep->port == 27015 && ep->ip[0] == 127 && ep->ip[3] == 1,
          "ParseEndpoint valid");
  Require(FormatEndpoint(*ep) == "127.0.0.1:27015", "FormatEndpoint");
  Require(!ParseEndpoint("127.0.0.1:0").has_value(), "ParseEndpoint rejects port 0");
  Require(!ParseEndpoint("999.0.0.1:27015").has_value(), "ParseEndpoint rejects bad octet");

  UdpSocket a, b;
  std::string err;
  Require(a.Bind(0, &err), "Socket A bind");
  Require(b.Bind(0, &err), "Socket B bind");
  Require(a.LocalPort() != 0 && b.LocalPort() != 0, "Ephemeral ports assigned");

  const Endpoint b_ep{{127, 0, 0, 1}, b.LocalPort()};
  const std::array<uint8_t, 6> payload{'P', 'V', 'Z', 'U', 'D', 'P'};
  Require(a.SendTo(b_ep, payload, &err), "Socket A SendTo B");
  Require(b.PollReadable(500), "Socket B PollReadable");

  std::array<uint8_t, 64> rx{};
  Endpoint from{};
  const int n = b.RecvFrom(rx, &from, &err);
  Require(n == static_cast<int>(payload.size()), "Socket B RecvFrom length");
  Require(std::memcmp(rx.data(), payload.data(), payload.size()) == 0, "Socket B payload match");
  Require(from.port == a.LocalPort(), "Socket B sender port");
}

void TestLockstepSessionAndLossMasking() {
  std::array<uint8_t, 32> sha{};
  ParseHexSha256("27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea", &sha);

  LockstepSession host, client;
  SessionConfig hcfg{};
  hcfg.role = NetRole::Host;
  hcfg.host_port = 0;  // ephemeral
  hcfg.xex_sha256 = sha;
  hcfg.session_seed = 777u;
  hcfg.clock_epoch = 1700000000u;
  hcfg.input_delay = 3;
  hcfg.hash_interval = 1;
  hcfg.unlock_flags = 1;
  hcfg.disconnect_timeout_ms = 2000;

  std::string err;
  Require(host.Start(hcfg, &err), "Host start");

  SessionConfig ccfg = hcfg;
  ccfg.role = NetRole::Client;
  ccfg.remote_endpoint = Endpoint{{127, 0, 0, 1}, host.LocalPort()};
  ccfg.unlock_flags = 3;  // intentional mismatch to test warning flag
  Require(client.Start(ccfg, &err), "Client start");

  std::atomic<bool> host_ok{false};
  std::thread host_handshake([&] { host_ok = host.WaitForHandshake(3000); });
  const bool client_ok = client.WaitForHandshake(3000);
  host_handshake.join();
  Require(host_ok && client_ok, "Handshake succeeded");
  Require(client.SessionSeed() == 777u && client.ClockEpoch() == 1700000000u,
          "Client adopted host seed/epoch");
  Require(host.UnlockFlagsMismatch() && client.UnlockFlagsMismatch(),
          "Unlock flags mismatch flagged");

  // Run 25 ticks; drop 3 consecutive outgoing packets from Host at tick 6 to verify
  // the redundancy window (K=6) masks packet loss without desync.
  std::atomic<bool> host_ticks_ok{true};
  std::atomic<bool> client_ticks_ok{true};

  std::thread t_host([&] {
    for (uint32_t tick = 0; tick < 25; ++tick) {
      if (tick == 6) host.SetDropNextOutgoingTickPackets(3);
      NetGamepadState pad{};
      pad.buttons = static_cast<uint16_t>(0x1000u + tick);
      if (!host.BeginTick(tick, pad, {}, NetTickInput::kFlagPcCursorMode)) {
        host_ticks_ok = false;
        return;
      }
      if (tick >= 3) {
        if (host.CurrentInput(0).gamepad.buttons != static_cast<uint16_t>(0x1000u + tick - 3) ||
            host.CurrentInput(1).gamepad.buttons != static_cast<uint16_t>(0x2000u + tick - 3)) {
          host_ticks_ok = false;
          return;
        }
      }
      host.EndTick(tick, 0xABCDEF0000000000ull + tick);
    }
  });

  std::thread t_client([&] {
    for (uint32_t tick = 0; tick < 25; ++tick) {
      NetGamepadState pad{};
      pad.buttons = static_cast<uint16_t>(0x2000u + tick);
      if (!client.BeginTick(tick, pad, {}, NetTickInput::kFlagPcCursorMode)) {
        client_ticks_ok = false;
        return;
      }
      if (tick >= 3) {
        if (client.CurrentInput(0).gamepad.buttons != static_cast<uint16_t>(0x1000u + tick - 3) ||
            client.CurrentInput(1).gamepad.buttons != static_cast<uint16_t>(0x2000u + tick - 3)) {
          client_ticks_ok = false;
          return;
        }
      }
      client.EndTick(tick, 0xABCDEF0000000000ull + tick);
    }
  });

  t_host.join();
  t_client.join();
  Require(host_ticks_ok && client_ticks_ok, "25 ticks with 3 dropped packets succeeded");
  Require(host.Stats().desync_count == 0 && client.Stats().desync_count == 0, "Zero desyncs");

  Require(host.NextTick() == 25 && client.NextTick() == 25, "Independent session clock");
  // Trigger desync on tick 25 by feeding mismatched hash + verify desync callback & dump.
  std::atomic<bool> desync_triggered{false};
  const auto dump_path =
      (std::filesystem::temp_directory_path() / "pvz_net_desync_unit_test.json").string();
  std::filesystem::remove(dump_path);

  host.SetDesyncCallback([&](uint32_t tick, uint64_t lh, uint64_t rh) {
    if (tick == 25 && lh != rh) {
      desync_triggered = true;
      std::vector<uint8_t> dummy(0x40000, 0);
      WriteNetDesyncDump(dummy.data(), tick, lh, rh, dump_path, dummy.size(), 0x10000, 0x11000);
    }
  });

  std::thread t_host_d([&] {
    Require(host.BeginTick(25, {}, {}, 1), "Host tick 25");
    host.EndTick(25, 0x1111111111111111ull);
  });
  std::thread t_client_d([&] {
    Require(client.BeginTick(25, {}, {}, 1), "Client tick 25");
    client.EndTick(25, 0x2222222222222222ull);
  });
  t_host_d.join();
  t_client_d.join();

  for (int i = 0; i < 20 && !desync_triggered.load(); ++i) {
    host.PollOnce(10);
    client.PollOnce(10);
  }
  Require(desync_triggered.load(), "Desync callback fired");
  Require(host.State() == SessionState::Desynced && host.Stats().desync_count >= 1,
          "Host transitioned to Desynced");
  Require(std::filesystem::exists(dump_path) && std::filesystem::file_size(dump_path) > 32,
          "Desync diagnostic dump written");
  std::filesystem::remove(dump_path);

  host.Shutdown();
  client.Shutdown();
  Require(host.Start(hcfg, &err), "Restart host");
  ccfg.remote_endpoint.port = host.LocalPort();
  Require(client.Start(ccfg, &err), "Restart client");
  std::thread again([&] { host_ok = host.WaitForHandshake(3000); });
  bool joined = client.WaitForHandshake(3000);
  again.join();
  Require(joined && host_ok && host.NextTick() == 0 && client.NextTick() == 0, "Session tick reset");
  for (int i = 0; i < 10; ++i) {
    Require(host.BeginTick(host.NextTick(), {}, {}, 1), "Restart host tick");
    Require(client.BeginTick(client.NextTick(), {}, {}, 1), "Restart client tick");
    host.EndTick(host.CurrentTick(), 42);
    client.EndTick(client.CurrentTick(), 42);
  }
  client.Shutdown();
  Require(!host.BeginTick(host.NextTick(), {}, {}, 1) &&
          host.State() == SessionState::Disconnected, "Queued BYE overrides buffered input");
  host.Shutdown();
}

// A real UDP socket on loopback with deterministic loss, delay and reordering.
// Each instance is accessed only by the thread running its session.
class ImpairedUdp final : public INetTransport {
  using Clock = std::chrono::steady_clock;
  struct Pending { Clock::time_point due; std::vector<uint8_t> bytes; };
  std::vector<Pending> pending;
  unsigned sequence = 0;
 public:
  UdpNetTransport udp;
  int lose_profile = 0;
  int lose_welcome = 0;
  bool jitter = false;
  bool IsOpen() const override { return udp.IsOpen(); }
  void Close() override { udp.Close(); }
  std::string TransportLabel() const override { return "test-udp"; }
  void OnHandshakeAccepted() override { udp.OnHandshakeAccepted(); }
  bool IsReadyToSend() const override { return udp.IsReadyToSend(); }
  uint16_t LocalPort() const override { return udp.LocalPort(); }
  bool Send(std::span<const uint8_t> bytes, std::string* err) override {
    PacketType type{};
    if (DeserializeHeader(bytes, &type)) {
      if (type == PacketType::HostUnlockSnapshot && lose_profile > 0) { --lose_profile; return true; }
      if (type == PacketType::Welcome && lose_welcome > 0) { --lose_welcome; return true; }
    }
    return udp.Send(bytes, err);
  }
  bool PollReadable(int ms) const override {
    if (!pending.empty() && pending.front().due <= Clock::now()) return true;
    return udp.PollReadable(ms);
  }
  int Recv(std::span<uint8_t> dst, std::string* err) override {
    if (!jitter) return udp.Recv(dst, err);
    for (int i = 0; i < 32; ++i) {
      const auto n = udp.Recv(dst, err);
      if (n <= 0) break;
      pending.push_back({Clock::now() + std::chrono::milliseconds(++sequence % 3 ? 2 : 11),
                         {dst.begin(), dst.begin() + n}});
    }
    const auto now = Clock::now();
    for (auto it = pending.begin(); it != pending.end(); ++it) {
      if (it->due > now) continue;
      const int n = int(it->bytes.size());
      std::memcpy(dst.data(), it->bytes.data(), n);
      pending.erase(it);
      return n;
    }
    return 0;
  }
};

void TestBurstLoss(bool lose_profile) {
  LockstepSession host, client;
  SessionConfig cfg;
  cfg.role = NetRole::Host;
  cfg.input_delay = 16;
  cfg.disconnect_timeout_ms = 900;
  cfg.hash_interval = 1;
  auto link = std::make_unique<ImpairedUdp>();
  Require(link->udp.Open(true, 0, {}), "test host bind");
  link->lose_profile = lose_profile ? 2 : 0;
  link->lose_welcome = 1;
  link->jitter = true;
  Require(host.Start(cfg, std::move(link)), "start impaired host");
  cfg.role = NetRole::Client;
  cfg.remote_endpoint = {{127,0,0,1}, host.LocalPort()};
  Require(client.Start(cfg), "start impaired client");
  int snapshots = 0;
  client.SetUnlockSnapshotCallback([&](const auto&) { ++snapshots; });
  const auto pump = [&](auto ready) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!ready() && std::chrono::steady_clock::now() < end) {
      host.PollOnce(1);
      client.PollOnce(1);
    }
    return ready();
  };
  Require(pump([&] { return client.State() == SessionState::Playing; }), "recover lost welcome");
  if (lose_profile) {
    PktHostUnlockSnapshot snap;
    snap.has_profile_blocks = 1;
    snap.chunk_data.resize(2038, 77);
    snap.chunk_data[0] = 123;
    Require(host.SendHostUnlockSnapshot(snap), "send lossy profile");
    Require(pump([&] { return client.HasReceivedHostUnlockSnapshot(); }), "recover missing profile chunk");
    Require(client.HostUnlockSnapshot().chunk_data == snap.chunk_data && snapshots == 1,
            "profile delivered intact exactly once");
    return;
  }
  auto run = [](LockstepSession& side, int slot) {
    for (uint32_t t = 0; t < 340; ++t) {
      if (t == 5 || t == 271) side.SetDropNextOutgoingTickPackets(10);
      NetGamepadState pad{};
      pad.buttons = uint16_t(1000 * (slot + 1) + t);
      if (!side.BeginTick(t, pad, {}, 1)) return false;
      if (t >= 16 && (side.CurrentInput(0).gamepad.buttons != 1000 + t - 16 ||
                      side.CurrentInput(1).gamepad.buttons != 2000 + t - 16)) return false;
      side.EndTick(t, t + 42);
    }
    return true;
  };
  bool result = false;
  std::thread peer([&] { result = run(client, 1); });
  const bool local = run(host, 0);
  peer.join();
  Require(result && local, "recover burst longer than input redundancy window");
  Require(host.Stats().hashes_checked > 300 && client.Stats().hashes_checked > 300 &&
          !host.Stats().desync_count && !client.Stats().desync_count, "hashes under jitter");
}

void TestPendingHandshakeTimeout() {
  UdpSocket silent;
  std::string err;
  Require(silent.Bind(0, &err), "Local silent endpoint");
  SessionConfig cfg{};
  cfg.role = NetRole::Client;
  cfg.remote_endpoint = {{127, 0, 0, 1}, silent.LocalPort()};
  cfg.handshake_timeout_ms = 10;
  LockstepSession client;
  Require(client.Start(cfg, &err), "Pending handshake");
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  client.PollOnce(0);
  Require(client.State() == SessionState::Disconnected, "Nonblocking handshake timeout");
  client.Shutdown();
}

void TestDisconnectTimeout() {
  std::array<uint8_t, 32> sha{};
  LockstepSession host, client;
  SessionConfig hcfg{};
  hcfg.role = NetRole::Host;
  hcfg.host_port = 0;
  hcfg.xex_sha256 = sha;
  hcfg.input_delay = 1;
  hcfg.disconnect_timeout_ms = 120;
  Require(host.Start(hcfg), "Timeout test host start");

  SessionConfig ccfg = hcfg;
  ccfg.role = NetRole::Client;
  ccfg.remote_endpoint = Endpoint{{127, 0, 0, 1}, host.LocalPort()};
  Require(client.Start(ccfg), "Timeout test client start");

  std::thread th([&] { host.WaitForHandshake(2000); });
  Require(client.WaitForHandshake(2000), "Timeout test handshake");
  th.join();

  // Close client silently without sending PKT_BYE (just let host stall on tick 1).
  Require(host.BeginTick(0, {}, {}, 1), "Host tick 0 (preseeded)");
  // Tick 1 requires remote tick 1 which never arrives.
  const bool ok = host.BeginTick(1, {}, {}, 1);
  Require(!ok && host.State() == SessionState::Disconnected, "Host timed out cleanly");
  client.Shutdown();
}

void TestStateHashDeterminismAndSensitivity() {
  std::vector<uint8_t> mem(0x80000, 0);
  constexpr uint32_t kAppGlobal = 0x10000;
  constexpr uint32_t kRng = 0x11000;
  constexpr uint32_t kApp = 0x14000;
  constexpr uint32_t kBoard = 0x20000;
  constexpr uint32_t kPlants = 0x30000;
  constexpr uint32_t kZombies = 0x38000;
  constexpr uint32_t kCtrl1 = 0x40000;
  constexpr uint32_t kCtrl2 = 0x41000;

  WriteBe32(mem, kAppGlobal, kApp);
  WriteBe32(mem, kApp + 0x900, kBoard);
  WriteBe32(mem, kApp + 0x9CC, pvz::layout::kModeVersus);
  WriteBe32(mem, kApp + 0x9D0, pvz::layout::kScenePlaying);
  WriteBe32(mem, kRng + 0x9C0, 5);
  WriteBe32(mem, kRng + 0x000, 0x12345678u);

  WriteBe32(mem, kBoard, pvz::layout::kBoard);
  mem[kBoard + 0x1D9] = 0;
  WriteBe32(mem, kBoard + 0x55F4, 150);  // sun
  WriteBe32(mem, kBoard + 0x55F8, 75);   // sun_p2
  WriteBe32(mem, kBoard + 0x1B0, kCtrl1);
  WriteBe32(mem, kBoard + 0x1B4, kCtrl2);

  // Plant pool: 1 live plant
  WriteBe32(mem, kBoard + 0x114, kPlants);
  WriteBe32(mem, kBoard + 0x114 + 4, 1);
  WriteBe32(mem, kBoard + 0x114 + 8, 4);
  WriteBe32(mem, kBoard + 0x114 + 16, 1);
  WriteBe32(mem, kBoard + 0x114 + 20, 2);
  WriteBe32(mem, kPlants + 0x16C - 4, 0x00010000u);
  WriteBe32(mem, kPlants + 0x40, 1);           // type
  WriteBe32(mem, kPlants + 0x24, 100);         // x
  WriteBe32(mem, kPlants + 0x28, 200);         // y
  WriteBe32(mem, kPlants + 0x5C, 300);         // health

  // Zombie pool: 1 live zombie
  WriteBe32(mem, kBoard + 0xF8, kZombies);
  WriteBe32(mem, kBoard + 0xF8 + 4, 1);
  WriteBe32(mem, kBoard + 0xF8 + 8, 4);
  WriteBe32(mem, kBoard + 0xF8 + 16, 1);
  WriteBe32(mem, kBoard + 0xF8 + 20, 2);
  WriteBe32(mem, kZombies + 0x184 - 4, 0x00010000u);
  WriteBe32(mem, kZombies + 0x48, std::bit_cast<uint32_t>(550.0f));

  // GamepadControls P1 / P2
  WriteBe32(mem, kCtrl1 + 0xA0, 0);
  WriteBe32(mem, kCtrl1 + 0x58, std::bit_cast<uint32_t>(320.0f));
  WriteBe32(mem, kCtrl1 + 0xBC, 2);
  WriteBe32(mem, kCtrl2 + 0xA0, 1);
  WriteBe32(mem, kCtrl2 + 0x58, std::bit_cast<uint32_t>(640.0f));

  const auto base_hash = ComputeNetStateHashBounded(mem.data(), mem.size(), kAppGlobal, kRng);
  Require(base_hash != 0, "Hash non-zero");
  Require(ComputeNetStateHashBounded(mem.data(), mem.size(), kAppGlobal, kRng) == base_hash,
          "Hash deterministic");

  auto check_sensitive = [&](uint32_t addr, uint32_t mutated, const char* label) {
    const uint32_t saved = (uint32_t(mem[addr]) << 24) | (uint32_t(mem[addr + 1]) << 16) |
                           (uint32_t(mem[addr + 2]) << 8) | uint32_t(mem[addr + 3]);
    WriteBe32(mem, addr, mutated);
    const auto h = ComputeNetStateHashBounded(mem.data(), mem.size(), kAppGlobal, kRng);
    WriteBe32(mem, addr, saved);
    Require(h != base_hash, label);
  };

  check_sensitive(kBoard + 0x55F4, 151, "Sensitive to sun");
  check_sensitive(kBoard + 0x55F8, 76, "Sensitive to sun_p2");
  check_sensitive(kRng + 0x000, 0x12345679u, "Sensitive to RNG");
  check_sensitive(kPlants + 0x24, 101, "Sensitive to plant x");
  check_sensitive(kZombies + 0x48, std::bit_cast<uint32_t>(551.0f), "Sensitive to zombie x");
  check_sensitive(kCtrl1 + 0x58, std::bit_cast<uint32_t>(321.0f), "Sensitive to P1 cursor_x");
  check_sensitive(kCtrl2 + 0x58, std::bit_cast<uint32_t>(641.0f), "Sensitive to P2 cursor_x");
  check_sensitive(kCtrl1 + 0xBC, 3, "Sensitive to selected_packet");
}

}  // namespace

int main() {
  try {
    TestProtocolRoundTrip();
    TestUdpSocketLoopback();
    TestLockstepSessionAndLossMasking();
    TestPendingHandshakeTimeout();
    TestDisconnectTimeout();
    TestBurstLoss(false);
    TestBurstLoss(true);
    TestStateHashDeterminismAndSensitivity();
    std::puts(
        "net_lockstep_test: protocol, udp_socket, lockstep loss-masking, desync dump, timeout and "
        "state_hash checks passed");
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "net_lockstep_test FAILED: %s\n", e.what());
    return 1;
  }
}
