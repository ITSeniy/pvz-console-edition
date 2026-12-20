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

namespace {

std::string LocalAddressText(uint16_t port) {
  if (const auto local = pvz::net::LocalIpv4(); local) {
    pvz::net::Endpoint ep = *local;
    ep.port = port;
    return pvz::net::FormatEndpoint(ep);
  }
  return "unknown";
}

}  // namespace

NetLobbyDialog::NetLobbyDialog(rex::ui::ImGuiDrawer* drawer)
    : rex::ui::ImGuiDialog(drawer), drawer_(drawer) {
  const std::string stun = pvz::net::GetStunServer();
  if (!stun.empty()) {
    std::snprintf(stun_server_buf_, sizeof(stun_server_buf_), "%s", stun.c_str());
  }
}

NetLobbyDialog::~NetLobbyDialog() {
  advertiser_.reset();
  discovery_.reset();
}

void NetLobbyDialog::Show() {
  local_address_ = LocalAddressText(host_port_);
  visible_ = true;
  error_.clear();
}

void NetLobbyDialog::Hide() {
  lookup_.Cancel();
  visible_ = false;
  if (discovery_) discovery_->Stop();
}

void NetLobbyDialog::Toggle() {
  if (visible_) Hide();
  else Show();
}

bool NetLobbyDialog::SessionActive() { return pvz::net::IsSessionActive(); }

void NetLobbyDialog::BeginLookup(Operation operation) {
  if (lookup_.Pending()) return;
  error_.clear();
  operation_ = operation;
  if (operation == Operation::Stun) {
    public_endpoint_.clear();
    stun_result_text_.clear();
  } else if (use_relay_ && !relay_room_buf_[0]) {
    error_ = "Relay requires a room code";
    return;
  } else if (operation == Operation::Host && !use_relay_) {
    StartUdp(true, {});
    return;
  }
  try {
    if (operation == Operation::Stun) lookup_.Start(stun_server_buf_, host_port_);
    else lookup_.Start(use_relay_ ? relay_endpoint_buf_ : manual_endpoint_buf_);
  } catch (const std::exception& e) {
    error_ = e.what();
  }
}

void NetLobbyDialog::PollLookup() {
  const auto result = lookup_.Poll();
  if (!result) return;
  if (!result->error.empty()) {
    error_ = result->error;
  } else if (operation_ == Operation::Stun) {
    public_endpoint_ = pvz::net::FormatEndpoint(result->endpoint);
    stun_result_text_ = "Public endpoint: " + public_endpoint_;
  } else {
    StartUdp(operation_ == Operation::Host, result->endpoint);
  }
}

void NetLobbyDialog::StartUdp(bool host, pvz::net::Endpoint endpoint) {
  auto cfg = pvz::net::BuildSessionConfig(false);
  cfg.role = host ? pvz::net::NetRole::Host : pvz::net::NetRole::Client;
  if (host) {
    cfg.host_port = host_port_;
    cfg.input_delay = static_cast<uint8_t>(host_delay_);
  } else {
    cfg.local_bind_port = static_cast<uint16_t>(local_bind_port_);
  }
  if (use_relay_) {
    cfg.relay_endpoint = endpoint;
    cfg.relay_token = relay_room_buf_;
  } else if (!host) {
    cfg.remote_endpoint = endpoint;
  }
  if (!pvz::net::StartSessionAsync(cfg, &error_)) {
    if (error_.empty()) error_ = "Session start failed, see log";
    return;
  }
  if (host && !use_relay_) {
    advertiser_ = std::make_unique<pvz::net::LanAdvertiser>();
    std::string err;
    if (!advertiser_->Start(host_port_, host_name_buf_, pvz::net::GetDiscoveryPort(), &err)) {
      REXLOG_WARN("PvZ net lobby: LAN advertise failed: {}", err);
      advertiser_.reset();
    }
  }
}

void NetLobbyDialog::OnDraw(ImGuiIO& io) {
  (void)io;
  if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
    Toggle();
  }

  if (!visible_) lookup_.Cancel();
  PollLookup();

  // Always poll pending async handshake & LAN advertiser even if lobby window was closed.
  if (pvz::net::IsHandshakePending()) {
    pvz::net::PollPendingHandshake();
    if (advertiser_ && advertiser_->IsRunning()) {
      advertiser_->Tick();
    }
    if (!pvz::net::IsHandshakePending()) {
      if (advertiser_) {
        advertiser_->Stop();
        advertiser_.reset();
      }
      if (!pvz::net::IsSessionActive()) {
        const std::string err = pvz::net::LastSessionError();
        if (!err.empty()) error_ = err;
      }
    }
  }

  if (!visible_) return;

  ImGui::SetNextWindowSize(ImVec2(480, 390), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("PvZ Network Play (F9)", &visible_, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }

  // 1. Active session HUD.
  if (pvz::net::IsSessionActive()) {
    const auto stats = pvz::net::GetSessionStats();
    const auto role = pvz::net::GetSessionRole();
    const double now = ImGui::GetTime();
    if (!was_active_) session_started_ = now;
    was_active_ = true;

    const std::string label = pvz::net::GetSessionTransportLabel();
    const char* tag = (label == "steam-sdr") ? " [Steam SDR]"
                      : (label == "relay")   ? " [Relay]"
                                             : " [Direct]";
    ImGui::Text("Role: %s%s", role == pvz::net::NetRole::Host ? "Host (P1)" : "Client (P2)", tag);
    ImGui::Text("Input delay: %u ticks (%u ms)", unsigned(pvz::net::GetSessionInputDelay()),
                unsigned(pvz::net::GetSessionInputDelay()) * 10u);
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
    if (pvz::net::IsClientProfileOverridden()) {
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
  if (pvz::net::IsHandshakePending()) {
    const bool is_host = (pvz::net::GetSessionRole() == pvz::net::NetRole::Host);
    const bool is_steam = (pvz::net::GetSessionTransportLabel() == "steam-sdr");
    if (is_steam) {
      const std::string status = pvz::net::GetPendingSteamStatus();
      ImGui::Text("%s", status.empty() ? "Connecting via Steam SDR..." : status.c_str());
      if (is_host) {
        const uint64_t lobby_id = pvz::net::GetPendingSteamLobbyId();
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
            pvz::net::InviteSteamFriend();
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
        if (advertiser_ && advertiser_->IsRunning()) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Broadcasting on LAN (UDP %u)...",
                             unsigned(advertiser_->AnnouncePort()));
        }
      }
      if (pvz::net::GetSessionRelayed()) {
        ImGui::Text("Relay: %s  Room: %s", relay_endpoint_buf_, relay_room_buf_);
      }
    }
    if (ImGui::Button("Cancel")) {
      pvz::net::CancelPendingHandshake();
      if (advertiser_) {
        advertiser_->Stop();
        advertiser_.reset();
      }
    }
    ImGui::End();
    return;
  }

  if (lookup_.Pending()) {
    if (lookup_.Cancelled()) ImGui::TextUnformatted("Cancelling lookup...");
    else {
      ImGui::TextUnformatted(operation_ == Operation::Stun ? "Querying STUN..." : "Resolving address...");
      if (ImGui::Button("Cancel")) lookup_.Cancel();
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
        local_address_ = LocalAddressText(host_port_);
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
        error_.clear();
        if (!discovery_) discovery_ = std::make_unique<pvz::net::LanDiscovery>();
        std::string bind_err;
        if (!discovery_->IsRunning() &&
            !discovery_->Start(pvz::net::GetDiscoveryPort(), &bind_err)) {
          error_ = "LAN discovery bind failed: " + bind_err;
        }
        if (discovery_->IsRunning()) {
          games_ = discovery_->Poll(0);
        }
      }
      if (discovery_ && discovery_->IsRunning()) {
        auto latest = discovery_->Poll(0);
        if (!latest.empty()) games_ = std::move(latest);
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
        pvz::net::SteamLoader::Init(pvz::net::GetSteamAppIdCvar());
      }
      auto* steam = pvz::net::SteamLoader::Api();
      if (!steam) {
        const std::string err = pvz::net::SteamLoader::LastError();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Steam unavailable: %s",
                           err.empty() ? "not initialized" : err.c_str());
        ImGui::TextWrapped(
            "Place steam_api64.dll (or libsteam_api.so on Linux) and steam_appid.txt next to the "
            "executable, start Steam, and click Retry Steam Init.");
        if (ImGui::Button("Retry Steam Init")) {
          error_.clear();
          pvz::net::SteamLoader::Init(pvz::net::GetSteamAppIdCvar());
        }
      } else {
        const std::string persona = steam->GetPersonaName();
        const uint64_t steam_id = steam->GetSteamID();
        ImGui::Text("Signed in as: %s (%llu)", persona.c_str(),
                    static_cast<unsigned long long>(steam_id));
        ImGui::Separator();

        ImGui::TextUnformatted("Host via Steam:");
        ImGui::SliderInt("Input delay (ticks)##steam", &steam_delay_, 1, 12);
        if (ImGui::Button("Create Steam Lobby")) {
          error_.clear();
          std::string err;
          if (!pvz::net::StartSteamSessionAsync(true, 0, static_cast<uint8_t>(steam_delay_),
                                                &err)) {
            error_ = err.empty() ? "Failed to create Steam lobby" : err;
          }
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Join via Steam:");
        ImGui::InputText("Lobby ID / Host SteamID", steam_join_id_buf_,
                         sizeof(steam_join_id_buf_));
        if (ImGui::Button("Join Steam Lobby")) {
          error_.clear();
          uint64_t target_id = 0;
          const std::string_view sv(steam_join_id_buf_);
          const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), target_id);
          if (sv.empty() || ec != std::errc{} || ptr != sv.data() + sv.size() || target_id == 0) {
            error_ = "Enter a valid numeric Steam Lobby ID or SteamID64";
          } else {
            std::string err;
            if (!pvz::net::StartSteamSessionAsync(false, target_id,
                                                  static_cast<uint8_t>(steam_delay_), &err)) {
              error_ = err.empty() ? "Failed to join Steam lobby" : err;
            }
          }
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
