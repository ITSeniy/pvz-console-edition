#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <utility>

#include "net/udp_socket.h"

namespace pvz::net {

class INetTransport {
 public:
  virtual ~INetTransport() = default;

  virtual bool IsOpen() const = 0;
  virtual void Close() = 0;
  virtual bool Send(std::span<const uint8_t> data, std::string* error = nullptr) = 0;
  // Returns >0 bytes received, 0 if no datagram available, or <0 on error.
  virtual int Recv(std::span<uint8_t> buffer, std::string* error = nullptr) = 0;
  virtual bool PollReadable(int timeout_ms) const = 0;
  virtual std::string TransportLabel() const = 0;

  // Optional lifecycle hooks for connection-oriented transports (e.g. Steam SDR, UDP relay).
  virtual void Tick() {}
  virtual void OnHandshakeAccepted() {}
  virtual bool IsReadyToSend() const { return IsOpen(); }
  virtual uint16_t LocalPort() const { return 0; }
};

class UdpNetTransport final : public INetTransport {
 public:
  UdpNetTransport() = default;
  // Preserve the local port and NAT mapping of a successful F9 STUN probe.
  explicit UdpNetTransport(UdpSocket host) : socket_(std::move(host)), is_host_(true) {}
  ~UdpNetTransport() override = default;

  bool Open(bool is_host, uint16_t bind_port, Endpoint remote_endpoint,
            Endpoint relay_endpoint = {}, std::string relay_token = {},
            std::string* error = nullptr);

  bool IsOpen() const override { return socket_.IsOpen(); }
  void Close() override;
  bool Send(std::span<const uint8_t> data, std::string* error = nullptr) override;
  int Recv(std::span<uint8_t> buffer, std::string* error = nullptr) override;
  bool PollReadable(int timeout_ms) const override { return socket_.PollReadable(timeout_ms); }
  std::string TransportLabel() const override { return RelayEnabled() ? "relay" : "direct"; }

  void Tick() override;
  void OnHandshakeAccepted() override;
  bool IsReadyToSend() const override;
  uint16_t LocalPort() const override { return socket_.LocalPort(); }
  Endpoint PeerEndpoint() const { return peer_; }
  bool RelayEnabled() const { return relay_endpoint_.IsValid(); }

 private:
  void SendRelayRegistration();

  UdpSocket socket_{};
  bool is_host_ = false;
  Endpoint peer_{};
  Endpoint last_recv_from_{};
  Endpoint relay_endpoint_{};
  std::string relay_token_{};
  uint64_t last_relay_reg_ms_ = 0;
};

}  // namespace pvz::net
