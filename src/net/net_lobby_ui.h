// T38: ImGui lobby for network play. Host tab (non-blocking handshake + LAN
// broadcast advertiser + STUN/relay) and Join tab (LAN discovery list + manual
// endpoint + relay). Toggled in-game with F9.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <rex/ui/imgui_dialog.h>

#include "net/lan_discovery.h"
#include "net/lobby_lookup.h"
#include "net/lockstep_session.h"
#include "net/net_input_bridge.h"

class NetLobbyDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit NetLobbyDialog(rex::ui::ImGuiDrawer* drawer);
  ~NetLobbyDialog() override;

  void Show();
  void Hide();
  void Toggle();

  static bool SessionActive();
  const std::string& LastError() const { return error_; }
  bool IsVisible() const { return visible_; }

 private:
  void OnDraw(ImGuiIO& io) override;

  enum class Operation { Stun, Host, Join };
  void BeginLookup(Operation operation);
  void PollLookup();
  void StartUdp(bool host, pvz::net::Endpoint endpoint);
  pvz::net::LobbyLookup lookup_;
  Operation operation_ = Operation::Stun;

  bool visible_ = false;
  rex::ui::ImGuiDrawer* drawer_ = nullptr;
  std::string error_;

  // Host state.
  char host_name_buf_[64] = "PvZ Host";
  std::string local_address_;
  uint16_t host_port_ = pvz::net::kDefaultNetPort;
  int host_delay_ = 3;
  std::unique_ptr<pvz::net::LanAdvertiser> advertiser_;

  // Relay state (shared between tabs).
  bool use_relay_ = false;
  char relay_endpoint_buf_[96] = "";
  char relay_room_buf_[32] = "";

  // Join / discovery state.
  std::unique_ptr<pvz::net::LanDiscovery> discovery_;
  std::vector<pvz::net::LanGameInfo> games_;
  char manual_endpoint_buf_[96] = "127.0.0.1:27015";
  int selected_game_ = -1;

  // Host address probe and optional client-side port.
  bool use_stun_ = false;
  char stun_server_buf_[96] = "stun.l.google.com:19302";
  int local_bind_port_ = 0;
  std::string public_endpoint_;
  std::string stun_result_text_;

  // HUD timing.
  bool was_active_ = false;
  double session_started_ = 0.0;

  // Steam tab state.
  bool steam_init_attempted_ = false;
  int steam_delay_ = 3;
  char steam_join_id_buf_[64] = "";
  char steam_lobby_id_buf_[64] = "";
};
