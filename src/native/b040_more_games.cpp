// B040. Complete Xbox MoreGamesAd destructors; T18 evidence manifest.
#include "native/replacement.h"
#include "native/guest_call.h"
#include "xbox/MoreGamesAd.h"
#include <array>
PVZ_NATIVE_BATCH(b040)
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82583158);
REX_EXTERN(sub_825F8F50);
namespace {
using pvz::native::Call;
using pvz::native::Frame;
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
void Destroy(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  pvz::guest::Write(b, c.r1.u32 + 0x84, self);
  auto& object = *reinterpret_cast<pvz::xbox::MoreGamesAd*>(b + self);
  object.vtable = 0x8207E02C;
  for (uint32_t offset : {4u, 8u}) {
    const uint32_t child = pvz::guest::Read(b, self + offset);
    if (child) {
      pvz::native::Args(c, {child, 1});
      pvz::native::Virtual(c, b, child, 0, offset == 4 ? 0x825831A4 : 0x825831C4);
    }
  }
  Call(c, b, sub_821269C0, 0x825831D4, {self + 0xC, 1, 0});
}
void Delete(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_82583158, 0x825835D8, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x825835E8, {self});
  c.r3.u64 = self;
}
} // namespace
// Eligibility is selected only after discovery on the completed implementation.
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b040, P, more_games_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,      \
                               noOutputs, NoRanges)
SNAP(82583158, false, Destroy)
SNAP(825835B8, false, Delete)

#undef SNAP
