// B037. Xbox EndBracket, including diagnostic output and timer conversion.
#include "native/replacement.h"
#include "native/guest_call.h"
#include "xbox/Perf.h"
#include <array>
#include <cmath>
#include <climits>
PVZ_NATIVE_BATCH(b037)
REX_EXTERN(sub_824B7D88);
REX_EXTERN(sub_8227F4C0);
namespace {
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
void EndBracket(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  pvz::native::Frame frame(c, b, 0x90);
  auto& state = *reinterpret_cast<pvz::xbox::HesitationState*>(b + 0x82D446E8);
  auto& bracket = *reinterpret_cast<pvz::xbox::HesitationBracket*>(b + self);
  if (!state.enabled || int32_t(bracket.start) == -1)
    return;
  state.depth = int32_t(uint32_t(state.depth) - 2);
  pvz::native::Call(c, b, sub_824B7D88, 0x8227F710, {0x82D446F0});
  c.fpscr.disableFlushMode();
  const int64_t ticks = std::isnan(c.f1.f64)          ? int64_t(0x80000000U)
                        : c.f1.f64 >= double(INT_MAX) ? INT_MAX
                                                      : simde_mm_cvttsd_si32(simde_mm_load_sd(&c.f1.f64));
  const uint64_t storedTicks = std::byteswap(uint64_t(ticks));
  std::memcpy(b + c.r1.u32 + 0x70, &storedTicks, 8);
  pvz::native::Call(c, b, sub_8227F4C0, 0x8227F734,
                    {0x820CB8A8, self, uint32_t(ticks) - uint32_t(bracket.start)});
  bracket.start = -1;
}
} // namespace
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b037, P, hesitation_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,      \
                               noOutputs, NoRanges)
SNAP(8227F6C8, true, EndBracket)

#undef SNAP
