#include "net/net_input_bridge.h"

#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "game_content_lock.h"
#include "guest_memory.h"
#include "input/input_backend.h"
#include "mouse_bridge.h"
#include "net/state_hash.h"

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
REXCVAR_DEFINE_STRING(pvz_net_desync_dump, "", "Network",
                      "T37 path to write diagnostic state dump on desync (default logs/net-desync-tick-<T>.json)");

namespace pvz {
void InjectNetMouseEvents(std::span<const MouseInputEvent> events);
void ObserveNetPadActivity(uint32_t slot, PadSample sample);
}  // namespace pvz

namespace pvz::net {

namespace {

std::atomic<bool> g_session_active{false};
std::atomic<bool> g_stop_requested{false};
std::atomic<bool> g_abort_requested{false};
std::atomic<uint32_t> g_session_seed{42u};
std::atomic<uint32_t> g_clock_epoch{1792195200u};

LockstepSession g_session;
std::mutex g_mouse_mutex;
std::vector<NetMouseEvent> g_pending_local_mouse;
const uint8_t* g_current_base = nullptr;
bool g_desync_dump_written = false;

std::array<pvz::PadActivity, 2> g_net_pad_activity{};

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

}  // namespace

bool IsNetConfigured() {
  return REXCVAR_GET(pvz_net_host) != 0u || !REXCVAR_GET(pvz_net_join).empty();
}

bool IsSessionActive() { return g_session_active.load(std::memory_order_relaxed); }

uint32_t SessionSeed() { return g_session_seed.load(std::memory_order_relaxed); }

uint32_t ClockEpoch() { return g_clock_epoch.load(std::memory_order_relaxed); }

bool InitAndHandshake() {
  if (!IsNetConfigured()) return true;

  g_stop_requested.store(false, std::memory_order_relaxed);
  g_abort_requested.store(false, std::memory_order_relaxed);
  g_desync_dump_written = false;
  g_net_pad_activity = {};

  SessionConfig cfg{};
  const uint32_t host_port = REXCVAR_GET(pvz_net_host);
  const std::string join_addr = REXCVAR_GET(pvz_net_join);
  if (host_port != 0u && !join_addr.empty()) {
    REXLOG_ERROR("PvZ net: cannot set both --pvz_net_host and --pvz_net_join");
    return false;
  }

  if (host_port != 0u) {
    if (host_port > 65535u) {
      REXLOG_ERROR("PvZ net: invalid host port {}", host_port);
      return false;
    }
    cfg.role = NetRole::Host;
    cfg.host_port = static_cast<uint16_t>(host_port);
  } else {
    const auto ep = ParseEndpoint(join_addr);
    if (!ep) {
      REXLOG_ERROR("PvZ net: invalid --pvz_net_join endpoint '{}'", join_addr);
      return false;
    }
    cfg.role = NetRole::Client;
    cfg.remote_endpoint = *ep;
  }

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

  cfg.input_delay = static_cast<uint8_t>(std::clamp<uint32_t>(REXCVAR_GET(pvz_net_delay), 1u, 16u));
  cfg.hash_interval =
      static_cast<uint16_t>(std::min<uint32_t>(REXCVAR_GET(pvz_net_hash_interval), 65535u));
  cfg.cursor_mode = (rex::cvar::Query<std::string>("pvz_cursor_mode") == "pc") ? 1u : 0u;
  cfg.unlock_flags = (rex::cvar::Query<bool>("pvz_test_unlock") ? 1u : 0u) |
                     (rex::cvar::Query<bool>("pvz_full_version") ? 2u : 0u);
  cfg.disconnect_timeout_ms = 5000u;
  cfg.initial_tick_timeout_ms = 20000u;
  cfg.handshake_timeout_ms = 60000u;
  cfg.redundancy_window = 6u;

  // Enforce deterministic runtime policy for the duration of the network session.
  rex::cvar::SetFlagByName("pvz_gamepad_repeat_fix", "true");
  rex::cvar::SetFlagByName("pvz_pause_on_focus_loss", "false");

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

  std::string err;
  if (!g_session.Start(cfg, &err)) {
    REXLOG_ERROR("PvZ net failed to start: {}", err);
    return false;
  }

  if (!g_session.WaitForHandshake(cfg.handshake_timeout_ms, &g_stop_requested)) {
    REXLOG_ERROR("PvZ net handshake failed or timed out");
    g_session.Shutdown(1);
    return false;
  }

  g_session_seed.store(g_session.SessionSeed(), std::memory_order_relaxed);
  g_clock_epoch.store(g_session.ClockEpoch(), std::memory_order_relaxed);
  rex::cvar::SetFlagByName("pvz_cursor_mode", g_session.CursorMode() ? "pc" : "console");
  pvz::NotifyMouseModeChanged();

  g_session_active.store(true, std::memory_order_release);
  REXLOG_INFO("PvZ net lockstep active: role={} delay={} hash_interval={} seed={} epoch={}",
              g_session.Role() == NetRole::Host ? "host" : "client",
              g_session.InputDelay(), g_session.HashInterval(),
              g_session.SessionSeed(), g_session.ClockEpoch());
  return true;
}

void Shutdown() {
  g_stop_requested.store(true, std::memory_order_relaxed);
  if (!g_session_active.exchange(false, std::memory_order_acq_rel)) {
    return;
  }
  const auto s = g_session.Stats();
  REXLOG_INFO(
      "PvZ net summary: role={} ticks={} sent={} ({} B) recv={} ({} B) resends={} stalls={} "
      "hashes={} desyncs={} rtt_us(n={}, min={:.1f}, avg={:.1f}, max={:.1f})",
      g_session.Role() == NetRole::Host ? "host" : "client", s.ticks_completed, s.packets_sent,
      s.bytes_sent, s.packets_received, s.bytes_received, s.resends, s.wait_stalls,
      s.hashes_checked, s.desync_count, s.rtt_samples, s.rtt_us_min, s.rtt_us_avg, s.rtt_us_max);
  g_session.Shutdown(0);
}

void OnBeforeLogicalTick(uint64_t step, uint8_t* base) {
  using rex::X_RESULT;
  if (!IsSessionActive()) return;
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

  std::vector<NetMouseEvent> local_mouse;
  {
    std::lock_guard lock(g_mouse_mutex);
    if (g_session.LocalSlot() == 0 && !g_pending_local_mouse.empty()) {
      local_mouse.swap(g_pending_local_mouse);
    } else {
      g_pending_local_mouse.clear();
    }
  }

  const uint8_t flags =
      (rex::cvar::Query<std::string>("pvz_cursor_mode") == "pc") ? NetTickInput::kFlagPcCursorMode
                                                                 : 0u;
  if (!g_session.BeginTick(static_cast<uint32_t>(step), local_pad, std::move(local_mouse), flags,
                           &g_stop_requested)) {
    REXLOG_WARN("PvZ net lockstep ended at tick {} (state={})", step,
                static_cast<int>(g_session.State()));
    Shutdown();
    return;
  }

  // Apply lockstepped tick inputs identically on both Host and Client.
  for (uint32_t slot = 0; slot < 2; ++slot) {
    const auto& ti = g_session.CurrentInput(static_cast<uint8_t>(slot));
    const auto sample = ToPadSample(ti.gamepad);
    if (g_net_pad_activity[slot].Observe(sample)) {
      pvz::ObserveNetPadActivity(slot, sample);
    }
  }

  const auto& p1 = g_session.CurrentInput(0);
  if (!p1.mouse_events.empty()) {
    std::vector<pvz::MouseInputEvent> events;
    events.reserve(p1.mouse_events.size());
    for (const auto& m : p1.mouse_events) {
      events.push_back(FromNetMouseEvent(m));
    }
    pvz::InjectNetMouseEvents(events);
  }
}

void OnAfterLogicalTick(uint64_t step, uint8_t* base) {
  if (!IsSessionActive()) return;
  g_current_base = base;

  // Only hash and verify once the game has left the async loading screen (scene >= 1),
  // matching state_dump.cpp's gate to avoid comparing background loading thread progress.
  bool past_loading = false;
  if (base) {
    const uint32_t app = pvz::guest::Read(base, kDefaultAppGlobalAddr);
    if (app && pvz::guest::Read(base, app + 0x9D0) >= 1u) {
      past_loading = true;
    }
  }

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

  if (g_abort_requested.load(std::memory_order_relaxed)) {
    Shutdown();
    std::_Exit(2);
  }
}

bool TryGetNetGamepadState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state) {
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
  if (g_session.LocalSlot() == 0) {
    std::lock_guard lock(g_mouse_mutex);
    if (g_pending_local_mouse.size() < kMaxMouseEventsPerTick) {
      g_pending_local_mouse.push_back(ToNetMouseEvent(ev));
    }
  }
  return true;
}

bool CaptureLocalMouseBatch(std::span<const pvz::MouseInputEvent> events) {
  if (!IsSessionActive()) return false;
  if (g_session.LocalSlot() == 0) {
    std::lock_guard lock(g_mouse_mutex);
    for (const auto& ev : events) {
      if (g_pending_local_mouse.size() >= kMaxMouseEventsPerTick) break;
      g_pending_local_mouse.push_back(ToNetMouseEvent(ev));
    }
  }
  return true;
}

SessionStats GetSessionStats() { return g_session.Stats(); }

}  // namespace pvz::net
