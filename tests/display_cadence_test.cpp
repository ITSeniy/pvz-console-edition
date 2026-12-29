#include "display_cadence.h"

#include <iostream>
#include <utility>

int main() {
  using namespace std::chrono_literals;
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::time_point{} + 1s;
  for (const auto [hz, count] : {std::pair{60u, 1u}, {75u, 1u}, {100u, 1u},
                                 {120u, 2u}, {144u, 2u}, {165u, 2u}, {240u, 3u}, {360u, 4u}}) {
    const auto refresh = 1'000'000'000ns / hz;
    const auto threshold = pvz::RefreshThreshold(hz, count);
    if (pvz::RefreshesPerFrame(hz) != count ||
        (count - 1) * refresh + 1ms >= threshold || count * refresh - 1ms < threshold) {
      std::cerr << "Unexpected frame cadence at " << hz << " Hz\n";
      return 1;
    }
    const auto period = 1'000'000'000ns * count / hz;
    auto last = start;
    if (pvz::ConsumeElapsedFrame(hz, count, start + period - 1ns, last) || last != start ||
        !pvz::ConsumeElapsedFrame(hz, count, start + period, last) || last != start + period ||
        !pvz::ConsumeElapsedFrame(hz, count, start + period * 2 + 1ms, last) ||
        last != start + period * 2) {
      std::cerr << "Unexpected frame deadline at " << hz << " Hz\n";
      return 1;
    }
  }
  // At 165 Hz the first wait after 10 ms of work already lands on the
  // second refresh. Only the queue drain needs a third refresh.
  static_assert(6100us < pvz::RefreshThreshold(165, 2));
  static_assert(12083us >= pvz::RefreshThreshold(165, 2));
  static_assert(12083us < pvz::RefreshThreshold(165, 3));
  static_assert(18136us >= pvz::RefreshThreshold(165, 3));
  auto last = Clock::time_point{};
  if (pvz::ConsumeElapsedFrame(165, 2, start, last)) return 1;
  last = start;
  if (pvz::ConsumeElapsedFrame(165, 3, start + 13ms, last)) return 1;  // queue drain
  if (!pvz::ConsumeElapsedFrame(165, 2, start + 13ms, last)) return 1;
  if (pvz::ConsumeElapsedFrame(165, 2, start + 24ms, last)) return 1;
  if (!pvz::ConsumeElapsedFrame(165, 2, start + 25ms, last)) return 1;
  if (!pvz::ConsumeElapsedFrame(165, 2, start + 300ms, last) || last != start + 300ms ||
      pvz::ConsumeElapsedFrame(165, 2, start + 301ms, last)) return 1;
}
