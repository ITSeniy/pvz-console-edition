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

  steam_->InitRelayNetworkAccess();

  if (config_.is_host) {
    listen_socket_ = steam_->CreateListenSocketP2P(config_.virtual_port);
    if (listen_socket_ == 0) {
      failure_reason_ = "CreateListenSocketP2P failed";
      if (error) *error = failure_reason_;
      failed_ = true;
      return false;
    }
    if (steam_->CreateLobby(SteamLobbyType::FriendsOnly, 2) == 0) {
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
    if (steam_->JoinLobby(config_.target_lobby_id) == 0) {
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
  const size_t copy_len = std::min(buffer.size(), front.size());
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
  DrainSteamMessages();
}

void SteamNetTransport::ProcessEvents() {
  SteamEvents events{};
  steam_->RunCallbacks(&events);

  for (const auto& ev : events.lobby_created) {
    if (!config_.is_host) continue;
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
    if (config_.is_host) continue;
    if (ev.enter_response == 1 && ev.lobby_id != 0) {
      lobby_id_ = ev.lobby_id;
      const uint64_t owner = steam_->GetLobbyOwner(lobby_id_);
      if (owner == 0) {
        failed_ = true;
        failure_reason_ = "Steam lobby has no owner";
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
    if (ev.state == SteamConnectionState::Connecting) {
      if (config_.is_host && conn_ == 0) {
        if (steam_->AcceptConnection(ev.conn) == 1) {
          conn_ = ev.conn;
        } else {
          steam_->CloseConnection(ev.conn, 0, "AcceptConnection failed", false);
        }
      }
    } else if (ev.state == SteamConnectionState::Connected) {
      if (conn_ == 0 || ev.conn == conn_) {
        conn_ = ev.conn;
        connected_ = true;
      }
    } else if (ev.state == SteamConnectionState::ClosedByPeer ||
               ev.state == SteamConnectionState::ProblemDetectedLocally) {
      if (ev.conn == conn_ || conn_ == 0) {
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
  for (int i = 0; i < 64; ++i) {
    const int n = steam_->ReceiveMessageOnConnection(conn_, buf);
    if (n < 0) {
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
