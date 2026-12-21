// T38 unit tests: LAN discovery serialization + loopback discovery flow,
// STUN binding request/response round trip, UDP punch on loopback, and the
// HostUnlockSnapshot packet. Exits non-zero on the first failed check.
#include <array>
#include <cstring>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "net/lan_discovery.h"
#include "net/lobby_lookup.h"
#include "net/lobby_form.h"
#include "net/lobby_text.h"
#include "import_text.h"
#include "net/nat_traversal.h"
#include "net/net_protocol.h"
#include "net/net_transport.h"
#include "net/profile_data.h"
#include "net/udp_socket.h"

namespace {

int failures = 0;

void Check(bool cond, std::string_view what) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %.*s\n", int(what.size()), what.data());
    ++failures;
  }
}

void TestLanSerialization() {
  const auto announce = pvz::net::SerializeLanAnnounce(4242, "test game");
  pvz::net::LanGameInfo info{};
  Check(pvz::net::ParseLanAnnounce(announce, &info), "announce parses");
  Check(info.game_port == 4242, "announce game port");
  Check(info.name == "test game", "announce name");

  const auto probe = pvz::net::SerializeLanProbe();
  Check(pvz::net::ParseLanProbe(probe), "probe parses");
  Check(!pvz::net::ParseLanAnnounce(probe, &info), "probe is not an announce");
  Check(!pvz::net::ParseLanProbe(announce), "announce is not a probe");

  // Foreign magic and truncated input are rejected.
  auto bad = announce;
  bad[0] ^= 0xFF;
  Check(!pvz::net::ParseLanAnnounce(bad, &info), "bad magic rejected");
  Check(!pvz::net::ParseLanAnnounce(std::span<const uint8_t>(announce.data(), 4), &info),
        "truncated rejected");

  // Long names are clamped, not rejected.
  const auto long_name = pvz::net::SerializeLanAnnounce(1, std::string(200, 'x'));
  Check(pvz::net::ParseLanAnnounce(long_name, &info) && info.name.size() == 60,
        "long name clamped to 60 bytes");
}

void TestLanLoopback() {
  pvz::net::LanAdvertiser advertiser;
  std::string error;
  Check(advertiser.Start(5555, "loopback host", 0, &error), "advertiser binds: " + error);
  pvz::net::LanDiscovery discovery;
  uint16_t client_port = 0;
  {
    // Bind the discovery socket on a distinct ephemeral port.
    pvz::net::UdpSocket temp;
    Check(temp.Bind(0, &error), "temp bind");
    client_port = temp.LocalPort();
  }
  Check(discovery.Start(client_port + 1, &error), "discovery binds: " + error);

  pvz::net::Endpoint host{};
  host.ip = {127, 0, 0, 1};
  host.port = advertiser.AnnouncePort();
  Check(discovery.SendProbe(host, &error), "probe sent: " + error);
  advertiser.Tick();  // answers the probe

  const auto games = discovery.Poll(500);
  Check(!games.empty(), "discovery heard the host");
  if (!games.empty()) {
    Check(games[0].game_port == 5555, "discovered game port");
    Check(games[0].name == "loopback host", "discovered game name");
  }
  advertiser.Stop();
  Check(discovery.Start(0, &error) && discovery.Poll(0).empty(), "refresh forgets stale games");
}

void TestLobbyForm() {
  using namespace pvz::net;
  Check(labels::Plain("<A>[x]{y}") == u"?A??x??y?", "peer text cannot insert guest glyphs or markup");
  Check(labels::Plain("remote", 3) == u"rem...", "bounded lobby text");
  for (auto language : {pvz::Language::En, pvz::Language::De, pvz::Language::Es, pvz::Language::Fr,
                        pvz::Language::It, pvz::Language::Jp}) {
    for (auto label : {labels::kNetwork, labels::kAddress, labels::kRoom, labels::kCode, labels::kRefresh,
                       labels::kBind, labels::kReplace, labels::kInvalid, labels::kNoPaste, labels::kReturnToMenu, labels::kProfileError,
                       labels::kShortcuts, pvz::setup::kEdition, pvz::setup::kChoose, pvz::setup::kWrite})
      Check(!label.In(language).empty(), "missing UI translation");
    Check(labels::kReturnToMenu.In(language).size() <= 238 && labels::kProfileError.In(language).size() <= 238,
          "profile notice fits native dialog");
  }
  LobbySettings settings;
  Check(SetField(settings, Field::Port, "65535"), "maximum host port");
  for (auto value : {"65536", "0", "12a", "-1", ""})
    Check(!SetField(settings, Field::Port, value) && settings.port == 65535, "reject invalid port");
  Check(SetField(settings, Field::Bind, "0"), "automatic bind");
  Check(SetField(settings, Field::Steam, "76561198000000000"), "Steam ID");
  Check(!SetField(settings, Field::Steam, "18446744073709551616"), "overflowing ID");
  Check(!SetField(settings, Field::Room, std::string(32, 'a')), "room limit");
  Check(SetField(settings, Field::Relay, "server.example:27115"), "relay endpoint");
  for (auto value : {"localhost", ":80", "abc:0", "server:70000", "a b:80", "a:5:4"})
    Check(!SetField(settings, Field::Address, value), "malformed address");
}

void TestLobbyLookup() {
  using namespace std::chrono_literals;
  pvz::net::LobbyLookup lookup;
  auto finish = [&]() -> std::optional<pvz::net::LobbyLookup::Result> {
    const auto deadline = std::chrono::steady_clock::now() + 1s;
    while (lookup.Pending() && std::chrono::steady_clock::now() < deadline) {
      if (auto result = lookup.Poll()) return result;
      std::this_thread::sleep_for(1ms);
    }
    Check(!lookup.Pending(), "lookup completed before deadline");
    return std::nullopt;
  };

  pvz::net::UdpSocket silent;
  std::string error;
  Check(silent.Bind(0, &error), "silent local STUN socket");
  const auto addr = "127.0.0.1:" + std::to_string(silent.LocalPort());
  Check(lookup.Start(addr, 0), "start background probe");
  Check(silent.PollReadable(1000), "probe reached loopback socket");
  Check(!lookup.Poll() && lookup.Pending(), "poll does not wait for STUN timeout");
  Check(!lookup.Start(addr), "no overlapping lookup");
  lookup.Cancel();
  Check(!finish(), "cancelled probe produces no session");
  Check(lookup.Start(addr), "reuse worker after cancel");
  const auto resolved = finish();
  Check(resolved && resolved->error.empty() && resolved->endpoint.port == silent.LocalPort(),
        "direct endpoint resolved");
  Check(lookup.Start("bad-port:0"), "dispatch invalid endpoint");
  const auto invalid = finish();
  Check(invalid && !invalid->error.empty() && !invalid->endpoint.IsValid(), "return lookup error");
  Check(lookup.Start(addr), "dispatch cancellable result");
  lookup.Cancel();
  Check(!finish(), "cancel discards result even after resolve");
}

void TestStunRoundTrip() {
  // Self-hosted STUN: a socket that answers Binding Requests with a correct
  // XOR-MAPPED-ADDRESS response (the loopback source).
  std::array<uint8_t, 12> txid{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  const auto request = pvz::net::BuildStunBindingRequest(txid);
  Check(request.size() == 20, "binding request is 20 bytes");

  pvz::net::UdpSocket server;
  std::string error;
  Check(server.Bind(0, &error), "stun server binds");
  const uint16_t server_port = server.LocalPort();

  pvz::net::UdpSocket client;
  Check(client.Bind(0, &error), "stun client binds");
  const uint16_t client_port = client.LocalPort();

  client.Close();
  // Fake server thread: reads the request, replies with XOR-MAPPED-ADDRESS.
  std::thread responder([client_port, &server] {
    std::array<uint8_t, 256> buf{};
    pvz::net::Endpoint from{};
    for (int i = 0; i < 50; ++i) {
      const int n = server.RecvFrom(buf, &from);
      if (n >= 20) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    // Build a Binding Success Response with XOR-MAPPED-ADDRESS echoing the
    // transaction id of the received request (RFC 5389 requires the response
    // to carry the same txid as the request).
    std::vector<uint8_t> resp{0x01, 0x01, 0x00, 0x0C};
    resp.push_back(0x21); resp.push_back(0x12); resp.push_back(0xA4); resp.push_back(0x42);
    for (int i = 0; i < 12; ++i) resp.push_back(buf[8 + i]);  // txid echo
    // Attribute: XOR-MAPPED-ADDRESS, family 0x01, port, ip (4 bytes).
    resp.push_back(0x00); resp.push_back(0x20);  // type
    resp.push_back(0x00); resp.push_back(0x08);  // length
    resp.push_back(0x00); resp.push_back(0x01);  // reserved + family
    const uint32_t cookie = pvz::net::kStunMagicCookie;
    const uint16_t port_x = static_cast<uint16_t>(client_port ^ (cookie >> 16));
    resp.push_back(static_cast<uint8_t>(port_x >> 8));
    resp.push_back(static_cast<uint8_t>(port_x));
    resp.push_back(static_cast<uint8_t>((127u) ^ static_cast<uint8_t>(cookie >> 24)));
    resp.push_back(static_cast<uint8_t>((0u) ^ static_cast<uint8_t>(cookie >> 16)));
    resp.push_back(static_cast<uint8_t>((0u) ^ static_cast<uint8_t>(cookie >> 8)));
    resp.push_back(static_cast<uint8_t>((1u) ^ static_cast<uint8_t>(cookie)));
    pvz::net::Endpoint dst{};
    dst.ip = {127, 0, 0, 1};
    dst.port = client_port;
    // A reply with a valid transaction but the wrong source, an old reply
    // and a malformed datagram must all be ignored.
    pvz::net::UdpSocket unrelated;
    unrelated.Bind(0);
    resp.back() ^= 1;
    unrelated.SendTo(dst, resp);
    resp[8] ^= 1;
    server.SendTo(dst, resp);
    resp[8] ^= 1;
    resp.push_back(0);
    server.SendTo(dst, resp);
    resp.pop_back();
    resp.back() ^= 1;
    server.SendTo(dst, resp);
  });

  pvz::net::Endpoint stun_server{};
  stun_server.ip = {127, 0, 0, 1};
  stun_server.port = server_port;
  pvz::net::LobbyLookup lookup;
  Check(lookup.Start(pvz::net::FormatEndpoint(stun_server), client_port), "start F9 probe");
  responder.join();
  std::optional<pvz::net::LobbyLookup::Result> result;
  while (lookup.Pending() && !(result = lookup.Poll()))
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  Check(result && result->error.empty(), "F9 STUN succeeded");
  if (result && result->error.empty()) {
    Check(result->endpoint == pvz::net::Endpoint{{127, 0, 0, 1}, client_port}, "correct STUN reply");
    Check(!client.Bind(client_port), "another host cannot steal the probe port");
    Check(client.Bind(0), "bind joining peer");
    const auto hello = pvz::net::SerializeHello({});
    Check(client.SendTo(result->endpoint, hello), "queue HELLO before handoff");
    pvz::net::UdpNetTransport host(std::move(result->probe));
    std::array<uint8_t, 256> packet{};
    Check(!result->probe.IsOpen() && host.LocalPort() == client_port, "host owns probed socket");
    Check(host.PollReadable(500) && host.Recv(packet) == int(hello.size()) &&
          std::memcmp(packet.data(), hello.data(), hello.size()) == 0, "queued HELLO survived handoff");
    host.Close();
    Check(client.Bind(client_port), "release probed socket after host closes");
  }

  // A tampered txid is rejected.
  auto bad_txid = txid;
  bad_txid[0] ^= 1;
  std::vector<uint8_t> garbage(20, 0);
  pvz::net::Endpoint mapped{};
  Check(!pvz::net::ParseStunBindingResponse(garbage, bad_txid, &mapped),
        "garbage response rejected");
}

void TestUdpPunchLoopback() {
  pvz::net::UdpSocket a, b;
  std::string error;
  Check(a.Bind(0, &error), "punch A binds");
  Check(b.Bind(0, &error), "punch B binds");
  pvz::net::Endpoint to_b{}, to_a{};
  to_b.ip = {127, 0, 0, 1};
  to_b.port = b.LocalPort();
  to_a.ip = {127, 0, 0, 1};
  to_a.port = a.LocalPort();
  // A punches towards B; B is waiting on the same socket via a thread.
  std::thread waiter([&] { Check(pvz::net::UdpPunch(b, to_a, 8, 250), "B punched through"); });
  Check(pvz::net::UdpPunch(a, to_b, 8, 250), "A punched through");
  waiter.join();
}

void TestLocalProfile() {
  using namespace pvz::net;
  constexpr uint32_t player = 16;
  std::array<uint8_t, player + ProfileData::kEnd + 1> memory{};
  auto* base = memory.data();
  Check(!ProfileIdle(base, 0) && !ProfileIdle(base, player), "reject absent or wrong player");
  pvz::guest::Write(base, player, 0x820C5620);
  pvz::guest::Write(base, player + 48, 3);
  Check(ProfileIdle(base, player), "player ready");
  pvz::guest::Write(base, player + 56, 1);
  Check(!ProfileIdle(base, player), "defer restoration during profile I/O");
  ProfileData backup;
  base[player + 0x218] = 4;
  base[player + 0xA03] = 5;
  backup.Capture(base, player);
  memory.fill(0xAB);
  backup.Apply(base, player);
  Check(base[player + 0x218] == 4 && base[player + 0xA03] == 5, "restore both ends of player data");
  Check(base[player + 0x217] == 0xAB && base[player + 0xA04] == 0xAB &&
        base[player + 160] == 0xAB, "leave guest ownership and I/O intact");
  std::array<uint8_t, 850> summary{};
  Check(!ValidProfileSection(0, summary), "reject unknown profile version");
  summary[3] = 0x13;
  Check(ValidProfileSection(0, summary), "Xbox summary v19");
  Check(!ValidProfileSection(0, std::span(summary).first(849)) &&
        !ValidProfileSection(1, summary) && !ValidProfileSection(3, {}),
        "reject incorrect sizes and unknown sections");
}

void TestHostUnlockSnapshotPacket() {
  pvz::net::PktHostUnlockSnapshot pkt{};
  pkt.award_flags = 0xDEADBEEF11223344ull;
  pkt.minigame_flags = 0x1234;
  pkt.puzzle_flags = 0xCAFEBABEull;
  pkt.levels_adventure = 42;
  pkt.shop_items = 7;
  pkt.seed_slots = 3;
  pkt.full_version = 1;
  const auto bytes = pvz::net::SerializeHostUnlockSnapshot(pkt);
  pvz::net::PktHostUnlockSnapshot parsed{};
  Check(pvz::net::DeserializeHostUnlockSnapshot(bytes, &parsed), "snapshot round trip");
  Check(parsed == pkt, "snapshot fields equal");
  Check(!pvz::net::DeserializeHostUnlockSnapshot(
            std::span<const uint8_t>(bytes.data(), bytes.size() - 1), &parsed),
        "truncated snapshot rejected");
}

void TestRelayFraming() {
  const std::string token = "room-42";
  std::array<uint8_t, 5> payload{0x50, 0x56, 0x5A, 0x4E, 0x02};
  const auto frame = pvz::net::WrapRelayFrame(token, payload);

  // Header: 'PVZR' magic + ver 1 + token_len, then token, then payload.
  Check(frame.size() == 6 + token.size() + payload.size(), "relay frame size");
  Check(frame[0] == 'P' && frame[1] == 'V' && frame[2] == 'Z' && frame[3] == 'R',
        "relay frame magic");
  Check(frame[4] == 1, "relay frame version");
  Check(frame[5] == token.size(), "relay frame token length");
  Check(std::memcmp(frame.data() + 6, token.data(), token.size()) == 0, "relay frame token");
  Check(std::memcmp(frame.data() + 6 + token.size(), payload.data(), payload.size()) == 0,
        "relay frame payload");

  const auto unwrapped = pvz::net::UnwrapRelayFrame(frame, token);
  Check(unwrapped.size() == payload.size() &&
            std::memcmp(unwrapped.data(), payload.data(), payload.size()) == 0,
        "relay frame unwraps to payload");

  // Wrong token, truncated header, tampered magic and oversized token length
  // are all rejected.
  Check(pvz::net::UnwrapRelayFrame(frame, "room-43").empty(), "wrong token rejected");
  Check(pvz::net::UnwrapRelayFrame(std::span<const uint8_t>(frame.data(), 5), token).empty(),
        "truncated header rejected");
  auto bad = frame;
  bad[0] ^= 0xFF;
  Check(pvz::net::UnwrapRelayFrame(bad, token).empty(), "tampered magic rejected");
  bad = frame;
  bad[4] = 2;  // future version
  Check(pvz::net::UnwrapRelayFrame(bad, token).empty(), "foreign version rejected");
  const auto empty = pvz::net::WrapRelayFrame(std::string(256, 'x'), payload);
  Check(empty.empty() || pvz::net::UnwrapRelayFrame(empty, std::string(256, 'x')).empty(),
        "oversized token cannot round trip");
}

void TestDualMouseSlot1Protocol() {
  pvz::net::PktTickInput pkt{};
  pkt.player_slot = 1;
  pkt.ack_tick = 10;
  pkt.base_tick = 12;
  pvz::net::NetTickInput ti{};
  ti.tick = 12;
  ti.gamepad.buttons = 0x1000u;
  pvz::MouseInputEvent ev{};
  ev.kind = pvz::MouseEventKind::Button;
  ev.point = pvz::Point{420.5f, 310.25f};
  ev.click = 1;
  ev.down = true;
  ti.mouse_events.push_back(pvz::net::ToNetMouseEvent(ev));
  pkt.inputs.push_back(ti);

  const auto bytes = pvz::net::SerializeTickInput(pkt);
  pvz::net::PacketType type{};
  Check(pvz::net::DeserializeHeader(bytes, &type) && type == pvz::net::PacketType::TickInput,
        "dual-mouse slot 1 header valid");
  pvz::net::PktTickInput out{};
  Check(pvz::net::DeserializeTickInput(bytes, &out), "dual-mouse slot 1 deserializes");
  Check(out.player_slot == 1 && out.inputs.size() == 1 && out.inputs[0].mouse_events.size() == 1,
        "dual-mouse slot 1 preserves mouse event");
  if (!out.inputs.empty() && !out.inputs[0].mouse_events.empty()) {
    const auto back = pvz::net::FromNetMouseEvent(out.inputs[0].mouse_events[0]);
    Check(back.kind == pvz::MouseEventKind::Button && back.down && back.point.has_value() &&
              back.point->x == 420.5f && back.point->y == 310.25f,
          "dual-mouse slot 1 mouse coordinates exact");
  }
}

void TestHostUnlockProfileBlocksRoundTrip() {
  pvz::net::PktHostUnlockSnapshot snap{};
  snap.award_flags = 0x12345678u;
  snap.levels_adventure = 49u;
  snap.full_version = 1u;
  snap.has_profile_blocks = 1u;
  snap.chunk_index = 0;
  snap.chunk_count = 2;
  snap.chunk_data.resize(pvz::net::PktHostUnlockSnapshot::kMaxChunkBytes);
  for (size_t i = 0; i < snap.chunk_data.size(); ++i) {
    snap.chunk_data[i] = static_cast<uint8_t>(i ^ 0x5Au);
  }

  const auto bytes = pvz::net::SerializeHostUnlockSnapshot(snap);
  Check(bytes.size() <= pvz::net::kMaxUdpPacketBytes, "profile unlock chunk fits single UDP");
  pvz::net::PacketType type{};
  Check(pvz::net::DeserializeHeader(bytes, &type) &&
            type == pvz::net::PacketType::HostUnlockSnapshot,
        "DeserializeHeader accepts HostUnlockSnapshot");
  pvz::net::PktHostUnlockSnapshot out{};
  Check(pvz::net::DeserializeHostUnlockSnapshot(bytes, &out) && out == snap,
        "profile chunk round-trip exact");
}

}  // namespace

int main() {
  TestLanSerialization();
  TestLanLoopback();
  TestLobbyForm();
  TestLobbyLookup();
  TestStunRoundTrip();
  TestUdpPunchLoopback();
  TestLocalProfile();
  TestHostUnlockSnapshotPacket();
  TestRelayFraming();
  TestDualMouseSlot1Protocol();
  TestHostUnlockProfileBlocksRoundTrip();
  if (failures != 0) {
    std::fprintf(stderr, "net_t38_test FAILED: %d checks\n", failures);
    return 1;
  }
  std::fprintf(stderr, "net_t38_test: all checks passed\n");
  return 0;
}
