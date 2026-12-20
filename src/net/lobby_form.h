#pragma once
#include "net/lobby.h"
#include <charconv>
#include <string_view>

namespace pvz::net {
enum class Field { None, Name, Port, Address, Bind, Relay, Room, Stun, Steam };

inline bool ValidEndpoint(std::string_view value) {
  const auto pos = value.find(':');
  if (pos == value.npos || pos == 0 || value.size() > 95) return false;
  const auto host = value.substr(0, pos);
  if (host.front() == '.' || host.back() == '.' || host.find("..") != host.npos) return false;
  for (auto c : host)
    if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'Z') &&
        !(c >= 'a' && c <= 'z') && c != '.' && c != '-') return false;
  uint16_t port = 0;
  auto end = value.data() + value.size();
  auto result = std::from_chars(value.data() + pos + 1, end, port);
  return result.ec == std::errc{} && result.ptr == end && port;
}

inline bool SetField(LobbySettings& settings, Field field, std::string_view value) {
  if (value.empty() || value.size() > 95) return false;
  for (unsigned char c : value) if (c < 32 || c > 126) return false;
  switch (field) {
    case Field::Name:
      if (value.size() > kMaxLanNameBytes) return false;
      settings.name = value;
      break;
    case Field::Room:
      if (value.size() > 31) return false;
      settings.room = value;
      break;
    case Field::Address: case Field::Stun: case Field::Relay:
      if (!ValidEndpoint(value)) return false;
      (field == Field::Address ? settings.address :
       field == Field::Stun ? settings.stun : settings.relay) = value;
      break;
    case Field::Steam: case Field::Bind: case Field::Port: {
      uint64_t number = 0;
      const auto end = value.data() + value.size();
      auto result = std::from_chars(value.data(), end, number);
      if (result.ec != std::errc{} || result.ptr != end || (!number && field != Field::Bind))
        return false;
      if (field == Field::Steam) settings.steam_id = value;
      else if (number > 65535) return false;
      else (field == Field::Bind ? settings.bind : settings.port) = uint16_t(number);
      break;
    }
    default: return false;
  }
  return true;
}
}  // namespace pvz::net
