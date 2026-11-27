#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include <rex/input/input.h>

#include "mouse_input.h"
#include "net/lockstep_session.h"

namespace pvz::net {

// True if --pvz_net_host or --pvz_net_join is configured.
bool IsNetConfigured();

// Fast atomic check: true only while a network lockstep session is active.
// When false (offline default), all hooks have zero overhead.
bool IsSessionActive();

// True while a client's in-RAM LawnPlayerInfo is temporarily overridden with
// the host's unlock snapshot (blocks overwriting client's game_0.dat on disk).
bool IsClientProfileOverridden();

// T38 lobby: non-blocking session start & handshake polling (does not freeze UI).
bool StartSessionAsync(const SessionConfig& config, std::string* error = nullptr);
bool StartSessionAsync(const SessionConfig& config, std::unique_ptr<INetTransport> transport,
                       std::string* error = nullptr);
bool StartSteamSessionAsync(bool is_host, uint64_t target_id, uint8_t input_delay,
                            std::string* error = nullptr);
bool IsHandshakePending();
void PollPendingHandshake();
void CancelPendingHandshake();
std::string LastSessionError();

// Blocking session start (used by CLI InitAndHandshake and tests).
bool StartSession(const SessionConfig& config);

// Builds a SessionConfig from the standard cvars (including T38 relay/room);
// callers may override role and endpoints.
SessionConfig BuildSessionConfig();

// Starts UDP socket and performs blocking HELLO/WELCOME handshake before module launch.
// Returns true if net is not configured or handshake succeeded.
bool InitAndHandshake();

// Cleanly closes the session (sends PKT_BYE, restores client profile if overridden,
// and logs summary statistics).
void Shutdown();

// Agreed deterministic parameters from PKT_WELCOME.
uint32_t SessionSeed();
uint32_t ClockEpoch();

// Called from sub_8247FFC0 hook around each logical update step.
void OnBeforeLogicalTick(uint64_t step, uint8_t* base);
void OnAfterLogicalTick(uint64_t step, uint8_t* base);

// Called from src/input/xinput_seam.cpp when IsSessionActive() is true.
// Returns true and fills out_state for user_index 0/1; false for >=2 or inactive.
bool TryGetNetGamepadState(uint32_t user_index, rex::input::X_INPUT_STATE* out_state);

// Called from src/mouse_bridge.cpp Publish* functions.
// Returns true if the event was intercepted by the net bridge (so mouse_bridge
// should NOT push it directly to the local MouseInputStream).
bool CaptureLocalMouseEvent(const pvz::MouseInputEvent& ev);
bool CaptureLocalMouseBatch(std::span<const pvz::MouseInputEvent> events);

// Guest LawnPlayerInfo snapshot helpers (also covered by unit tests).
bool CaptureGuestProfileSnapshot(const uint8_t* base, uint32_t profile_addr,
                                 PktHostUnlockSnapshot* out);
bool ApplyHostProfileSnapshot(uint8_t* base, uint32_t profile_addr,
                              const PktHostUnlockSnapshot& host_snap,
                              PktHostUnlockSnapshot* client_backup_out);
bool RestoreGuestProfileSnapshot(uint8_t* base, uint32_t profile_addr,
                                 const PktHostUnlockSnapshot& backup);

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
std::string GetPendingSteamStatus();
void InviteSteamFriend();
uint32_t GetSteamAppIdCvar();
uint16_t GetDiscoveryPort();
std::string GetStunServer();

}  // namespace pvz::net
