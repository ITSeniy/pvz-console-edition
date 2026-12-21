#include "net/net_transport.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#include "net/net_protocol.h"

namespace pvz::net {

namespace {

uint64_t SteadyNowMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

}  // namespace

bool UdpNetTransport::Open(bool is_host, uint16_t bind_port, Endpoint remote_endpoint,
                           Endpoint relay_endpoint, std::string relay_token,
                           std::string* error) {
  is_host_ = is_host;
  peer_ = is_host ? Endpoint{} : remote_endpoint;
  last_recv_from_ = {};
  relay_endpoint_ = relay_endpoint;
  relay_token_ = std::move(relay_token);
  last_relay_reg_ms_ = 0;

  if (RelayEnabled() && (relay_token_.empty() || relay_token_.size() > 255)) {
    if (error) *error = "Invalid relay room length";
    return false;
  }
  if (!socket_.Bind(bind_port, error)) {
    return false;
  }

  if (RelayEnabled() && !is_host_ && !peer_.IsValid()) {
    peer_ = relay_endpoint_;
  }
  if (is_host_ && RelayEnabled()) {
    SendRelayRegistration();
  }
  return true;
}

void UdpNetTransport::Close() {
  // Cancelled handshakes and timeouts do not send a protocol BYE.
  if (RelayEnabled() && socket_.IsOpen()) {
    const std::array<uint8_t, 4> unregister{'U', 'N', 'R', 0};
    socket_.SendTo(relay_endpoint_, WrapRelayFrame(relay_token_, unregister));
  }
  socket_.Close();
}

void UdpNetTransport::SendRelayRegistration() {
  if (!RelayEnabled() || !socket_.IsOpen()) return;
  if (relay_token_.size() > 255u) return;
  const std::array<uint8_t, 4> reg_payload{'R', 'E', 'G', 0};
  socket_.SendTo(relay_endpoint_, WrapRelayFrame(relay_token_, reg_payload));
  last_relay_reg_ms_ = SteadyNowMs();
}

void UdpNetTransport::Tick() {
  if (is_host_ && RelayEnabled() && !peer_.IsValid()) {
    const uint64_t now_ms = SteadyNowMs();
    if (now_ms - last_relay_reg_ms_ >= 100u) {
      SendRelayRegistration();
    }
  }
}

void UdpNetTransport::OnHandshakeAccepted() {
  if (!peer_.IsValid() && last_recv_from_.IsValid()) {
    peer_ = last_recv_from_;
  }
}

bool UdpNetTransport::IsReadyToSend() const {
  if (!socket_.IsOpen()) return false;
  return peer_.IsValid() || last_recv_from_.IsValid();
}

bool UdpNetTransport::Send(std::span<const uint8_t> data, std::string* error) {
  if (!socket_.IsOpen()) {
    if (error) *error = "UDP socket is closed";
    return false;
  }
  const Endpoint target = peer_.IsValid() ? peer_ : last_recv_from_;
  if (!target.IsValid()) {
    if (error) *error = "No peer endpoint";
    return false;
  }
  if (RelayEnabled()) {
    if (relay_token_.size() > 255u) {
      if (error) *error = "Relay token too long";
      return false;
    }
    const auto frame = WrapRelayFrame(relay_token_, data);
    return socket_.SendTo(relay_endpoint_, frame, error);
  }
  return socket_.SendTo(target, data, error);
}

int UdpNetTransport::Recv(std::span<uint8_t> buffer, std::string* error) {
  if (!socket_.IsOpen()) return -1;

  // Snapshot packets can carry a full payload plus the relay envelope.
  std::array<uint8_t, kMaxUdpPacketBytes + 6 + 255> raw{};
  for (int attempt = 0; attempt < 16; ++attempt) {
    Endpoint from{};
    const int n = socket_.RecvFrom(raw, &from, error);
    if (n <= 0) return n;

    std::span<const uint8_t> payload(raw.data(), static_cast<size_t>(n));
    if (RelayEnabled()) {
      if (from != relay_endpoint_) continue;
      payload = UnwrapRelayFrame(payload, relay_token_);
      if (payload.empty()) continue;
    } else if (peer_.IsValid() && from != peer_) {
      continue;
    }

    if (!peer_.IsValid()) {
      last_recv_from_ = from;
    }

    const size_t copy_len = std::min(buffer.size(), payload.size());
    std::memcpy(buffer.data(), payload.data(), copy_len);
    return static_cast<int>(copy_len);
  }
  return 0;
}

}  // namespace pvz::net
