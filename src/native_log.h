#pragma once
// Shared diagnostics of the native layers that replace Xbox 360 services.
// Header-only state, so layer code linked into unit tests needs nothing else.
// Every line starts with "PvZ layer <name>:"; search a log for "PvZ layer".
#include <rex/logging.h>

#include <atomic>
#include <cstdint>

namespace pvz::layers {

// pvz_native_log: detailed events and a periodic summary of each layer.
// Startup state, failures and fallbacks are logged regardless.
inline std::atomic_bool detailed{false};
inline bool Detailed() { return detailed.load(std::memory_order_relaxed); }

struct RenderCounters {
  std::atomic<uint64_t> frames{0}, draws{0}, resolves{0}, surfaces{0};
};
inline RenderCounters render;

struct AudioCounters {
  std::atomic<uint64_t> mixed_frames{0}, sounds{0}, songs{0}, failures{0};
  std::atomic<float> peak{0.0f};  // since the last summary, detailed log only
};
inline AudioCounters audio;

}  // namespace pvz::layers

// Detailed line: skipped, with its arguments unevaluated, unless pvz_native_log is on.
#define PVZ_LAYER_DETAIL(layer, format, ...)                                      \
  do {                                                                            \
    if (pvz::layers::Detailed())                                                  \
      REXLOG_INFO("PvZ layer " layer ": " format __VA_OPT__(, ) __VA_ARGS__);     \
  } while (0)
