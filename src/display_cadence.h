#pragma once

#include <chrono>

namespace pvz {
// The game draws at most once per 10 ms simulation step.
constexpr unsigned RefreshesPerFrame(unsigned hz) { return (hz + 99) / 100; }

// Evaluate after each VBlank, relative to the previous frame boundary.
// Round to the nearest refresh to tolerate jitter in the wakeup time.
constexpr std::chrono::nanoseconds RefreshThreshold(unsigned hz, unsigned refreshes) {
  return std::chrono::nanoseconds((2LL * refreshes - 1) * 500000000LL / hz);
}

// Present(1) already synchronizes the submitted frame. If the next update
// is due, another WaitForVBlank would turn a small overrun into a full
// missed refresh. Keep the original phase for sub-half-refresh overruns,
// but rebase after a longer stall instead of accumulating catch-up frames.
constexpr bool ConsumeElapsedFrame(unsigned hz, unsigned refreshes,
                                   std::chrono::steady_clock::time_point now,
                                   std::chrono::steady_clock::time_point& last) {
  if (last == std::chrono::steady_clock::time_point{}) return false;
  const auto period = std::chrono::nanoseconds(1'000'000'000LL * refreshes / hz);
  const auto elapsed = now - last;
  if (elapsed < period) return false;
  last = elapsed - period < RefreshThreshold(hz, 1) ? last + period : now;
  return true;
}
}  // namespace pvz
