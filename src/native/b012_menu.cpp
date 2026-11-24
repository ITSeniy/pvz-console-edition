// B012. Complete Xbox 584109FF / 0.0.1.4 translations of the menu widget and parser, T20.
// Source of behaviour: generated Xbox bodies only; runtime-data/t20/evidence/manifest.json.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/Menu.h"
#include <array>
#include <bit>
#include <climits>
#include <cmath>
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#include "native/guest_call.h"
PVZ_NATIVE_BATCH(b012)
REX_EXTERN(sub_82125658);
REX_EXTERN(sub_821256C0);
REX_EXTERN(sub_82125760);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_821258D8);
REX_EXTERN(sub_82125F60);
REX_EXTERN(sub_82126350);
REX_EXTERN(sub_821263C8);
REX_EXTERN(sub_821264E0);
REX_EXTERN(sub_821269C0);
REX_EXTERN(sub_82126B38);
REX_EXTERN(sub_82128DB0);
REX_EXTERN(sub_82187D90);
REX_EXTERN(sub_82188F80);
REX_EXTERN(sub_82195E48);
REX_EXTERN(sub_82199CE8);
REX_EXTERN(sub_82199F40);
REX_EXTERN(sub_8219A3D0);
REX_EXTERN(sub_8219F4D0);
REX_EXTERN(sub_821B0F00);
REX_EXTERN(sub_821B4058);
REX_EXTERN(sub_821B40B0);
REX_EXTERN(sub_821B6A50);
REX_EXTERN(sub_821B6B40);
REX_EXTERN(sub_821E1CC8);
REX_EXTERN(sub_821E3338);
REX_EXTERN(sub_8227B408);
REX_EXTERN(sub_82284D98);
REX_EXTERN(sub_82472A98);
REX_EXTERN(sub_82472BF8);
REX_EXTERN(sub_82473E88);
REX_EXTERN(sub_8247A5E0);
REX_EXTERN(sub_82491858);
REX_EXTERN(sub_82491928);
REX_EXTERN(sub_82491DE8);
REX_EXTERN(sub_824922F0);
REX_EXTERN(sub_824923C8);
REX_EXTERN(sub_82492A48);
REX_EXTERN(sub_824930D0);
REX_EXTERN(sub_82493558);
REX_EXTERN(sub_82493E10);
REX_EXTERN(sub_82495498);
REX_EXTERN(sub_82495C10);
REX_EXTERN(sub_82496130);
REX_EXTERN(sub_82496278);
REX_EXTERN(sub_8249D0E8);
REX_EXTERN(sub_824A5F48);
REX_EXTERN(sub_824AABC8);
REX_EXTERN(sub_824AABD0);
REX_EXTERN(sub_824AE730);
REX_EXTERN(sub_824BAF58);
REX_EXTERN(sub_824BAF88);
REX_EXTERN(sub_824BB060);
REX_EXTERN(sub_824BB1A8);
REX_EXTERN(sub_824BB1E0);
REX_EXTERN(sub_824BB210);
REX_EXTERN(sub_824BDCF0);
REX_EXTERN(sub_824BDE48);
REX_EXTERN(sub_824E46C0);
REX_EXTERN(sub_824E4850);
REX_EXTERN(sub_8254C570);
REX_EXTERN(sub_8254C6D0);
REX_EXTERN(sub_8254C810);
REX_EXTERN(sub_8254C848);
REX_EXTERN(sub_8254CD98);
REX_EXTERN(sub_8254CE98);
REX_EXTERN(sub_82551288);
REX_EXTERN(sub_82551408);
REX_EXTERN(sub_82551478);
REX_EXTERN(sub_82551958);
REX_EXTERN(sub_82552100);
REX_EXTERN(sub_82552250);
REX_EXTERN(sub_82552320);
REX_EXTERN(sub_82552660);
REX_EXTERN(sub_82552DB8);
REX_EXTERN(sub_82553110);
REX_EXTERN(sub_825532C8);
REX_EXTERN(sub_82553478);
REX_EXTERN(sub_82553550);
REX_EXTERN(sub_825538C8);
REX_EXTERN(sub_82554A38);
REX_EXTERN(sub_825520B0);
REX_EXTERN(sub_825557B0);
REX_EXTERN(sub_82556598);
REX_EXTERN(sub_82593C08);
REX_EXTERN(sub_82593D98);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9510);
REX_EXTERN(sub_82601FF0);
#endif
namespace {
using namespace pvz::xbox;
using pvz::guest::Read;
using pvz::guest::Write;

const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
const std::array r3Out{pvz::native::RegisterOutput{"r3", &PPCContext::r3, 64, pvz::native::Kind::Unsigned}};
const auto CurveRanges = [](const PPCContext& c) {
  return std::array{pvz::native::Range{c.r3.u32 + kAnimatorTicks, 5}};
};

// Stores the widget animators' common "restart" state.
void RestartCurve(PPCContext& c, uint8_t* b) {
  const uint32_t mode = c.r4.u32;
  Write(b, c.r3.u32 + kAnimatorTicks, 0u);
  b[c.r3.u32 + kAnimatorForward] = mode == 2;
}

void SlideDone(PPCContext& c, uint8_t* b) {
  const int32_t ticks = int32_t(Read(b, c.r3.u32 + kAnimatorTicks));
  c.r3.u64 = ticks >= 50 ? 1 : 0;
}

void CurveDone(PPCContext& c, uint8_t* b) {
  const uint32_t duration = Read(b, c.r3.u32 + kCurveDuration);
  if (int32_t(duration) < 0) {
    c.r3.u64 = 0;
    return;
  }
  const uint32_t ticks = Read(b, c.r3.u32 + kAnimatorTicks);
  const uint32_t carry = duration >= ticks ? 1 : 0;
  const uint32_t sameSign = (~(ticks ^ duration)) >> 31;
  c.r3.u64 = (sameSign + carry) & 1;
}

// True when no child widget still has a running animator.
void AllChildrenIdle(PPCContext& c, uint8_t* b) {
  const uint32_t proxy = Read(b, c.r3.u32 + kMenuChildrenProxy);
  const uint32_t head = Read(b, c.r3.u32 + kMenuChildrenHead);
  uint32_t node = head;
  for (;;) {
    node = Read(b, node);
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (node == head) {
      c.r3.u64 = 1;
      return;
    }
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (node == Read(b, Read(b, proxy) + 0x14))
      ppc_trap(c, b, 22);
    if (Read(b, Read(b, node + 8) + kMenuAnimatorSlot) != 0) {
      c.r3.u64 = 0;
      return;
    }
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (node == Read(b, Read(b, proxy) + 0x14))
      ppc_trap(c, b, 22);
  }
}

#ifndef PVZ_BATCH_SYNTHETIC_TEST
using pvz::native::Call;
using pvz::native::Frame;

constexpr uint32_t kZeroFloat = 0x820B5244;
constexpr uint32_t kOneFloat = 0x820B526C;
constexpr uint32_t kFloats = 0x820B5310;
constexpr uint32_t kScreenInsets = 0x828195D8;
constexpr uint32_t kLawnApp = 0x82D0BC88;
constexpr uint32_t kSexyApp = 0x828A39A4;

float ReadF(uint8_t* b, uint32_t a) {
  return std::bit_cast<float>(Read(b, a));
}
void WriteF(uint8_t* b, uint32_t a, float v) {
  Write(b, a, std::bit_cast<uint32_t>(v));
}
void WriteH(uint8_t* b, uint32_t a, uint16_t v) {
  b[a] = uint8_t(v >> 8);
  b[a + 1] = uint8_t(v);
}
uint32_t Truncate(double v) {
  if (std::isnan(v) || v < double(INT_MIN))
    return 0x80000000u;
  if (v >= double(INT_MAX))
    return INT_MAX;
  return uint32_t(int32_t(v));
}
float FromInt(uint32_t v) {
  return float(double(int64_t(int32_t(v))));
}
double Fmsubs(double a, double c, double b) {
  return double(float(std::fma(a, c, -b)));
}
double Fmadds(double a, double c, double add) {
  return double(float(std::fma(a, c, add)));
}
double Fnmsubs(double a, double c, double b) {
  return double(float(-std::fma(a, c, -b)));
}
double Fmuls(double x, double y) {
  return double(float(x * y));
}
double Fsubs(double x, double y) {
  return double(float(x - y));
}
// Calls through an already-loaded vtable; arguments follow the guest order.
void Table(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t slot, uint32_t lr,
           std::initializer_list<uint32_t> args) {
  pvz::native::Args(ctx, args);
  ctx.ctr.u64 = Read(base, table + slot);
  ctx.lr = lr;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}
void VCall(PPCContext& c, uint8_t* b, uint32_t self, uint32_t slot, uint32_t lr,
           std::initializer_list<uint32_t> args) {
  Table(c, b, Read(b, self), slot, lr, args);
}
uint32_t Alloc(PPCContext& c, uint8_t* b, uint32_t size, uint32_t lr) {
  Call(c, b, sub_825DDB78, lr, {size});
  return c.r3.u32;
}
// Tail branches keep the caller's LR.
template <class Function> void Tail(PPCContext& c, uint8_t* b, Function f) {
  f(c, b);
}

void DeletingDestructor(PPCContext& c, uint8_t* b, void (*destroy)(PPCContext&, uint8_t*), uint32_t destroyLr,
                        uint32_t freeLr) {
  Frame frame(c, b, 0x70);
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Call(c, b, destroy, destroyLr, {self});
  if (flags & 1)
    Call(c, b, sub_825F8F50, freeLr, {self});
  c.r3.u64 = self;
}

void LawnWidgetVtables(uint8_t* b, uint32_t self) {
  Write(b, self, 0x820BB09Cu);
  Write(b, self + 0x68, 0x820BB1D8u);
  Write(b, self + 0xD4, 0x820BB20Cu);
}

void ConstructLawnMenuWidget(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0xB0);
  const uint32_t self = c.r3.u32, text = c.r4.u32, sp = c.r1.u32;
  Write(b, sp + 0x74, 0u);
  Write(b, sp + 0x78, 0xFu);
  b[sp + 0x64] = 0;
  Call(c, b, sub_82126B38, 0x82199D80, {sp + 0x60, text, 0, 0xFFFFFFFFu});
  Call(c, b, sub_824E46C0, 0x82199D8C, {self, sp + 0x60});
  LawnWidgetVtables(b, self);
  WriteF(b, self + kLawnMenuOriginX, ReadF(b, kZeroFloat));
  WriteF(b, self + kLawnMenuOriginY, ReadF(b, kZeroFloat));
  Write(b, self + kLawnMenuParticle, 0u);
  if (Read(b, text + 0x18) >= 0x10)
    Call(c, b, sub_825F8F50, 0x82199DE0, {Read(b, text + 4)});
  Write(b, text + 0x18, 0xFu);
  Write(b, text + 0x14, 0u);
  b[text + 4] = 0;
  c.r3.u64 = self;
}

void CreateLawnParser(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x80);
  const uint32_t self = c.r3.u32, slot = self + kMenuParser;
  const uint32_t current = Read(b, slot);
  if (current != 0) {
    Call(c, b, sub_82199CE8, 0x82199E60, {current + 0x88});
    Write(b, slot, 0u);
  }
  const uint32_t parser = Alloc(c, b, 0xB4, 0x82199E70);
  if (parser != 0) {
    Call(c, b, sub_8254CD98, 0x82199E88, {parser, self});
    Write(b, parser + kLawnParserOwner, self);
    Write(b, parser, 0x820C1ADCu);
    Write(b, parser + 0x88, 0x820C1B20u);
  }
  Call(c, b, sub_8219A3D0, 0x82199EB8, {slot, parser});
}

void DeleteLawnMenuWidget(PPCContext& c, uint8_t* b) {
  DeletingDestructor(c, b, sub_821B6B40, 0x82199F08, 0x82199F1C);
}
void DeleteLawnParser(PPCContext& c, uint8_t* b) {
  DeletingDestructor(c, b, sub_821B40B0, 0x821B4078, 0x821B408C);
}
void DeleteMenuWidget(PPCContext& c, uint8_t* b) {
  DeletingDestructor(c, b, sub_82199F40, 0x824E49C8, 0x824E49D8);
}
void DeleteMenuParser(PPCContext& c, uint8_t* b) {
  DeletingDestructor(c, b, sub_821B40B0, 0x825520D0, 0x825520E0);
}
void ThunkDeleteMenuParser(PPCContext& c, uint8_t* b) {
  c.r3.s64 = c.r3.s64 - 0x88;
  Tail(c, b, sub_825520B0);
}
void ThunkDeleteLawnParser(PPCContext& c, uint8_t* b) {
  c.r3.s64 = c.r3.s64 - 0x88;
  Tail(c, b, sub_821B4058);
}

void CreateLawnCurrent(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t object = Alloc(c, b, 0x28, 0x821B422C);
  if (object != 0) {
    Write(b, object, 0x820C1B28u);
    for (uint32_t offset = 4; offset <= 0x24; offset += 4)
      Write(b, object + offset, 0u);
  }
  c.r3.u64 = object;
}

void DestructLawnMenuWidget(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x70);
  const uint32_t self = c.r3.u32;
  LawnWidgetVtables(b, self);
  const uint32_t id = Read(b, self + kLawnMenuParticle);
  const uint32_t holder = Read(b, Read(b, kLawnApp) + 0x9F4);
  if (holder != 0) {
    const uint32_t pool = Read(b, holder + 8);
    if (id != 0 && (id & 0xFFFF) < Read(b, pool + 8)) {
      const uint32_t item = Read(b, pool) + (id & 0xFFFF) * 0xCC;
      if (Read(b, item + 0xC8) == id)
        Call(c, b, sub_821E1CC8, 0x821B6BD4, {item});
    }
  }
  Write(b, self + kLawnMenuParticle, 0u);
  Call(c, b, sub_82199F40, 0x821B6BE4, {self});
}

// SlideInOut restart: picks the off-screen point for the configured edge.
void RestartSlide(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, mode = c.r4.u32;
  const uint32_t edge = Read(b, self + kSlideEdge);
  Write(b, self + kAnimatorTicks, 0u);
  b[self + kAnimatorForward] = mode == 2;
  const uint32_t zeroBits = Read(b, kZeroFloat);
  uint32_t targetX = zeroBits, targetY = zeroBits;
  const uint32_t widget = Read(b, self + kAnimatorWidget);
  if (edge <= 3) {
    const uint32_t x = Read(b, widget + kWidgetX), y = Read(b, widget + kWidgetY);
    const uint32_t w = Read(b, widget + kWidgetSizeW), h = Read(b, widget + kWidgetSizeH);
    const float scale = ReadF(b, kFloats + 0x3C);
    const uint32_t inset0 = Read(b, kScreenInsets), inset1 = Read(b, kScreenInsets + 4);
    const uint32_t inset2 = Read(b, kScreenInsets + 8), inset3 = Read(b, kScreenInsets + 0xC);
    float targetFloatX, targetFloatY;
    if (edge == 0) {
      targetFloatX = FromInt(x);
      targetFloatY = FromInt(h + inset3 + inset1);
    } else if (edge == 1) {
      targetFloatX = FromInt(x);
      targetFloatY = float(Fnmsubs(double(FromInt(h)), double(scale), double(FromInt(inset1))));
    } else if (edge == 2) {
      targetFloatX = float(Fnmsubs(double(FromInt(w)), double(scale), double(FromInt(inset0))));
      targetFloatY = FromInt(y);
    } else {
      targetFloatX = FromInt(w + inset2 + inset0);
      targetFloatY = FromInt(y);
    }
    targetX = std::bit_cast<uint32_t>(targetFloatX);
    targetY = std::bit_cast<uint32_t>(targetFloatY);
  }
  const uint32_t currentX = std::bit_cast<uint32_t>(FromInt(Read(b, widget + kWidgetX)));
  const uint32_t currentY = std::bit_cast<uint32_t>(FromInt(Read(b, widget + kWidgetY)));
  uint32_t startX = targetX, startY = targetY;
  if (mode < 3) {
    uint32_t fromX = targetX, fromY = targetY, toX = currentX, toY = currentY;
    if (mode == 0) {
      startX = currentX;
      startY = currentY;
      fromX = currentX;
      fromY = currentY;
    } else if (mode == 2) {
      fromX = currentX;
      fromY = currentY;
      toX = targetX;
      toY = targetY;
      startX = currentX;
      startY = currentY;
    }
    Write(b, self + kSlideToX, toX);
    Write(b, self + kSlideToY, toY);
    Write(b, self + kSlideFromX, fromX);
    Write(b, self + kSlideFromY, fromY);
  }
  Write(b, widget + kWidgetX, Truncate(double(std::bit_cast<float>(startX))));
  Write(b, Read(b, self + kAnimatorWidget) + kWidgetY, Truncate(double(std::bit_cast<float>(startY))));
  Write(b, self + kAnimatorTicks, 0u - Read(b, self + kSlideDelay));
}

double SlideValue(double t, double from, double to, double zero, double one, double outer, double inner) {
  if (!(t > zero))
    return from;
  if (!(t < one))
    return to;
  const double squared = Fmuls(t, t);
  const double span = Fsubs(to, from);
  const double first = Fmsubs(squared, inner, Fmuls(Fmuls(squared, t), outer));
  const double firstSquared = Fmuls(first, first);
  const double second = Fmsubs(firstSquared, inner, Fmuls(Fmuls(firstSquared, first), outer));
  return Fmadds(second, span, from);
}

void UpdateSlide(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t self = c.r3.u32;
  const uint32_t ticks = Read(b, self + kAnimatorTicks) + 1;
  Write(b, self + kAnimatorTicks, ticks);
  const double zero = double(ReadF(b, kZeroFloat)), one = double(ReadF(b, kOneFloat));
  const double outer = double(ReadF(b, kFloats + 0x3C)), inner = double(ReadF(b, kFloats + 0x2C));
  const double t = Fmuls(double(FromInt(ticks)), double(ReadF(b, kFloats + 0x290)));
  const uint32_t x = Truncate(SlideValue(t, double(ReadF(b, self + kSlideFromX)),
                                         double(ReadF(b, self + kSlideToX)), zero, one, outer, inner));
  const uint32_t y = Truncate(SlideValue(t, double(ReadF(b, self + kSlideFromY)),
                                         double(ReadF(b, self + kSlideToY)), zero, one, outer, inner));
  const uint32_t widget = Read(b, self + kAnimatorWidget);
  VCall(c, b, widget, 0x80, 0x82211BD8, {widget, x, y});
}

void UpdateCurve(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0xA0);
  const uint32_t self = c.r3.u32;
  VCall(c, b, self, 0xC, 0x8227F20C, {self});
  if (c.r3.u8 != 0)
    return;
  if (b[self + kCurveStarted] == 0) {
    const uint32_t widget = Read(b, self + kAnimatorWidget);
    WriteF(b, self + kCurveOriginX, FromInt(Read(b, widget + kWidgetX)));
    b[self + kCurveStarted] = 1;
    WriteF(b, self + kCurveOriginY, FromInt(Read(b, widget + kWidgetY)));
  }
  double blend = double(ReadF(b, kZeroFloat));
  bool blending = false;
  const int32_t blendTicks = int32_t(Read(b, self + kCurveBlendTicks));
  const int32_t elapsed = int32_t(Read(b, self + kAnimatorTicks));
  if (blendTicks > 0 && blendTicks > elapsed) {
    const double one = double(ReadF(b, kOneFloat));
    const double left = double(float(double(int64_t(blendTicks - elapsed))));
    const double fraction = double(float(left / double(float(double(int64_t(blendTicks))))));
    const double inverse = Fsubs(one, fraction);
    blend = inverse >= 0.0 ? inverse : blend;
    if (blend > one)
      blend = one;
    blending = true;
  }
  const uint32_t ticks = uint32_t(elapsed) + 1;
  Write(b, self + kAnimatorTicks, ticks);
  const uint32_t duration = Read(b, self + kCurveDuration);
  const auto curve = [&](uint32_t from, uint32_t to, uint32_t time, uint32_t length, uint32_t lr) {
    c.f1.f64 = double(ReadF(b, self + from));
    c.f2.f64 = double(ReadF(b, self + to));
    c.r8.u64 = Read(b, self + kCurveKind);
    Call(c, b, sub_8227B408, lr, {0, length, time});
    return Truncate(c.f1.f64);
  };
  uint32_t x, y;
  if (int32_t(duration) < 0) {
    const uint32_t length = 0u - duration;
    x = curve(kCurveFromX, kCurveToX, ticks, length, 0x8227F314);
    y = curve(kCurveFromY, kCurveToY, Read(b, self + kAnimatorTicks), length, 0x8227F33C);
    if (Read(b, self + kAnimatorTicks) == length) {
      Write(b, self + kCurveBlendTicks, 0u);
      Write(b, self + kAnimatorTicks, 0u);
    }
  } else {
    x = curve(kCurveFromX, kCurveToX, ticks, duration, 0x8227F364);
    y = curve(kCurveFromY, kCurveToY, Read(b, self + kAnimatorTicks), Read(b, self + kCurveDuration),
              0x8227F38C);
  }
  if (blending) {
    const double originX = double(ReadF(b, self + kCurveOriginX));
    const double originY = double(ReadF(b, self + kCurveOriginY));
    const uint32_t blendedY = Truncate(Fmadds(Fsubs(double(FromInt(y)), originY), blend, originY));
    x = Truncate(Fmadds(Fsubs(double(FromInt(x)), originX), blend, originX));
    y = blendedY;
  }
  const uint32_t widget = Read(b, self + kAnimatorWidget);
  VCall(c, b, widget, 0x80, 0x8227F414, {widget, x, y});
}

void UpdateMenuWidget(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t self = c.r3.u32;
  Call(c, b, sub_82472BF8, 0x824E3F10, {self});
  if (b[self + kMenuShown] == 0 || b[self + kMenuReady] != 0)
    return;
  VCall(c, b, self, 0x11C, 0x824E3F3C, {self});
  if (c.r3.u8 == 0)
    return;
  VCall(c, b, self, 0x128, 0x824E3F58, {self});
  if (c.r3.u8 == 0) {
    Call(c, b, sub_824930D0, 0x824E3F6C, {Read(b, self + kMenuParent), self});
    const uint32_t app = Read(b, kSexyApp);
    VCall(c, b, app, 0x90, 0x824E3F88, {app, self});
  }
  b[self + kMenuReady] = 1;
  VCall(c, b, self, 0x12C, 0x824E3FA4, {self});
}

void DrawMenuImage(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  const uint32_t image = Read(b, self + kMenuImage);
  if (image == 0)
    return;
  const int32_t x = int32_t(Read(b, self + kMenuWidth)) / 2 - int32_t(Read(b, image + 0x24)) / 2;
  const int32_t y = int32_t(Read(b, self + kMenuHeight)) / 2 - int32_t(Read(b, image + 0x28)) / 2;
  c.r3.u64 = c.r4.u64;
  c.r4.u64 = image;
  c.r5.u64 = uint32_t(x);
  c.r6.u64 = uint32_t(y);
  Tail(c, b, sub_8249D0E8);
}

void MenuWidgetPrepare(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t self = c.r3.u32;
  Call(c, b, sub_824923C8, 0x824E4030, {self});
  Call(c, b, sub_82493558, 0x824E4040, {self, 1, 1});
}

void ApplyMenuFont(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t self = c.r3.u32;
  uint32_t font = Read(b, self + kMenuFont);
  if (font == 0) {
    const uint32_t id = Read(b, self + kMenuFontId);
    if (id != 0xFFFFFFFFu) {
      Call(c, b, sub_82491DE8, 0x824E4088, {self, id});
      font = c.r3.u32;
    } else {
      font = self;
    }
  }
  Call(c, b, sub_824A5F48, 0x824E409C, {Read(b, self + kMenuParent), font});
}

void AddMenuChild(PPCContext& c, uint8_t* b) {
  if (c.r4.u32 != 0)
    Write(b, c.r4.u32 + 0xAC, c.r3.u32);
  Tail(c, b, sub_82493E10);
}

void CreateMenuParser(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x80);
  const uint32_t self = c.r3.u32, slot = self + kMenuParser;
  if (Read(b, slot) != 0)
    Call(c, b, sub_8219A3D0, 0x824E40F8, {slot, 0});
  uint32_t parser = Alloc(c, b, 0xB0, 0x824E4100);
  if (parser != 0) {
    Call(c, b, sub_8254CD98, 0x824E4114, {parser, self});
    parser = c.r3.u32;
  }
  Call(c, b, sub_8219A3D0, 0x824E4128, {slot, parser});
}

// Walks the checked std::list of child widgets with the Xbox iterator checks.
template <class Body> void ForEachChild(PPCContext& c, uint8_t* b, uint32_t self, Body body) {
  const uint32_t container = self + kMenuChildrenProxy;
  const uint32_t proxy = Read(b, self + kMenuChildrenProxy);
  uint32_t node = Read(b, Read(b, self + kMenuChildrenHead));
  for (;;) {
    const uint32_t head = Read(b, container + 0x14);
    if (proxy == 0 || proxy != Read(b, container))
      ppc_trap(c, b, 22);
    if (node == head)
      return;
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (node == Read(b, Read(b, proxy) + 0x14))
      ppc_trap(c, b, 22);
    body(Read(b, node + 8));
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (node == Read(b, Read(b, proxy) + 0x14))
      ppc_trap(c, b, 22);
    node = Read(b, node);
  }
}

void MoveMenuWidget(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x90);
  const uint32_t self = c.r3.u32, x = c.r4.u32, y = c.r5.u32;
  ForEachChild(c, b, self, [&](uint32_t child) { VCall(c, b, child, 0x34, 0x824E4284, {child, y}); });
  Call(c, b, sub_82492A48, 0x824E42CC, {self, x, y});
}

void ShowMenu(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x90);
  const uint32_t self = c.r3.u32;
  uint32_t animator = Read(b, self + kMenuHideAnimator);
  uint32_t mode = 1;
  if (animator == 0) {
    animator = Read(b, self + kMenuShowAnimator);
    mode = 0;
  }
  uint32_t value = 0;
  if (animator != 0) {
    VCall(c, b, animator, 4, 0x824E4320, {animator, mode});
    value = animator;
  }
  Call(c, b, sub_821B0F00, 0x824E432C, {self + kMenuAnimatorSlot, value});
  ForEachChild(c, b, self, [&](uint32_t child) {
    VCall(c, b, child, 0x70, 0x824E439C, {child, 0});
    uint32_t next = Read(b, child + kMenuHideAnimator);
    if (next != 0) {
      VCall(c, b, next, 4, 0x824E43C0, {next, 1});
    } else {
      const uint32_t shown = Read(b, child + kMenuShowAnimator);
      if (shown != 0) {
        VCall(c, b, shown, 4, 0x824E43F0, {shown, 0});
        next = Read(b, child + kMenuShowAnimator);
      }
    }
    Call(c, b, sub_821B0F00, 0x824E43FC, {child + kMenuAnimatorSlot, next});
  });
  b[self + kMenuReady] = 0;
}

void HideMenu(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x90);
  const uint32_t self = c.r3.u32;
  if (b[self + kMenuShown] != 0)
    return;
  Call(c, b, sub_821B0F00, 0x824E4474, {self + kMenuAnimatorSlot, Read(b, self + kMenuIdleAnimator)});
  ForEachChild(c, b, self, [&](uint32_t child) {
    VCall(c, b, child, 0x70, 0x824E44E4, {child, 1});
    uint32_t next = Read(b, child + kMenuIdleAnimator);
    if (next != 0)
      VCall(c, b, next, 4, 0x824E4508, {next, 2});
    Call(c, b, sub_821B0F00, 0x824E4524, {child + kMenuAnimatorSlot, next});
  });
  b[self + kMenuShown] = 1;
}

void InitMenuWidgetFields(PPCContext& c, uint8_t* b, uint32_t self, uint32_t baseLr, uint32_t textLr,
                          uint32_t appLr) {
  Call(c, b, sub_82473E88, baseLr, {self});
  Write(b, self + 0xD4, 0x82060CD8u);
  Write(b, self, 0x8206AEE4u);
  Write(b, self + 0x68, 0x8206AEACu);
  Write(b, self + 0xD4, 0x8206AE8Cu);
  Write(b, self + kMenuParser, 0u);
  Call(c, b, sub_821269C0, textLr, {self + kMenuText, 0, 0});
  Write(b, self + kMenuImage, 0u);
  Write(b, self + kMenuFontId, 0xFFFFFFFFu);
  Write(b, self + kMenuParent, 0u);
  Call(c, b, sub_82472A98, appLr, {self, Read(b, kSexyApp) + 0x6D8});
}

void ConstructMenuWidget(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x80);
  const uint32_t self = c.r3.u32;
  InitMenuWidgetFields(c, b, self, 0x824E458C, 0x824E45EC, 0x824E4610);
  Call(c, b, sub_821263C8, 0x824E4624, {self + kMenuText, 0x8206AD1F, 0});
  b[self + kMenuShown] = 0;
  b[self + kMenuReady] = 0;
  c.r3.u64 = self;
}

void ConstructMenuWidgetText(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x90);
  const uint32_t self = c.r3.u32, text = c.r4.u32;
  InitMenuWidgetFields(c, b, self, 0x824E46E4, 0x824E4744, 0x824E4768);
  Call(c, b, sub_82126B38, 0x824E477C, {self + kMenuText, text, 0, 0xFFFFFFFFu});
  b[self + kMenuShown] = 0;
  b[self + kMenuReady] = 0;
  Call(c, b, sub_821269C0, 0x824E4794, {text, 1, 0});
  c.r3.u64 = self;
}

void SetMenuText(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x80);
  const uint32_t self = c.r3.u32, text = c.r4.u32;
  Call(c, b, sub_82493558, 0x824E4878, {self, 1, 1});
  Call(c, b, sub_82126B38, 0x824E4890, {self + kMenuText, text, 0, 0xFFFFFFFFu});
  if (Read(b, self + kMenuParser) == 0)
    VCall(c, b, self, 0x134, 0x824E48B0, {self});
  const uint32_t parser = Read(b, self + kMenuParser);
  VCall(c, b, parser, 0x30, 0x824E48C8, {parser, self + kMenuText});
  const uint32_t result = c.r3.u32;
  Call(c, b, sub_821269C0, 0x824E48DC, {text, 1, 0});
  c.r3.u64 = result;
}

void AddedToManager(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x90);
  const uint32_t self = c.r3.u32, parent = c.r4.u32, sp = c.r1.u32;
  const uint32_t size = Read(b, self + kMenuTextSize);
  Write(b, self + kMenuParent, parent);
  if (size != 0) {
    const uint32_t text = self + kMenuText;
    Call(c, b, sub_82128DB0, 0x824E4944, {sp + 0x50, text});
    Call(c, b, sub_824E4850, 0x824E4950, {self, c.r3.u32});
    if (c.r3.u8 == 0) {
      const uint32_t chars = Read(b, text + 0x18) >= 0x10 ? Read(b, text + 4) : text + 4;
      Call(c, b, sub_824AABC8, 0x824E497C, {0x8206AD28, chars});
    }
  }
  Call(c, b, sub_824922F0, 0x824E4988, {self, parent});
  VCall(c, b, self, 0x120, 0x824E499C, {self});
}

void CreateMenuCurrent(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  const uint32_t object = Alloc(c, b, 0x18, 0x8254C50C);
  if (object != 0) {
    Write(b, object, 0x8207407Cu);
    for (uint32_t offset = 4; offset <= 0x14; offset += 4)
      Write(b, object + offset, 0u);
  }
  c.r3.u64 = object;
}

void DestroyStringReturnZero(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x60);
  Call(c, b, sub_82125760, 0x8254C82C, {c.r4.u32, 1, 0});
  c.r3.u64 = 0;
}

void ConstructMenuParser(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x80);
  const uint32_t self = c.r3.u32, widget = c.r4.u32;
  Call(c, b, sub_82554A38, 0x8254CDB8, {self});
  Write(b, self + 0x8C, 0u);
  Write(b, self + 0x88, 0x82074074u);
  Write(b, self, 0x820742B4u);
  Write(b, self + 0x88, 0x820742ACu);
  Write(b, self + kParserCurrent, 0u);
  Call(c, b, sub_825557B0, 0x8254CE00, {self + kParserColours});
  Write(b, self + kParserWidget, widget);
  c.r3.u64 = self;
}

// Applies queued colour commands to the created widgets, then clears them.
void FlushColours(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0xA0);
  const uint32_t self = c.r3.u32, items = self + kParserColours;
  uint32_t item = Read(b, self + 0xA4);
  if (item > Read(b, self + 0xA8))
    ppc_trap(c, b, 22);
  const uint32_t proxy = Read(b, items);
  const auto resolve = [&](uint32_t id, uint32_t lr) -> uint32_t {
    const uint32_t widget = Read(b, self + kParserWidget);
    if (id == 0xFFFFFFFFu || widget == 0)
      return 0;
    Call(c, b, sub_82491DE8, lr, {widget, id});
    return c.r3.u32;
  };
  for (;;) {
    const uint32_t end = Read(b, items + 0x10);
    if (Read(b, items + 0xC) > end)
      ppc_trap(c, b, 22);
    if (proxy == 0 || proxy != Read(b, items))
      ppc_trap(c, b, 22);
    if (item == end)
      break;
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (item >= Read(b, Read(b, proxy) + 0x10))
      ppc_trap(c, b, 22);
    const uint32_t a = resolve(Read(b, item + 0x10), 0x8254CC9C);
    const uint32_t d = resolve(Read(b, item + 0xC), 0x8254CCCC);
    const uint32_t e = resolve(Read(b, item + 8), 0x8254CCF4);
    const uint32_t f = resolve(Read(b, item + 4), 0x8254CD1C);
    const uint32_t target = Read(b, item);
    VCall(c, b, target, 0xB0, 0x8254CD48, {target, f, e, d, a});
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (item >= Read(b, Read(b, proxy) + 0x10))
      ppc_trap(c, b, 22);
    item += 0x14;
  }
  Call(c, b, sub_82551408, 0x8254CD80, {items});
  Call(c, b, sub_82556598, 0x8254CD88, {self});
}

// Compares the narrow-string tag against a literal through a temporary wide string.
bool TagEquals(PPCContext& c, uint8_t* b, uint32_t tag, uint32_t lit, uint32_t temp, uint32_t lr1,
               uint32_t lr2, uint32_t lr3) {
  Call(c, b, sub_82125658, lr1, {temp, lit});
  const uint32_t data = Read(b, tag + 0x18) >= 8 ? Read(b, tag + 4) : tag + 4;
  const uint32_t tagSize = Read(b, tag + 0x14);
  Call(c, b, sub_821B6A50, lr2, {c.r3.u32, 0, Read(b, c.r3.u32 + 0x14), data, tagSize});
  const bool equal = c.r3.u32 == 0;
  Call(c, b, sub_82125760, lr3, {temp, 1, 0});
  return equal;
}

void WhiteWidgetColour(PPCContext& c, uint8_t* b, uint32_t node, uint32_t temp, uint32_t lr1, uint32_t lr2) {
  const uint32_t widget = Read(b, node + kCurrentText);
  const uint32_t table = Read(b, widget);
  Call(c, b, sub_82491928, lr1, {temp, 0xFF, 0xFF, 0xFF, 0xFF});
  Table(c, b, table, 0x64, lr2, {Read(b, node + kCurrentText), 1, c.r3.u32});
}

void CreateMenuElement(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x120);
  const uint32_t self = c.r3.u32, tag = c.r4.u32, id = c.r5.u32, node = c.r6.u32, sp = c.r1.u32;
  const uint32_t text = 0x820734AC;
  if (TagEquals(c, b, tag, text - 0x4C, sp + 0x70, 0x8254C880, 0x8254C8AC, 0x8254C8C4)) {
    uint32_t widget = Alloc(c, b, 0x170, 0x8254C8D4);
    if (widget != 0) {
      const uint32_t owner = Read(b, self + kParserWidget);
      Call(c, b, sub_824AE730, 0x8254C8FC, {widget, id, owner != 0 ? owner + 0xD4 : 0});
      widget = c.r3.u32;
    }
    Write(b, node + kCurrentText, widget);
    WhiteWidgetColour(c, b, node, sp + 0x60, 0x8254C924, 0x8254C93C);
    Write(b, node + kCurrentWidget, Read(b, node + kCurrentText));
  } else if (TagEquals(c, b, tag, text - 0x30, sp + 0x90, 0x8254C954, 0x8254C97C, 0x8254C994)) {
    uint32_t widget = Alloc(c, b, 0xF8, 0x8254C9A4);
    if (widget != 0) {
      Call(c, b, sub_82593D98, 0x8254C9B4, {widget});
      widget = c.r3.u32;
    }
    Write(b, node + kCurrentButton, widget);
    Write(b, widget + 0x6C, id);
    Write(b, node + kCurrentWidget, Read(b, node + kCurrentButton));
  } else if (TagEquals(c, b, tag, text - 0x18, sp + 0xB0, 0x8254C9DC, 0x8254CA04, 0x8254CA1C)) {
    uint32_t widget = Alloc(c, b, 0xDC, 0x8254CA2C);
    if (widget != 0) {
      Call(c, b, sub_82593C08, 0x8254CA3C, {widget});
      widget = c.r3.u32;
    }
    Write(b, node + kCurrentImage, widget);
    Write(b, widget + 0x6C, id);
    Write(b, node + kCurrentWidget, Read(b, node + kCurrentImage));
  } else {
    Call(c, b, sub_824AABD0, 0x8254CA60, {text});
    uint32_t widget = Alloc(c, b, 0xD4, 0x8254CA68);
    if (widget != 0) {
      Call(c, b, sub_82473E88, 0x8254CA78, {widget});
      widget = c.r3.u32;
    }
    Write(b, node + kCurrentWidget, widget);
  }
  const uint32_t result = Read(b, node + kCurrentWidget);
  Call(c, b, sub_82125760, 0x8254CA98, {tag, 1, 0});
  c.r3.u64 = result;
}

// LawnMenuParser::CreateElement: Lawn-specific widgets before the Sexy fallback.
bool LawnTag(PPCContext& c, uint8_t* b, uint32_t tag, uint32_t lit, uint32_t temp, uint32_t lr1, uint32_t lr2,
             uint32_t lr3) {
  Call(c, b, sub_82125658, lr1, {temp, lit});
  const uint32_t data = Read(b, tag + 0x18) >= 8 ? Read(b, tag + 4) : tag + 4;
  const uint32_t size = Read(b, tag + 0x14);
  Call(c, b, sub_821B6A50, lr2, {c.r3.u32, 0, Read(b, c.r3.u32 + 0x14), data, size});
  const bool equal = c.r3.u32 == 0;
  Call(c, b, sub_821256C0, lr3, {temp});
  return equal;
}

void ClearTemp(uint8_t* b, uint32_t string) {
  Write(b, string + 0x18, 7u);
  Write(b, string + 0x14, 0u);
  WriteH(b, string + 4, 0);
}

void DropTemp(PPCContext& c, uint8_t* b, uint32_t string, uint32_t lr) {
  if (Read(b, string + 0x18) >= 8)
    Call(c, b, sub_825F8F50, lr, {Read(b, string + 4)});
  ClearTemp(b, string);
}

uint32_t LawnButton(PPCContext& c, uint8_t* b, uint32_t self, uint32_t id, uint32_t node, uint32_t sp,
                    uint32_t allocLr, uint32_t ctorLr, uint32_t colourLr, uint32_t vcallLr) {
  uint32_t widget = Alloc(c, b, 0x1E8, allocLr);
  if (widget != 0) {
    const uint32_t owner = Read(b, self + kParserWidget);
    Call(c, b, sub_82187D90, ctorLr, {widget, id, owner != 0 ? owner + 0xD4 : 0});
    widget = c.r3.u32;
  }
  Write(b, node + kCurrentText, widget);
  WhiteWidgetColour(c, b, node, sp + 0x60, colourLr, vcallLr);
  const uint32_t result = Read(b, node + kCurrentText);
  Write(b, node + kCurrentWidget, result);
  return result;
}

void CreateLawnElement(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x130);
  const uint32_t self = c.r3.u32, tag = c.r4.u32, id = c.r5.u32, node = c.r6.u32, sp = c.r1.u32;
  const uint32_t tagText = tag + 4;
  const uint32_t lit = 0x820C1580;
  Write(b, sp + 0x94, 0u);
  Write(b, sp + 0x98, 7u);
  WriteH(b, sp + 0x84, 0);
  Call(c, b, sub_825F9510, 0x821B42E0, {lit});
  Call(c, b, sub_821258D8, 0x821B42F0, {sp + 0x80, lit, c.r3.u32});
  const uint32_t data = Read(b, tag + 0x18) >= 8 ? Read(b, tagText) : tagText;
  const uint32_t size = Read(b, tag + 0x14);
  Call(c, b, sub_821B6A50, 0x821B4320, {sp + 0x80, 0, Read(b, sp + 0x94), data, size});
  const bool first = c.r3.u32 == 0;
  if (Read(b, sp + 0x98) >= 8)
    Call(c, b, sub_825F8F50, 0x821B433C, {Read(b, sp + 0x84)});
  ClearTemp(b, sp + 0x80);
  uint32_t result;
  if (first) {
    result = LawnButton(c, b, self, id, node, sp, 0x821B435C, 0x821B4384, 0x821B43B0, 0x821B43C8);
    DropTemp(c, b, tag, 0x821B43E4);
    c.r3.u64 = result;
    return;
  }
  Call(c, b, sub_82125658, 0x821B4404, {sp + 0xA0, 0x820C15AC});
  {
    const uint32_t chars = Read(b, tag + 0x18) >= 8 ? Read(b, tagText) : tagText;
    const uint32_t length = Read(b, tag + 0x14);
    Call(c, b, sub_821B6A50, 0x821B442C, {c.r3.u32, 0, Read(b, c.r3.u32 + 0x14), chars, length});
  }
  const bool second = c.r3.u32 == 0;
  if (Read(b, sp + 0xB8) >= 8)
    Call(c, b, sub_825F8F50, 0x821B4448, {Read(b, sp + 0xA4)});
  ClearTemp(b, sp + 0xA0);
  if (second) {
    result = LawnButton(c, b, self, id, node, sp, 0x821B4468, 0x821B4490, 0x821B44BC, 0x821B44D4);
  } else if (LawnTag(c, b, tag, 0x820C15D0, sp + 0x60, 0x821B44F4, 0x821B451C, 0x821B452C)) {
    const uint32_t owner = Read(b, self + kParserWidget);
    ClearTemp(b, sp + 0xC0);
    Call(c, b, sub_82188F80, 0x821B4560, {id, owner != 0 ? owner + 0xD4 : 0, owner, sp + 0xC0});
    Write(b, node + kCurrentText, c.r3.u32);
    Call(c, b, sub_821256C0, 0x821B456C, {sp + 0xC0});
    WhiteWidgetColour(c, b, node, sp + 0x60, 0x821B458C, 0x821B45A4);
    result = Read(b, node + kCurrentText);
    Write(b, node + kCurrentWidget, result);
  } else if (LawnTag(c, b, tag, 0x820C15F4, sp + 0x60, 0x821B45C4, 0x821B45EC, 0x821B45FC)) {
    uint32_t widget = Alloc(c, b, 0xF8, 0x821B460C);
    if (widget != 0) {
      Call(c, b, sub_82473E88, 0x821B4620, {widget});
      Write(b, widget, 0x820BB3BCu);
      Write(b, widget + 0x68, 0x820BB4DCu);
      ClearTemp(b, widget + 0xD4);
      Call(c, b, sub_825F9510, 0x821B4658, {0x820B4290});
      Call(c, b, sub_821258D8, 0x821B4668, {widget + 0xD4, 0x820B4290, c.r3.u32});
      Write(b, widget + 0xF0, 0u);
      Write(b, widget + 0xF4, 0u);
    }
    Write(b, node + kCurrentLawnText, widget);
    Write(b, node + kCurrentWidget, widget);
    Call(c, b, sub_821256C0, 0x821B4688, {tag});
    c.r3.u64 = widget;
    return;
  } else if (LawnTag(c, b, tag, 0x820C1614, sp + 0x60, 0x821B46A0, 0x821B46C8, 0x821B46D8)) {
    uint32_t widget = Alloc(c, b, 0xE0, 0x821B46E8);
    if (widget != 0) {
      Call(c, b, sub_82473E88, 0x821B46FC, {widget});
      Write(b, widget, 0x820BAEFCu);
      Write(b, widget + 0x68, 0x820BB01Cu);
      Call(c, b, sub_824BAF88, 0x821B471C, {widget + 0xD4});
    }
    Write(b, node + kCurrentLawnImage, widget);
    Write(b, node + kCurrentWidget, widget);
    Call(c, b, sub_821256C0, 0x821B4734, {tag});
    c.r3.u64 = widget;
    return;
  } else {
    Call(c, b, sub_82125F60, 0x821B4748, {sp + 0x60, tag});
    Call(c, b, sub_8254C848, 0x821B475C, {self, c.r3.u32, id, node});
    result = c.r3.u32;
  }
  Call(c, b, sub_821256C0, 0x821B4768, {tag});
  c.r3.u64 = result;
}

// Argument vector shared by both command parsers; slot mirrors the Xbox's temporary.
struct Arguments {
  PPCContext& c;
  uint8_t* b;
  uint32_t vector, slot;
  uint32_t ByteSize() const {
    return (Read(b, vector + 0x10) - Read(b, vector + 0xC)) & 0xFFFFFFFCu;
  }
  uint32_t At(uint32_t index) {
    Write(b, slot, vector);
    const uint32_t begin = Read(b, vector + 0xC);
    const uint32_t count = uint32_t(int32_t(Read(b, vector + 0x10) - begin) >> 2);
    if (count <= index)
      ppc_trap(c, b, 22);
    return Read(b, begin + index * 4);
  }
  bool Flag(uint32_t index) {
    return b[At(index) + 4] != 0;
  }
};

uint32_t Cstr(uint8_t* b, uint32_t string) {
  return Read(b, string + 0x14) >= 8 ? Read(b, string) : string;
}

// LawnMenuParser::ParseAnimator.
void ParseLawnAnimator(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x190);
  const uint32_t self = c.r3.u32, name = c.r4.u32, args = c.r5.u32, node = c.r6.u32, sp = c.r1.u32;
  const uint32_t vector = args + 8;
  const auto is = [&](uint32_t lit, uint32_t lr1, uint32_t lr2) {
    Call(c, b, sub_82126350, lr1, {name});
    Call(c, b, sub_82601FF0, lr2, {c.r3.u32, lit});
    return c.r3.u32 == 0;
  };
  const auto raw = [&]() { return (Read(b, args + 0x18) - Read(b, args + 0x14)) & 0xFFFFFFFCu; };
  const auto item = [&](uint32_t index) {
    const uint32_t begin = Read(b, vector + 0xC);
    if (uint32_t(int32_t(Read(b, vector + 0x10) - begin) >> 2) <= index)
      ppc_trap(c, b, 22);
    return Read(b, begin + index * 4);
  };
  const auto count = [&]() { return uint32_t(int32_t(Read(b, vector + 0x10) - Read(b, vector + 0xC)) >> 2); };
  const auto fallback = [&]() {
    ClearTemp(b, sp + 0xE0);
    Call(c, b, sub_821257D8, 0x821B50E0, {sp + 0xE0, name, 0, 0xFFFFFFFFu});
    Call(c, b, sub_8254C810, 0x821B50F4, {self, sp + 0xE0, args, node});
    const uint32_t result = c.r3.u32;
    DropTemp(c, b, name, 0x821B510C);
    c.r3.u64 = result;
  };
  const auto warn = [&](uint32_t message) {
    Call(c, b, sub_824AABD0, 0x821B50C0, {message});
    fallback();
  };
  const auto destroy = [&](uint32_t string, uint32_t lr) { Call(c, b, sub_821256C0, lr, {string}); };
  if (is(0x820C1634, 0x821B49B8, 0x821B49C4)) {
    if (raw() != 4 && ((Read(b, vector + 0x10) - Read(b, vector + 0xC)) & 0xFFFFFFFCu) != 8) {
      warn(0x820C1668);
      return;
    }
    Call(c, b, sub_82553110, 0x821B4A4C, {self, item(0), sp + 0x54});
    const int32_t edge = int32_t(Read(b, sp + 0x54));
    if (c.r3.u8 == 0 || edge < 0 || edge >= 4) {
      warn(0x820C16A0);
      return;
    }
    Write(b, sp + 0x58, 0u);
    if (((Read(b, vector + 0x10) - Read(b, vector + 0xC)) & 0xFFFFFFFCu) == 8) {
      Call(c, b, sub_82553110, 0x821B4AC8, {self, item(1), sp + 0x58});
      if (c.r3.u8 == 0)
        Write(b, sp + 0x58, 0u);
    }
    uint32_t animator = Alloc(c, b, 0x30, 0x821B4AE8);
    if (animator != 0) {
      const uint32_t widget = Read(b, node + kCurrentWidget);
      const uint32_t delay = Read(b, sp + 0x58), side = Read(b, sp + 0x54);
      const float zero = ReadF(b, kZeroFloat);
      Write(b, animator + 4, 0u);
      Write(b, animator + kAnimatorTicks, 0u);
      Write(b, animator, 0x820CAF00u);
      Write(b, animator + kAnimatorWidget, widget);
      WriteF(b, animator + kSlideFromX, zero);
      WriteF(b, animator + kSlideFromY, zero);
      WriteF(b, animator + kSlideToX, zero);
      WriteF(b, animator + kSlideToY, zero);
      Write(b, animator + kSlideEdge, side);
      Write(b, animator + kSlideDelay, delay);
    }
    destroy(name, 0x821B4B50);
    c.r3.u64 = animator;
    return;
  }
  if (is(0x820C16D4, 0x821B4B6C, 0x821B4B78)) {
    if (raw() != 0x10) {
      warn(0x820C1704);
      return;
    }
    Call(c, b, sub_82553110, 0x821B4BDC, {self, item(0), sp + 0x54});
    const int32_t curve = int32_t(Read(b, sp + 0x54));
    if (c.r3.u8 == 0 || curve < 0 || curve >= 0xE) {
      warn(0x820C173C);
      return;
    }
    const float zero = ReadF(b, kZeroFloat);
    for (uint32_t offset : {0x68u, 0x6Cu, 0x70u, 0x74u})
      WriteF(b, sp + offset, zero);
    Call(c, b, sub_82553478, 0x821B4C4C, {self, item(1), sp + 0x68});
    if (c.r3.u8 == 0) {
      warn(0x820C176C);
      return;
    }
    Call(c, b, sub_82553478, 0x821B4C90, {self, item(2), sp + 0x70});
    if (c.r3.u8 == 0) {
      warn(0x820C176C);
      return;
    }
    Call(c, b, sub_82553110, 0x821B4CD4, {self, item(3), sp + 0x58});
    if (c.r3.u8 == 0) {
      warn(0x820C17A4);
      return;
    }
    uint32_t animator = Alloc(c, b, 0x3C, 0x821B4CF4);
    if (animator != 0) {
      Write(b, animator + 4, 0u);
      Write(b, animator, 0x820CB850u);
      Write(b, animator + kAnimatorWidget, Read(b, node + kCurrentWidget));
      Write(b, animator + kAnimatorTicks, 0u);
      for (uint32_t offset : {0x24u, 0x28u, 0x2Cu, 0x30u, 0x34u, 0x38u})
        WriteF(b, animator + offset, zero);
      Write(b, animator + kCurveKind, Read(b, sp + 0x54));
      Write(b, animator + 0x2C, Read(b, sp + 0x68));
      Write(b, animator + 0x30, Read(b, sp + 0x6C));
      Write(b, animator + 0x34, Read(b, sp + 0x70));
      Write(b, animator + 0x38, Read(b, sp + 0x74));
      Write(b, animator + kCurveDuration, Read(b, sp + 0x58));
      b[animator + kCurveStarted] = 0;
    }
    destroy(name, 0x821B4D84);
    c.r3.u64 = animator;
    return;
  }
  if (!is(0x820C17D4, 0x821B4DA8, 0x821B4DB4)) {
    fallback();
    return;
  }
  if (uint32_t((int32_t(Read(b, args + 0x18) - Read(b, args + 0x14))) >> 2) < 1 || count() > 4) {
    warn(0x820C1704);
    return;
  }
  ClearTemp(b, sp + 0x80);
  Call(c, b, sub_82552DB8, 0x821B4E34, {self, item(0), sp + 0x80});
  const auto reject = [&](uint32_t message, uint32_t lr,
                          std::initializer_list<std::array<uint32_t, 2>> strings) {
    Call(c, b, sub_824AABD0, lr, {message});
    for (const auto& s : strings)
      destroy(sp + s[0], s[1]);
    fallback();
  };
  if (c.r3.u8 == 0) {
    reject(0x820C1808, 0x821B4E4C, {{0x80, 0x821B4E54}});
    return;
  }
  ClearTemp(b, sp + 0xA0);
  if (count() > 1) {
    Call(c, b, sub_82552DB8, 0x821B4EB8, {self, item(1), sp + 0xA0});
    if (c.r3.u8 == 0) {
      reject(0x820C183C, 0x821B4ED0, {{0xA0, 0x821B4ED8}, {0x80, 0x821B4EE0}});
      return;
    }
  }
  ClearTemp(b, sp + 0xC0);
  if (count() > 2) {
    Call(c, b, sub_82552DB8, 0x821B4F44, {self, item(2), sp + 0xC0});
    if (c.r3.u8 == 0) {
      reject(0x820C1870, 0x821B4F5C, {{0xC0, 0x821B4F64}, {0xA0, 0x821B4F6C}, {0x80, 0x821B4F74}});
      return;
    }
  }
  const float zero = ReadF(b, kZeroFloat);
  WriteF(b, sp + 0x60, zero);
  WriteF(b, sp + 0x64, zero);
  if (count() > 3) {
    Call(c, b, sub_82553478, 0x821B4FDC, {self, item(3), sp + 0x60});
    if (c.r3.u8 == 0) {
      reject(0x820C176C, 0x821B4FF4, {{0xC0, 0x821B4FFC}, {0xA0, 0x821B5004}, {0x80, 0x821B500C}});
      return;
    }
  }
  uint32_t particle = Alloc(c, b, 0x7C, 0x821B5018);
  if (particle != 0) {
    Call(c, b, sub_82496130, 0x821B5044, {sp + 0xE0, sp + 0xC0});
    const uint32_t third = c.r3.u32;
    Call(c, b, sub_82496130, 0x821B5054, {sp + 0x100, sp + 0xA0});
    const uint32_t second = c.r3.u32;
    Call(c, b, sub_82496130, 0x821B5064, {sp + 0x120, sp + 0x80});
    const uint32_t first = c.r3.u32;
    Call(c, b, sub_821E3338, 0x821B5080,
         {particle, Read(b, node + kCurrentWidget), Read(b, self + kLawnParserOwner), first, second, third});
    particle = c.r3.u32;
  }
  Write(b, particle + 0x74, Read(b, sp + 0x60));
  Write(b, particle + 0x78, Read(b, sp + 0x64));
  destroy(sp + 0xC0, 0x821B5094);
  destroy(sp + 0xA0, 0x821B509C);
  destroy(sp + 0x80, 0x821B50A4);
  destroy(name, 0x821B50AC);
  c.r3.u64 = particle;
}

struct EffectName {
  uint32_t literal, value;
};
constexpr std::array kEffectNames{
    EffectName{0x820C19A4, 6},   EffectName{0x820C19A8, 7},   EffectName{0x820C19AC, 8},
    EffectName{0x820C19B0, 9},   EffectName{0x820C19B4, 0xC}, EffectName{0x820C19BC, 0xD},
    EffectName{0x820C19C4, 0xA}, EffectName{0x820C19CC, 0xB}, EffectName{0x820C19D4, 0xE},
    EffectName{0x820C19DC, 0xF}, EffectName{0x820C19E4, 4},   EffectName{0x820C19F0, 5},
};

// LawnMenuParser::ParseCommand. Every failure reports, frees its strings and returns the report's value.
void ParseLawnCommand(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x210);
  const uint32_t self = c.r3.u32, command = c.r4.u32, sp = c.r1.u32;
  const uint32_t current = Read(b, self + kParserCurrent);
  const uint32_t vector = command + 8;
  {
    const uint32_t begin = Read(b, command + 0x14);
    Write(b, sp + 0x50, vector);
    if (uint32_t(int32_t(Read(b, command + 0x18) - begin) >> 2) == 0)
      ppc_trap(c, b, 22);
    Write(b, sp + 0x50, begin);
    Write(b, sp + 0x94, 0u);
    Write(b, sp + 0x98, 7u);
    WriteH(b, sp + 0x84, 0);
    Call(c, b, sub_821257D8, 0x821B52B8, {sp + 0x80, Read(b, begin) + 8, 0, 0xFFFFFFFFu});
  }
  Arguments first{c, b, vector, sp + 0x50};
  Arguments later{c, b, vector, sp + 0x9C};
  const auto name = [&](uint32_t lit, uint32_t lr) {
    const uint32_t chars = Read(b, sp + 0x98) >= 8 ? Read(b, sp + 0x84) : sp + 0x84;
    Call(c, b, sub_82601FF0, lr, {chars, lit});
    return c.r3.u32 == 0;
  };
  const auto destroy = [&](uint32_t string, uint32_t lr) { Call(c, b, sub_821256C0, lr, {string}); };
  const auto ok = [&](uint32_t lr) {
    destroy(sp + 0x80, lr);
    c.r3.u64 = 1;
  };
  // A = address of the failing block's first instruction; the block has a fixed shape.
  const auto report = [&](uint32_t a, uint32_t lit, uint32_t temp) {
    Call(c, b, sub_82125658, a + 0x10, {sp + temp, lit});
    Call(c, b, sub_82125658, a + 0x20, {sp + 0xC0, 0x820B4290});
    Call(c, b, sub_8254C6D0, a + 0x30, {self, sp + temp, c.r3.u32});
    const uint32_t result = c.r3.u32;
    destroy(sp + temp, a + 0x3C);
    return result;
  };
  const auto fail = [&](uint32_t a, uint32_t lit, uint32_t temp) {
    const uint32_t result = report(a, lit, temp);
    destroy(sp + 0x80, a + 0x44);
    c.r3.u64 = result;
  };
  const auto failWith = [&](uint32_t a, uint32_t lit, uint32_t temp, std::initializer_list<uint32_t> extras) {
    const uint32_t result = report(a, lit, temp);
    uint32_t lr = a + 0x44;
    for (uint32_t extra : extras) {
      destroy(sp + extra, lr);
      lr += 8;
    }
    destroy(sp + 0x80, lr);
    c.r3.u64 = result;
  };
  const auto readString = [&](uint32_t index, uint32_t string, uint32_t lr) {
    ClearTemp(b, sp + string);
    Call(c, b, sub_82552DB8, lr, {self, first.At(index), sp + string});
    return c.r3.u8 != 0;
  };
  if (name(0x820C18A4, 0x821B52D8)) {
    if (first.ByteSize() != 0xC)
      return fail(0x821B52FC, 0x820C18C0, 0xA0);
    if (Read(b, current + kCurrentWidget) == 0)
      return fail(0x821B5354, 0x820C18FC, 0xA0);
    if (Read(b, current + kCurrentLawnEffects) == 0)
      return fail(0x821B53AC, 0x820C1928, 0xA0);
    if (first.Flag(1) || first.Flag(2))
      return fail(0x821B59F8, 0x820C1974, 0xA0);
    if (!readString(1, 0xE0, 0x821B549C))
      return failWith(0x821B54A8, 0x820C1974, 0xA0, {0xE0});
    uint32_t effect = 0;
    bool found = false;
    for (uint32_t i = 0; i < kEffectNames.size() && !found; ++i) {
      Call(c, b, sub_82495498, 0x821B5508 + i * 0x50, {sp + 0x60, sp + 0xE0});
      const uint32_t converted = c.r3.u32;
      const uint32_t chars = Read(b, converted + 0x18) >= 8 ? Read(b, converted + 4) : converted + 4;
      Call(c, b, sub_82601FF0, 0x821B552C + i * 0x50, {chars, kEffectNames[i].literal});
      found = c.r3.u32 == 0;
      destroy(sp + 0x60, 0x821B553C + i * 0x50);
      if (found)
        effect = kEffectNames[i].value;
    }
    if (!found)
      return failWith(0x821B59A4, 0x820C1974, 0xA0, {0xE0});
    if (!readString(2, 0x1A0, 0x821B58FC))
      return failWith(0x821B5908, 0x820C1974, 0xA0, {0x1A0, 0xE0});
    Call(c, b, sub_82125F60, 0x821B5970, {sp + 0xC0, sp + 0x1A0});
    Call(c, b, sub_82195E48, 0x821B5984,
         {Read(b, current + kCurrentLawnEffects), effect, c.r3.u32, 0xFFFFFFFFu});
    destroy(sp + 0x1A0, 0x821B598C);
    destroy(sp + 0xE0, 0x821B5994);
    return ok(0x821B599C);
  }
  if (name(0x820C19FC, 0x821B5A64)) {
    if (first.ByteSize() != 8)
      return fail(0x821B5A88, 0x820C18C0, 0xA0);
    if (Read(b, current + kCurrentLawnImage) == 0)
      return fail(0x821B5AE0, 0x820C1974, 0xA0);
    if (!readString(1, 0x180, 0x821B5B70))
      return failWith(0x821B5B7C, 0x820C1974, 0xA0, {0x180});
    Call(c, b, sub_821264E0, 0x821B5BE0, {sp + 0x60, 0x820B4816});
    Call(c, b, sub_82496130, 0x821B5BEC, {sp + 0xC0, sp + 0x180});
    {
      const uint32_t app = Read(b, kSexyApp);
      VCall(c, b, app, 0x118, 0x821B5C18, {sp + 0x108, app, c.r3.u32, sp + 0x60, 0, 1});
    }
    Call(c, b, sub_8219F4D0, 0x821B5C20, {sp + 0xC0});
    Call(c, b, sub_8219F4D0, 0x821B5C28, {sp + 0x60});
    Call(c, b, sub_824BB210, 0x821B5C30, {sp + 0x108});
    if (c.r3.u32 != 0) {
      Call(c, b, sub_824BAF58, 0x821B5C44, {sp + 0xA0, sp + 0x108});
      const uint32_t shared = c.r3.u32;
      Call(c, b, sub_824BB060, 0x821B5C5C, {Read(b, current + kCurrentLawnImage) + 0xD4, shared});
      Call(c, b, sub_824BB1A8, 0x821B5C64, {shared});
      Call(c, b, sub_824BB1E0, 0x821B5C6C, {sp + 0x108});
      Write(b, Read(b, current + kCurrentLawnImage) + 0x48, Read(b, c.r3.u32 + 0x24));
      Call(c, b, sub_824BB1E0, 0x821B5C80, {sp + 0x108});
      Write(b, Read(b, current + kCurrentLawnImage) + 0x4C, Read(b, c.r3.u32 + 0x28));
    }
    Call(c, b, sub_824BB1A8, 0x821B5C94, {sp + 0x108});
    destroy(sp + 0x180, 0x821B5C9C);
    return ok(0x821B5CA4);
  }
  if (name(0x820C1A18, 0x821B5CCC)) {
    if (first.ByteSize() != 8)
      return fail(0x821B5CF0, 0x820C18C0, 0x60);
    if (Read(b, current + kCurrentLawnText) == 0)
      return fail(0x821B5D48, 0x820C1974, 0x60);
    if (!readString(1, 0x140, 0x821B5DD8))
      return failWith(0x821B5DE4, 0x820C1974, 0x60, {0x140});
    Call(c, b, sub_82496278, 0x821B5E44, {sp + 0xA0, sp + 0x140});
    Call(c, b, sub_824BDE48, 0x821B5E58, {Read(b, Read(b, kSexyApp) + 0x7A8), sp + 0xA0});
    const uint32_t font = c.r3.u32;
    if (font == 0) {
      const uint32_t result = report(0x821B5E60, 0x820C1A30, 0x60);
      Call(c, b, sub_8219F4D0, 0x821B5EA4, {sp + 0xA0});
      destroy(sp + 0x140, 0x821B5EAC);
      destroy(sp + 0x80, 0x821B5EB4);
      c.r3.u64 = result;
      return;
    }
    Write(b, Read(b, current + kCurrentLawnText) + 0xF0, font);
    Call(c, b, sub_8219F4D0, 0x821B5ECC, {sp + 0xA0});
    destroy(sp + 0x140, 0x821B5ED4);
    return ok(0x821B5EDC);
  }
  if (name(0x820C1A68, 0x821B5F04)) {
    if (first.ByteSize() != 8)
      return fail(0x821B5F28, 0x820C18C0, 0x60);
    if (Read(b, current + kCurrentLawnText) == 0)
      return fail(0x821B5F80, 0x820C1974, 0x60);
    if (!readString(1, 0x160, 0x821B6010))
      return failWith(0x821B601C, 0x820C1974, 0x60, {0x160});
    Call(c, b, sub_82284D98, 0x821B607C, {sp + 0xC0, sp + 0x160});
    Call(c, b, sub_821257D8, 0x821B6094,
         {Read(b, current + kCurrentLawnText) + 0xD4, c.r3.u32, 0, 0xFFFFFFFFu});
    destroy(sp + 0xC0, 0x821B609C);
    destroy(sp + 0x160, 0x821B60A4);
    return ok(0x821B60AC);
  }
  if (name(0x820C1A78, 0x821B60D4)) {
    if (first.ByteSize() != 0x14)
      return fail(0x821B60F8, 0x820C18C0, 0x60);
    if (Read(b, current + kCurrentLawnText) == 0)
      return fail(0x821B6150, 0x820C18FC, 0x60);
    Call(c, b, sub_82553110, 0x821B61CC, {self, first.At(1), sp + 0x50});
    Call(c, b, sub_82553110, 0x821B61FC, {self, later.At(2), sp + 0x114});
    Call(c, b, sub_82553110, 0x821B622C, {self, later.At(3), sp + 0x100});
    Call(c, b, sub_82553110, 0x821B625C, {self, later.At(4), sp + 0xFC});
    const uint32_t text = Read(b, current + kCurrentLawnText);
    const uint32_t table = Read(b, text);
    Call(c, b, sub_82491928, 0x821B627C,
         {sp + 0xA0, Read(b, sp + 0x50), Read(b, sp + 0x114), Read(b, sp + 0x100), Read(b, sp + 0xFC)});
    Table(c, b, table, 0x64, 0x821B6294, {Read(b, current + kCurrentLawnText), 0, c.r3.u32});
    return ok(0x821B629C);
  }
  if (name(0x820C1A94, 0x821B62C4)) {
    if (later.ByteSize() != 8)
      return fail(0x821B62E8, 0x820C18C0, 0x60);
    if (Read(b, current + kCurrentLawnText) == 0)
      return fail(0x821B6340, 0x820C1974, 0x60);
    ClearTemp(b, sp + 0x120);
    Call(c, b, sub_82552DB8, 0x821B63D0, {self, later.At(1), sp + 0x120});
    if (c.r3.u8 == 0)
      return failWith(0x821B63DC, 0x820C1974, 0x60, {0x120});
    uint32_t alignment = 0;
    const auto chars = [&]() { return Read(b, sp + 0x138) >= 8 ? Read(b, sp + 0x124) : sp + 0x124; };
    Call(c, b, sub_82601FF0, 0x821B6454, {chars(), 0x820C1AB8});
    if (c.r3.u32 == 0) {
      alignment = 1;
    } else {
      Call(c, b, sub_82601FF0, 0x821B6484, {chars(), 0x820C1AC4});
      if (c.r3.u32 == 0)
        alignment = 2;
    }
    Write(b, Read(b, current + kCurrentLawnText) + 0xF4, alignment);
    destroy(sp + 0x120, 0x821B64A0);
    return ok(0x821B64A8);
  }
  Call(c, b, sub_8254CE98, 0x821B64BC, {self, command});
  const uint32_t result = c.r3.u32;
  destroy(sp + 0x80, 0x821B64C8);
  c.r3.u64 = result;
}

// Sexy::MenuParser::ParseCommand: reports errors through named literals, one block per command.
class SexyCommand {
public:
  SexyCommand(PPCContext& context, uint8_t* base, uint32_t parser, uint32_t commandArgs)
      : c(context), b(base), sp(context.r1.u32), self(parser), args{context, base, commandArgs, sp + 0x50},
        vector(commandArgs) {}
  uint32_t Run();

private:
  static constexpr uint32_t kText = 0x82073418;
  PPCContext& c;
  uint8_t* b;
  uint32_t sp, self;
  Arguments args;
  uint32_t vector;

  uint32_t Current() const {
    return Read(b, self + kParserCurrent);
  }
  uint32_t Object(uint32_t offset) const {
    return Read(b, Current() + offset);
  }
  void Str(uint32_t string, uint32_t lr) {
    Call(c, b, sub_82125760, lr, {sp + string, 1, 0});
  }
  void Wide(uint32_t string, uint32_t lr) {
    Call(c, b, sub_821269C0, lr, {sp + string, 1, 0});
  }
  void Init(uint32_t string, uint32_t lr) {
    Call(c, b, sub_82125760, lr, {sp + string, 0, 0});
  }
  uint32_t Fail(uint32_t a, int32_t message, int32_t kind, uint32_t temp, uint32_t temp2) {
    Call(c, b, sub_82125658, a + 0xC, {sp + temp, uint32_t(kText + message)});
    Call(c, b, sub_82125658, a + 0x18, {sp + temp2, uint32_t(kText + kind)});
    Call(c, b, sub_8254C6D0, a + 0x28, {self, sp + temp, c.r3.u32});
    const uint32_t result = c.r3.u32;
    Str(temp, a + 0x3C);
    return result;
  }
  bool Is(int32_t literal, uint32_t lr) {
    Call(c, b, sub_82601FF0, lr, {Cstr(b, sp + 0x64), uint32_t(kText + literal)});
    return c.r3.u32 == 0;
  }
  bool ReadInt(uint32_t index, uint32_t local, uint32_t lr) {
    Call(c, b, sub_82553110, lr, {self, args.At(index), sp + local});
    return c.r3.u8 != 0;
  }
  bool ReadText(uint32_t index, uint32_t local, uint32_t lr) {
    Call(c, b, sub_82552DB8, lr, {self, args.At(index), sp + local});
    return c.r3.u8 != 0;
  }
  void AddRef(uint32_t local) {
    const uint32_t shared = Read(b, sp + local);
    if (shared != 0)
      Write(b, shared + 4, Read(b, shared + 4) + 1);
  }
  uint32_t Define();
  uint32_t SetImage();
  uint32_t SetFontId();
  uint32_t CreateElement();
  uint32_t SetEnabled();
  uint32_t SetPosition();
  uint32_t SetBounds();
  uint32_t SetColours();
  uint32_t SetSlotColour();
  uint32_t SetFontLayer();
  uint32_t SetAnimator();
  uint32_t SetTextAlign();
  uint32_t SetFont();
  uint32_t SetText();
  uint32_t SetButtonImage();
  struct ImageIds {
    uint32_t a[4];
    int32_t m[4];
    int32_t k[4];
    uint32_t t[4];
    uint32_t t2[4];
    uint32_t local, initLr, readLr, failA;
    int32_t failM, failK;
    uint32_t failT, failT2, dropLr, nameT;
    int32_t nameOff;
    uint32_t nameLr, pathT, pathLr, loadLocal, loadLr, wideT, wideLr, wideT2, wideLr2, firstLr, secondLr;
    uint32_t field, releaseLr, doneLr;
  };
  uint32_t SetExtraImage(const ImageIds& ids);
  uint32_t Defines();
};

uint32_t SexyCommand::Define() {
  if (args.ByteSize() != 0xC)
    return Fail(0x8254CF2C, -0x1230, -0x1234, 0x7C0, 0x16A0);
  if (args.Flag(1))
    return Fail(0x8254CFB4, -0x11F0, -0x11F4, 0xC80, 0x1200);
  Call(c, b, sub_82495498, 0x8254D02C, {sp + 0x120, args.At(1) + 8});
  Call(c, b, sub_82552320, 0x8254D038, {self, sp + 0x120});
  if (c.r3.u8 != 0) {
    const uint32_t result = Fail(0x8254D040, -0x11BC, -0x11C0, 0xCC0, 0x1280);
    Str(0x120, 0x8254D08C);
    return result;
  }
  const uint32_t map = self + kParserMap;
  Call(c, b, sub_82551288, 0x8254D0A4, {sp + 0x80, map, sp + 0x120});
  const uint32_t proxy = Read(b, sp + 0x80);
  const uint32_t end = Read(b, self + kParserMapEnd);
  if (proxy == 0 || proxy != Read(b, map))
    ppc_trap(c, b, 22);
  const uint32_t found = Read(b, sp + 0x84);
  if (found != end) {
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (found == Read(b, Read(b, proxy) + 0x18))
      ppc_trap(c, b, 22);
    const uint32_t old = Read(b, found + 0x28);
    if (old != 0)
      Table(c, b, Read(b, old), 0, 0x8254D110, {old, 1});
    c.r3.u64 = sp + 0x50;
    c.r4.u64 = map;
    c.r5.u64 = (uint64_t(Read(b, sp + 0x80)) << 32) | Read(b, sp + 0x84);
    c.lr = 0x8254D120;
    sub_82551958(c, b);
  }
  const auto store = [&](uint32_t value, uint32_t local, uint32_t copyLr, uint32_t storeLr, uint32_t freeLr) {
    Call(c, b, sub_82125F60, copyLr, {sp + local, sp + 0x120});
    Write(b, sp + local + 0x1C, value);
    Call(c, b, sub_82552100, storeLr, {sp + 0x88, map, sp + local});
    Str(local, freeLr);
  };
  if (args.Flag(2)) {
    uint32_t block = Alloc(c, b, 0x20, 0x8254D158);
    if (block != 0) {
      Call(c, b, sub_82553550, 0x8254D168, {block});
      block = c.r3.u32;
    }
    Call(c, b, sub_825538C8, 0x8254D1B4, {self, args.At(2), block});
    if (c.r3.u8 == 0) {
      if (block != 0)
        Table(c, b, Read(b, block), 0, 0x8254D1DC, {block, 1});
      Str(0x120, 0x8254D1EC);
      return 0;
    }
    store(block, 0x2A0, 0x8254D200, 0x8254D214, 0x8254D224);
  } else {
    const uint32_t value = args.At(2);
    VCall(c, b, self, 0x28, 0x8254D264, {self, value + 8});
    const uint32_t existing = c.r3.u32;
    if (existing != 0) {
      VCall(c, b, existing, 4, 0x8254D27C, {existing});
      store(c.r3.u32, 0x2C0, 0x8254D28C, 0x8254D2A0, 0x8254D2B0);
    } else {
      VCall(c, b, value, 4, 0x8254D2C8, {value});
      store(c.r3.u32, 0x300, 0x8254D2D8, 0x8254D2EC, 0x8254D2FC);
    }
  }
  Str(0x120, 0x8254D30C);
  return 1;
}

uint32_t SexyCommand::SetImage() {
  if (args.ByteSize() != 8)
    return Fail(0x8254D39C, -0x10C4, -0x10C8, 0xD00, 0x1540);
  if (args.Flag(1))
    return Fail(0x8254D40C, -0x1084, -0x1088, 0x360, 0xFE0);
  Init(0x180, 0x8254D45C);
  if (!ReadText(1, 0x180, 0x8254D494)) {
    const uint32_t result = Fail(0x8254D49C, -0x1050, -0x1054, 0xC40, 0x15E0);
    Str(0x180, 0x8254D4E8);
    return result;
  }
  Call(c, b, sub_82496278, 0x8254D4F8, {sp + 0x260, sp + 0x180});
  Call(c, b, sub_824BDCF0, 0x8254D510, {sp + 0x88, Read(b, Read(b, kSexyApp) + 0x7A8), sp + 0x260});
  Call(c, b, sub_824BB210, 0x8254D514, {c.r3.u32});
  const uint32_t image = c.r3.u32;
  Call(c, b, sub_824BB1A8, 0x8254D520, {sp + 0x88});
  if (image == 0) {
    const uint32_t result = Fail(0x8254D528, -0x101C, -0x1020, 0xAA0, 0x1620);
    Wide(0x260, 0x8254D574);
    Str(0x180, 0x8254D584);
    return result;
  }
  Write(b, Read(b, self + kParserWidget) + kMenuImage, image);
  Wide(0x260, 0x8254D5A0);
  Str(0x180, 0x8254D5B0);
  return 1;
}

uint32_t SexyCommand::SetFontId() {
  if (args.ByteSize() != 8)
    return Fail(0x8254D5F4, -0xFC0, -0xFC4, 0x3A0, 0x1660);
  if (args.Flag(1))
    return Fail(0x8254D664, -0xF80, -0xF84, 0x860, 0xE40);
  ReadInt(1, 0xC8, 0x8254D6D4);
  Write(b, Read(b, self + kParserWidget) + kMenuFontId, Read(b, sp + 0xC8));
  return 1;
}

uint32_t SexyCommand::CreateElement() {
  if (args.ByteSize() != 0xC)
    return Fail(0x8254D724, -0xF38, -0xF3C, 0x3E0, 0xD80);
  if (args.Flag(1) || args.Flag(2))
    return Fail(0x8254D8AC, -0xEF8, -0xEFC, 0x420, 0xE80);
  Call(c, b, sub_82125F60, 0x8254D7FC, {sp + 0xBE0, args.At(1) + 8});
  ReadInt(2, 0xB4, 0x8254D82C);
  VCall(c, b, self, 0x34, 0x8254D840, {self});
  const uint32_t currentSlot = self + kParserCurrent;
  Call(c, b, sub_821B0F00, 0x8254D850, {currentSlot, c.r3.u32});
  Call(c, b, sub_82125F60, 0x8254D85C, {sp + 0xD80, sp + 0xBE0});
  const uint32_t tag = c.r3.u32;
  const uint32_t widget = Read(b, self + kParserWidget);
  const uint32_t widgetTable = Read(b, widget);
  VCall(c, b, self, 0x38, 0x8254D884, {self, tag, Read(b, sp + 0xB4), Read(b, currentSlot)});
  const uint32_t element = c.r3.u32;
  Table(c, b, widgetTable, 0x130, 0x8254D898, {Read(b, self + kParserWidget), element});
  Str(0xBE0, 0x8254D8A8);
  return 1;
}

uint32_t SexyCommand::SetEnabled() {
  if (args.ByteSize() != 8)
    return Fail(0x8254D92C, -0xEAC, -0xEB0, 0x8A0, 0x1680);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254D97C, -0xE6C, -0xE70, 0x460, 0xEC0);
  if (args.Flag(1))
    return Fail(0x8254D9EC, -0xE3C, -0xE40, 0xAE0, 0x12C0);
  Call(c, b, sub_825532C8, 0x8254DA5C, {self, args.At(1), sp + 0x7C});
  const uint32_t widget = Object(kCurrentWidget);
  VCall(c, b, widget, 0x58, 0x8254DA78, {widget, b[sp + 0x7C]});
  return 1;
}

uint32_t SexyCommand::SetPosition() {
  if (args.ByteSize() != 0xC)
    return Fail(0x8254DABC, -0xDF8, -0xDFC, 0x4A0, 0xF00);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254DB0C, -0xDB8, -0xDBC, 0x8E0, 0x14C0);
  ReadInt(1, 0xC4, 0x8254DB7C);
  ReadInt(2, 0xBC, 0x8254DBAC);
  const uint32_t widget = Object(kCurrentWidget);
  VCall(c, b, widget, 0x80, 0x8254E15C, {widget, Read(b, sp + 0xC4), Read(b, sp + 0xBC)});
  return 1;
}

uint32_t SexyCommand::SetBounds() {
  if (args.ByteSize() != 0x14)
    return Fail(0x8254DC0C, -0xD78, -0xD7C, 0x4E0, 0xF40);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254DC5C, -0xD38, -0xD3C, 0xCE0, 0x1300);
  ReadInt(1, 0xB0, 0x8254DCCC);
  ReadInt(2, 0xD0, 0x8254DCFC);
  ReadInt(3, 0xD4, 0x8254DD2C);
  ReadInt(4, 0xCC, 0x8254DD5C);
  const uint32_t widget = Object(kCurrentWidget);
  VCall(c, b, widget, 0x7C, 0x8254DD84,
        {widget, Read(b, sp + 0xB0), Read(b, sp + 0xD0), Read(b, sp + 0xD4), Read(b, sp + 0xCC)});
  return 1;
}

uint32_t SexyCommand::SetColours() {
  if (args.ByteSize() != 0x14)
    return Fail(0x8254DDC8, -0xCEC, -0xCF0, 0x520, 0xF80);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254DE18, -0xCAC, -0xCB0, 0x920, 0x15C0);
  ReadInt(1, 0xA4, 0x8254DE88);
  ReadInt(2, 0xB8, 0x8254DEB8);
  ReadInt(3, 0xD8, 0x8254DEE8);
  ReadInt(4, 0xC0, 0x8254DF18);
  Write(b, sp + 0xE4, Read(b, sp + 0xA4));
  Write(b, sp + 0xE8, Read(b, sp + 0xB8));
  Write(b, sp + 0xEC, Read(b, sp + 0xD8));
  Write(b, sp + 0xF0, Read(b, sp + 0xC0));
  Write(b, sp + 0xE0, Object(kCurrentWidget));
  Call(c, b, sub_82552250, 0x8254DF50, {self + kParserColours, sp + 0xE0});
  return 1;
}

uint32_t SexyCommand::SetSlotColour() {
  if (args.ByteSize() != 0xC)
    return Fail(0x8254DF94, -0xC68, -0xC6C, 0x560, 0xFC0);
  if (args.Flag(1) || !args.Flag(2))
    return Fail(0x8254E160, -0xC28, -0xC2C, 0x960, 0x1500);
  if (!ReadInt(1, 0xA8, 0x8254E06C))
    return Fail(0x8254E074, -0xBF4, -0xBF8, 0xB20, 0x1340);
  Call(c, b, sub_82491858, 0x8254E0BC, {sp + 0xE0});
  Call(c, b, sub_8254C570, 0x8254E0F4, {self, args.At(2), sp + 0xE0});
  if (c.r3.u8 == 0)
    return Fail(0x8254E0FC, -0xBC0, -0xBC4, 0x5A0, 0x1000);
  const uint32_t widget = Object(kCurrentWidget);
  VCall(c, b, widget, 0x64, 0x8254E15C, {widget, Read(b, sp + 0xA8), sp + 0xE0});
  return 1;
}

uint32_t SexyCommand::SetFontLayer() {
  if (args.ByteSize() != 8)
    return Fail(0x8254E1E0, -0xB6C, -0xB70, 0x5E0, 0x1040);
  if (args.Flag(1))
    return Fail(0x8254E250, -0xB2C, -0xB30, 0xC20, 0x1380);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254E2A4, -0xAF8, -0xAFC, 0x620, 0x1080);
  if (Object(kCurrentText) == 0)
    return Fail(0x8254E2F4, -0xAC8, -0xACC, 0x9A0, 0x1640);
  if (!ReadInt(1, 0xAC, 0x8254E36C))
    return Fail(0x8254E374, -0xA78, -0xA7C, 0x660, 0x10C0);
  Write(b, Object(kCurrentText) + 0xF0, Read(b, sp + 0xAC));
  return 1;
}

uint32_t SexyCommand::SetAnimator() {
  const uint32_t size = args.ByteSize();
  if (size != 0x14 && size != 0x10)
    return Fail(0x8254E424, -0xA2C, -0xA30, 0xB60, 0x13C0);
  if (args.Flag(1) || args.Flag(2) || !args.Flag(3))
    return Fail(0x8254E7BC, -0x9EC, -0x9F0, 0x720, 0x1180);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254E504, -0x9B8, -0x9BC, 0x6A0, 0x1100);
  const bool parsed = ReadInt(1, 0x94, 0x8254E57C);
  const int32_t kind = int32_t(Read(b, sp + 0x94));
  if (!parsed || kind < 0 || kind >= 3)
    return Fail(0x8254E77C, -0x988, -0x98C, 0xCA0, 0x1400);
  Init(0x160, 0x8254E5A8);
  if (!ReadText(2, 0x160, 0x8254E5E0)) {
    const uint32_t result = Fail(0x8254E5E8, -0x954, -0x958, 0x9E0, 0xD40);
    Str(0x160, 0x8254E634);
    return result;
  }
  Call(c, b, sub_82125F60, 0x8254E644, {sp + 0xD40, sp + 0x160});
  const uint32_t name = c.r3.u32;
  const uint32_t currentObject = Current();
  VCall(c, b, self, 0x3C, 0x8254E68C, {self, name, args.At(3), currentObject});
  const uint32_t animator = c.r3.u32;
  if (animator == 0) {
    const uint32_t result = Fail(0x8254E694, -0x920, -0x924, 0x6E0, 0x1140);
    Str(0x160, 0x8254E6E0);
    return result;
  }
  const uint32_t count = uint32_t(int32_t(Read(b, vector + 0x10) - Read(b, vector + 0xC)) >> 2);
  if (count > 4) {
    if (ReadInt(4, 0x80, 0x8254E738))
      Write(b, animator + 8, Read(b, sp + 0x80));
  }
  const uint32_t slot = (Read(b, sp + 0x94) + 0x32) * 4 + Object(kCurrentWidget);
  Call(c, b, sub_821B0F00, 0x8254E768, {slot, animator});
  Str(0x160, 0x8254E778);
  return 1;
}

uint32_t SexyCommand::SetTextAlign() {
  if (args.ByteSize() != 8)
    return Fail(0x8254E860, -0x8C8, -0x8CC, 0xA20, 0x1600);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254E8B4, -0x888, -0x88C, 0x760, 0x11C0);
  if (Object(kCurrentButton) == 0)
    return Fail(0x8254E904, -0x858, -0x85C, 0xBA0, 0x1440);
  const uint32_t item = args.At(1);
  Write(b, sp + 0x80, Read(b, vector + 0xC) + 4);
  Call(c, b, sub_82553110, 0x8254E97C, {self, item, sp + 0x50});
  if (c.r3.u8 == 0)
    return Fail(0x8254E984, -0x808, -0x80C, 0x7A0, 0xE00);
  const uint32_t button = Object(kCurrentButton);
  const int32_t align = int32_t(Read(b, sp + 0x50));
  if (button != 0 && align >= 0 && align < 3)
    Write(b, button + 0xF4, uint32_t(align));
  return 1;
}

uint32_t SexyCommand::SetFont() {
  if (args.ByteSize() != 8)
    return Fail(0x8254EA3C, -0x7C4, -0x7C8, 0xA60, 0x1580);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254EA90, -0x784, -0x788, 0x7E0, 0x1240);
  if (Object(kCurrentText) == 0 && Object(kCurrentButton) == 0)
    return Fail(0x8254EAF0, -0x750, -0x758, 0xC60, 0x1480);
  if (args.Flag(1))
    return Fail(0x8254EB60, -0x700, -0x704, 0x820, 0xE20);
  Init(0x1A0, 0x8254EBB0);
  if (!ReadText(1, 0x1A0, 0x8254EBE8)) {
    const uint32_t result = Fail(0x8254EBF0, -0x6CC, -0x6D0, 0x340, 0xE60);
    Str(0x1A0, 0x8254EC3C);
    return result;
  }
  Call(c, b, sub_82496278, 0x8254EC4C, {sp + 0x240, sp + 0x1A0});
  Call(c, b, sub_824BDE48, 0x8254EC60, {Read(b, Read(b, kSexyApp) + 0x7A8), sp + 0x240});
  const uint32_t font = c.r3.u32;
  if (font == 0) {
    const uint32_t result = Fail(0x8254EC68, -0x698, -0x69C, 0x380, 0xEA0);
    Wide(0x240, 0x8254ECB4);
    Str(0x1A0, 0x8254ECC4);
    return result;
  }
  const uint32_t button = Object(kCurrentButton);
  if (button != 0) {
    Write(b, button + 0xD4, font);
  } else {
    const uint32_t text = Object(kCurrentText);
    if (text != 0)
      VCall(c, b, text, 0x124, 0x8254ED10, {text, font});
  }
  Wide(0x240, 0x8254ED20);
  Str(0x1A0, 0x8254ED30);
  return 1;
}

uint32_t SexyCommand::SetText() {
  if (args.ByteSize() != 8)
    return Fail(0x8254ED74, -0x648, -0x64C, 0x3C0, 0xEE0);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254EDC8, -0x608, -0x60C, 0x400, 0xF20);
  if (Object(kCurrentText) == 0 && Object(kCurrentButton) == 0)
    return Fail(0x8254EE28, -0x5D8, -0x5DC, 0x440, 0xF60);
  if (args.Flag(1))
    return Fail(0x8254EE98, -0x588, -0x58C, 0x480, 0xFA0);
  Init(0x140, 0x8254EEE8);
  if (!ReadText(1, 0x140, 0x8254EF20)) {
    const uint32_t result = Fail(0x8254EF28, -0x554, -0x558, 0x4C0, 0xD60);
    Str(0x140, 0x8254EF74);
    return result;
  }
  if (Object(kCurrentButton) != 0) {
    Call(c, b, sub_82496130, 0x8254EF98, {sp + 0x500, sp + 0x140});
    Call(c, b, sub_8247A5E0, 0x8254EFB0, {sp + 0xD60, Read(b, kSexyApp), sp + 0x500, sp + 0x140});
    Call(c, b, sub_82551478, 0x8254EFC0, {Object(kCurrentButton), c.r3.u32});
    Wide(0x500, 0x8254EFD0);
  } else {
    const uint32_t text = Object(kCurrentText);
    VCall(c, b, text, 0x120, 0x8254EFF0, {text, sp + 0x140});
  }
  Str(0x140, 0x8254F000);
  return 1;
}

uint32_t SexyCommand::SetButtonImage() {
  if (args.ByteSize() != 8)
    return Fail(0x8254F044, -0x50C, -0x510, 0x540, 0x1020);
  if (Object(kCurrentWidget) == 0)
    return Fail(0x8254F098, -0x4CC, -0x4D0, 0x580, 0x1060);
  if (Object(kCurrentText) == 0 && Object(kCurrentImage) == 0)
    return Fail(0x8254F0F8, -0x498, -0x4A0, 0x5C0, 0x10A0);
  if (args.Flag(1))
    return Fail(0x8254F168, -0x448, -0x44C, 0x600, 0x10E0);
  Init(0x200, 0x8254F1B8);
  if (!ReadText(1, 0x200, 0x8254F1F0)) {
    const uint32_t result = Fail(0x8254F1F8, -0x414, -0x418, 0x640, 0x1120);
    Str(0x200, 0x8254F244);
    return result;
  }
  Call(c, b, sub_821264E0, 0x8254F254, {sp + 0x680, kText - 0x1249});
  Call(c, b, sub_82496130, 0x8254F260, {sp + 0xDE0, sp + 0x200});
  {
    const uint32_t app = Read(b, kSexyApp);
    VCall(c, b, app, 0x118, 0x8254F28C, {sp + 0x98, app, c.r3.u32, sp + 0x680, 0, 1});
  }
  Wide(0xDE0, 0x8254F29C);
  Wide(0x680, 0x8254F2AC);
  AddRef(0x98);
  Call(c, b, sub_824BB210, 0x8254F2CC, {sp + 0x98});
  if (c.r3.u32 != 0) {
    const uint32_t currentObject = Current();
    if (Read(b, currentObject + kCurrentImage) != 0) {
      Call(c, b, sub_824BB210, 0x8254F2F4, {sp + 0x98});
      Write(b, Read(b, currentObject + kCurrentImage) + 0xD4, c.r3.u32);
    } else if (Read(b, currentObject + kCurrentText) != 0) {
      Call(c, b, sub_824BB210, 0x8254F318, {sp + 0x98});
      Write(b, Read(b, currentObject + kCurrentText) + 0xF8, c.r3.u32);
      const uint32_t first = Current();
      Call(c, b, sub_824BB1E0, 0x8254F32C, {sp + 0x98});
      Write(b, Read(b, first + kCurrentText) + 0x48, Read(b, c.r3.u32 + 0x24));
      const uint32_t second = Current();
      Call(c, b, sub_824BB1E0, 0x8254F344, {sp + 0x98});
      Write(b, Read(b, second + kCurrentText) + 0x4C, Read(b, c.r3.u32 + 0x28));
    }
  }
  Call(c, b, sub_824BB1A8, 0x8254F358, {sp + 0x98});
  Str(0x200, 0x8254F368);
  return 1;
}

uint32_t SexyCommand::SetExtraImage(const ImageIds& ids) {
  if (args.ByteSize() != 8)
    return Fail(ids.a[0], ids.m[0], ids.k[0], ids.t[0], ids.t2[0]);
  if (Object(kCurrentWidget) == 0)
    return Fail(ids.a[1], ids.m[1], ids.k[1], ids.t[1], ids.t2[1]);
  if (Object(kCurrentText) == 0)
    return Fail(ids.a[2], ids.m[2], ids.k[2], ids.t[2], ids.t2[2]);
  if (args.Flag(1))
    return Fail(ids.a[3], ids.m[3], ids.k[3], ids.t[3], ids.t2[3]);
  Init(ids.local, ids.initLr);
  if (!ReadText(1, ids.local, ids.readLr)) {
    const uint32_t result = Fail(ids.failA, ids.failM, ids.failK, ids.failT, ids.failT2);
    Str(ids.local, ids.dropLr);
    return result;
  }
  Call(c, b, sub_821264E0, ids.nameLr, {sp + ids.nameT, uint32_t(kText + ids.nameOff)});
  Call(c, b, sub_82496130, ids.pathLr, {sp + ids.pathT, sp + ids.local});
  {
    const uint32_t app = Read(b, kSexyApp);
    VCall(c, b, app, 0x118, ids.loadLr, {sp + ids.loadLocal, app, c.r3.u32, sp + ids.nameT, 0, 1});
  }
  Wide(ids.wideT, ids.wideLr);
  Wide(ids.wideT2, ids.wideLr2);
  AddRef(ids.loadLocal);
  Call(c, b, sub_824BB210, ids.firstLr, {sp + ids.loadLocal});
  if (c.r3.u32 != 0) {
    const uint32_t currentObject = Current();
    Call(c, b, sub_824BB210, ids.secondLr, {sp + ids.loadLocal});
    Write(b, Read(b, currentObject + kCurrentText) + ids.field, c.r3.u32);
  }
  Call(c, b, sub_824BB1A8, ids.releaseLr, {sp + ids.loadLocal});
  Str(ids.local, ids.doneLr);
  return 1;
}

uint32_t SexyCommand::Defines() {
  if (args.ByteSize() != 8)
    return Fail(0x8254FC98, -0x115C, -0x1160, 0xB80, 0x1560);
  if (!args.Flag(1))
    return Fail(0x8254FD08, -0x111C, -0x1120, 0xBC0, 0x15A0);
  const uint32_t list = args.At(1) + 8;
  uint32_t item = Read(b, list + 0xC);
  if (item > Read(b, list + 0x10))
    ppc_trap(c, b, 22);
  const uint32_t proxy = Read(b, list);
  uint32_t index = 0;
  for (;;) {
    const uint32_t end = Read(b, list + 0x10);
    if (Read(b, list + 0xC) > end)
      ppc_trap(c, b, 22);
    if (proxy == 0 || proxy != Read(b, list))
      ppc_trap(c, b, 22);
    if (item == end)
      return 1;
    Init(0x280, 0x8254FDD4);
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (item >= Read(b, Read(b, proxy) + 0x10))
      ppc_trap(c, b, 22);
    Call(c, b, sub_82552DB8, 0x8254FE04, {self, Read(b, item), sp + 0x280});
    if (c.r3.u8 != 0) {
      Call(c, b, sub_82495C10, 0x8254FE1C, {sp + 0xC00, kText - 0x10EC, index});
      ++index;
      uint32_t block = Alloc(c, b, 0x28, 0x8254FE28);
      if (block != 0) {
        Call(c, b, sub_82552660, 0x8254FE3C, {block, sp + 0xC00});
        block = c.r3.u32;
      }
      Call(c, b, sub_82125F60, 0x8254FE5C, {sp + 0x2E0, sp + 0x280});
      Write(b, sp + 0x2FC, block);
      Call(c, b, sub_82552100, 0x8254FE70, {sp + 0x88, self + kParserMap, sp + 0x2E0});
      Str(0x2E0, 0x8254FE80);
      Str(0xC00, 0x8254FE90);
    }
    Str(0x280, 0x8254FEA0);
    if (proxy == 0)
      ppc_trap(c, b, 22);
    if (item >= Read(b, Read(b, proxy) + 0x10))
      ppc_trap(c, b, 22);
    item += 4;
  }
}

uint32_t SexyCommand::Run() {
  if (Is(-0x1244, 0x8254CF08))
    return Define();
  if (Is(-0x118C, 0x8254D330) || Is(-0x116C, 0x8254D354))
    return Defines();
  if (Is(-0x10E4, 0x8254D378))
    return SetImage();
  if (Is(-0xFE4, 0x8254D5D0))
    return SetFontId();
  if (Is(-0xF50, 0x8254D700))
    return CreateElement();
  if (Is(-0xEC8, 0x8254D908))
    return SetEnabled();
  if (Is(-0xE0C, 0x8254DA98))
    return SetPosition();
  if (Is(-0xD8C, 0x8254DBE8))
    return SetBounds();
  if (Is(-0xD0C, 0x8254DDA4))
    return SetColours();
  if (Is(-0xC80, 0x8254DF70))
    return SetSlotColour();
  if (Is(-0xB90, 0x8254E1BC))
    return SetFontLayer();
  if (Is(-0xA48, 0x8254E3E4))
    return SetAnimator();
  if (Is(-0x8F0, 0x8254E818))
    return 1;
  if (Is(-0x8E0, 0x8254E83C))
    return SetTextAlign();
  if (Is(-0x7D8, 0x8254EA18))
    return SetFont();
  if (Is(-0x660, 0x8254ED50))
    return SetText();
  if (Is(-0x524, 0x8254F020))
    return SetButtonImage();
  if (Is(-0x3E4, 0x8254F388)) {
    static constexpr ImageIds ids{{0x8254F3AC, 0x8254F400, 0x8254F450, 0x8254F4C0},
                                  {-0x3C4, -0x384, -0x350, -0x300},
                                  {-0x3C8, -0x388, -0x358, -0x304},
                                  {0x6C0, 0x700, 0x740, 0x780},
                                  {0x1160, 0x11A0, 0x11E0, 0x1220},
                                  0x220,
                                  0x8254F510,
                                  0x8254F548,
                                  0x8254F550,
                                  -0x2CC,
                                  -0x2D0,
                                  0x320,
                                  0x1260,
                                  0x8254F59C,
                                  0x800,
                                  -0x1236,
                                  0x8254F5AC,
                                  0xDA0,
                                  0x8254F5B8,
                                  0xF8,
                                  0x8254F5E4,
                                  0xDA0,
                                  0x8254F5F4,
                                  0x800,
                                  0x8254F604,
                                  0x8254F624,
                                  0x8254F638,
                                  0xFC,
                                  0x8254F648,
                                  0x8254F658};
    return SetExtraImage(ids);
  }
  if (Is(-0x29C, 0x8254F678)) {
    static constexpr ImageIds ids{{0x8254F69C, 0x8254F6F0, 0x8254F740, 0x8254F7B0},
                                  {-0x27C, -0x23C, -0x208, -0x1B8},
                                  {-0x280, -0x240, -0x210, -0x1BC},
                                  {0x840, 0x880, 0x8C0, 0x900},
                                  {0x12A0, 0x12E0, 0x1320, 0x1360},
                                  0x1C0,
                                  0x8254F800,
                                  0x8254F838,
                                  0x8254F840,
                                  -0x184,
                                  -0x188,
                                  0x940,
                                  0x13A0,
                                  0x8254F88C,
                                  0x980,
                                  -0x1235,
                                  0x8254F89C,
                                  0xD20,
                                  0x8254F8A8,
                                  0x108,
                                  0x8254F8D4,
                                  0xD20,
                                  0x8254F8E4,
                                  0x980,
                                  0x8254F8F4,
                                  0x8254F914,
                                  0x8254F928,
                                  0x100,
                                  0x8254F938,
                                  0x8254F948};
    return SetExtraImage(ids);
  }
  if (Is(-0x154, 0x8254F968)) {
    static constexpr ImageIds ids{{0x8254F98C, 0x8254F9E0, 0x8254FA30, 0x8254FAA0},
                                  {-0x12C, -0xEC, -0xB8, -0x68},
                                  {-0x130, -0xF0, -0xC0, -0x6C},
                                  {0x9C0, 0xA00, 0xA40, 0xA80},
                                  {0x13E0, 0x1420, 0x1460, 0x14A0},
                                  0x1E0,
                                  0x8254FAF0,
                                  0x8254FB28,
                                  0x8254FB30,
                                  -0x34,
                                  -0x38,
                                  0xAC0,
                                  0x14E0,
                                  0x8254FB7C,
                                  0xB00,
                                  -0x1232,
                                  0x8254FB8C,
                                  0xDC0,
                                  0x8254FB98,
                                  0x88,
                                  0x8254FBC4,
                                  0xDC0,
                                  0x8254FBD4,
                                  0xB00,
                                  0x8254FBE4,
                                  0x8254FC04,
                                  0x8254FC18,
                                  0x104,
                                  0x8254FC28,
                                  0x8254FC38};
    return SetExtraImage(ids);
  }
  return Fail(0x8254FC3C, 0, -4, 0xB40, 0x1520);
}

void ParseSexyCommand(PPCContext& c, uint8_t* b) {
  Frame frame(c, b, 0x1710);
  const uint32_t self = c.r3.u32, command = c.r4.u32, sp = c.r1.u32;
  const uint32_t begin = Read(b, command + 0x14);
  Write(b, sp + 0x50, command + 8);
  if (uint32_t(int32_t(Read(b, command + 0x18) - begin) >> 2) == 0)
    ppc_trap(c, b, 22);
  Write(b, sp + 0x50, begin);
  Call(c, b, sub_82125F60, 0x8254CEE4, {sp + 0x60, Read(b, begin) + 8});
  SexyCommand parser(c, b, self, command + 8);
  const uint32_t result = parser.Run();
  Call(c, b, sub_82125760, 0x8254CF78, {sp + 0x60, 1, 0});
  c.r3.u64 = result;
}
#endif
} // namespace
#ifndef PVZ_BATCH_SYNTHETIC_TEST
#define LEAF(A, P, N, O, R, I)                                                                               \
  PVZ_NATIVE_BATCH_REPLACEMENT(b012, P, menu_##A, sub_##A, N, pvz::native::Safety::DeclaredOutputsOnly, O, R)
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b012, P, menu_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly, noOutputs, \
                               NoRanges)
#endif
SNAP(82199D40, true, ConstructLawnMenuWidget)
SNAP(82199E28, true, CreateLawnParser)
SNAP(82199EE8, false, DeleteLawnMenuWidget)
SNAP(821B4058, true, DeleteLawnParser)
SNAP(821B4218, true, CreateLawnCurrent)
SNAP(821B4298, true, CreateLawnElement)
SNAP(821B4988, true, ParseLawnAnimator)
SNAP(821B5248, true, ParseLawnCommand)
SNAP(821B6B30, true, ThunkDeleteLawnParser)
SNAP(821B6B40, true, DestructLawnMenuWidget)
SNAP(82211850, true, RestartSlide)
SNAP(82211AC8, true, UpdateSlide)
SNAP(8227F1E8, false, UpdateCurve)
SNAP(824E3EF8, true, UpdateMenuWidget)
SNAP(824E3FB8, false, DrawMenuImage)
SNAP(824E4018, true, MenuWidgetPrepare)
SNAP(824E4058, true, ApplyMenuFont)
SNAP(824E40B0, true, AddMenuChild)
SNAP(824E40C8, false, CreateMenuParser)
SNAP(824E4200, true, MoveMenuWidget)
SNAP(824E42D8, true, ShowMenu)
SNAP(824E4440, true, HideMenu)
SNAP(824E4570, false, ConstructMenuWidget)
SNAP(824E46C0, true, ConstructMenuWidgetText)
SNAP(824E4850, true, SetMenuText)
SNAP(824E4910, true, AddedToManager)
SNAP(824E49A8, false, DeleteMenuWidget)
SNAP(8254C4F8, false, CreateMenuCurrent)
SNAP(8254C810, false, DestroyStringReturnZero)
SNAP(8254C848, true, CreateMenuElement)
SNAP(8254CBE8, true, FlushColours)
SNAP(8254CD98, true, ConstructMenuParser)
SNAP(8254CE98, true, ParseSexyCommand)
SNAP(825520A8, false, ThunkDeleteMenuParser)
SNAP(825520B0, false, DeleteMenuParser)
LEAF(821E3308, true, RestartCurve, noOutputs, CurveRanges, Restart)
LEAF(82211BE8, true, SlideDone, r3Out, NoRanges, SlideTicks)
LEAF(8227F420, true, CurveDone, r3Out, NoRanges, CurveTicks)
LEAF(824E4158, true, AllChildrenIdle, r3Out, NoRanges, Children)
#undef LEAF
#undef SNAP
