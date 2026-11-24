// B039. Complete Xbox 584109FF / 0.0.1.4 translations of TitleScreen, T20.
// Reading aid only: research/pvz-pc Lawn/Widget/TitleScreen.cpp (MIT). Behaviour comes from Xbox bodies.
#include "native/replacement.h"
#include "pvz_pch.h"
#include "guest_memory.h"
#include "xbox/TitleScreen.h"
#include "native/guest_call.h"
#include <array>
#include <cmath>
#include <climits>
PVZ_NATIVE_BATCH(b039)
REX_EXTERN(sub_8214D820);
REX_EXTERN(sub_821256C0);
REX_EXTERN(sub_821257D8);
REX_EXTERN(sub_82185B60);
REX_EXTERN(sub_821A8EE0);
REX_EXTERN(sub_821AD4F8);
REX_EXTERN(sub_821C7820);
REX_EXTERN(sub_821E1560);
REX_EXTERN(sub_82218518);
REX_EXTERN(sub_822197F8);
REX_EXTERN(sub_8227B4C8);
REX_EXTERN(sub_8227C190);
REX_EXTERN(sub_8227C240);
REX_EXTERN(sub_82284E88);
REX_EXTERN(sub_822CA110);
REX_EXTERN(sub_82472BD8);
REX_EXTERN(sub_82472BF8);
REX_EXTERN(sub_824729D8);
REX_EXTERN(sub_82473C60);
REX_EXTERN(sub_82473E88);
REX_EXTERN(sub_82475AB8);
REX_EXTERN(sub_82491858);
REX_EXTERN(sub_824918E0);
REX_EXTERN(sub_82491928);
REX_EXTERN(sub_824922F0);
REX_EXTERN(sub_824923C8);
REX_EXTERN(sub_824930D0);
REX_EXTERN(sub_82493E10);
REX_EXTERN(sub_8249A0C0);
REX_EXTERN(sub_8249A100);
REX_EXTERN(sub_8249A120);
REX_EXTERN(sub_8249B650);
REX_EXTERN(sub_8249B718);
REX_EXTERN(sub_8249C150);
REX_EXTERN(sub_8249C6A8);
REX_EXTERN(sub_8249D0E8);
REX_EXTERN(sub_8249DB80);
REX_EXTERN(sub_8249DD50);
REX_EXTERN(sub_824A5F48);
REX_EXTERN(sub_824A9E18);
REX_EXTERN(sub_824AABD0);
REX_EXTERN(__imp__XGetGameRegion);
REX_EXTERN(sub_825DDB78);
REX_EXTERN(sub_825F8F50);
REX_EXTERN(sub_825F9350);
namespace {
using namespace pvz::xbox;
using pvz::guest::Float;
using pvz::guest::Read;
using pvz::guest::Write;
using pvz::native::Call;
using pvz::native::Frame;

const std::array<pvz::native::RegisterOutput, 0> noOutputs{};
const auto NoRanges = [](const PPCContext&) { return std::array<pvz::native::Range, 0>{}; };
template <class T> T& At(uint8_t* b, uint32_t p) {
  return *reinterpret_cast<T*>(b + p);
}
double Frsp(double v) {
  return double(float(v));
}
double Fadds(double x, double y) {
  return double(float(x + y));
}
double Fsubs(double x, double y) {
  return double(float(x - y));
}
double Fmuls(double x, double y) {
  return double(float(x * y));
}
double Fdivs(double x, double y) {
  return double(float(x / y));
}
double Fmadds(double a, double c, double add) {
  return double(float(std::fma(a, c, add)));
}
double Fnmsubs(double a, double c, double b) {
  return double(float(-std::fma(a, c, -b)));
}
uint32_t Truncate(double v) {
  if (std::isnan(v) || v < double(INT_MIN))
    return 0x80000000u;
  if (v >= double(INT_MAX))
    return INT_MAX;
  return uint32_t(int32_t(v));
}
// fctiwz + stfd + lwz of the low word through the shared 0x50 stack slot.
uint32_t StoreTruncate(uint8_t* b, uint32_t sp, double v) {
  const uint32_t low = Truncate(v);
  Write(b, sp + 0x50, low & 0x80000000u ? 0xFFFFFFFFu : 0u);
  Write(b, sp + 0x54, low);
  return low;
}
double ConvertInt(uint8_t* b, uint32_t sp, uint32_t value) {
  const int64_t wide = int64_t(int32_t(value));
  Write(b, sp + 0x50, uint32_t(uint64_t(wide) >> 32));
  Write(b, sp + 0x54, uint32_t(wide));
  return double(wide);
}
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

void Construct(PPCContext& c, uint8_t* b) {
  c.fpscr.disableFlushMode();
  const uint32_t self = c.r3.u32, app = c.r4.u32;
  Frame frame(c, b, 0xC0);
  const uint32_t sp = c.r1.u32;
  Write(b, sp + 0xD4, self);
  Go(c, b, sub_82473E88, 0x82218284);
  auto& t = At<TitleScreen>(b, self);
  const uint32_t zero = Read(b, 0x820B5244);
  Write(b, self + 0xD4, 0x82060CD8);
  Write(b, self + 0xDC, zero);
  t.vtable = 0x820CB6BC;
  Write(b, self + 0xE0, Read(b, 0x820B559C));
  Write(b, self + 0xE4, Read(b, 0x820B50C4));
  t.vtable_68 = 0x820CB7DC;
  Write(b, self + 0xE8, zero);
  t.listener_vtable = 0x820CB810;
  Write(b, self + 0xF8, zero);
  t.app = app;
  t.ticks = 0;
  t.loading_done = 0;
  t.drawn_once = 0;
  t.needs_setup = 1;
  t.state = 0;
  t.timer_total = 0;
  t.timer = 0;
  t.ready = 0;
  Write(b, sp + 0x50, self + 0xD4);
  Call(c, b, sub_825DDB78, 0x82218320, {0x124});
  uint32_t button = c.r3.u32;
  Write(b, sp + 0x50, button);
  if (button) {
    Go(c, b, sub_82473E88, 0x82218334);
    auto& s = At<TitleStartButton>(b, button);
    s.vtable = 0x820CB564;
    s.vtable_68 = 0x820CB684;
    Call(c, b, sub_82491858, 0x82218354, {button + 0xD4});
    Call(c, b, sub_82491858, 0x8221835C, {button + 0xE4});
    s.title = self;
    s.field_114 = 7;
    s.field_110 = 0;
    s.field_100 = 0;
    Write(b, button + 0x120, zero);
    s.font = 0;
    s.player_index = 0;
    s.animation_state = 0;
  } else {
    button = 0;
  }
  t.start_button = button;
  Call(c, b, sub_824918E0, 0x822183A4, {sp + 0x60, 0xDA, 0xB8, 0x21});
  uint32_t color = c.r3.u32;
  uint32_t target = uint32_t(t.start_button);
  for (uint32_t i = 0; i < 4; ++i)
    Write(b, target + 0xD4 + i * 4, Read(b, color + i * 4));
  Call(c, b, sub_824918E0, 0x822183E4, {sp + 0x70, 0xDA, 0xB8, 0x21});
  color = c.r3.u32;
  target = uint32_t(t.start_button);
  for (uint32_t i = 0; i < 4; ++i)
    Write(b, target + 0xE4 + i * 4, Read(b, color + i * 4));
  At<TitleStartButton>(b, uint32_t(t.start_button)).flag_72 = 1;
  At<TitleStartButton>(b, uint32_t(t.start_button)).flag_70 = 0;
  t.fade = 0;
  t.flag_110 = 0;
  t.flag_111 = 0;
  t.flag_112 = 0;
  t.flag_113 = 0;
  t.flag_114 = 1;
  c.r3.u64 = self;
}
void Delete(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, flags = c.r4.u32;
  Frame frame(c, b, 0x70);
  Go(c, b, sub_82218518, 0x822184E0);
  c.r3.u64 = self;
  if (flags & 1) {
    Go(c, b, sub_825F8F50, 0x822184F4);
    c.r3.u64 = self;
  }
}
void Destruct(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  Write(b, c.r1.u32 + 0x84, self);
  auto& t = At<TitleScreen>(b, self);
  t.vtable = 0x820CB6BC;
  t.vtable_68 = 0x820CB7DC;
  t.listener_vtable = 0x820CB810;
  const uint32_t button = t.start_button;
  if (button)
    VCall(c, b, button, 0, 0x8221857C, {button, 1});
  Call(c, b, sub_82473C60, 0x82218584, {self});
}
void Draw(PPCContext& c, uint8_t* b) {
  c.fpscr.disableFlushMode();
  const uint32_t self = c.r3.u32, g = c.r4.u32;
  Frame frame(c, b, 0x1D0);
  const uint32_t sp = c.r1.u32;
  auto& t = At<TitleScreen>(b, self);
  constexpr uint32_t kBlack = 0x827D2D34, kWhite = 0x827D2D24, kScreenRect = 0x828195D8;
  Call(c, b, sub_8249A120, 0x822185FC, {g, 1});
  Call(c, b, sub_824729D8, 0x82218608, {self, g});
  if (int32_t(t.state) == 0) {
    Call(c, b, sub_8249A0C0, 0x82218624, {g, kBlack});
    Call(c, b, sub_8249B718, 0x82218634, {g, kScreenRect});
    if (!t.drawn_once)
      t.drawn_once = 1;
    return;
  }
  if (int32_t(t.state) == 1) {
    Call(c, b, sub_8249A0C0, 0x82218664, {g, kWhite});
    Call(c, b, sub_8249B718, 0x82218678, {g, kScreenRect});
    Call(c, b, sub_8227B4C8, 0x82218694, {0x1E, 0, uint32_t(t.timer), 0xFF, 0, 1});
    const uint32_t alpha = c.r3.u32;
    Call(c, b, sub_8249A100, 0x822186A4, {g, 1});
    Call(c, b, sub_82491928, 0x822186BC, {sp + 0x50, 0xFF, 0xFF, 0xFF, alpha});
    Call(c, b, sub_8249A0C0, 0x822186C8, {g, c.r3.u32});
    const uint32_t image = Read(b, 0x82D0A254);
    const uint32_t imageHeight = Read(b, image + 0x28), imageWidth = Read(b, image + 0x24);
    const double scale = Float(b, 0x820B5280);
    Write(b, sp + 0x80, 0);
    Write(b, sp + 0x84, 0);
    Write(b, sp + 0x8C, imageHeight);
    Write(b, sp + 0x88, imageWidth);
    const double h = Frsp(ConvertInt(b, sp, imageHeight));
    const double w = ConvertInt(b, sp, imageWidth);
    const uint32_t stream = Read(b, Read(b, uint32_t(t.app) + kLawnAppLoadingStream) + 0x30);
    const uint32_t halfWidth = uint32_t(int32_t(t.width) / 2);
    const uint32_t halfHeight = uint32_t(int32_t(t.height) / 2);
    const double centerX = ConvertInt(b, sp, halfWidth);
    const double centerYRaw = ConvertInt(b, sp, halfHeight);
    const uint32_t refHeight = Read(b, stream + 0xC);
    const double scaled = Frsp(ConvertInt(b, sp, refHeight));
    const double aspect = Fdivs(Frsp(w), h);
    const double centerY = Frsp(centerYRaw);
    const double destHeight = Fmuls(scaled, scale);
    const double destWidth = Fmuls(aspect, destHeight);
    const double half = Float(b, 0x820B5348);
    const uint32_t widthInt = StoreTruncate(b, sp, destWidth);
    const double left = Fnmsubs(destWidth, half, Frsp(centerX));
    const double top = Fnmsubs(destHeight, half, centerY);
    const uint32_t heightInt = StoreTruncate(b, sp, destHeight);
    Write(b, sp + 0x68, widthInt);
    const uint32_t leftInt = StoreTruncate(b, sp, left);
    const uint32_t topInt = StoreTruncate(b, sp, top);
    Write(b, sp + 0x6C, heightInt);
    Write(b, sp + 0x60, leftInt);
    Write(b, sp + 0x64, topInt);
    Call(c, b, sub_8249C150, 0x822187F4, {g, image, sp + 0x60, sp + 0x80});
    const uint32_t remaining = uint32_t(t.timer_total) - uint32_t(t.timer);
    Call(c, b, sub_8227B4C8, 0x82218818, {0, 0x1E, remaining, 0xFF, 0, 1});
    Call(c, b, sub_82491928, 0x82218830, {sp + 0x50, 0xFF, 0xFF, 0xFF, c.r3.u32});
    Call(c, b, sub_8249A0C0, 0x8221883C, {g, c.r3.u32});
    Call(c, b, sub_8249B718, 0x82218848, {g, kScreenRect});
    Call(c, b, sub_8249A100, 0x82218854, {g, 0});
    return;
  }
  if (!t.ready) {
    Call(c, b, sub_8249A0C0, 0x82218874, {g, kWhite});
    Call(c, b, sub_8249B650, 0x8221888C, {g, 0, 0, uint32_t(t.width), uint32_t(t.height)});
    return;
  }
  if (t.needs_setup)
    return;
  const uint32_t offsetX = Read(b, kScreenRect), offsetY = Read(b, kScreenRect + 4);
  Call(c, b, sub_8249D0E8, 0x822188BC, {g, Read(b, 0x82D0A1EC), offsetX, offsetY});
  c.f1.f64 = Fmuls(Frsp(ConvertInt(b, sp, uint32_t(t.ticks))), Float(b, 0x820B5664));
  Go(c, b, sub_825F9350, 0x822188E8);
  const double sine = Frsp(c.f1.f64);
  const double half = Float(b, 0x820B5348);
  const double threshold = Float(b, 0x820B54E4);
  const double f27 = Float(b, 0x820B53F0);
  const double one = Float(b, 0x820B526C);
  const double glow = Fmuls(Fadds(sine, one), half);
  if (glow > threshold) {
    Call(c, b, sub_8249D0E8, 0x82218934,
         {g, Read(b, 0x82D0A4E4), Read(b, kScreenRect) + 0x2AA, Read(b, kScreenRect + 4) + 0x145});
    Call(c, b, sub_8249A100, 0x82218940, {g, 1});
    const uint32_t alpha = StoreTruncate(b, sp, Fmuls(Fsubs(glow, half), f27));
    Call(c, b, sub_82491928, 0x82218968, {sp + 0x50, 0xFF, 0xFF, 0xFF, alpha});
    Call(c, b, sub_8249A0C0, 0x82218974, {g, c.r3.u32});
    Call(c, b, sub_8249D0E8, 0x82218994,
         {g, Read(b, 0x82D09FE4), Read(b, kScreenRect) + 0x23F, Read(b, kScreenRect + 4) + 0xD5});
    Call(c, b, sub_8249A100, 0x822189A0, {g, 0});
  }
  const uint32_t timer = uint32_t(t.timer);
  if (int32_t(timer) > 0x3C)
    Call(c, b, sub_8227B4C8, 0x822189DC, {0x64, 0x3C, timer, 0xFFFFFF38u, 0xA, 2});
  else
    Call(c, b, sub_8227B4C8, 0x822189DC, {0x3C, 0x32, timer, 0xA, 0xF, 9});
  Call(c, b, sub_8249D0E8, 0x822189F4, {g, Read(b, 0x82D0A4D4), 0x32, c.r3.u32});
  const uint32_t buttonY = uint32_t(At<TitleStartButton>(b, uint32_t(t.start_button)).y) - 0x11;
  Call(c, b, sub_8249D0E8, 0x82218A18, {g, Read(b, 0x82D0A83C), 0xA8, buttonY + 0x12});
  auto drawParticles = [&](uint32_t lrSeed, uint32_t lrDraw, uint32_t lrNext) {
    Write(b, sp + 0x50, 0);
    Call(c, b, sub_8214D820, lrSeed,
         {Read(b, Read(b, uint32_t(t.app) + kLawnAppLoadedThreads) + 8), sp + 0x50});
    while (uint8_t(c.r3.u32)) {
      Call(c, b, sub_821E1560, lrDraw, {Read(b, sp + 0x50), g, 0});
      Call(c, b, sub_8214D820, lrNext,
           {Read(b, Read(b, uint32_t(t.app) + kLawnAppLoadedThreads) + 8), sp + 0x50});
    }
  };
  const double progress = float(t.progress), full = float(t.full_width);
  if (!(progress < full)) {
    Call(c, b, sub_8249D0E8, 0x82218A40, {g, Read(b, 0x82D0A78C), 0xA4, buttonY});
    drawParticles(0x82218A5C, 0x82218A78, 0x82218A8C);
  } else {
    Call(c, b, sub_8249DB80, 0x82218AA8, {sp + 0xC0, g});
    const uint32_t clipWidth = StoreTruncate(b, sp, double(float(t.progress)));
    const uint32_t bar = Read(b, 0x82D0A78C);
    Call(c, b, sub_8249C6A8, 0x82218AD4, {sp + 0xC0, 0xA4, buttonY, clipWidth, Read(b, bar + 0x28)});
    Call(c, b, sub_8249D0E8, 0x82218AE8, {sp + 0xC0, Read(b, 0x82D0A78C), 0xA4, buttonY});
    const double current = float(t.progress);
    const double tip = Fmuls(current, Float(b, 0x820B5668));
    const double fraction = Fdivs(current, double(float(t.full_width)));
    Write(b, sp + 0x50, std::bit_cast<uint32_t>(float(current)));
    const double zero = Float(b, 0x820B5244);
    const double scaledTip = Fmuls(tip, Float(b, 0x820B566C));
    double alphaScale;
    if (!(fraction > zero)) {
      alphaScale = Float(b, 0x820B543C);
    } else if (!(fraction < one)) {
      alphaScale = Float(b, 0x820B544C);
    } else {
      alphaScale = Fmadds(fraction, Float(b, 0x820B5670), Float(b, 0x820B543C));
    }
    Call(c, b, sub_824A9E18, 0x82218B44, {sp + 0x90});
    const double y = Frsp(ConvertInt(b, sp, buttonY));
    const double originX = Float(b, g + 8), originY = Float(b, g + 0xC);
    const double adjust = Float(b, 0x820B5560);
    const double f2Base = Fadds(y, Float(b, 0x820B5398));
    c.f1.f64 = Fadds(Fadds(originX, tip), Float(b, 0x820B5674));
    c.f2.f64 = Fadds(Fadds(Fnmsubs(alphaScale, adjust, f2Base), originY), adjust);
    c.f3.f64 = scaledTip;
    c.f4.f64 = alphaScale;
    c.f5.f64 = alphaScale;
    Call(c, b, sub_8227C190, 0x82218B98, {sp + 0x90});
    drawParticles(0x82218BB4, 0x82218BD0, 0x82218BE4);
    const uint32_t glowImage = Read(b, 0x82D0A200);
    const uint32_t glowHeight = Read(b, glowImage + 0x28), glowWidth = Read(b, glowImage + 0x24);
    Write(b, sp + 0x70, 0);
    Write(b, sp + 0x74, 0);
    Write(b, sp + 0x7C, glowHeight);
    Write(b, sp + 0x78, glowWidth);
    Call(c, b, sub_8227C240, 0x82218C30,
         {g, glowImage, sp + 0x90, g + 0x20, kBlack, Read(b, g + 0x44), sp + 0x70});
    Call(c, b, sub_8249DD50, 0x82218C38, {sp + 0xC0});
  }
  if (int32_t(t.fade) >= 0x14)
    return;
  const double fadeStep = Fmuls(Frsp(ConvertInt(b, sp, uint32_t(t.fade))), Float(b, 0x820B50C8));
  const uint32_t alpha = StoreTruncate(b, sp, Fnmsubs(fadeStep, f27, f27));
  Call(c, b, sub_82491928, 0x82218C84, {sp + 0x50, 0, 0, 0, alpha});
  Call(c, b, sub_8249A0C0, 0x82218C90, {g, c.r3.u32});
  Call(c, b, sub_8249B718, 0x82218C9C, {g, kScreenRect});
  t.fade = uint32_t(t.fade) + 1;
}

void SetButtonLabel(PPCContext& c, uint8_t* b, uint32_t self, uint32_t sp, uint32_t text, uint32_t lrLoad,
                    uint32_t lrAssign, uint32_t lrFree) {
  Call(c, b, sub_82284E88, lrLoad, {sp + 0x60, text});
  const uint32_t button = At<TitleScreen>(b, self).start_button;
  Call(c, b, sub_821257D8, lrAssign, {button + 0xFC, c.r3.u32, 0, 0xFFFFFFFFu});
  Call(c, b, sub_821256C0, lrFree, {sp + 0x60});
}
void Update(PPCContext& c, uint8_t* b) {
  c.fpscr.disableFlushMode();
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x130);
  const uint32_t sp = c.r1.u32;
  auto& t = At<TitleScreen>(b, self);
  Go(c, b, sub_82472BF8, 0x82218D08);
  const uint32_t app = t.app;
  if (b[app + kLawnAppLawnMenuHidden])
    return;
  c.r3.u64 = self;
  IndirectCall(c, b, self, 0x10, 0x82218D2C);
  if (!t.drawn_once)
    return;
  if (int32_t(t.state) == 0) {
    Call(c, b, sub_821C7820, 0x82218D5C, {Read(b, app + kLawnAppAudioStream)});
    Call(c, b, sub_82475AB8, 0x82218D64, {app});
    Go(c, b, __imp__XGetGameRegion, 0x82218D68);
    const uint32_t language = c.r3.u32;
    bool logo = false;
    if (t.flag_114) {
      VCall(c, b, app, 0x19C, 0x82218D8C, {app});
      logo = !uint8_t(c.r3.u32) && language == 0xFF;
    }
    t.state = logo ? 1 : 2;
    t.timer_total = logo ? 0x1F4 : 0x64;
    t.timer = logo ? 0x1F4 : 0x64;
  }
  t.ticks = int32_t(t.ticks) + 1;
  if (t.loading_done)
    At<TitleStartButton>(b, uint32_t(t.start_button)).animation_state = 2;
  if (int32_t(t.timer) > 0)
    t.timer = int32_t(t.timer) - 1;
  if (int32_t(t.state) == 1) {
    if (int32_t(t.timer) == 0) {
      t.state = 2;
      t.timer_total = 0x64;
      t.timer = 0x64;
    }
    return;
  }
  if (!t.ready)
    return;
  VCall(c, b, app, 0x10C, 0x82218E3C, {app});
  double f31 = Frsp(c.f1.f64);
  constexpr uint32_t r27 = 0x820B50C4, r29 = 0x820B5310;
  const double f20 = Float(b, r27 + 0x1A8);
  double f30 = Float(b, r29 + 0xA4);
  if (t.needs_setup) {
    t.needs_setup = 0;
    SetButtonLabel(c, b, self, sp, 0x820BFED0, 0x82218E80, 0x82218E98, 0x82218EA0);
    At<TitleStartButton>(b, uint32_t(t.start_button)).font = Read(b, 0x82D0A8D4);
    const uint32_t button = t.start_button;
    const uint32_t full = StoreTruncate(b, sp, double(float(t.full_width)));
    VCall(c, b, button, 0x7C, 0x82218EE0, {button, 0xB6, 0x320, full, 0x40});
    const double f0a = Float(b, r29 + 0xA0), f13a = Float(b, r29 + 0x724);
    At<TitleStartButton>(b, uint32_t(t.start_button)).flag_70 = 1;
    double f0 = f13a;
    if (f31 > f0a)
      f0 = Fdivs(Frsp(ConvertInt(b, sp, uint32_t(t.ticks))), f31);
    f0 = Fmuls(Fsubs(f20, f31), f0);
    if (f0 > f30) {
      if (!(f0 < f13a))
        f0 = f13a;
    } else {
      f0 = f30;
    }
    t.rate = float(Fdivs(float(t.full_width), f0));
    double f13 = Float(b, r29 + 0x1AC);
    if (f31 < f13)
      f13 = f31;
    t.start_fraction = float(f13);
  }
  const double e8 = float(t.start_fraction);
  const uint32_t timer = uint32_t(t.timer);
  f31 = Fdivs(Fsubs(f31, e8), Fsubs(f20, e8));
  if (int32_t(timer) > 10)
    Call(c, b, sub_8227B4C8, 0x82218FAC, {0x78, 0xA, timer, 0x320, 0x1F4, 2});
  else
    Call(c, b, sub_8227B4C8, 0x82218FAC, {0xA, 0, timer, 0x1F4, 0x211, 9});
  const uint32_t position = c.r3.u32;
  const uint32_t button = t.start_button;
  const uint32_t full = StoreTruncate(b, sp, double(float(t.full_width)));
  VCall(c, b, button, 0x7C, 0x82218FE0,
        {button, Read(b, button + 0x40), position, full, Read(b, button + 0x4C)});
  if (int32_t(t.timer) > 0)
    return;
  Call(c, b, sub_82185B60, 0x82218FF8, {Read(b, app + kLawnAppLoadedThreads)});
  const uint8_t done = t.loading_done;
  const double f21 = float(t.progress);
  double f13 = Fadds(f21, double(float(t.rate)));
  const double f0 = float(t.full_width);
  t.progress = float(f13);
  if (!done) {
    const double limit = Fmuls(f0, Float(b, r29 + 0x228));
    if (f13 > limit)
      t.progress = float(limit);
  } else if (f13 > f0) {
    SetButtonLabel(c, b, self, sp, 0x820CB51C, 0x82219048, 0x82219060, 0x82219068);
    t.progress = t.full_width;
  }
  const double f10 = Float(b, r29 + 0x70);
  const double threshold = Fadds(double(float(t.last_fraction)), f10);
  const bool advance = f31 > threshold || done;
  if (advance) {
    const double f11 = Float(b, 0x820B5244);
    double target = f0;
    if (!(f31 > f11))
      target = f11;
    else if (f31 < f20)
      target = Fmuls(Fmuls(f31, f31), target);
    const double delta = Fsubs(target, double(float(t.progress)));
    const double base = Float(b, r29 + 0x728);
    double weight = base;
    if (f31 > f11)
      weight = !(f31 < f20) ? double(Float(b, r29 + 0x72C)) : Fmadds(f31, Float(b, r29 + 0x730), base);
    if (done)
      weight = base;
    const double newRate = Fmadds(Fmuls(std::fabs(delta), weight), delta, double(float(t.rate)));
    t.rate = float(newRate);
    double low;
    if (!(f31 > f11))
      low = Float(b, r27);
    else if (!(f31 < f20))
      low = f10;
    else
      low = Fmadds(f31, Float(b, r29 + 0x734), Float(b, r27));
    double high = Float(b, r29 + 0x3C);
    if (b[app + kLawnAppSkipTitleBars]) {
      low = f11;
      high = f30;
    }
    if (newRate < low)
      t.rate = float(low);
    else if (newRate > high)
      t.rate = float(high);
    t.last_fraction = float(f31);
  }
  if (!done && b[app + kLawnAppFastLoad]) {
    t.loading_done = 1;
    uint32_t b2 = t.start_button;
    VCall(c, b, b2, 0x70, 0x822191AC, {b2, 0});
    b2 = t.start_button;
    VCall(c, b, b2, 0x58, 0x822191C4, {b2, 1});
  }
  const double fullWidth = float(t.full_width);
  const std::array<double, 5> thresholds{
      Fmuls(fullWidth, Float(b, r29 + 0x738)), Fmuls(fullWidth, Float(b, r29 + 0x73C)),
      Fmuls(fullWidth, Float(b, r29 + 0x740)), Fmuls(fullWidth, Float(b, r29 + 0x744)),
      Fmuls(fullWidth, Float(b, r29 + 0x3DC))};
  for (uint32_t i = 0; i < 5; ++i)
    Write(b, sp + 0x60 + i * 4, std::bit_cast<uint32_t>(float(thresholds[i])));
  const double f26 = Float(b, r29 + 0x750), f30b = Float(b, r29 + 0x74C), f29 = Float(b, r29 + 0x748);
  const double f25 = Float(b, r29 + 0x3D8), f28 = Float(b, r29 + 0x220), f24 = Float(b, r29 + 0x210);
  const double f22 = Float(b, r29 + 0x34), f23 = Float(b, r29 + 0x20), f27 = Float(b, r29 + 0x10);
  const uint32_t soundA = 0x82D0A458, soundB = 0x82D0A4F4;
  for (uint32_t i = 0; i < 5; ++i) {
    const double value = Float(b, sp + 0x60 + i * 4);
    if (!(value > f21) || value > double(float(t.progress)))
      continue;
    const double x = Fadds(value, f29);
    const double finalX = Fsubs(x, f27);
    c.f1.f64 = finalX;
    c.f2.f64 = f30b;
    c.r3.u64 = app;
    c.r6.u64 = 0;
    c.r7.u64 = i == 4 ? 1 : 0;
    Go(c, b, sub_821A8EE0, 0x82219284);
    const uint32_t reanim = c.r3.u32;
    Write(b, reanim + 0x24, std::bit_cast<uint32_t>(float(f28)));
    Write(b, reanim + 0x2C, 3);
    if (i == 1 || i == 3) {
      Write(b, reanim + 0x40, std::bit_cast<uint32_t>(float(f22)));
      Write(b, reanim + 0x50, std::bit_cast<uint32_t>(float(f20)));
    } else if (i == 2) {
      Write(b, reanim + 0x48, std::bit_cast<uint32_t>(float(finalX)));
      Write(b, reanim + 0x54, std::bit_cast<uint32_t>(float(f26)));
      Write(b, reanim + 0x40, std::bit_cast<uint32_t>(float(f25)));
      Write(b, reanim + 0x50, std::bit_cast<uint32_t>(float(f24)));
    } else if (i == 4) {
      Write(b, reanim + 0x48, std::bit_cast<uint32_t>(float(Fsubs(finalX, f23))));
      Write(b, reanim + 0x54, std::bit_cast<uint32_t>(float(f30b)));
    }
    if (i == 4) {
      VCall(c, b, app, 0xE0, 0x82219368, {app, Read(b, soundA), 1});
      VCall(c, b, app, 0xE0, 0x822192D0, {app, Read(b, soundB), 1});
    } else {
      VCall(c, b, app, 0xE0, 0x822192D0, {app, Read(b, soundA), 1});
    }
  }
  if (t.flag_112) {
    if (Read(b, Read(b, app + kLawnAppPendingDialogs)) != 0)
      return;
    const uint8_t already = t.flag_110;
    t.flag_113 = 1;
    t.flag_112 = 0;
    if (!already)
      Call(c, b, sub_822197F8, 0x82219320, {self});
    return;
  }
  if (t.flag_110) {
    const uint32_t player = Read(b, app + kLawnAppCurrentPlayer);
    if (b[player + kPlayerInfoHasName] && int32_t(Read(b, player + kPlayerInfoSlot)) != -1) {
      VCall(c, b, app, 0x14C, 0x822193D0, {app});
      if (c.r3.s32 == 0) {
        VCall(c, b, app, 0x1B8, 0x822193EC, {app});
        return;
      }
      VCall(c, b, app, 0x130, 0x82219400, {app, 0x3B});
      if (c.r3.u32 == 0)
        return;
      if (Read(b, Read(b, app + kLawnAppPendingDialogs)) != 0)
        return;
      VCall(c, b, app, 0x140, 0x82219430, {app, 0x3B});
      return;
    }
    if (int32_t(Read(b, player + kPlayerInfoSlot)) != -1)
      return;
    VCall(c, b, player, 4, 0x82219454, {player});
    const uint32_t name = c.r3.u32;
    Call(c, b, sub_824AABD0, 0x82219468, {0x820CB540, name});
    Write(b, app + kLawnAppCurrentPlayer, 0);
    t.flag_110 = 0;
    Call(c, b, sub_821AD4F8, 0x8221947C, {app});
    if (uint8_t(c.r3.u32)) {
      t.flag_111 = 1;
      return;
    }
    const uint32_t manager = Read(b, app + kLawnAppProfileMgr);
    VCall(c, b, manager, 0x1C, 0x822194AC, {manager, name});
    Write(b, app + kLawnAppCurrentPlayer, c.r3.u32);
    const uint32_t info = Read(b, app + kLawnAppCurrentPlayer);
    if (int32_t(Read(b, info + kPlayerInfoSlot)) == -1)
      Write(b, info + kPlayerInfoSlot, 0);
    const uint32_t current = Read(b, app + kLawnAppCurrentPlayer);
    VCall(c, b, current, 0xC, 0x822194E4, {current});
    b[Read(b, app + kLawnAppCurrentPlayer) + kPlayerInfoHasName] = 1;
    VCall(c, b, app, 0x1B8, 0x82219504, {app});
    return;
  }
  if (t.flag_111) {
    t.flag_111 = 0;
    t.flag_112 = 1;
  }
}
void AddedToManager(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, manager = c.r4.u32;
  Frame frame(c, b, 0x70);
  Go(c, b, sub_824922F0, 0x822195A0);
  auto& t = At<TitleScreen>(b, self);
  b[Read(b, uint32_t(t.app) + kLawnAppProfileMgr) + 0x31] = 0;
  Call(c, b, sub_82493E10, 0x822195BC, {manager, uint32_t(t.start_button)});
}
void RemovedFromManager(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32, manager = c.r4.u32;
  Frame frame(c, b, 0x70);
  Go(c, b, sub_824923C8, 0x822195F8);
  auto& t = At<TitleScreen>(b, self);
  b[Read(b, uint32_t(t.app) + kLawnAppProfileMgr) + 0x31] = 1;
  Call(c, b, sub_824930D0, 0x82219614, {manager, uint32_t(t.start_button)});
}
void Focus(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x60);
  Go(c, b, sub_82472BD8, 0x82219648);
  auto& t = At<TitleScreen>(b, self);
  Call(c, b, sub_824A5F48, 0x82219658,
       {Read(b, uint32_t(t.app) + kLawnAppWidgetManager), uint32_t(t.start_button)});
}
void PlayButtonSound(PPCContext& c, uint8_t* b) {
  const uint32_t app = Read(b, c.r3.u32 + 0x44);
  c.r3.u64 = app;
  c.r5.u64 = 1;
  c.r4.u64 = Read(b, 0x82D0A2F0);
  IndirectTail(c, b, app, 0xE0);
}
void GamepadButtonDown(PPCContext& c, uint8_t* b) {
  c.fpscr.disableFlushMode();
  const uint32_t self = c.r3.u32;
  const int32_t button = c.r4.s32;
  Frame frame(c, b, 0x60);
  auto& t = At<TitleScreen>(b, self);
  if (button < 5 || button > 6 || !t.loading_done)
    return;
  const double progress = float(t.progress), full = float(t.full_width);
  if (!(progress == full))
    return;
  uint32_t app = t.app;
  VCall(c, b, app, 0xE0, 0x822196F0, {app, Read(b, 0x82D0A2F0), 1});
  app = t.app;
  const uint32_t startButton = t.start_button;
  const uint32_t manager = Read(b, app + kLawnAppProfileMgr);
  VCall(c, b, manager, 0x1C, 0x82219710, {manager, Read(b, startButton + 0x118)});
  const uint32_t profile = c.r3.u32;
  if (!profile)
    return;
  if (int32_t(Read(b, profile + 0x58)) == 0) {
    if (int32_t(Read(b, profile + 0x34)) <= 0)
      Call(c, b, sub_822CA110, 0x822197E0, {1, 0});
    return;
  }
  app = t.app;
  VCall(c, b, app, 0x140, 0x8221973C, {app, 0x3B});
  app = t.app;
  const uint32_t player = Read(b, app + kLawnAppCurrentPlayer);
  if (!player) {
    Call(c, b, sub_822197F8, 0x82219754, {self});
    return;
  }
  if (b[player + kPlayerInfoHasName] && int32_t(Read(b, player + kPlayerInfoSlot)) != -1)
    VCall(c, b, app, 0x1B8, 0x822197B4, {app});
}
void ChooseProfile(PPCContext& c, uint8_t* b) {
  const uint32_t self = c.r3.u32;
  Frame frame(c, b, 0x70);
  auto& t = At<TitleScreen>(b, self);
  uint32_t app = t.app;
  const uint32_t manager = Read(b, app + kLawnAppProfileMgr);
  VCall(c, b, manager, 0x1C, 0x82219830, {manager, Read(b, uint32_t(t.start_button) + 0x118)});
  app = t.app;
  Write(b, app + kLawnAppCurrentPlayer, c.r3.u32);
  const uint32_t player = Read(b, uint32_t(t.app) + kLawnAppCurrentPlayer);
  VCall(c, b, player, 0x1C, 0x82219850, {player});
  if (uint8_t(c.r3.u32)) {
    t.flag_110 = 1;
    return;
  }
  Write(b, uint32_t(t.app) + kLawnAppCurrentPlayer, 0);
  t.flag_111 = 0;
  Call(c, b, sub_821AD4F8, 0x82219874, {uint32_t(t.app)});
  if (uint8_t(c.r3.u32)) {
    t.flag_110 = 0;
    t.flag_111 = 1;
  }
}
} // namespace
#define SNAP(A, P, N)                                                                                        \
  PVZ_NATIVE_BATCH_REPLACEMENT(b039, P, title_screen_##A, sub_##A, N, pvz::native::Safety::SnapshotsOnly,    \
                               noOutputs, NoRanges)
SNAP(82218260, true, Construct)
SNAP(822184C0, true, Delete)
SNAP(82218518, true, Destruct)
SNAP(822185D0, true, Draw)
SNAP(82218CE8, true, Update)
SNAP(82219580, true, AddedToManager)
SNAP(822195D8, true, RemovedFromManager)
SNAP(82219630, true, Focus)
SNAP(82219670, false, PlayButtonSound)
SNAP(82219690, true, GamepadButtonDown)
SNAP(822197F8, true, ChooseProfile)
#undef SNAP
