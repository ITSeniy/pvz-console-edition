#include "net/steam_transport.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <thread>

#include "net/net_protocol.h"

namespace pvz::net {

SteamNetTransport::SteamNetTransport(ISteamApi* steam, SteamTransportConfig config)
    : steam_(steam), config_(config) {}

SteamNetTransport::~SteamNetTransport() { Close(); }

bool SteamNetTransport::Open(std::string* error) {
  Close();
  if (!steam_ || !steam_->IsInitialized()) {
    failure_reason_ = "Steamworks is not initialized";
    if (error) *error = failure_reason_;
    failed_ = true;
    return false;
  }

  closed_ = false;
  connected_ = false;
  failed_ = false;
  failure_reason_.clear();
  lobby_id_ = 0;
  listen_socket_ = 0;
  conn_ = 0;
  rx_queue_.clear();

  lobby_deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  steam_->InitRelayNetworkAccess();

  if (config_.is_host) {
    listen_socket_ = steam_->CreateListenSocketP2P(config_.virtual_port);
    if (listen_socket_ == 0) {
      failure_reason_ = "CreateListenSocketP2P failed";
      if (error) *error = failure_reason_;
      failed_ = true;
      return false;
    }
    lobby_call_ = steam_->CreateLobby(SteamLobbyType::FriendsOnly, 2);
    if (!lobby_call_) {
      steam_->CloseListenSocket(listen_socket_);
      listen_socket_ = 0;
      failure_reason_ = "CreateLobby failed";
      if (error) *error = failure_reason_;
      failed_ = true;
      return false;
    }
    opened_ = true;
    return true;
  }

  if (config_.target_lobby_id != 0) {
    lobby_call_ = steam_->JoinLobby(config_.target_lobby_id);
    if (!lobby_call_) {
      failure_reason_ = "JoinLobby failed";
      if (error) *error = failure_reason_;
      failed_ = true;
      return false;
    }
    opened_ = true;
    return true;
  }

  if (config_.target_host_steam_id != 0) {
    conn_ = steam_->ConnectP2P(config_.target_host_steam_id, config_.virtual_port);
    if (conn_ == 0) {
      failure_reason_ = "ConnectP2P failed";
      if (error) *error = failure_reason_;
      failed_ = true;
      return false;
    }
    opened_ = true;
    return true;
  }

  failure_reason_ = "No target Steam Lobby ID or Host SteamID64 specified";
  if (error) *error = failure_reason_;
  failed_ = true;
  return false;
}

void SteamNetTransport::Close() {
  opened_ = false;
  lobby_call_ = 0;
  if (!steam_) {
    closed_ = true;
    connected_ = false;
    return;
  }
  if (conn_ != 0) {
    steam_->CloseConnection(conn_, 0, "Session closed", false);
    conn_ = 0;
  }
  if (listen_socket_ != 0) {
    steam_->CloseListenSocket(listen_socket_);
    listen_socket_ = 0;
  }
  if (lobby_id_ != 0) {
    steam_->LeaveLobby(lobby_id_);
    lobby_id_ = 0;
  }
  connected_ = false;
  closed_ = true;
  rx_queue_.clear();
}

bool SteamNetTransport::Send(std::span<const uint8_t> data, std::string* error) {
  if (!IsReadyToSend()) {
    if (error) *error = "Steam P2P connection not ready";
    return false;
  }
  const int res =
      steam_->SendMessageToConnection(conn_, data, ISteamApi::kSendUnreliableNoNagle);
  if (res != 1) {
    if (error) *error = "SendMessageToConnection failed (EResult=" + std::to_string(res) + ")";
    return false;
  }
  return true;
}

int SteamNetTransport::Recv(std::span<uint8_t> buffer, std::string* error) {
  if (closed_ || failed_) {
    if (error && !failure_reason_.empty()) *error = failure_reason_;
    return -1;
  }
  if (rx_queue_.empty()) {
    Tick();
  }
  if (closed_ || failed_) {
    if (error && !failure_reason_.empty()) *error = failure_reason_;
    return -1;
  }
  if (rx_queue_.empty()) return 0;

  const auto& front = rx_queue_.front();
  if (front.size() > buffer.size()) {
    if (error) *error = "Receive buffer too small for Steam datagram";
    rx_queue_.pop_front();
    return -1;
  }
  const size_t copy_len = front.size();
  std::memcpy(buffer.data(), front.data(), copy_len);
  rx_queue_.pop_front();
  return static_cast<int>(copy_len);
}

bool SteamNetTransport::PollReadable(int timeout_ms) const {
  auto* mut = const_cast<SteamNetTransport*>(this);
  mut->Tick();
  if (!mut->rx_queue_.empty()) return true;
  if (timeout_ms > 0 && !closed_ && !failed_) {
    std::this_thread::sleep_for(std::chrono::milliseconds(std::min(timeout_ms, 2)));
    mut->Tick();
  }
  return !mut->rx_queue_.empty();
}

void SteamNetTransport::Tick() {
  if (!opened_ || closed_ || !steam_) return;
  ProcessEvents();
  if (lobby_call_ && std::chrono::steady_clock::now() >= lobby_deadline_) {
    failed_ = true;
    failure_reason_ = "Steam lobby request timed out";
    Close();
    return;
  }
  DrainSteamMessages();
}

void SteamNetTransport::ProcessEvents() {
  SteamEvents events{};
  steam_->RunCallbacks(&events);

  for (const auto& ev : events.lobby_created) {
    if (!config_.is_host || !lobby_call_ || ev.call != lobby_call_) {
      // A cancelled CreateLobby may still succeed after a new session opens.
      if (ev.call && ev.result == 1 && ev.lobby_id && ev.lobby_id != lobby_id_ &&
          ev.lobby_id != config_.target_lobby_id) steam_->LeaveLobby(ev.lobby_id);
      continue;
    }
    lobby_call_ = 0;
    if (ev.result == 1 && ev.lobby_id != 0) {
      lobby_id_ = ev.lobby_id;
      steam_->SetLobbyData(lobby_id_, "pvz_net", "1");
    } else {
      failed_ = true;
      failure_reason_ = "Steam CreateLobby failed (EResult=" + std::to_string(ev.result) + ")";
      Close();
      return;
    }
  }

  for (const auto& ev : events.lobby_entered) {
    if (config_.is_host || !lobby_call_ || ev.call != lobby_call_) {
      if (ev.call && ev.enter_response == 1 && ev.lobby_id && ev.lobby_id != lobby_id_ &&
          ev.lobby_id != config_.target_lobby_id) steam_->LeaveLobby(ev.lobby_id);
      continue;
    }
    lobby_call_ = 0;
    if (ev.enter_response == 1 && ev.lobby_id == config_.target_lobby_id) {
      lobby_id_ = ev.lobby_id;
      const uint64_t owner = steam_->GetLobbyOwner(lobby_id_);
      if (owner == 0 || owner == steam_->GetSteamID()) {
        failed_ = true;
        failure_reason_ = "Steam lobby has no remote host";
        Close();
        return;
      }
      conn_ = steam_->ConnectP2P(owner, config_.virtual_port);
      if (conn_ == 0) {
        failed_ = true;
        failure_reason_ = "Steam ConnectP2P failed";
        Close();
        return;
      }
    } else {
      failed_ = true;
      failure_reason_ =
          "Steam JoinLobby failed (response=" + std::to_string(ev.enter_response) + ")";
      Close();
      return;
    }
  }

  for (const auto& ev : events.conn_status) {
    if (!ev.conn) continue;
    if (ev.state == SteamConnectionState::Connecting) {
      if (!config_.is_host || ev.listen_socket != listen_socket_) continue;
      if (conn_ && conn_ != ev.conn) {
        steam_->CloseConnection(ev.conn, 0, "Session full", false);
      } else if (!conn_) {
        if (steam_->AcceptConnection(ev.conn) == 1) {
          conn_ = ev.conn;
        } else {
          steam_->CloseConnection(ev.conn, 0, "AcceptConnection failed", false);
        }
      }
    } else if (ev.state == SteamConnectionState::Connected) {
      if (ev.conn == conn_) connected_ = true;
    } else if (ev.state == SteamConnectionState::ClosedByPeer ||
               ev.state == SteamConnectionState::ProblemDetectedLocally) {
      if (ev.conn == conn_) {
        failed_ = true;
        failure_reason_ = (ev.state == SteamConnectionState::ClosedByPeer)
                              ? "Steam peer closed connection"
                              : "Steam P2P connection lost";
        Close();
        return;
      }
    }
  }
}

void SteamNetTransport::DrainSteamMessages() {
  if (!IsReadyToSend()) return;
  std::array<uint8_t, kMaxUdpPacketBytes> buf{};
  for (int i = 0; i < 64 && rx_queue_.size() < 128; ++i) {
    const int n = steam_->ReceiveMessageOnConnection(conn_, buf);
    if (n < 0 || n > int(buf.size())) {
      failed_ = true;
      failure_reason_ = "ReceiveMessageOnConnection failed";
      Close();
      return;
    }
    if (n == 0) break;
    rx_queue_.emplace_back(buf.begin(), buf.begin() + n);
  }
}

std::string SteamNetTransport::StatusText() const {
  if (failed_) return failure_reason_.empty() ? "Steam connection failed" : failure_reason_;
  if (connected_) return "Connected via Steam SDR";
  if (config_.is_host) {
    return (lobby_id_ != 0) ? "Waiting for friend..." : "Creating Steam lobby...";
  }
  if (lobby_id_ == 0 && config_.target_lobby_id != 0) return "Joining Steam lobby...";
  return "Connecting via Steam SDR...";
}

}  // namespace pvz::net
