#include "net/lobby.h"
#include "net/lobby_input.h"
#include "net_lobby_ui.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>

#include <imgui.h>
#include <rex/logging.h>

#include "net/nat_traversal.h"
#include "net/steam_loader.h"
#include "net/udp_socket.h"

NetLobbyDialog::NetLobbyDialog(rex::ui::ImGuiDrawer* drawer)
    : rex::ui::ImGuiDialog(drawer), drawer_(drawer) {
  const std::string stun = pvz::net::GetStunServer();
  if (!stun.empty()) {
    std::snprintf(stun_server_buf_, sizeof(stun_server_buf_), "%s", stun.c_str());
  }
}

NetLobbyDialog::~NetLobbyDialog() = default;
void NetLobbyDialog::Hide() { pvz::net::lobby_visible = false; }

void NetLobbyDialog::OnDraw(ImGuiIO&) {
  using namespace pvz::net;
  using Operation = LobbyAction;
  if (!lobby_visible) return;
  bool open = true;
  const auto status = ReadLobby();
  auto BeginLookup = [&](Operation op) {
    PostLobbyAction(op, {host_name_buf_, manual_endpoint_buf_, relay_endpoint_buf_, relay_room_buf_,
                         stun_server_buf_, steam_join_id_buf_, host_port_, uint16_t(local_bind_port_),
                         host_delay_, steam_delay_, use_relay_});
  };
  games_ = status.games;
  error_ = status.error;
  local_address_ = status.local + ":" + std::to_string(host_port_);
  public_endpoint_ = status.mapped;
  stun_result_text_ = status.mapped;
  ImGui::SetNextWindowSize(ImVec2(480, 390), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("PvZ Network Play (F9)", &open, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }

  if (!open) Hide();
  // 1. Active session HUD.
  if (status.active) {
    const auto stats = status.stats;
    const auto role = (status.host ? NetRole::Host : NetRole::Client);
    const double now = ImGui::GetTime();
    if (!was_active_) session_started_ = now;
    was_active_ = true;

    const std::string label = (status.steam ? "steam-sdr" : status.relayed ? "relay" : "udp");
    const char* tag = (label == "steam-sdr") ? " [Steam SDR]"
                      : (label == "relay")   ? " [Relay]"
                                             : " [Direct]";
    ImGui::Text("Role: %s%s", role == pvz::net::NetRole::Host ? "Host (P1)" : "Client (P2)", tag);
    ImGui::Text("Input delay: %u ticks (%u ms)", unsigned(status.delay),
                unsigned(status.delay) * 10u);
    if (stats.rtt_samples > 0) {
      ImGui::Text("RTT: avg %.1f ms (min %.1f / max %.1f ms)", stats.rtt_us_avg / 1000.0,
                  stats.rtt_us_min / 1000.0, stats.rtt_us_max / 1000.0);
    } else {
      ImGui::TextUnformatted("RTT: measuring...");
    }
    ImGui::Text("Ticks: %llu   Desyncs: %llu   Resends: %llu",
                static_cast<unsigned long long>(stats.ticks_completed),
                static_cast<unsigned long long>(stats.desync_count),
                static_cast<unsigned long long>(stats.resends));
    if (status.guest) {
      ImGui::TextColored(ImVec4(0.5f, 0.9f, 1.0f, 1.0f),
                         "Host unlocks synced in RAM (local save protected)");
    }
    ImGui::Text("Session time: %.1f s", now - session_started_);
    ImGui::Separator();
    if (ImGui::Button("Disconnect")) {
      pvz::net::RequestDisconnect();
      was_active_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Hide window")) Hide();
    ImGui::End();
    return;
  }
  was_active_ = false;

  // 2. Non-blocking handshake in progress (waiting for peer or connecting).
  if (status.pending) {
    const bool is_host = ((status.host ? NetRole::Host : NetRole::Client) == pvz::net::NetRole::Host);
    const bool is_steam = status.steam;
    if (is_steam) {
      const auto& steam_text = status.steam_status;
      ImGui::Text("%s", steam_text.empty() ? "Connecting via Steam SDR..." : steam_text.c_str());
      if (is_host) {
        const uint64_t lobby_id = status.lobby_id;
        if (lobby_id != 0) {
          std::snprintf(steam_lobby_id_buf_, sizeof(steam_lobby_id_buf_), "%llu",
                        static_cast<unsigned long long>(lobby_id));
          ImGui::InputText("Lobby ID", steam_lobby_id_buf_, sizeof(steam_lobby_id_buf_),
                           ImGuiInputTextFlags_ReadOnly);
          if (ImGui::Button("Copy Lobby ID")) {
            ImGui::SetClipboardText(steam_lobby_id_buf_);
          }
          ImGui::SameLine();
          if (ImGui::Button("Invite Friend (Overlay)")) {
            BeginLookup(Operation::Invite);
          }
        }
      }
    } else {
      ImGui::Text("%s", is_host ? "Hosting — waiting for peer to connect..."
                                : "Connecting to host...");
      if (is_host) {
        ImGui::Text("Local address: %s", local_address_.c_str());
        if (!public_endpoint_.empty()) {
          ImGui::Text("Public STUN address: %s", public_endpoint_.c_str());
        }
        if (status.advertising) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Broadcasting on LAN (UDP %u)...",
                             unsigned(status.advertising));
        }
      }
      if (status.relayed) {
        ImGui::Text("Relay: %s  Room: %s", relay_endpoint_buf_, relay_room_buf_);
      }
    }
    if (ImGui::Button("Cancel")) {
      BeginLookup(Operation::Cancel);
    }
    ImGui::End();
    return;
  }

  if (status.resolving) {
    if (status.cancelling) ImGui::TextUnformatted("Cancelling lookup...");
    else {
      ImGui::TextUnformatted(status.probing ? "Querying STUN..." : "Resolving address...");
      if (ImGui::Button("Cancel")) BeginLookup(Operation::Cancel);
    }
    ImGui::End();
    return;
  }

  // 3. Setup tabs (Host / Join).
  if (ImGui::BeginTabBar("net_lobby_tabs")) {
    if (ImGui::BeginTabItem("Host")) {
      ImGui::InputText("Room name", host_name_buf_, sizeof(host_name_buf_));
      int port = host_port_;
      if (ImGui::InputInt("UDP port", &port) && port > 0 && port <= 65535) {
        host_port_ = static_cast<uint16_t>(port);

        public_endpoint_.clear();
        stun_result_text_.clear();
      }
      ImGui::SliderInt("Input delay (ticks)", &host_delay_, 1, 12);
      ImGui::Text("Local address: %s", local_address_.c_str());

      ImGui::Separator();
      if (ImGui::Checkbox("Use STUN (show public IP)", &use_stun_)) {
        public_endpoint_.clear();
        stun_result_text_.clear();
      }
      if (use_stun_) {
        if (ImGui::InputText("STUN server", stun_server_buf_, sizeof(stun_server_buf_))) {
          public_endpoint_.clear();
          stun_result_text_.clear();
        }
        if (ImGui::Button("Query STUN")) {
          BeginLookup(Operation::Stun);
        }
        if (!stun_result_text_.empty()) {
          ImGui::TextWrapped("%s", stun_result_text_.c_str());
        }
      }

      ImGui::Checkbox("Play via UDP relay", &use_relay_);
      if (use_relay_) {
        ImGui::InputText("Relay (host:port)", relay_endpoint_buf_, sizeof(relay_endpoint_buf_));
        ImGui::InputText("Room code", relay_room_buf_, sizeof(relay_room_buf_));
      }

      if (ImGui::Button("Start hosting")) {
        BeginLookup(Operation::Host);
      }
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Join")) {
      if (ImGui::Button("Refresh LAN games")) {
        BeginLookup(Operation::Discover);
      }
      if (ImGui::BeginListBox("##lan_games", ImVec2(-FLT_MIN, 80.0f))) {
        for (int i = 0; i < static_cast<int>(games_.size()); ++i) {
          const auto& g = games_[i];
          char label[128];
          std::snprintf(label, sizeof(label), "%s  (%u.%u.%u.%u:%u)", g.name.c_str(),
                        g.sender.ip[0], g.sender.ip[1], g.sender.ip[2], g.sender.ip[3],
                        g.game_port);
          if (ImGui::Selectable(label, selected_game_ == i)) {
            selected_game_ = i;
            pvz::net::Endpoint ep = g.sender;
            ep.port = g.game_port;
            std::snprintf(manual_endpoint_buf_, sizeof(manual_endpoint_buf_), "%s",
                          pvz::net::FormatEndpoint(ep).c_str());
          }
        }
        ImGui::EndListBox();
      }

      ImGui::InputText("Host (host:port)", manual_endpoint_buf_, sizeof(manual_endpoint_buf_));
      ImGui::InputInt("Local bind port (0=auto)", &local_bind_port_);
      local_bind_port_ = std::clamp(local_bind_port_, 0, 65535);

      ImGui::Checkbox("Play via UDP relay##join", &use_relay_);
      if (use_relay_) {
        ImGui::InputText("Relay (host:port)##join", relay_endpoint_buf_,
                         sizeof(relay_endpoint_buf_));
        ImGui::InputText("Room code##join", relay_room_buf_, sizeof(relay_room_buf_));
      }

      if (ImGui::Button("Connect")) {
        BeginLookup(Operation::Join);
      }
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Steam")) {
      if (!steam_init_attempted_) {
        steam_init_attempted_ = true;
        BeginLookup(Operation::SteamInit);
      }
      if (!status.steam_ready) {
        const auto& err = status.steam_error;
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Steam unavailable: %s",
                           err.empty() ? "not initialized" : err.c_str());
        ImGui::TextWrapped(
            "Place steam_api64.dll (or libsteam_api.so on Linux) and steam_appid.txt next to the "
            "executable, start Steam, and click Retry Steam Init.");
        if (ImGui::Button("Retry Steam Init")) {
          error_.clear();
          BeginLookup(Operation::SteamInit);
        }
      } else {
        ImGui::TextUnformatted(status.persona.c_str());
        ImGui::Separator();

        ImGui::TextUnformatted("Host via Steam:");
        ImGui::SliderInt("Input delay (ticks)##steam", &steam_delay_, 1, 12);
        if (ImGui::Button("Create Steam Lobby")) {
          BeginLookup(Operation::SteamHost);
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Join via Steam:");
        ImGui::InputText("Lobby ID / Host SteamID", steam_join_id_buf_,
                         sizeof(steam_join_id_buf_));
        if (ImGui::Button("Join Steam Lobby")) {
          BeginLookup(Operation::SteamJoin);
        }
      }
      ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
  }

  if (!error_.empty()) {
    ImGui::Separator();
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error_.c_str());
  }

  ImGui::End();
}
