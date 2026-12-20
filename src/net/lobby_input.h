#pragma once
#include <atomic>
namespace pvz::net {
inline std::atomic_bool lobby_visible{false};
inline void ToggleLobby() { lobby_visible = !lobby_visible.load(); }
}
