// T23: Portable unit tests for native render common layer (detiling, endian, swizzle,
// BC fallback, vertex triangulation, blend/depth/uniform decoding, PWL gamma, ISeamSink).

#include "render/seam_sink.h"
#include "render/vulkan_backend.h"
#include "render/vulkan_shaders.h"
#include "render/xenos_common.h"
#include "render/native_renderer.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool cond, const char* msg) {
  if (!cond) {
    std::cerr << "FAIL: " << msg << "\n";
    ++g_failures;
  }
}

void PushBE32(std::vector<uint8_t>& dst, uint32_t v) {
  dst.push_back(static_cast<uint8_t>(v >> 24));
  dst.push_back(static_cast<uint8_t>(v >> 16));
  dst.push_back(static_cast<uint8_t>(v >> 8));
  dst.push_back(static_cast<uint8_t>(v));
}

void PushBEF32(std::vector<uint8_t>& dst, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, sizeof(u));
  PushBE32(dst, u);
}

class MockSeamSink final : public pvz::render::ISeamSink {
 public:
  void OnRtCreate(const pvz::render::RtDesc& desc) override { ++rt_creates; last_rt = desc.id; }
  void OnRtDestroy(uint64_t rt_id) override { ++rt_destroys; (void)rt_id; }
  void OnClear(const pvz::render::ClearCmd& cmd) override { ++clears; (void)cmd; }
  void OnDraw(const pvz::render::DrawCmd& cmd) override { ++draws; (void)cmd; }
  void OnResolve(const pvz::render::ResolveCmd& cmd) override { ++resolves; (void)cmd; }
  void OnPresent(const pvz::render::PresentCmd& cmd) override { ++presents; (void)cmd; }
  bool ReadbackOutputRgb(uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgb) override {
    w = 2; h = 2; rgb.assign(12, 42);
    return true;
  }
  void Shutdown() override { shutdown_called = true; }

  int rt_creates = 0, rt_destroys = 0, clears = 0, draws = 0, resolves = 0, presents = 0;
  uint64_t last_rt = 0;
  bool shutdown_called = false;
};

}  // namespace

int main() {
  using namespace pvz::render;

  static_assert(CanBypassXenos(true, false, true, true));
  static_assert(!CanBypassXenos(true, false, false, true));
  static_assert(!CanBypassXenos(true, false, true, false));
  static_assert(!CanBypassXenos(false, false, true, true));
  static_assert(!CanBypassXenos(true, true, true, true));
  // Bypassed D3D command segment: continue inside it, reuse it past the limit.
  static_assert(BypassedCommandWrite(0xBF7A2820, 0xBF7BFF60, 0xBF7A0000) == 0xBF7A2820);
  static_assert(BypassedCommandWrite(0xBF7BFF60, 0xBF7BFF60, 0xBF7A0000) == 0xBF7BFF60);
  static_assert(BypassedCommandWrite(0xBF7BFF64, 0xBF7BFF60, 0xBF7A0000) == 0xBF79FFFC);
  static_assert(BypassedCommandWrite(0xBF7BFF64, 0xBF7BFF60, 0) == 0xBF7BFF64);
  static_assert(BypassedCommandWrite(0xBF7BFF64, 0xBF7BFF60, 0xBF800000) == 0xBF7BFF64);
  {
    // Ten minutes of appends at the measured rate stay within the segment slack.
    uint32_t write = 0xBF79FFFC, highest = write;
    for (int frame = 0; frame < 60'000; ++frame) {
      write = BypassedCommandWrite(write, 0xBF7BFF60, 0xBF7A0000) + 160;
      if (write > highest) highest = write;
    }
    Check(highest <= 0xBF7C0000, "bypassed command segment stays bounded");
  }

  // 1. Shader catalog mapping (all 18 shaders).
  const char* kNames[18] = {
      "vs0", "vs1", "bink_vs",
      "ps0", "ps1", "ps2", "ps3", "ps4", "ps5", "ps6",
      "ps7", "ps8", "ps9", "ps10", "ps11", "ps12",
      "bink_ps0", "bink_ps1",
  };
  for (const char* name : kNames) {
    const ShaderId id = ShaderIdFromName(name);
    Check(id != ShaderId::kUnknown, "ShaderIdFromName must recognize all 18 shaders");
    Check(std::string_view(ShaderName(id)) == name, "ShaderName round-trip must match");
  }
  Check(ShaderIdFromName("nonexistent") == ShaderId::kUnknown, "Unknown shader returns kUnknown");

  // 2. Endian swap modes 1, 2, 3.
  {
    std::vector<uint8_t> b{0x11, 0x22, 0x33, 0x44};
    ApplyEndianSwap(b, 1);
    Check(b == std::vector<uint8_t>({0x22, 0x11, 0x44, 0x33}), "Endian 1 (16-bit swap)");
    b = {0x11, 0x22, 0x33, 0x44};
    ApplyEndianSwap(b, 2);
    Check(b == std::vector<uint8_t>({0x44, 0x33, 0x22, 0x11}), "Endian 2 (32-bit swap)");
    b = {0x11, 0x22, 0x33, 0x44};
    ApplyEndianSwap(b, 3);
    Check(b == std::vector<uint8_t>({0x33, 0x44, 0x11, 0x22}), "Endian 3 (16-in-32 swap)");
  }

  // 3. Swizzle decode (3092 == 0xC14 -> (0xC14 >> 1) = 0x60A = R:2, G:1, B:0, A:3 -> BGRA).
  {
    const auto sw = DecodeSwizzle(3092);
    Check(sw[0] == 2 && sw[1] == 1 && sw[2] == 0 && sw[3] == 3, "DecodeSwizzle(3092) == BGRA");
  }

  // 4. Tiled offset + ExtractLevelBytes roundtrip on 32x32 RGBA8.
  {
    const FormatSpec spec = GetFormatSpec(6);
    Check(spec.bpb == 4 && spec.block_w == 1 && spec.block_h == 1, "Format 6 spec");
    std::vector<uint8_t> tiled(32 * 32 * 4, 0);
    for (int y = 0; y < 32; ++y) {
      for (int x = 0; x < 32; ++x) {
        const int32_t off = GetTiledOffset2D(x, y, 32, spec.bpb_log2);
        tiled[off + 0] = static_cast<uint8_t>(x);
        tiled[off + 1] = static_cast<uint8_t>(y);
        tiled[off + 2] = 0xAA;
        tiled[off + 3] = 0xFF;
      }
    }
    std::vector<uint8_t> linear;
    ExtractLevelBytes(tiled.data(), 32, 32, 32, true, 0, 0, spec, linear);
    Check(linear.size() == 32 * 32 * 4, "Extracted linear size");
    Check(linear[(5 * 32 + 13) * 4 + 0] == 13 && linear[(5 * 32 + 13) * 4 + 1] == 5,
          "Detiled pixel (13,5) matches");
  }

  // 5. Vertex expansion (prim 4=list, 5=fan, 6=strip).
  {
    std::vector<uint8_t> vb;
    for (int i = 0; i < 4; ++i) {
      PushBEF32(vb, float(i)); PushBEF32(vb, float(i * 2)); PushBEF32(vb, 0.0f); PushBEF32(vb, 1.0f);
      PushBE32(vb, 0xFF102030u);  // A=255, R=16, G=32, B=48
      PushBEF32(vb, 0.25f); PushBEF32(vb, 0.75f);
      PushBE32(vb, 0u);
    }
    std::vector<HostVertex> out;
    ExpandVerticesToTriangleList(vb.data(), 4, 6, out);
    Check(out.size() == 6, "Strip of 4 expands to 6 vertices (2 triangles)");
    Check(std::fabs(out[0].col[0] - 16.0f / 255.0f) < 1e-5f &&
              std::fabs(out[0].col[1] - 32.0f / 255.0f) < 1e-5f &&
              std::fabs(out[0].col[2] - 48.0f / 255.0f) < 1e-5f &&
              std::fabs(out[0].col[3] - 1.0f) < 1e-5f,
          "D3DCOLOR BE ARGB -> host RGBA");
    ExpandVerticesToTriangleList(vb.data(), 4, 5, out);
    Check(out.size() == 6 && out[3].pos[0] == 0.0f && out[4].pos[0] == 2.0f && out[5].pos[0] == 3.0f,
          "Fan of 4 expands to (0,1,2),(0,2,3)");
  }

  // 6. Blend & depth decoding + Display Gamma PWL monotonicity.
  {
    const auto b_alpha = DecodeBlendState(0x01010706u);
    Check(b_alpha.blend_enable && b_alpha.c_src == 6 && b_alpha.c_dst == 7 &&
              b_alpha.a_src == 1 && b_alpha.a_dst == 1,
          "Standard alpha blend 0x01010706");
    const auto b_rep = DecodeBlendState(0x00010001u);
    Check(!b_rep.blend_enable, "Replace blend disables blending");

    const auto lut = BuildXbox360DefaultGammaLut();
    Check(lut[0] == 0 && lut[255] == 255, "PWL LUT endpoints 0 and 255");
    for (int i = 1; i < 256; ++i) {
      Check(lut[i] >= lut[i - 1], "PWL LUT must be monotonically non-decreasing");
    }
  }

  // 7. DrawUniforms error injection flag.
  {
    DrawCmd cmd{};
    cmd.vs = ShaderId::kVs0;
    cmd.ps = ShaderId::kPs0;
    cmd.vp_w = 1280;
    cmd.vp_h = 720;
    DrawUniforms u0{}, u1{};
    FillDrawUniforms(cmd, false, u0);
    FillDrawUniforms(cmd, true, u1);
    Check(u0.pa_params[3] == 0.0f && u1.pa_params[3] == 1.0f, "Inject error sets +1px shift");
  }

  // 8. Mock ISeamSink interface contract.
  {
    MockSeamSink sink;
    sink.OnRtCreate(RtDesc{.id = 1, .width = 1280, .height = 720});
    sink.OnClear(ClearCmd{.target_id = 1, .flags = 1});
    sink.OnDraw(DrawCmd{.vs = ShaderId::kVs0, .ps = ShaderId::kPs0, .target_id = 1});
    sink.OnResolve(ResolveCmd{.source_id = 1, .dest_id = 2});
    sink.OnPresent(PresentCmd{.source_id = 2, .step = 100});
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgb;
    Check(sink.ReadbackOutputRgb(w, h, rgb) && w == 2 && h == 2 && rgb.size() == 12,
          "MockSeamSink readback");
    sink.OnRtDestroy(1);
    sink.Shutdown();
    Check(sink.rt_creates == 1 && sink.rt_destroys == 1 && sink.clears == 1 &&
              sink.draws == 1 && sink.resolves == 1 && sink.presents == 1 && sink.shutdown_called,
          "MockSeamSink call counts");
  }

  // 9. 20-byte WMV/XMV vertex layout (FLOAT3 pos @ 0, FLOAT2 uv @ 12; vertex_stride=20).
  {
    std::vector<uint8_t> vb20;
    const float coords[4][5] = {
        {-1.0f, 1.0f, 0.0f, 0.0f, 0.0f},
        {1.0f, 1.0f, 0.0f, 1.0f, 0.0f},
        {1.0f, -1.0f, 0.5f, 1.0f, 1.0f},
        {-1.0f, -1.0f, 0.5f, 0.0f, 1.0f},
    };
    for (const auto& v : coords) {
      for (float f : v) PushBEF32(vb20, f);
    }
    std::vector<HostVertex> out;
    ExpandVerticesToTriangleList(vb20.data(), 4, 5, out, 20);  // Triangle fan -> 6 verts
    Check(out.size() == 6, "20B XMV fan of 4 expands to 6 vertices");
    Check(out[0].pos[0] == -1.0f && out[0].pos[1] == 1.0f && out[0].pos[2] == 0.0f && out[0].pos[3] == 1.0f,
          "20B XMV vertex 0 position + w=1");
    Check(out[0].col[0] == 1.0f && out[0].col[1] == 1.0f && out[0].col[2] == 1.0f && out[0].col[3] == 1.0f,
          "20B XMV vertex 0 defaults to opaque white color");
    Check(out[4].uv[0] == 1.0f && out[4].uv[1] == 1.0f && out[5].uv[0] == 0.0f && out[5].uv[1] == 1.0f,
          "20B XMV UV mapping on second triangle");
    Check(DrawCmd{}.vertex_stride == 32, "DrawCmd default vertex_stride == 32");
  }

  // 10. Dirty-tracking texture cache reuse predicate.
  {
    const std::array<uint32_t, 6> f0{0x10u, 0x20u, 0x30u, 0x40u, 0x50u, 0x60u};
    const std::array<uint32_t, 6> f1{0x10u, 0x21u, 0x30u, 0x40u, 0x50u, 0x60u};
    Check(!ShouldReuseLiveTexture(true, f0, f0, true), "Dirty entry forces re-extract");
    Check(ShouldReuseLiveTexture(false, f0, f0, true), "Clean entry with matching fetch reuses cache");
    Check(!ShouldReuseLiveTexture(false, f0, f1, true), "Header change invalidates clean entry");
    Check(!ShouldReuseLiveTexture(false, f0, f0, false), "Empty spans invalidates clean entry");
  }

  // 11. T27 TargetViewport, fractional scale, letterbox/pillarbox, and main-RT classification.
  {
    const auto tv720 = ComputeInscribed16x9Viewport(1280, 720);
    Check(tv720.IsNative720p() && tv720.vp_x == 0 && tv720.vp_y == 0 && tv720.vp_w == 1280 &&
              tv720.vp_h == 720,
          "1280x720 stays native 720p");

    const auto tv1080 = ComputeScaled16x9Viewport(1.5);
    Check(!tv1080.IsNative720p() && tv1080.output_w == 1920 && tv1080.output_h == 1080 &&
              tv1080.vp_x == 0 && tv1080.vp_y == 0 && tv1080.vp_w == 1920 && tv1080.vp_h == 1080,
          "1.5x scale gives 1920x1080 full 16:9 viewport");

    const auto tv1440 = ComputeScaled16x9Viewport(2.0);
    Check(tv1440.output_w == 2560 && tv1440.output_h == 1440 && tv1440.vp_w == 2560 &&
              tv1440.vp_h == 1440,
          "2x scale gives 2560x1440");

    const auto tv1600 = ComputeInscribed16x9Viewport(1600, 900);
    Check(tv1600.output_w == 1600 && tv1600.output_h == 900 && tv1600.vp_x == 0 &&
              tv1600.vp_y == 0 && tv1600.vp_w == 1600 && tv1600.vp_h == 900,
          "1600x900 16:9 window has zero letterbox");

    const auto tv54 = ComputeInscribed16x9Viewport(1280, 1024);
    Check(tv54.output_w == 1280 && tv54.output_h == 1024 && tv54.vp_x == 0 &&
              tv54.vp_y == 152 && tv54.vp_w == 1280 && tv54.vp_h == 720,
          "1280x1024 letterboxes 16:9 centered at y=152");

    const auto tv_ultra = ComputeInscribed16x9Viewport(2560, 1080);
    Check(tv_ultra.output_w == 2560 && tv_ultra.output_h == 1080 && tv_ultra.vp_x == 320 &&
              tv_ultra.vp_y == 0 && tv_ultra.vp_w == 1920 && tv_ultra.vp_h == 1080,
          "2560x1080 pillarboxes 16:9 centered at x=320");

    const auto pv1080 = ScaleLogicalViewport(tv1080, 100, 50, 400, 300, tv1080.vp_w, tv1080.vp_h);
    Check(pv1080.x == 150.0f && pv1080.y == 75.0f && pv1080.w == 600.0f && pv1080.h == 450.0f &&
              pv1080.scissor_left == 150 && pv1080.scissor_top == 75 &&
              pv1080.scissor_right == 750 && pv1080.scissor_bottom == 525,
          "ScaleLogicalViewport maps 1280x720 rect to 1920x1080");

    Check(IsMainScreenRt(RtDesc{.role = RtRole::kColorSurface, .width = 1280, .height = 736}),
          "1280x736 ColorSurface classified as main RT");
    Check(IsMainScreenRt(RtDesc{.role = RtRole::kResolveTexture, .width = 1280, .height = 720}),
          "1280x720 ResolveTexture classified as main RT");
    Check(!IsMainScreenRt(RtDesc{.role = RtRole::kResolveTexture, .width = 120, .height = 120}),
          "120x120 ResolveTexture stays offscreen logical size");

    uint32_t pw = 0, ph = 0;
    double ps = 0.0;
    Check(ParseResolutionString("1920x1080", pw, ph) && pw == 1920 && ph == 1080,
          "ParseResolutionString 1920x1080");
    Check(ParseResolutionString("1280X1024", pw, ph) && pw == 1280 && ph == 1024,
          "ParseResolutionString 1280X1024");
    Check(!ParseResolutionString("auto", pw, ph) && !ParseResolutionString("1280", pw, ph),
          "ParseResolutionString rejects non-WxH");
    Check(ParseRenderScaleValue("1.5", ps) && std::abs(ps - 1.5) < 1e-9,
          "ParseRenderScaleValue accepts fractional 1.5");
    Check(ParseRenderScaleValue(" 2.5e-1\t", ps) && ps == 0.25, "Scale exponent and whitespace");
    for (const char* invalid : {"+1", "1,5", "1.5x", "nan", "inf", "1e", "0x1p0", "8.01"}) {
      Check(!ParseRenderScaleValue(invalid, ps) && ps == 0.25, "Invalid scale preserves output");
    }
    Check(!ParseRenderScaleValue("0.1", ps) && !ParseRenderScaleValue("auto", ps),
          "ParseRenderScaleValue rejects out-of-range/non-numeric");
  }

  // 12. T27 Zombiquarium AddressU=CLAMP preservation invariant (device+0x480 bits 10..12).
  {
    const uint32_t clamp_word = (2u << 10) | (2u << 13);
    const uint32_t leaked_word = clamp_word & ~0x1C00u;
    SamplerState leaked{};
    leaked.dwords[0] = leaked_word;
    Check(leaked.clamp_x() == 0u && leaked.clamp_y() == 2u,
          "Reproduces Xbox Zombiquarium AddressU=WRAP (0) leak");
    SamplerState preserved{};
    preserved.dwords[0] = clamp_word;
    Check(preserved.clamp_x() == 2u && preserved.clamp_y() == 2u,
          "Zombiquarium fix preserves AddressU=CLAMP (2)");
  }

  // 13. T33: embedded SPIR-V catalog (18 shaders + present VS/PS) is structurally valid.
  {
    using namespace pvz::render::vulkan;
    Check(kSpirvModuleCount == 20, "SPIR-V catalog has 20 modules");
    for (size_t i = 0; i < kSpirvModuleCount; ++i) {
      const SpirvModule& m = kSpirvModules[i];
      Check(m.words && m.word_count >= 40, "SPIR-V module is not empty");
      if (!m.words || m.word_count < 5) continue;
      Check(m.words[0] == 0x07230203u, "SPIR-V magic");
      Check(m.words[1] == 0x00010000u, "SPIR-V version 1.0");
      Check(m.words[3] > 1 && m.words[3] < 4096, "SPIR-V id bound sane");
      Check(m.words[4] == 0, "SPIR-V schema 0");
      size_t pos = 5;
      bool walk_ok = true, has_entry = false, has_fn_end = false;
      uint32_t model = 99;
      while (pos < m.word_count) {
        const uint32_t wc = m.words[pos] >> 16, op = m.words[pos] & 0xFFFFu;
        if (wc == 0 || pos + wc > m.word_count) { walk_ok = false; break; }
        if (op == 15) { has_entry = true; model = m.words[pos + 1]; }
        if (op == 56) has_fn_end = true;
        pos += wc;
      }
      Check(walk_ok && pos == m.word_count, "SPIR-V instruction stream walks to the end");
      Check(has_entry && has_fn_end, "SPIR-V has OpEntryPoint and OpFunctionEnd");
      Check(m.words[5] == 0x00020011u && m.words[6] == 1u, "SPIR-V starts with OpCapability Shader");
      Check(model == (m.vertex ? 0u : 4u), "SPIR-V execution model matches stage");
      Check(m.sha256 && std::strlen(m.sha256) == 64, "SPIR-V sha256 recorded");
      Check(m.entry && std::strlen(m.entry) > 0, "SPIR-V entry name");
    }
    for (size_t i = 1; i <= 18; ++i) {
      const auto* m = FindSpirvModule(static_cast<ShaderId>(i));
      Check(m && std::string_view(m->name) == ShaderName(static_cast<ShaderId>(i)),
            "FindSpirvModule follows ShaderId order");
      if (m) Check(m->vertex == (i <= 3), "3 vertex + 15 pixel shaders");
    }
    Check(FindSpirvModule(ShaderId::kUnknown) == nullptr, "unknown ShaderId has no module");
    Check(kSpirvModules[kSpirvPresentVsIndex].vertex && !kSpirvModules[kSpirvPresentPsIndex].vertex,
          "present VS/PS present");
  }

  // 14. T33: Vulkan pipeline / sampler cache keys.
  {
    const uint32_t blend_over = 0x01010706u;  // As+Ad alpha, src_alpha / 1-src_alpha
    const auto a = MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, blend_over, 0, false);
    const auto b = MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, blend_over | 0xE0000000u,
                                         0x7Fu, false);
    Check(a == b, "unused blend/depth register bits do not split pipelines");
    Check(!(a == MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs1, blend_over, 0, false)),
          "ps participates in the key");
    Check(!(a == MakeVulkanPipelineKey(ShaderId::kVs1, ShaderId::kPs0, blend_over, 0, false)),
          "vs participates in the key");
    Check(!(a == MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, 0x01010106u, 0, false)),
          "additive vs alpha blend differ");
    const auto d1 = MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, blend_over, 0x16u, true);
    const auto d2 = MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, blend_over, 0x12u, true);
    Check(!(d1 == d2) && !(d1 == a), "depth state / has_depth participate in the key");
    Check(MakeVulkanPipelineKey(ShaderId::kVs0, ShaderId::kPs0, blend_over, 0x16u, false) == a,
          "depth state ignored without depth attachment");
    VulkanPipelineKeyHash h;
    Check(h(a) == h(b) && h(a) != h(d1), "pipeline key hash consistent");

    SamplerState wrap{}, clamp{};
    clamp.dwords[0] = (2u << 10) | (2u << 13);
    const auto sw = MakeVulkanSamplerKey(wrap, 0, 0);
    const auto sc = MakeVulkanSamplerKey(clamp, 0, 0);
    Check(!(sw == sc) && sw.clamp_x == 0 && sc.clamp_x == 2 && sc.clamp_y == 2,
          "sampler key separates WRAP and CLAMP");
    SamplerState mipped{};
    mipped.dwords[3] = 1u << 23;  // linear mip filter
    Check(MakeVulkanSamplerKey(mipped, 0, 0).mip_filter == 2u &&
              MakeVulkanSamplerKey(mipped, 0, 4).mip_filter == 1u,
          "mip filtering only counts with a real mip chain");
  }

  // 15. Upscaled >1x viewport outer-border inset (720p pixel-center domain [0.5, 1279.5] x [0.5, 719.5]).
  {
    DrawCmd full{};
    full.vp_x = 0;
    full.vp_y = 0;
    full.vp_w = 1280;
    full.vp_h = 720;
    full.gp_regs[8] = 0u;  // PIX_CENTER = D3D (0.5 offset)

    DrawUniforms u1x{};
    FillDrawUniforms(full, false, u1x, 1.0f, 1.0f);
    Check(u1x.vp_params[0] == 0.0f && u1x.vp_params[1] == 0.0f &&
              u1x.vp_params[2] == 1280.0f && u1x.vp_params[3] == 720.0f &&
              u1x.pa_params[1] == 0.5f && u1x.pa_params[2] == 0.5f,
          "1x FillDrawUniforms keeps exact 1280x720 viewport and 0.5 D3D9 offset");

    DrawUniforms u2x{};
    FillDrawUniforms(full, false, u2x, 2.0f, 2.0f);
    Check(u2x.vp_params[0] == 0.5f && u2x.vp_params[1] == 0.5f &&
              u2x.vp_params[2] == 1279.0f && u2x.vp_params[3] == 719.0f &&
              u2x.pa_params[1] == 0.5f && u2x.pa_params[2] == 0.5f,
          "2x FillDrawUniforms insets outer screen borders to [0.5, 1279.5] x [0.5, 719.5]");

    DrawCmd left_half = full;
    left_half.vp_x = 0;
    left_half.vp_w = 640;
    DrawUniforms ul{};
    FillDrawUniforms(left_half, false, ul, 2.0f, 2.0f);
    Check(ul.vp_params[0] == 0.5f && ul.vp_params[2] == 639.5f &&
              ul.vp_params[1] == 0.5f && ul.vp_params[3] == 719.0f,
          "2x split-screen left half insets only outer borders, leaving center seam untouched");

    DrawCmd right_half = full;
    right_half.vp_x = 640;
    right_half.vp_w = 640;
    DrawUniforms ur{};
    FillDrawUniforms(right_half, false, ur, 2.0f, 2.0f);
    Check(ur.vp_params[0] == 640.0f && ur.vp_params[2] == 639.5f &&
              ur.vp_params[1] == 0.5f && ur.vp_params[3] == 719.0f,
          "2x split-screen right half insets only outer borders, leaving center seam untouched");
  }
  if (g_failures > 0) {
    std::cerr << "native_render_test FAILED with " << g_failures << " errors\n";
    return 1;
  }
  std::cout << "native_render_test passed\n";
  return 0;
}
