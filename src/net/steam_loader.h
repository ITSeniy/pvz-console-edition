#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace pvz::net {

enum class SteamLobbyType : int {
  Private = 0,
  FriendsOnly = 1,
  Public = 2,
  Invisible = 3,
};

enum class SteamConnectionState : int {
  None = 0,
  Connecting = 1,
  FindingRoute = 2,
  Connected = 3,
  ClosedByPeer = 4,
  ProblemDetectedLocally = 5,
};

struct SteamLobbyCreatedEvent {
  int result = 0;  // 1 == k_EResultOK
  uint64_t lobby_id = 0;
  uint64_t call = 0;
};

struct SteamLobbyEnterEvent {
  uint64_t lobby_id = 0;
  uint32_t enter_response = 0;  // 1 == k_EChatRoomEnterResponseSuccess
  uint64_t call = 0;
};

struct SteamConnectionStatusEvent {
  uint32_t conn = 0;
  uint64_t remote_steam_id = 0;
  SteamConnectionState state = SteamConnectionState::None;
  SteamConnectionState old_state = SteamConnectionState::None;
  int end_reason = 0;
  uint32_t listen_socket = 0;
};

struct SteamLobbyJoinRequestedEvent {
  uint64_t lobby_id = 0;
  uint64_t friend_steam_id = 0;
};

struct SteamEvents {
  std::vector<SteamLobbyCreatedEvent> lobby_created;
  std::vector<SteamLobbyEnterEvent> lobby_entered;
  std::vector<SteamConnectionStatusEvent> conn_status;
  std::vector<SteamLobbyJoinRequestedEvent> join_requested;
};

// Pure virtual Steamworks C-ABI facade so SteamNetTransport and tests run
// without Valve headers or steam_api64.dll installed.
class ISteamApi {
 public:
  static constexpr int kSendUnreliableNoNagle = 1;

  virtual ~ISteamApi() = default;

  virtual bool Init(uint32_t app_id = 0, std::string* error = nullptr) = 0;
  virtual void Shutdown() = 0;
  virtual bool IsInitialized() const = 0;
  virtual void RunCallbacks(SteamEvents* out_events) = 0;

  virtual uint64_t GetSteamID() = 0;
  virtual std::string GetPersonaName() = 0;
  virtual void ActivateGameOverlayInviteDialog(uint64_t lobby_id) = 0;

  virtual uint64_t CreateLobby(SteamLobbyType type, int max_members) = 0;
  virtual uint64_t JoinLobby(uint64_t lobby_id) = 0;
  virtual void LeaveLobby(uint64_t lobby_id) = 0;
  virtual uint64_t GetLobbyOwner(uint64_t lobby_id) = 0;
  virtual bool SetLobbyData(uint64_t lobby_id, const char* key, const char* value) = 0;
  virtual std::string GetLobbyData(uint64_t lobby_id, const char* key) = 0;

  virtual void InitRelayNetworkAccess() = 0;
  virtual uint32_t CreateListenSocketP2P(int local_virtual_port) = 0;
  virtual uint32_t ConnectP2P(uint64_t remote_steam_id, int remote_virtual_port) = 0;
  virtual int AcceptConnection(uint32_t conn) = 0;  // 1 == k_EResultOK
  virtual bool CloseConnection(uint32_t conn, int reason = 0, const char* debug = nullptr,
                               bool linger = false) = 0;
  virtual bool CloseListenSocket(uint32_t listen_socket) = 0;
  virtual int SendMessageToConnection(uint32_t conn, std::span<const uint8_t> data,
                                      int send_flags) = 0;
  // Receives up to 1 message into out_buffer; returns >0 bytes, 0 if empty, <0 on error.
  virtual int ReceiveMessageOnConnection(uint32_t conn, std::span<uint8_t> out_buffer) = 0;
};

// Dynamic runtime loader for steam_api64.dll, libsteam_api.so or libsteam_api.dylib
// using flat C-ABI symbols without Steamworks SDK headers.
class DynamicSteamApi final : public ISteamApi {
 public:
  DynamicSteamApi() = default;
  ~DynamicSteamApi() override;

  DynamicSteamApi(const DynamicSteamApi&) = delete;
  DynamicSteamApi& operator=(const DynamicSteamApi&) = delete;

  bool Init(uint32_t app_id = 0, std::string* error = nullptr) override;
  void Shutdown() override;
  bool IsInitialized() const override { return initialized_; }
  void RunCallbacks(SteamEvents* out_events) override;

  uint64_t GetSteamID() override;
  std::string GetPersonaName() override;
  void ActivateGameOverlayInviteDialog(uint64_t lobby_id) override;

  uint64_t CreateLobby(SteamLobbyType type, int max_members) override;
  uint64_t JoinLobby(uint64_t lobby_id) override;
  void LeaveLobby(uint64_t lobby_id) override;
  uint64_t GetLobbyOwner(uint64_t lobby_id) override;
  bool SetLobbyData(uint64_t lobby_id, const char* key, const char* value) override;
  std::string GetLobbyData(uint64_t lobby_id, const char* key) override;

  void InitRelayNetworkAccess() override;
  uint32_t CreateListenSocketP2P(int local_virtual_port) override;
  uint32_t ConnectP2P(uint64_t remote_steam_id, int remote_virtual_port) override;
  int AcceptConnection(uint32_t conn) override;
  bool CloseConnection(uint32_t conn, int reason = 0, const char* debug = nullptr,
                       bool linger = false) override;
  bool CloseListenSocket(uint32_t listen_socket) override;
  int SendMessageToConnection(uint32_t conn, std::span<const uint8_t> data,
                              int send_flags) override;
  int ReceiveMessageOnConnection(uint32_t conn, std::span<uint8_t> out_buffer) override;

  const std::string& LastError() const { return last_error_; }

 private:
  struct Impl;
  Impl* impl_ = nullptr;
  bool initialized_ = false;
  std::string last_error_;
};

// Shared process-wide Steam loader helper used by UI and CLI.
class SteamLoader {
 public:
  static bool Init(uint32_t app_id = 0);
  static void Shutdown();
  static bool IsAvailable();
  static ISteamApi* Api();
  static std::string LastError();
};

// Parses "+connect_lobby <lobby_id>" from the process command line if present.
std::string ExtractConnectLobbyFromCommandLine();

}  // namespace pvz::net
