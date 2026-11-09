// B020. Xbox ResourceManager translations, T18 evidence manifest.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/DataObjects.h"
#include "xbox/ResourceManager.h"
#include "xbox/Parsers.h"
#include "xbox/SexyApp.h"
#include <array>
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#include "native/guest_call.h"
PVZ_NATIVE_BATCH(b020)

REX_EXTERN(sub_82125658);
REX_EXTERN(sub_82125760);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_821263C8);
REX_EXTERN(sub_821264E0);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82126B38);
REX_EXTERN(sub_82128DB0);
REX_EXTERN(sub_821711C0);
REX_EXTERN(sub_82171298);
REX_EXTERN(sub_82182F80);
REX_EXTERN(sub_82183170);
REX_EXTERN(sub_82184308);
REX_EXTERN(sub_82184F78);
REX_EXTERN(sub_82185040);
REX_EXTERN(sub_821BC2B8);
REX_EXTERN(sub_821BC508);
REX_EXTERN(sub_821BC690);
REX_EXTERN(sub_8227A4D8);
REX_EXTERN(sub_8227A6D8);
REX_EXTERN(sub_8227D6D0);
REX_EXTERN(sub_8227D880);
REX_EXTERN(sub_822C5B28);
REX_EXTERN(sub_822C7520);
REX_EXTERN(sub_822CB310);
REX_EXTERN(sub_82477828);
REX_EXTERN(sub_82493FE8);
REX_EXTERN(sub_824943B0);
REX_EXTERN(sub_82496130);
REX_EXTERN(sub_82497250);
REX_EXTERN(sub_82497408);
REX_EXTERN(sub_82497698);
REX_EXTERN(sub_82499550);
REX_EXTERN(sub_824AD3B0);
REX_EXTERN(sub_824AD860);
REX_EXTERN(sub_824BAF58);
REX_EXTERN(sub_824BAFA0);
REX_EXTERN(sub_824BB060);
REX_EXTERN(sub_824BB1A8);
REX_EXTERN(sub_824BB1B0);
REX_EXTERN(sub_824BB240);
REX_EXTERN(sub_824BB248);
REX_EXTERN(sub_824BB250);
REX_EXTERN(sub_824BB340);
REX_EXTERN(sub_824BB378);
REX_EXTERN(sub_824BD558);
REX_EXTERN(sub_824BD568);
REX_EXTERN(sub_824BD578);
REX_EXTERN(sub_824BD588);
REX_EXTERN(sub_824BD598);
REX_EXTERN(sub_824BD7C8);
REX_EXTERN(sub_824BDAF8);
REX_EXTERN(sub_824BDE48);
REX_EXTERN(sub_824BE1B0);
REX_EXTERN(sub_824BE4E8);
REX_EXTERN(sub_824BEBE0);
REX_EXTERN(sub_824BEE48);
REX_EXTERN(sub_824BF168);
REX_EXTERN(sub_824BF438);
REX_EXTERN(sub_824BF628);
REX_EXTERN(sub_824BFB70);
REX_EXTERN(sub_824BFD18);
REX_EXTERN(sub_824BFE90);
REX_EXTERN(sub_824C0000);
REX_EXTERN(sub_824C00C8);
REX_EXTERN(sub_824C01B8);
REX_EXTERN(sub_824C0248);
REX_EXTERN(sub_824C04E8);
REX_EXTERN(sub_824C0580);
REX_EXTERN(sub_824C0C50);
REX_EXTERN(sub_824C1018);
REX_EXTERN(sub_824C2368);
REX_EXTERN(sub_824C2B08);
REX_EXTERN(sub_824C30D8);
REX_EXTERN(sub_824C3340);
REX_EXTERN(sub_824C3628);
REX_EXTERN(sub_824C3B00);
REX_EXTERN(sub_824C3DC0);
REX_EXTERN(sub_824C4500);
REX_EXTERN(sub_824C4750);
REX_EXTERN(sub_824C4888);
REX_EXTERN(sub_824C4908);
REX_EXTERN(sub_824C4988);
REX_EXTERN(sub_824C4A08);
REX_EXTERN(sub_824C62F8);
REX_EXTERN(sub_824C6380);
REX_EXTERN(sub_824C63F0);
REX_EXTERN(sub_824C6460);
REX_EXTERN(sub_824C66D0);
REX_EXTERN(sub_824C6BE0);
REX_EXTERN(sub_824C6D40);
REX_EXTERN(sub_824C7100);
REX_EXTERN(sub_824C7158);
REX_EXTERN(sub_824DD5A0);
REX_EXTERN(sub_824ED2D8);
REX_EXTERN(sub_82563410);
REX_EXTERN(sub_82563980);
REX_EXTERN(sub_82578FB0);
REX_EXTERN(sub_8257BA58);
REX_EXTERN(sub_82582BE8);
REX_EXTERN(sub_82582C00);
REX_EXTERN(sub_82582DA8);
REX_EXTERN(sub_82582E48);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9B60);
REX_EXTERN(sub_825FA1D0);
REX_EXTERN(sub_825FA4F8);
REX_EXTERN(sub_825FB658);
REX_EXTERN(sub_825FBB50);
REX_EXTERN(sub_825FD2B0);
REX_EXTERN(sub_825FF870);
REX_EXTERN(sub_82601C98);
REX_EXTERN(sub_82601FF0);
REX_EXTERN(sub_821B10E8);
REX_EXTERN(sub_82203E50);
REX_EXTERN(sub_824BB188);
#endif
namespace {
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const std::array r3out{pvz::native::RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
void True(PPCContext& c, uint8_t*) {
  c.r3.u64 = 1;
}
void Nothing(PPCContext&, uint8_t*) {}
#ifndef PVZ_BATCH_SYNTHETIC_TEST
using pvz::native::Call;
using pvz::native::Frame;
template <uint32_t Slot> void Dispatch(PPCContext& c, uint8_t* b) {
  pvz::native::Virtual(c, b, c.r3.u32, Slot, c.lr);
}
using namespace pvz::xbox;
template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}
auto& M(uint8_t* b, uint32_t p) {
  return At<ResourceManager>(b, p);
}
uint32_t CStr(uint8_t* b, uint32_t p, uint32_t inlineCount = 16) {
  return uint32_t(At<DataString>(b, p).capacity) < inlineCount ? p + 4 : pvz::guest::Read(b, p + 4);
}
void V(PPCContext& c, uint8_t* b, uint32_t self, uint32_t slot, uint32_t lr,
       std::initializer_list<uint32_t> args) {
  pvz::native::Args(c, args);
  pvz::native::Virtual(c, b, self, slot, lr);
}
void Release(PPCContext& c, uint8_t* b, uint32_t p, uint32_t lr, bool wide = false) {
  if (wide)
    Call(c, b, sub_82125760, lr, {p, 1, 0});
  else
    Call(c, b, sub_821269C0, lr, {p, 1, 0});
}
bool End(PPCContext& c, uint8_t* b, uint32_t map, uint32_t it) {
  const auto& m = At<ResourceMap>(b, map);
  const auto& i = At<ResourceIterator>(b, it);
  if (!i.proxy || uint32_t(i.proxy) != uint32_t(m.proxy))
    ppc_trap(c, b, 22);
  return uint32_t(i.node) == uint32_t(m.head);
}
uint32_t Dereference(PPCContext& c, uint8_t* b, uint32_t it) {
  const auto& i = At<ResourceIterator>(b, it);
  if (!i.proxy)
    ppc_trap(c, b, 22);
  const uint32_t map = pvz::guest::Read(b, i.proxy);
  if (uint32_t(i.node) == uint32_t(At<ResourceMap>(b, map).head))
    ppc_trap(c, b, 22);
  return i.node;
}
void Begin(uint8_t* b, uint32_t map, uint32_t it) {
  const auto& m = At<ResourceMap>(b, map);
  At<ResourceIterator>(b, it).proxy = m.proxy;
  At<ResourceIterator>(b, it).node = pvz::guest::Read(b, m.head);
}
void Native_824BD598(PPCContext& c, uint8_t* b) {
  const uint32_t map = c.r4.u32, group = c.r5.u32;
  Frame f(c, b, 0x80);
  const uint32_t it = c.r1.u32 + 0x50;
  Begin(b, map, it);
  while (!End(c, b, map, it)) {
    bool matches = true;
    if (uint32_t(At<DataString>(b, group).length)) {
      const uint32_t resource = At<ResourceMapNode>(b, Dereference(c, b, it)).resource;
      Call(c, b, sub_821B10E8, 0x824BD644,
           {resource + 0x24, 0, uint32_t(At<ResourceObject>(b, resource).group.length), CStr(b, group),
            uint32_t(At<DataString>(b, group).length)});
      matches = c.r3.s32 == 0;
    }
    if (matches) {
      const uint32_t resource = At<ResourceMapNode>(b, Dereference(c, b, it)).resource;
      V(c, b, resource, 4, 0x824BD680, {resource});
    }
    Call(c, b, sub_82203E50, 0x824BD688, {it});
  }
}
void Native_824BD7C8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x80);
  auto& m = M(b, self);
  if (!m.failed && m.current_list) {
    for (;;) {
      const auto& list = At<ResourceList>(b, m.current_list);
      if (!m.current.proxy || uint32_t(m.current.proxy) != uint32_t(list.proxy))
        ppc_trap(c, b, 22);
      if (uint32_t(m.current.node) == uint32_t(list.head))
        break;
      const uint32_t proxy = m.current.proxy, node = m.current.node;
      std::memcpy(b + c.r1.u32 + 0x50, b + self + 0x128, 8);
      if (!proxy)
        ppc_trap(c, b, 22);
      if (node == uint32_t(At<ResourceList>(b, pvz::guest::Read(b, proxy)).head))
        ppc_trap(c, b, 22);
      m.current.node = At<ResourceListNode>(b, node).next;
      if (!proxy)
        ppc_trap(c, b, 22);
      if (node == uint32_t(At<ResourceList>(b, pvz::guest::Read(b, proxy)).head))
        ppc_trap(c, b, 22);
      const uint32_t resource = At<ResourceListNode>(b, node).resource;
      auto& r = At<ResourceObject>(b, resource);
      if (r.from_program)
        continue;
      uint32_t slot = 0;
      if (uint32_t(r.kind) == 0) {
        Call(c, b, sub_824BB188, 0x824BD8F4, {resource + 0x80});
        if (c.r3.u32)
          continue;
        slot = 0x20;
      } else if (uint32_t(r.kind) == 1) {
        if (uint32_t(r.payload) != UINT32_MAX)
          continue;
        slot = 0x28;
      } else if (uint32_t(r.kind) == 2) {
        if (r.payload)
          continue;
        slot = 0x24;
      } else
        continue;
      V(c, b, self, slot, 0x824BD914, {self, resource});
      return;
    }
  }
  c.r3.u64 = 0;
}
void Native_824BEBE0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, message = c.r4.u32;
  Frame f(c, b, 0x160);
  const uint32_t sp = c.r1.u32;
  auto& m = M(b, self);
  if (m.failed) {
    c.r3.u64 = 0;
    return;
  }
  m.failed = 1;
  if (!m.parser) {
    Call(c, b, sub_82126B38, 0x824BEC28, {self + 0x88, message, 0, UINT32_MAX});
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_824BB248, 0x824BEC34, {uint32_t(m.parser)});
  const int32_t line = c.r3.s32;
  Call(c, b, sub_825FB658, 0x824BEC50, {sp + 0x50, 0x82066AB8, uint32_t(line)});
  Call(c, b, sub_82126B38, 0x824BEC6C, {self + 0x88, message, 0, UINT32_MAX});
  if (line > 0) {
    Call(c, b, sub_821264E0, 0x824BEC80, {sp + 0xA0, 0x82066ABC});
    Call(c, b, sub_82185040, 0x824BEC90, {sp + 0xE0, c.r3.u32, sp + 0x50});
    Call(c, b, sub_82171298, 0x824BECA4, {self + 0x88, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0xE0, 0x824BECB4);
    Release(c, b, sp + 0xA0, 0x824BECC4);
  }
  Call(c, b, sub_824BB378, 0x824BECD0, {sp + 0x60, uint32_t(m.parser)});
  const bool hasFile = uint32_t(At<DataString>(b, c.r3.u32).length) != 0;
  Release(c, b, sp + 0x60, 0x824BECF0);
  if (hasFile) {
    Call(c, b, sub_824BB378, 0x824BED04, {sp + 0x100, uint32_t(m.parser)});
    Call(c, b, sub_821711C0, 0x824BED14, {sp + 0xC0, 0x82066ACC, c.r3.u32});
    Call(c, b, sub_82185040, 0x824BED24, {sp + 0x80, c.r3.u32, 0x82066AC8});
    Call(c, b, sub_82171298, 0x824BED38, {self + 0x88, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x80, 0x824BED48);
    Release(c, b, sp + 0xC0, 0x824BED58);
    Release(c, b, sp + 0x100, 0x824BED68);
  }
  c.r3.u64 = 0;
}
template <uint32_t Kind> void GetResource(PPCContext& c, uint8_t* b) {
  const uint32_t result = c.r3.u32;
  const uint32_t self = Kind == 0 ? c.r4.u32 : c.r3.u32;
  const uint32_t name = Kind == 0 ? c.r5.u32 : c.r4.u32;
  Frame f(c, b, Kind == 0 ? 0x100 : 0xF0);
  const uint32_t sp = c.r1.u32, map = self + 0x24 + Kind * 0x20;
  if constexpr (Kind == 0)
    pvz::guest::Write(b, sp + 0x50, uint32_t(0));
  constexpr uint32_t findLR = Kind == 0 ? 0x824BFBA4 : Kind == 1 ? 0x824BFD44 : 0x824BFEBC;
  // The image overload inherits its original r5 argument; the other two take it from r4.
  Call(c, b, sub_82578FB0, findLR, {sp + 0x58, map, name});
  pvz::guest::Write(b, sp + 0x50, map);
  if (!End(c, b, map, sp + 0x58)) {
    const uint32_t resource = At<ResourceMapNode>(b, Dereference(c, b, sp + 0x58)).resource;
    auto& r = At<ResourceObject>(b, resource);
    if constexpr (Kind == 0) {
      Call(c, b, sub_824BB1B0, 0x824BFC00, {resource + 0x80});
      if (c.r3.u32) {
        Call(c, b, sub_824BAF58, 0x824BFC14, {result, resource + 0x80});
        c.r3.u64 = result;
        return;
      }
      if (M(b, self).allow_missing && r.from_program) {
        Call(c, b, sub_824BAFA0, 0x824BFC4C, {result, 0});
        c.r3.u64 = result;
        return;
      }
    } else {
      const uint32_t payload = r.payload;
      if (payload != (Kind == 1 ? UINT32_MAX : 0) || (M(b, self).allow_missing && r.from_program)) {
        c.r3.u64 = payload;
        return;
      }
    }
  }
  constexpr uint32_t formatLR = Kind == 0 ? 0x824BFC78 : Kind == 1 ? 0x824BFDF0 : 0x824BFF68;
  Call(c, b, sub_82497698, formatLR, {sp + 0x60, 0x82067234 + Kind * 0x20, CStr(b, name)});
  Call(c, b, sub_824BEBE0, formatLR + 0xC, {self, c.r3.u32});
  Release(c, b, sp + 0x60, formatLR + 0x1C);
  Call(c, b, sub_824BDAF8, formatLR + 0x28, {sp + 0x80, self});
  Call(c, b, sub_824C4750, formatLR + 0x34, {sp + 0xA0, c.r3.u32});
  Call(c, b, sub_825FF870, formatLR + 0x44, {sp + 0xA0, 0x820F0AD0});
}
void Native_824C0000(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, group = c.r4.u32;
  Frame f(c, b, 0x80);
  Call(c, b, sub_821263C8, 0x824C0030, {self + 0x88, 0x82066AC7, 0});
  M(b, self).failed = 0;
  V(c, b, self, 0x44, 0x824C0050, {self, group});
  do {
    V(c, b, self, 0x3C, 0x824C0064, {self});
  } while (c.r3.u8);
  for (;;) {
    Call(c, b, sub_82582C00, 0x824C0080, {uint32_t(M(b, self).mutex)});
    if (c.r3.s32 == 0)
      break;
    Call(c, b, sub_822CB310, 0x824C0078, {1});
  }
  if (M(b, self).failed) {
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_8227D6D0, 0x824C00A4, {c.r1.u32 + 0x50, self + 4, group});
  c.r3.u64 = 1;
}
void Native_824C00C8(PPCContext& c, uint8_t* b) {
  const uint32_t map = c.r4.u32;
  Frame f(c, b, 0x80);
  const uint32_t it = c.r1.u32 + 0x50;
  Begin(b, map, it);
  while (!End(c, b, map, it)) {
    uint32_t resource = At<ResourceMapNode>(b, Dereference(c, b, it)).resource;
    V(c, b, resource, 4, 0x824C0144, {resource});
    resource = At<ResourceMapNode>(b, Dereference(c, b, it)).resource;
    if (resource)
      V(c, b, resource, 0, 0x824C0184, {resource, 1});
    Call(c, b, sub_82203E50, 0x824C018C, {it});
  }
  Call(c, b, sub_8257BA58, 0x824C01B0, {map});
}
void Native_824C04E8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, group = c.r4.u32;
  Frame f(c, b, 0x70);
  for (uint32_t i = 0; i < 3; ++i)
    V(c, b, self, 0x1C, 0x824C051C + i * 0x1C, {self, self + 0x24 + i * 0x20, group});
  Call(c, b, sub_824C63F0, 0x824C0560, {self + 4, group});
}
void Native_824C30D8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x90);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0xA4, self);
  M(b, self).vtable = 0x82068B0C;
  for (uint32_t i = 0; i < 3; ++i)
    Call(c, b, sub_824C00C8, 0x824C3108 + i * 0x10, {self, self + 0x24 + i * 0x20});
  Call(c, b, sub_82582BE8, 0x824C3130, {uint32_t(M(b, self).mutex)});
  Call(c, b, sub_824C6D40, 0x824C3138, {self + 0x104});
  constexpr uint32_t strings[]{0xE4, 0xC8, 0xAC, 0x88};
  for (uint32_t i = 0; i < 4; ++i)
    Release(c, b, self + strings[i], 0x824C3148 + i * 0x10);
  constexpr uint32_t maps[]{0x64, 0x44, 0x24};
  for (uint32_t i = 0; i < 3; ++i) {
    pvz::guest::Write(b, sp + 0x50, self + maps[i]);
    Call(c, b, sub_824C66D0, 0x824C3184 + i * 0xC, {self + maps[i]});
  }
  Call(c, b, sub_824C6380, 0x824C31A4, {self + 4});
}
void Native_824C3340(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, app = c.r4.u32;
  Frame f(c, b, 0x90);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0xA4, self);
  b[sp + 0x50] = 0;
  auto& m = M(b, self);
  m.vtable = 0x82068B0C;
  Call(c, b, sub_824C4888, 0x824C3384, {self + 4, sp + 0x50, sp + 0x51});
  for (uint32_t i = 0; i < 3; ++i)
    Call(c, b, sub_824C4908, 0x824C3394 + i * 0x10, {self + 0x24 + i * 0x20, sp + 0x52 + i, sp + 0x51 + i});
  constexpr uint32_t strings[]{0x88, 0xAC, 0xC8, 0xE4};
  for (uint32_t i = 0; i < 4; ++i)
    Call(c, b, sub_821269C0, 0x824C33C4 + i * 0x10, {self + strings[i], 0, 0});
  b[sp + 0x50] = 0;
  Call(c, b, sub_824C4988, 0x824C340C, {self + 0x104, sp + 0x50, sp + 0x54});
  m.current.proxy = 0;
  m.current.node = 0;
  m.app = app;
  m.failed = 0;
  m.parser = 0;
  m.allow_missing = 0;
  m.flag_101 = 0;
  m.current_list = 0;
  pvz::guest::Write(b, sp + 0x58, self + 0x128);
  Call(c, b, sub_825DDB78, 0x824C343C, {0x50});
  pvz::guest::Write(b, sp + 0x58, c.r3.u32);
  if (c.r3.u32)
    Call(c, b, sub_82582E48, 0x824C344C, {});
  m.mutex = c.r3.u32;
  Call(c, b, sub_82582DA8, 0x824C3460, {c.r3.u32, self});
  c.r3.u64 = self;
}
void Native_824C3DC0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, group = c.r4.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_821263C8, 0x824C3DF0, {self + 0x88, 0x82066AC6, 0});
  auto& m = M(b, self);
  m.failed = 0;
  Call(c, b, sub_82126B38, 0x824C3E0C, {self + 0xAC, group, 0, UINT32_MAX});
  Call(c, b, sub_824C7158, 0x824C3E18, {self + 0x104, group});
  const uint32_t list = c.r3.u32;
  m.current_list = list;
  const uint32_t proxy = At<ResourceList>(b, list).proxy;
  const uint32_t node = pvz::guest::Read(b, At<ResourceList>(b, list).head);
  pvz::guest::Write(b, c.r1.u32 + 0x50, proxy);
  pvz::guest::Write(b, c.r1.u32 + 0x54, node);
  m.current.proxy = proxy;
  m.current.node = node;
}
uint32_t Find(PPCContext& c, uint8_t* b, uint32_t map, uint32_t name, uint32_t sp, uint32_t temp,
              uint32_t iterator, uint32_t copy, uint32_t bookmark, uint32_t createLR, uint32_t findLR,
              uint32_t releaseLR) {
  Call(c, b, sub_82125658, createLR, {sp + temp, name});
  Call(c, b, sub_821BC690, findLR, {sp + iterator, map, sp + temp});
  if (copy != UINT32_MAX)
    std::memcpy(b + sp + copy, b + c.r3.u32, 8);
  const uint32_t it = copy == UINT32_MAX ? c.r3.u32 : sp + copy;
  const ResourceIterator saved = At<ResourceIterator>(b, it);
  Release(c, b, sp + temp, releaseLR, true);
  if (bookmark != UINT32_MAX)
    pvz::guest::Write(b, sp + bookmark, map);
  // The temporary's destruction cannot modify the map or its iterator proxy.
  if (!saved.proxy || uint32_t(saved.proxy) != uint32_t(At<ResourceMap>(b, map).proxy))
    ppc_trap(c, b, 22);
  if (uint32_t(saved.node) == uint32_t(At<ResourceMap>(b, map).head))
    return 0;
  return saved.node;
}
uint32_t ValueNode(PPCContext& c, uint8_t* b, uint32_t map, uint32_t node) {
  const uint32_t proxy = At<ResourceMap>(b, map).proxy;
  if (!proxy)
    ppc_trap(c, b, 22);
  const uint32_t owner = pvz::guest::Read(b, proxy);
  if (node == uint32_t(At<ResourceMap>(b, owner).head))
    ppc_trap(c, b, 22);
  return node + 0x28;
}
uint64_t ErrorText(PPCContext& c, uint8_t* b, uint32_t self, uint32_t temp, uint32_t text, uint32_t createLR,
                   uint32_t errorLR, uint32_t releaseLR) {
  Call(c, b, sub_821264E0, createLR, {temp, text});
  Call(c, b, sub_824BEBE0, errorLR, {self, temp});
  const uint64_t result = c.r3.u64;
  Release(c, b, temp, releaseLR);
  return result;
}
void Native_824BE1B0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32, map = element + 0x74;
  Frame f(c, b, 0x180);
  const uint32_t sp = c.r1.u32;
  uint32_t node = Find(c, b, map, 0x82066DF4, sp, 0x90, 0x60, 0x50, 0x58, 0x824BE1DC, 0x824BE1F0, 0x824BE208);
  if (node) {
    Call(c, b, sub_82496130, 0x824BE26C, {sp + 0xD0, ValueNode(c, b, map, node)});
    Call(c, b, sub_82497408, 0x824BE278, {sp + 0xB0, c.r3.u32});
    Call(c, b, sub_82499550, 0x824BE288, {sp + 0x110, c.r3.u32, '/'});
    Call(c, b, sub_82126B38, 0x824BE29C, {self + 0xC8, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x110, 0x824BE2AC);
    Release(c, b, sp + 0xB0, 0x824BE2BC);
    Release(c, b, sp + 0xD0, 0x824BE2CC);
  }
  node = Find(c, b, map, 0x82066E00, sp, 0x70, 0x60, 0x50, 0x58, 0x824BE2D8, 0x824BE2E8, 0x824BE300);
  if (node) {
    Call(c, b, sub_82496130, 0x824BE35C, {sp + 0x130, ValueNode(c, b, map, node)});
    Call(c, b, sub_82497408, 0x824BE368, {sp + 0xF0, c.r3.u32});
    Call(c, b, sub_82126B38, 0x824BE37C, {self + 0xE4, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0xF0, 0x824BE38C);
    Release(c, b, sp + 0x130, 0x824BE39C);
  }
  c.r3.u64 = 1;
}
void Native_824C0580(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32, resource = c.r5.u32, destination = c.r6.u32,
                 map = element + 0x74;
  Frame f(c, b, 0x270);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x294, resource);
  M(b, self).duplicate = 0;
  Call(c, b, sub_82125658, 0x824C05C0, {sp + 0xB0, 0x82066AD8});
  Call(c, b, sub_821BC508, 0x824C05D0, {map, sp + 0xB0});
  const uint32_t path = c.r3.u32;
  Release(c, b, sp + 0xB0, 0x824C05E4, true);
  if (!uint32_t(At<DataString>(b, path).length)) {
    c.r3.u64 = ErrorText(c, b, self, sp + 0x110, 0x82066AE4, 0x824C05FC, 0x824C0608, 0x824C061C);
    return;
  }
  Call(c, b, sub_824C62F8, 0x824C0634, {resource + 0x5C, map});
  At<ResourceObject>(b, resource).from_program = 0;
  if (uint16_t(At<rex::be<uint16_t>>(b, CStr(b, path, 8))) == '!') {
    Call(c, b, sub_82496130, 0x824C066C, {sp + 0x130, path});
    pvz::guest::Write(b, sp + 0x50, resource + 0x40);
    Call(c, b, sub_82126B38, 0x824C068C, {resource + 0x40, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x130, 0x824C069C);
    Call(c, b, sub_821BC2B8, 0x824C06A8, {path, 0x82066AF8});
    if (c.r3.s32 == 0)
      At<ResourceObject>(b, resource).from_program = 1;
  } else {
    Call(c, b, sub_82496130, 0x824C06C0, {sp + 0x1D0, path});
    Call(c, b, sub_82184F78, 0x824C06D0, {sp + 0x1F0, self + 0xC8, c.r3.u32});
    pvz::guest::Write(b, sp + 0x50, resource + 0x40);
    Call(c, b, sub_82126B38, 0x824C06F0, {resource + 0x40, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x1F0, 0x824C0700);
    Release(c, b, sp + 0x1D0, 0x824C0710);
  }
  Call(c, b, sub_821269C0, 0x824C0720, {sp + 0x70, 0, 0});
  const uint32_t node =
      Find(c, b, map, 0x82066B0C, sp, 0xF0, 0x58, UINT32_MAX, 0x50, 0x824C072C, 0x824C073C, 0x824C074C);
  if (!node) {
    Call(c, b, sub_82497250, 0x824C078C, {sp + 0x150, resource + 0x40, 1});
    Call(c, b, sub_82184F78, 0x824C079C, {sp + 0x190, self + 0xE4, c.r3.u32});
    Call(c, b, sub_82126B38, 0x824C07B0, {sp + 0x70, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x190, 0x824C07C0);
    Release(c, b, sp + 0x150, 0x824C07D0);
  } else {
    Call(c, b, sub_82496130, 0x824C0804, {sp + 0x1B0, ValueNode(c, b, map, node)});
    Call(c, b, sub_82184F78, 0x824C0814, {sp + 0x170, self + 0xE4, c.r3.u32});
    Call(c, b, sub_82126B38, 0x824C0828, {sp + 0x70, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x170, 0x824C0838);
    Release(c, b, sp + 0x1B0, 0x824C0848);
  }
  Call(c, b, sub_82126B38, 0x824C085C, {resource + 0x24, self + 0xAC, 0, UINT32_MAX});
  Call(c, b, sub_82126B38, 0x824C0870, {resource + 8, sp + 0x70, 0, UINT32_MAX});
  Call(c, b, sub_82128DB0, 0x824C087C, {sp + 0x90, sp + 0x70});
  pvz::guest::Write(b, sp + 0xAC, resource);
  Call(c, b, sub_8227D880, 0x824C0890, {sp + 0x58, destination, sp + 0x90});
  Release(c, b, sp + 0x90, 0x824C08A0);
  uint64_t result = 1;
  if (!b[sp + 0x60]) {
    M(b, self).duplicate = 1;
    result = ErrorText(c, b, self, sp + 0xD0, 0x82066B14, 0x824C08BC, 0x824C08C8, 0x824C08DC);
  } else {
    const uint32_t list = M(b, self).current_list, head = At<ResourceList>(b, list).head;
    Call(c, b, sub_82493FE8, 0x824C0918,
         {list, head, uint32_t(At<ResourceListNode>(b, head).previous), sp + 0x294});
    const uint32_t added = c.r3.u32;
    Call(c, b, sub_824C4A08, 0x824C0928, {list, 1});
    At<ResourceListNode>(b, head).previous = added;
    At<ResourceListNode>(b, At<ResourceListNode>(b, added).previous).next = added;
  }
  Release(c, b, sp + 0x70, 0x824C08EC);
  c.r3.u64 = result;
}
void Native_824C2B08(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x2A0);
  const uint32_t sp = c.r1.u32, element = sp + 0x50;
  Call(c, b, sub_82182F80, 0x824C2B24, {element});
  V(c, b, M(b, self).parser, 0x24, 0x824C2B3C, {uint32_t(M(b, self).parser), element});
  uint64_t result = 0;
  uint32_t destroyLR = 0x824C2DE0;
  while (c.r3.u8) {
    const int32_t kind = At<XMLElement>(b, element).kind;
    if (kind == 2) {
      result = 1;
      destroyLR = 0x824C2E00;
      break;
    }
    if (kind == 1) {
      struct Tag {
        uint32_t name, compareLR, slot, callLR, nextLR, error, temp, createLR, errorLR, releaseLR;
      };
      constexpr Tag tags[]{{0x82066E14, 0x824C2B64, 8, 0x824C2B84, 0x824C2BA4, 0x82066E20, 0x1A0, 0x824C2BC4,
                            0x824C2BD0, 0x824C2BE4},
                           {0x82066E3C, 0x824C2BF4, 4, 0x824C2C14, 0x824C2C34, 0x82066E48, 0x180, 0x824C2C54,
                            0x824C2C60, 0x824C2C74},
                           {0x82066E64, 0x824C2C84, 0xC, 0x824C2CA4, 0x824C2CC4, 0x82066E70, 0x140,
                            0x824C2CE4, 0x824C2CF0, 0x824C2D04},
                           {0x82066E8C, 0x824C2D14, 0x10, 0x824C2D34, 0x824C2D54, 0x82066EA4, 0x160,
                            0x824C2D74, 0x824C2D80, 0x824C2D94}};
      bool matched = false;
      for (const auto& tag : tags) {
        Call(c, b, sub_821BC2B8, tag.compareLR, {element + 0x20, tag.name});
        if (c.r3.s32)
          continue;
        matched = true;
        V(c, b, self, tag.slot, tag.callLR, {self, element});
        if (!c.r3.u8) {
          result = 0;
          destroyLR = tag.slot == 8 ? 0x824C2DE0 : 0x824C2E00;
          break;
        }
        V(c, b, M(b, self).parser, 0x24, tag.nextLR, {uint32_t(M(b, self).parser), element});
        if (!c.r3.u8) {
          result = 0;
          destroyLR = 0x824C2E00;
          break;
        }
        if (int32_t(At<XMLElement>(b, element).kind) != 2) {
          result = ErrorText(c, b, self, sp + tag.temp, tag.error, tag.createLR, tag.errorLR, tag.releaseLR);
          destroyLR = 0x824C2E00;
        } else
          destroyLR = 0;
        break;
      }
      if (!matched) {
        Call(c, b, sub_82496130, 0x824C2E38, {sp + 0x200, element + 0x20});
        Call(c, b, sub_821711C0, 0x824C2E48, {sp + 0x1C0, 0x82066EC4, c.r3.u32});
        Call(c, b, sub_82185040, 0x824C2E58, {sp + 0x260, c.r3.u32, 0x82066EC0});
        Call(c, b, sub_824BEBE0, 0x824C2E64, {self, c.r3.u32});
        Release(c, b, sp + 0x260, 0x824C2E74);
        Release(c, b, sp + 0x1C0, 0x824C2E84);
        Release(c, b, sp + 0x200, 0x824C2E94);
        result = 0;
        destroyLR = 0x824C2E00;
      }
      if (destroyLR)
        break;
    } else if (kind == 3) {
      Call(c, b, sub_82496130, 0x824C2EA8, {sp + 0x220, element + 0x20});
      Call(c, b, sub_821711C0, 0x824C2EB8, {sp + 0x1E0, 0x82066EDC, c.r3.u32});
      Call(c, b, sub_82185040, 0x824C2EC8, {sp + 0x240, c.r3.u32, 0x82066ED8});
      Call(c, b, sub_824BEBE0, 0x824C2ED4, {self, c.r3.u32});
      Release(c, b, sp + 0x240, 0x824C2EE4);
      Release(c, b, sp + 0x1E0, 0x824C2EF4);
      Release(c, b, sp + 0x220, 0x824C2F04);
      result = 0;
      destroyLR = 0x824C2E00;
      break;
    }
    Call(c, b, sub_82183170, 0x824C2DB0, {element});
    Call(c, b, sub_82182F80, 0x824C2DB8, {element});
    V(c, b, M(b, self).parser, 0x24, 0x824C2DD0, {uint32_t(M(b, self).parser), element});
    destroyLR = 0x824C2DE0;
  }
  Call(c, b, sub_82183170, destroyLR ? destroyLR : 0x824C2DE0, {element});
  c.r3.u64 = result;
}
void Native_824C3628(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x2D0);
  const uint32_t sp = c.r1.u32, element = sp + 0x1B0;
  Call(c, b, sub_824BB240, 0x824C3644, {uint32_t(M(b, self).parser)});
  if (!c.r3.u8) {
    Call(c, b, sub_82182F80, 0x824C3654, {element});
    V(c, b, M(b, self).parser, 0x24, 0x824C366C, {uint32_t(M(b, self).parser), element});
    while (c.r3.u8) {
      const int32_t kind = At<XMLElement>(b, element).kind;
      bool stop = false;
      if (kind == 1) {
        Call(c, b, sub_821BC2B8, 0x824C3694, {element + 0x20, 0x82066EF4});
        if (c.r3.s32 == 0) {
          Call(c, b, sub_82125658, 0x824C36A8, {sp + 0x50, 0x82066F08});
          Call(c, b, sub_821BC508, 0x824C36B4, {element + 0x74, sp + 0x50});
          Call(c, b, sub_82496130, 0x824C36C0, {sp + 0x110, c.r3.u32});
          Call(c, b, sub_82126B38, 0x824C36D8, {self + 0xAC, c.r3.u32, 0, UINT32_MAX});
          Release(c, b, sp + 0x110, 0x824C36E8);
          Release(c, b, sp + 0x50, 0x824C36F8, true);
          Call(c, b, sub_824C7158, 0x824C3704, {self + 0x104, self + 0xAC});
          M(b, self).current_list = c.r3.u32;
          if (uint32_t(M(b, self).group.length)) {
            V(c, b, self, 0x14, 0x824C3728, {self});
            stop = !c.r3.u8;
          } else {
            ErrorText(c, b, self, sp + 0x70, 0x82066F10, 0x824C3784, 0x824C3790, 0x824C37A0);
            stop = true;
          }
        } else {
          Call(c, b, sub_82496130, 0x824C37B4, {sp + 0x90, element + 0x20});
          Call(c, b, sub_821711C0, 0x824C37C4, {sp + 0x150, 0x82066F28, c.r3.u32});
          Call(c, b, sub_82185040, 0x824C37D4, {sp + 0xD0, c.r3.u32, 0x82066F24});
          Call(c, b, sub_824BEBE0, 0x824C37E0, {self, c.r3.u32});
          Release(c, b, sp + 0xD0, 0x824C37F0);
          Release(c, b, sp + 0x150, 0x824C3800);
          Release(c, b, sp + 0x90, 0x824C3810);
          stop = true;
        }
      } else if (kind == 3) {
        Call(c, b, sub_82496130, 0x824C3824, {sp + 0xF0, element + 0x20});
        Call(c, b, sub_821711C0, 0x824C3834, {sp + 0xB0, 0x82066F40, c.r3.u32});
        Call(c, b, sub_82185040, 0x824C3844, {sp + 0x190, c.r3.u32, 0x82066F3C});
        Call(c, b, sub_824BEBE0, 0x824C3850, {self, c.r3.u32});
        Release(c, b, sp + 0x190, 0x824C3860);
        Release(c, b, sp + 0xB0, 0x824C3870);
        Release(c, b, sp + 0xF0, 0x824C3880);
        stop = true;
      }
      if (stop)
        break;
      Call(c, b, sub_82183170, 0x824C3748, {element});
      Call(c, b, sub_82182F80, 0x824C3750, {element});
      V(c, b, M(b, self).parser, 0x24, 0x824C3768, {uint32_t(M(b, self).parser), element});
    }
    Call(c, b, sub_82183170, 0x824C3888, {element});
  }
  Call(c, b, sub_824BB240, 0x824C3890, {uint32_t(M(b, self).parser)});
  if (c.r3.u8) {
    Call(c, b, sub_824BB340, 0x824C38A4, {sp + 0x170, uint32_t(M(b, self).parser)});
    Call(c, b, sub_82496130, 0x824C38B0, {sp + 0x130, c.r3.u32});
    Call(c, b, sub_824BEBE0, 0x824C38BC, {self, c.r3.u32});
    Release(c, b, sp + 0x130, 0x824C38CC);
    Release(c, b, sp + 0x170, 0x824C38DC, true);
  }
  const uint32_t parser = M(b, self).parser;
  if (parser)
    V(c, b, parser, 0, 0x824C38FC, {parser, 1});
  M(b, self).parser = 0;
  c.r3.u64 = !M(b, self).failed;
}
void Native_824C3B00(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, path = c.r4.u32;
  Frame f(c, b, 0x200);
  const uint32_t sp = c.r1.u32, element = sp + 0xE0;
  Call(c, b, sub_825DDB78, 0x824C3B20, {0x84});
  pvz::guest::Write(b, sp + 0x50, c.r3.u32);
  if (c.r3.u32)
    Call(c, b, sub_824BB250, 0x824C3B30, {});
  M(b, self).parser = c.r3.u32;
  V(c, b, c.r3.u32, 8, 0x824C3B50, {c.r3.u32, path});
  if (!c.r3.u8) {
    Call(c, b, sub_821711C0, 0x824C3B70, {sp + 0x80, 0x82066F58, path});
    Call(c, b, sub_824BEBE0, 0x824C3B7C, {self, c.r3.u32});
    Release(c, b, sp + 0x80, 0x824C3B8C);
  }
  Call(c, b, sub_82182F80, 0x824C3B94, {element});
  bool start = false;
  for (;;) {
    Call(c, b, sub_824BB240, 0x824C3C14, {uint32_t(M(b, self).parser)});
    if (c.r3.u8)
      break;
    V(c, b, M(b, self).parser, 0x24, 0x824C3BB4, {uint32_t(M(b, self).parser), element});
    if (!c.r3.u8) {
      Call(c, b, sub_824BB340, 0x824C3BC8, {sp + 0xA0, uint32_t(M(b, self).parser)});
      Call(c, b, sub_82496130, 0x824C3BD4, {sp + 0xC0, c.r3.u32});
      Call(c, b, sub_824BEBE0, 0x824C3BE0, {self, c.r3.u32});
      Release(c, b, sp + 0xC0, 0x824C3BF0);
      Release(c, b, sp + 0xA0, 0x824C3C00, true);
    }
    if (int32_t(At<XMLElement>(b, element).kind) == 1) {
      start = true;
      break;
    }
  }
  bool valid = false;
  if (start) {
    Call(c, b, sub_821BC2B8, 0x824C3C60, {element + 0x20, 0x82066F74});
    valid = c.r3.s32 == 0;
  }
  if (!valid)
    ErrorText(c, b, self, sp + 0x60, 0x82066F98, 0x824C3C28, 0x824C3C34, 0x824C3C44);
  Call(c, b, sub_824C3628, valid ? 0x824C3C70 : 0x824C3C4C, {self});
  const uint64_t result = c.r3.u64;
  Call(c, b, sub_82183170, 0x824C3C7C, {element});
  c.r3.u64 = result;
}
void Native_824BF438(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, resource = c.r4.u32;
  Frame f(c, b, 0xC0);
  const uint32_t sp = c.r1.u32;
  auto soundManager = [&] { return uint32_t(At<SexyApp>(b, M(b, self).app).sound_manager); };
  if (!soundManager()) {
    c.r3.u64 = 1;
    return;
  }
  V(c, b, soundManager(), 0x4C, 0x824BF478, {soundManager()});
  const uint32_t id = c.r3.u32;
  if (int32_t(id) < 0) {
    c.r3.u64 = ErrorText(c, b, self, sp + 0x50, 0x82067090, 0x824BF494, 0x824BF4A0, 0x824BF4B4);
    return;
  }
  auto& sound = At<SoundResource>(b, resource);
  V(c, b, soundManager(), 0xC, 0x824BF4F4,
    {soundManager(), id, resource + 0x40, uint32_t(sound.flag_94 != 0)});
  if (!c.r3.u8) {
    Call(c, b, sub_82497698, 0x824BF524, {sp + 0x70, 0x820670A8, CStr(b, resource + 0x40)});
    Call(c, b, sub_824BEBE0, 0x824BF530, {self, c.r3.u32});
    const uint64_t result = c.r3.u64;
    Release(c, b, sp + 0x70, 0x824BF544);
    c.r3.u64 = result;
    return;
  }
  c.fpscr.disableFlushMode();
  c.f1.f64 = sound.volume;
  const double minimum = At<rex::be<double>>(b, 0x82009A20);
  if (c.f1.f64 >= minimum)
    V(c, b, soundManager(), 0x1C, 0x824BF580, {soundManager(), id});
  if (int32_t(sound.pan))
    V(c, b, soundManager(), 0x20, 0x824BF5A8, {soundManager(), id, uint32_t(sound.pan)});
  sound.resource.payload = id;
  V(c, b, self, 0x40, 0x824BF5C4, {self, resource});
  c.r3.u64 = 1;
}
uint32_t ImageTexture(PPCContext& c, uint8_t* b, uint32_t image) {
  const auto& entries = At<DataVector>(b, At<ResourceImageObject>(b, image).hardware);
  if ((int32_t(uint32_t(entries.end) - uint32_t(entries.begin)) >> 4) == 0)
    ppc_trap(c, b, 22);
  return pvz::guest::Read(b, entries.begin);
}
struct ImagePixels {
  uint32_t address, pitch;
};
ImagePixels LockPixels(PPCContext& c, uint8_t* b, uint32_t image, uint32_t scratch, uint32_t lr) {
  const auto& target = At<ResourceImageObject>(b, image);
  if (target.bits)
    return {uint32_t(target.bits), uint32_t(target.width)};
  Call(c, b, sub_822C7520, lr, {ImageTexture(c, b, image), 0, scratch, 0, 0});
  return {pvz::guest::Read(b, scratch + 4), uint32_t(int32_t(pvz::guest::Read(b, scratch)) >> 2)};
}
void UnlockPixels(PPCContext& c, uint8_t* b, uint32_t image, uint32_t unlockLR, uint32_t commitLR) {
  if (!At<ResourceImageObject>(b, image).bits)
    Call(c, b, sub_822C5B28, unlockLR, {ImageTexture(c, b, image), 0});
  else
    V(c, b, image, 0x7C, commitLR, {image});
}
template <bool Grid> void LoadMask(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, resource = c.r4.u32, image = c.r5.u32;
  Frame f(c, b, Grid ? 0x100 : 0xE0);
  const uint32_t sp = c.r1.u32;
  const uint32_t path = resource + (Grid ? 0xA8 : 0x8C);
  Call(c, b, sub_824ED2D8, Grid ? 0x824BEE74 : 0x824BF194, {path, 1});
  const uint32_t mask = c.r3.u32;
  if (!mask) {
    Call(c, b, sub_82497698, Grid ? 0x824BEEA8 : 0x824BF1C8,
         {sp + 0x60, Grid ? 0x82066FB8u : 0x82067010u, CStr(b, path)});
    Call(c, b, sub_824BEBE0, Grid ? 0x824BEEB4 : 0x824BF1D4, {self, c.r3.u32});
    const uint64_t result = c.r3.u64;
    Release(c, b, sp + 0x60, Grid ? 0x824BEEC8 : 0x824BF1E8);
    c.r3.u64 = result;
    return;
  }
  pvz::guest::Write(b, sp + 0x50, mask);
  const auto& source = At<ResourceMask>(b, mask);
  const auto& target = At<ResourceImageObject>(b, image);
  const auto& description = At<ImageResource>(b, resource);
  const int32_t rows = Grid ? int32_t(description.rows) : 1,
                columns = Grid ? int32_t(description.columns) : 1;
  auto divide = [&](int32_t x, int32_t y) {
    const bool invalid = !y || (x == INT32_MIN && y == -1);
    const int32_t quotient = invalid ? 0 : x / y;
    // Xbox divw is followed by twllei/twlgei checks (824BEF04..824BEF14).
    if (invalid)
      ppc_trap(c, b, 0);
    return quotient;
  };
  const int32_t width = divide(target.width, columns), height = divide(target.height, rows);
  if (int32_t(source.width) != width || int32_t(source.height) != height) {
    Call(c, b, sub_82497698, Grid ? 0x824BF0A4 : 0x824BF370,
         {sp + 0x80, Grid ? 0x82066FE0u : 0x82067034u, CStr(b, resource + 0x40), CStr(b, path)});
    Call(c, b, sub_824BEBE0, Grid ? 0x824BF0B0 : 0x824BF37C, {self, c.r3.u32});
    const uint64_t result = c.r3.u64;
    Release(c, b, sp + 0x80, Grid ? 0x824BF0C4 : 0x824BF390);
    V(c, b, mask, 0, Grid ? 0x824BF0DC : 0x824BF3A8, {mask, 1});
    c.r3.u64 = result;
    return;
  }
  const auto pixels = LockPixels(c, b, image, sp + 0x58, Grid ? 0x824BEF6C : 0x824BF25C);
  for (int32_t gy = 0; gy < rows; ++gy) {
    for (int32_t gx = 0; gx < columns; ++gx) {
      uint32_t src = source.pixels;
      for (int32_t y = 0; y < height; ++y) {
        uint32_t dst = pixels.address + (uint32_t(gy) * uint32_t(height) + uint32_t(y)) * pixels.pitch * 4 +
                       uint32_t(gx) * uint32_t(width) * 4;
        for (int32_t x = 0; x < width; ++x, src += 4, dst += 4)
          b[dst] = uint8_t(pvz::guest::Read(b, src));
      }
    }
  }
  UnlockPixels(c, b, image, Grid ? 0x824BF028 : 0x824BF2F4, Grid ? 0x824BF040 : 0x824BF30C);
  V(c, b, mask, 0, Grid ? 0x824BF058 : 0x824BF324, {mask, 1});
  c.r3.u64 = 1;
}
void Native_824C0248(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, resource = c.r4.u32;
  Frame f(c, b, 0xD0);
  const uint32_t sp = c.r1.u32;
  auto& r = At<ImageResource>(b, resource);
  pvz::guest::Write(b, 0x827D3754, uint32_t(r.color));
  const uint32_t app = pvz::guest::Read(b, 0x828923E8);
  V(c, b, app, 0x118, 0x824C029C, {sp + 0x58, app, resource + 0x40, resource + 0xC4, sp + 0x50, 1});
  pvz::guest::Write(b, 0x827D3754, uint32_t(0xFFFFFF));
  Call(c, b, sub_824BB188, 0x824C02B0, {sp + 0x58});
  const uint32_t image = c.r3.u32;
  auto finish = [&](uint64_t result) {
    Call(c, b, sub_824BB1A8, 0x824C0308, {sp + 0x58});
    c.r3.u64 = result;
  };
  if (!image) {
    Call(c, b, sub_82497698, 0x824C02E0, {sp + 0x70, 0x82067060, CStr(b, resource + 0x40)});
    Call(c, b, sub_824BEBE0, 0x824C02EC, {self, c.r3.u32});
    const uint64_t result = c.r3.u64;
    Release(c, b, sp + 0x70, 0x824C0300);
    finish(result);
    return;
  }
  if (b[sp + 0x50]) {
    if (uint32_t(r.alpha.length)) {
      Call(c, b, sub_824BB188, 0x824C0334, {sp + 0x58});
      Call(c, b, sub_824BF168, 0x824C0344, {self, resource, c.r3.u32});
      if (!c.r3.u8) {
        finish(0);
        return;
      }
    }
    if (uint32_t(r.alpha_grid.length)) {
      Call(c, b, sub_824BB188, 0x824C0368, {sp + 0x58});
      Call(c, b, sub_824BEE48, 0x824C0378, {self, resource, c.r3.u32});
      if (!c.r3.u8) {
        finish(0);
        return;
      }
    }
  }
  Call(c, b, sub_824BB060, 0x824C0390, {resource + 0x80, sp + 0x58});
  auto& out = At<ResourceImageObject>(b, image);
  out.flag_58 = r.flag_E5;
  if (r.flag_E4) {
    V(c, b, image, 0x80, 0x824C03BC, {image});
    if (!out.flag_56) {
      out.flag_7C = 1;
      out.flag_58 = 1;
    }
  }
  if (r.flag_E1) {
    if (!out.field_74)
      V(c, b, image, 0xA0, 0x824C03FC, {image});
    else
      out.flag_59 = 1;
  }
  if (int32_t(r.animation.type)) {
    Call(c, b, sub_825DDB78, 0x824C041C, {0x40});
    pvz::guest::Write(b, sp + 0x54, c.r3.u32);
    if (c.r3.u32)
      Call(c, b, sub_824AD860, 0x824C0430, {c.r3.u32, resource + 0xF4});
    out.animation = c.r3.u32;
  }
  out.rows = r.rows;
  out.columns = r.columns;
  V(c, b, self, 0x40, 0x824C0464, {self, resource});
  finish(1);
}
uint32_t AdoptResource(PPCContext& c, uint8_t* b, uint32_t self, uint32_t resource, uint32_t map,
                       uint32_t element, uint32_t parseLR, uint32_t clearLR, uint32_t lookupLR,
                       uint32_t assignLR, uint32_t copyLR, uint32_t destroyLR, uint32_t failureLR,
                       bool nullable = false) {
  V(c, b, self, 0, parseLR, {self, element, resource, map});
  if (c.r3.u8)
    return resource;
  if (M(b, self).duplicate && M(b, self).flag_101) {
    Call(c, b, sub_821263C8, clearLR, {self + 0x88, 0x82066AAF, 0});
    M(b, self).failed = 0;
    Call(c, b, sub_824C6460, lookupLR, {map, resource + 8});
    const uint32_t existing = pvz::guest::Read(b, c.r3.u32);
    Call(c, b, sub_82126B38, assignLR, {existing + 0x40, resource + 0x40, 0, UINT32_MAX});
    Call(c, b, sub_824C62F8, copyLR, {existing + 0x5C, resource + 0x5C});
    if (resource || !nullable)
      V(c, b, resource, 0, destroyLR, {resource, 1});
    return existing;
  }
  if (resource || !nullable)
    V(c, b, resource, 0, failureLR, {resource, 1});
  return 0;
}
void Native_824C0C50(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32;
  Frame f(c, b, 0x120);
  const uint32_t sp = c.r1.u32, map = element + 0x74;
  Call(c, b, sub_825DDB78, 0x824C0C70, {0x98});
  uint32_t resource = c.r3.u32;
  pvz::guest::Write(b, sp + 0x50, resource);
  if (resource) {
    Call(c, b, sub_8227A6D8, 0x824C0C8C, {resource});
    At<ResourceObject>(b, resource).kind = 1;
    At<ResourceObject>(b, resource).vtable = 0x82068AB8;
  }
  auto& initial = At<SoundResource>(b, resource);
  initial.pan = 0;
  initial.flag_94 = 0;
  initial.resource.payload = UINT32_MAX;
  initial.volume = double(At<rex::be<double>>(b, 0x820156E0));
  resource = AdoptResource(c, b, self, resource, self + 0x44, element, 0x824C0CE8, 0x824C0D20, 0x824C0D30,
                           0x824C0D48, 0x824C0D54, 0x824C0D6C, 0x824C0E24);
  if (!resource) {
    c.r3.u64 = 0;
    return;
  }
  uint32_t node = Find(c, b, map, 0x82066B30, sp, 0x70, 0x60, 0x58, 0x50, 0x824C0D78, 0x824C0D8C, 0x824C0DA4);
  if (node)
    Call(c, b, sub_825F9B60, 0x824C0E44,
         {CStr(b, ValueNode(c, b, map, node), 8), 0x82066B40, resource + 0x88});
  node = Find(c, b, map, 0x82066B48, sp, 0x90, 0x60, 0x58, 0x50, 0x824C0E50, 0x824C0E60, 0x824C0E78);
  if (node)
    Call(c, b, sub_825F9B60, 0x824C0EF8,
         {CStr(b, ValueNode(c, b, map, node), 8), 0x82066B50, resource + 0x90});
  node = Find(c, b, map, 0x82066B58, sp, 0xB0, 0x60, 0x58, 0x50, 0x824C0F04, 0x824C0F14, 0x824C0F2C);
  At<SoundResource>(b, resource).flag_94 = node != 0;
  c.r3.u64 = 1;
}
void Native_824C2368(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32, map = element + 0x74;
  Frame f(c, b, 0x220);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_825DDB78, 0x824C2388, {0xCC});
  pvz::guest::Write(b, sp + 0x50, c.r3.u32);
  if (c.r3.u32)
    Call(c, b, sub_824C6BE0, 0x824C239C, {});
  uint32_t resource = c.r3.u32;
  At<FontResource>(b, resource).resource.payload = 0;
  At<FontResource>(b, resource).image = 0;
  resource = AdoptResource(c, b, self, resource, self + 0x64, element, 0x824C23D8, 0x824C2414, 0x824C2424,
                           0x824C243C, 0x824C2448, 0x824C2460, 0x824C25E4);
  if (!resource) {
    c.r3.u64 = 0;
    return;
  }
  auto& font = At<FontResource>(b, resource);
  uint32_t node =
      Find(c, b, map, 0x82066D50, sp, 0x150, 0x60, 0x58, 0x50, 0x824C246C, 0x824C2480, 0x824C2498);
  if (node) {
    Call(c, b, sub_82496130, 0x824C24F8, {sp + 0x190, ValueNode(c, b, map, node)});
    Call(c, b, sub_82126B38, 0x824C250C, {resource + 0x88, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x190, 0x824C251C);
  }
  node = Find(c, b, map, 0x82066D5C, sp, 0x170, 0x60, 0x58, 0x50, 0x824C2528, 0x824C2538, 0x824C2550);
  if (node)
    Call(c, b, sub_821257D8, 0x824C25B4, {resource + 0xA4, ValueNode(c, b, map, node), 0, UINT32_MAX});
  Call(c, b, sub_825FD2B0, 0x824C260C, {CStr(b, resource + 0x40), 0x82066D68, 5});
  if (c.r3.s32) {
    font.system = 0;
    c.r3.u64 = 1;
    return;
  }
  font.system = 1;
  Call(c, b, sub_82184308, 0x824C2630, {sp + 0x1B0, resource + 0x40, 5, UINT32_MAX});
  Call(c, b, sub_82126B38, 0x824C2644, {resource + 0x40, c.r3.u32, 0, UINT32_MAX});
  Release(c, b, sp + 0x1B0, 0x824C2654);
  node = Find(c, b, map, 0x82066D70, sp, 0xD0, 0x60, 0x58, 0x50, 0x824C2660, 0x824C2670, 0x824C2688);
  if (!node) {
    c.r3.u64 = ErrorText(c, b, self, sp + 0x70, 0x82066D7C, 0x824C26C4, 0x824C26D0, 0x824C26E4);
    return;
  }
  Call(c, b, sub_825FA4F8, 0x824C2738, {CStr(b, ValueNode(c, b, map, node), 8)});
  font.point_size = c.r3.u32;
  if (c.r3.s32 <= 0) {
    c.r3.u64 = ErrorText(c, b, self, sp + 0x110, 0x82066D98, 0x824C2750, 0x824C275C, 0x824C2770);
    return;
  }
  struct Flag {
    uint32_t name, temp, field, create, find, release;
  };
  constexpr Flag flags[]{{0x82066DB4, 0x90, 0xC1, 0x824C2784, 0x824C27A0, 0x824C27DC},
                         {0x82066DC0, 0xB0, 0xC2, 0x824C27E8, 0x824C2804, 0x824C2840},
                         {0x82066DD0, 0xF0, 0xC4, 0x824C284C, 0x824C2868, 0x824C28A4},
                         {0x82066DE0, 0x130, 0xC3, 0x824C28B0, 0x824C28CC, 0x824C2908}};
  for (const auto& flag : flags) {
    node = Find(c, b, map, flag.name, sp, flag.temp, 0x60, UINT32_MAX, 0x50, flag.create, flag.find,
                flag.release);
    b[resource + flag.field] = node != 0;
  }
  c.r3.u64 = 1;
}
void Native_824BF628(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, resource = c.r4.u32;
  Frame f(c, b, 0x960);
  const uint32_t sp = c.r1.u32;
  auto& r = At<FontResource>(b, resource);
  uint32_t font = 0;
  if (r.system) {
    uint32_t bold = r.bold, alternate = 0;
    Call(c, b, sub_824943B0, 0x824BF660, {self});
    if (c.r3.u8) {
      alternate = bold;
      bold = 0;
    }
    Call(c, b, sub_825DDB78, 0x824BF678, {0x20});
    pvz::guest::Write(b, sp + 0x50, c.r3.u32);
    if (c.r3.u32)
      Call(c, b, sub_824DD5A0, 0x824BF69C,
           {c.r3.u32, resource + 0x40, uint32_t(r.point_size), bold, r.italic, r.shadow});
    font = c.r3.u32;
    b[font + 0x1D] = uint8_t(alternate);
    b[font + 0x1C] = r.underline;
  } else if (!uint32_t(r.font_name.length)) {
    Call(c, b, sub_825FD2B0, 0x824BF6EC, {CStr(b, resource + 0x40), 0x820670C4, 5});
    if (c.r3.s32 == 0) {
      Call(c, b, sub_82184308, 0x824BF708, {sp + 0x60, resource + 0x40, 5, UINT32_MAX});
      Call(c, b, sub_824BDE48, 0x824BF714, {self, sp + 0x60});
      if (!c.r3.u32) {
        Call(c, b, sub_821711C0, 0x824BF72C, {sp + 0xA0, 0x820670CC, sp + 0x60});
        Call(c, b, sub_824BEBE0, 0x824BF738, {self, c.r3.u32});
        const uint64_t result = c.r3.u64;
        Release(c, b, sp + 0xA0, 0x824BF74C);
        Release(c, b, sp + 0x60, 0x824BF75C);
        c.r3.u64 = result;
        return;
      }
      const uint32_t original = c.r3.u32;
      V(c, b, original, 0x2C, 0x824BF774, {original});
      font = c.r3.u32;
      Release(c, b, sp + 0x60, 0x824BF788);
    } else {
      Call(c, b, sub_825DDB78, 0x824BF794, {0x68});
      pvz::guest::Write(b, sp + 0x50, c.r3.u32);
      if (c.r3.u32)
        Call(c, b, sub_82563410, 0x824BF7AC, {c.r3.u32, uint32_t(M(b, self).app), resource + 0x40});
      font = c.r3.u32;
    }
  } else {
    const uint32_t app = M(b, self).app;
    V(c, b, app, 0x110, 0x824BF7DC, {app, resource + 0x88, 1});
    const uint32_t image = c.r3.u32;
    if (!image) {
      Call(c, b, sub_82497698, 0x824BF810, {sp + 0x100, 0x820670E4, CStr(b, resource + 0x88)});
      Call(c, b, sub_824BEBE0, 0x824BF81C, {self, c.r3.u32});
      const uint64_t result = c.r3.u64;
      Release(c, b, sp + 0x100, 0x824BF830);
      c.r3.u64 = result;
      return;
    }
    r.image = image;
    Call(c, b, sub_825DDB78, 0x824BF844, {0x68});
    pvz::guest::Write(b, sp + 0x50, c.r3.u32);
    if (c.r3.u32)
      Call(c, b, sub_82563980, 0x824BF85C, {c.r3.u32, image, resource + 0x40});
    font = c.r3.u32;
  }
  Call(c, b, sub_825FA1D0, 0x824BF888, {font, 0, 0x827D272C, 0x827D3494, 0});
  const uint32_t imageFont = c.r3.u32;
  if (imageFont) {
    const uint32_t data = At<ResourceFontObject>(b, imageFont).data;
    if (!data || !At<ResourceFontData>(b, data).ready) {
      if (font)
        V(c, b, font, 0, 0x824BF9AC, {font, 1});
      Call(c, b, sub_82497698, 0x824BF9D4, {sp + 0xE0, 0x82067114, CStr(b, resource + 0x40)});
      Call(c, b, sub_824BEBE0, 0x824BF9E0, {self, c.r3.u32});
      const uint64_t result = c.r3.u64;
      Release(c, b, sp + 0xE0, 0x824BF9F4);
      c.r3.u64 = result;
      return;
    }
    if (uint32_t(r.tags.length)) {
      Call(c, b, sub_825FBB50, 0x824BF8D8, {sp + 0x120, CStr(b, resource + 0xA4, 8)});
      Call(c, b, sub_82601C98, 0x824BF8E4, {sp + 0x120, 0x8206712C});
      while (c.r3.u32) {
        Call(c, b, sub_82125658, 0x824BF8F8, {sp + 0x80, c.r3.u32});
        Call(c, b, sub_82496130, 0x824BF904, {sp + 0xC0, sp + 0x80});
        V(c, b, imageFont, 0x4C, 0x824BF91C, {imageFont, c.r3.u32});
        Release(c, b, sp + 0xC0, 0x824BF92C);
        Release(c, b, sp + 0x80, 0x824BF93C, true);
        Call(c, b, sub_82601C98, 0x824BF948, {0, 0x82067138});
      }
      V(c, b, imageFont, 0x5C, 0x824BF964, {imageFont});
    }
  }
  r.resource.payload = font;
  V(c, b, self, 0x40, 0x824BF980, {self, resource});
  c.r3.u64 = 1;
}
void Native_824BE4E8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, output = c.r4.u32;
  Frame f(c, b, 0x1C0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_824C4500, 0x824BE514, {sp + 0x58, self + 0x104, self + 0xAC});
  const uint32_t node = Dereference(c, b, c.r3.u32), list = node + 0x28;
  const auto& values = At<ResourceList>(b, list);
  uint32_t proxy = values.proxy, current = pvz::guest::Read(b, values.head);
  pvz::guest::Write(b, sp + 0x50, proxy);
  pvz::guest::Write(b, sp + 0x54, current);
  Call(c, b, sub_82497698, 0x824BE590,
       {sp + 0x120, 0x82067144, uint32_t(values.count), CStr(b, self + 0xAC)});
  Call(c, b, sub_82126B38, 0x824BE5A8, {output, c.r3.u32, 0, UINT32_MAX});
  Release(c, b, sp + 0x120, 0x824BE5B8);
  while (true) {
    if (!proxy || proxy != uint32_t(values.proxy))
      ppc_trap(c, b, 22);
    if (current == uint32_t(values.head))
      break;
    pvz::guest::Write(b, sp + 0x58, proxy);
    pvz::guest::Write(b, sp + 0x5C, current);
    if (!proxy)
      ppc_trap(c, b, 22);
    if (current == uint32_t(At<ResourceList>(b, pvz::guest::Read(b, proxy)).head))
      ppc_trap(c, b, 22);
    const uint32_t old = current;
    current = At<ResourceListNode>(b, current).next;
    pvz::guest::Write(b, sp + 0x54, current);
    if (old == uint32_t(At<ResourceList>(b, pvz::guest::Read(b, proxy)).head))
      ppc_trap(c, b, 22);
    const uint32_t resource = At<ResourceListNode>(b, old).resource;
    const auto& r = At<ResourceObject>(b, resource);
    Call(c, b, sub_82497698, 0x824BE68C,
         {sp + 0x60, 0x82067180, CStr(b, resource + 8), CStr(b, resource + 0x40)});
    Call(c, b, sub_82171298, 0x824BE6A0, {output, sp + 0x60, 0, UINT32_MAX});
    struct Status {
      uint32_t text, temp, create, append, release;
    };
    constexpr Status program{0x8206718C, 0x80, 0x824BE6B8, 0x824BE6CC, 0x824BE6DC};
    constexpr Status kinds[]{{0x820671A8, 0xE0, 0x824BE6F8, 0x824BE70C, 0x824BE71C},
                             {0x820671C0, 0xA0, 0x824BE734, 0x824BE748, 0x824BE758},
                             {0x820671D8, 0xC0, 0x824BE770, 0x824BE784, 0x824BE794}};
    const Status* status = r.from_program         ? &program
                           : uint32_t(r.kind) < 3 ? &kinds[uint32_t(r.kind)]
                                                  : nullptr;
    if (status) {
      Call(c, b, sub_821264E0, status->create, {sp + status->temp, status->text});
      Call(c, b, sub_82171298, status->append, {output, c.r3.u32, 0, UINT32_MAX});
      Release(c, b, sp + status->temp, status->release);
    }
    if (!proxy || proxy != uint32_t(M(b, self).current.proxy))
      ppc_trap(c, b, 22);
    if (current == uint32_t(M(b, self).current.node)) {
      Call(c, b, sub_821264E0, 0x824BE7C4, {sp + 0x100, 0x820671F0});
      Call(c, b, sub_82171298, 0x824BE7D8, {output, c.r3.u32, 0, UINT32_MAX});
      Release(c, b, sp + 0x100, 0x824BE7E8);
    }
    Release(c, b, sp + 0x60, 0x824BE7F8);
  }
  Call(c, b, sub_821264E0, 0x824BE808, {sp + 0x140, 0x82067218});
  Call(c, b, sub_82171298, 0x824BE81C, {output, c.r3.u32, 0, UINT32_MAX});
  Release(c, b, sp + 0x140, 0x824BE82C);
}
void Native_824C1018(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32, map = element + 0x74;
  Frame f(c, b, 0x440);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x50, uint32_t(0));
  Call(c, b, sub_825DDB78, 0x824C1040, {0x134});
  pvz::guest::Write(b, sp + 0x50, c.r3.u32);
  if (c.r3.u32)
    Call(c, b, sub_8227A4D8, 0x824C1050, {});
  uint32_t resource = c.r3.u32;
  resource = AdoptResource(c, b, self, resource, self + 0x24, element, 0x824C1084, 0x824C10C0, 0x824C10D0,
                           0x824C10E8, 0x824C10F4, 0x824C1114, 0x824C138C, true);
  if (!resource) {
    c.r3.u64 = 0;
    return;
  }
  auto& image = At<ImageResource>(b, resource);
  auto find = [&](uint32_t name, uint32_t temp, uint32_t create, uint32_t search, uint32_t release) {
    return Find(c, b, map, name, sp, temp, 0x60, 0x50, 0x58, create, search, release);
  };
  image.flag_E1 =
      !Find(c, b, map, 0x82066B60, sp, 0x1E0, 0x58, UINT32_MAX, 0x50, 0x824C1120, 0x824C1140, 0x824C117C);
  image.flag_E2 =
      Find(c, b, map, 0x82066B6C, sp, 0x2C0, 0x58, UINT32_MAX, 0x50, 0x824C1188, 0x824C11A4, 0x824C11E0) != 0;
  image.flag_E4 =
      Find(c, b, map, 0x82066B80, sp, 0xE0, 0x58, UINT32_MAX, 0x50, 0x824C11EC, 0x824C1208, 0x824C1244) != 0;
  // The Xbox keeps these key temporaries alive until the mode-specific search ends.
  Call(c, b, sub_82125658, 0x824C1250, {sp + 0x2E0, 0x82066B94});
  pvz::guest::Write(b, sp + 0x50, uint32_t(1));
  Call(c, b, sub_821BC690, 0x824C1278, {sp + 0x68, map, sp + 0x2E0});
  uint32_t flags = 1;
  bool present = !End(c, b, map, c.r3.u32);
  if (!present) {
    Call(c, b, sub_82477828, 0x824C12A4, {uint32_t(M(b, self).app)});
    if (c.r3.u8) {
      Call(c, b, sub_82125658, 0x824C12B8, {sp + 0x120, 0x82066BA4});
      flags = 3;
      pvz::guest::Write(b, sp + 0x50, flags);
      pvz::guest::Write(b, sp + 0x58, map);
      Call(c, b, sub_821BC690, 0x824C12DC, {sp + 0x70, map, sp + 0x120});
      present = !End(c, b, map, c.r3.u32);
    }
    if (!present) {
      Call(c, b, sub_82477828, 0x824C1308, {uint32_t(M(b, self).app)});
      if (!c.r3.u8) {
        Call(c, b, sub_82125658, 0x824C131C, {sp + 0x260, 0x82066BB8});
        flags |= 4;
        pvz::guest::Write(b, sp + 0x50, flags);
        pvz::guest::Write(b, sp + 0x58, map);
        Call(c, b, sub_821BC690, 0x824C1340, {sp + 0x60, map, sp + 0x260});
        present = !End(c, b, map, c.r3.u32);
      }
    }
  }
  image.flag_E5 = present;
  if (flags & 4)
    Release(c, b, sp + 0x260, 0x824C13B8, true);
  if (flags & 2)
    Release(c, b, sp + 0x120, 0x824C13D4, true);
  if (flags & 1)
    Release(c, b, sp + 0x2E0, 0x824C13EC, true);
  image.flag_E3 =
      Find(c, b, map, 0x82066BCC, sp, 0x160, 0x60, UINT32_MAX, 0x58, 0x824C13F8, 0x824C1414, 0x824C1450) != 0;
  image.flag_E6 =
      Find(c, b, map, 0x82066BE0, sp, 0x2A0, 0x60, UINT32_MAX, 0x58, 0x824C145C, 0x824C1478, 0x824C14B4) != 0;
  image.flag_E0 =
      !Find(c, b, map, 0x82066BFC, sp, 0x1A0, 0x60, UINT32_MAX, 0x58, 0x824C14C0, 0x824C14DC, 0x824C1518);
  uint32_t node = find(0x82066C0C, 0x320, 0x824C1524, 0x824C1534, 0x824C154C);
  if (node) {
    Call(c, b, sub_82496130, 0x824C15AC, {sp + 0x3A0, ValueNode(c, b, map, node)});
    Call(c, b, sub_82184F78, 0x824C15BC, {sp + 0x340, self + 0xC8, c.r3.u32});
    Call(c, b, sub_82126B38, 0x824C15D0, {resource + 0x8C, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x340, 0x824C15E0);
    Release(c, b, sp + 0x3A0, 0x824C15F0);
  }
  image.color = 0xFFFFFF;
  node = find(0x82066C24, 0x80, 0x824C160C, 0x824C161C, 0x824C1634);
  if (node)
    Call(c, b, sub_825F9B60, 0x824C16BC,
         {CStr(b, ValueNode(c, b, map, node), 8), 0x82066C3C, resource + 0xF0});
  node = find(0x82066C44, 0x300, 0x824C16C8, 0x824C16D8, 0x824C16F0);
  if (node) {
    Call(c, b, sub_82496130, 0x824C1750, {sp + 0x360, ValueNode(c, b, map, node)});
    Call(c, b, sub_82126B38, 0x824C1764, {resource + 0xC4, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x360, 0x824C1774);
  }
  node = find(0x82066C54, 0x220, 0x824C1780, 0x824C1790, 0x824C17A8);
  if (node) {
    Call(c, b, sub_82496130, 0x824C1808, {sp + 0x3C0, ValueNode(c, b, map, node)});
    Call(c, b, sub_82184F78, 0x824C1818, {sp + 0x380, self + 0xC8, c.r3.u32});
    Call(c, b, sub_82126B38, 0x824C182C, {resource + 0xA8, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x380, 0x824C183C);
    Release(c, b, sp + 0x3C0, 0x824C184C);
  }
  node = find(0x82066C68, 0xA0, 0x824C1858, 0x824C1868, 0x824C1880);
  if (node) {
    Call(c, b, sub_825FA4F8, 0x824C190C, {CStr(b, ValueNode(c, b, map, node), 8)});
    image.rows = c.r3.u32;
  } else
    image.rows = 1;
  node = find(0x82066C74, 0xC0, 0x824C1924, 0x824C1934, 0x824C194C);
  if (node) {
    Call(c, b, sub_825FA4F8, 0x824C19C8, {CStr(b, ValueNode(c, b, map, node), 8)});
    image.columns = c.r3.u32;
  } else
    image.columns = 1;
  node = find(0x82066C80, 0x100, 0x824C19E0, 0x824C19F0, 0x824C1A08);
  uint32_t type = 0;
  if (node) {
    const uint32_t text = CStr(b, ValueNode(c, b, map, node), 8);
    Call(c, b, sub_82601FF0, 0x824C1A8C, {text, 0x82066C8C});
    if (c.r3.s32) {
      Call(c, b, sub_82601FF0, 0x824C1B74, {text, 0x82066C98});
      if (c.r3.s32 == 0)
        type = 1;
      else {
        Call(c, b, sub_82601FF0, 0x824C1B90, {text, 0x82066CA4});
        if (c.r3.s32 == 0)
          type = 3;
        else {
          Call(c, b, sub_82601FF0, 0x824C1BAC, {text, 0x82066CB0});
          if (c.r3.s32 == 0)
            type = 2;
          else {
            ErrorText(c, b, self, sp + 0x140, 0x82066CC4, 0x824C1BC8, 0x824C1BD4, 0x824C1BE4);
            c.r3.u64 = 0;
            return;
          }
        }
      }
    }
  }
  image.animation.type = type;
  if (type) {
    const int32_t maximum = std::max(int32_t(image.rows), int32_t(image.columns));
    uint32_t begin = 0, end = 0;
    node = find(0x82066CDC, 0x180, 0x824C1AD4, 0x824C1AE4, 0x824C1AFC);
    if (node) {
      Call(c, b, sub_825FA4F8, 0x824C1BFC, {CStr(b, ValueNode(c, b, map, node), 8)});
      image.animation.delay = c.r3.u32;
    }
    node = find(0x82066CF4, 0x1C0, 0x824C1C0C, 0x824C1C1C, 0x824C1C34);
    if (node) {
      Call(c, b, sub_825FA4F8, 0x824C1CB0, {CStr(b, ValueNode(c, b, map, node), 8)});
      begin = c.r3.u32;
    }
    node = find(0x82066D0C, 0x200, 0x824C1CC0, 0x824C1CD0, 0x824C1CE8);
    if (node) {
      Call(c, b, sub_825FA4F8, 0x824C1D64, {CStr(b, ValueNode(c, b, map, node), 8)});
      end = c.r3.u32;
    }
    node = find(0x82066D20, 0x240, 0x824C1D74, 0x824C1D84, 0x824C1D9C);
    if (node)
      Call(c, b, sub_824C01B8, 0x824C1DF8, {ValueNode(c, b, map, node), resource + 0x100});
    node = find(0x82066D3C, 0x280, 0x824C1E04, 0x824C1E14, 0x824C1E2C);
    if (node)
      Call(c, b, sub_824C01B8, 0x824C1E88, {ValueNode(c, b, map, node), resource + 0x118});
    Call(c, b, sub_824AD3B0, 0x824C1E9C, {resource + 0xF4, uint32_t(maximum), begin, end});
  }
  c.r3.u64 = 1;
}
void Native_824C7100(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_824C30D8, 0x824C7120, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x824C7130, {self});
  c.r3.u64 = self;
}
#endif
} // namespace
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b020, P, resource_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly,  \
                               O, R)
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b020, P, resource_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,        \
                               noOutputs, NoRanges)
#endif
LEAF(824943B0, true, True, r3out, NoRanges, Identity)
LEAF(824BD588, true, Nothing, r3out, NoRanges, Identity)
SNAP(824BD558, true, Dispatch<0x30>)
SNAP(824BD568, true, Dispatch<0x38>)
SNAP(824BD578, true, Dispatch<0x34>)
SNAP(824BD598, false, Native_824BD598)
SNAP(824BD7C8, true, Native_824BD7C8)
SNAP(824BE1B0, true, Native_824BE1B0)
SNAP(824BEBE0, false, Native_824BEBE0)
SNAP(824BEE48, false, LoadMask<true>)
SNAP(824BF168, false, LoadMask<false>)
SNAP(824BF438, true, Native_824BF438)
SNAP(824BFB70, true, GetResource<0>)
SNAP(824BFD18, true, GetResource<1>)
SNAP(824BFE90, true, GetResource<2>)
SNAP(824C0000, false, Native_824C0000)
SNAP(824C00C8, false, Native_824C00C8)
SNAP(824C0248, true, Native_824C0248)
SNAP(824C04E8, false, Native_824C04E8)
SNAP(824C0580, true, Native_824C0580)
SNAP(824C2B08, true, Native_824C2B08)
SNAP(824C30D8, false, Native_824C30D8)
SNAP(824C3340, true, Native_824C3340)
SNAP(824C3628, true, Native_824C3628)
SNAP(824C3B00, true, Native_824C3B00)
SNAP(824C3DC0, true, Native_824C3DC0)
SNAP(824C7100, false, Native_824C7100)
SNAP(824BF628, true, Native_824BF628)
SNAP(824C0C50, true, Native_824C0C50)
SNAP(824C2368, true, Native_824C2368)
SNAP(824BE4E8, false, Native_824BE4E8)
SNAP(824C1018, true, Native_824C1018)
#undef LEAF
#undef SNAP
