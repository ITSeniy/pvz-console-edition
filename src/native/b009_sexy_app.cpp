// B009. Xbox SexyApp translations, exact T18 instruction manifest.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/SexyApp.h"
#include <array>
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#include "native/guest_call.h"
PVZ_NATIVE_BATCH(b009)
REX_EXTERN(sub_82125658);
REX_EXTERN(sub_82125760);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_82125D60);
REX_EXTERN(sub_82125E30);
REX_EXTERN(sub_821263C8);
REX_EXTERN(sub_821264E0);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82126B38);
REX_EXTERN(sub_82128DB0);
REX_EXTERN(sub_821711C0);
REX_EXTERN(sub_82171298);
REX_EXTERN(sub_82184F78);
REX_EXTERN(sub_82185040);
REX_EXTERN(sub_822CA5E0);
REX_EXTERN(sub_822CAD20);
REX_EXTERN(sub_82474E58);
REX_EXTERN(sub_824750B8);
REX_EXTERN(sub_82478470);
REX_EXTERN(sub_8247A2B0);
REX_EXTERN(sub_8247A5E0);
REX_EXTERN(sub_8247B448);
REX_EXTERN(sub_8247FFC0);
REX_EXTERN(sub_82482018);
REX_EXTERN(sub_824846D0);
REX_EXTERN(sub_82485030);
REX_EXTERN(sub_82489648);
REX_EXTERN(sub_8248C210);
REX_EXTERN(sub_8248ED40);
REX_EXTERN(sub_8248ED90);
REX_EXTERN(sub_82490248);
REX_EXTERN(sub_82490B90);
REX_EXTERN(sub_82490D68);
REX_EXTERN(sub_82494370);
REX_EXTERN(sub_82495870);
REX_EXTERN(sub_82496278);
REX_EXTERN(sub_82497698);
REX_EXTERN(sub_82498120);
REX_EXTERN(sub_824981A8);
REX_EXTERN(sub_824AABD0);
REX_EXTERN(sub_824B5F28);
REX_EXTERN(sub_824B5F78);
REX_EXTERN(sub_824B5F98);
REX_EXTERN(sub_824B5FD8);
REX_EXTERN(sub_824C3F78);
REX_EXTERN(sub_824C4988);
REX_EXTERN(sub_824DE980);
REX_EXTERN(sub_824DEA00);
REX_EXTERN(sub_824DEA38);
REX_EXTERN(sub_824DEA78);
REX_EXTERN(sub_824DEAF0);
REX_EXTERN(sub_824DEAF8);
REX_EXTERN(sub_824DEB00);
REX_EXTERN(sub_824DEB38);
REX_EXTERN(sub_824DEBE0);
REX_EXTERN(sub_824DEE48);
REX_EXTERN(sub_824DEEF8);
REX_EXTERN(sub_824DF728);
REX_EXTERN(sub_824DFAC8);
REX_EXTERN(sub_824DFF38);
REX_EXTERN(sub_824E0338);
REX_EXTERN(sub_824E0660);
REX_EXTERN(sub_824E0A18);
REX_EXTERN(sub_824E16E0);
REX_EXTERN(sub_824E1A30);
REX_EXTERN(sub_824E22E8);
REX_EXTERN(sub_824E2848);
REX_EXTERN(sub_824E2CC0);
REX_EXTERN(sub_824E2D70);
REX_EXTERN(sub_82583100);
REX_EXTERN(sub_82583130);
REX_EXTERN(sub_82583138);
REX_EXTERN(sub_82583148);
REX_EXTERN(sub_82583218);
REX_EXTERN(sub_82583258);
REX_EXTERN(sub_82583918);
REX_EXTERN(sub_82583EC8);
REX_EXTERN(sub_82585860);
REX_EXTERN(sub_825864E0);
REX_EXTERN(sub_82587AB8);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825DDD38);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9600);
REX_EXTERN(sub_825F9840);
REX_EXTERN(sub_825F9A88);
REX_EXTERN(sub_825FA680);
REX_EXTERN(sub_825FA740);
REX_EXTERN(sub_825FAC18);
REX_EXTERN(sub_825FB180);
REX_EXTERN(sub_825FB658);
REX_EXTERN(sub_825FCDE0);
REX_EXTERN(sub_825FD548);
REX_EXTERN(sub_82607318);
REX_EXTERN(sub_82616108);
REX_EXTERN(sub_82616160);
#endif
namespace {
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const std::array r3out{pvz::native::RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
auto& A(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<pvz::xbox::SexyApp*>(b + p);
}
uint32_t CStr(uint8_t* b, uint32_t p) {
  auto& s = *reinterpret_cast<pvz::xbox::DataString*>(b + p);
  return uint32_t(s.capacity) < 16 ? p + 4 : pvz::guest::Read(b, p + 4);
}
void Flag(PPCContext& c, uint8_t* b) {
  c.r3.u64 = A(b, c.r3.u32).flag_3C8;
}
void Nothing(PPCContext&, uint8_t*) {}
#ifndef PVZ_BATCH_SYNTHETIC_TEST
using pvz::native::Call;
using pvz::native::Frame;
void V(PPCContext& c, uint8_t* b, uint32_t self, uint32_t slot, uint32_t lr,
       std::initializer_list<uint32_t> args) {
  pvz::native::Args(c, args);
  pvz::native::Virtual(c, b, self, slot, lr);
}
void Release(PPCContext& c, uint8_t* b, uint32_t p, uint32_t lr) {
  Call(c, b, sub_821269C0, lr, {p, 1, 0});
}
void Native_824DE980(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  if (A(b, self).disabled) {
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_825F9600, 0x824DE9B0, {c.r1.u32 + 0x50});
  const uint32_t last = A(b, self).activity_time;
  c.r3.u64 = !last || !A(b, self).flag_5DA || uint32_t(pvz::guest::Read(b, c.r1.u32 + 0x50) - last) > 600000;
}
void Native_824DEA00(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_825F9600, 0x824DEA1C, {c.r1.u32 + 0x50});
  A(b, self).activity_time = pvz::guest::Read(b, c.r1.u32 + 0x50);
}
void Native_824DEA38(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  Call(c, b, sub_824750B8, 0x824DEA50, {self});
  if (A(b, self).flag_489)
    A(b, self).quitting = 1;
}
void Native_824DEA78(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  if (A(b, self).quitting)
    return;
  if (A(b, self).flag_8E8) {
    Call(c, b, sub_82583130, 0x824DEAB4, {uint32_t(A(b, self).backend), 1, 1});
    if (!c.r3.u8)
      return;
  }
  Call(c, b, sub_82494370, 0x824DEAC0, {});
  if ((c.r3.u32 & 1) == 0)
    Call(c, b, sub_82583138, 0x824DEADC, {uint32_t(A(b, self).backend)});
}
void Native_824DEB00(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  Call(c, b, sub_8247FFC0, 0x824DEB18, {self});
  Call(c, b, sub_82583148, 0x824DEB20, {uint32_t(A(b, self).backend)});
}
void Native_824DEB38(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_824AABD0, 0x824DEB7C, {0x820699D4, CStr(b, self + 0x84)});
  Call(c, b, sub_824AABD0, 0x824DEB88, {0x820699E4, uint32_t(A(b, self).identifier)});
  Call(c, b, sub_824AABD0, 0x824DEBAC, {0x820699F4, CStr(b, self + 0x878)});
  Call(c, b, sub_82482018, 0x824DEBB4, {self});
  A(b, self).runs = uint32_t(A(b, self).runs) + 1;
}
void SetVtables(uint8_t* b, uint32_t self) {
  auto& a = A(b, self);
  a.vtable = 0x8206A4E4;
  a.interface_4 = 0x8206A4D8;
  a.interface_8 = 0x8206A4C8;
  a.interface_C = 0x8206A494;
}
void Native_824DEBE0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  pvz::guest::Write(b, c.r1.u32 + 0x84, self);
  SetVtables(b, self);
  const uint32_t backend = A(b, self).backend;
  if (backend)
    V(c, b, backend, 0, 0x824DEC50, {backend, 1});
  constexpr uint32_t offsets[]{0x8CC, 0x8B0, 0x894, 0x878, 0x850, 0x830, 0x814};
  for (uint32_t i = 0; i < 7; ++i)
    Release(c, b, self + offsets[i], 0x824DEC60 + i * 0x10);
  Call(c, b, sub_824846D0, 0x824DECC8, {self});
}
void Native_824DEE48(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x90);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82583218, 0x824DEE70, {sp + 0x50, uint32_t(A(b, self).backend)});
  V(c, b, self, 0x9C, 0x824DEE8C, {self, c.r3.u32, 1});
  Release(c, b, sp + 0x50, 0x824DEE9C);
  V(c, b, self, 0xB0, 0x824DEEB0, {self});
}
void Native_824DEEF8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0xD0);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0xE4, self);
  Call(c, b, sub_82485030, 0x824DEF14, {self});
  SetVtables(b, self);
  constexpr uint32_t offsets[]{0x814, 0x830, 0x850, 0x878, 0x894, 0x8B0, 0x8CC};
  constexpr uint32_t lrs[]{0x824DEF54, 0x824DEF64, 0x824DEF7C, 0x824DEF94,
                           0x824DEFA4, 0x824DEFB4, 0x824DEFC4};
  for (uint32_t i = 0; i < 7; ++i) {
    if (i == 2 || i == 3)
      pvz::guest::Write(b, sp + 0x50, self + offsets[i]);
    Call(c, b, sub_821269C0, lrs[i], {self + offsets[i], 0, 0});
  }
  pvz::guest::Write(b, 0x828A39A4, self);
  auto& a = A(b, self);
  a.field_8EC = 0;
  a.runs = 0;
  a.flag_8F4 = 0;
  a.flag_8E8 = 0;
  a.flag_8E9 = 0;
  a.field_84C = 0;
  Call(c, b, sub_821263C8, 0x824DF000, {self + 0x850, 0x820697B8, 6});
  a.quitting = 0;
  a.disabled = 0;
  a.activity_time = 0;
  Call(c, b, sub_821263C8, 0x824DF020, {self + 0x5E8, 0x820697C0, 6});
  Call(c, b, sub_82185040, 0x824DF030, {sp + 0x70, self + 0x5E8, 0x820697C8});
  Call(c, b, sub_82126B38, 0x824DF044, {self + 0x604, c.r3.u32, 0, UINT32_MAX});
  Release(c, b, sp + 0x70, 0x824DF054);
  Call(c, b, sub_821263C8, 0x824DF064, {self + 0x4C, 0x820697D0, 6});
  Call(c, b, sub_821263C8, 0x824DF074, {self + 0x68, 0x820697D8, 12});
  Call(c, b, sub_825DDB78, 0x824DF07C, {0x57C});
  pvz::guest::Write(b, sp + 0x50, c.r3.u32);
  if (c.r3.u32)
    Call(c, b, sub_82583258, 0x824DF08C, {});
  a.backend = c.r3.u32;
  a.flag_168 = 0;
  b[sp + 0x58] = 0;
  Call(c, b, sub_825FCDE0, 0x824DF0B0, {sp + 0x59, 0, 8});
  Call(c, b, sub_825FB180, 0x824DF0C4, {sp + 0x58, pvz::guest::Read(b, 0x827D3614), 8});
  Call(c, b, sub_825FD548, 0x824DF0CC, {sp + 0x58});
  a.identifier = c.r3.u32;
  if (c.r3.s32 != 0) {
    const uint32_t text = pvz::guest::Read(b, 0x827D3614) + 8;
    uint32_t length = 0;
    while (b[text + length])
      ++length;
    Call(c, b, sub_821263C8, 0x824DF108, {self + 0x878, text, length});
  }
  c.r3.u64 = self;
}
void Native_824DF728(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, profile = c.r4.u32, path = c.r5.u32;
  Frame f(c, b, 0x1F0);
  const uint32_t sp = c.r1.u32;
  if (A(b, self).skip_profile) {
    c.r3.u64 = 1;
    return;
  }
  Call(c, b, sub_82185040, 0x824DF768, {sp + 0x190, path, 0x820698F8});
  Call(c, b, sub_825FA680, 0x824DF788, {CStr(b, c.r3.u32), 0x820698F4});
  const uint32_t file = c.r3.u32;
  Release(c, b, sp + 0x190, 0x824DF79C);
  if (!file) {
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_825FAC18, 0x824DF7C0, {sp + 0x110, 1, 0x18, file});
  b[sp + 0x128] = 0;
  Call(c, b, sub_825FA740, 0x824DF7D0, {file});
  Call(c, b, sub_824B5F78, 0x824DF7D8, {profile});
  Call(c, b, sub_825DDD38, 0x824DF7E0, {c.r3.u32 + 4});
  const uint32_t data = c.r3.u32;
  b[sp + 0x58] = 0;
  Call(c, b, sub_825FCDE0, 0x824DF7F8, {sp + 0x59, 0, 8});
  Call(c, b, sub_825FB180, 0x824DF80C, {sp + 0x58, pvz::guest::Read(b, 0x827D3618), 8});
  Call(c, b, sub_825FD548, 0x824DF814, {sp + 0x58});
  const uint32_t key = c.r3.u32;
  for (uint32_t j = 0; j < 4; ++j)
    b[data + j] = uint8_t(key >> (8 * j));
  uint32_t length = 4;
  Call(c, b, sub_824B5F28, 0x824DF840, {profile});
  for (;;) {
    Call(c, b, sub_824B5F98, 0x824DF888, {profile});
    if (c.r3.u8)
      break;
    Call(c, b, sub_824B5FD8, 0x824DF84C, {profile});
    b[sp + 0x50] = c.r3.u8;
    Call(c, b, sub_825FAC18, 0x824DF864, {sp + 0x50, 1, 1, file});
    Call(c, b, sub_825F9A88, 0x824DF86C, {b[sp + 0x50]});
    if (c.r3.s32 == 0)
      b[data + length++] = b[sp + 0x50];
  }
  Call(c, b, sub_821264E0, 0x824DF89C, {sp + 0x170, 0x82069900});
  Call(c, b, sub_82585860, 0x824DF8A8, {sp + 0xF0, sp + 0x170});
  Release(c, b, sp + 0x170, 0x824DF8B8);
  Call(c, b, sub_821264E0, 0x824DF8C4, {sp + 0x130, 0x8206991C});
  Call(c, b, sub_82585860, 0x824DF8D0, {sp + 0x70, sp + 0x130});
  Release(c, b, sp + 0x130, 0x824DF8E0);
  Call(c, b, sub_82587AB8, 0x824DF8F4, {sp + 0x90, data, length, 0x5E});
  Call(c, b, sub_825F8F50, 0x824DF8FC, {data});
  Call(c, b, sub_821264E0, 0x824DF908, {sp + 0x150, sp + 0x110});
  Call(c, b, sub_82585860, 0x824DF914, {sp + 0xD0, sp + 0x150});
  Release(c, b, sp + 0x150, 0x824DF924);
  Call(c, b, sub_825864E0, 0x824DF938, {sp + 0xB0, sp + 0xD0, sp + 0x70, sp + 0xF0});
  Call(c, b, sub_82583EC8, 0x824DF944, {sp + 0xB0, sp + 0x90});
  const uint64_t result = c.r3.u64;
  constexpr uint32_t objects[]{0xB0, 0xD0, 0x90, 0x70, 0xF0};
  for (uint32_t i = 0; i < 5; ++i)
    Call(c, b, sub_82583918, 0x824DF950 + i * 8, {sp + objects[i]});
  c.r3.u64 = result;
}
void Native_824DFAC8(PPCContext& c, uint8_t* b) {
  const uint32_t result = c.r3.u32, self = c.r4.u32;
  Frame f(c, b, 0x250);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x264, result);
  pvz::guest::Write(b, sp + 0x50, uint32_t(0));
  Call(c, b, sub_825FB658, 0x824DFB04, {sp + 0x60, 0x82069920, uint32_t(A(b, self).field_8EC)});
  Call(c, b, sub_82497698, 0x824DFB14, {sp + 0x170, 0x8206993C, uint32_t(A(b, self).identifier)});
  const uint32_t identifier = c.r3.u32;
  Call(c, b, sub_821264E0, 0x824DFB24, {sp + 0x130, sp + 0x60});
  const uint32_t counter = c.r3.u32;
  Call(c, b, sub_8247B448, 0x824DFB34, {sp + 0xF0, self});
  Call(c, b, sub_82185040, 0x824DFB44, {sp + 0xB0, c.r3.u32, 0x82069950});
  Call(c, b, sub_82184F78, 0x824DFB54, {sp + 0x90, c.r3.u32, counter});
  Call(c, b, sub_82185040, 0x824DFB64, {sp + 0x70, c.r3.u32, 0x8206994C});
  Call(c, b, sub_82185040, 0x824DFB74, {sp + 0x110, c.r3.u32, 0x82069940});
  Call(c, b, sub_82184F78, 0x824DFB84, {sp + 0x1D0, c.r3.u32, identifier});
  Call(c, b, sub_82185040, 0x824DFB94, {sp + 0xD0, c.r3.u32, 0x82069938});
  Call(c, b, sub_82185040, 0x824DFBA4, {sp + 0x150, c.r3.u32, 0x82069928});
  Call(c, b, sub_82184F78, 0x824DFBB4, {sp + 0x190, c.r3.u32, self + 0x878});
  Call(c, b, sub_82185040, 0x824DFBC4, {result, c.r3.u32, 0x82069924});
  pvz::guest::Write(b, sp + 0x50, uint32_t(1));
  constexpr uint32_t temps[]{0x190, 0x150, 0xD0, 0x1D0, 0x110, 0x70, 0x90, 0xB0, 0xF0, 0x130, 0x170};
  for (uint32_t i = 0; i < 11; ++i)
    Release(c, b, sp + temps[i], 0x824DFBDC + i * 0x10);
  if (uint32_t(A(b, self).build.length)) {
    Call(c, b, sub_821711C0, 0x824DFC98, {sp + 0x1F0, 0x82069964, self + 0x814});
    Call(c, b, sub_82185040, 0x824DFCA8, {sp + 0x1B0, c.r3.u32, 0x82069960});
    Call(c, b, sub_82171298, 0x824DFCBC, {result, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x1B0, 0x824DFCCC);
    Release(c, b, sp + 0x1F0, 0x824DFCDC);
  }
  c.r3.u64 = result;
}
void Native_824DFF38(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x200);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82474E58, 0x824DFF50, {self});
  Call(c, b, sub_821264E0, 0x824DFF64, {sp + 0xF0, 0x820699A0});
  Call(c, b, sub_8247A2B0, 0x824DFF74, {self, sp + 0xF0, 0});
  const uint8_t enabled = c.r3.u8;
  Release(c, b, sp + 0xF0, 0x824DFF88);
  if (enabled) {
    A(b, self).flag_8E8 = 1;
    A(b, self).flag_8E9 = 1;
  }
  Call(c, b, sub_821264E0, 0x824DFFA8, {sp + 0xD0, 0x820699A8});
  Call(c, b, sub_82495870, 0x824DFFB8, {sp + 0x190, self + 0x84});
  Call(c, b, sub_8247A5E0, 0x824DFFCC, {sp + 0x150, self, sp + 0xD0, c.r3.u32});
  Call(c, b, sub_82496278, 0x824DFFD8, {sp + 0x110, c.r3.u32});
  Call(c, b, sub_82126B38, 0x824DFFF0, {self + 0x84, c.r3.u32, 0, UINT32_MAX});
  Release(c, b, sp + 0x110, 0x824E0000);
  Call(c, b, sub_82125760, 0x824E0010, {sp + 0x150, 1, 0});
  Call(c, b, sub_82125760, 0x824E0020, {sp + 0x190, 1, 0});
  Release(c, b, sp + 0xD0, 0x824E0030);
  Call(c, b, sub_821264E0, 0x824E003C, {sp + 0x90, 0x820699B4});
  Call(c, b, sub_8247A2B0, 0x824E004C, {self, sp + 0x90, A(b, self).flag_3B3});
  A(b, self).flag_3B3 = c.r3.u8;
  Release(c, b, sp + 0x90, 0x824E0060);
  Call(c, b, sub_82125658, 0x824E006C, {sp + 0x70, 0x820699C4});
  Call(c, b, sub_821264E0, 0x824E0078, {sp + 0xB0, 0x820699C8});
  Call(c, b, sub_8247A5E0, 0x824E008C, {sp + 0x50, self, sp + 0xB0, sp + 0x70});
  Release(c, b, sp + 0xB0, 0x824E009C);
  Call(c, b, sub_82125760, 0x824E00AC, {sp + 0x70, 1, 0});
  if (pvz::guest::Read(b, sp + 0x64)) {
    Call(c, b, sub_82495870, 0x824E00C4, {sp + 0x1B0, self + 0x434});
    const uint32_t suffix = c.r3.u32;
    Call(c, b, sub_82125D60, 0x824E00D8, {sp + 0x170, sp + 0x50, 0x820699D0});
    Call(c, b, sub_82125E30, 0x824E00E8, {sp + 0x130, c.r3.u32, suffix});
    Call(c, b, sub_821257D8, 0x824E00FC, {self + 0xA0, c.r3.u32, 0, UINT32_MAX});
    Call(c, b, sub_82125760, 0x824E010C, {sp + 0x130, 1, 0});
    Call(c, b, sub_82125760, 0x824E011C, {sp + 0x170, 1, 0});
    Call(c, b, sub_82125760, 0x824E012C, {sp + 0x1B0, 1, 0});
  }
  Call(c, b, sub_82583100, 0x824E0134, {uint32_t(A(b, self).backend)});
  Call(c, b, sub_82125760, 0x824E0144, {sp + 0x50, 1, 0});
}
void Native_824E0338(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, map = c.r4.u32;
  Frame f(c, b, 0x220);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_821264E0, 0x824E0364, {sp + 0xC0, 0x82069970});
  Call(c, b, sub_82489648, 0x824E0374, {sp + 0x180, sp + 0xC0, self + 0x894});
  Call(c, b, sub_824E22E8, 0x824E0384, {sp + 0x50, map, c.r3.u32});
  Release(c, b, sp + 0x19C, 0x824E0394);
  Release(c, b, sp + 0x180, 0x824E03A4);
  Release(c, b, sp + 0xC0, 0x824E03B4);
  Call(c, b, sub_821264E0, 0x824E03C0, {sp + 0xA0, 0x82069980});
  Call(c, b, sub_82497698, 0x824E03D0, {sp + 0xE0, 0x8206997C, uint32_t(A(b, self).identifier)});
  Call(c, b, sub_82489648, 0x824E03E0, {sp + 0x100, sp + 0xA0, c.r3.u32});
  Call(c, b, sub_824E22E8, 0x824E03F0, {sp + 0x50, map, c.r3.u32});
  Release(c, b, sp + 0x11C, 0x824E0400);
  Release(c, b, sp + 0x100, 0x824E0410);
  Release(c, b, sp + 0xE0, 0x824E0420);
  Release(c, b, sp + 0xA0, 0x824E0430);
  Call(c, b, sub_821264E0, 0x824E043C, {sp + 0x80, 0x8206998C});
  Call(c, b, sub_82489648, 0x824E044C, {sp + 0x140, sp + 0x80, self + 0x878});
  Call(c, b, sub_824E22E8, 0x824E045C, {sp + 0x50, map, c.r3.u32});
  Release(c, b, sp + 0x15C, 0x824E046C);
  Release(c, b, sp + 0x140, 0x824E047C);
  Release(c, b, sp + 0x80, 0x824E048C);
  Call(c, b, sub_821264E0, 0x824E0498, {sp + 0x60, 0x82069998});
  Call(c, b, sub_82489648, 0x824E04A8, {sp + 0x1C0, sp + 0x60, self + 0x814});
  Call(c, b, sub_824E22E8, 0x824E04B8, {sp + 0x50, map, c.r3.u32});
  Release(c, b, sp + 0x1DC, 0x824E04C8);
  Release(c, b, sp + 0x1C0, 0x824E04D8);
  Release(c, b, sp + 0x60, 0x824E04E8);
}
void Native_824E0660(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, path = c.r4.u32, replacement = c.r5.u32;
  Frame f(c, b, 0x13A0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82490D68, 0x824E06A8, {sp + 0x110, CStr(b, path), 1, 0x40, 1});
  if (!pvz::guest::Read(b, sp + 0x168)) {
    Call(c, b, sub_8248ED40, 0x824E06BC, {sp + 0x110});
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_82616160, 0x824E06DC, {0x82069810, sp + 0x230});
  const uint32_t search = c.r3.u32;
  if (search) {
    do {
      Call(c, b, sub_821264E0, 0x824E06F0, {sp + 0xD0, 0x82069820});
      Call(c, b, sub_82185040, 0x824E0700, {sp + 0x70, c.r3.u32, sp + 0x25C});
      Release(c, b, sp + 0xD0, 0x824E0710);
      Call(c, b, sub_822CAD20, 0x824E0728, {CStr(b, sp + 0x70)});
      Release(c, b, sp + 0x70, 0x824E0738);
      Call(c, b, sub_82616108, 0x824E0744, {search, sp + 0x230});
    } while (c.r3.s32 != 0);
    Call(c, b, sub_822CA5E0, 0x824E0754, {search});
  }
  Call(c, b, sub_82607318, 0x824E075C, {0x82069828});
  Call(c, b, sub_825F9840, 0x824E0760, {});
  const int32_t random = c.r3.s32;
  Call(c, b, sub_82497698, 0x824E0780, {sp + 0x50, 0x82069830, uint32_t(random % 10000)});
  Call(c, b, sub_82490D68, 0x824E07A8, {sp + 0x1A0, CStr(b, sp + 0x50), 2, 0x40, 1});
  if (!pvz::guest::Read(b, sp + 0x1F8)) {
    Call(c, b, sub_8248ED40, 0x824E07BC, {sp + 0x1A0});
    Release(c, b, sp + 0x50, 0x824E07CC);
    Call(c, b, sub_8248ED40, 0x824E07D8, {sp + 0x110});
    c.r3.u64 = 0;
    return;
  }
  auto streamBase = [&] { return sp + 0x110 + pvz::guest::Read(b, pvz::guest::Read(b, sp + 0x110) + 4); };
  while (!(pvz::guest::Read(b, streamBase() + 8) & 1)) {
    Call(c, b, sub_8248C210, 0x824E0808, {streamBase(), 10});
    Call(c, b, sub_824E2848, 0x824E081C, {sp + 0x110, sp + 0x370, 0x1000, c.r3.u32});
    Call(c, b, sub_821264E0, 0x824E0828, {sp + 0xB0, sp + 0x370});
    Call(c, b, sub_824981A8, 0x824E0838, {sp + 0x90, sp + 0xB0, replacement});
    Release(c, b, sp + 0xB0, 0x824E0848);
    Call(c, b, sub_82490248, 0x824E0864, {sp + 0x1A8, CStr(b, sp + 0x90)});
    const uint32_t output = c.r3.u32;
    Call(c, b, sub_82490B90, 0x824E0870, {output, 10});
    Call(c, b, sub_8248ED90, 0x824E0878, {output});
    Release(c, b, sp + 0x90, 0x824E0888);
  }
  Call(c, b, sub_82498120, 0x824E08AC, {sp + 0xF0, sp + 0x50});
  V(c, b, self, 0x9C, 0x824E08C8, {self, c.r3.u32, 0});
  const uint64_t result = c.r3.u64;
  Release(c, b, sp + 0xF0, 0x824E08DC);
  Call(c, b, sub_8248ED40, 0x824E08E4, {sp + 0x1A0});
  Release(c, b, sp + 0x50, 0x824E08F4);
  Call(c, b, sub_8248ED40, 0x824E07D8, {sp + 0x110});
  c.r3.u64 = result;
}
void Native_824E0A18(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, input = c.r4.u32;
  Frame f(c, b, 0x670);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x68C, input);
  Call(c, b, sub_824C4988, 0x824E0A44, {sp + 0x70, sp + 0x5C, sp + 0x5D});
  struct Row {
    uint32_t name, nameSP, value, pairSP, site;
  };
  constexpr Row rows[]{{0x82069844, 0x230, 0x850, 0x3B0, 0x824E0A54},
                       {0x82069848, 0x1D0, 0x84, 0x430, 0x824E0AB0},
                       {0x82069854, 0x270, 0x434, 0x530, 0x824E0B0C},
                       {0x8206985C, 0x150, 0x830, 0x4B0, 0x824E0B68},
                       {0x82069868, 0x250, 0x814, 0x5B0, 0x824E0BC4}};
  for (const auto& r : rows) {
    Call(c, b, sub_821264E0, r.site + 4, {sp + r.nameSP, r.name});
    Call(c, b, sub_82489648, r.site + 0x14, {sp + r.pairSP, sp + r.nameSP, self + r.value});
    Call(c, b, sub_824E22E8, r.site + 0x24, {sp + 0x50, sp + 0x70, c.r3.u32});
    Release(c, b, sp + r.pairSP + 0x1C, r.site + 0x34);
    Release(c, b, sp + r.pairSP, r.site + 0x44);
    Release(c, b, sp + r.nameSP, r.site + 0x54);
  }
  struct Number {
    uint32_t name, nameSP, formatSP, pairSP, value, site;
  };
  const Number numbers[]{{0x82069874, 0x190, 0x370, 0x3F0, uint32_t(A(b, self).field_84C), 0x824E0C20},
                         {0x82069884, 0x210, 0x390, 0x470, uint32_t(A(b, self).field_8EC), 0x824E0C9C},
                         {0x82069894, 0x110, 0x330, 0x4F0, uint32_t(A(b, self).runs), 0x824E0D18}};
  for (const auto& r : numbers) {
    Call(c, b, sub_821264E0, r.site + 4, {sp + r.nameSP, r.name});
    Call(c, b, sub_82497698, r.site + 0x14, {sp + r.formatSP, r.name - 4, r.value});
    Call(c, b, sub_82489648, r.site + 0x24, {sp + r.pairSP, sp + r.nameSP, c.r3.u32});
    Call(c, b, sub_824E22E8, r.site + 0x34, {sp + 0x50, sp + 0x70, c.r3.u32});
    Release(c, b, sp + r.pairSP + 0x1C, r.site + 0x44);
    Release(c, b, sp + r.pairSP, r.site + 0x54);
    Release(c, b, sp + r.formatSP, r.site + 0x64);
    Release(c, b, sp + r.nameSP, r.site + 0x74);
  }
  Call(c, b, sub_821264E0, 0x824E0DA8, {sp + 0x170, A(b, self).flag_8F4 ? 0x820698A4u : 0x820698A8u});
  Call(c, b, sub_821264E0, 0x824E0DB4, {sp + 0x130, 0x820698AC});
  Call(c, b, sub_82489648, 0x824E0DC4, {sp + 0x570, sp + 0x130, sp + 0x170});
  Call(c, b, sub_824E22E8, 0x824E0DD4, {sp + 0x50, sp + 0x70, c.r3.u32});
  Release(c, b, sp + 0x58C, 0x824E0DE4);
  Release(c, b, sp + 0x570, 0x824E0DF4);
  Release(c, b, sp + 0x130, 0x824E0E04);
  Release(c, b, sp + 0x170, 0x824E0E14);
  Call(c, b, sub_821269C0, 0x824E0E24, {sp + 0x90, 0, 0});
  pvz::guest::Write(b, sp + 0x50, pvz::guest::Read(b, input));
  pvz::guest::Write(b, sp + 0x54, pvz::guest::Read(b, pvz::guest::Read(b, input + 0x18)));
  for (;;) {
    const uint32_t proxy = pvz::guest::Read(b, sp + 0x50), node = pvz::guest::Read(b, sp + 0x54);
    if (!proxy || proxy != pvz::guest::Read(b, input))
      ppc_trap(c, b, 22);
    if (node == pvz::guest::Read(b, input + 0x18))
      break;
    if (!proxy)
      ppc_trap(c, b, 22);
    if (node == pvz::guest::Read(b, pvz::guest::Read(b, proxy) + 0x18))
      ppc_trap(c, b, 22);
    const uint32_t pair = node + 0xC;
    pvz::guest::Write(b, sp + 0x60, pair);
    Call(c, b, sub_82128DB0, 0x824E0E90, {sp + 0xB0, pair});
    if (!proxy)
      ppc_trap(c, b, 22);
    if (node == pvz::guest::Read(b, pvz::guest::Read(b, proxy) + 0x18))
      ppc_trap(c, b, 22);
    pvz::guest::Write(b, sp + 0x60, pair);
    Call(c, b, sub_82128DB0, 0x824E0EC0, {sp + 0xD0, pair + 0x1C});
    Call(c, b, sub_82497698, 0x824E0ED0, {sp + 0x350, 0x820698B8, pvz::guest::Read(b, sp + 0xE4)});
    const uint32_t length = c.r3.u32;
    Call(c, b, sub_82497698, 0x824E0EE4, {sp + 0x310, 0x820698C4, pvz::guest::Read(b, sp + 0xC4)});
    Call(c, b, sub_82184F78, 0x824E0EF4, {sp + 0x2D0, c.r3.u32, sp + 0xB0});
    Call(c, b, sub_82185040, 0x824E0F04, {sp + 0x2B0, c.r3.u32, 0x820698C0});
    Call(c, b, sub_82184F78, 0x824E0F14, {sp + 0x290, c.r3.u32, length});
    Call(c, b, sub_82184F78, 0x824E0F24, {sp + 0x2F0, c.r3.u32, sp + 0xD0});
    Call(c, b, sub_82171298, 0x824E0F38, {sp + 0x90, c.r3.u32, 0, UINT32_MAX});
    constexpr uint32_t temps[]{0x2F0, 0x290, 0x2B0, 0x2D0, 0x310, 0x350};
    for (uint32_t i = 0; i < 6; ++i)
      Release(c, b, sp + temps[i], 0x824E0F48 + i * 0x10);
    Call(c, b, sub_824C3F78, 0x824E0FA0, {sp + 0x50});
    Release(c, b, sp + 0xD0, 0x824E0FB0);
    Release(c, b, sp + 0xB0, 0x824E0FC0);
  }
  Call(c, b, sub_821264E0, 0x824E0FE8, {sp + 0x1B0, 0x820698CC});
  Call(c, b, sub_82489648, 0x824E0FF8, {sp + 0x5F0, sp + 0x1B0, sp + 0x90});
  Call(c, b, sub_824E22E8, 0x824E1008, {sp + 0x50, sp + 0x70, c.r3.u32});
  Release(c, b, sp + 0x60C, 0x824E1018);
  Release(c, b, sp + 0x5F0, 0x824E1028);
  Release(c, b, sp + 0x1B0, 0x824E1038);
  Call(c, b, sub_821264E0, 0x824E1044, {sp + 0x1F0, 0x820698D4});
  Call(c, b, sub_82478470, 0x824E1050, {self, sp + 0x1F0});
  const uint8_t useProperties = c.r3.u8;
  Release(c, b, sp + 0x1F0, 0x824E1064);
  uint64_t result;
  if (useProperties) {
    Call(c, b, sub_821264E0, 0x824E1078, {sp + 0xF0, 0x820698E4});
    V(c, b, self, 0x1B0, 0x824E1094, {self, sp + 0xF0, sp + 0x70});
    result = c.r3.u64;
    Release(c, b, sp + 0xF0, 0x824E10A8);
    Release(c, b, sp + 0x90, 0x824E10B8);
    Call(c, b, sub_824E2D70, 0x824E10C0, {sp + 0x70});
  } else {
    V(c, b, self, 0x9C, 0x824E10F0, {self, self + 0x418, 0});
    result = c.r3.u64;
    Release(c, b, sp + 0x90, 0x824E1104);
    Call(c, b, sub_824E2D70, 0x824E110C, {sp + 0x70});
  }
  Call(c, b, sub_824E2D70, 0x824E10C8, {input});
  c.r3.u64 = result;
}
void Native_824E16E0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0xC0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_824C4988, 0x824E170C, {sp + 0x60, sp + 0x51, sp + 0x50});
  Call(c, b, sub_824E2CC0, 0x824E1718, {sp + 0x80, sp + 0x60});
  V(c, b, self, 0x1AC, 0x824E1730, {self, sp + 0x80});
  const uint64_t result = c.r3.u64;
  Call(c, b, sub_824E2D70, 0x824E173C, {sp + 0x60});
  c.r3.u64 = result;
}
void Native_824E1A30(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_824DEBE0, 0x824E1A50, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x824E1A60, {self});
  c.r3.u64 = self;
}
#endif
} // namespace
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b009, P, sexy_app_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly,  \
                               O, R)
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b009, P, sexy_app_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,        \
                               noOutputs, NoRanges)
#endif
LEAF(82474E58, true, Flag, r3out, NoRanges, AppFlag)
LEAF(824DEAF0, true, Nothing, r3out, NoRanges, Identity)
LEAF(824DEAF8, true, Nothing, r3out, NoRanges, Identity)
SNAP(824DE980, false, Native_824DE980)
SNAP(824DEA00, false, Native_824DEA00)
SNAP(824DEA38, false, Native_824DEA38)
SNAP(824DEA78, false, Native_824DEA78)
SNAP(824DEB00, true, Native_824DEB00)
SNAP(824DEB38, true, Native_824DEB38)
SNAP(824DEBE0, false, Native_824DEBE0)
SNAP(824DEE48, false, Native_824DEE48)
SNAP(824DEEF8, true, Native_824DEEF8)
SNAP(824DF728, false, Native_824DF728)
SNAP(824DFAC8, false, Native_824DFAC8)
SNAP(824DFF38, true, Native_824DFF38)
SNAP(824E0338, false, Native_824E0338)
SNAP(824E0660, false, Native_824E0660)
SNAP(824E0A18, false, Native_824E0A18)
SNAP(824E16E0, false, Native_824E16E0)
SNAP(824E1A30, false, Native_824E1A30)
#undef LEAF
#undef SNAP
