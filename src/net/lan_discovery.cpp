#include "net/lan_discovery.h"

#include <algorithm>
#include <chrono>
#include <cstring>

namespace pvz::net {

namespace {

uint64_t NowMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

void PutU16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFF));
  out.push_back(static_cast<uint8_t>(v >> 8));
}

class Reader {
 public:
  explicit Reader(std::span<const uint8_t> data) : data_(data) {}
  bool U32(uint32_t* out) {
    if (data_.size() - pos_ < 4) return false;
    *out = static_cast<uint32_t>(data_[pos_]) |
           (static_cast<uint32_t>(data_[pos_ + 1]) << 8) |
           (static_cast<uint32_t>(data_[pos_ + 2]) << 16) |
           (static_cast<uint32_t>(data_[pos_ + 3]) << 24);
    pos_ += 4;
    return true;
  }
  bool U8(uint8_t* out) {
    if (pos_ >= data_.size()) return false;
    *out = data_[pos_++];
    return true;
  }
  bool U16(uint16_t* out) {
    uint8_t lo = 0, hi = 0;
    if (!U8(&lo) || !U8(&hi)) return false;
    *out = static_cast<uint16_t>(lo | (hi << 8));
    return true;
  }
  bool Bytes(size_t n, std::span<const uint8_t>* out) {
    if (data_.size() - pos_ < n) return false;
    *out = data_.subspan(pos_, n);
    pos_ += n;
    return true;
  }

 private:
  std::span<const uint8_t> data_;
  size_t pos_ = 0;
};

}  // namespace

std::vector<uint8_t> SerializeLanAnnounce(uint16_t game_port, std::string_view name) {
  std::string clean(name.substr(0, kMaxLanNameBytes));
  std::vector<uint8_t> out;
  out.reserve(9 + clean.size());
  const auto push32 = [&out](uint32_t v) {
    out.push_back(static_cast<uint8_t>(v));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 24));
  };
  push32(kLanDiscoveryMagic);
  out.push_back(kLanDiscoveryVersion);
  out.push_back(kLanPacketAnnounce);
  PutU16(out, game_port);
  out.push_back(static_cast<uint8_t>(clean.size()));
  out.insert(out.end(), clean.begin(), clean.end());
  return out;
}

std::vector<uint8_t> SerializeLanProbe() {
  std::vector<uint8_t> out;
  const auto push32 = [&out](uint32_t v) {
    out.push_back(static_cast<uint8_t>(v));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 24));
  };
  push32(kLanDiscoveryMagic);
  out.push_back(kLanDiscoveryVersion);
  out.push_back(kLanPacketProbe);
  return out;
}

bool ParseLanAnnounce(std::span<const uint8_t> data, LanGameInfo* out) {
  Reader r(data);
  uint32_t magic = 0;
  uint8_t ver = 0, type = 0;
  if (!r.U32(&magic) || !r.U8(&ver) || !r.U8(&type)) return false;
  if (magic != kLanDiscoveryMagic || ver != kLanDiscoveryVersion ||
      type != kLanPacketAnnounce) {
    return false;
  }
  uint16_t game_port = 0, name_len = 0;
  if (!r.U16(&game_port)) return false;
  if (!r.U8(reinterpret_cast<uint8_t*>(&name_len))) return false;
  if (name_len > kMaxLanNameBytes) return false;
  std::span<const uint8_t> name;
  if (!r.Bytes(name_len, &name)) return false;
  if (out) {
    out->game_port = game_port;
    out->name.assign(reinterpret_cast<const char*>(name.data()), name.size());
  }
  return true;
}

bool ParseLanProbe(std::span<const uint8_t> data) {
  Reader r(data);
  uint32_t magic = 0;
  uint8_t ver = 0, type = 0;
  if (!r.U32(&magic) || !r.U8(&ver) || !r.U8(&type)) return false;
  return magic == kLanDiscoveryMagic && ver == kLanDiscoveryVersion &&
         type == kLanPacketProbe;
}

LanAdvertiser::~LanAdvertiser() { Stop(); }

bool LanAdvertiser::Start(uint16_t game_port, std::string name, uint16_t announce_port,
                          std::string* error) {
  Stop();
  if (!socket_.Bind(announce_port, error, /*reuse_address=*/true)) return false;
  socket_.SetBroadcast(true, error);
  game_port_ = game_port;
  name_ = std::move(name);
  next_broadcast_ms_ = 0;
  return true;
}

void LanAdvertiser::Stop() { socket_.Close(); }

void LanAdvertiser::Tick() {
  if (!socket_.IsOpen()) return;
  const uint64_t now = NowMs();
  // Answer unicast probes first.
  Endpoint from{};
  std::array<uint8_t, 256> buf{};
  for (int i = 0; i < 16; ++i) {
    const int n = socket_.RecvFrom(buf, &from);
    if (n <= 0) break;
    if (ParseLanProbe(std::span<const uint8_t>(buf.data(), static_cast<size_t>(n)))) {
      const auto reply = SerializeLanAnnounce(game_port_, name_);
      socket_.SendTo(from, reply);
    }
  }
  // Periodic LAN broadcast.
  if (now >= next_broadcast_ms_) {
    next_broadcast_ms_ = now + 1000;
    Endpoint broadcast{};
    broadcast.ip = {255, 255, 255, 255};
    broadcast.port = socket_.LocalPort();
    const auto announce = SerializeLanAnnounce(game_port_, name_);
    socket_.SendTo(broadcast, announce);
  }
}

LanDiscovery::~LanDiscovery() { Stop(); }

bool LanDiscovery::Start(uint16_t announce_port, std::string* error) {
  Stop();
  games_.clear();
  return socket_.Bind(announce_port, error, /*reuse_address=*/true);
}

void LanDiscovery::Stop() { socket_.Close(); }

bool LanDiscovery::SendProbe(const Endpoint& to, std::string* error) {
  if (!socket_.IsOpen()) {
    if (error) *error = "discovery socket not bound";
    return false;
  }
  return socket_.SendTo(to, SerializeLanProbe(), error);
}

std::vector<LanGameInfo> LanDiscovery::Poll(int listen_ms) {
  if (!socket_.IsOpen()) return games_;
  std::array<uint8_t, 256> buf{};
  Endpoint from{};
  for (int i = 0; i < 32 && socket_.PollReadable(listen_ms); ++i) {
    const int n = socket_.RecvFrom(buf, &from);
    if (n <= 0) break;
    LanGameInfo info{};
    if (!ParseLanAnnounce(std::span<const uint8_t>(buf.data(), static_cast<size_t>(n)),
                          &info)) {
      continue;
    }
    info.sender = from;
    const Key key{from.ip, from.port};
    auto found = std::find_if(games_.begin(), games_.end(), [&](const LanGameInfo& g) {
      return g.sender.ip == key.ip && g.sender.port == key.port;
    });
    if (found != games_.end()) {
      *found = info;
    } else if (games_.size() < 64) {
      games_.push_back(info);
    }
    // Drain without waiting once something arrived.
    listen_ms = 0;
  }
  return games_;
}

}  // namespace pvz::net
