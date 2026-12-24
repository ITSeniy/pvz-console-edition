// B006. Complete Xbox 584109FF / 0.0.1.4 translations of the profile classes, T20.
// Source of behaviour: generated Xbox bodies only; runtime-data/t20/evidence/manifest.json.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/Profiles.h"
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstring>
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#include "native/guest_call.h"
PVZ_NATIVE_BATCH(b006)
REX_EXTERN(sub_82125658);
REX_EXTERN(sub_821256C0);
REX_EXTERN(sub_82126B38);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82128DB0);
REX_EXTERN(sub_82184F78);
REX_EXTERN(sub_82185040);
REX_EXTERN(sub_82199CE8);
REX_EXTERN(sub_821A8CE8);
REX_EXTERN(sub_821AF4F0);
REX_EXTERN(sub_821B0F00);
REX_EXTERN(sub_821B1330);
REX_EXTERN(sub_821D9030);
REX_EXTERN(sub_822CA130);
REX_EXTERN(sub_82478578);
REX_EXTERN(sub_82478818);
REX_EXTERN(sub_8247B1B0);
REX_EXTERN(sub_82495108);
REX_EXTERN(sub_82497150);
REX_EXTERN(sub_82497698);
REX_EXTERN(sub_824AABD0);
REX_EXTERN(sub_824B5F78);
REX_EXTERN(sub_824B6338);
REX_EXTERN(sub_824B63B8);
REX_EXTERN(sub_824B6990);
REX_EXTERN(sub_8254B120);
REX_EXTERN(sub_8254B6C8);
REX_EXTERN(sub_8254C008);
REX_EXTERN(sub_825553C8);
REX_EXTERN(sub_82559C60);
REX_EXTERN(sub_82559C80);
REX_EXTERN(sub_82559CD0);
REX_EXTERN(sub_82559DC0);
REX_EXTERN(sub_8255AA40);
REX_EXTERN(sub_8255AAE0);
REX_EXTERN(sub_8255AB30);
REX_EXTERN(sub_8255AB58);
REX_EXTERN(sub_8255B190);
REX_EXTERN(sub_8255B290);
REX_EXTERN(sub_8255B4C8);
REX_EXTERN(sub_82578E28);
REX_EXTERN(sub_82588A48);
REX_EXTERN(sub_82588B50);
REX_EXTERN(sub_825886E8);
REX_EXTERN(sub_82589098);
REX_EXTERN(sub_82589838);
REX_EXTERN(sub_825898D8);
REX_EXTERN(sub_82589AB0);
REX_EXTERN(sub_8258A188);
REX_EXTERN(sub_8258A2B0);
REX_EXTERN(sub_8258A628);
REX_EXTERN(sub_8258A7D8);
REX_EXTERN(sub_8258A8A8);
REX_EXTERN(sub_8258A8C0);
REX_EXTERN(sub_8258A8D8);
REX_EXTERN(sub_8258A8F0);
REX_EXTERN(sub_82593198);
REX_EXTERN(sub_82593348);
REX_EXTERN(sub_825934B8);
REX_EXTERN(sub_825934C8);
REX_EXTERN(sub_825936D8);
REX_EXTERN(sub_82593910);
REX_EXTERN(sub_82593A08);
REX_EXTERN(sub_82593A18);
REX_EXTERN(sub_82593B90);
REX_EXTERN(sub_82593BB0);
REX_EXTERN(sub_825896F0);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825FA4A0);
REX_EXTERN(sub_825FCDE0);
#endif
namespace {
using namespace pvz::xbox;
using pvz::guest::Read;
using pvz::guest::Write;

template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}

const std::array r3Out{pvz::native::RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };

void Field2C(PPCContext& c, uint8_t* b) {
  c.r3.u64 = Read(b, c.r3.u32 + 0x2C);
}
void Field24(PPCContext& c, uint8_t* b) {
  c.r3.u64 = Read(b, c.r3.u32 + 0x24);
}
// r11 is scratch on Xbox and is not part of either contract.
void ResetField158(PPCContext& c, uint8_t* b) {
  auto& field = At<LawnPlayerInfo>(b, c.r3.u32).field_158;
  if (int32_t(field) == -1)
    field = 0;
}
void ConstructPlayerInfo(PPCContext& c, uint8_t* b) {
  auto& p = At<DefaultPlayerInfo>(b, c.r3.u32);
  p.profile_mgr = c.r4.u32;
  p.field_4 = 0;
  p.vtable = 0x82081F58;
}
void ConstructProfileMgrBase(PPCContext& c, uint8_t* b) {
  auto& p = At<DefaultProfileMgr>(b, c.r3.u32);
  p.context = c.r4.u32;
  p.vtable = 0x8207F8D8;
}
void DestructProfileMgrBase(PPCContext& c, uint8_t* b) {
  At<DefaultProfileMgr>(b, c.r3.u32).vtable = 0x8207F8D8;
}

const auto Self30Ranges = [](const PPCContext& c) { return std::array{pvz::native::Range{c.r3.u32, 0x10}}; };
const auto Self8Ranges = [](const PPCContext& c) { return std::array{pvz::native::Range{c.r3.u32, 8}}; };
const auto Self4Ranges = [](const PPCContext& c) { return std::array{pvz::native::Range{c.r3.u32, 4}}; };
const auto Field158Ranges = [](const PPCContext& c) {
  return std::array{pvz::native::Range{c.r3.u32 + 0x158, 4}};
};

#ifndef PVZ_BATCH_SYNTHETIC_TEST
using pvz::native::Call;
using pvz::native::Frame;

constexpr uint32_t kApp = 0x82D0BC88;
constexpr uint32_t kFileSystem = 0x828923E8;

template <class Function> void Go(PPCContext& c, uint8_t* b, Function f, uint32_t lr) {
  c.lr = lr;
  f(c, b);
}
void IndirectCall(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t slot, uint32_t lr) {
  ctx.ctr.u64 = Read(base, Read(base, self) + slot);
  ctx.lr = lr;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}
void IndirectTail(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t slot) {
  ctx.ctr.u64 = Read(base, Read(base, self) + slot);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}
void VCall(PPCContext& c, uint8_t* b, uint32_t self, uint32_t slot, uint32_t lr,
           std::initializer_list<uint32_t> args) {
  pvz::native::Args(c, args);
  IndirectCall(c, b, self, slot, lr);
}
template <class Function> void Tidy(PPCContext& c, uint8_t* b, Function f, uint32_t s, uint32_t lr) {
  Call(c, b, f, lr, {s, 1, 0});
}

// Checked MSVC map iterators: a null owner or a foreign owner traps, then the
// dereference compares the node with the owner's head.
void CheckOwner(PPCContext& c, uint8_t* b, uint32_t proxy, uint32_t mapProxy) {
  if (!proxy || proxy != mapProxy)
    ppc_trap(c, b, 22);
}
void CheckNode(PPCContext& c, uint8_t* b, uint32_t proxy, uint32_t node) {
  uint32_t owner = 0;
  if (!proxy)
    ppc_trap(c, b, 22);
  else
    owner = Read(b, proxy);
  if (node == Read(b, owner + 0x18))
    ppc_trap(c, b, 22);
}
uint32_t TextPointer(uint8_t* b, uint32_t s) {
  return uint32_t(At<ProfileString>(b, s).capacity) >= 16u ? Read(b, s + 4) : s + 4;
}
void AtomicIncrement(uint8_t* b, uint32_t address) {
#if defined(__APPLE__) && !defined(__cpp_lib_atomic_ref)
  // Xcode 16's libc++ lacks atomic_ref. Preserve the big-endian CAS loop
  // and sequential consistency on the existing guest storage.
  auto* word = reinterpret_cast<uint32_t*>(b + address);
  uint32_t old = __atomic_load_n(word, __ATOMIC_SEQ_CST);
  while (!__atomic_compare_exchange_n(word, &old, std::byteswap(uint32_t(std::byteswap(old) + 1)),
                                      true, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
  }
#else
  std::atomic_ref<uint32_t> word(*reinterpret_cast<uint32_t*>(b + address));
  uint32_t old = word.load();
  while (!word.compare_exchange_weak(old, std::byteswap(uint32_t(std::byteswap(old) + 1)))) {
  }
#endif
}
// Shared tail: acquire the profile through its vtable and stamp the use serial.
void Touch(PPCContext& c, uint8_t* b, uint32_t self, uint32_t player, uint32_t lr) {
  c.r3.u64 = player;
  IndirectCall(c, b, player, 0x1C, lr);
  auto& m = At<DefaultProfileMgr>(b, self);
  const uint32_t serial = m.next_serial;
  c.r3.u64 = player;
  m.next_serial = serial + 1;
  At<DefaultPlayerInfo>(b, player).serial = serial;
}

void CopyName(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, source = c.r4.u32;
  Frame frame(c, b, 0x60);
  auto& s = At<ProfileString>(b, self);
  s.size = 0;
  s.capacity = 0xF;
  s.inline_text[0] = 0;
  Call(c, b, sub_82126B38, 0x821D8EC8, {self, source + 0xC, 0, 0xFFFFFFFFu});
  c.r3.u64 = self;
}
void DeleteLawnPlayerInfo(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x70);
  At<LawnPlayerInfo>(b, self).base.vtable = 0x820C5620;
  Go(c, b, sub_8254B6C8, 0x821D8F2C);
  c.r3.u64 = self;
  if (flags & 1) {
    Go(c, b, sub_825F8F50, 0x821D8F40);
    c.r3.u64 = self;
  }
}
void SyncPlayerData(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, sync = c.r4.u32, section = c.r5.u32;
  Frame frame(c, b, 0x70);
  VCall(c, b, Read(b, kApp), 0x19C, 0x821D8F90, {Read(b, kApp)});
  if (!uint8_t(c.r3.u32)) {
    c.r3.u64 = 1;
    return;
  }
  if (section == 0) {
    Call(c, b, sub_821D9030, 0x821D9024, {self, sync});
    return;
  }
  if (section == 1) {
    uint32_t record = self + 0x510;
    for (uint32_t i = 0; i < 50; ++i, record += 0x14)
      Call(c, b, sub_82559C60, 0x821D9000, {sync, record, 0x14});
    c.r3.u64 = 1;
    return;
  }
  if (section >= 3) {
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_82559C60, 0x821D8FCC, {sync, self + 0x96C, 0x98});
  Call(c, b, sub_82559C60, 0x821D8FDC, {sync, self + 0x910, 8});
  c.r3.u64 = 1;
}
void SyncSummary(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, sync = c.r4.u32;
  Frame frame(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  if (Read(b, sync + 4) != 0)
    IndirectCall(c, b, self, 0xC, 0x821D9060);
  Write(b, sp + 0x50, 0x13);
  Call(c, b, sub_82559C80, 0x821D9074, {sync, sp + 0x50});
  const uint32_t version = Read(b, sp + 0x50);
  Write(b, sync + 0xC, version);
  if (int32_t(version) != 0x13)
    Call(c, b, sub_824AABD0, 0x821D9094, {0x820C5568, version, 0x13});
  Call(c, b, sub_82559C80, 0x821D90A0, {sync, self + 0x21C});
  Call(c, b, sub_82559C80, 0x821D90AC, {sync, self + 0x220});
  Call(c, b, sub_82559CD0, 0x821D90B8, {sync, self + 0x218});
  for (uint32_t i = 0; i < 100; ++i)
    Call(c, b, sub_82559C80, 0x821D90CC, {sync, self + 0x224 + i * 4});
  for (uint32_t i = 0; i < 80; ++i)
    Call(c, b, sub_82559C80, 0x821D90EC, {sync, self + 0x3B4 + i * 4});
  Call(c, b, sub_82559C80, 0x821D9104, {sync, self + 0x4F4});
  Call(c, b, sub_82559C80, 0x821D9110, {sync, self + 0x4F8});
  Call(c, b, sub_82559DC0, 0x821D911C, {sync, self + 0x4FC});
  Call(c, b, sub_82559C80, 0x821D9128, {sync, self + 0x500});
  Call(c, b, sub_82559C80, 0x821D9134, {sync, self + 0x504});
  Call(c, b, sub_82559C80, 0x821D9140, {sync, self + 0x50C});
  Call(c, b, sub_82559C80, 0x821D914C, {sync, self + 0x508});
  Call(c, b, sub_8255AAE0, 0x821D9158, {sync, self + 0x8F8});
  Call(c, b, sub_8255AAE0, 0x821D9164, {sync, self + 0x900});
  for (uint32_t i = 0; i < 6; ++i)
    Call(c, b, sub_8255AA40, 0x821D9178, {sync, self + 0x91C + i});
  Call(c, b, sub_82559C60, 0x821D9194, {sync, self + 0x92A, 0x20});
  Call(c, b, sub_82559C60, 0x821D91A4, {sync, self + 0x94A, 0x20});
  c.r3.u64 = 1;
}
void DeleteAllUserFiles(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0xB0);
  const uint32_t sp = c.r1.u32;
  Go(c, b, sub_8255B4C8, 0x821D91D0);
  for (uint32_t index = 0; int32_t(index) <= 0x5B; ++index) {
    VCall(c, b, self, 4, 0x821D91F4, {self});
    Call(c, b, sub_821B1330, 0x821D9200, {sp + 0x50, index});
    Call(c, b, sub_82478578, 0x821D920C, {Read(b, kFileSystem), sp + 0x50});
    if (Read(b, sp + 0x68) >= 0x10)
      Call(c, b, sub_825F8F50, 0x821D9220, {Read(b, sp + 0x54)});
    Write(b, sp + 0x68, 0xF);
    Write(b, sp + 0x64, 0);
    b[sp + 0x54] = 0;
  }
}
void ResetPlayer(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  auto& p = At<LawnPlayerInfo>(b, self);
  p.field_21c = 0;
  p.field_220 = 0;
  for (auto& value : p.levels)
    value = 0;
  for (auto& value : p.values_3b4)
    value = 0;
  p.field_4f4 = 0;
  p.field_4f8 = 0;
  p.field_4fc = 0;
  p.field_500 = 0;
  p.field_504 = 0;
  Call(c, b, sub_825FCDE0, 0x821D92E0, {self + 0x510, 0, 0x3E8});
  p.field_508 = 0;
  p.field_50c = 0;
  for (auto& value : p.words_974)
    value = 0;
  p.field_980 = 0;
  for (auto& value : p.words_984)
    value = 0;
  p.award_flags = 0;
  const uint32_t defaultValue = Read(b, 0x820B5244);
  Write(b, self + 0x9F8, defaultValue);
  Write(b, self + 0x9FC, defaultValue);
  Write(b, self + 0xA00, defaultValue);
  Call(c, b, sub_825FCDE0, 0x821D932C, {self + 0x998, 0, 0x31});
  Call(c, b, sub_825FCDE0, 0x821D933C, {self + 0x9C9, 0, 0x22});
  p.field_96c = 0;
  p.field_970 = 0;
  p.flags = 0;
  p.field_910 = 0;
  // Raw copies: the Xbox lfd/stfd pair moves the 64-bit pattern unchanged.
  std::memcpy(b + self + 0x900, b + 0x820B53C0, 8);
  std::memcpy(b + self + 0x8F8, b + 0x820B53C0, 8);
  for (auto& value : p.bytes_91c)
    value = 0;
  p.flag_908 = 0;
  p.flag_909 = 0;
  p.flag_90a = 0;
  p.flag_918 = 0;
  p.flag_919 = 0;
  p.flag_91a = 0;
  p.flag_91b = 0;
  p.flag_922 = 0;
  p.field_924 = 0;
  p.flag_928 = 0;
  p.flag_929 = 0;
  Call(c, b, sub_825FCDE0, 0x821D93B8, {self + 0x92A, 0, 0x20});
  Call(c, b, sub_825FCDE0, 0x821D93C8, {self + 0x94A, 0, 0x20});
}
// One first-time award: mark it, then append {user name, award id} to the caller's list.
void Award(PPCContext& c, uint8_t* b, uint32_t self, uint32_t count, uint32_t list, uint32_t mask,
           uint32_t id, uint32_t lr, bool clear928 = false) {
  auto& p = At<LawnPlayerInfo>(b, self);
  const uint32_t flags = p.award_flags;
  if (flags & mask)
    return;
  p.award_flags = flags | mask;
  if (clear928)
    p.flag_928 = 0;
  Write(b, list + Read(b, count) * 8 + 4, id);
  VCall(c, b, self, 4, lr, {self});
  Write(b, list + Read(b, count) * 8, c.r3.u32);
  Write(b, count, Read(b, count) + 1);
}
void AwardFlag(PPCContext& c, uint8_t* b, uint32_t self, uint32_t count, uint32_t list, uint8_t flag,
               uint32_t mask, uint32_t id, uint32_t lr, bool clear928 = false) {
  if (flag)
    Award(c, b, self, count, list, mask, id, lr, clear928);
}
void CollectAwards(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, count = c.r4.u32, list = c.r5.u32;
  Frame frame(c, b, 0x110);
  const uint32_t sp = c.r1.u32;
  auto& p = At<LawnPlayerInfo>(b, self);
  VCall(c, b, Read(b, kApp), 0x19C, 0x821D94CC, {Read(b, kApp)});
  if (!uint8_t(c.r3.u32)) {
    if (p.flag_929 || !p.flag_91b)
      return;
    p.flag_929 = 1;
    Call(c, b, sub_82125658, 0x821D9508, {sp + 0x90, 0x820B4290});
    Call(c, b, sub_82125658, 0x821D9518, {sp + 0x70, 0x820C55A0});
    Call(c, b, sub_82125658, 0x821D9528, {sp + 0x50, 0x820C55E4});
    const uint32_t app = Read(b, kApp);
    VCall(c, b, app, 0x12C, 0x821D9554, {app, 0x47, 1, sp + 0x50, sp + 0x70, sp + 0x90, 1});
    const uint32_t dialog = c.r3.u32;
    Call(c, b, sub_821256C0, 0x821D9560, {sp + 0x50});
    Call(c, b, sub_821256C0, 0x821D9568, {sp + 0x70});
    Call(c, b, sub_821256C0, 0x821D9570, {sp + 0x90});
    VCall(c, b, dialog, 0x130, 0x821D9588, {dialog, 1});
    if (int32_t(c.r3.u32) != 0x3E8)
      return;
    VCall(c, b, self, 4, 0x821D95A4, {self});
    c.r4.u64 = 1;
    c.r5.u64 = 0;
    c.r6.s64 = -1;
    Go(c, b, sub_822CA130, 0x821D95B4);
    return;
  }
  if (int32_t(p.field_158) == -1 && !p.flag_908) {
    Go(c, b, sub_821AF4F0, 0x821D95D8);
    const uint32_t store = c.r3.u32;
    VCall(c, b, store, 0x130, 0x821D95F0, {store, 1});
    if (int32_t(Read(b, store + 0x190)) == 0x3E8)
      Call(c, b, sub_8254B120, 0x821D9604, {self});
    else
      p.flag_908 = 1;
  }
  if (int32_t(p.field_924) >= 5)
    Award(c, b, self, count, list, 0x80, 7, 0x821D9674);
  AwardFlag(c, b, self, count, list, p.flag_922, 0x10, 4, 0x821D96F0);
  uint32_t app = Read(b, kApp);
  if (Read(b, app + 0x9FC) != self && Read(b, app + 0xA00) != self)
    return;
  if ((uint32_t(p.flags) & 1) && self != Read(b, app + 0xA00)) {
    Award(c, b, self, count, list, 1, 0, 0x821D9794);
    app = Read(b, kApp);
  }
  bool all = true;
  for (uint32_t i = 0; i < 0x31; ++i) {
    Call(c, b, sub_821A8CE8, 0x821D97C8, {app, i, 0});
    if (!uint8_t(c.r3.u32)) {
      all = false;
      break;
    }
  }
  if (all && self != Read(b, app + 0xA00)) {
    Award(c, b, self, count, list, 2, 1, 0x821D9854);
    app = Read(b, kApp);
  }
  if (int32_t(p.levels[49]) >= 0x64 && self != Read(b, app + 0xA00))
    Award(c, b, self, count, list, 4, 2, 0x821D98E0);
  AwardFlag(c, b, self, count, list, p.flag_909, 8, 3, 0x821D995C);
  AwardFlag(c, b, self, count, list, p.flag_928, 0x20, 5, 0x821D99DC, true);
  AwardFlag(c, b, self, count, list, p.flag_91b, 0x40, 6, 0x821D9A58);
  AwardFlag(c, b, self, count, list, p.flag_918, 0x100, 8, 0x821D9AD4);
  AwardFlag(c, b, self, count, list, p.flag_91a, 0x200, 9, 0x821D9B50);
  if (uint32_t(p.field_980) >= 0x9C4)
    Award(c, b, self, count, list, 0x400, 0xA, 0x821D9BCC);
  AwardFlag(c, b, self, count, list, p.flag_919, 0x800, 0xB, 0x821D9C48);
}
void SyncIdentity(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, sync = c.r4.u32;
  Frame frame(c, b, 0x70);
  Call(c, b, sub_8255AB30, 0x8255B440, {sync, self + 0xC});
  Call(c, b, sub_82559CD0, 0x8255B44C, {sync, self + 0x28});
  Call(c, b, sub_82559CD0, 0x8255B458, {sync, self + 0x2C});
}
void ConstructDefaultPlayerInfo(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x60);
  Go(c, b, sub_82593B90, 0x8255B488);
  At<DefaultPlayerInfo>(b, self).vtable = 0x82077AE4;
  Call(c, b, sub_821269C0, 0x8255B4A4, {self + 0xC, 0, 0});
  c.r3.u64 = self;
}
void DeleteUserFile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0xD0);
  const uint32_t sp = c.r1.u32;
  VCall(c, b, self, 4, 0x8255B4F0, {self});
  const uint32_t name = c.r3.u32;
  Call(c, b, sub_82497698, 0x8255B504, {sp + 0x90, 0x820777B0, name});
  const uint32_t path = c.r3.u32;
  Call(c, b, sub_82495108, 0x8255B510, {sp + 0x70});
  Call(c, b, sub_82184F78, 0x8255B520, {sp + 0x50, c.r3.u32, path});
  Tidy(c, b, sub_821269C0, sp + 0x70, 0x8255B530);
  Tidy(c, b, sub_821269C0, sp + 0x90, 0x8255B540);
  Call(c, b, sub_82478578, 0x8255B550, {Read(b, kFileSystem), sp + 0x50});
  Tidy(c, b, sub_821269C0, sp + 0x50, 0x8255B560);
}
void LoadUserFile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Write(b, c.r1.u32 + 4, 0);
  Frame frame(c, b, 0x190);
  const uint32_t sp = c.r1.u32;
  Write(b, sp + 0x1A4, self);
  Call(c, b, sub_824B6990, 0x8255B620, {sp + 0x90});
  VCall(c, b, self, 4, 0x8255B634, {self});
  const uint32_t name = c.r3.u32;
  Call(c, b, sub_82497698, 0x8255B64C, {sp + 0xE0, 0x820777C4, name});
  const uint32_t path = c.r3.u32;
  Call(c, b, sub_82495108, 0x8255B658, {sp + 0xC0});
  Call(c, b, sub_82184F78, 0x8255B668, {sp + 0x70, c.r3.u32, path});
  Tidy(c, b, sub_821269C0, sp + 0xC0, 0x8255B678);
  Tidy(c, b, sub_821269C0, sp + 0xE0, 0x8255B688);
  Call(c, b, sub_8247B1B0, 0x8255B6A0, {Read(b, kFileSystem), sp + 0x70, sp + 0x90, 0});
  bool loaded = uint8_t(c.r3.u32) != 0;
  if (!loaded) {
    Tidy(c, b, sub_821269C0, sp + 0x70, 0x8255B6B8);
  } else {
    Call(c, b, sub_825936D8, 0x8255B6D8, {sp + 0x50});
    Call(c, b, sub_824B5F78, 0x8255B6E4, {sp + 0x90});
    const uint32_t data = c.r3.u32;
    Call(c, b, sub_824B6338, 0x8255B6F4, {sp + 0x90});
    Call(c, b, sub_82593A18, 0x8255B70C, {sp + 0x50, c.r3.u32, data, 0});
    Call(c, b, sub_8255B190, 0x8255B71C, {sp + 0x100, sp + 0x50});
    VCall(c, b, self, 0x14, 0x8255B738, {self, sp + 0x100});
    Call(c, b, sub_8255AB58, 0x8255B744, {sp + 0x100});
    Call(c, b, sub_82593A08, 0x8255B750, {sp + 0x50});
    Tidy(c, b, sub_821269C0, sp + 0x70, 0x8255B768);
  }
  Call(c, b, sub_824B63B8, 0x8255B6C4, {sp + 0x90});
  c.r3.u64 = loaded;
}
void SaveUserFile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x1A0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82593198, 0x8255B8D4, {sp + 0x50});
  Call(c, b, sub_825934C8, 0x8255B8E0, {sp + 0x50, 0x20});
  Call(c, b, sub_8255B290, 0x8255B8EC, {sp + 0x110, sp + 0x50});
  VCall(c, b, self, 0x14, 0x8255B904, {self, sp + 0x110});
  Call(c, b, sub_82495108, 0x8255B90C, {sp + 0x90});
  Call(c, b, sub_82185040, 0x8255B924, {sp + 0xF0, c.r3.u32, 0x82077800});
  Go(c, b, sub_82497150, 0x8255B928);
  Tidy(c, b, sub_821269C0, sp + 0xF0, 0x8255B938);
  Tidy(c, b, sub_821269C0, sp + 0x90, 0x8255B948);
  VCall(c, b, self, 4, 0x8255B95C, {self});
  const uint32_t name = c.r3.u32;
  Call(c, b, sub_82497698, 0x8255B96C, {sp + 0xD0, 0x8207780C, name});
  const uint32_t path = c.r3.u32;
  Call(c, b, sub_82495108, 0x8255B978, {sp + 0xB0});
  Call(c, b, sub_82184F78, 0x8255B988, {sp + 0x70, c.r3.u32, path});
  Tidy(c, b, sub_821269C0, sp + 0xB0, 0x8255B998);
  Tidy(c, b, sub_821269C0, sp + 0xD0, 0x8255B9A8);
  Call(c, b, sub_82478818, 0x8255B9C0,
       {Read(b, kFileSystem), sp + 0x70, Read(b, sp + 0x58), Read(b, sp + 0x5C)});
  const uint32_t result = c.r3.u32;
  Tidy(c, b, sub_821269C0, sp + 0x70, 0x8255B9D4);
  Call(c, b, sub_8255AB58, 0x8255B9DC, {sp + 0x110});
  Call(c, b, sub_825934B8, 0x8255B9E4, {sp + 0x50});
  c.r3.u64 = result;
}
void DeleteDefaultPlayerInfo(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x70);
  Tidy(c, b, sub_821269C0, self + 0xC, 0x8255BB34);
  Call(c, b, sub_82593BB0, 0x8255BB3C, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x8255BB4C, {self});
  c.r3.u64 = self;
}
void DeletePlayerInfo(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x60);
  At<DefaultPlayerInfo>(b, self).vtable = 0x82074074;
  if (flags & 1)
    Go(c, b, sub_825F8F50, 0x82593BEC);
  c.r3.u64 = self;
}
void DeleteProfileMgr(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x60);
  At<DefaultProfileMgr>(b, self).vtable = 0x8207F8D8;
  if (flags & 1)
    Go(c, b, sub_825F8F50, 0x8258A934);
  c.r3.u64 = self;
}
void GetUserProfileId(PPCContext& c, uint8_t* b) {
  c.r3.u64 = Read(b, c.r3.u32 + 4);
  IndirectTail(c, b, c.r3.u32, 0);
}
void FirstProfile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  auto& m = At<DefaultProfileMgr>(b, self);
  if (uint32_t(m.profiles.size) == 0) {
    c.r3.u64 = 0;
    return;
  }
  const uint32_t node = Read(b, uint32_t(m.profiles.head));
  CheckNode(c, b, m.profiles.proxy, node);
  Touch(c, b, self, Read(b, node + 0x28), 0x82588848);
}
void ProfileAt(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  const int32_t index = c.r4.s32;
  Frame frame(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  auto& m = At<DefaultProfileMgr>(b, self);
  uint32_t proxy = m.profiles.proxy;
  uint32_t node = Read(b, uint32_t(m.profiles.head));
  Write(b, sp + 0x50, proxy);
  Write(b, sp + 0x54, node);
  int32_t i = 0;
  while (i < index) {
    CheckOwner(c, b, proxy, m.profiles.proxy);
    if (node == uint32_t(m.profiles.head))
      break;
    Call(c, b, sub_82578E28, 0x825888E4, {sp + 0x50});
    ++i;
    node = Read(b, sp + 0x54);
    proxy = Read(b, sp + 0x50);
  }
  CheckOwner(c, b, proxy, m.profiles.proxy);
  if (node == uint32_t(m.profiles.head)) {
    c.r3.u64 = 0;
    return;
  }
  CheckNode(c, b, proxy, node);
  Touch(c, b, self, Read(b, node + 0x28), 0x82588950);
}
void ProfileByName(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, name = c.r4.u32;
  Frame frame(c, b, 0x70);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82589838, 0x825889AC, {sp + 0x50, self + 8, name});
  auto& m = At<DefaultProfileMgr>(b, self);
  const uint32_t proxy = Read(b, sp + 0x50);
  CheckOwner(c, b, proxy, m.profiles.proxy);
  const uint32_t node = Read(b, sp + 0x54);
  if (node == uint32_t(m.profiles.head)) {
    c.r3.u64 = 0;
    return;
  }
  CheckNode(c, b, proxy, node);
  Touch(c, b, self, Read(b, node + 0x28), 0x82588A0C);
}
void DeleteProfile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, name = c.r4.u32;
  Frame frame(c, b, 0x70);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82589838, 0x82588AF8, {sp + 0x50, self + 8, name});
  auto& m = At<DefaultProfileMgr>(b, self);
  CheckOwner(c, b, Read(b, sp + 0x50), m.profiles.proxy);
  if (Read(b, sp + 0x54) == uint32_t(m.profiles.head)) {
    c.r3.u64 = 0;
    return;
  }
  c.r3.u64 = self;
  c.r4.u64 = uint64_t(Read(b, sp + 0x50)) << 32 | Read(b, sp + 0x54);
  Go(c, b, sub_82588A48, 0x82588B38);
  c.r3.u64 = 1;
}
void ClearProfiles(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x60);
  Call(c, b, sub_8258A2B0, 0x82588CEC, {self + 8});
  auto& m = At<DefaultProfileMgr>(b, self);
  m.next_profile_id = 1;
  m.next_serial = 1;
}
void RenameProfile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, oldName = c.r4.u32, newName = c.r5.u32;
  const uint32_t map = self + 8;
  Frame frame(c, b, 0xE0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82589838, 0x82588D44, {sp + 0x58, map, oldName});
  auto& m = At<DefaultProfileMgr>(b, self);
  const uint32_t head = m.profiles.head;
  Write(b, sp + 0x50, map);
  uint32_t proxy = Read(b, sp + 0x58);
  CheckOwner(c, b, proxy, m.profiles.proxy);
  uint32_t node = Read(b, sp + 0x5C);
  if (node == head) {
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_825FA4A0, 0x82588DB0, {TextPointer(b, oldName), TextPointer(b, newName)});
  if (c.r3.s32 == 0) {
    Call(c, b, sub_82128DB0, 0x82588DC4, {sp + 0x80, newName});
    const uint32_t text = c.r3.u32;
    CheckNode(c, b, proxy, node);
    Call(c, b, sub_8254C008, 0x82588EAC, {Read(b, node + 0x28), text});
    c.r3.u64 = 1;
    return;
  }
  CheckNode(c, b, proxy, node);
  Call(c, b, sub_825898D8, 0x82588E2C, {sp + 0x80, newName, node + 0x28});
  Call(c, b, sub_8258A188, 0x82588E3C, {sp + 0x70, map, c.r3.u32});
  const uint32_t pair = c.r3.u32;
  const uint32_t inserted = Read(b, pair + 8);
  proxy = Read(b, pair);
  node = Read(b, pair + 4);
  Write(b, sp + 0x68, inserted);
  Call(c, b, sub_825886E8, 0x82588E54, {sp + 0x80});
  if (!b[sp + 0x68]) {
    c.r3.u64 = 0;
    return;
  }
  c.r3.u64 = sp + 0x58;
  c.r4.u64 = map;
  std::memcpy(&c.r5.u64, b + sp + 0x58, 8);
  c.r5.u64 = std::byteswap(c.r5.u64);
  Go(c, b, sub_82589AB0, 0x82588E70);
  CheckNode(c, b, proxy, node);
  const uint32_t player = Read(b, node + 0x28);
  Call(c, b, sub_82128DB0, 0x82588EA0, {sp + 0x80, newName});
  Call(c, b, sub_8254C008, 0x82588EAC, {player, c.r3.u32});
  c.r3.u64 = 1;
}
void AddProfile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, name = c.r4.u32;
  Frame frame(c, b, 0xE0);
  const uint32_t sp = c.r1.u32;
  Go(c, b, sub_8258A8F0, 0x82588F14);
  uint32_t player = c.r3.u32;
  if (player)
    AtomicIncrement(b, player + 4);
  Write(b, sp + 0x50, player);
  Call(c, b, sub_825898D8, 0x82588F5C, {sp + 0x80, name, sp + 0x50});
  Call(c, b, sub_8258A188, 0x82588F6C, {sp + 0x68, self + 8, c.r3.u32});
  const uint32_t pair = c.r3.u32;
  const uint32_t inserted = Read(b, pair + 8);
  const uint32_t proxy = Read(b, pair), node = Read(b, pair + 4);
  Write(b, sp + 0x60, inserted);
  Call(c, b, sub_825886E8, 0x82588F84, {sp + 0x80});
  if (player)
    Call(c, b, sub_82199CE8, 0x82588F94, {player});
  if (!b[sp + 0x60]) {
    c.r3.u64 = 0;
    return;
  }
  CheckNode(c, b, proxy, node);
  player = Read(b, node + 0x28);
  Call(c, b, sub_82128DB0, 0x82588FD8, {sp + 0x80, name});
  Call(c, b, sub_8254C008, 0x82588FE4, {player, c.r3.u32});
  auto& m = At<DefaultProfileMgr>(b, self);
  const uint32_t id = m.next_profile_id;
  m.next_profile_id = id + 1;
  At<DefaultPlayerInfo>(b, player).profile_id = id;
  Write(b, sp + 0x50, id);
  const uint32_t serial = m.next_serial;
  m.next_serial = serial + 1;
  At<DefaultPlayerInfo>(b, player).serial = serial;
  Write(b, sp + 0x50, serial);
  while (uint32_t(m.profiles.size) > 0xC8)
    Call(c, b, sub_82588B50, 0x82589020, {self});
  c.r3.u64 = player;
}
void SyncProfiles(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, sync = c.r4.u32;
  const uint32_t reader = Read(b, sync + 4), writer = Read(b, sync + 8);
  Frame frame(c, b, 0xD0);
  const uint32_t sp = c.r1.u32;
  Go(c, b, sub_8258A8D8, 0x825890BC);
  Write(b, sp + 0x50, c.r3.u32);
  Call(c, b, sub_82559C80, 0x825890CC, {sync, sp + 0x50});
  Write(b, sync + 0xC, Read(b, sp + 0x50));
  Call(c, b, sub_8258A8D8, 0x825890DC, {self});
  if (Read(b, sp + 0x50) != c.r3.u32)
    return;
  auto& m = At<DefaultProfileMgr>(b, self);
  uint32_t maxId = 0, maxSerial = 0;
  if (!reader) {
    Call(c, b, sub_82593348, 0x825891EC, {writer, uint32_t(m.profiles.size) & 0xFFFF});
    Write(b, sp + 0x58, self + 8);
    uint32_t proxy = m.profiles.proxy;
    uint32_t node = Read(b, uint32_t(m.profiles.head));
    Write(b, sp + 0x58, proxy);
    Write(b, sp + 0x5C, node);
    for (;;) {
      CheckOwner(c, b, proxy, m.profiles.proxy);
      if (node == uint32_t(m.profiles.head))
        return;
      CheckNode(c, b, proxy, node);
      const uint32_t player = Read(b, node + 0x28);
      VCall(c, b, player, 0x10, 0x82589260, {player, sync});
      Call(c, b, sub_82578E28, 0x82589268, {sp + 0x58});
      node = Read(b, sp + 0x5C);
      proxy = Read(b, sp + 0x58);
    }
  }
  Call(c, b, sub_8258A2B0, 0x82589104, {self + 8});
  Call(c, b, sub_82593910, 0x8258910C, {reader});
  for (uint32_t remaining = c.r3.u32 & 0xFFFF; remaining; --remaining) {
    Call(c, b, sub_8258A8F0, 0x82589120, {self});
    const uint32_t player = c.r3.u32;
    VCall(c, b, player, 0x10, 0x82589138, {player, sync});
    const uint32_t serial = Read(b, player + 0x28);
    Write(b, sp + 0x58, serial);
    if (serial > maxId)
      maxId = serial;
    VCall(c, b, player, 4, 0x82589160, {player});
    if (c.r3.u32 > maxSerial) {
      VCall(c, b, player, 4, 0x8258917C, {player});
      maxSerial = c.r3.u32;
    }
    c.r3.u64 = sp + 0x60;
    c.r4.u64 = player;
    IndirectCall(c, b, player, 8, 0x82589198);
    Call(c, b, sub_8258A628, 0x825891A4, {self + 8, c.r3.u32});
    c.r4.u64 = player;
    Go(c, b, sub_821B0F00, 0x825891AC);
    Tidy(c, b, sub_821269C0, sp + 0x60, 0x825891BC);
  }
  m.next_profile_id = maxSerial + 1;
  m.next_serial = maxId + 1;
}
void LoadProfiles(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Write(b, c.r1.u32 + 4, 0);
  Frame frame(c, b, 0x170);
  const uint32_t sp = c.r1.u32;
  Write(b, sp + 0x184, self);
  Call(c, b, sub_824B6990, 0x825892D8, {sp + 0x70});
  Call(c, b, sub_82495108, 0x825892E0, {sp + 0xC0});
  Call(c, b, sub_82185040, 0x825892F4, {sp + 0xA0, c.r3.u32, 0x8207F2B8});
  Tidy(c, b, sub_821269C0, sp + 0xC0, 0x82589304);
  Call(c, b, sub_8247B1B0, 0x8258931C, {Read(b, kFileSystem), sp + 0xA0, sp + 0x70, 0});
  if (!uint8_t(c.r3.u32)) {
    Tidy(c, b, sub_821269C0, sp + 0xA0, 0x82589334);
  } else {
    Call(c, b, sub_825936D8, 0x82589344, {sp + 0x50});
    Call(c, b, sub_824B5F78, 0x82589350, {sp + 0x70});
    const uint32_t data = c.r3.u32;
    Call(c, b, sub_824B6338, 0x82589360, {sp + 0x70});
    Call(c, b, sub_82593A18, 0x82589378, {sp + 0x50, c.r3.u32, data, 0});
    Call(c, b, sub_8255B190, 0x82589388, {sp + 0xE0, sp + 0x50});
    Call(c, b, sub_82589098, 0x82589398, {self, sp + 0xE0});
    Call(c, b, sub_8255AB58, 0x825893A4, {sp + 0xE0});
    Call(c, b, sub_82593A08, 0x825893B0, {sp + 0x50});
    Tidy(c, b, sub_821269C0, sp + 0xA0, 0x825893C8);
  }
  Call(c, b, sub_824B63B8, 0x825893D0, {sp + 0x70});
}
void SaveProfiles(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x180);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82593198, 0x82589514, {sp + 0x50});
  Call(c, b, sub_825934C8, 0x82589520, {sp + 0x50, 0x20});
  Call(c, b, sub_8255B290, 0x8258952C, {sp + 0xF0, sp + 0x50});
  Call(c, b, sub_82589098, 0x82589538, {self, sp + 0xF0});
  Call(c, b, sub_82495108, 0x82589540, {sp + 0xD0});
  Call(c, b, sub_82185040, 0x82589558, {sp + 0x90, c.r3.u32, 0x8207F2CC});
  Go(c, b, sub_82497150, 0x8258955C);
  Tidy(c, b, sub_821269C0, sp + 0x90, 0x8258956C);
  Tidy(c, b, sub_821269C0, sp + 0xD0, 0x8258957C);
  Call(c, b, sub_82495108, 0x82589584, {sp + 0xB0});
  Call(c, b, sub_82185040, 0x82589594, {sp + 0x70, c.r3.u32, 0x8207F2D8});
  Tidy(c, b, sub_821269C0, sp + 0xB0, 0x825895A4);
  Call(c, b, sub_82478818, 0x825895BC,
       {Read(b, kFileSystem), sp + 0x70, Read(b, sp + 0x58), Read(b, sp + 0x5C)});
  Tidy(c, b, sub_821269C0, sp + 0x70, 0x825895CC);
  Call(c, b, sub_8255AB58, 0x825895D4, {sp + 0xF0});
  Call(c, b, sub_825934B8, 0x825895DC, {sp + 0x50});
}
void DestructProfileMgr(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  Write(b, c.r1.u32 + 0x84, self);
  At<DefaultProfileMgr>(b, self).vtable = 0x8207F894;
  Call(c, b, sub_8258A7D8, 0x82589724, {self + 8});
  Call(c, b, sub_8258A8C0, 0x8258972C, {self});
}
void ConstructProfileMgr(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  Write(b, sp + 0x94, self);
  Go(c, b, sub_8258A8A8, 0x82589794);
  auto& m = At<DefaultProfileMgr>(b, self);
  b[sp + 0x50] = 0;
  m.vtable = 0x8207F894;
  Write(b, sp + 0x54, self + 8);
  Call(c, b, sub_825553C8, 0x825897C4, {self + 8, sp + 0x50, sp + 0x51});
  Call(c, b, sub_8258A2B0, 0x825897CC, {self + 8});
  m.next_profile_id = 1;
  m.next_serial = 1;
  c.r3.u64 = self;
}
void DeleteProfileMgrDerived(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x70);
  Go(c, b, sub_825896F0, 0x8258A878);
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x8258A888, {self});
  c.r3.u64 = self;
}
#endif
} // namespace
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b006, P, profiles_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly,  \
                               O, R)
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b006, P, profiles_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,        \
                               noOutputs, NoRanges)
#endif
LEAF(821D8EE0, true, Field2C, r3Out, NoRanges, Field2C)
LEAF(8258A850, true, Field24, r3Out, NoRanges, Field24)
LEAF(8254B120, true, ResetField158, noOutputs, Field158Ranges, Field158)
LEAF(82593B90, true, ConstructPlayerInfo, noOutputs, Self30Ranges, PlayerInfo)
LEAF(8258A8A8, true, ConstructProfileMgrBase, noOutputs, Self8Ranges, ProfileBase)
LEAF(8258A8C0, true, DestructProfileMgrBase, noOutputs, Self4Ranges, ProfileBase)
SNAP(821D8E90, true, CopyName)
SNAP(821D8F00, false, DeleteLawnPlayerInfo)
SNAP(821D8F60, true, SyncPlayerData)
SNAP(821D9030, true, SyncSummary)
SNAP(821D91B8, false, DeleteAllUserFiles)
SNAP(821D9268, true, ResetPlayer)
SNAP(821D9498, true, CollectAwards)
SNAP(8255B418, false, SyncIdentity)
SNAP(8255B470, true, ConstructDefaultPlayerInfo)
SNAP(8255B4C8, false, DeleteUserFile)
SNAP(8255B5F8, false, LoadUserFile)
SNAP(8255B8B8, false, SaveUserFile)
SNAP(8255BB08, false, DeleteDefaultPlayerInfo)
SNAP(825887D8, false, FirstProfile)
SNAP(82588880, false, ProfileAt)
SNAP(82588980, false, ProfileByName)
SNAP(82588AD0, false, DeleteProfile)
SNAP(82588CD0, false, ClearProfiles)
SNAP(82588D18, false, RenameProfile)
SNAP(82588EF8, false, AddProfile)
SNAP(82589098, false, SyncProfiles)
SNAP(825892B0, false, LoadProfiles)
SNAP(825894F0, false, SaveProfiles)
SNAP(825896F0, false, DestructProfileMgr)
SNAP(82589778, true, ConstructProfileMgr)
SNAP(8258A858, false, DeleteProfileMgrDerived)
SNAP(8258A8D8, false, GetUserProfileId)
SNAP(8258A908, false, DeleteProfileMgr)
SNAP(82593BC0, false, DeletePlayerInfo)
#undef LEAF
#undef SNAP
