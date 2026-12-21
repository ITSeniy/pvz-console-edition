#include "net/net_input_bridge.h"
#include "net/lobby_input.h"
#include "net/profile_data.h"
#include "guest_call.h"
#include <rex/hook.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "game_content_lock.h"
#include "guest_memory.h"
#include "input/input_backend.h"
#include "io/asset_vfs.h"
#include "io/save_storage.h"
#include "mouse_bridge.h"
#include "net/state_hash.h"
#include "net/steam_loader.h"
#include "net/steam_transport.h"

REXCVAR_DEFINE_UINT32(pvz_net_host, 0, "Network",
                      "T37 host a lockstep multiplayer session on this UDP port (0 = disabled)");
REXCVAR_DEFINE_STRING(pvz_net_join, "", "Network",
                      "T37 join a lockstep multiplayer host at ip:port (empty = disabled)");
REXCVAR_DEFINE_UINT32(pvz_net_delay, 3, "Network",
                      "T37 lockstep input delay in logical ticks (100 Hz; default 3 = 30 ms)");
REXCVAR_DEFINE_UINT32(pvz_net_hash_interval, 10, "Network",
                      "T37 interval in ticks for STATE_HASH verification (0 = disabled)");
REXCVAR_DEFINE_STRING(pvz_net_desync_action, "log", "Network",
                      "T37 action on STATE_HASH mismatch: log or abort")
    .allowed({"log", "abort"});
REXCVAR_DEFINE_STRING(
    pvz_net_desync_dump, "", "Network",
    "T37 path to write diagnostic state dump on desync (default logs/net-desync-tick-<T>.json)");
REXCVAR_DEFINE_STRING(pvz_net_relay, "", "Network",
                      "T38 optional UDP relay endpoint ip:port or host:port (empty = direct)");
REXCVAR_DEFINE_STRING(pvz_net_room, "", "Network",
                      "T38 room code / token for UDP relay sessions");
REXCVAR_DEFINE_STRING(pvz_net_stun_server, "stun.l.google.com:19302", "Network",
                      "T38 STUN server host:port for NAT traversal (empty = disabled)");
REXCVAR_DEFINE_UINT32(pvz_net_discovery_port, 27016, "Network",
                      "T38 UDP broadcast port for LAN lobby discovery");
REXCVAR_DEFINE_UINT32(pvz_steam_appid, 0, "Network",
                      "T39 optional Steam AppID (0 = read steam_appid.txt beside executable)");
REXCVAR_DEFINE_BOOL(pvz_net_steam_host, false, "Network",
                    "T39 host a Steam Lobby + SDR P2P session on startup");
REXCVAR_DEFINE_STRING(pvz_net_steam_join, "", "Network",
                      "T39 join a Steam Lobby ID or Host SteamID64 on startup");

REX_EXTERN(sub_8254AD88);  // Xbox360PlayerInfo::LoadProfile
REX_EXTERN(sub_8254B4A0);  // Parse completed profile settings
REX_EXTERN(sub_821D9268);  // LawnPlayerInfo::Reset
REX_EXTERN(sub_825F9538);  // free

namespace pvz {
void InjectNetMouseEvents(uint8_t player_slot, std::span<const MouseInputEvent> events);
void ObserveNetPadActivity(uint32_t slot, PadSample sample);
}  // namespace pvz

namespace pvz::net {

namespace {

constexpr uint32_t kAppProfileOffset = 0x9FCu;
constexpr uint32_t kAppSceneOffset = 0x9D0u;

std::atomic<bool> g_handshake_pending{false};
std::atomic<bool> g_client_profile_overridden{false};
std::atomic<bool> g_abort_requested{false};
std::atomic<uint32_t> g_session_seed{42u};
std::atomic<uint32_t> g_clock_epoch{1792195200u};

LockstepSession g_session;
// The lobby never waits for a remote tick to inspect or stop the session.
std::recursive_mutex g_session_mutex;
std::mutex g_view_mutex;
SessionStats g_stats_view{};
std::string g_transport_view;
NetRole g_role_view = NetRole::None;
uint8_t g_delay_view = 0;
bool g_relay_view = false;
std::atomic<uint32_t> g_session_steps{0};
uint64_t g_session_generation = 0;  // protected by g_session_mutex
bool g_saved_pause = false;
bool g_saved_repeat = false;
std::string g_saved_cursor;
void PublishSessionStats() {
  std::lock_guard lock(g_view_mutex);
  g_stats_view = g_session.Stats();
  g_delay_view = g_session.InputDelay();
}
std::mutex g_mouse_mutex;
std::vector<NetMouseEvent> g_pending_local_mouse;
std::mutex g_error_mutex;
std::string g_last_error;

uint8_t* g_current_base = nullptr;
bool g_desync_dump_written = false;
bool g_restore_failed = false;
std::optional<ProfileData> g_local_profile;
std::optional<std::chrono::steady_clock::time_point> g_profile_deadline;
std::unordered_map<uint32_t, std::vector<uint8_t>> g_host_profile_blobs;
bool g_host_profile_blobs_ready = false;
std::atomic<ProfileNotice> g_profile_notice{ProfileNotice::None};

std::vector<uint8_t> PackProfileSettingBlobs() {
  const pvz::io::SaveStorage storage(pvz::io::AssetVfs::Global());
  std::vector<uint8_t> out;
  auto push_u32 = [&](uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
  };
  push_u32(static_cast<uint32_t>(kPvzProfileSettingIds.size()));
  for (const uint32_t id : kPvzProfileSettingIds) {
    std::vector<uint8_t> blob;
    const bool present = storage.ReadProfileSetting(id, blob);
    push_u32(id);
    push_u32(present ? static_cast<uint32_t>(blob.size()) : 0xFFFFFFFFu);
    if (present && !blob.empty()) {
      out.insert(out.end(), blob.begin(), blob.end());
    }
  }
  return out;
}

bool UnpackProfileSettingBlobs(std::span<const uint8_t> data,
                               std::unordered_map<uint32_t, std::vector<uint8_t>>* out) {
  if (!out || data.size() < 4) return false;
  size_t off = 0;
  auto read_u32 = [&](uint32_t* v) -> bool {
    if (off + 4 > data.size()) return false;
    *v = (uint32_t(data[off]) << 24) | (uint32_t(data[off + 1]) << 16) |
         (uint32_t(data[off + 2]) << 8) | uint32_t(data[off + 3]);
    off += 4;
    return true;
  };
  uint32_t count = 0;
  if (!read_u32(&count) || count != kPvzProfileSettingIds.size()) return false;
  out->clear();
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t id = 0, len = 0;
    if (!read_u32(&id) || id != kPvzProfileSettingIds[i] || !read_u32(&len)) return false;
    if (len == 0xFFFFFFFFu) continue;
    if (len > data.size() - off || !ValidProfileSection(i, data.subspan(off, len))) return false;
    (*out)[id] = std::vector<uint8_t>(data.begin() + off, data.begin() + off + len);
    off += len;
  }
  return off == data.size() && (out->empty() || out->size() == count);
}

bool CacheHostProfile() {
  const auto& snap = g_session.HostUnlockSnapshot();
  if (!snap.has_profile_blocks ||
      !UnpackProfileSettingBlobs(snap.chunk_data, &g_host_profile_blobs)) return false;
  g_host_profile_blobs_ready = true;
  REXLOG_INFO("PvZ net applied host profile blobs ({} settings, {} B); client disk saves protected",
              g_host_profile_blobs.size(), snap.chunk_data.size());
  return true;
}

std::array<pvz::PadActivity, 2> g_net_pad_activity{};

void SetLastError(std::string msg) {
  std::lock_guard lock(g_error_mutex);
  g_last_error = std::move(msg);
}

bool ParseU64Decimal(std::string_view text, uint64_t* out) {
  if (text.empty() || !out) return false;
  uint64_t v = 0;
  const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || ptr != text.data() + text.size()) return false;
  *out = v;
  return true;
}

std::string EffectiveSteamJoinArg() {
  std::string join = REXCVAR_GET(pvz_net_steam_join);
  if (join.empty()) {
    join = ExtractConnectLobbyFromCommandLine();
  }
  return join;
}

bool ParseU32Decimal(std::string_view text, uint32_t* out) {
  if (text.empty() || !out) return false;
  uint32_t v = 0;
  const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || ptr != text.data() + text.size()) return false;
  *out = v;
  return true;
}

NetGamepadState FromXInput(const rex::input::X_INPUT_GAMEPAD& g) {
  NetGamepadState out{};
  out.buttons = static_cast<uint16_t>(g.buttons);
  out.left_trigger = g.left_trigger;
  out.right_trigger = g.right_trigger;
  out.thumb_lx = static_cast<int16_t>(g.thumb_lx);
  out.thumb_ly = static_cast<int16_t>(g.thumb_ly);
  out.thumb_rx = static_cast<int16_t>(g.thumb_rx);
  out.thumb_ry = static_cast<int16_t>(g.thumb_ry);
  return out;
}

pvz::PadSample ToPadSample(const NetGamepadState& g) {
  return pvz::PadSample{
      g.buttons,
      {g.thumb_lx, g.thumb_ly, g.thumb_rx, g.thumb_ry, g.left_trigger, g.right_trigger}};
}

bool HasPadInput(const NetGamepadState& g) {
  return g.buttons != 0 || g.left_trigger != 0 || g.right_trigger != 0 ||
         g.thumb_lx != 0 || g.thumb_ly != 0 || g.thumb_rx != 0 || g.thumb_ry != 0;
}

uint32_t ReadGuestProfilePtr(const uint8_t* base, bool* past_loading_out = nullptr) {
  if (past_loading_out) *past_loading_out = false;
  if (!base) return 0u;
  auto* mut = const_cast<uint8_t*>(base);
  const uint32_t app = pvz::guest::Read(mut, kDefaultAppGlobalAddr);
  if (!app) return 0u;
  const uint32_t scene = pvz::guest::Read(mut, app + kAppSceneOffset);
  if (past_loading_out) *past_loading_out = (scene >= 1u);
  return pvz::guest::Read(mut, app + kAppProfileOffset);
}

void SetupSessionCallbacks() {
  g_session.SetLogCallback([](int level, std::string_view msg) {
    if (level >= 2) {
      REXLOG_ERROR("{}", msg);
    } else if (level == 1) {
      REXLOG_WARN("{}", msg);
    } else {
      REXLOG_INFO("{}", msg);
    }
  });

  g_session.SetDesyncCallback([](uint32_t tick, uint64_t local_hash, uint64_t remote_hash) {
    if (!g_desync_dump_written) {
      g_desync_dump_written = true;
      std::string dump_path = REXCVAR_GET(pvz_net_desync_dump);
      if (dump_path.empty()) {
        dump_path = "logs/net-desync-tick-" + std::to_string(tick) + ".json";
      }
      if (WriteNetDesyncDump(g_current_base, tick, local_hash, remote_hash, dump_path)) {
        REXLOG_ERROR("PvZ net desync diagnostic dump saved to {}", dump_path);
      } else {
        REXLOG_ERROR("PvZ net failed to write desync diagnostic dump to {}", dump_path);
      }
    }
    if (REXCVAR_GET(pvz_net_desync_action) == "abort") {
      REXLOG_ERROR("PvZ net aborting session due to desync at tick {}", tick);
      g_abort_requested.store(true, std::memory_order_relaxed);
    }
  });
}

void ActivateConnectedSession() {
  g_session_seed.store(g_session.SessionSeed(), std::memory_order_relaxed);
  g_clock_epoch.store(g_session.ClockEpoch(), std::memory_order_relaxed);
  g_saved_cursor = rex::cvar::Query<std::string>("pvz_cursor_mode");
  g_saved_pause = rex::cvar::Query<bool>("pvz_pause_on_focus_loss");
  g_saved_repeat = rex::cvar::Query<bool>("pvz_gamepad_repeat_fix");
  rex::cvar::SetFlagByName("pvz_gamepad_repeat_fix", "true");
  rex::cvar::SetFlagByName("pvz_pause_on_focus_loss", "false");
  rex::cvar::SetFlagByName("pvz_cursor_mode", g_session.CursorMode() ? "pc" : "console");
  pvz::NotifyMouseModeChanged();

  ++g_session_generation;
  g_session_steps = 0;
  PublishSessionStats();
  session_active.store(true, std::memory_order_release);
  g_handshake_pending.store(false, std::memory_order_release);

  // T38: Host immediately sends its raw Xbox profile blobs (63E83FFF/E/D) right
  // after handshake so Client's XUserReadProfileSettings loads the exact same
  // unlocks/progression before MainMenu is constructed.
  if (g_session.Role() == NetRole::Host) {
    PktHostUnlockSnapshot snap{};
    snap.full_version = 1u;
    snap.has_profile_blocks = 1u;
    snap.chunk_data = PackProfileSettingBlobs();
    g_session.SendHostUnlockSnapshot(snap);
  } else {
    g_client_profile_overridden.store(true, std::memory_order_release);
  }

  REXLOG_INFO(
      "PvZ net lockstep active: role={} relay={} delay={} hash_interval={} seed={} epoch={}",
      g_session.Role() == NetRole::Host ? "host" : "client",
      g_session.RelayEnabled() ? "true" : "false", g_session.InputDelay(),
      g_session.HashInterval(), g_session.SessionSeed(), g_session.ClockEpoch());
}

// Use the original Xbox loader on a temporary player. In particular, do not
// copy a serialized XUser block over the live object's pointers or I/O state.
// The native XUser hook completes both the size query and overlapped read
// synchronously. LoadProfile allocates the result, ParseProfile may free it.
bool ReadProfileData(PPCContext& ctx, uint8_t* base, uint32_t player, ProfileData& data) {
  constexpr uint32_t frame = 0xC00;
  const uint32_t scratch = ctx.r1.u32 - frame + 0x100;
  std::memcpy(base + scratch, base + player, ProfileData::kBegin);
  std::memset(base + scratch + ProfileData::kBegin, 0, data.bytes.size());
  guest::Write(base, scratch + 160, 0);
  const bool loaded = GuestCall<frame>(ctx, base, sub_8254AD88, scratch) != 0;
  const auto results = guest::Read(base, scratch + 160);
  bool ok = false;
  if (loaded && results && guest::Read(base, results) == 3) {
    const auto entries = guest::Read(base, results + 4);
    std::array<uint32_t, 3> blocks{};
    unsigned present = 0;
    bool valid = true;
    for (size_t i = 0; i < kPvzProfileSettingIds.size(); ++i) {
      const auto entry = entries + uint32_t(i) * 40;
      if (guest::Read(base, entry + 16) != kPvzProfileSettingIds[i]) valid = false;
      if (!guest::Read(base, entry)) continue;
      ++present;
      const auto ptr = blocks[i] = guest::Read(base, entry + 36);
      const auto size = guest::Read(base, entry + 32);
      if (!ptr || !ValidProfileSection(i, {base + ptr, size})) valid = false;
    }
    if (valid && present == 3) {
      // SyncPlayerData can report success while skipping a section. Verify
      // progress, records and extra data before touching the live player.
      ok = GuestCall<frame>(ctx, base, sub_8254B4A0, scratch) != 0 &&
           std::memcmp(base + scratch + 0x21C, base + blocks[0] + 4, 8) == 0 &&
           std::memcmp(base + scratch + 0x510, base + blocks[1], 1000) == 0 &&
           std::memcmp(base + scratch + 0x96C, base + blocks[2], 152) == 0;
    } else if (valid && !present) {
      // A new local user has no blocks. Never treat unreadable files as new.
      const io::SaveStorage storage(io::AssetVfs::Global());
      std::error_code ec;
      ok = IsSessionActive() || std::ranges::all_of(kPvzProfileSettingIds, [&](uint32_t id) {
        return !std::filesystem::exists(storage.ProfileSettingWritePath(id), ec) && !ec;
      });
      if (ok) GuestCall<frame>(ctx, base, sub_821D9268, scratch);
    }
    if (ok) data.Capture(base, scratch);
  }
  if (const auto ptr = guest::Read(base, scratch + 160))
    GuestCall<frame>(ctx, base, sub_825F9538, ptr);
  return ok;
}

}  // namespace

void RestoreLocalProfile(PPCContext& ctx, uint8_t* base, uint32_t app) {
  std::lock_guard lock(g_session_mutex);
  if (!IsClientProfileOverridden() || IsSessionActive() || IsHandshakePending() ||
      !app || app != guest::Read(base, kDefaultAppGlobalAddr) ||
      guest::Read(base, app + kAppSceneOffset) != 1 || guest::Read(base, app + 0x900) ||
      (g_restore_failed && !lobby_visible)) return;
  const auto player = guest::Read(base, app + kAppProfileOffset);
  if (!ProfileIdle(base, player)) return;
  ProfileData data;
  if (g_local_profile) {
    data = *g_local_profile;
    g_local_profile.reset();
  } else if (!ReadProfileData(ctx, base, player, data)) {
    g_restore_failed = true;
    g_profile_notice.store(ProfileNotice::ReadFailed);
    REXLOG_ERROR("PvZ net local profile unavailable; keeping client saves protected");
    return;
  }
  data.Apply(base, player);
  g_restore_failed = false;
  g_profile_notice.store(ProfileNotice::None);
  g_host_profile_blobs.clear();
  g_host_profile_blobs_ready = false;
  g_client_profile_overridden.store(false, std::memory_order_release);
  REXLOG_INFO("PvZ net restored local profile: adventure={} coins={} saving enabled",
              guest::Read(base, player + 0x21C), guest::Read(base, player + 0x220));
}

bool IsNetConfigured() {
  return REXCVAR_GET(pvz_net_host) != 0u || !REXCVAR_GET(pvz_net_join).empty() ||
         REXCVAR_GET(pvz_net_steam_host) || !EffectiveSteamJoinArg().empty();
}

bool IsSessionActive() { return session_active.load(std::memory_order_acquire); }

ProfileNotice TakeProfileNotice() {
  if (IsSessionActive() || !IsClientProfileOverridden()) return ProfileNotice::None;
  auto notice = g_profile_notice.exchange(ProfileNotice::None);
  if (lobby_visible) {
    // F9 retries a failed read from the main menu. On a live board we
    // cannot switch profiles or admit a new session.
    SetLobbyVisible(false);
    if (notice == ProfileNotice::None) notice = ProfileNotice::ReturnToMenu;
  }
  return notice;
}

bool IsClientProfileOverridden() {
  return g_client_profile_overridden.load(std::memory_order_acquire);
}

bool TryReadHostProfileSetting(uint32_t setting_id, std::vector<uint8_t>* out_bytes,
                               bool* out_present) {
  std::lock_guard session_lock(g_session_mutex);
  if (!IsSessionActive() || g_session.Role() != NetRole::Client) return false;
  if (!out_bytes || !out_present) return false;

  if (!g_host_profile_blobs_ready &&
      (stop_requested.load() || !g_session.WaitForHostUnlockSnapshot(5000u, &stop_requested) ||
       !CacheHostProfile())) {
    RequestDisconnect();
    return false;
  }

  const auto it = g_host_profile_blobs.find(setting_id);
  if (it != g_host_profile_blobs.end()) {
    *out_bytes = it->second;
    *out_present = true;
  } else {
    out_bytes->clear();
    *out_present = false;
  }
  return true;
}

bool IsHandshakePending() { return g_handshake_pending.load(std::memory_order_acquire); }

std::string LastSessionError() {
  std::lock_guard lock(g_error_mutex);
  return g_last_error;
}

uint32_t SessionSeed() { return g_session_seed.load(std::memory_order_relaxed); }

uint32_t ClockEpoch() { return g_clock_epoch.load(std::memory_order_relaxed); }

SessionConfig BuildSessionConfig(bool resolve_cli_relay) {
  SessionConfig cfg{};
  cfg.input_delay =
      static_cast<uint8_t>(std::clamp<uint32_t>(REXCVAR_GET(pvz_net_delay), 1u, 16u));
  if (!ParseHexSha256(pvz::kGameContentHashes[0].second, &cfg.xex_sha256)) {
    REXLOG_WARN("PvZ net: could not parse default.xex SHA-256 lock; using zero hash");
  }

  uint32_t seed = 0;
  if (ParseU32Decimal(rex::cvar::Query<std::string>("pvz_deterministic_seed"), &seed)) {
    cfg.session_seed = seed;
  } else {
    const auto now_ns = static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    cfg.session_seed = static_cast<uint32_t>(now_ns ^ (now_ns >> 32) ^ 0x50565A37u);
  }

  uint32_t epoch = 0;
  if (ParseU32Decimal(rex::cvar::Query<std::string>("pvz_deterministic_clock"), &epoch) &&
      epoch <= 0x7FFFD27Fu) {
    cfg.clock_epoch = epoch;
  } else {
    cfg.clock_epoch = 1792195200u;
  }

  cfg.hash_interval =
      static_cast<uint16_t>(std::min<uint32_t>(REXCVAR_GET(pvz_net_hash_interval), 65535u));
  cfg.cursor_mode = (rex::cvar::Query<std::string>("pvz_cursor_mode") == "pc") ? 1u : 0u;
  cfg.unlock_flags = (rex::cvar::Query<bool>("pvz_test_unlock") ? 1u : 0u);
  cfg.disconnect_timeout_ms = 5000u;
  cfg.initial_tick_timeout_ms = 20000u;
  cfg.handshake_timeout_ms = 60000u;
  cfg.redundancy_window = 6u;

  if (!resolve_cli_relay) return cfg;
  const std::string relay_str = REXCVAR_GET(pvz_net_relay);
  const std::string room_str = REXCVAR_GET(pvz_net_room);
  if (!relay_str.empty() && !room_str.empty()) {
    if (auto ep = ResolveEndpoint(relay_str); ep) {
      cfg.relay_endpoint = *ep;
      cfg.relay_token = room_str;
    } else {
      REXLOG_WARN("PvZ net: failed to resolve --pvz_net_relay '{}'", relay_str);
    }
  }
  return cfg;
}

bool StartSessionAsync(const SessionConfig& cfg, std::string* error) {
  return StartSessionAsync(cfg, nullptr, error);
}

bool StartSessionAsync(const SessionConfig& cfg, std::unique_ptr<INetTransport> transport,
                       std::string* error) {
  std::unique_lock session_lock(g_session_mutex, std::try_to_lock);
  if (!session_lock || IsSessionActive() || IsHandshakePending() || IsClientProfileOverridden()) {
    if (error) *error = "Disconnect before starting another session";
    return false;
  }
  SetLastError("");
  stop_requested.store(false, std::memory_order_relaxed);
  g_abort_requested.store(false, std::memory_order_relaxed);
  g_desync_dump_written = false;
  g_profile_deadline.reset();
  g_host_profile_blobs.clear();
  g_host_profile_blobs_ready = false;
  g_net_pad_activity = {};
  {
    std::lock_guard lock(g_mouse_mutex);
    g_pending_local_mouse.clear();
  }

  SetupSessionCallbacks();

  std::string err;
  if (!g_session.Start(cfg, std::move(transport), &err)) {
    REXLOG_ERROR("PvZ net failed to start: {}", err);
    SetLastError(err);
    if (error) *error = err;
    return false;
  }

  {
    std::lock_guard view_lock(g_view_mutex);
    g_transport_view = g_session.TransportLabel();
    g_role_view = g_session.Role();
    g_delay_view = g_session.InputDelay();
    g_relay_view = g_session.RelayEnabled();
  }
  g_handshake_pending.store(true, std::memory_order_release);
  return true;
}

bool StartSteamSessionAsync(bool is_host, uint64_t target_id, uint8_t input_delay,
                            std::string* error) {
  if (!SteamLoader::Init(REXCVAR_GET(pvz_steam_appid))) {
    const std::string err = SteamLoader::LastError();
    SetLastError(err);
    if (error) *error = err;
    return false;
  }

  SteamTransportConfig steam_cfg{};
  steam_cfg.is_host = is_host;
  if (!is_host) {
    // Individual SteamID64 has EAccountType == 1 in bits 52..55; Lobby ID has EAccountType == 8.
    const uint32_t account_type = static_cast<uint32_t>((target_id >> 52) & 0xFu);
    if (account_type == 1u) {
      steam_cfg.target_host_steam_id = target_id;
    } else {
      steam_cfg.target_lobby_id = target_id;
    }
  }

  auto transport = std::make_unique<SteamNetTransport>(SteamLoader::Api(), steam_cfg);
  std::string err;
  if (!transport->Open(&err)) {
    SetLastError(err);
    if (error) *error = err;
    return false;
  }

  SessionConfig cfg = BuildSessionConfig(false);
  cfg.role = is_host ? NetRole::Host : NetRole::Client;
  if (input_delay >= 1u && input_delay <= 16u) {
    cfg.input_delay = input_delay;
  }
  return StartSessionAsync(cfg, std::move(transport), error);
}

void PollPendingHandshake(PPCContext& ctx, uint8_t* base) {
  // A blocking startup handshake already polls the transport on its own
  // thread. Never wait for its timeout from a logical update.
  std::unique_lock session_lock(g_session_mutex, std::try_to_lock);
  if (!session_lock || !IsHandshakePending()) return;
  if (stop_requested.load()) { CancelPendingHandshake(); return; }
  g_session.PollOnce(0);
  if (g_session.State() == SessionState::Playing) {
    if (g_session.Role() == NetRole::Host) {
      ActivateConnectedSession();
      return;
    }
    // Keep the lobby responsive until the first complete snapshot arrives.
    // A client launched from F9 has already read its own XUser settings.
    const auto now = std::chrono::steady_clock::now();
    if (!g_profile_deadline) g_profile_deadline = now + std::chrono::seconds(5);
    const auto player = ReadGuestProfilePtr(base);
    if (!ProfileIdle(base, player) || !g_session.HasReceivedHostUnlockSnapshot()) {
      if (now < *g_profile_deadline) return;
      SetLastError("No complete profile before the lobby deadline");
      CancelPendingHandshake();
      return;
    }
    if (!CacheHostProfile()) {
      SetLastError("Invalid host profile");
      CancelPendingHandshake();
      return;
    }
    g_local_profile.emplace().Capture(base, player);
    ActivateConnectedSession();
    ProfileData host;
    if (!ReadProfileData(ctx, base, player, host)) {
      SetLastError("Could not load the host profile");
      Shutdown();
      return;
    }
    host.Apply(base, player);
    REXLOG_INFO("PvZ lobby applied host profile: adventure={} coins={}",
                guest::Read(base, player + 0x21C), guest::Read(base, player + 0x220));
  } else if (g_session.State() == SessionState::Disconnected) {
    g_handshake_pending.store(false, std::memory_order_release);
    g_session.Shutdown(1);
    SetLastError("Connection timed out, rejected or disconnected");
  }
}

void CancelPendingHandshake() {
  if (!IsHandshakePending()) return;
  stop_requested.store(true);
  std::unique_lock session_lock(g_session_mutex, std::try_to_lock);
  if (!session_lock) return;
  if (!g_handshake_pending.exchange(false, std::memory_order_acq_rel)) return;
  g_session.Shutdown(1);
}

bool StartSession(const SessionConfig& cfg) {
  std::lock_guard session_lock(g_session_mutex);
  std::string err;
  if (!StartSessionAsync(cfg, &err)) return false;

  if (!g_session.WaitForHandshake(cfg.handshake_timeout_ms, &stop_requested)) {
    REXLOG_ERROR("PvZ net handshake failed or timed out");
    SetLastError("Handshake failed or timed out");
    g_handshake_pending.store(false, std::memory_order_release);
    g_session.Shutdown(1);
    return false;
  }

  ActivateConnectedSession();
  return true;
}

bool InitAndHandshake() {
  std::lock_guard session_lock(g_session_mutex);
  if (!IsNetConfigured()) return true;

  const bool steam_host = REXCVAR_GET(pvz_net_steam_host);
  const std::string steam_join = EffectiveSteamJoinArg();
  const uint32_t host_port = REXCVAR_GET(pvz_net_host);
  const std::string join_addr = REXCVAR_GET(pvz_net_join);

  if (steam_host || !steam_join.empty()) {
    if (steam_host && !steam_join.empty()) {
      REXLOG_ERROR("PvZ net: cannot set both --pvz_net_steam_host and --pvz_net_steam_join");
      return false;
    }
    uint64_t target_id = 0;
    if (!steam_host && (!ParseU64Decimal(steam_join, &target_id) || target_id == 0)) {
      REXLOG_ERROR("PvZ net: invalid Steam Lobby/SteamID '{}'", steam_join);
      return false;
    }
    const uint8_t delay =
        static_cast<uint8_t>(std::clamp<uint32_t>(REXCVAR_GET(pvz_net_delay), 1u, 16u));
    std::string err;
    if (!StartSteamSessionAsync(steam_host, target_id, delay, &err)) {
      REXLOG_ERROR("PvZ net Steam start failed: {}", err);
      return false;
    }
    if (!g_session.WaitForHandshake(60000u, &stop_requested)) {
      REXLOG_ERROR("PvZ net Steam handshake failed or timed out");
      SetLastError("Steam handshake failed or timed out");
      g_handshake_pending.store(false, std::memory_order_release);
      g_session.Shutdown(1);
      return false;
    }
    ActivateConnectedSession();
    return true;
  }

  if (host_port != 0u && !join_addr.empty()) {
    REXLOG_ERROR("PvZ net: cannot set both --pvz_net_host and --pvz_net_join");
    return false;
  }

  SessionConfig cfg = BuildSessionConfig();
  if (host_port != 0u) {
    if (host_port > 65535u) {
      REXLOG_ERROR("PvZ net: invalid host port {}", host_port);
      return false;
    }
    cfg.role = NetRole::Host;
    cfg.host_port = static_cast<uint16_t>(host_port);
  } else {
    cfg.role = NetRole::Client;
    if (join_addr != "relay") {
      const auto ep = ResolveEndpoint(join_addr);
      if (!ep) {
        REXLOG_ERROR("PvZ net: invalid --pvz_net_join endpoint '{}'", join_addr);
        return false;
      }
      cfg.remote_endpoint = *ep;
    } else if (!cfg.relay_endpoint.IsValid()) {
      REXLOG_ERROR("PvZ net: --pvz_net_join=relay requires --pvz_net_relay and --pvz_net_room");
      return false;
    }
  }
  return StartSession(cfg);
}

void RequestDisconnect() { stop_requested.store(true); }
// A paused guest skips both tick callbacks. Service cancellation on the
// game thread even in this state, without advancing the lockstep clock.
void ServicePausedDisconnect() {
  if (stop_requested.load()) Shutdown();
}
uint32_t SessionSteps() { return g_session_steps.load(); }

void Shutdown() {
  RequestDisconnect();
  std::lock_guard session_lock(g_session_mutex);
  g_handshake_pending.store(false, std::memory_order_release);
  if (IsClientProfileOverridden() && IsSessionActive()) {
    g_profile_notice.store(ProfileNotice::ReturnToMenu);
    REXLOG_INFO("PvZ net local profile restoration pending until main menu");
  }
  if (!session_active.exchange(false, std::memory_order_acq_rel)) {
    g_session.Shutdown(0);
    return;
  }
  rex::cvar::SetFlagByName("pvz_pause_on_focus_loss", g_saved_pause ? "true" : "false");
  rex::cvar::SetFlagByName("pvz_gamepad_repeat_fix", g_saved_repeat ? "true" : "false");
  rex::cvar::SetFlagByName("pvz_cursor_mode", g_saved_cursor);
  pvz::NotifyMouseModeChanged();
  pvz::ResetNetworkMouse();
  const auto s = g_session.Stats();
  REXLOG_INFO(
      "PvZ net summary: role={} relay={} ticks={} sent={} ({} B) recv={} ({} B) resends={} "
      "stalls={} hashes={} desyncs={} rtt_us(n={}, min={:.1f}, avg={:.1f}, max={:.1f})",
      g_session.Role() == NetRole::Host ? "host" : "client",
      g_session.RelayEnabled() ? "true" : "false", s.ticks_completed, s.packets_sent,
      s.bytes_sent, s.packets_received, s.bytes_received, s.resends, s.wait_stalls,
      s.hashes_checked, s.desync_count, s.rtt_samples, s.rtt_us_min, s.rtt_us_avg, s.rtt_us_max);
  g_session.Shutdown(0);
}

std::optional<SessionTick> OnBeforeLogicalTick(uint8_t* base) {
  using rex::X_RESULT;
  std::lock_guard session_lock(g_session_mutex);
  if (!IsSessionActive()) return std::nullopt;
  if (stop_requested.load()) { Shutdown(); return std::nullopt; }
  const uint32_t step = g_session.NextTick();
  g_current_base = base;

  // Read local player's physical gamepad (slot 0 on this machine; in replay mode on client,
  // also check replay device 1 if device 0 is neutral).
  NetGamepadState local_pad{};
  rex::input::X_INPUT_STATE state{};
  if (pvz::input::GetState(0, &state) == X_ERROR_SUCCESS) {
    local_pad = FromXInput(state.gamepad);
  }
  if (!HasPadInput(local_pad) && g_session.LocalSlot() == 1 &&
      rex::cvar::Query<bool>("pvz_replay_controller")) {
    rex::input::X_INPUT_STATE state1{};
    if (pvz::input::GetState(1, &state1) == X_ERROR_SUCCESS) {
      const auto pad1 = FromXInput(state1.gamepad);
      if (HasPadInput(pad1)) local_pad = pad1;
    }
  }

  if (lobby_visible) {
    if (local_pad.buttons & 0x2000) SetLobbyVisible(false);
    local_pad = {};
  }

  // T38 dual-mouse: both Host (slot 0) and Client (slot 1) send their local mouse events.
  std::vector<NetMouseEvent> local_mouse;
  {
    std::lock_guard lock(g_mouse_mutex);
    const auto count = std::min(g_pending_local_mouse.size(), kMaxMouseEventsPerTick);
    const auto end = g_pending_local_mouse.begin() + count;
    local_mouse.assign(g_pending_local_mouse.begin(), end);
    g_pending_local_mouse.erase(g_pending_local_mouse.begin(), end);
  }

  const uint8_t flags =
      (rex::cvar::Query<std::string>("pvz_cursor_mode") == "pc") ? NetTickInput::kFlagPcCursorMode
                                                                 : 0u;
  if (!g_session.BeginTick(static_cast<uint32_t>(step), local_pad, std::move(local_mouse), flags,
                           &stop_requested)) {
    REXLOG_WARN("PvZ net lockstep ended at tick {} (state={})", step,
                static_cast<int>(g_session.State()));
    Shutdown();
    return std::nullopt;
  }

  g_session_steps.store(step + 1);
  // Apply lockstepped tick inputs identically on both Host and Client.
  for (uint32_t slot = 0; slot < 2; ++slot) {
    const auto& ti = g_session.CurrentInput(static_cast<uint8_t>(slot));
    const auto sample = ToPadSample(ti.gamepad);
    if (g_net_pad_activity[slot].Observe(sample)) {
      pvz::ObserveNetPadActivity(slot, sample);
    }
  }

  // Inject lockstepped mouse events for both P1 (slot 0) and P2 (slot 1).
  for (uint8_t slot = 0; slot < 2; ++slot) {
    const auto& ti = g_session.CurrentInput(slot);
    if (!ti.mouse_events.empty()) {
      std::vector<pvz::MouseInputEvent> events;
      events.reserve(ti.mouse_events.size());
      for (const auto& m : ti.mouse_events) {
        events.push_back(FromNetMouseEvent(m));
      }
      pvz::InjectNetMouseEvents(slot, events);
    }
  }
  return SessionTick{g_session_generation, step};
}

void OnAfterLogicalTick(uint8_t* base, SessionTick tick) {
  std::lock_guard session_lock(g_session_mutex);
  if (!IsSessionActive() || tick.session != g_session_generation) return;
  if (stop_requested.load()) { Shutdown(); return; }
  const uint32_t step = tick.step;
  g_current_base = base;

  bool past_loading = false;
  ReadGuestProfilePtr(base, &past_loading);

  if (past_loading) {
    const uint16_t interval = g_session.HashInterval();
    uint64_t hash = 0;
    if (interval > 0 && (step % interval) == 0) {
      hash = ComputeNetStateHash(base);
    }
    g_session.EndTick(static_cast<uint32_t>(step), hash);
  } else {
    g_session.PollOnce(0);
  }

  PublishSessionStats();
  if (g_abort_requested.load(std::memory_order_relaxed)) {
    Shutdown();
    std::_Exit(2);
  }
}

bool TryGetNetGamepadState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state) {
  std::lock_guard session_lock(g_session_mutex);
  if (!IsSessionActive() || !out_state) return false;
  if (user_index >= 2) return false;
  const auto& ti = g_session.CurrentInput(static_cast<uint8_t>(user_index));
  *out_state = {};
  out_state->packet_number = g_session.CurrentTick() + 1u;
  out_state->gamepad.buttons = ti.gamepad.buttons;
  out_state->gamepad.left_trigger = ti.gamepad.left_trigger;
  out_state->gamepad.right_trigger = ti.gamepad.right_trigger;
  out_state->gamepad.thumb_lx = ti.gamepad.thumb_lx;
  out_state->gamepad.thumb_ly = ti.gamepad.thumb_ly;
  out_state->gamepad.thumb_rx = ti.gamepad.thumb_rx;
  out_state->gamepad.thumb_ry = ti.gamepad.thumb_ry;
  return true;
}

bool CaptureLocalMouseEvent(const pvz::MouseInputEvent& ev) {
  if (!IsSessionActive()) return false;
  std::lock_guard lock(g_mouse_mutex);
  if (lobby_visible && ev.kind != MouseEventKind::Cancel) return true;
  QueueMouseInput(g_pending_local_mouse, ToNetMouseEvent(ev));
  return true;
}

bool CaptureLocalMouseBatch(std::span<const pvz::MouseInputEvent> events) {
  if (!IsSessionActive()) return false;
  std::lock_guard lock(g_mouse_mutex);
  for (const auto& ev : events) {
    if (lobby_visible && ev.kind != MouseEventKind::Cancel) continue;
    QueueMouseInput(g_pending_local_mouse, ToNetMouseEvent(ev));
  }
  return true;
}

SessionStats GetSessionStats() { std::lock_guard lock(g_view_mutex); return g_stats_view; }

NetRole GetSessionRole() {
  std::lock_guard lock(g_view_mutex);
  return (IsSessionActive() || IsHandshakePending()) ? g_role_view : NetRole::None;
}

uint8_t GetSessionInputDelay() {
  std::lock_guard lock(g_view_mutex);
  return (IsSessionActive() || IsHandshakePending()) ? g_delay_view : 0u;
}

bool GetSessionRelayed() { std::lock_guard lock(g_view_mutex); return g_relay_view; }

std::string GetSessionTransportLabel() { std::lock_guard lock(g_view_mutex); return g_transport_view; }

uint64_t GetPendingSteamLobbyId() {
  std::unique_lock session_lock(g_session_mutex, std::try_to_lock);
  if (!session_lock || !IsHandshakePending()) return 0;
  auto* t = dynamic_cast<SteamNetTransport*>(g_session.Transport());
  return t ? t->LobbyId() : 0;
}

void InviteSteamFriend() {
  const uint64_t lobby_id = GetPendingSteamLobbyId();
  if (lobby_id != 0 && SteamLoader::Api()) {
    SteamLoader::Api()->ActivateGameOverlayInviteDialog(lobby_id);
  }
}

uint32_t GetSteamAppIdCvar() { return REXCVAR_GET(pvz_steam_appid); }

uint16_t GetDiscoveryPort() {
  const uint32_t p = REXCVAR_GET(pvz_net_discovery_port);
  return (p > 0u && p <= 65535u) ? static_cast<uint16_t>(p) : kDefaultDiscoveryPort;
}

std::string GetStunServer() { return REXCVAR_GET(pvz_net_stun_server); }

}  // namespace pvz::net
