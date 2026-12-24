#include "net/steam_loader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#include <mach-o/dyld.h>
#endif
#endif

namespace pvz::net {

namespace {

// Flat Steamworks C-ABI constants & binary-compatible structs (no SDK headers).
constexpr int kCallbackLobbyEnter = 504;                  // k_iSteamMatchmakingCallbacks + 4
constexpr int kCallbackLobbyCreated = 513;                // k_iSteamMatchmakingCallbacks + 13
constexpr int kCallbackGameLobbyJoinRequested = 333;      // k_iSteamFriendsCallbacks + 33
constexpr int kCallbackSteamAPICallCompleted = 703;       // k_iSteamUtilsCallbacks + 3
constexpr int kCallbackNetConnectionStatusChanged = 1221; // k_iSteamNetworkingSocketsCallbacks + 1

constexpr int kSteamNetworkingIdentityTypeSteamID = 16;

struct SteamNetworkingIdentityRaw {
  int32_t type = 0;
  int32_t size = 0;
  uint64_t steam_id = 0;
  uint8_t pad[120]{};
};
static_assert(sizeof(SteamNetworkingIdentityRaw) == 136);

struct SteamCallbackMsgRaw {
  int32_t steam_user = 0;
  int32_t callback_id = 0;
  uint8_t* pub_param = nullptr;
  int32_t param_size = 0;
};

struct SteamAPICallCompletedRaw {
  uint64_t async_call = 0;
  int32_t callback_id = 0;
  uint32_t param_size = 0;
};

struct SteamNetworkingMessageRaw {
  void* data = nullptr;
  int32_t size = 0;
  uint32_t conn = 0;
  SteamNetworkingIdentityRaw identity_peer{};
  int64_t conn_user_data = 0;
  int64_t usec_time_received = 0;
  int64_t message_number = 0;
  void (*free_data)(SteamNetworkingMessageRaw*) = nullptr;
  void (*release)(SteamNetworkingMessageRaw*) = nullptr;
};
static_assert(offsetof(SteamNetworkingMessageRaw, identity_peer) == 16);
static_assert(offsetof(SteamNetworkingMessageRaw, release) == 184);

#ifdef _WIN32
using LibHandle = HMODULE;
#else
using LibHandle = void*;
#endif

std::filesystem::path ExecutableDir() {
#ifdef _WIN32
  std::array<wchar_t, 4096> buf{};
  const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  if (len > 0 && len < buf.size()) {
    return std::filesystem::path(buf.data()).parent_path();
  }
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buf(size);
  if (size && _NSGetExecutablePath(buf.data(), &size) == 0) {
    std::error_code ec;
    const auto path = std::filesystem::canonical(buf.data(), ec);
    if (!ec) return path.parent_path();
  }
#else
  std::array<char, 4096> buf{};
  const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
  if (len > 0) {
    buf[static_cast<size_t>(len)] = '\0';
    return std::filesystem::path(buf.data()).parent_path();
  }
#endif
  return {};
}

LibHandle LoadSteamLibrary(std::string* error) {
  const auto exe_dir = ExecutableDir();
#ifdef _WIN32
  const wchar_t* dll_name = L"steam_api64.dll";
  if (!exe_dir.empty()) {
    const auto candidate = exe_dir / dll_name;
    if (std::filesystem::exists(candidate)) {
      if (HMODULE h = LoadLibraryW(candidate.c_str())) return h;
    }
  }
  if (HMODULE h = LoadLibraryW(dll_name)) return h;
  if (error) {
    *error = "steam_api64.dll not found beside executable or in PATH (err=" +
             std::to_string(GetLastError()) + ")";
  }
  return nullptr;
#else
#ifdef __APPLE__
  const char* so_name = "libsteam_api.dylib";
#else
  const char* so_name = "libsteam_api.so";
#endif
  if (!exe_dir.empty()) {
    const auto candidate = exe_dir / so_name;
    if (std::filesystem::exists(candidate)) {
      if (void* h = dlopen(candidate.c_str(), RTLD_NOW)) return h;
    }
  }
  if (void* h = dlopen(so_name, RTLD_NOW)) return h;
  if (error) {
    const char* dl_err = dlerror();
    *error = std::string(so_name) + " not found: " + (dl_err ? dl_err : "dlopen failed");
  }
  return nullptr;
#endif
}

void UnloadSteamLibrary(LibHandle lib) {
  if (!lib) return;
#ifdef _WIN32
  FreeLibrary(lib);
#else
  dlclose(lib);
#endif
}

void* LookupSymbol(LibHandle lib, const char* name) {
  if (!lib || !name) return nullptr;
#ifdef _WIN32
  return reinterpret_cast<void*>(GetProcAddress(lib, name));
#else
  return dlsym(lib, name);
#endif
}

template <typename Fn>
Fn LookupFirst(LibHandle lib, std::initializer_list<const char*> names) {
  for (const char* name : names) {
    if (void* sym = LookupSymbol(lib, name)) {
      return reinterpret_cast<Fn>(sym);
    }
  }
  return nullptr;
}

uint64_t ReadU64(const uint8_t* p) {
  uint64_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

uint32_t ReadU32(const uint8_t* p) {
  uint32_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

int32_t ReadI32(const uint8_t* p) {
  int32_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

void SetEnvAppId(uint32_t app_id) {
  if (app_id == 0) return;
  const std::string val = std::to_string(app_id);
#ifdef _WIN32
  _putenv_s("SteamAppId", val.c_str());
  _putenv_s("SteamGameId", val.c_str());
#else
  setenv("SteamAppId", val.c_str(), 1);
  setenv("SteamGameId", val.c_str(), 1);
#endif
}

}  // namespace

struct DynamicSteamApi::Impl {
  LibHandle lib = nullptr;

  // Lifecycle & dispatch
  bool (*fn_Init)() = nullptr;
  int (*fn_InitFlat)(char* out_err) = nullptr;
  void (*fn_Shutdown)() = nullptr;
  int32_t (*fn_GetHSteamPipe)() = nullptr;
  void (*fn_ManualDispatch_Init)() = nullptr;
  void (*fn_ManualDispatch_RunFrame)(int32_t pipe) = nullptr;
  bool (*fn_ManualDispatch_GetNextCallback)(int32_t pipe, SteamCallbackMsgRaw* msg) = nullptr;
  void (*fn_ManualDispatch_FreeLastCallback)(int32_t pipe) = nullptr;
  bool (*fn_ManualDispatch_GetAPICallResult)(int32_t pipe, uint64_t async_call, void* callback,
                                             int cub_callback, int callback_expected,
                                             bool* failed) = nullptr;

  // Interface accessors
  void* (*fn_SteamUser)() = nullptr;
  void* (*fn_SteamFriends)() = nullptr;
  void* (*fn_SteamMatchmaking)() = nullptr;
  void* (*fn_SteamNetworkingSockets)() = nullptr;
  void* (*fn_SteamNetworkingUtils)() = nullptr;

  // ISteamUser
  uint64_t (*fn_User_GetSteamID)(void* self) = nullptr;

  // ISteamFriends
  const char* (*fn_Friends_GetPersonaName)(void* self) = nullptr;
  void (*fn_Friends_ActivateGameOverlayInviteDialog)(void* self, uint64_t lobby_id) = nullptr;

  // ISteamMatchmaking
  uint64_t (*fn_Matchmaking_CreateLobby)(void* self, int lobby_type, int max_members) = nullptr;
  uint64_t (*fn_Matchmaking_JoinLobby)(void* self, uint64_t lobby_id) = nullptr;
  void (*fn_Matchmaking_LeaveLobby)(void* self, uint64_t lobby_id) = nullptr;
  uint64_t (*fn_Matchmaking_GetLobbyOwner)(void* self, uint64_t lobby_id) = nullptr;
  bool (*fn_Matchmaking_SetLobbyData)(void* self, uint64_t lobby_id, const char* key,
                                      const char* value) = nullptr;
  const char* (*fn_Matchmaking_GetLobbyData)(void* self, uint64_t lobby_id,
                                             const char* key) = nullptr;

  // ISteamNetworkingUtils
  void (*fn_NetUtils_InitRelayNetworkAccess)(void* self) = nullptr;

  // ISteamNetworkingSockets
  uint32_t (*fn_Sockets_CreateListenSocketP2P)(void* self, int local_vport, int n_options,
                                               const void* options) = nullptr;
  uint32_t (*fn_Sockets_ConnectP2P)(void* self, const SteamNetworkingIdentityRaw* identity,
                                    int remote_vport, int n_options,
                                    const void* options) = nullptr;
  int (*fn_Sockets_AcceptConnection)(void* self, uint32_t conn) = nullptr;
  bool (*fn_Sockets_CloseConnection)(void* self, uint32_t conn, int reason, const char* debug,
                                     bool linger) = nullptr;
  bool (*fn_Sockets_CloseListenSocket)(void* self, uint32_t listen_socket) = nullptr;
  int (*fn_Sockets_SendMessageToConnection)(void* self, uint32_t conn, const void* data,
                                            uint32_t cb_data, int send_flags,
                                            int64_t* out_msg_num) = nullptr;
  int (*fn_Sockets_ReceiveMessagesOnConnection)(void* self, uint32_t conn,
                                                SteamNetworkingMessageRaw** out_msgs,
                                                int max_msgs) = nullptr;
};

DynamicSteamApi::~DynamicSteamApi() { Shutdown(); }

bool DynamicSteamApi::Init(uint32_t app_id, std::string* error) {
  Shutdown();
  last_error_.clear();

  std::string load_err;
  LibHandle lib = LoadSteamLibrary(&load_err);
  if (!lib) {
    last_error_ = load_err;
    if (error) *error = last_error_;
    return false;
  }

  auto impl = std::make_unique<Impl>();
  impl->lib = lib;

  impl->fn_Init = reinterpret_cast<bool (*)()>(LookupSymbol(lib, "SteamAPI_Init"));
  impl->fn_InitFlat =
      reinterpret_cast<int (*)(char*)>(LookupSymbol(lib, "SteamAPI_InitFlat"));
  impl->fn_Shutdown = reinterpret_cast<void (*)()>(LookupSymbol(lib, "SteamAPI_Shutdown"));
  impl->fn_GetHSteamPipe =
      reinterpret_cast<int32_t (*)()>(LookupSymbol(lib, "SteamAPI_GetHSteamPipe"));
  impl->fn_ManualDispatch_Init =
      reinterpret_cast<void (*)()>(LookupSymbol(lib, "SteamAPI_ManualDispatch_Init"));
  impl->fn_ManualDispatch_RunFrame =
      reinterpret_cast<void (*)(int32_t)>(LookupSymbol(lib, "SteamAPI_ManualDispatch_RunFrame"));
  impl->fn_ManualDispatch_GetNextCallback =
      reinterpret_cast<bool (*)(int32_t, SteamCallbackMsgRaw*)>(
          LookupSymbol(lib, "SteamAPI_ManualDispatch_GetNextCallback"));
  impl->fn_ManualDispatch_FreeLastCallback = reinterpret_cast<void (*)(int32_t)>(
      LookupSymbol(lib, "SteamAPI_ManualDispatch_FreeLastCallback"));
  impl->fn_ManualDispatch_GetAPICallResult =
      reinterpret_cast<bool (*)(int32_t, uint64_t, void*, int, int, bool*)>(
          LookupSymbol(lib, "SteamAPI_ManualDispatch_GetAPICallResult"));

  impl->fn_SteamUser = LookupFirst<void* (*)()>(
      lib, {"SteamAPI_SteamUser_v023", "SteamAPI_SteamUser_v021", "SteamAPI_SteamUser_v020",
            "SteamAPI_SteamUser_v019"});
  impl->fn_SteamFriends = LookupFirst<void* (*)()>(
      lib, {"SteamAPI_SteamFriends_v018", "SteamAPI_SteamFriends_v017",
            "SteamAPI_SteamFriends_v015"});
  impl->fn_SteamMatchmaking =
      LookupFirst<void* (*)()>(lib, {"SteamAPI_SteamMatchmaking_v009"});
  impl->fn_SteamNetworkingSockets = LookupFirst<void* (*)()>(
      lib, {"SteamAPI_SteamNetworkingSockets_SteamAPI_v012",
            "SteamAPI_SteamNetworkingSockets_SteamAPI_v011",
            "SteamAPI_SteamNetworkingSockets_SteamAPI_v009"});
  impl->fn_SteamNetworkingUtils = LookupFirst<void* (*)()>(
      lib, {"SteamAPI_SteamNetworkingUtils_SteamAPI_v004",
            "SteamAPI_SteamNetworkingUtils_SteamAPI_v003"});

  impl->fn_User_GetSteamID =
      reinterpret_cast<uint64_t (*)(void*)>(LookupSymbol(lib, "SteamAPI_ISteamUser_GetSteamID"));
  impl->fn_Friends_GetPersonaName = reinterpret_cast<const char* (*)(void*)>(
      LookupSymbol(lib, "SteamAPI_ISteamFriends_GetPersonaName"));
  impl->fn_Friends_ActivateGameOverlayInviteDialog =
      reinterpret_cast<void (*)(void*, uint64_t)>(
          LookupSymbol(lib, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog"));

  impl->fn_Matchmaking_CreateLobby = reinterpret_cast<uint64_t (*)(void*, int, int)>(
      LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_CreateLobby"));
  impl->fn_Matchmaking_JoinLobby = reinterpret_cast<uint64_t (*)(void*, uint64_t)>(
      LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_JoinLobby"));
  impl->fn_Matchmaking_LeaveLobby = reinterpret_cast<void (*)(void*, uint64_t)>(
      LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_LeaveLobby"));
  impl->fn_Matchmaking_GetLobbyOwner = reinterpret_cast<uint64_t (*)(void*, uint64_t)>(
      LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_GetLobbyOwner"));
  impl->fn_Matchmaking_SetLobbyData =
      reinterpret_cast<bool (*)(void*, uint64_t, const char*, const char*)>(
          LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_SetLobbyData"));
  impl->fn_Matchmaking_GetLobbyData =
      reinterpret_cast<const char* (*)(void*, uint64_t, const char*)>(
          LookupSymbol(lib, "SteamAPI_ISteamMatchmaking_GetLobbyData"));

  impl->fn_NetUtils_InitRelayNetworkAccess = reinterpret_cast<void (*)(void*)>(
      LookupSymbol(lib, "SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess"));

  impl->fn_Sockets_CreateListenSocketP2P =
      reinterpret_cast<uint32_t (*)(void*, int, int, const void*)>(
          LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P"));
  impl->fn_Sockets_ConnectP2P = reinterpret_cast<uint32_t (*)(
      void*, const SteamNetworkingIdentityRaw*, int, int, const void*)>(
      LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_ConnectP2P"));
  impl->fn_Sockets_AcceptConnection = reinterpret_cast<int (*)(void*, uint32_t)>(
      LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_AcceptConnection"));
  impl->fn_Sockets_CloseConnection =
      reinterpret_cast<bool (*)(void*, uint32_t, int, const char*, bool)>(
          LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_CloseConnection"));
  impl->fn_Sockets_CloseListenSocket = reinterpret_cast<bool (*)(void*, uint32_t)>(
      LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_CloseListenSocket"));
  impl->fn_Sockets_SendMessageToConnection =
      reinterpret_cast<int (*)(void*, uint32_t, const void*, uint32_t, int, int64_t*)>(
          LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_SendMessageToConnection"));
  impl->fn_Sockets_ReceiveMessagesOnConnection =
      reinterpret_cast<int (*)(void*, uint32_t, SteamNetworkingMessageRaw**, int)>(
          LookupSymbol(lib, "SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection"));

  const bool has_init = (impl->fn_InitFlat != nullptr || impl->fn_Init != nullptr);
  const bool has_core =
      impl->fn_ManualDispatch_Init && impl->fn_ManualDispatch_RunFrame &&
      impl->fn_ManualDispatch_GetNextCallback && impl->fn_ManualDispatch_FreeLastCallback &&
      impl->fn_ManualDispatch_GetAPICallResult && impl->fn_GetHSteamPipe &&
      impl->fn_Sockets_CloseListenSocket &&
      has_init && impl->fn_Shutdown && impl->fn_SteamUser && impl->fn_SteamFriends &&
      impl->fn_SteamMatchmaking && impl->fn_SteamNetworkingSockets &&
      impl->fn_User_GetSteamID && impl->fn_Friends_GetPersonaName &&
      impl->fn_Matchmaking_CreateLobby && impl->fn_Matchmaking_JoinLobby &&
      impl->fn_Matchmaking_LeaveLobby && impl->fn_Matchmaking_GetLobbyOwner &&
      impl->fn_Sockets_CreateListenSocketP2P && impl->fn_Sockets_ConnectP2P &&
      impl->fn_Sockets_AcceptConnection && impl->fn_Sockets_CloseConnection &&
      impl->fn_Sockets_SendMessageToConnection && impl->fn_Sockets_ReceiveMessagesOnConnection;

  if (!has_core) {
    last_error_ = "Steamworks library is missing required flat C-ABI exports (SDK 1.48+ required)";
    UnloadSteamLibrary(lib);
    if (error) *error = last_error_;
    return false;
  }

  SetEnvAppId(app_id);

  bool init_ok = false;
  if (impl->fn_InitFlat) {
    std::array<char, 1024> err_msg{};
    const int res = impl->fn_InitFlat(err_msg.data());
    init_ok = (res == 0);
    if (!init_ok) {
      last_error_ = err_msg[0] ? std::string(err_msg.data())
                               : ("SteamAPI_InitFlat failed (code=" + std::to_string(res) + ")");
    }
  } else {
    init_ok = impl->fn_Init();
    if (!init_ok) {
      last_error_ = "SteamAPI_Init failed (is Steam running and steam_appid.txt present?)";
    }
  }

  if (!init_ok) {
    UnloadSteamLibrary(lib);
    if (error) *error = last_error_;
    return false;
  }

  impl->fn_ManualDispatch_Init();

  impl_ = impl.release();
  initialized_ = true;
  return true;
}

void DynamicSteamApi::Shutdown() {
  if (!impl_) return;
  if (initialized_ && impl_->fn_Shutdown) {
    impl_->fn_Shutdown();
  }
  initialized_ = false;
  UnloadSteamLibrary(impl_->lib);
  delete impl_;
  impl_ = nullptr;
}

void DynamicSteamApi::RunCallbacks(SteamEvents* out_events) {
  if (!initialized_ || !impl_) return;

  auto decode_callback = [&](int callback_id, const uint8_t* data, int size) {
    if (!out_events || !data) return;
    // Lobby broadcasts can duplicate a call result and have no request ID.
    // Only the matching manual-dispatch completion can advance a session.
    if (callback_id == kCallbackGameLobbyJoinRequested && size >= 16) {
      SteamLobbyJoinRequestedEvent ev{};
      ev.lobby_id = ReadU64(data);
      ev.friend_steam_id = ReadU64(data + 8);
      out_events->join_requested.push_back(ev);
    } else if (callback_id == kCallbackSteamAPICallCompleted && size >= 16) {
      SteamAPICallCompletedRaw completed{};
      std::memcpy(&completed, data, sizeof(completed));
      const bool create = completed.callback_id == kCallbackLobbyCreated;
      if (!create && completed.callback_id != kCallbackLobbyEnter) return;

      std::array<uint8_t, 64> result{};
      const auto bytes = completed.param_size;
      bool failed = false;
      const bool ok = bytes <= result.size() && bytes >= (create ? 12u : 20u) &&
          impl_->fn_ManualDispatch_GetAPICallResult(
              impl_->fn_GetHSteamPipe(), completed.async_call, result.data(),
              static_cast<int>(bytes), completed.callback_id, &failed) && !failed;
      if (create) {
        SteamLobbyCreatedEvent ev{};
        ev.call = completed.async_call;
        if (ok) {
          ev.result = ReadI32(result.data());
          ev.lobby_id = ReadU64(result.data() + (bytes >= 16 ? 8 : 4));
        }
        out_events->lobby_created.push_back(ev);
      } else {
        SteamLobbyEnterEvent ev{};
        ev.call = completed.async_call;
        if (ok) {
          ev.lobby_id = ReadU64(result.data());
          ev.enter_response = ReadU32(result.data() + 16);
        }
        out_events->lobby_entered.push_back(ev);
      }
    } else if (callback_id == kCallbackNetConnectionStatusChanged && size >= 200) {
      SteamConnectionStatusEvent ev{};
      ev.conn = ReadU32(data);
      // m_info starts at offset 8 on pack(8) (Win64) or offset 4 on pack(4) (Linux).
#ifdef _WIN32
      constexpr size_t info_off = 8;
#else
      constexpr size_t info_off = 4;
#endif
      if (static_cast<size_t>(size) >= info_off + 196u) {
        const uint8_t* info = data + info_off;
        const int32_t id_type = ReadI32(info);
        if (id_type == kSteamNetworkingIdentityTypeSteamID) {
          ev.remote_steam_id = ReadU64(info + 8);
        }
        // SteamNetConnectionInfo_t: identity(136) + userData(8) + listenSocket(4) +
        // addrRemote(18) + pad(2) + popRemote(4) + popRelay(4) = 176 -> m_eState, 180 -> m_eEndReason.
        ev.listen_socket = ReadU32(info + 144);
        ev.state = static_cast<SteamConnectionState>(ReadI32(info + 176));
        ev.end_reason = ReadI32(info + 180);
        // m_eOldState sits right after m_info (sizeof(SteamNetConnectionInfo_t) == 696).
        if (static_cast<size_t>(size) >= info_off + 700u) {
          ev.old_state = static_cast<SteamConnectionState>(ReadI32(info + 696));
        }
        out_events->conn_status.push_back(ev);
      }
    }
  };

  const int32_t pipe = impl_->fn_GetHSteamPipe();
  impl_->fn_ManualDispatch_RunFrame(pipe);
  SteamCallbackMsgRaw msg{};
  while (impl_->fn_ManualDispatch_GetNextCallback(pipe, &msg)) {
    decode_callback(msg.callback_id, msg.pub_param, msg.param_size);
    impl_->fn_ManualDispatch_FreeLastCallback(pipe);
  }
}

uint64_t DynamicSteamApi::GetSteamID() {
  if (!initialized_ || !impl_) return 0;
  void* user = impl_->fn_SteamUser();
  return user ? impl_->fn_User_GetSteamID(user) : 0;
}

std::string DynamicSteamApi::GetPersonaName() {
  if (!initialized_ || !impl_) return {};
  void* friends = impl_->fn_SteamFriends();
  if (!friends) return {};
  const char* name = impl_->fn_Friends_GetPersonaName(friends);
  return name ? std::string(name) : std::string{};
}

void DynamicSteamApi::ActivateGameOverlayInviteDialog(uint64_t lobby_id) {
  if (!initialized_ || !impl_ || !impl_->fn_Friends_ActivateGameOverlayInviteDialog) return;
  void* friends = impl_->fn_SteamFriends();
  if (friends) impl_->fn_Friends_ActivateGameOverlayInviteDialog(friends, lobby_id);
}

uint64_t DynamicSteamApi::CreateLobby(SteamLobbyType type, int max_members) {
  if (!initialized_ || !impl_) return 0;
  void* mm = impl_->fn_SteamMatchmaking();
  return mm ? impl_->fn_Matchmaking_CreateLobby(mm, static_cast<int>(type), max_members) : 0;
}

uint64_t DynamicSteamApi::JoinLobby(uint64_t lobby_id) {
  if (!initialized_ || !impl_) return 0;
  void* mm = impl_->fn_SteamMatchmaking();
  return mm ? impl_->fn_Matchmaking_JoinLobby(mm, lobby_id) : 0;
}

void DynamicSteamApi::LeaveLobby(uint64_t lobby_id) {
  if (!initialized_ || !impl_) return;
  void* mm = impl_->fn_SteamMatchmaking();
  if (mm) impl_->fn_Matchmaking_LeaveLobby(mm, lobby_id);
}

uint64_t DynamicSteamApi::GetLobbyOwner(uint64_t lobby_id) {
  if (!initialized_ || !impl_) return 0;
  void* mm = impl_->fn_SteamMatchmaking();
  return mm ? impl_->fn_Matchmaking_GetLobbyOwner(mm, lobby_id) : 0;
}

bool DynamicSteamApi::SetLobbyData(uint64_t lobby_id, const char* key, const char* value) {
  if (!initialized_ || !impl_ || !impl_->fn_Matchmaking_SetLobbyData) return false;
  void* mm = impl_->fn_SteamMatchmaking();
  return mm ? impl_->fn_Matchmaking_SetLobbyData(mm, lobby_id, key, value) : false;
}

std::string DynamicSteamApi::GetLobbyData(uint64_t lobby_id, const char* key) {
  if (!initialized_ || !impl_ || !impl_->fn_Matchmaking_GetLobbyData) return {};
  void* mm = impl_->fn_SteamMatchmaking();
  if (!mm) return {};
  const char* val = impl_->fn_Matchmaking_GetLobbyData(mm, lobby_id, key);
  return val ? std::string(val) : std::string{};
}

void DynamicSteamApi::InitRelayNetworkAccess() {
  if (!initialized_ || !impl_ || !impl_->fn_NetUtils_InitRelayNetworkAccess ||
      !impl_->fn_SteamNetworkingUtils) {
    return;
  }
  void* utils = impl_->fn_SteamNetworkingUtils();
  if (utils) impl_->fn_NetUtils_InitRelayNetworkAccess(utils);
}

uint32_t DynamicSteamApi::CreateListenSocketP2P(int local_virtual_port) {
  if (!initialized_ || !impl_) return 0;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  return sockets ? impl_->fn_Sockets_CreateListenSocketP2P(sockets, local_virtual_port, 0, nullptr)
                 : 0;
}

uint32_t DynamicSteamApi::ConnectP2P(uint64_t remote_steam_id, int remote_virtual_port) {
  if (!initialized_ || !impl_) return 0;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  if (!sockets) return 0;
  SteamNetworkingIdentityRaw id{};
  id.type = kSteamNetworkingIdentityTypeSteamID;
  id.size = sizeof(uint64_t);
  id.steam_id = remote_steam_id;
  return impl_->fn_Sockets_ConnectP2P(sockets, &id, remote_virtual_port, 0, nullptr);
}

int DynamicSteamApi::AcceptConnection(uint32_t conn) {
  if (!initialized_ || !impl_) return 2;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  return sockets ? impl_->fn_Sockets_AcceptConnection(sockets, conn) : 2;
}

bool DynamicSteamApi::CloseConnection(uint32_t conn, int reason, const char* debug, bool linger) {
  if (!initialized_ || !impl_) return false;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  return sockets ? impl_->fn_Sockets_CloseConnection(sockets, conn, reason, debug, linger) : false;
}

bool DynamicSteamApi::CloseListenSocket(uint32_t listen_socket) {
  if (!initialized_ || !impl_ || !impl_->fn_Sockets_CloseListenSocket) return false;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  return sockets ? impl_->fn_Sockets_CloseListenSocket(sockets, listen_socket) : false;
}

int DynamicSteamApi::SendMessageToConnection(uint32_t conn, std::span<const uint8_t> data,
                                             int send_flags) {
  if (!initialized_ || !impl_) return 2;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  if (!sockets) return 2;
  return impl_->fn_Sockets_SendMessageToConnection(sockets, conn, data.data(),
                                                   static_cast<uint32_t>(data.size()), send_flags,
                                                   nullptr);
}

int DynamicSteamApi::ReceiveMessageOnConnection(uint32_t conn, std::span<uint8_t> out_buffer) {
  if (!initialized_ || !impl_) return -1;
  void* sockets = impl_->fn_SteamNetworkingSockets();
  if (!sockets) return -1;
  SteamNetworkingMessageRaw* msg = nullptr;
  const int count = impl_->fn_Sockets_ReceiveMessagesOnConnection(sockets, conn, &msg, 1);
  if (count < 0) return -1;
  if (count == 0 || !msg) return 0;

  const int copy_len = msg->data && msg->size > 0 && size_t(msg->size) <= out_buffer.size()
                           ? msg->size : 0;
  if (copy_len > 0) {
    std::memcpy(out_buffer.data(), msg->data, static_cast<size_t>(copy_len));
  }
  if (msg->release) {
    msg->release(msg);
  }
  return copy_len;
}

namespace {
std::mutex g_steam_loader_mutex;
DynamicSteamApi g_steam_api;
std::string g_steam_loader_error;
}  // namespace

bool SteamLoader::Init(uint32_t app_id) {
  std::lock_guard lock(g_steam_loader_mutex);
  if (g_steam_api.IsInitialized()) return true;
  std::string err;
  if (!g_steam_api.Init(app_id, &err)) {
    g_steam_loader_error = err;
    return false;
  }
  g_steam_loader_error.clear();
  return true;
}

void SteamLoader::Shutdown() {
  std::lock_guard lock(g_steam_loader_mutex);
  g_steam_api.Shutdown();
}

bool SteamLoader::IsAvailable() {
  std::lock_guard lock(g_steam_loader_mutex);
  return g_steam_api.IsInitialized();
}

ISteamApi* SteamLoader::Api() {
  std::lock_guard lock(g_steam_loader_mutex);
  return g_steam_api.IsInitialized() ? &g_steam_api : nullptr;
}

std::string SteamLoader::LastError() {
  std::lock_guard lock(g_steam_loader_mutex);
  return g_steam_loader_error;
}

std::string ExtractConnectLobbyFromCommandLine() {
#ifdef _WIN32
  const wchar_t* cmd = GetCommandLineW();
  if (!cmd) return {};
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(cmd, &argc);
  if (!argv) return {};
  std::string result;
  for (int i = 0; i + 1 < argc; ++i) {
    if (std::wcscmp(argv[i], L"+connect_lobby") == 0) {
      for (const wchar_t* p = argv[i + 1]; *p; ++p) {
        if (*p >= L'0' && *p <= L'9') {
          result.push_back(static_cast<char>(*p));
        } else {
          result.clear();
          break;
        }
      }
      break;
    }
  }
  LocalFree(argv);
  return result;
#else
  std::vector<std::string_view> args;
#ifdef __APPLE__
  const int argc = *_NSGetArgc();
  char** argv = *_NSGetArgv();
  for (int i = 0; i < argc; ++i) args.emplace_back(argv[i]);
#else
  std::ifstream f("/proc/self/cmdline", std::ios::binary);
  if (!f) return {};
  std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  size_t pos = 0;
  while (pos < raw.size()) {
    const size_t nul = raw.find('\0', pos);
    const size_t end = (nul == std::string::npos) ? raw.size() : nul;
    args.emplace_back(raw.data() + pos, end - pos);
    pos = end + 1;
  }
#endif
  for (size_t i = 0; i + 1 < args.size(); ++i) {
    if (args[i] == "+connect_lobby") {
      return std::string(args[i + 1]);
    }
  }
  return {};
#endif
}

}  // namespace pvz::net
