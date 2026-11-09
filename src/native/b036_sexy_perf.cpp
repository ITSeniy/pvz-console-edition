// B036. Xbox SexyPerf::GetResults; formatting and tree traversal remain guest calls.
#include "native/replacement.h"
#include "native/guest_call.h"
#include "xbox/Perf.h"
#include <array>
#include <bit>
PVZ_NATIVE_BATCH(b036)
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_821851F0);
REX_EXTERN(sub_82486A08);
REX_EXTERN(sub_825FB658);
namespace {
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
uint64_t Read64(uint8_t* b, uint32_t p) {
  uint64_t v;
  std::memcpy(&v, b + p, 8);
  return std::byteswap(v);
}
void Write64(uint8_t* b, uint32_t p, uint64_t v) {
  v = std::byteswap(v);
  std::memcpy(b + p, &v, 8);
}
void GetResults(PPCContext& c, uint8_t* b) {
  const uint32_t result = c.r3.u32;
  pvz::native::Frame frame(c, b, 0x2B0);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x2C4, result);
  pvz::guest::Write(b, sp + 0x58, uint32_t(0));
  pvz::native::Call(c, b, sub_821269C0, 0x824B7EF0, {result, 0, 0});
  pvz::guest::Write(b, sp + 0x58, uint32_t(1));
  c.fpscr.disableFlushMode();
  const double total = std::bit_cast<double>(Read64(b, 0x828A38C8));
  c.f1.f64 = total;
  Write64(b, sp + 0x20, c.f1.u64);
  c.r5.u64 = c.f1.u64;
  pvz::native::Call(c, b, sub_825FB658, 0x824B7F1C, {sp + 0x70, 0x82065E20});
  auto append = [&](uint32_t lr) {
    uint32_t length = 0;
    while (b[sp + 0x70 + length])
      ++length;
    pvz::native::Call(c, b, sub_821851F0, lr, {result, sp + 0x70, length});
  };
  append(0x824B7F4C);
  auto& map = *reinterpret_cast<pvz::xbox::PerfMap*>(b + 0x828A38F0);
  pvz::guest::Write(b, sp + 0x50, uint32_t(map.proxy));
  pvz::guest::Write(b, sp + 0x54, pvz::guest::Read(b, uint32_t(map.head)));
  const double percent = std::bit_cast<double>(Read64(b, 0x82065F60));
  for (;;) {
    const uint32_t proxy = pvz::guest::Read(b, sp + 0x50);
    const uint32_t node = pvz::guest::Read(b, sp + 0x54);
    if (!proxy || proxy != uint32_t(map.proxy))
      ppc_trap(c, b, 22);
    if (node == uint32_t(map.head))
      break;
    if (!proxy)
      ppc_trap(c, b, 22);
    const uint32_t owner = pvz::guest::Read(b, proxy);
    if (node == pvz::guest::Read(b, owner + 0x18))
      ppc_trap(c, b, 22);
    auto& entry = *reinterpret_cast<pvz::xbox::PerfNode*>(b + node);
    c.fpscr.disableFlushMode();
    c.f1.f64 = (double(entry.total) / total) * percent;
    c.f2.f64 = entry.total;
    c.f3.f64 = double(entry.total) / double(int32_t(entry.calls));
    c.f4.f64 = entry.longest;
    Write64(b, sp + 0x38, c.f2.u64);
    Write64(b, sp + 0x60, uint64_t(int64_t(int32_t(entry.calls))));
    Write64(b, sp + 0x40, c.f3.u64);
    Write64(b, sp + 0x30, c.f1.u64);
    Write64(b, sp + 0x48, c.f4.u64);
    pvz::guest::Write(b, sp + 0x68, node + 0x10);
    c.r7.u64 = c.f1.u64;
    c.r8.u64 = c.f2.u64;
    c.r9.u64 = c.f3.u64;
    c.r10.u64 = c.f4.u64;
    pvz::native::Call(c, b, sub_825FB658, 0x824B8018,
                      {sp + 0x70, 0x82065E34, uint32_t(entry.name), uint32_t(entry.calls)});
    append(0x824B8048);
    pvz::native::Call(c, b, sub_82486A08, 0x824B8050, {sp + 0x50});
  }
  c.r3.u64 = result;
}
} // namespace
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b036, P, sexy_perf_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,       \
                               noOutputs, NoRanges)
SNAP(824B7EC0, false, GetResults)

#undef SNAP
