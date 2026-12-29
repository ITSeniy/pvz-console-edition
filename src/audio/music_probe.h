#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(bool, pvz_test_music_wave);

namespace pvz::audio {

// Replay-only comparison of the two mixers. Publish energy, never samples.
inline bool MusicProbeEnabled() {
  static const bool enabled = REXCVAR_GET(pvz_test_music_wave) &&
      !rex::cvar::Query<std::string>("pvz_input_replay").empty();
  return enabled;
}

inline std::atomic<uint64_t> music_probe_frames{0};

class MusicProbe {
 public:
  void Add(float mono) {
    energy_ += double(mono) * mono;
    if (++frames_ % 240 != 0) return;  // 5 ms at 48 kHz on both paths
    music_probe_frames.store(frames_, std::memory_order_relaxed);
    bins_ += " " + std::to_string(std::sqrt(energy_ / 240));
    energy_ = 0;
    if (frames_ % 24000 == 0) {
      REXLOG_INFO("PvZ wave RMS {}:{}", frames_, bins_);
      bins_.clear();
    }
  }

 private:
  uint64_t frames_ = 0;
  double energy_ = 0;
  std::string bins_;
};

}  // namespace pvz::audio
