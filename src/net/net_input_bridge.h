#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include <rex/input/input.h>
#include <rex/ppc/context.h>

#include "mouse_input.h"
#include "net/lockstep_session.h"

namespace pvz::net {

// True if --pvz_net_host or --pvz_net_join is configured.
bool IsNetConfigured();

// Fast atomic check: true only while a network lockstep session is active.
// When false (offline default), all hooks have zero overhead.
bool IsSessionActive();

// Writes and deletes stay disabled until a safe, offline main-menu update.
void RestoreLocalProfile(PPCContext& ctx, uint8_t* base, uint32_t app);
bool IsClientProfileOverridden();
enum class ProfileNotice { None, ReturnToMenu, ReadFailed };
ProfileNotice TakeProfileNotice();

// T38 lobby: non-blocking session start & handshake polling (does not freeze UI).
bool StartSessionAsync(const SessionConfig& config, std::string* error = nullptr);
bool StartSessionAsync(const SessionConfig& config, std::unique_ptr<INetTransport> transport,
                       std::string* error = nullptr);
bool StartSteamSessionAsync(bool is_host, uint64_t target_id, uint8_t input_delay,
                            std::string* error = nullptr);
bool IsHandshakePending();
void PollPendingHandshake(PPCContext& ctx, uint8_t* base);
void CancelPendingHandshake();
std::string LastSessionError();

// Blocking session start (used by CLI InitAndHandshake and tests).
bool StartSession(const SessionConfig& config);

// Builds a SessionConfig from the standard cvars (including T38 relay/room);
// callers may override role and endpoints.
SessionConfig BuildSessionConfig(bool resolve_cli_relay = true);

// Starts UDP socket and performs blocking HELLO/WELCOME handshake before module launch.
// Returns true if net is not configured or handshake succeeded.
bool InitAndHandshake();

// The lobby requests cancellation. Only the owner closes the active transport.
void RequestDisconnect();
void ServicePausedDisconnect();
uint32_t SessionSteps();
void Shutdown();

// Agreed deterministic parameters from PKT_WELCOME.
uint32_t SessionSeed();
uint32_t ClockEpoch();

// Called from sub_8247FFC0 hook around each logical update step.
// Modal guest dialogs can run nested updates before the outer one returns.
struct SessionTick { uint64_t session; uint32_t step; };
std::optional<SessionTick> OnBeforeLogicalTick(uint8_t* base);
void OnAfterLogicalTick(uint8_t* base, SessionTick tick);

// Called from src/input/xinput_seam.cpp when IsSessionActive() is true.
// Returns true and fills out_state for user_index 0/1; false for >=2 or inactive.
bool TryGetNetGamepadState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state);

// Called from src/mouse_bridge.cpp Publish* functions.
// Returns true if the event was intercepted by the net bridge (so mouse_bridge
// should NOT push it directly to the local MouseInputStream).
bool CaptureLocalMouseEvent(const pvz::MouseInputEvent& ev);
bool CaptureLocalMouseBatch(std::span<const pvz::MouseInputEvent> events);

// T38: called from src/io/io_seam.cpp XUserReadProfileSettings on Client so the
// game's own Xbox profile loader parses Host's exact 63E83FFF/E/D blobs in RAM
// without touching Client's local files on disk.
bool TryReadHostProfileSetting(uint32_t setting_id, std::vector<uint8_t>* out_bytes,
                               bool* out_present);

// Current session statistics snapshot.
SessionStats GetSessionStats();

// T38/T39 lobby HUD: agreed role/input delay, transport label, and Steam lobby state.
NetRole GetSessionRole();
uint8_t GetSessionInputDelay();
bool GetSessionRelayed();
std::string GetSessionTransportLabel();
uint64_t GetPendingSteamLobbyId();
void InviteSteamFriend();
uint32_t GetSteamAppIdCvar();
uint16_t GetDiscoveryPort();
std::string GetStunServer();

}  // namespace pvz::net
