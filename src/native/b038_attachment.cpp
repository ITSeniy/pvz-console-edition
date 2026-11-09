// B038. Complete Xbox attachment lifecycle and update translations, T18.
#include "native/replacement.h"
#include "native/guest_call.h"
#include "xbox/Attachment.h"
#include <array>
PVZ_NATIVE_BATCH(b038)
REX_EXTERN(sub_82126CE8);
REX_EXTERN(sub_82126F28);
REX_EXTERN(sub_82127BE0);
REX_EXTERN(sub_82127D60);
REX_EXTERN(sub_82128580);
REX_EXTERN(sub_821DFC78);
REX_EXTERN(sub_821E1CC8);
REX_EXTERN(sub_82280BF0);
REX_EXTERN(sub_82281FF0);
REX_EXTERN(sub_82283CE8);
REX_EXTERN(sub_824A9E18);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825DDD38);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9540);
REX_EXTERN(sub_825FCDE0);
namespace {
using pvz::native::Call;
using pvz::native::Frame;
using namespace pvz::xbox;
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}
uint32_t Holder(uint8_t* b) {
  return pvz::guest::Read(b, 0x82D0BC44);
}
// The key's low 16 bits select a slot; the complete key guards reuse of that slot.
uint32_t Lookup(uint8_t* b, uint32_t pool, uint32_t id, uint32_t stride, uint32_t keyOffset) {
  auto& a = At<DataArray>(b, pool);
  const uint32_t index = uint16_t(id);
  if (!id || index >= uint32_t(a.capacity))
    return 0;
  const uint32_t p = uint32_t(a.block) + index * stride;
  return pvz::guest::Read(b, p + keyOffset) == id ? p : 0;
}
uint32_t Pool(uint8_t* b, uint32_t holder, uint32_t kind) {
  return pvz::guest::Read(b, holder + kind * 4);
}
void Construct(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x90);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0xA4, self);
  Call(c, b, sub_82126CE8, 0x82126D94, {self});
  auto& object = At<Attachment>(b, self);
  object.vtable = 0x820B4830;
  pvz::guest::Write(b, sp + 0x50, self + 0x1C);
  for (uint32_t i = 0; i < 16; ++i)
    Call(c, b, sub_824A9E18, 0x82126DB8, {self + 0x24 + i * 0x30});
  pvz::guest::Write(b, sp + 0x50, self + 0x1C);
  pvz::guest::Write(b, sp + 0x54, uint32_t(0x305));
  Call(c, b, sub_82128580, 0x82126DE0, {self + 4, sp + 0x50});
  Call(c, b, sub_825FCDE0, 0x82126DF0, {self + 0x1C, 0, 0x305});
  object.count = 0;
  object.dead = 0;
  c.r3.u64 = self;
}
void Delete(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x80);
  pvz::guest::Write(b, c.r1.u32 + 0x94, self);
  auto& object = At<Attachment>(b, self);
  object.vtable = 0x820B4830;
  Call(c, b, sub_82127D60, 0x82126E64, {self});
  object.vtable = 0x820B4828;
  if (object.storage.begin)
    Call(c, b, sub_825F8F50, 0x82126E84, {uint32_t(object.storage.begin)});
  const uint32_t proxy = object.storage.proxy;
  object.storage.begin = 0;
  object.storage.end = 0;
  object.storage.capacity_end = 0;
  Call(c, b, sub_825F8F50, 0x82126E9C, {proxy});
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x82126EB0, {self});
  c.r3.u64 = self;
}
void Update(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x90);
  auto& object = At<Attachment>(b, self);
  for (int32_t i = 0; i < int32_t(object.count); ++i) {
    const uint32_t entry = self + 0x1C + uint32_t(i) * 0x30;
    const uint32_t kind = At<AttachmentEntry>(b, entry).kind;
    const uint32_t id = At<AttachmentEntry>(b, entry).id;
    bool live = false;
    if (kind <= 3) {
      constexpr uint32_t sizes[]{0x48, 0x108, 0xCC, 0x328};
      constexpr uint32_t keys[]{0x44, 0x104, 0xC8, 0x324};
      const uint32_t p = Lookup(b, Pool(b, Holder(b), kind), id, sizes[kind], keys[kind]);
      if (p) {
        switch (kind) {
        case 0:
          if (!At<AttachmentParticle>(b, p).dead) {
            Call(c, b, sub_82281FF0, 0x82126FD4, {p});
            live = true;
          }
          break;
        case 1: {
          auto& trail = At<AttachmentTrail>(b, p);
          if (!trail.dead) {
            trail.age = int32_t(uint32_t(trail.age) + 1);
            if (int32_t(trail.age) >= int32_t(trail.duration)) {
              if (uint32_t(At<AttachmentTrailDefinition>(b, trail.definition).flags) & 1)
                trail.age = 0;
              else
                trail.dead = 1;
            }
            live = true;
          }
          break;
        }
        case 2:
          if (!At<AttachmentReanimation>(b, p).dead) {
            Call(c, b, sub_821DFC78, 0x821270A8, {p});
            live = true;
          }
          break;
        case 3:
          Call(c, b, sub_82126F28, 0x821270EC, {p});
          live = true;
          break;
        }
      }
    }
    if (!live) {
      const int32_t remaining = int32_t(uint32_t(object.count) - uint32_t(i) - 1);
      if (remaining > 0) {
        Call(c, b, sub_825F9540, 0x82127124, {entry, entry + 0x30, uint32_t(remaining) * 0x30});
        --i; // Xbox only revisits the shifted slot when a tail was moved.
      }
      object.count = int32_t(uint32_t(object.count) - 1);
    }
  }
  if (int32_t(object.count) == 0)
    object.dead = 1;
}
template <bool Kill> void Clear(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0xA0);
  auto& object = At<Attachment>(b, self);
  const uint32_t holder = Holder(b);
  const std::array pools{Pool(b, holder, 0), Pool(b, holder, 1), Pool(b, holder, 2), Pool(b, holder, 3)};
  for (int32_t i = 0; i < int32_t(object.count); ++i) {
    const uint32_t entry = self + 0x1C + uint32_t(i) * 0x30;
    auto& e = At<AttachmentEntry>(b, entry);
    const uint32_t kind = e.kind;
    if (kind <= 3) {
      constexpr uint32_t sizes[]{0x48, 0x108, 0xCC, 0x328};
      constexpr uint32_t keys[]{0x44, 0x104, 0xC8, 0x324};
      const uint32_t p = Lookup(b, pools[kind], e.id, sizes[kind], keys[kind]);
      if (p) {
        if constexpr (Kill) {
          switch (kind) {
          case 0:
            Call(c, b, sub_82280BF0, 0x82127E04, {p});
            break;
          case 1:
            At<AttachmentTrail>(b, p).dead = 1;
            break;
          case 2:
            Call(c, b, sub_821E1CC8, 0x82127E7C, {p});
            break;
          case 3:
            Call(c, b, sub_82127D60, 0x82127EB8, {p});
            break;
          }
        } else {
          switch (kind) {
          case 0:
            At<AttachmentParticle>(b, p).attached = 0;
            break;
          case 1:
            At<AttachmentTrail>(b, p).attached = 0;
            break;
          case 2:
            At<AttachmentReanimation>(b, p).attached = 0;
            break;
          case 3:
            Call(c, b, sub_82127BE0, 0x82127D34, {p});
            break;
          }
        }
      }
    }
    e.id = 0;
  }
  object.count = 0;
  object.dead = 1;
}
void ConstructHolder(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  pvz::guest::Write(b, 0x82D0BC44, self);
  constexpr uint32_t allocLR[]{0x821853C0, 0x8218543C, 0x82185478, 0x821854B4};
  for (uint32_t kind = 0; kind < 4; ++kind) {
    Call(c, b, sub_825DDB78, allocLR[kind], {kind == 0 ? 0x7Cu : 0x1Cu});
    const uint32_t pool = c.r3.u32;
    if (pool) {
      for (uint32_t j = 0; j < (kind == 0 ? 3u : 1u); ++j) {
        auto& a = At<DataArray>(b, pool + j * 0x1C);
        a.block = 0;
        a.max_used = 0;
        a.capacity = 0;
        a.free_head = 0;
        a.size = 0;
        a.next_key = 1;
        a.name = 0;
      }
    }
    pvz::guest::Write(b, self + kind * 4, pool);
  }
  Call(c, b, sub_82283CE8, 0x821854F0, {Pool(b, self, 0)});
  constexpr uint32_t sizes[]{0x42000, 0x33000, 0xCA000};
  constexpr uint32_t names[]{0x820CBECC, 0x820C5914, 0x820B4818};
  constexpr uint32_t keys[]{0xD261, 0xD561, 0xD474};
  constexpr uint32_t lrs[]{0x82185500, 0x82185534, 0x82185564};
  for (uint32_t i = 0; i < 3; ++i) {
    const uint32_t pool = Pool(b, self, i + 1);
    Call(c, b, sub_825DDD38, lrs[i], {sizes[i]});
    auto& a = At<DataArray>(b, pool);
    a.block = c.r3.u32;
    a.name = names[i];
    a.next_key = keys[i];
    a.capacity = 0x400;
  }
}
} // namespace
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b038, P, attachment_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,      \
                               noOutputs, NoRanges)
SNAP(82126D78, true, Construct)
SNAP(82126E38, true, Delete)
SNAP(82126F28, true, Update)
SNAP(82127BE0, false, Clear<false>)
SNAP(82127D60, true, Clear<true>)
SNAP(821853A0, true, ConstructHolder)
#undef SNAP
