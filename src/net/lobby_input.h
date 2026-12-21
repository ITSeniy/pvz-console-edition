#pragma once
#include <rex/ui/virtual_key.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

namespace pvz::net {
inline std::atomic_bool lobby_visible{false}, session_active{false}, stop_requested{false};
inline thread_local bool lobby_modal = false;
inline std::atomic_bool profile_notice_visible{false};
// Gamepad::Update delivers each D-pad press twice: raw 16..19 followed by
// mapped 0..3. Navigate on the mapped event, just like a stick direction.
inline rex::ui::VirtualKey LobbyDirection(uint32_t button) {
  using K = rex::ui::VirtualKey;
  constexpr std::array keys{K::kUp, K::kDown, K::kLeft, K::kRight};
  return button < keys.size() ? keys[button] : K::kNone;
}

struct LobbyKey { rex::ui::VirtualKey key; bool shift = false, ctrl = false; };
inline std::mutex lobby_input_mutex;
inline std::vector<LobbyKey> lobby_keys;

inline void SetLobbyVisible(bool visible) {
  std::lock_guard lock(lobby_input_mutex);
  lobby_keys.clear();
  lobby_visible = visible;
}

inline bool HandleLobbyKey(LobbyKey press) {
  using K = rex::ui::VirtualKey;
  if (press.key == K::kF9) {
    SetLobbyVisible(!lobby_visible.load());
    return true;
  }
  std::lock_guard lock(lobby_input_mutex);
  if (!lobby_visible) return false;
  if (session_active) {
    // BeginTick may be waiting for a peer. Only signal the owner here.
    if (press.key == K::kD) stop_requested = true;
    if (press.key == K::kEscape || press.key == K::kD) lobby_visible = false;
  } else if (lobby_keys.size() < 128) {
    lobby_keys.push_back(press);
  }
  return true;
}
}  // namespace pvz::net
