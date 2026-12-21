#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <vector>

#include "net/net_transport.h"
#include "net/steam_loader.h"

namespace pvz::net {

struct SteamTransportConfig {
  bool is_host = false;
  uint64_t target_lobby_id = 0;
  uint64_t target_host_steam_id = 0;
  int virtual_port = 0;
};

class SteamNetTransport final : public INetTransport {
 public:
  SteamNetTransport(ISteamApi* steam, SteamTransportConfig config);
  ~SteamNetTransport() override;

  SteamNetTransport(const SteamNetTransport&) = delete;
  SteamNetTransport& operator=(const SteamNetTransport&) = delete;

  bool Open(std::string* error = nullptr);

  bool IsOpen() const override { return opened_ && !closed_; }
  void Close() override;
  bool Send(std::span<const uint8_t> data, std::string* error = nullptr) override;
  int Recv(std::span<uint8_t> buffer, std::string* error = nullptr) override;
  bool PollReadable(int timeout_ms) const override;
  std::string TransportLabel() const override { return "steam-sdr"; }

  void Tick() override;
  bool IsReadyToSend() const override { return IsOpen() && connected_ && conn_ != 0; }

  uint64_t LobbyId() const { return lobby_id_; }
  bool HasFailed() const { return failed_; }
  const std::string& FailureReason() const { return failure_reason_; }
  std::string StatusText() const;

 private:
  void ProcessEvents();
  void DrainSteamMessages();

  ISteamApi* steam_ = nullptr;
  SteamTransportConfig config_{};
  bool opened_ = false;
  bool closed_ = false;
  bool connected_ = false;
  bool failed_ = false;
  uint64_t lobby_id_ = 0;
  uint64_t lobby_call_ = 0;
  std::chrono::steady_clock::time_point lobby_deadline_{};
  uint32_t listen_socket_ = 0;
  uint32_t conn_ = 0;
  std::string failure_reason_;
  std::deque<std::vector<uint8_t>> rx_queue_;
};

}  // namespace pvz::net
