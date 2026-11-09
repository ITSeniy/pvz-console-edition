// B028. Xbox XML, description, properties and configuration parsers, T18.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/Parsers.h"
#include <array>
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#include "native/guest_call.h"
PVZ_NATIVE_BATCH(b028)

REX_EXTERN(sub_82125658);
REX_EXTERN(sub_82125760);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_821258D8);
REX_EXTERN(sub_82125C88);
REX_EXTERN(sub_82125D60);
REX_EXTERN(sub_82125E30);
REX_EXTERN(sub_82125F60);
REX_EXTERN(sub_82126000);
REX_EXTERN(sub_82126118);
REX_EXTERN(sub_82126280);
REX_EXTERN(sub_821263C8);
REX_EXTERN(sub_821264E0);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82126B38);
REX_EXTERN(sub_82128DB0);
REX_EXTERN(sub_821711C0);
REX_EXTERN(sub_82181308);
REX_EXTERN(sub_82184780);
REX_EXTERN(sub_82184C80);
REX_EXTERN(sub_821B0DC0);
REX_EXTERN(sub_821B11C0);
REX_EXTERN(sub_821B12A8);
REX_EXTERN(sub_821B6A50);
REX_EXTERN(sub_821BC2B8);
REX_EXTERN(sub_821BC508);
REX_EXTERN(sub_821C6DC8);
REX_EXTERN(sub_8227D068);
REX_EXTERN(sub_8227F4C0);
REX_EXTERN(sub_822CA100);
REX_EXTERN(sub_8247B1B0);
REX_EXTERN(sub_824943C8);
REX_EXTERN(sub_82495498);
REX_EXTERN(sub_82495780);
REX_EXTERN(sub_82495870);
REX_EXTERN(sub_824958A0);
REX_EXTERN(sub_824958D0);
REX_EXTERN(sub_82496278);
REX_EXTERN(sub_82497698);
REX_EXTERN(sub_82497930);
REX_EXTERN(sub_82498528);
REX_EXTERN(sub_824AABC8);
REX_EXTERN(sub_824B63B8);
REX_EXTERN(sub_824B6990);
REX_EXTERN(sub_824B7B90);
REX_EXTERN(sub_824BB188);
REX_EXTERN(sub_824BB210);
REX_EXTERN(sub_824BB250);
REX_EXTERN(sub_824BB2D0);
REX_EXTERN(sub_824BB3C8);
REX_EXTERN(sub_824BB448);
REX_EXTERN(sub_824BB550);
REX_EXTERN(sub_824BB5A0);
REX_EXTERN(sub_824BB6F0);
REX_EXTERN(sub_824BB840);
REX_EXTERN(sub_824BD200);
REX_EXTERN(sub_824BD360);
REX_EXTERN(sub_82551288);
REX_EXTERN(sub_825523F0);
REX_EXTERN(sub_82552538);
REX_EXTERN(sub_825526D8);
REX_EXTERN(sub_82552A90);
REX_EXTERN(sub_82553550);
REX_EXTERN(sub_82553E48);
REX_EXTERN(sub_82554350);
REX_EXTERN(sub_825544A8);
REX_EXTERN(sub_82554938);
REX_EXTERN(sub_82554A38);
REX_EXTERN(sub_825553C8);
REX_EXTERN(sub_825557B0);
REX_EXTERN(sub_82555CD0);
REX_EXTERN(sub_82555D40);
REX_EXTERN(sub_825566E8);
REX_EXTERN(sub_82556AE8);
REX_EXTERN(sub_82556DB0);
REX_EXTERN(sub_82556E10);
REX_EXTERN(sub_82564B78);
REX_EXTERN(sub_8256AE68);
REX_EXTERN(sub_8256AED0);
REX_EXTERN(sub_8256C570);
REX_EXTERN(sub_82575CE0);
REX_EXTERN(sub_82575DE0);
REX_EXTERN(sub_82575E80);
REX_EXTERN(sub_82576080);
REX_EXTERN(sub_82576118);
REX_EXTERN(sub_825761E0);
REX_EXTERN(sub_825762A0);
REX_EXTERN(sub_82576390);
REX_EXTERN(sub_82576488);
REX_EXTERN(sub_82578DC8);
REX_EXTERN(sub_82578EC0);
REX_EXTERN(sub_82578F70);
REX_EXTERN(sub_82579120);
REX_EXTERN(sub_825791C0);
REX_EXTERN(sub_82579250);
REX_EXTERN(sub_82579370);
REX_EXTERN(sub_82579690);
REX_EXTERN(sub_82579A68);
REX_EXTERN(sub_82579C48);
REX_EXTERN(sub_82579E08);
REX_EXTERN(sub_82579E58);
REX_EXTERN(sub_8257B020);
REX_EXTERN(sub_8257B878);
REX_EXTERN(sub_8257BFA0);
REX_EXTERN(sub_8257C020);
REX_EXTERN(sub_8257C2D8);
REX_EXTERN(sub_8257C388);
REX_EXTERN(sub_8257C540);
REX_EXTERN(sub_8257C5C0);
REX_EXTERN(sub_8257C700);
REX_EXTERN(sub_8257DF38);
REX_EXTERN(sub_8257E0D0);
REX_EXTERN(sub_8257E238);
REX_EXTERN(sub_8257E730);
REX_EXTERN(sub_8257E898);
REX_EXTERN(sub_8257E9D8);
REX_EXTERN(sub_8257EA30);
REX_EXTERN(sub_8257EE00);
REX_EXTERN(sub_8257EEB0);
REX_EXTERN(sub_825806D0);
REX_EXTERN(sub_82580718);
REX_EXTERN(sub_8259A970);
REX_EXTERN(sub_8259D638);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9510);
REX_EXTERN(sub_82601C90);
REX_EXTERN(sub_82601FF0);
REX_EXTERN(sub_826020B0);
#endif
namespace {
using namespace pvz::xbox;
const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const std::array r3out{pvz::native::RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}
uint32_t CStr(uint8_t* b, uint32_t p, uint32_t inlineCount = 16) {
  return uint32_t(At<DataString>(b, p).capacity) < inlineCount ? p + 4 : pvz::guest::Read(b, p + 4);
}
void What(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  if (uint32_t(At<FeastException>(b, self).text.capacity) < 16)
    c.r3.u64 = c.r3.u64 + 8;
  else
    c.r3.u64 = pvz::guest::Read(b, self + 8);
}
#ifndef PVZ_BATCH_SYNTHETIC_TEST
using pvz::native::Call;
using pvz::native::Frame;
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
template <auto Destroy, uint32_t FrameSize, uint32_t DestroyLR, uint32_t FreeLR>
void Deleting(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame f(c, b, FrameSize);
  Call(c, b, Destroy, DestroyLR, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, FreeLR, {self});
  c.r3.u64 = self;
}
void Native_824BB250(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  Call(c, b, sub_82556DB0, 0x824BB268, {self});
  auto& p = At<XMLParser>(b, self);
  p.encoding.vtable = 0x82066A3C;
  Call(c, b, sub_821269C0, 0x824BB284, {self + 0x28, 0, 0});
  Call(c, b, sub_82125760, 0x824BB294, {self + 0x44, 0, 0});
  Call(c, b, sub_82125760, 0x824BB2A4, {self + 0x68, 0, 0});
  p.encoding.stream = 0;
  p.line = 0;
  p.flag_65 = 0;
  c.r3.u64 = self;
}
void Native_824BB2D0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  At<XMLParser>(b, self).encoding.vtable = 0x82066A3C;
  Release(c, b, self + 0x68, 0x824BB300, true);
  Release(c, b, self + 0x44, 0x824BB310, true);
  Release(c, b, self + 0x28, 0x824BB320);
  Call(c, b, sub_825566E8, 0x824BB328, {self});
}
void Native_824BB3C8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_825F9510, 0x824BB3F0, {0x82066364});
  Call(c, b, sub_821258D8, 0x824BB400, {self + 0x68, 0x82066364, c.r3.u32});
  At<XMLParser>(b, self).line = 1;
  At<XMLParser>(b, self).failed = 0;
  Call(c, b, sub_825F9510, 0x824BB418, {0x82066368});
  Call(c, b, sub_821258D8, 0x824BB428, {self + 0x44, 0x82066368, c.r3.u32});
}
void Native_824BB448(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, path = c.r4.u32;
  Frame f(c, b, 0xB0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82556AE8, 0x824BB464, {self, path});
  if (!c.r3.u8) {
    At<XMLParser>(b, self).line = 0;
    Call(c, b, sub_821711C0, 0x824BB488, {sp + 0x70, 0x82066374, path});
    Call(c, b, sub_82495870, 0x824BB494, {sp + 0x50, c.r3.u32});
    At<XMLParser>(b, self).failed = 1;
    Call(c, b, sub_821257D8, 0x824BB4B0, {self + 0x44, c.r3.u32, 0, UINT32_MAX});
    Release(c, b, sp + 0x50, 0x824BB4C0, true);
    Release(c, b, sp + 0x70, 0x824BB4D0);
    c.r3.u64 = 0;
  } else {
    Call(c, b, sub_82126B38, 0x824BB4EC, {self + 0x28, path, 0, UINT32_MAX});
    Call(c, b, sub_824BB3C8, 0x824BB4F4, {self});
    c.r3.u64 = 1;
  }
}
void Native_824BB550(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, buffer = c.r4.u32;
  Frame f(c, b, 0x70);
  Call(c, b, sub_824BB3C8, 0x824BB570, {self});
  Call(c, b, sub_82556E10, 0x824BB57C, {self, buffer});
}
void Native_825526D8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0xA0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82495498, 0x825526F4, {sp + 0x60});
  Call(c, b, sub_82551288, 0x82552708, {sp + 0x58, self + 0x68, sp + 0x60});
  auto& it = At<ResourceIterator>(b, sp + 0x58);
  auto& map = At<DescParser>(b, self).values;
  pvz::guest::Write(b, sp + 0x50, self + 0x68);
  if (!it.proxy || uint32_t(it.proxy) != uint32_t(map.proxy))
    ppc_trap(c, b, 22);
  uint32_t result = 0;
  if (uint32_t(it.node) != uint32_t(map.head)) {
    if (!it.proxy)
      ppc_trap(c, b, 22);
    if (uint32_t(it.node) == uint32_t(At<ResourceMap>(b, pvz::guest::Read(b, it.proxy)).head))
      ppc_trap(c, b, 22);
    result = At<ResourceMapNode>(b, it.node).resource;
  }
  Release(c, b, sp + 0x60, 0x82552768, true);
  c.r3.u64 = result;
}
void Native_82552A90(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, message = c.r4.u32;
  Frame f(c, b, 0x70);
  if (!uint32_t(At<DescParser>(b, self).error.length)) {
    Call(c, b, sub_824AABC8, 0x82552ADC, {0x82074310, CStr(b, message, 8)});
    Call(c, b, sub_821257D8, 0x82552AF0, {self + 0x2C, message, 0, UINT32_MAX});
  }
  c.r3.u64 = 0;
}
void Native_82554938(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  pvz::guest::Write(b, c.r1.u32 + 0x84, self);
  At<DescParser>(b, self).encoding.vtable = 0x82074FBC;
  Call(c, b, sub_82555CD0, 0x8255496C, {self + 0x68});
  Release(c, b, self + 0x4C, 0x8255497C, true);
  Release(c, b, self + 0x2C, 0x8255498C, true);
  Call(c, b, sub_825566E8, 0x82554994, {self});
}
void Native_82554A38(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x84, self);
  Call(c, b, sub_82556DB0, 0x82554A5C, {self});
  auto& p = At<DescParser>(b, self);
  p.encoding.vtable = 0x82074FBC;
  Call(c, b, sub_82125760, 0x82554A78, {self + 0x2C, 0, 0});
  Call(c, b, sub_82125760, 0x82554A88, {self + 0x4C, 0, 0});
  Call(c, b, sub_825553C8, 0x82554A98, {self + 0x68, sp + 0x51, sp + 0x50});
  p.line = 1;
  c.r3.u64 = self;
}
void Native_8256AE68(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, app = c.r4.u32;
  Frame f(c, b, 0x70);
  auto& p = At<PropertiesParser>(b, self);
  p.vtable = 0x8207AD14;
  Call(c, b, sub_82125760, 0x8256AEA0, {self + 0xC, 0, 0});
  p.app = app;
  p.failed = 0;
  p.parser = 0;
  c.r3.u64 = self;
}
void Native_8256AED0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  At<PropertiesParser>(b, self).vtable = 0x8207AD14;
  Call(c, b, sub_82125760, c.lr, {self + 0xC, 1, 0});
}
void Native_8256C570(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame f(c, b, 0x70);
  At<PropertiesParser>(b, self).vtable = 0x8207AD14;
  Release(c, b, self + 0xC, 0x8256C5A8, true);
  if (flags & 1)
    Call(c, b, sub_825F8F50, 0x8256C5B8, {self});
  c.r3.u64 = self;
}
void Native_82578DC8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  auto& p = At<CfgCompiler>(b, self);
  p.machine = 0;
  p.vtable = 0x8207B9C4;
  Call(c, b, sub_821269C0, 0x82578E04, {self + 8, 0, 0});
  p.compiled = 0;
  c.r3.u64 = self;
}
void Native_82578EC0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x70);
  pvz::guest::Write(b, c.r1.u32 + 0x84, self);
  auto& p = At<CfgCompiler>(b, self);
  p.vtable = 0x8207B9C4;
  if (p.machine)
    V(c, b, p.machine, 0, 0x82578F08, {uint32_t(p.machine)});
  Release(c, b, self + 8, 0x82578F18);
}
template <auto Destroy, uint32_t DestroyLR, uint32_t FreeLR> void NullableDelete(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x60);
  if (self) {
    Call(c, b, Destroy, DestroyLR, {self});
    Call(c, b, sub_825F8F50, FreeLR, {self});
  }
}
void Native_825791C0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, message = c.r4.u32;
  Frame f(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x94, self);
  pvz::guest::Write(b, sp + 0x50, self + 4);
  At<FeastException>(b, self).vtable = 0x8207BA1C;
  Call(c, b, sub_821269C0, 0x82579200, {self + 4, 0, 0});
  Call(c, b, sub_82126B38, 0x82579214, {self + 4, message, 0, UINT32_MAX});
  c.r3.u64 = self;
}
void Native_82579370(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, source = c.r4.u32;
  Frame f(c, b, 0x60);
  At<FeastException>(b, self).vtable = 0x8207BA1C;
  Call(c, b, sub_82128DB0, 0x8257939C, {self + 4, source + 4});
  c.r3.u64 = self;
}
void Native_8257C2D8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_825DDB78, 0x8257C2F4, {0x6C});
  pvz::guest::Write(b, sp + 0x50, c.r3.u32);
  auto& p = At<CfgMachine>(b, self);
  uint32_t result = 0;
  if (c.r3.u32) {
    pvz::guest::Write(b, sp + 0x54, self + 8);
    const int32_t count = int32_t(uint32_t(p.frames.end) - uint32_t(p.frames.begin)) >> 2;
    Call(c, b, sub_8257C020, 0x8257C328,
         {c.r3.u32, uint32_t(p.compiler), uint32_t(p.current), uint32_t(count), 0});
    result = c.r3.u32;
  }
  pvz::guest::Write(b, sp + 0x50, result);
  Call(c, b, sub_8257B878, 0x8257C344, {self + 8, sp + 0x50});
  p.current = result;
  c.r3.u64 = result;
}
void Native_8257C388(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, compiler = c.r4.u32;
  Frame f(c, b, 0x80);
  const uint32_t sp = c.r1.u32;
  auto& p = At<CfgMachine>(b, self);
  p.compiler = compiler;
  pvz::guest::Write(b, sp + 0x94, self);
  p.vtable = 0x8207CA7C;
  Call(c, b, sub_825557B0, 0x8257C3B8, {self + 8});
  p.flag_20 = 0;
  Call(c, b, sub_825553C8, 0x8257C3D0, {self + 0x24, sp + 0x51, sp + 0x50});
  Call(c, b, sub_825557B0, 0x8257C3D8, {self + 0x4C});
  p.current = 0;
  Call(c, b, sub_8257C2D8, 0x8257C3E4, {self});
  p.entry = c.r3.u32;
  c.r3.u64 = self;
}
void Native_8257E898(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0xA0);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0xB4, self);
  auto& p = At<CfgMachine>(b, self);
  p.vtable = 0x8207CA7C;
  const int32_t count = int32_t(uint32_t(p.frames.end) - uint32_t(p.frames.begin)) >> 2;
  pvz::guest::Write(b, sp + 0x50, self + 8);
  if (count > 0) {
    pvz::guest::Write(b, sp + 0x50, self + 8);
    for (int32_t i = 0; i < count; ++i) {
      const uint32_t size = uint32_t(int32_t(uint32_t(p.frames.end) - uint32_t(p.frames.begin)) >> 2);
      if (uint32_t(i) >= size)
        ppc_trap(c, b, 22);
      const uint32_t frame = pvz::guest::Read(b, uint32_t(p.frames.begin) + uint32_t(i) * 4);
      if (frame) {
        Call(c, b, sub_8257E730, 0x8257E914, {frame});
        Call(c, b, sub_825F8F50, 0x8257E91C, {frame});
      }
    }
  }
  Call(c, b, sub_8257C700, 0x8257E934, {self + 8});
  Call(c, b, sub_82564B78, 0x8257E93C, {self + 0x4C});
  Call(c, b, sub_8257BFA0, 0x8257E944, {self + 0x24});
  Call(c, b, sub_82564B78, 0x8257E94C, {self + 8});
}
uint64_t DescError(PPCContext& c, uint8_t* b, uint32_t self, uint32_t temp, uint32_t text, uint32_t createLR,
                   uint32_t callbackLR, uint32_t releaseLR) {
  Call(c, b, sub_82125658, createLR, {temp, text});
  V(c, b, self, 0x24, callbackLR, {self, temp});
  const uint64_t result = c.r3.u64;
  Release(c, b, temp, releaseLR, true);
  return result;
}
void Native_82553E48(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, text = c.r4.u32, list = c.r5.u32;
  const bool nested = c.r6.u8 != 0;
  const uint32_t suppliedIndex = c.r7.u32;
  Frame f(c, b, 0x190);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x54, uint32_t(0));
  const uint32_t index = suppliedIndex ? suppliedIndex : sp + 0x54;
  bool single = false, quoted = false, escaped = false, separated = false;
  uint32_t current = 0, assignment = 0;
  auto error = [&](uint32_t temp, uint32_t message, uint32_t site) {
    DescError(c, b, self, sp + temp, message, site + 4, site + 0x1C, site + 0x2C);
    c.r3.u64 = 0;
  };
  auto link = [&](uint32_t child, uint32_t pushLR) {
    if (assignment) {
      At<SingleDataElement>(b, assignment).nested_element = child;
      assignment = 0;
    } else {
      pvz::guest::Write(b, sp + 0x50, child);
      Call(c, b, sub_8257B878, pushLR, {list + 8, sp + 0x50});
    }
  };
  while (int32_t(pvz::guest::Read(b, index)) < int32_t(At<DataString>(b, text).length)) {
    const uint32_t i = pvz::guest::Read(b, index);
    pvz::guest::Write(b, index, i + 1);
    if (i > uint32_t(At<DataString>(b, text).length))
      ppc_trap(c, b, 22);
    const uint16_t ch = At<rex::be<uint16_t>>(b, CStr(b, text, 8) + i * 2);
    const bool space = ch == ' ' || ch == '\t' || ch == '\n' || ch == ',';
    bool append = false;
    if (escaped)
      append = true;
    else {
      if (ch == '\'' && !quoted)
        single = !single;
      if (ch == '"' && !single)
        quoted = !quoted;
      if (ch == '\\')
        escaped = true;
      else if (!single && !quoted) {
        if (ch == ')') {
          if (nested) {
            c.r3.u64 = 1;
            return;
          }
          error(0xC0, 0x82074404, 0x82554154);
          return;
        }
        if (ch == '(') {
          if (separated) {
            current = 0;
            separated = false;
          }
          if (current) {
            error(0x60, 0x8207442C, 0x82554190);
            return;
          }
          Call(c, b, sub_825DDB78, 0x82553FB4, {0x20});
          pvz::guest::Write(b, sp + 0x50, c.r3.u32);
          uint32_t child = c.r3.u32;
          if (child) {
            Call(c, b, sub_82553550, 0x82553FC4, {child});
            child = c.r3.u32;
          }
          Call(c, b, sub_82553E48, 0x82553FE8, {self, text, child, 1, index});
          if (!c.r3.u8) {
            c.r3.u64 = 0;
            return;
          }
          link(child, 0x82554014);
        } else if (ch == '=') {
          assignment = current;
          separated = true;
        } else if (space) {
          if (current && uint32_t(At<DataString>(b, current + 8).length))
            separated = true;
        } else {
          if (separated) {
            current = 0;
            separated = false;
          }
          append = true;
        }
      } else {
        if (separated) {
          current = 0;
          separated = false;
        }
        append = true;
      }
    }
    if (append) {
      if (!current) {
        Call(c, b, sub_825DDB78, 0x82554078, {0x28});
        current = c.r3.u32;
        if (current) {
          Call(c, b, sub_825523F0, 0x82554084, {current});
          current = c.r3.u32;
        }
        link(current, 0x825540B4);
      }
      if (escaped) {
        Call(c, b, sub_825F9510, 0x825540C4, {0x82074458});
        Call(c, b, sub_82126118, 0x825540D4, {current + 8, 0x82074458, c.r3.u32});
        escaped = false;
      }
      Call(c, b, sub_821C6DC8, 0x825540E8, {current + 8, 1, ch});
    }
  }
  if (single)
    error(0x80, 0x8207445C, 0x82554108);
  else if (quoted)
    error(0xA0, 0x82074494, 0x825541D4);
  else if (nested)
    error(0xE0, 0x820744CC, 0x82554218);
  else
    c.r3.u64 = 1;
}
void Native_82554350(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, text = c.r4.u32;
  Frame f(c, b, 0xB0);
  const uint32_t sp = c.r1.u32;
  Call(c, b, sub_82553550, 0x82554370, {sp + 0x70});
  Call(c, b, sub_82553E48, 0x82554388, {self, text, sp + 0x70, 0, 0});
  if (!c.r3.u8) {
    Call(c, b, sub_82552538, 0x82554398, {sp + 0x70});
    c.r3.u64 = 0;
    return;
  }
  const auto& items = At<ListDataElement>(b, sp + 0x70).elements;
  const int32_t size = int32_t(uint32_t(items.end) - uint32_t(items.begin)) >> 2;
  bool success = true;
  if (size) {
    if (uint32_t(size) == 0)
      ppc_trap(c, b, 22);
    const uint32_t first = pvz::guest::Read(b, items.begin);
    if (At<DataElement>(b, first).field_4) {
      DescError(c, b, self, sp + 0x50, 0x820744F0, 0x825543E4, 0x825543FC, 0x8255440C);
      Call(c, b, sub_82552538, 0x82554398, {sp + 0x70});
      c.r3.u64 = 0;
      return;
    }
    V(c, b, self, 0x2C, 0x8255442C, {self, sp + 0x70});
    success = c.r3.u8 != 0;
  }
  Call(c, b, sub_82552538, 0x82554440, {sp + 0x70});
  c.r3.u64 = success;
}
void Native_825544A8(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, path = c.r4.u32;
  Frame f(c, b, 0x160);
  const uint32_t sp = c.r1.u32;
  auto& parser = At<DescParser>(b, self);
  parser.first_line = 0;
  uint32_t line = 0;
  bool failed = false;
  Call(c, b, sub_82126280, 0x825544E4, {self + 0x2C, 0, UINT32_MAX});
  Call(c, b, sub_825F9510, 0x825544F4, {0x82074510});
  Call(c, b, sub_821258D8, 0x82554508, {self + 0x4C, 0x82074510, c.r3.u32});
  Call(c, b, sub_82556AE8, 0x82554514, {self, path});
  if (!c.r3.u8) {
    Call(c, b, sub_82495780, 0x82554528, {sp + 0xC0, path});
    Call(c, b, sub_82125C88, 0x82554538, {sp + 0xA0, 0x82074514, c.r3.u32});
    V(c, b, self, 0x24, 0x82554550, {self, c.r3.u32});
    const uint64_t result = c.r3.u64;
    Release(c, b, sp + 0xA0, 0x82554564, true);
    Release(c, b, sp + 0xC0, 0x82554574, true);
    c.r3.u64 = result;
    return;
  }
  V(c, b, self, 0x10, 0x825547C4, {self});
  while (!c.r3.u8) {
    bool comment = false, leading = true, single = false, quoted = false, escaped = false, indented = false;
    for (;;) {
      V(c, b, self, 0x18, 0x8255475C, {self, sp + 0x50});
      if (c.r3.s32 == 2)
        break;
      if (c.r3.s32 == 1) {
        c.r3.u64 = DescError(c, b, self, sp + 0x60, 0x82074540, 0x825547DC, 0x825547F4, 0x82554808);
        return;
      }
      if (c.r3.s32 != 0) {
        c.r3.u64 = DescError(c, b, self, sp + 0x80, 0x82074564, 0x8255481C, 0x82554834, 0x82554848);
        return;
      }
      const uint16_t ch = At<rex::be<uint16_t>>(b, sp + 0x50);
      if (ch == '\r')
        continue;
      if (ch == '\n')
        ++line;
      if ((ch == ' ' || ch == '\t') && leading)
        indented = true;
      if (leading && (ch == ' ' || ch == '\t' || ch == '\n'))
        continue;
      if (leading) {
        if ((uint32_t(parser.line) & 2) && !indented && uint32_t(parser.text.length) > 0) {
          V(c, b, self, 0x1C, 0x82554780, {self, sp + 0x50});
          break;
        }
        if (ch == '#')
          comment = true;
        leading = false;
      }
      if (ch == '\n') {
        indented = false;
        leading = true;
        if (comment) {
          comment = false;
          continue;
        }
      }
      if (comment)
        continue;
      if (ch == '\\' && (single || quoted) && !escaped) {
        escaped = true;
        continue;
      }
      if (ch == '\'' && !quoted && !escaped)
        single = !single;
      if (ch == '"' && !single && !escaped)
        quoted = !quoted;
      if (ch == ';' && (uint32_t(parser.line) & 1) && !single && !quoted)
        break;
      if (escaped) {
        Call(c, b, sub_821C6DC8, 0x8255471C, {self + 0x4C, 1, '\\'});
        escaped = false;
      }
      if (!uint32_t(parser.text.length))
        parser.first_line = line + 1;
      Call(c, b, sub_821C6DC8, 0x82554744, {self + 0x4C, 1, ch});
    }
    if (uint32_t(parser.text.length) > 0) {
      Call(c, b, sub_82554350, 0x82554798, {self, self + 0x4C});
      if (!c.r3.u8) {
        failed = true;
        break;
      }
      Call(c, b, sub_82126280, 0x825547B0, {self + 0x4C, 0, UINT32_MAX});
    }
    V(c, b, self, 0x10, 0x825547C4, {self});
  }
  Call(c, b, sub_82126280, 0x82554864, {self + 0x4C, 0, UINT32_MAX});
  parser.first_line = 0;
  V(c, b, self, 0xC, 0x8255487C, {self});
  c.r3.u64 = !failed;
}
void Native_8227D068(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame f(c, b, 0x80);
  Call(c, b, sub_822CA100, 0x8227D07C, {self});
  auto& m = At<ResourceManager>(b, self);
  auto atEnd = [&] {
    const auto& list = At<ResourceList>(b, m.current_list);
    if (!m.current.proxy || uint32_t(m.current.proxy) != uint32_t(list.proxy))
      ppc_trap(c, b, 22);
    return uint32_t(m.current.node) == uint32_t(list.head);
  };
  auto resource = [&] {
    if (!m.current.proxy)
      ppc_trap(c, b, 22);
    const uint32_t owner = pvz::guest::Read(b, m.current.proxy);
    if (uint32_t(m.current.node) == uint32_t(At<ResourceList>(b, owner).head))
      ppc_trap(c, b, 22);
    return uint32_t(At<ResourceListNode>(b, m.current.node).resource);
  };
  while (!atEnd()) {
    const uint32_t p = resource();
    auto& r = At<ResourceObject>(b, p);
    bool skip = r.from_program != 0;
    if (!skip) {
      if (uint32_t(r.kind) == 0) {
        b[p + 0xE1] = 0;
        Call(c, b, sub_824BB188, 0x8227D17C, {p + 0x80});
        skip = c.r3.u32 != 0;
      } else if (uint32_t(r.kind) == 1)
        skip = uint32_t(r.payload) != UINT32_MAX;
      else if (uint32_t(r.kind) == 2)
        skip = uint32_t(r.payload) != 0;
      else
        break;
    }
    if (!skip)
      break;
    resource();
    m.current.node = At<ResourceListNode>(b, m.current.node).next;
  }
  if (atEnd()) {
    c.r3.u64 = 0;
    return;
  }
  const uint32_t p = resource();
  V(c, b, self, 0x3C, 0x8227D200, {self});
  if (!c.r3.u8) {
    c.r3.u64 = 0;
    return;
  }
  if (uint32_t(At<ResourceObject>(b, p).kind) == 0)
    Call(c, b, sub_824BB210, 0x8227D220, {p + 0x80});
  Call(c, b, sub_822CA100, 0x8227D224, {});
  Call(c, b, sub_8227F4C0, 0x8227D254, {0x820CB83C, CStr(b, p + 0x40)});
  c.r3.u64 = 1;
}
void Native_8257EA30(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, path = c.r4.u32, error = c.r5.u32;
  pvz::guest::Write(b, c.r1.u32 + 4, uint32_t(0));
  Frame f(c, b, 0x140);
  const uint32_t sp = c.r1.u32;
  pvz::guest::Write(b, sp + 0x164, error);
  auto& p = At<CfgCompiler>(b, self);
  if (!p.machine) {
    uint32_t flags = pvz::guest::Read(b, 0x828DC918);
    if (!(flags & 1)) {
      pvz::guest::Write(b, 0x828DC918, flags | 1);
      pvz::guest::Write(b, 0x828DC914, uint32_t(0x8207B9D0));
    }
    Call(c, b, sub_8259D638, 0x8257EAA0, {0x828DC914});
    Call(c, b, sub_8259A970, 0x8257EAA8, {0});
    p.machine = c.r3.u32;
    Call(c, b, sub_82579E58, 0x8257EABC, {self, uint32_t(p.machine)});
    V(c, b, p.machine, 0x10, 0x8257EAD0, {uint32_t(p.machine)});
  }
  Call(c, b, sub_821263C8, 0x8257EAE4, {error, 0x820B4816, 0});
  Call(c, b, sub_824B6990, 0x8257EAEC, {sp + 0xB0});
  Call(c, b, sub_8247B1B0, 0x8257EB04, {pvz::guest::Read(b, 0x828923E8), path, sp + 0xB0, 1});
  if (!c.r3.u8) {
    Call(c, b, sub_824B63B8, 0x8257EB14, {sp + 0xB0});
    c.r3.u64 = 0;
    return;
  }
  Call(c, b, sub_8257B020, 0x8257EB2C, {sp + 0x70, sp + 0xB4});
  b[sp + 0x50] = 0;
  Call(c, b, sub_824B7B90, 0x8257EB40, {sp + 0x70, sp + 0x50});
  const auto& bytes = At<DataVector>(b, sp + 0x70);
  if (uint32_t(bytes.begin) == uint32_t(bytes.end))
    ppc_trap(c, b, 22);
  V(c, b, p.machine, 0x18, 0x8257EB6C, {uint32_t(p.machine), uint32_t(bytes.begin), 4});
  const uint32_t tree = c.r3.u32;
  pvz::guest::Write(b, sp + 0x58, tree);
  uint32_t result = 0;
  if (!tree) {
    V(c, b, p.machine, 0x1C, 0x8257EB94, {uint32_t(p.machine), sp + 0x58, sp + 0x54});
    Call(c, b, sub_821264E0, 0x8257EBA0, {sp + 0x90, c.r3.u32});
    Call(c, b, sub_82497698, 0x8257EBE4,
         {sp + 0xE0, 0x8207D520, CStr(b, path), pvz::guest::Read(b, sp + 0x58),
          pvz::guest::Read(b, sp + 0x54), CStr(b, sp + 0x90)});
    Call(c, b, sub_82126B38, 0x8257EBF8, {error, sp + 0xE0, 0, UINT32_MAX});
    Release(c, b, sp + 0xE0, 0x8257EC08);
    Release(c, b, sp + 0x90, 0x8257EC18);
    Call(c, b, sub_82564B78, 0x8257EC20, {sp + 0x70});
  } else {
    pvz::guest::Write(b, sp + 0x54, uint32_t(0));
    Call(c, b, sub_82126B38, 0x8257EC4C, {self + 8, path, 0, UINT32_MAX});
    Call(c, b, sub_825DDB78, 0x8257EC54, {0x64});
    pvz::guest::Write(b, sp + 0x60, c.r3.u32);
    if (c.r3.u32)
      Call(c, b, sub_8257C388, 0x8257EC6C, {c.r3.u32, self});
    p.compiled = c.r3.u32;
    Call(c, b, sub_8257E9D8, 0x8257EC8C, {self, tree});
    result = p.compiled;
    p.compiled = 0;
    V(c, b, tree, 0, 0x8257ECB8, {tree});
    Call(c, b, sub_82564B78, 0x8257ECC0, {sp + 0x70});
  }
  Call(c, b, sub_824B63B8, 0x8257EC2C, {sp + 0xB0});
  c.r3.u64 = result;
}

void Native_8257EEB0(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, frame = c.r4.u32, output = c.r5.u32;
  Frame guestFrame(c, b, 0x7D0);
  const uint32_t sp = c.r1.u32, code = self + 0x4C, stack = sp + 0x60, returns = sp + 0x110;
  auto& machine = At<CfgMachine>(b, self);
  pvz::guest::Write(b, sp + 0x50, code);
  if (((uint32_t(machine.temporaries.end) - uint32_t(machine.temporaries.begin)) & ~3u) == 0)
    return;
  Call(c, b, sub_825557B0, 0x8257EEF8, {stack});
  Call(c, b, sub_825557B0, 0x8257EF00, {returns});
  auto count = [&](const DataVector& v) {
    return uint32_t(int32_t(uint32_t(v.end) - uint32_t(v.begin)) >> 2);
  };
  auto codeAt = [&](uint32_t i) {
    pvz::guest::Write(b, sp + 0x50, code);
    if (i >= count(machine.temporaries))
      ppc_trap(c, b, 22);
    return uint32_t(machine.temporaries.begin) + i * 4;
  };
  uint32_t pc = codeAt(At<CfgFrame>(b, frame).instruction), opcode = pvz::guest::Read(b, pc);
  bool done = false;
  const double one = At<rex::be<double>>(b, 0x82008BD0);
  auto top = [&](uint32_t lr) {
    Call(c, b, sub_8257C5C0, lr, {stack});
    return c.r3.u32;
  };
  auto pop = [&](uint32_t lr) { Call(c, b, sub_8257E0D0, lr, {stack}); };
  auto push = [&](uint32_t value, uint32_t lr) { Call(c, b, sub_8257EE00, lr, {stack, value}); };
  auto copyTop = [&](uint32_t temp, uint32_t firstLR) {
    const uint32_t value = top(firstLR);
    Call(c, b, sub_82576080, firstLR + 0xC, {sp + temp, value});
  };
  auto integer = [&](uint32_t value, uint32_t lr) {
    Call(c, b, sub_82575DE0, lr, {value});
    return c.r3.u32;
  };
  auto real = [&](uint32_t value, uint32_t lr) {
    Call(c, b, sub_82575E80, lr, {value});
    return c.f1.f64;
  };
  auto setInteger = [&](uint32_t value, uint32_t n, uint32_t lr) {
    Call(c, b, sub_825762A0, lr, {value, n});
  };
  auto setReal = [&](uint32_t value, double n, uint32_t lr) {
    c.f1.f64 = n;
    Call(c, b, sub_82576390, lr, {value});
  };
  auto wideRelease = [&](uint32_t value, uint32_t lr) { Release(c, b, value, lr, true); };
  auto next = [&] {
    pc += 4;
    return pvz::guest::Read(b, pc);
  };
  auto jump = [&](uint32_t i) { pc = codeAt(i) - 4; };
  auto local = [&] {
    pvz::guest::Write(b, sp + 0x50, self + 8);
    const uint32_t frameIndex = next();
    if (frameIndex >= count(machine.frames))
      ppc_trap(c, b, 22);
    const uint32_t owner = pvz::guest::Read(b, uint32_t(machine.frames.begin) + frameIndex * 4);
    const uint32_t localIndex = next();
    pvz::guest::Write(b, sp + 0x50, owner + 0x24);
    const auto& locals = At<CfgFrame>(b, owner).locals;
    if (localIndex >= count(locals))
      ppc_trap(c, b, 22);
    return pvz::guest::Read(b, uint32_t(locals.begin) + localIndex * 4);
  };
  while (opcode != 1 && !done) {
    pvz::guest::Write(b, sp + 0x50, code);
    if (count(machine.temporaries) == 0)
      ppc_trap(c, b, 22);
    switch (opcode) {
    case 2: {
      const uint32_t returnIndex = (pc - uint32_t(machine.temporaries.begin)) / 4 + 2;
      pvz::guest::Write(b, sp + 0x50, returnIndex);
      Call(c, b, sub_8257B878, 0x8257EFC0, {returns, sp + 0x50});
      jump(pvz::guest::Read(b, pc + 4));
      break;
    }
    case 3: {
      auto& r = At<DataVector>(b, returns);
      if ((uint32_t(r.end) - uint32_t(r.begin)) & ~3u) {
        Call(c, b, sub_8257C540, 0x8257F010, {returns});
        jump(pvz::guest::Read(b, c.r3.u32));
        if ((uint32_t(r.end) - uint32_t(r.begin)) & ~3u)
          r.end = uint32_t(r.end) - 4;
      } else {
        if (output) {
          const auto& values = At<DataVector>(b, stack);
          if (int32_t(uint32_t(values.end) - uint32_t(values.begin)) / 0x30) {
            const uint32_t value = top(0x8257F088);
            Call(c, b, sub_82579690, 0x8257F094, {output, value});
          } else {
            Call(c, b, sub_82579A68, 0x8257F0A4, {sp + 0x710, 0});
            Call(c, b, sub_82579690, 0x8257F0B0, {output, c.r3.u32});
            wideRelease(sp + 0x720, 0x8257F0C0);
          }
        }
        done = true;
      }
      break;
    }
    case 4: {
      const uint32_t value = local();
      Call(c, b, sub_82579E08, 0x8257F130, {sp + 0x740, value});
      push(c.r3.u32, 0x8257F13C);
      wideRelease(sp + 0x750, 0x8257F14C);
      break;
    }
    case 5: {
      const uint32_t value = local();
      copyTop(0x590, 0x8257F1B8);
      Call(c, b, sub_82579690, 0x8257F1D0, {value + 8, sp + 0x590});
      Call(c, b, sub_82579C48, 0x8257F1D8, {value});
      wideRelease(sp + 0x5A0, 0x8257F1E8);
      break;
    }
    case 6:
      copyTop(0x5F0, 0x8257F1F4);
      push(sp + 0x5F0, 0x8257F20C);
      wideRelease(sp + 0x600, 0x8257F21C);
      break;
    case 7:
      pop(0x8257F228);
      break;
    case 8:
      Call(c, b, sub_8257E238, 0x8257F234, {stack});
      break;
    case 9:
      jump(pvz::guest::Read(b, pc + 4));
      break;
    case 10:
    case 11: {
      const uint32_t target = next();
      copyTop(0x6B0, 0x8257F244);
      pop(0x8257F258);
      Call(c, b, sub_82575CE0, 0x8257F260, {sp + 0x6B0});
      bool condition = c.r3.u8 != 0;
      if (opcode == 11)
        condition = !condition;
      if (condition)
        jump(target);
      wideRelease(sp + 0x6C0, 0x8257F2B8);
      break;
    }
    case 12:
    case 13: {
      copyTop(0x1C0, 0x8257F2C4);
      pop(0x8257F2D8);
      const int32_t kind = At<CfgValue>(b, sp + 0x1C0).kind;
      if (kind == 2) {
        const uint32_t value = integer(sp + 0x1C0, opcode == 12 ? 0x8257F2F4 : 0x8257F304);
        setInteger(sp + 0x1C0, value + (opcode == 12 ? 1 : UINT32_MAX), 0x8257F310);
      } else if (kind == 3) {
        const double value = real(sp + 0x1C0, opcode == 12 ? 0x8257F32C : 0x8257F338);
        c.fpscr.disableFlushMode();
        setReal(sp + 0x1C0, opcode == 12 ? value + one : value - one, 0x8257F344);
      }
      push(sp + 0x1C0, 0x8257F350);
      wideRelease(sp + 0x1D0, 0x8257F360);
      break;
    }
    case 14:
    case 15:
    case 16: {
      const uint32_t temp = opcode == 14 ? 0x220 : opcode == 15 ? 0x2E0 : 0x2B0;
      const uint32_t start = opcode == 14 ? 0x8257F36C : opcode == 15 ? 0x8257F3E8 : 0x8257F444;
      copyTop(temp, start);
      pop(start + 0x14);
      const int32_t kind = At<CfgValue>(b, sp + temp).kind;
      if (kind == 2) {
        const uint32_t value = integer(sp + temp, opcode == 14   ? 0x8257F394
                                                  : opcode == 15 ? 0x8257F410
                                                                 : 0x8257F494);
        setInteger(sp + temp,
                   opcode == 14   ? 0 - value
                   : opcode == 15 ? ~value
                                  : uint32_t(value == 0),
                   opcode == 14   ? 0x8257F3A0
                   : opcode == 15 ? 0x8257F41C
                                  : 0x8257F4A4);
      } else if (kind == 3 && opcode == 14) {
        const double value = real(sp + temp, 0x8257F3B4);
        c.fpscr.disableFlushMode();
        setReal(sp + temp, -value, 0x8257F3C0);
      } else if (kind == 1 && opcode == 16) {
        Call(c, b, sub_82575CE0, 0x8257F46C, {sp + temp});
        Call(c, b, sub_825761E0, 0x8257F480, {sp + temp, uint32_t(c.r3.u8 == 0)});
      }
      const uint32_t pushLR = opcode == 14 ? 0x8257F3CC : opcode == 15 ? 0x8257F428 : 0x8257F4B0;
      push(sp + temp, pushLR);
      wideRelease(sp + temp + 0x10, pushLR + 0x10);
      break;
    }
    case 17:
    case 18:
    case 19:
    case 20: {
      struct Conversion {
        uint32_t source, destination, first, create, get, set, push, release, sourceRelease;
      };
      constexpr Conversion conversions[]{
          {0x650, 0x310, 0x8257F4CC, 0x8257F4EC, 0x8257F4F4, 0x8257F500, 0x8257F50C, 0x8257F51C, 0x8257F52C},
          {0x6E0, 0x340, 0x8257F538, 0x8257F558, 0x8257F560, 0x8257F56C, 0x8257F578, 0x8257F588, 0x8257F598},
          {0x5C0, 0x3A0, 0x8257F5A4, 0x8257F5C4, 0x8257F5CC, 0x8257F5D4, 0x8257F5E0, 0x8257F5F0, 0x8257F600},
          {0x620, 0x370, 0x8257F60C, 0x8257F62C, 0x8257F638, 0x8257F644, 0x8257F660, 0x8257F670, 0x8257F680}};
      const auto& v = conversions[opcode - 17];
      copyTop(v.source, v.first);
      pop(v.first + 0x14);
      Call(c, b, sub_82579A68, v.create, {sp + v.destination, opcode - 16});
      if (opcode == 17) {
        Call(c, b, sub_82575CE0, v.get, {sp + v.source});
        Call(c, b, sub_825761E0, v.set, {sp + v.destination, c.r3.u32});
      } else if (opcode == 18)
        setInteger(sp + v.destination, integer(sp + v.source, v.get), v.set);
      else if (opcode == 19)
        setReal(sp + v.destination, real(sp + v.source, v.get), v.set);
      else {
        Call(c, b, sub_82576118, v.get, {sp + 0x4B0, sp + v.source});
        Call(c, b, sub_82576488, v.set, {sp + v.destination, c.r3.u32});
        wideRelease(sp + 0x4B0, 0x8257F654);
      }
      push(sp + v.destination, v.push);
      wideRelease(sp + v.destination + 0x10, v.release);
      wideRelease(sp + v.source + 0x10, v.sourceRelease);
      break;
    }
    case 21:
    case 22:
    case 23:
    case 24:
    case 25: {
      copyTop(0x190, 0x8257F68C);
      pop(0x8257F6A0);
      copyTop(0x160, 0x8257F6A8);
      pop(0x8257F6BC);
      Call(c, b, sub_82579A68, 0x8257F6C8, {sp + 0x130, 0});
      const int32_t kind =
          std::max(int32_t(At<CfgValue>(b, sp + 0x190).kind), int32_t(At<CfgValue>(b, sp + 0x160).kind));
      At<CfgValue>(b, sp + 0x130).kind = kind;
      if (kind == 2) {
        const uint32_t firstLR = opcode == 21   ? 0x8257F7A4
                                 : opcode == 22 ? 0x8257F788
                                 : opcode == 23 ? 0x8257F750
                                 : opcode == 24 ? 0x8257F734
                                                : 0x8257F718;
        const uint32_t lhs = integer(sp + 0x160, firstLR), rhs = integer(sp + 0x190, firstLR + 0xC);
        const int32_t a = int32_t(lhs), d = int32_t(rhs);
        const uint32_t quotient = (d && !(a == INT32_MIN && d == -1)) ? uint32_t(a / d) : 0;
        const uint32_t result = opcode == 21   ? lhs * rhs
                                : opcode == 22 ? quotient
                                : opcode == 23 ? lhs - quotient * rhs
                                : opcode == 24 ? lhs + rhs
                                               : lhs - rhs;
        setInteger(sp + 0x130, result, 0x8257F7BC);
      } else if (kind == 3) {
        const uint32_t firstLR = opcode == 21   ? 0x8257F86C
                                 : opcode == 22 ? 0x8257F850
                                 : opcode == 23 ? 0x8257F830
                                 : opcode == 24 ? 0x8257F814
                                                : 0x8257F7F8;
        if (opcode == 23) {
          const double divisor = real(sp + 0x190, firstLR);
          real(sp + 0x160, firstLR + 0xC);
          c.f2.f64 = divisor;
          Call(c, b, sub_826020B0, 0x8257F844, {});
        } else {
          const double lhs = real(sp + 0x160, firstLR), rhs = real(sp + 0x190, firstLR + 0xC);
          c.fpscr.disableFlushMode();
          c.f1.f64 = opcode == 21   ? lhs * rhs
                     : opcode == 22 ? lhs / rhs
                     : opcode == 24 ? lhs + rhs
                                    : lhs - rhs;
        }
        Call(c, b, sub_82576390, 0x8257F884, {sp + 0x130});
      } else if (kind == 4 && opcode == 24) {
        Call(c, b, sub_82576118, 0x8257F8A4, {sp + 0x430, sp + 0x190});
        const uint32_t right = c.r3.u32;
        Call(c, b, sub_82576118, 0x8257F8B4, {sp + 0x3F0, sp + 0x160});
        Call(c, b, sub_82125E30, 0x8257F8C4, {sp + 0x4F0, c.r3.u32, right});
        Call(c, b, sub_82576488, 0x8257F8D0, {sp + 0x130, c.r3.u32});
        wideRelease(sp + 0x4F0, 0x8257F8E0);
        wideRelease(sp + 0x3F0, 0x8257F8F0);
        wideRelease(sp + 0x430, 0x8257F900);
      }
      push(sp + 0x130, 0x8257F90C);
      wideRelease(sp + 0x140, 0x8257F91C);
      wideRelease(sp + 0x170, 0x8257F92C);
      wideRelease(sp + 0x1A0, 0x8257F93C);
      break;
    }
    case 26:
    case 27:
    case 34:
    case 35:
    case 36: {
      copyTop(0x280, 0x8257F948);
      pop(0x8257F95C);
      copyTop(0x250, 0x8257F964);
      pop(0x8257F978);
      Call(c, b, sub_82579A68, 0x8257F984, {sp + 0x1F0, 0});
      const int32_t kind =
          std::max(int32_t(At<CfgValue>(b, sp + 0x280).kind), int32_t(At<CfgValue>(b, sp + 0x250).kind));
      At<CfgValue>(b, sp + 0x1F0).kind = kind;
      if (kind == 2) {
        const uint32_t firstLR = opcode == 26   ? 0x8257FA44
                                 : opcode == 27 ? 0x8257FA28
                                 : opcode == 34 ? 0x8257FA0C
                                 : opcode == 35 ? 0x8257F9F0
                                                : 0x8257F9D4;
        const uint32_t lhs = integer(sp + 0x250, firstLR), rhs = integer(sp + 0x280, firstLR + 0xC),
                       shift = rhs & 63;
        uint32_t result;
        if (opcode == 26)
          result = shift < 32 ? lhs << shift : 0;
        else if (opcode == 27)
          result = uint32_t(int32_t(lhs) >> (shift < 32 ? shift : 31));
        else
          result = opcode == 34 ? lhs & rhs : opcode == 35 ? lhs ^ rhs : lhs | rhs;
        setInteger(sp + 0x1F0, result, 0x8257FA5C);
      }
      push(sp + 0x1F0, 0x8257FA68);
      wideRelease(sp + 0x200, 0x8257FA78);
      wideRelease(sp + 0x260, 0x8257FA88);
      wideRelease(sp + 0x290, 0x8257FA98);
      break;
    }
    case 28:
    case 29:
    case 30:
    case 31:
    case 32:
    case 33: {
      copyTop(0xE0, 0x8257FAA4);
      pop(0x8257FAB8);
      copyTop(0xB0, 0x8257FAC0);
      pop(0x8257FAD4);
      const int32_t kind =
          std::max(int32_t(At<CfgValue>(b, sp + 0xB0).kind), int32_t(At<CfgValue>(b, sp + 0xE0).kind));
      Call(c, b, sub_82579A68, 0x8257FAF4, {sp + 0x80, 1});
      bool set = false, result = false;
      if (kind == 1 && (opcode == 32 || opcode == 33)) {
        const uint32_t firstLR = opcode == 32 ? 0x8257FB3C : 0x8257FB14;
        Call(c, b, sub_82575CE0, firstLR, {sp + 0xB0});
        const uint8_t lhs = c.r3.u8;
        Call(c, b, sub_82575CE0, firstLR + 0xC, {sp + 0xE0});
        result = opcode == 32 ? lhs == c.r3.u8 : lhs != c.r3.u8;
        set = true;
      } else if (kind == 2) {
        constexpr uint32_t lrs[]{0x8257FC54, 0x8257FC24, 0x8257FBFC, 0x8257FBD4, 0x8257FBB8, 0x8257FB9C};
        const int32_t lhs = int32_t(integer(sp + 0xB0, lrs[opcode - 28])),
                      rhs = int32_t(integer(sp + 0xE0, lrs[opcode - 28] + 0xC));
        result = opcode == 28   ? lhs < rhs
                 : opcode == 29 ? lhs > rhs
                 : opcode == 30 ? lhs <= rhs
                 : opcode == 31 ? lhs >= rhs
                 : opcode == 32 ? lhs == rhs
                                : lhs != rhs;
        set = true;
      } else if (kind == 3) {
        constexpr uint32_t lrs[]{0x8257FD64, 0x8257FD40, 0x8257FD18, 0x8257FCF8, 0x8257FCD4, 0x8257FCB0};
        const double lhs = real(sp + 0xB0, lrs[opcode - 28]), rhs = real(sp + 0xE0, lrs[opcode - 28] + 0xC);
        c.fpscr.disableFlushMode();
        result = opcode == 28   ? lhs < rhs
                 : opcode == 29 ? lhs > rhs
                 : opcode == 30 ? lhs <= rhs
                 : opcode == 31 ? lhs >= rhs
                 : opcode == 32 ? lhs == rhs
                                : lhs != rhs;
        set = true;
      } else if (kind == 4 && (opcode == 32 || opcode == 33)) {
        const bool equal = opcode == 32;
        const uint32_t rightTemp = equal ? 0x550 : 0x450, rightUpper = equal ? 0x3D0 : 0x530;
        const uint32_t leftTemp = equal ? 0x4D0 : 0x490, leftUpper = equal ? 0x570 : 0x410;
        const uint32_t firstLR = equal ? 0x8257FE70 : 0x8257FDB0;
        Call(c, b, sub_82576118, firstLR, {sp + rightTemp, sp + 0xE0});
        Call(c, b, sub_824958D0, firstLR + 0xC, {sp + rightUpper, c.r3.u32});
        const uint32_t right = c.r3.u32;
        Call(c, b, sub_82576118, firstLR + 0x1C, {sp + leftTemp, sp + 0xB0});
        Call(c, b, sub_824958D0, firstLR + 0x28, {sp + leftUpper, c.r3.u32});
        Call(c, b, sub_82601FF0, equal ? 0x8257FECC : 0x8257FE0C, {CStr(b, c.r3.u32, 8), CStr(b, right, 8)});
        result = equal ? c.r3.u32 == 0 : c.r3.u32 != 0;
        Call(c, b, sub_825761E0, equal ? 0x8257FEDC : 0x8257FE20, {sp + 0x80, uint32_t(result)});
        constexpr uint32_t eqTemps[]{0x570, 0x4D0, 0x3D0, 0x550}, neTemps[]{0x410, 0x490, 0x530, 0x450};
        for (uint32_t i = 0; i < 4; ++i)
          wideRelease(sp + (equal ? eqTemps[i] : neTemps[i]), (equal ? 0x8257FEEC : 0x8257FE30) + i * 0x10);
      }
      if (set)
        Call(c, b, sub_825761E0, 0x8257FD88, {sp + 0x80, uint32_t(result)});
      push(sp + 0x80, 0x8257FF28);
      wideRelease(sp + 0x90, 0x8257FF38);
      wideRelease(sp + 0xC0, 0x8257FF48);
      wideRelease(sp + 0xF0, 0x8257FF58);
      break;
    }
    case 37:
      copyTop(0x680, 0x8257FF64);
      pop(0x8257FF78);
      Call(c, b, sub_82576118, 0x8257FF84, {sp + 0x470, sp + 0x680});
      Call(c, b, sub_82496278, 0x8257FF90, {sp + 0x510, c.r3.u32});
      Call(c, b, sub_824943C8, 0x8257FFB0, {0x8207D678, CStr(b, c.r3.u32)});
      Release(c, b, sp + 0x510, 0x8257FFC0);
      wideRelease(sp + 0x470, 0x8257FFD0);
      wideRelease(sp + 0x690, 0x8257FFE0);
      break;
    default:
      break;
    }
    opcode = next();
  }
  Call(c, b, sub_82564B78, 0x8257FFF4, {returns});
  Call(c, b, sub_8257DF38, 0x8257FFFC, {stack});
  Call(c, b, sub_825F8F50, 0x82580004, {pvz::guest::Read(b, stack)});
}
// The PC MIT XMLParser::NextElement provides the readable control-flow outline.
// Xbox additionally keeps encoded values/attributes. Every call, field and constant
// below is taken from 824BB840, including its final encoded-attribute callback.
void Native_824BB840(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, element = c.r4.u32;
  Frame frame(c, b, 0x760);
  const uint32_t sp = c.r1.u32;
  auto& parser = At<XMLParser>(b, self);
  auto& e = At<XMLElement>(b, element);
  const uint32_t section = self + 0x68, value = element + 0x20, instruction = element + 0x58;
  const uint32_t key = sp + 0x60, attribute = sp + 0x80, last = sp + 0xA0, rawLast = sp + 0xC0;
  auto length = [&](uint32_t p) { return uint32_t(At<DataString>(b, p).length); };
  auto chAt = [&](uint32_t p, uint32_t i) {
    if (i > length(p))
      ppc_trap(c, b, 22);
    return uint16_t(At<rex::be<uint16_t>>(b, CStr(b, p, 8) + 2 * i));
  };
  auto assign = [&](uint32_t dst, uint32_t src, uint32_t lr) {
    Call(c, b, sub_821257D8, lr, {dst, src, 0, UINT32_MAX});
  };
  auto literal = [&](uint32_t dst, uint32_t text, uint32_t lenLR, uint32_t setLR) {
    Call(c, b, sub_825F9510, lenLR, {text});
    Call(c, b, sub_821258D8, setLR, {dst, text, c.r3.u32});
  };
  auto append = [&](uint32_t dst, uint16_t ch, uint32_t lr) { Call(c, b, sub_821C6DC8, lr, {dst, 1, ch}); };
  auto compare = [&](uint32_t p, uint32_t text, uint32_t lr) {
    Call(c, b, sub_821BC2B8, lr, {p, text});
    return c.r3.s32 == 0;
  };
  auto releaseTemps = [&](uint32_t firstLR) {
    for (uint32_t i = 0; i < 4; ++i)
      Release(c, b, sp + 0xC0 - i * 0x20, firstLR + i * 0x10, true);
  };
  auto fail = [&](uint32_t temp, uint32_t message, uint32_t createLR, uint32_t assignLR, uint32_t releaseLR,
                  uint32_t cleanupLR) {
    Call(c, b, sub_82125658, createLR, {sp + temp, message});
    parser.failed = 1;
    assign(self + 0x44, sp + temp, assignLR);
    Release(c, b, sp + temp, releaseLR, true);
    releaseTemps(cleanupLR);
    c.r3.u64 = 0;
  };
  auto read64 = [&](uint32_t p) {
    uint64_t v;
    std::memcpy(&v, b + p, 8);
    return std::byteswap(v);
  };
  auto write64 = [&](uint32_t p, uint64_t v) {
    v = std::byteswap(v);
    std::memcpy(b + p, &v, 8);
  };
  for (;;) {
    e.kind = 0;
    assign(element + 4, section, 0x824BB89C);
    literal(value, 0x8206638C, 0x824BB8A4, 0x824BB8B4);
    literal(element + 0x3C, 0x82066390, 0x824BB8BC, 0x824BB8CC);
    Call(c, b, sub_82184C80, 0x824BB8D4, {element + 0x74});
    Call(c, b, sub_82184C80, 0x824BB8DC, {element + 0x94});
    Call(c, b, sub_82126280, 0x824BB8EC, {instruction, 0, UINT32_MAX});
    Call(c, b, sub_82184780, 0x824BB8F4, {element + 0xB4});
    Call(c, b, sub_82184780, 0x824BB8FC, {element + 0xD0});
    for (uint32_t i = 0; i < 4; ++i)
      Call(c, b, sub_82125760, 0x824BB91C + i * 0x10, {key + i * 0x20, 0, 0});
    bool space = false, quote = false, endQuote = false, doingAttribute = false, attributeValue = false,
         finish = false;
    while (!finish) {
      V(c, b, self, 0x18, 0x824BB964, {self, sp + 0x50});
      const uint32_t status = c.r3.u32;
      if (status >= 1) {
        if (status == 1)
          fail(0x220, 0x82066394, 0x824BC650, 0x824BC668, 0x824BC678, 0x824BC688);
        else if (status == 3)
          fail(0x160, 0x820663B8, 0x824BC5D0, 0x824BC5E8, 0x824BC5F8, 0x824BC608);
        else {
          if (int32_t(e.kind) != 0) {
            Call(c, b, sub_82125658, 0x824BC9F4, {sp + 0x240, 0x820664E4});
            parser.failed = 1;
            assign(self + 0x44, sp + 0x240, 0x824BCA0C);
            Release(c, b, sp + 0x240, 0x824BCA1C, true);
          }
          releaseTemps(0x824BCA2C);
          c.r3.u64 = 0;
        }
        return;
      }
      const uint16_t ch = At<rex::be<uint16_t>>(b, sp + 0x50);
      if (ch == '\n')
        parser.line = int32_t(uint32_t(parser.line) + 1);
      if (int32_t(e.kind) == 5) {
        append(instruction, ch, 0x824BB9A4);
        const uint32_t n = length(instruction);
        if (ch == '>' && int32_t(n) >= 3 && chAt(instruction, n - 2) == '-' &&
            chAt(instruction, n - 3) == '-') {
          Call(c, b, sub_82181308, 0x824BBA34, {sp + 0x260, instruction, 0, n - 3});
          assign(instruction, c.r3.u32, 0x824BBA48);
          Release(c, b, sp + 0x260, 0x824BBA58, true);
          finish = true;
        }
        continue;
      }
      if (int32_t(e.kind) == 4) {
        uint32_t target = value;
        if (length(instruction))
          target = instruction;
        else {
          Call(c, b, sub_82601C90, 0x824BBA7C, {ch});
          if (c.r3.s32)
            target = instruction;
        }
        append(target, ch, 0x824BBA98);
        const uint32_t n = length(target);
        if (ch == '>' && int32_t(n) >= 2 && chAt(target, n - 2) == '?') {
          Call(c, b, sub_82181308, 0x824BBAF8, {sp + 0x500, target, 0, n - 2});
          assign(target, c.r3.u32, 0x824BBB0C);
          Release(c, b, sp + 0x500, 0x824BBB1C, true);
          finish = true;
        }
        continue;
      }
      bool process = false;
      if (ch == '"') {
        quote = !quote;
        if (int32_t(e.kind) == 0 || int32_t(e.kind) == 3)
          process = true;
        if (!quote)
          endQuote = true;
      } else if (quote)
        process = true;
      else if (ch == '<') {
        if (int32_t(e.kind) == 3) {
          V(c, b, self, 0x1C, 0x824BBE84, {self, sp + 0x50});
          finish = true;
          continue;
        }
        if (int32_t(e.kind) != 0) {
          fail(0x1E0, 0x820663D8, 0x824BC6CC, 0x824BC6E4, 0x824BC6F4, 0x824BC704);
          return;
        }
        e.kind = 1;
      } else if (ch == '>') {
        if (int32_t(e.kind) == 1) {
          bool insertEnd = compare(key, 0x820663F8, 0x824BBEA0);
          if (!insertEnd) {
            if (length(key)) {
              Call(c, b, sub_82497930, 0x824BBEC8, {sp + 0x380, key});
              assign(last, c.r3.u32, 0x824BBEDC);
              Release(c, b, sp + 0x380, 0x824BBEEC, true);
              assign(rawLast, key, 0x824BBF00);
              Call(c, b, sub_82497930, 0x824BBF0C, {sp + 0x400, attribute});
              Call(c, b, sub_824958A0, 0x824BBF18, {sp + 0x540, c.r3.u32});
              const uint32_t val = c.r3.u32;
              Call(c, b, sub_82497930, 0x824BBF28, {sp + 0x3C0, key});
              Call(c, b, sub_824958A0, 0x824BBF34, {sp + 0x640, c.r3.u32});
              Call(c, b, sub_824BB5A0, 0x824BBF48, {self, element, c.r3.u32, val});
              constexpr uint32_t temps[]{0x640, 0x3C0, 0x540, 0x400};
              for (uint32_t i = 0; i < 4; ++i)
                Release(c, b, sp + temps[i], 0x824BBF58 + i * 0x10, true);
              Call(c, b, sub_824958A0, 0x824BBF94, {sp + 0x440, attribute});
              const uint32_t rawVal = c.r3.u32;
              Call(c, b, sub_824958A0, 0x824BBFA4, {sp + 0x600, key});
              Call(c, b, sub_824BB6F0, 0x824BBFB8, {self, element, c.r3.u32, rawVal});
              Release(c, b, sp + 0x600, 0x824BBFC8, true);
              Release(c, b, sp + 0x440, 0x824BBFD8, true);
              literal(key, 0x820663FC, 0x824BBFE0, 0x824BBFF0);
              literal(attribute, 0x82066400, 0x824BBFF8, 0x824BC008);
            }
            if (length(last)) {
              Call(c, b, sub_824958A0, 0x824BC020, {sp + 0x580, last});
              Call(c, b, sub_821BC508, 0x824BC02C, {element + 0x74, c.r3.u32});
              Call(c, b, sub_82125F60, 0x824BC038, {sp + 0xF0, c.r3.u32});
              Release(c, b, sp + 0x580, 0x824BC048, true);
              uint32_t n = length(sp + 0xF0);
              if (int32_t(n) > 0 && chAt(sp + 0xF0, n - 1) == '/') {
                Call(c, b, sub_82181308, 0x824BC098, {sp + 0x2A0, sp + 0xF0, 0, n - 1});
                Call(c, b, sub_82497930, 0x824BC0A4, {sp + 0x280, c.r3.u32});
                const uint32_t val = c.r3.u32;
                Call(c, b, sub_824958A0, 0x824BC0B4, {sp + 0x480, last});
                Call(c, b, sub_824BB5A0, 0x824BC0C8, {self, element, c.r3.u32, val});
                Release(c, b, sp + 0x480, 0x824BC0D8, true);
                Release(c, b, sp + 0x280, 0x824BC0E8, true);
                Release(c, b, sp + 0x2A0, 0x824BC0F8, true);
                insertEnd = true;
              }
              Call(c, b, sub_824958A0, 0x824BC108, {sp + 0x2E0, rawLast});
              Call(c, b, sub_821BC508, 0x824BC114, {element + 0x94, c.r3.u32});
              assign(sp + 0xF0, c.r3.u32, 0x824BC128);
              Release(c, b, sp + 0x2E0, 0x824BC138, true);
              n = length(sp + 0xF0);
              if (int32_t(n) > 0 && chAt(sp + 0xF0, n - 1) == '/') {
                Call(c, b, sub_82181308, 0x824BC188, {sp + 0x360, sp + 0xF0, 0, n - 1});
                const uint32_t val = c.r3.u32;
                Call(c, b, sub_824958A0, 0x824BC198, {sp + 0x320, rawLast});
                Call(c, b, sub_824BB6F0, 0x824BC1AC, {self, element, c.r3.u32, val});
                Release(c, b, sp + 0x320, 0x824BC1BC, true);
                Release(c, b, sp + 0x360, 0x824BC1CC, true);
                insertEnd = true;
              }
              Release(c, b, sp + 0xF0, 0x824BC1E0, true);
            } else {
              const uint32_t n = length(value);
              if (int32_t(n) > 0 && chAt(value, n - 1) == '/') {
                Call(c, b, sub_82181308, 0x824BC23C, {sp + 0x3A0, value, 0, n - 1});
                assign(value, c.r3.u32, 0x824BC250);
                Release(c, b, sp + 0x3A0, 0x824BC260, true);
                insertEnd = true;
              }
            }
          }
          if (insertEnd) {
            Call(c, b, sub_82125C88, 0x824BC27C, {sp + 0x3E0, 0x82066408, value});
            Call(c, b, sub_82125D60, 0x824BC28C, {sp + 0x1A0, c.r3.u32, 0x82066404});
            Release(c, b, sp + 0x3E0, 0x824BC29C, true);
            V(c, b, self, 0x20, 0x824BC2B4, {self, sp + 0x1A0});
            literal(key, 0x82066410, 0x824BC2BC, 0x824BC2CC);
            Release(c, b, sp + 0x1A0, 0x824BC2DC, true);
          }
          if (length(section)) {
            Call(c, b, sub_825F9510, 0x824BC2F0, {0x82066414});
            Call(c, b, sub_82126118, 0x824BC300, {section, 0x82066414, c.r3.u32});
          }
          Call(c, b, sub_82126000, 0x824BC314, {section, value, 0, UINT32_MAX});
          finish = true;
          continue;
        }
        if (int32_t(e.kind) != 2) {
          fail(0x1C0, 0x82066478, 0x824BC8EC, 0x824BC904, 0x824BC914, 0x824BC924);
          return;
        }
        At<rex::be<uint16_t>>(b, sp + 0x52) = '/';
        Call(c, b, sub_824BD200, 0x824BC33C, {section, sp + 0x52, UINT32_MAX, 1});
        const uint32_t slash = c.r3.u32;
        if (slash == UINT32_MAX && !length(section)) {
          fail(0x180, 0x82066418, 0x824BC748, 0x824BC760, 0x824BC770, 0x824BC780);
          return;
        }
        Call(c, b, sub_82181308, 0x824BC368, {sp + 0x110, section, slash + 1, UINT32_MAX});
        Call(c, b, sub_821B6A50, 0x824BC394,
             {sp + 0x110, 0, length(sp + 0x110), CStr(b, value, 8), length(value)});
        if (c.r3.s32) {
          Call(c, b, sub_82125C88, 0x824BC7C8, {sp + 0x6A0, 0x8206646C, value});
          Call(c, b, sub_82125D60, 0x824BC7D8, {sp + 0x660, c.r3.u32, 0x8206643C});
          Call(c, b, sub_82125E30, 0x824BC7E8, {sp + 0x620, c.r3.u32, sp + 0x110});
          Call(c, b, sub_82125D60, 0x824BC7F8, {sp + 0x5E0, c.r3.u32, 0x82066438});
          parser.failed = 1;
          assign(self + 0x44, c.r3.u32, 0x824BC810);
          constexpr uint32_t temps[]{0x5E0, 0x620, 0x660, 0x6A0, 0x110};
          for (uint32_t i = 0; i < 5; ++i)
            Release(c, b, sp + temps[i], 0x824BC820 + i * 0x10, true);
          releaseTemps(0x824BC870);
          c.r3.u64 = 0;
          return;
        }
        if (slash == UINT32_MAX) {
          Call(c, b, sub_821B12A8, 0x824BC3B0, {sp + 0x138, section});
          const uint64_t end = read64(c.r3.u32);
          Call(c, b, sub_821B11C0, 0x824BC3C4, {sp + 0x148, section});
          c.r5.u64 = read64(c.r3.u32);
          c.r6.u64 = end;
          Call(c, b, sub_821B0DC0, 0x824BC420, {sp + 0xE0, section});
        } else {
          Call(c, b, sub_821B12A8, 0x824BC3E0, {sp + 0x150, section});
          const uint64_t end = read64(c.r3.u32);
          Call(c, b, sub_821B11C0, 0x824BC3F4, {sp + 0x140, section});
          write64(sp + 0xE0, read64(c.r3.u32));
          Call(c, b, sub_82498528, 0x824BC40C, {sp + 0xE0, slash});
          c.r5.u64 = read64(sp + 0xE0);
          c.r6.u64 = end;
          Call(c, b, sub_821B0DC0, 0x824BC420, {sp + 0x130, section});
        }
        Release(c, b, sp + 0x110, 0x824BC430, true);
        finish = true;
        continue;
      } else {
        bool special = false;
        if (ch == '/' && int32_t(e.kind) == 1 && compare(value, 0x82066498, 0x824BBBA4)) {
          e.kind = 2;
          special = true;
        } else if (ch == '?' && int32_t(e.kind) == 1 && compare(value, 0x8206649C, 0x824BBBD8)) {
          e.kind = 4;
          special = true;
        }
        if (!special) {
          Call(c, b, sub_82601C90, 0x824BBBF0, {ch});
          if (c.r3.s32) {
            if (!compare(value, 0x820664A0, 0x824BBC04))
              space = true;
            if (int32_t(e.kind) == 1 && compare(value, 0x820664A4, 0x824BBC28))
              e.kind = 5;
          } else if (ch > 32)
            process = true;
          else {
            fail(0x200, 0x820664AC, 0x824BC968, 0x824BC980, 0x824BC990, 0x824BC9A0);
            return;
          }
        }
      }
      if (!process)
        continue;
      if (int32_t(e.kind) == 0)
        e.kind = 3;
      if (int32_t(e.kind) == 1) {
        if (space) {
          if (!doingAttribute || (!attributeValue && ch != '=') ||
              (attributeValue && (length(attribute) || endQuote))) {
            if (doingAttribute) {
              Call(c, b, sub_82497930, 0x824BBCC8, {sp + 0x4C0, attribute});
              Call(c, b, sub_824958A0, 0x824BBCD4, {sp + 0x2C0, c.r3.u32});
              const uint32_t val = c.r3.u32;
              Call(c, b, sub_82497930, 0x824BBCE4, {sp + 0x680, key});
              Call(c, b, sub_824958A0, 0x824BBCF0, {sp + 0x340, c.r3.u32});
              Call(c, b, sub_824BB5A0, 0x824BBD04, {self, element, c.r3.u32, val});
              constexpr uint32_t temps[]{0x340, 0x680, 0x2C0, 0x4C0};
              for (uint32_t i = 0; i < 4; ++i)
                Release(c, b, sp + temps[i], 0x824BBD14 + i * 0x10, true);
              Call(c, b, sub_824958A0, 0x824BBD50, {sp + 0x5C0, attribute});
              const uint32_t rawVal = c.r3.u32;
              Call(c, b, sub_824958A0, 0x824BBD60, {sp + 0x300, key});
              Call(c, b, sub_824BB6F0, 0x824BBD74, {self, element, c.r3.u32, rawVal});
              Release(c, b, sp + 0x300, 0x824BBD84, true);
              Release(c, b, sp + 0x5C0, 0x824BBD94, true);
              for (uint32_t i = 0; i < 4; ++i)
                literal(key + i * 0x20, 0x820664D0 + i * 4, 0x824BBD9C + i * 0x18, 0x824BBDAC + i * 0x18);
            } else
              doingAttribute = true;
            attributeValue = false;
          }
          space = false;
        }
        if (doingAttribute) {
          if (ch == '=') {
            attributeValue = true;
            endQuote = false;
            continue;
          }
          append(attributeValue ? attribute : key, ch, 0x824BBE68);
        } else
          append(value, ch, 0x824BBE68);
      } else {
        if (space) {
          Call(c, b, sub_825F9510, 0x824BBE44, {0x820664E0});
          Call(c, b, sub_82126118, 0x824BBE54, {value, 0x820664E0, c.r3.u32});
          space = false;
        }
        append(value, ch, 0x824BBE68);
      }
    }
    if (length(key)) {
      Call(c, b, sub_82497930, 0x824BC448, {sp + 0x4E0, attribute});
      Call(c, b, sub_824958A0, 0x824BC454, {sp + 0x4A0, c.r3.u32});
      const uint32_t val = c.r3.u32;
      Call(c, b, sub_82497930, 0x824BC464, {sp + 0x460, key});
      Call(c, b, sub_824958A0, 0x824BC470, {sp + 0x420, c.r3.u32});
      Call(c, b, sub_824BB5A0, 0x824BC484, {self, element, c.r3.u32, val});
      constexpr uint32_t temps[]{0x420, 0x460, 0x4A0, 0x4E0};
      for (uint32_t i = 0; i < 4; ++i)
        Release(c, b, sp + temps[i], 0x824BC494 + i * 0x10, true);
      Call(c, b, sub_824958A0, 0x824BC4D0, {sp + 0x560, attribute});
      const uint32_t rawVal = c.r3.u32;
      Call(c, b, sub_824958A0, 0x824BC4E0, {sp + 0x520, key});
      Call(c, b, sub_824BB5A0, 0x824BC4F4, {self, element, c.r3.u32, rawVal});
      Release(c, b, sp + 0x520, 0x824BC504, true);
      Release(c, b, sp + 0x560, 0x824BC514, true);
    }
    assign(element + 0x3C, value, 0x824BC528);
    Call(c, b, sub_82497930, 0x824BC534, {sp + 0x5A0, value});
    assign(value, c.r3.u32, 0x824BC548);
    Release(c, b, sp + 0x5A0, 0x824BC558, true);
    if (int32_t(e.kind) == 5 && !parser.flag_65) {
      releaseTemps(0x824BC580);
      continue;
    }
    Release(c, b, rawLast, 0x824BC8B8, true);
    Release(c, b, last, 0x824BC8C8, true);
    Release(c, b, attribute, 0x824BC8D8, true);
    Release(c, b, key, 0x824BC9D4, true);
    c.r3.u64 = 1;
    return;
  }
}
void Native_82579E58(PPCContext& c, uint8_t* b) {
  // Xbox grammar facts: 128 ordered virtual calls, with captured method pointers.
  Frame frame(c, b, 0xB0);
  const uint32_t sp = c.r1.u32;
  [[maybe_unused]] const uint32_t entry_r0 = c.r0.u32;
  [[maybe_unused]] const uint32_t entry_r1 = c.r1.u32;
  [[maybe_unused]] const uint32_t entry_r2 = c.r2.u32;
  [[maybe_unused]] const uint32_t entry_r3 = c.r3.u32;
  [[maybe_unused]] const uint32_t entry_r4 = c.r4.u32;
  [[maybe_unused]] const uint32_t entry_r5 = c.r5.u32;
  [[maybe_unused]] const uint32_t entry_r6 = c.r6.u32;
  [[maybe_unused]] const uint32_t entry_r7 = c.r7.u32;
  [[maybe_unused]] const uint32_t entry_r8 = c.r8.u32;
  [[maybe_unused]] const uint32_t entry_r9 = c.r9.u32;
  [[maybe_unused]] const uint32_t entry_r10 = c.r10.u32;
  [[maybe_unused]] const uint32_t entry_r11 = c.r11.u32;
  [[maybe_unused]] const uint32_t entry_r12 = c.r12.u32;
  [[maybe_unused]] const uint32_t entry_r13 = c.r13.u32;
  [[maybe_unused]] const uint32_t entry_r14 = c.r14.u32;
  [[maybe_unused]] const uint32_t entry_r15 = c.r15.u32;
  [[maybe_unused]] const uint32_t entry_r16 = c.r16.u32;
  [[maybe_unused]] const uint32_t entry_r17 = c.r17.u32;
  [[maybe_unused]] const uint32_t entry_r18 = c.r18.u32;
  [[maybe_unused]] const uint32_t entry_r19 = c.r19.u32;
  [[maybe_unused]] const uint32_t entry_r20 = c.r20.u32;
  [[maybe_unused]] const uint32_t entry_r21 = c.r21.u32;
  [[maybe_unused]] const uint32_t entry_r22 = c.r22.u32;
  [[maybe_unused]] const uint32_t entry_r23 = c.r23.u32;
  [[maybe_unused]] const uint32_t entry_r24 = c.r24.u32;
  [[maybe_unused]] const uint32_t entry_r25 = c.r25.u32;
  [[maybe_unused]] const uint32_t entry_r26 = c.r26.u32;
  [[maybe_unused]] const uint32_t entry_r27 = c.r27.u32;
  [[maybe_unused]] const uint32_t entry_r28 = c.r28.u32;
  [[maybe_unused]] const uint32_t entry_r29 = c.r29.u32;
  [[maybe_unused]] const uint32_t entry_r30 = c.r30.u32;
  [[maybe_unused]] const uint32_t entry_r31 = c.r31.u32;
  const uint32_t method_1 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000)); // 82579E64
  const uint32_t method_2 = pvz::guest::Read(b, uint32_t(method_1 + 0x0000000C)); // 82579E7C
  Call(c, b,
       [address = method_2](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579E94, {entry_r4, 0x8207C750, 0x8207C758, 0x00000000});
  [[maybe_unused]] const uint32_t result_1 = c.r3.u32;
  const uint32_t method_3 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000)); // 82579E94
  const uint32_t method_4 = pvz::guest::Read(b, uint32_t(method_3 + 0x00000004)); // 82579E9C
  Call(c, b,
       [address = method_4](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579EA8, {entry_r4, c.r4.u32, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_2 = c.r3.u32;
  const uint32_t method_5 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000)); // 82579EA8
  const uint32_t method_6 = pvz::guest::Read(b, uint32_t(method_5 + 0x00000004)); // 82579EB4
  Call(c, b,
       [address = method_6](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579EC0, {result_2, 0x00000001, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_3 = c.r3.u32;
  const uint32_t method_7 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000)); // 82579EC0
  const uint32_t method_8 = pvz::guest::Read(b, uint32_t(method_7 + 0x0000000C)); // 82579ECC
  Call(c, b,
       [address = method_8](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579ED8, {result_2, 0x00000000, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_4 = c.r3.u32;
  const uint32_t method_9 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579EE8
  const uint32_t method_10 = pvz::guest::Read(b, uint32_t(method_9 + 0x00000008)); // 82579EEC
  Call(c, b,
       [address = method_10](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579EF8, {result_2, 0x00000000, 0x820BEBA8, c.r6.u32});
  [[maybe_unused]] const uint32_t result_5 = c.r3.u32;
  const uint32_t method_11 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579EF8
  const uint32_t method_12 = pvz::guest::Read(b, uint32_t(method_11 + 0x0000000C)); // 82579F04
  Call(c, b,
       [address = method_12](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F10, {result_2, 0x00000001, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_6 = c.r3.u32;
  const uint32_t method_13 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579F18
  const uint32_t method_14 = pvz::guest::Read(b, uint32_t(method_13 + 0x0000002C)); // 82579F1C
  Call(c, b,
       [address = method_14](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F28, {result_2, 0x00000001, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_7 = c.r3.u32;
  const uint32_t method_15 = pvz::guest::Read(b, uint32_t(method_13 + 0x00000008)); // 82579F28
  Call(c, b,
       [address = method_15](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F40, {result_2, 0x00000000, result_7, c.r6.u32});
  [[maybe_unused]] const uint32_t result_8 = c.r3.u32;
  const uint32_t method_16 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579F48
  const uint32_t method_17 = pvz::guest::Read(b, uint32_t(method_16 + 0x0000002C)); // 82579F4C
  Call(c, b,
       [address = method_17](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F58, {result_2, 0x00000002, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_9 = c.r3.u32;
  const uint32_t method_18 = pvz::guest::Read(b, uint32_t(method_16 + 0x00000008)); // 82579F58
  Call(c, b,
       [address = method_18](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F70, {result_2, 0x00000000, result_9, c.r6.u32});
  [[maybe_unused]] const uint32_t result_10 = c.r3.u32;
  const uint32_t method_19 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579F80
  const uint32_t method_20 = pvz::guest::Read(b, uint32_t(method_19 + 0x00000008)); // 82579F84
  Call(c, b,
       [address = method_20](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579F90, {result_2, 0x00000009, 0x8207C748, c.r6.u32});
  [[maybe_unused]] const uint32_t result_11 = c.r3.u32;
  const uint32_t method_21 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579FA0
  const uint32_t method_22 = pvz::guest::Read(b, uint32_t(method_21 + 0x00000010)); // 82579FA4
  Call(c, b,
       [address = method_22](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579FB0, {result_2, 0x00000009, 0x82575F28, c.r6.u32});
  [[maybe_unused]] const uint32_t result_12 = c.r3.u32;
  const uint32_t method_23 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579FB8
  const uint32_t method_24 = pvz::guest::Read(b, uint32_t(method_23 + 0x0000002C)); // 82579FBC
  Call(c, b,
       [address = method_24](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579FC8, {result_2, 0x00000004, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_13 = c.r3.u32;
  const uint32_t method_25 = pvz::guest::Read(b, uint32_t(method_23 + 0x00000008)); // 82579FC8
  Call(c, b,
       [address = method_25](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579FE0, {result_2, 0x00000001, result_13, c.r6.u32});
  [[maybe_unused]] const uint32_t result_14 = c.r3.u32;
  const uint32_t method_26 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 82579FE8
  const uint32_t method_27 = pvz::guest::Read(b, uint32_t(method_26 + 0x0000002C)); // 82579FEC
  Call(c, b,
       [address = method_27](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x82579FF8, {result_2, 0x0000000A, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_15 = c.r3.u32;
  const uint32_t method_28 = pvz::guest::Read(b, uint32_t(method_26 + 0x00000008)); // 82579FF8
  Call(c, b,
       [address = method_28](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A010, {result_2, 0x00000002, result_15, c.r6.u32});
  [[maybe_unused]] const uint32_t result_16 = c.r3.u32;
  const uint32_t method_29 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 8257A018
  const uint32_t method_30 = pvz::guest::Read(b, uint32_t(method_29 + 0x0000002C)); // 8257A01C
  Call(c, b,
       [address = method_30](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A028, {result_2, 0x00000009, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_17 = c.r3.u32;
  const uint32_t method_31 = pvz::guest::Read(b, uint32_t(method_29 + 0x00000008)); // 8257A028
  Call(c, b,
       [address = method_31](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A040, {result_2, 0x00000004, result_17, c.r6.u32});
  [[maybe_unused]] const uint32_t result_18 = c.r3.u32;
  const uint32_t method_32 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 8257A048
  const uint32_t method_33 = pvz::guest::Read(b, uint32_t(method_32 + 0x0000002C)); // 8257A04C
  Call(c, b,
       [address = method_33](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A058, {result_2, 0x00000005, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_19 = c.r3.u32;
  const uint32_t method_34 = pvz::guest::Read(b, uint32_t(method_32 + 0x00000008)); // 8257A058
  Call(c, b,
       [address = method_34](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A070, {result_2, 0x00000005, result_19, c.r6.u32});
  [[maybe_unused]] const uint32_t result_20 = c.r3.u32;
  const uint32_t method_35 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 8257A078
  const uint32_t method_36 = pvz::guest::Read(b, uint32_t(method_35 + 0x0000002C)); // 8257A07C
  Call(c, b,
       [address = method_36](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A088, {result_2, 0x00000006, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_21 = c.r3.u32;
  const uint32_t method_37 = pvz::guest::Read(b, uint32_t(method_35 + 0x00000008)); // 8257A088
  Call(c, b,
       [address = method_37](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A0A0, {result_2, 0x00000006, result_21, c.r6.u32});
  [[maybe_unused]] const uint32_t result_22 = c.r3.u32;
  const uint32_t method_38 = pvz::guest::Read(b, uint32_t(result_2 + 0x00000000));  // 8257A0A8
  const uint32_t method_39 = pvz::guest::Read(b, uint32_t(method_38 + 0x0000002C)); // 8257A0AC
  Call(c, b,
       [address = method_39](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A0B8, {result_2, 0x0000000B, c.r5.u32, c.r6.u32});
  [[maybe_unused]] const uint32_t result_23 = c.r3.u32;
  const uint32_t method_40 = pvz::guest::Read(b, uint32_t(method_38 + 0x00000008)); // 8257A0B8
  Call(c, b,
       [address = method_40](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A0D0, {result_2, 0x00000003, result_23, c.r6.u32});
  [[maybe_unused]] const uint32_t result_24 = c.r3.u32;
  const uint32_t method_41 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A0E8
  const uint32_t method_42 = pvz::guest::Read(b, uint32_t(method_41 + 0x00000008)); // 8257A0EC
  Call(c, b,
       [address = method_42](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A0F8, {entry_r4, 0x8207C73C, 0x00000001, 0x00000001});
  [[maybe_unused]] const uint32_t result_25 = c.r3.u32;
  const uint32_t method_43 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A110
  const uint32_t method_44 = pvz::guest::Read(b, uint32_t(method_43 + 0x00000008)); // 8257A114
  Call(c, b,
       [address = method_44](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A120, {entry_r4, 0x8207C734, 0x00000002, 0x00000002});
  [[maybe_unused]] const uint32_t result_26 = c.r3.u32;
  const uint32_t method_45 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A138
  const uint32_t method_46 = pvz::guest::Read(b, uint32_t(method_45 + 0x00000008)); // 8257A13C
  Call(c, b,
       [address = method_46](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A148, {entry_r4, 0x8207C72C, 0x00000004, 0x00000004});
  [[maybe_unused]] const uint32_t result_27 = c.r3.u32;
  const uint32_t method_47 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A160
  const uint32_t method_48 = pvz::guest::Read(b, uint32_t(method_47 + 0x00000008)); // 8257A164
  Call(c, b,
       [address = method_48](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A170, {entry_r4, 0x8207C720, 0x00000005, 0x00000005});
  [[maybe_unused]] const uint32_t result_28 = c.r3.u32;
  const uint32_t method_49 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A188
  const uint32_t method_50 = pvz::guest::Read(b, uint32_t(method_49 + 0x00000008)); // 8257A18C
  Call(c, b,
       [address = method_50](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A198, {entry_r4, 0x8207C714, 0x00000006, 0x00000006});
  [[maybe_unused]] const uint32_t result_29 = c.r3.u32;
  const uint32_t method_51 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A1B0
  const uint32_t method_52 = pvz::guest::Read(b, uint32_t(method_51 + 0x00000008)); // 8257A1B4
  Call(c, b,
       [address = method_52](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A1C0, {entry_r4, 0x8207C708, 0x00000003, 0x00000003});
  [[maybe_unused]] const uint32_t result_30 = c.r3.u32;
  const uint32_t method_53 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A1D8
  const uint32_t method_54 = pvz::guest::Read(b, uint32_t(method_53 + 0x0000000C)); // 8257A1DC
  Call(c, b,
       [address = method_54](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A1E8, {entry_r4, 0x8207C700, 0x8207C720, 0x00000000});
  [[maybe_unused]] const uint32_t result_31 = c.r3.u32;
  const uint32_t method_55 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A1E8
  const uint32_t method_56 = pvz::guest::Read(b, uint32_t(method_55 + 0x0000000C)); // 8257A1FC
  Call(c, b,
       [address = method_56](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A208, {entry_r4, 0x8207C700, 0x8207C714, 0x00000000});
  [[maybe_unused]] const uint32_t result_32 = c.r3.u32;
  const uint32_t method_57 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A208
  const uint32_t method_58 = pvz::guest::Read(b, uint32_t(method_57 + 0x0000000C)); // 8257A21C
  Call(c, b,
       [address = method_58](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A228, {entry_r4, 0x8207C700, 0x8207C708, 0x00000000});
  [[maybe_unused]] const uint32_t result_33 = c.r3.u32;
  const uint32_t method_59 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A230
  const uint32_t method_60 = pvz::guest::Read(b, uint32_t(method_59 + 0x0000000C)); // 8257A244
  Call(c, b,
       [address = method_60](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A250, {entry_r4, 0x8207C758, 0x8207C6F4, 0x00000000});
  [[maybe_unused]] const uint32_t result_34 = c.r3.u32;
  const uint32_t method_61 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A264
  const uint32_t method_62 = pvz::guest::Read(b, uint32_t(method_61 + 0x0000000C)); // 8257A268
  Call(c, b,
       [address = method_62](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A274, {entry_r4, 0x8207C758, 0x8207C6D4, 0x00000007});
  [[maybe_unused]] const uint32_t result_35 = c.r3.u32;
  const uint32_t method_63 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A28C
  const uint32_t method_64 = pvz::guest::Read(b, uint32_t(method_63 + 0x0000000C)); // 8257A290
  Call(c, b,
       [address = method_64](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A29C, {entry_r4, 0x8207C6F4, 0x8207C6BC, 0x00000000});
  [[maybe_unused]] const uint32_t result_36 = c.r3.u32;
  const uint32_t method_65 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A2B4
  const uint32_t method_66 = pvz::guest::Read(b, uint32_t(method_65 + 0x0000000C)); // 8257A2B8
  Call(c, b,
       [address = method_66](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A2C4, {entry_r4, 0x8207C6F4, 0x8207C6A8, 0x00000000});
  [[maybe_unused]] const uint32_t result_37 = c.r3.u32;
  const uint32_t method_67 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A2DC
  const uint32_t method_68 = pvz::guest::Read(b, uint32_t(method_67 + 0x0000000C)); // 8257A2E0
  Call(c, b,
       [address = method_68](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A2EC, {entry_r4, 0x8207C6F4, 0x8207C690, 0x00000000});
  [[maybe_unused]] const uint32_t result_38 = c.r3.u32;
  const uint32_t method_69 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A304
  const uint32_t method_70 = pvz::guest::Read(b, uint32_t(method_69 + 0x0000000C)); // 8257A308
  Call(c, b,
       [address = method_70](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A314, {entry_r4, 0x8207C6F4, 0x8207C67C, 0x00000000});
  [[maybe_unused]] const uint32_t result_39 = c.r3.u32;
  const uint32_t method_71 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A32C
  const uint32_t method_72 = pvz::guest::Read(b, uint32_t(method_71 + 0x0000000C)); // 8257A330
  Call(c, b,
       [address = method_72](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A33C, {entry_r4, 0x8207C6F4, 0x8207C66C, 0x00000000});
  [[maybe_unused]] const uint32_t result_40 = c.r3.u32;
  const uint32_t method_73 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A354
  const uint32_t method_74 = pvz::guest::Read(b, uint32_t(method_73 + 0x0000000C)); // 8257A358
  Call(c, b,
       [address = method_74](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A364, {entry_r4, 0x8207C6F4, 0x8207C658, 0x00000000});
  [[maybe_unused]] const uint32_t result_41 = c.r3.u32;
  const uint32_t method_75 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A374
  const uint32_t method_76 = pvz::guest::Read(b, uint32_t(method_75 + 0x0000000C)); // 8257A37C
  Call(c, b,
       [address = method_76](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A388, {entry_r4, 0x8207C66C, 0x8207C63C, 0x0000003A});
  [[maybe_unused]] const uint32_t result_42 = c.r3.u32;
  const uint32_t method_77 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A39C
  const uint32_t method_78 = pvz::guest::Read(b, uint32_t(method_77 + 0x0000000C)); // 8257A3A0
  Call(c, b,
       [address = method_78](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A3AC, {entry_r4, 0x8207C658, 0x8207C62C, 0x0000003D});
  [[maybe_unused]] const uint32_t result_43 = c.r3.u32;
  const uint32_t method_79 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A3C0
  const uint32_t method_80 = pvz::guest::Read(b, uint32_t(method_79 + 0x0000000C)); // 8257A3C4
  Call(c, b,
       [address = method_80](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A3D0, {entry_r4, 0x8207C658, 0x8207C618, 0x0000003D});
  [[maybe_unused]] const uint32_t result_44 = c.r3.u32;
  const uint32_t method_81 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A3E4
  const uint32_t method_82 = pvz::guest::Read(b, uint32_t(method_81 + 0x0000000C)); // 8257A3E8
  Call(c, b,
       [address = method_82](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A3F4, {entry_r4, 0x8207C6BC, 0x8207C608, 0x00000000});
  [[maybe_unused]] const uint32_t result_45 = c.r3.u32;
  const uint32_t method_83 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A408
  const uint32_t method_84 = pvz::guest::Read(b, uint32_t(method_83 + 0x0000000C)); // 8257A40C
  Call(c, b,
       [address = method_84](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A418, {entry_r4, 0x8207C6BC, 0x8207C5FC, 0x00000000});
  [[maybe_unused]] const uint32_t result_46 = c.r3.u32;
  const uint32_t method_85 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A42C
  const uint32_t method_86 = pvz::guest::Read(b, uint32_t(method_85 + 0x0000000C)); // 8257A430
  Call(c, b,
       [address = method_86](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A43C, {entry_r4, 0x8207C6A8, 0x8207C5F0, 0x00000008});
  [[maybe_unused]] const uint32_t result_47 = c.r3.u32;
  const uint32_t method_87 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A450
  const uint32_t method_88 = pvz::guest::Read(b, uint32_t(method_87 + 0x0000000C)); // 8257A454
  Call(c, b,
       [address = method_88](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A460, {entry_r4, 0x8207C6A8, 0x8207C5D4, 0x0000000A});
  [[maybe_unused]] const uint32_t result_48 = c.r3.u32;
  const uint32_t method_89 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A474
  const uint32_t method_90 = pvz::guest::Read(b, uint32_t(method_89 + 0x0000000C)); // 8257A478
  Call(c, b,
       [address = method_90](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A484, {entry_r4, 0x8207C690, 0x8207C5CC, 0x00000008});
  [[maybe_unused]] const uint32_t result_49 = c.r3.u32;
  const uint32_t method_91 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A498
  const uint32_t method_92 = pvz::guest::Read(b, uint32_t(method_91 + 0x0000000C)); // 8257A49C
  Call(c, b,
       [address = method_92](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A4A8, {entry_r4, 0x8207C690, 0x8207C5C0, 0x00000009});
  [[maybe_unused]] const uint32_t result_50 = c.r3.u32;
  const uint32_t method_93 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A4B8
  const uint32_t method_94 = pvz::guest::Read(b, uint32_t(method_93 + 0x0000000C)); // 8257A4C0
  Call(c, b,
       [address = method_94](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A4CC, {entry_r4, 0x8207C67C, 0x8207C5A0, 0x0000000B});
  [[maybe_unused]] const uint32_t result_51 = c.r3.u32;
  const uint32_t method_95 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A4E0
  const uint32_t method_96 = pvz::guest::Read(b, uint32_t(method_95 + 0x0000000C)); // 8257A4E4
  Call(c, b,
       [address = method_96](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A4F0, {entry_r4, 0x8207C67C, 0x8207C56C, 0x0000000B});
  [[maybe_unused]] const uint32_t result_52 = c.r3.u32;
  const uint32_t method_97 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));  // 8257A50C
  const uint32_t method_98 = pvz::guest::Read(b, uint32_t(method_97 + 0x0000000C)); // 8257A510
  Call(c, b,
       [address = method_98](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A51C, {entry_r4, 0x8207C560, 0x8207C538, 0x0000000C});
  [[maybe_unused]] const uint32_t result_53 = c.r3.u32;
  const uint32_t method_99 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A530
  const uint32_t method_100 = pvz::guest::Read(b, uint32_t(method_99 + 0x0000000C)); // 8257A534
  Call(c, b,
       [address = method_100](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A540, {entry_r4, 0x8207C560, 0x8207C50C, 0x0000000D});
  [[maybe_unused]] const uint32_t result_54 = c.r3.u32;
  const uint32_t method_101 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A560
  const uint32_t method_102 = pvz::guest::Read(b, uint32_t(method_101 + 0x0000000C)); // 8257A564
  Call(c, b,
       [address = method_102](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A570, {entry_r4, 0x8207C4E8, 0x8207C4FC, 0x00000000});
  [[maybe_unused]] const uint32_t result_55 = c.r3.u32;
  const uint32_t method_103 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A584
  const uint32_t method_104 = pvz::guest::Read(b, uint32_t(method_103 + 0x0000000C)); // 8257A588
  Call(c, b,
       [address = method_104](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A594, {entry_r4, 0x8207C4E8, 0x8207C4BC, 0x00000007});
  [[maybe_unused]] const uint32_t result_56 = c.r3.u32;
  const uint32_t method_105 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A5A8
  const uint32_t method_106 = pvz::guest::Read(b, uint32_t(method_105 + 0x0000000C)); // 8257A5AC
  Call(c, b,
       [address = method_106](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A5B8, {entry_r4, 0x8207C4FC, 0x8207C4AC, 0x0000000E});
  [[maybe_unused]] const uint32_t result_57 = c.r3.u32;
  const uint32_t method_107 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A5CC
  const uint32_t method_108 = pvz::guest::Read(b, uint32_t(method_107 + 0x0000000C)); // 8257A5D0
  Call(c, b,
       [address = method_108](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A5DC, {entry_r4, 0x8207C4FC, 0x8207C488, 0x0000000E});
  [[maybe_unused]] const uint32_t result_58 = c.r3.u32;
  const uint32_t method_109 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A5F8
  const uint32_t method_110 = pvz::guest::Read(b, uint32_t(method_109 + 0x0000000C)); // 8257A5FC
  Call(c, b,
       [address = method_110](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A608, {entry_r4, 0x8207C47C, 0x8207C45C, 0x00000013});
  [[maybe_unused]] const uint32_t result_59 = c.r3.u32;
  const uint32_t method_111 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A61C
  const uint32_t method_112 = pvz::guest::Read(b, uint32_t(method_111 + 0x0000000C)); // 8257A620
  Call(c, b,
       [address = method_112](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A62C, {entry_r4, 0x8207C47C, 0x8207C428, 0x00000013});
  [[maybe_unused]] const uint32_t result_60 = c.r3.u32;
  const uint32_t method_113 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A640
  const uint32_t method_114 = pvz::guest::Read(b, uint32_t(method_113 + 0x0000000C)); // 8257A644
  Call(c, b,
       [address = method_114](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A650, {entry_r4, 0x8207C47C, 0x8207C3F4, 0x00000013});
  [[maybe_unused]] const uint32_t result_61 = c.r3.u32;
  const uint32_t method_115 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A664
  const uint32_t method_116 = pvz::guest::Read(b, uint32_t(method_115 + 0x0000000C)); // 8257A668
  Call(c, b,
       [address = method_116](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A674, {entry_r4, 0x8207C47C, 0x8207C3B0, 0x00000013});
  [[maybe_unused]] const uint32_t result_62 = c.r3.u32;
  const uint32_t method_117 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A688
  const uint32_t method_118 = pvz::guest::Read(b, uint32_t(method_117 + 0x0000000C)); // 8257A68C
  Call(c, b,
       [address = method_118](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A698, {entry_r4, 0x8207C47C, 0x8207C370, 0x00000013});
  [[maybe_unused]] const uint32_t result_63 = c.r3.u32;
  const uint32_t method_119 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A6AC
  const uint32_t method_120 = pvz::guest::Read(b, uint32_t(method_119 + 0x0000000C)); // 8257A6B0
  Call(c, b,
       [address = method_120](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A6BC, {entry_r4, 0x8207C47C, 0x8207C320, 0x00000013});
  [[maybe_unused]] const uint32_t result_64 = c.r3.u32;
  const uint32_t method_121 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A6D0
  const uint32_t method_122 = pvz::guest::Read(b, uint32_t(method_121 + 0x0000000C)); // 8257A6D4
  Call(c, b,
       [address = method_122](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A6E0, {entry_r4, 0x8207C47C, 0x8207C2D0, 0x00000013});
  [[maybe_unused]] const uint32_t result_65 = c.r3.u32;
  const uint32_t method_123 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A6F4
  const uint32_t method_124 = pvz::guest::Read(b, uint32_t(method_123 + 0x0000000C)); // 8257A6F8
  Call(c, b,
       [address = method_124](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A704, {entry_r4, 0x8207C47C, 0x8207C268, 0x00000013});
  [[maybe_unused]] const uint32_t result_66 = c.r3.u32;
  const uint32_t method_125 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A724
  const uint32_t method_126 = pvz::guest::Read(b, uint32_t(method_125 + 0x0000000C)); // 8257A728
  Call(c, b,
       [address = method_126](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A734, {entry_r4, 0x8207C244, 0x8207C258, 0x00000000});
  [[maybe_unused]] const uint32_t result_67 = c.r3.u32;
  const uint32_t method_127 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A740
  const uint32_t method_128 = pvz::guest::Read(b, uint32_t(method_127 + 0x0000000C)); // 8257A74C
  Call(c, b,
       [address = method_128](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A758, {entry_r4, 0x8207C244, 0x8207C218, 0x00000007});
  [[maybe_unused]] const uint32_t result_68 = c.r3.u32;
  const uint32_t method_129 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A76C
  const uint32_t method_130 = pvz::guest::Read(b, uint32_t(method_129 + 0x0000000C)); // 8257A770
  Call(c, b,
       [address = method_130](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A77C, {entry_r4, 0x8207C258, 0x8207C200, 0x00000014});
  [[maybe_unused]] const uint32_t result_69 = c.r3.u32;
  const uint32_t method_131 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A798
  const uint32_t method_132 = pvz::guest::Read(b, uint32_t(method_131 + 0x0000000C)); // 8257A79C
  Call(c, b,
       [address = method_132](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A7A8, {entry_r4, 0x8207C1E0, 0x8207C1EC, 0x00000000});
  [[maybe_unused]] const uint32_t result_70 = c.r3.u32;
  const uint32_t method_133 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A7BC
  const uint32_t method_134 = pvz::guest::Read(b, uint32_t(method_133 + 0x0000000C)); // 8257A7C0
  Call(c, b,
       [address = method_134](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A7CC, {entry_r4, 0x8207C1EC, 0x8207C1D4, 0x0000000F});
  [[maybe_unused]] const uint32_t result_71 = c.r3.u32;
  const uint32_t method_135 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A7E0
  const uint32_t method_136 = pvz::guest::Read(b, uint32_t(method_135 + 0x0000000C)); // 8257A7E4
  Call(c, b,
       [address = method_136](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A7F0, {entry_r4, 0x8207C1EC, 0x8207C1CC, 0x00000010});
  [[maybe_unused]] const uint32_t result_72 = c.r3.u32;
  const uint32_t method_137 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A804
  const uint32_t method_138 = pvz::guest::Read(b, uint32_t(method_137 + 0x0000000C)); // 8257A808
  Call(c, b,
       [address = method_138](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A814, {entry_r4, 0x8207C1EC, 0x8207C1C0, 0x00000011});
  [[maybe_unused]] const uint32_t result_73 = c.r3.u32;
  const uint32_t method_139 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A828
  const uint32_t method_140 = pvz::guest::Read(b, uint32_t(method_139 + 0x0000000C)); // 8257A82C
  Call(c, b,
       [address = method_140](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A838, {entry_r4, 0x8207C1EC, 0x8207C1B4, 0x00000012});
  [[maybe_unused]] const uint32_t result_74 = c.r3.u32;
  const uint32_t method_141 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A850
  const uint32_t method_142 = pvz::guest::Read(b, uint32_t(method_141 + 0x0000000C)); // 8257A854
  Call(c, b,
       [address = method_142](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A860, {entry_r4, 0x8207C1A4, 0x8207C700, 0x00000000});
  [[maybe_unused]] const uint32_t result_75 = c.r3.u32;
  const uint32_t method_143 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A860
  const uint32_t method_144 = pvz::guest::Read(b, uint32_t(method_143 + 0x0000000C)); // 8257A874
  Call(c, b,
       [address = method_144](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A880, {entry_r4, 0x8207C1A4, 0x8207C72C, 0x00000000});
  [[maybe_unused]] const uint32_t result_76 = c.r3.u32;
  const uint32_t method_145 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A884
  const uint32_t method_146 = pvz::guest::Read(b, uint32_t(method_145 + 0x0000000C)); // 8257A894
  Call(c, b,
       [address = method_146](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A8A0, {entry_r4, 0x8207C1A4, 0x8207C734, 0x00000000});
  [[maybe_unused]] const uint32_t result_77 = c.r3.u32;
  const uint32_t method_147 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A8A0
  const uint32_t method_148 = pvz::guest::Read(b, uint32_t(method_147 + 0x0000000C)); // 8257A8B4
  Call(c, b,
       [address = method_148](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A8C0, {entry_r4, 0x8207C1A4, 0x8207C73C, 0x00000000});
  [[maybe_unused]] const uint32_t result_78 = c.r3.u32;
  const uint32_t method_149 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A8D4
  const uint32_t method_150 = pvz::guest::Read(b, uint32_t(method_149 + 0x0000000C)); // 8257A8D8
  Call(c, b,
       [address = method_150](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A8E4, {entry_r4, 0x8207C1A4, 0x8207C194, 0x00000000});
  [[maybe_unused]] const uint32_t result_79 = c.r3.u32;
  const uint32_t method_151 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A8FC
  const uint32_t method_152 = pvz::guest::Read(b, uint32_t(method_151 + 0x0000000C)); // 8257A900
  Call(c, b,
       [address = method_152](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A90C, {entry_r4, 0x8207C184, 0x8207C1A4, 0x00000000});
  [[maybe_unused]] const uint32_t result_80 = c.r3.u32;
  const uint32_t method_153 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A920
  const uint32_t method_154 = pvz::guest::Read(b, uint32_t(method_153 + 0x0000000C)); // 8257A924
  Call(c, b,
       [address = method_154](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A930, {entry_r4, 0x8207C184, 0x8207C168, 0x0000003B});
  [[maybe_unused]] const uint32_t result_81 = c.r3.u32;
  const uint32_t method_155 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A944
  const uint32_t method_156 = pvz::guest::Read(b, uint32_t(method_155 + 0x0000000C)); // 8257A948
  Call(c, b,
       [address = method_156](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A954, {entry_r4, 0x8207C184, 0x8207C134, 0x0000003B});
  [[maybe_unused]] const uint32_t result_82 = c.r3.u32;
  const uint32_t method_157 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A968
  const uint32_t method_158 = pvz::guest::Read(b, uint32_t(method_157 + 0x0000000C)); // 8257A96C
  Call(c, b,
       [address = method_158](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A978, {entry_r4, 0x8207C184, 0x8207C120, 0x00000015});
  [[maybe_unused]] const uint32_t result_83 = c.r3.u32;
  const uint32_t method_159 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A98C
  const uint32_t method_160 = pvz::guest::Read(b, uint32_t(method_159 + 0x0000000C)); // 8257A990
  Call(c, b,
       [address = method_160](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A99C, {entry_r4, 0x8207C184, 0x8207C10C, 0x00000016});
  [[maybe_unused]] const uint32_t result_84 = c.r3.u32;
  const uint32_t method_161 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A9BC
  const uint32_t method_162 = pvz::guest::Read(b, uint32_t(method_161 + 0x0000000C)); // 8257A9C0
  Call(c, b,
       [address = method_162](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A9CC, {entry_r4, 0x8207C0E8, 0x8207C0FC, 0x00000000});
  [[maybe_unused]] const uint32_t result_85 = c.r3.u32;
  const uint32_t method_163 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257A9E0
  const uint32_t method_164 = pvz::guest::Read(b, uint32_t(method_163 + 0x0000000C)); // 8257A9E4
  Call(c, b,
       [address = method_164](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257A9F0, {entry_r4, 0x8207C0E8, 0x8207C0BC, 0x00000007});
  [[maybe_unused]] const uint32_t result_86 = c.r3.u32;
  const uint32_t method_165 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AA08
  const uint32_t method_166 = pvz::guest::Read(b, uint32_t(method_165 + 0x0000000C)); // 8257AA0C
  Call(c, b,
       [address = method_166](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AA18, {entry_r4, 0x8207C0FC, 0x8207C0B0, 0x0000003C});
  [[maybe_unused]] const uint32_t result_87 = c.r3.u32;
  const uint32_t method_167 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AA30
  const uint32_t method_168 = pvz::guest::Read(b, uint32_t(method_167 + 0x0000000C)); // 8257AA34
  Call(c, b,
       [address = method_168](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AA40, {entry_r4, 0x8207C0A4, 0x8207C184, 0x00000000});
  [[maybe_unused]] const uint32_t result_88 = c.r3.u32;
  const uint32_t method_169 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AA54
  const uint32_t method_170 = pvz::guest::Read(b, uint32_t(method_169 + 0x0000000C)); // 8257AA58
  Call(c, b,
       [address = method_170](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AA64, {entry_r4, 0x8207C0A4, 0x8207C090, 0x00000017});
  [[maybe_unused]] const uint32_t result_89 = c.r3.u32;
  const uint32_t method_171 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AA78
  const uint32_t method_172 = pvz::guest::Read(b, uint32_t(method_171 + 0x0000000C)); // 8257AA7C
  Call(c, b,
       [address = method_172](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AA88, {entry_r4, 0x8207C0A4, 0x8207C07C, 0x00000018});
  [[maybe_unused]] const uint32_t result_90 = c.r3.u32;
  const uint32_t method_173 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AA9C
  const uint32_t method_174 = pvz::guest::Read(b, uint32_t(method_173 + 0x0000000C)); // 8257AAA0
  Call(c, b,
       [address = method_174](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AAAC, {entry_r4, 0x8207C0A4, 0x8207C06C, 0x00000019});
  [[maybe_unused]] const uint32_t result_91 = c.r3.u32;
  const uint32_t method_175 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AAC0
  const uint32_t method_176 = pvz::guest::Read(b, uint32_t(method_175 + 0x0000000C)); // 8257AAC4
  Call(c, b,
       [address = method_176](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AAD0, {entry_r4, 0x8207C0A4, 0x8207C05C, 0x0000001A});
  [[maybe_unused]] const uint32_t result_92 = c.r3.u32;
  const uint32_t method_177 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AAE4
  const uint32_t method_178 = pvz::guest::Read(b, uint32_t(method_177 + 0x0000000C)); // 8257AAE8
  Call(c, b,
       [address = method_178](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AAF4, {entry_r4, 0x8207C0A4, 0x8207C04C, 0x0000001B});
  [[maybe_unused]] const uint32_t result_93 = c.r3.u32;
  const uint32_t method_179 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AB0C
  const uint32_t method_180 = pvz::guest::Read(b, uint32_t(method_179 + 0x0000000C)); // 8257AB10
  Call(c, b,
       [address = method_180](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AB1C, {entry_r4, 0x8207C040, 0x8207C0A4, 0x00000000});
  [[maybe_unused]] const uint32_t result_94 = c.r3.u32;
  const uint32_t method_181 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AB30
  const uint32_t method_182 = pvz::guest::Read(b, uint32_t(method_181 + 0x0000000C)); // 8257AB34
  Call(c, b,
       [address = method_182](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AB40, {entry_r4, 0x8207C040, 0x8207C010, 0x0000001C});
  [[maybe_unused]] const uint32_t result_95 = c.r3.u32;
  const uint32_t method_183 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AB58
  const uint32_t method_184 = pvz::guest::Read(b, uint32_t(method_183 + 0x0000000C)); // 8257AB5C
  Call(c, b,
       [address = method_184](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AB68, {entry_r4, 0x8207C004, 0x8207C040, 0x00000000});
  [[maybe_unused]] const uint32_t result_96 = c.r3.u32;
  const uint32_t method_185 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AB7C
  const uint32_t method_186 = pvz::guest::Read(b, uint32_t(method_185 + 0x0000000C)); // 8257AB80
  Call(c, b,
       [address = method_186](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AB8C, {entry_r4, 0x8207C004, 0x8207BFE8, 0x0000001D});
  [[maybe_unused]] const uint32_t result_97 = c.r3.u32;
  const uint32_t method_187 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ABA0
  const uint32_t method_188 = pvz::guest::Read(b, uint32_t(method_187 + 0x0000000C)); // 8257ABA4
  Call(c, b,
       [address = method_188](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ABB0, {entry_r4, 0x8207C004, 0x8207BFCC, 0x0000001E});
  [[maybe_unused]] const uint32_t result_98 = c.r3.u32;
  const uint32_t method_189 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ABC4
  const uint32_t method_190 = pvz::guest::Read(b, uint32_t(method_189 + 0x0000000C)); // 8257ABC8
  Call(c, b,
       [address = method_190](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ABD4, {entry_r4, 0x8207C004, 0x8207BFB0, 0x0000001F});
  [[maybe_unused]] const uint32_t result_99 = c.r3.u32;
  const uint32_t method_191 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ABEC
  const uint32_t method_192 = pvz::guest::Read(b, uint32_t(method_191 + 0x0000000C)); // 8257ABF0
  Call(c, b,
       [address = method_192](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ABFC, {entry_r4, 0x8207BFA4, 0x8207C004, 0x00000000});
  [[maybe_unused]] const uint32_t result_100 = c.r3.u32;
  const uint32_t method_193 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AC10
  const uint32_t method_194 = pvz::guest::Read(b, uint32_t(method_193 + 0x0000000C)); // 8257AC14
  Call(c, b,
       [address = method_194](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AC20, {entry_r4, 0x8207BFA4, 0x8207BF88, 0x00000020});
  [[maybe_unused]] const uint32_t result_101 = c.r3.u32;
  const uint32_t method_195 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AC34
  const uint32_t method_196 = pvz::guest::Read(b, uint32_t(method_195 + 0x0000000C)); // 8257AC38
  Call(c, b,
       [address = method_196](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AC44, {entry_r4, 0x8207BFA4, 0x8207BF6C, 0x00000021});
  [[maybe_unused]] const uint32_t result_102 = c.r3.u32;
  const uint32_t method_197 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AC50
  const uint32_t method_198 = pvz::guest::Read(b, uint32_t(method_197 + 0x0000000C)); // 8257AC60
  Call(c, b,
       [address = method_198](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AC6C, {entry_r4, 0x8207BF60, 0x8207BFA4, 0x00000000});
  [[maybe_unused]] const uint32_t result_103 = c.r3.u32;
  const uint32_t method_199 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AC80
  const uint32_t method_200 = pvz::guest::Read(b, uint32_t(method_199 + 0x0000000C)); // 8257AC84
  Call(c, b,
       [address = method_200](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AC90, {entry_r4, 0x8207BF60, 0x8207BF40, 0x00000022});
  [[maybe_unused]] const uint32_t result_104 = c.r3.u32;
  const uint32_t method_201 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ACA4
  const uint32_t method_202 = pvz::guest::Read(b, uint32_t(method_201 + 0x0000000C)); // 8257ACA8
  Call(c, b,
       [address = method_202](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ACB4, {entry_r4, 0x8207BF60, 0x8207BF20, 0x00000023});
  [[maybe_unused]] const uint32_t result_105 = c.r3.u32;
  const uint32_t method_203 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ACCC
  const uint32_t method_204 = pvz::guest::Read(b, uint32_t(method_203 + 0x0000000C)); // 8257ACD0
  Call(c, b,
       [address = method_204](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ACDC, {entry_r4, 0x8207BF14, 0x8207BF60, 0x00000000});
  [[maybe_unused]] const uint32_t result_106 = c.r3.u32;
  const uint32_t method_205 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ACF0
  const uint32_t method_206 = pvz::guest::Read(b, uint32_t(method_205 + 0x0000000C)); // 8257ACF4
  Call(c, b,
       [address = method_206](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AD00, {entry_r4, 0x8207BF14, 0x8207BEF8, 0x00000024});
  [[maybe_unused]] const uint32_t result_107 = c.r3.u32;
  const uint32_t method_207 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AD14
  const uint32_t method_208 = pvz::guest::Read(b, uint32_t(method_207 + 0x0000000C)); // 8257AD18
  Call(c, b,
       [address = method_208](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AD24, {entry_r4, 0x8207BF14, 0x8207BEDC, 0x00000025});
  [[maybe_unused]] const uint32_t result_108 = c.r3.u32;
  const uint32_t method_209 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AD38
  const uint32_t method_210 = pvz::guest::Read(b, uint32_t(method_209 + 0x0000000C)); // 8257AD3C
  Call(c, b,
       [address = method_210](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AD48, {entry_r4, 0x8207BF14, 0x8207BEBC, 0x00000026});
  [[maybe_unused]] const uint32_t result_109 = c.r3.u32;
  const uint32_t method_211 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AD5C
  const uint32_t method_212 = pvz::guest::Read(b, uint32_t(method_211 + 0x0000000C)); // 8257AD60
  Call(c, b,
       [address = method_212](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AD6C, {entry_r4, 0x8207BF14, 0x8207BE9C, 0x00000027});
  [[maybe_unused]] const uint32_t result_110 = c.r3.u32;
  const uint32_t method_213 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AD84
  const uint32_t method_214 = pvz::guest::Read(b, uint32_t(method_213 + 0x0000000C)); // 8257AD88
  Call(c, b,
       [address = method_214](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AD94, {entry_r4, 0x8207BE90, 0x8207BF14, 0x00000000});
  [[maybe_unused]] const uint32_t result_111 = c.r3.u32;
  const uint32_t method_215 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AD94
  const uint32_t method_216 = pvz::guest::Read(b, uint32_t(method_215 + 0x0000000C)); // 8257ADAC
  Call(c, b,
       [address = method_216](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ADB8, {entry_r4, 0x8207BE90, 0x8207BE70, 0x00000028});
  [[maybe_unused]] const uint32_t result_112 = c.r3.u32;
  const uint32_t method_217 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ADCC
  const uint32_t method_218 = pvz::guest::Read(b, uint32_t(method_217 + 0x0000000C)); // 8257ADD0
  Call(c, b,
       [address = method_218](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257ADDC, {entry_r4, 0x8207BE90, 0x8207BE50, 0x00000029});
  [[maybe_unused]] const uint32_t result_113 = c.r3.u32;
  const uint32_t method_219 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257ADF4
  const uint32_t method_220 = pvz::guest::Read(b, uint32_t(method_219 + 0x0000000C)); // 8257ADF8
  Call(c, b,
       [address = method_220](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AE04, {entry_r4, 0x8207BE44, 0x8207BE90, 0x00000000});
  [[maybe_unused]] const uint32_t result_114 = c.r3.u32;
  const uint32_t method_221 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AE18
  const uint32_t method_222 = pvz::guest::Read(b, uint32_t(method_221 + 0x0000000C)); // 8257AE1C
  Call(c, b,
       [address = method_222](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AE28, {entry_r4, 0x8207BE44, 0x8207BE24, 0x0000002A});
  [[maybe_unused]] const uint32_t result_115 = c.r3.u32;
  const uint32_t method_223 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AE40
  const uint32_t method_224 = pvz::guest::Read(b, uint32_t(method_223 + 0x0000000C)); // 8257AE44
  Call(c, b,
       [address = method_224](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AE50, {entry_r4, 0x8207BE18, 0x8207BE44, 0x00000000});
  [[maybe_unused]] const uint32_t result_116 = c.r3.u32;
  const uint32_t method_225 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AE64
  const uint32_t method_226 = pvz::guest::Read(b, uint32_t(method_225 + 0x0000000C)); // 8257AE68
  Call(c, b,
       [address = method_226](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AE74, {entry_r4, 0x8207BE18, 0x8207BDFC, 0x0000002B});
  [[maybe_unused]] const uint32_t result_117 = c.r3.u32;
  const uint32_t method_227 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AE8C
  const uint32_t method_228 = pvz::guest::Read(b, uint32_t(method_227 + 0x0000000C)); // 8257AE90
  Call(c, b,
       [address = method_228](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AE9C, {entry_r4, 0x8207BDF0, 0x8207BE18, 0x00000000});
  [[maybe_unused]] const uint32_t result_118 = c.r3.u32;
  const uint32_t method_229 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AEB0
  const uint32_t method_230 = pvz::guest::Read(b, uint32_t(method_229 + 0x0000000C)); // 8257AEB4
  Call(c, b,
       [address = method_230](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AEC0, {entry_r4, 0x8207BDF0, 0x8207BDD4, 0x0000002C});
  [[maybe_unused]] const uint32_t result_119 = c.r3.u32;
  const uint32_t method_231 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AED8
  const uint32_t method_232 = pvz::guest::Read(b, uint32_t(method_231 + 0x0000000C)); // 8257AEDC
  Call(c, b,
       [address = method_232](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AEE8, {entry_r4, 0x8207BDC8, 0x8207BDF0, 0x00000000});
  [[maybe_unused]] const uint32_t result_120 = c.r3.u32;
  const uint32_t method_233 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AEFC
  const uint32_t method_234 = pvz::guest::Read(b, uint32_t(method_233 + 0x0000000C)); // 8257AF00
  Call(c, b,
       [address = method_234](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AF0C, {entry_r4, 0x8207BDC8, 0x8207BDAC, 0x0000002D});
  [[maybe_unused]] const uint32_t result_121 = c.r3.u32;
  const uint32_t method_235 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AF24
  const uint32_t method_236 = pvz::guest::Read(b, uint32_t(method_235 + 0x0000000C)); // 8257AF28
  Call(c, b,
       [address = method_236](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AF34, {entry_r4, 0x8207BDA0, 0x8207BDC8, 0x00000000});
  [[maybe_unused]] const uint32_t result_122 = c.r3.u32;
  const uint32_t method_237 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AF48
  const uint32_t method_238 = pvz::guest::Read(b, uint32_t(method_237 + 0x0000000C)); // 8257AF4C
  Call(c, b,
       [address = method_238](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AF58, {entry_r4, 0x8207BDA0, 0x8207BD84, 0x0000002E});
  [[maybe_unused]] const uint32_t result_123 = c.r3.u32;
  const uint32_t method_239 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AF70
  const uint32_t method_240 = pvz::guest::Read(b, uint32_t(method_239 + 0x0000000C)); // 8257AF74
  Call(c, b,
       [address = method_240](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AF80, {entry_r4, 0x8207BD74, 0x8207BDA0, 0x00000000});
  [[maybe_unused]] const uint32_t result_124 = c.r3.u32;
  const uint32_t method_241 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AF94
  const uint32_t method_242 = pvz::guest::Read(b, uint32_t(method_241 + 0x0000000C)); // 8257AF98
  Call(c, b,
       [address = method_242](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AFA4, {entry_r4, 0x8207BD64, 0x8207BD74, 0x00000000});
  [[maybe_unused]] const uint32_t result_125 = c.r3.u32;
  const uint32_t method_243 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AFA4
  const uint32_t method_244 = pvz::guest::Read(b, uint32_t(method_243 + 0x0000000C)); // 8257AFB8
  Call(c, b,
       [address = method_244](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AFC4, {entry_r4, 0x8207C0B0, 0x8207BD74, 0x00000000});
  [[maybe_unused]] const uint32_t result_126 = c.r3.u32;
  const uint32_t method_245 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AFD8
  const uint32_t method_246 = pvz::guest::Read(b, uint32_t(method_245 + 0x0000000C)); // 8257AFDC
  Call(c, b,
       [address = method_246](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257AFE8, {entry_r4, 0x8207C0B0, 0x8207BD48, 0x0000002F});
  [[maybe_unused]] const uint32_t result_127 = c.r3.u32;
  const uint32_t method_247 = pvz::guest::Read(b, uint32_t(entry_r4 + 0x00000000));   // 8257AFFC
  const uint32_t method_248 = pvz::guest::Read(b, uint32_t(method_247 + 0x0000000C)); // 8257B000
  Call(c, b,
       [address = method_248](PPCContext& ctx, uint8_t* base) {
         ctx.ctr.u64 = address;
         REX_CALL_INDIRECT_FUNC(address);
       },
       0x8257B00C, {entry_r4, 0x8207BD40, 0x8207C0B0, 0x00000000});
  [[maybe_unused]] const uint32_t result_128 = c.r3.u32;
}
void Native_82580718(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, name = c.r4.u32, argument = c.r5.u32;
  Frame f(c, b, 0xA0);
  const uint32_t sp = c.r1.u32;
  uint32_t method;
  if (!name)
    method = At<CfgMachine>(b, self).entry;
  else {
    Call(c, b, sub_821264E0, 0x82580750, {sp + 0x50, name});
    Call(c, b, sub_82579120, 0x8258075C, {self, sp + 0x50});
    method = c.r3.u32;
    Release(c, b, sp + 0x50, 0x82580770);
    if (!method) {
      c.r3.u64 = 0;
      return;
    }
  }
  // A null name preserves the incoming argument register, as the Xbox does.
  Call(c, b, sub_8257EEB0, 0x82580740, {self, method, argument});
  c.r3.u64 = 1;
}
#endif
} // namespace
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b028, P, parser_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly, O, \
                               R)
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b028, P, parser_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,          \
                               noOutputs, NoRanges)
#endif
LEAF(82579250, true, What, r3out, NoRanges, ExceptionWhat)
SNAP(8227D068, true, Native_8227D068)
SNAP(824BB250, true, Native_824BB250)
SNAP(824BB2D0, true, Native_824BB2D0)
SNAP(824BB3C8, true, Native_824BB3C8)
SNAP(824BB448, true, Native_824BB448)
SNAP(824BB550, true, Native_824BB550)
SNAP(824BB840, true, Native_824BB840)
SNAP(824BD360, true, (Deleting<sub_824BB2D0, 0x70, 0x824BD380, 0x824BD390>))
SNAP(825526D8, true, Native_825526D8)
SNAP(82552A90, false, Native_82552A90)
SNAP(82553E48, true, Native_82553E48)
SNAP(82554350, true, Native_82554350)
SNAP(825544A8, true, Native_825544A8)
SNAP(82554938, true, Native_82554938)
SNAP(82554A38, true, Native_82554A38)
SNAP(82555D40, false, (Deleting<sub_82554938, 0x70, 0x82555D60, 0x82555D70>))
SNAP(8256AE68, true, Native_8256AE68)
SNAP(8256AED0, true, Native_8256AED0)
SNAP(8256C570, false, Native_8256C570)
SNAP(82578DC8, true, Native_82578DC8)
SNAP(82578EC0, false, Native_82578EC0)
SNAP(82578F70, false, (NullableDelete<sub_82578EC0, 0x82578F90, 0x82578F98>))
SNAP(825791C0, false, Native_825791C0)
SNAP(82579370, false, Native_82579370)
SNAP(8257C2D8, false, Native_8257C2D8)
SNAP(8257C388, false, Native_8257C388)
SNAP(8257E898, false, Native_8257E898)
SNAP(82579E58, true, Native_82579E58)
SNAP(8257EA30, true, Native_8257EA30)
SNAP(8257EEB0, false, Native_8257EEB0)
SNAP(825806D0, false, (NullableDelete<sub_8257E898, 0x825806F0, 0x825806F8>))
SNAP(82580718, false, Native_82580718)
#undef LEAF
#undef SNAP
