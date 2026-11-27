#pragma once
// T23: Portable Xenos format, detiling, vertex, blend, and Display Gamma PWL helpers.
// No Windows.h, D3D12, or Vulkan headers.

#include "seam_sink.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace pvz::render {

struct FormatSpec {
  uint32_t block_w = 0;
  uint32_t block_h = 0;
  uint32_t bpb = 0;
  uint32_t bpb_log2 = 0;
};

FormatSpec GetFormatSpec(uint32_t format);
uint32_t AlignUp(uint32_t v, uint32_t a);
uint32_t Log2Ceil(uint32_t v);
uint32_t NextPow2(uint32_t v);
int32_t GetTiledOffset2D(int32_t x, int32_t y, uint32_t pitch, uint32_t bpb_log2);
uint32_t GetPackedMipLevel(uint32_t width, uint32_t height);
bool GetPackedMipOffset(uint32_t width, uint32_t height, const FormatSpec& spec, uint32_t mip,
                        uint32_t& x_blocks, uint32_t& y_blocks);
void ExtractLevelBytes(const uint8_t* src, uint32_t level_w, uint32_t level_h,
                       uint32_t pitch_blocks, bool tiled, uint32_t offset_x_blocks,
                       uint32_t offset_y_blocks, const FormatSpec& spec,
                       std::vector<uint8_t>& out);

void ApplyEndianSwap(uint8_t* data, size_t size, uint32_t endian);
void ApplyEndianSwap(std::vector<uint8_t>& bytes, uint32_t endian);

// Decodes Xenos swizzle bits `(swizzle >> 1) & 0xFFF` into 4 channel selectors:
// 0=R, 1=G, 2=B, 3=A, 4=Zero, 5=One.
std::array<uint8_t, 4> DecodeSwizzle(uint32_t swizzle);

// Decodes packed 16-bit formats (4=A1R5G5B5, 5=R5G6B5, 15=A4R4G4B4) or non-multiple-of-4 BC
// textures into tightly packed RGBA8 unorm (after endian swap, before/with swizzle).
std::vector<uint8_t> DecodeFallbackToRgba8(std::span<const uint8_t> endian_swapped_bytes,
                                           uint32_t width, uint32_t height, uint32_t format,
                                           uint32_t swizzle);

// Exact Xbox 360 Display Gamma PWL LUT (type=2, sRGB -> Linear -> BT.709, 128 segments, /65472.0).
struct PwlSegment {
  uint16_t base = 0;
  uint16_t delta = 0;
};
std::array<PwlSegment, 128> BuildXbox360GammaPwlSegments();
std::array<uint8_t, 256> BuildXbox360DefaultGammaLut();

// Host vertex layout fed to GPU vertex shaders (40 bytes).
struct HostVertex {
  float pos[4];  // x, y, z, w (raw guest float; VS applies vs0/viewport transform)
  float col[4];  // r, g, b, a [0..1]
  float uv[2];   // u, v
};

// Converts big-endian Xenos vertices (32-byte standard or 20-byte XMV) to host-endian HostVertex
// triangles (expanding primitive 4=trilist, 5=trifan, 6=tristrip into a flat triangle list).
void ExpandVerticesToTriangleList(const uint8_t* vertices_be, uint32_t vertex_count,
                                  uint32_t primitive_type, std::vector<HostVertex>& out_vertices,
                                  uint32_t vertex_stride = 32);

// Decoded blend & depth state from gp_regs[0..1].
struct DecodedBlendState {
  uint32_t c_src = 1;
  uint32_t c_op = 0;
  uint32_t c_dst = 0;
  uint32_t a_src = 1;
  uint32_t a_op = 0;
  uint32_t a_dst = 0;
  bool blend_enable = false;
};

struct DecodedDepthState {
  bool z_enable = false;
  bool z_write = false;
  uint32_t z_func = 7;  // Xenos D3DCMP: 0=never, 1=less, 2=eq, 3=le, 4=gt, 5=ne, 6=ge, 7=always
};

DecodedBlendState DecodeBlendState(uint32_t blend0_reg);
DecodedDepthState DecodeDepthState(uint32_t depth_ctrl_reg);

// Uniform buffer layout shared by D3D12 (HLSL cbuffer) and Vulkan (GLSL UBO).
// 16-byte aligned; total size = 73 * 16 = 1168 bytes (padded to 1280 for 256-byte CBV alignment).
struct alignas(16) DrawUniforms {
  float vs_c0[4];          // VS c0 (xy offset, zw scale for vs0)
  float vp_params[4];      // vp_x, vp_y, vp_w, vp_h
  float pa_params[4];      // vport_scale (0/1), half_offset + win_off_x, half_offset + win_off_y, inject_x_shift
  float depth_params[4];   // vp_minz, vp_maxz, vs_id, ps_id
  float ps_c[68][4];       // PS c0..c67 (covers all 15 PS + 2 Bink PS in catalog)
  uint8_t pad[128];        // Pad to 1280 bytes (multiple of 256)
};
static_assert(sizeof(DrawUniforms) == 1280, "DrawUniforms must be 1280 bytes (256-byte aligned)");

void FillDrawUniforms(const DrawCmd& cmd, bool inject_error, DrawUniforms& out,
                      float scale_x = 1.0f, float scale_y = 1.0f);

// Big-endian readers.
inline uint32_t ReadBE32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
inline float ReadBEF32(const uint8_t* p) {
  uint32_t u = ReadBE32(p);
  float f = 0.0f;
  __builtin_memcpy(&f, &u, sizeof(f));
  return f;
}

// Fast 64-bit FNV-1a hash for in-process texture content caching.
uint64_t FastHash64(const void* data, size_t size, uint64_t seed = 14695981039346656037ull);

// Dirty-tracking cache reuse predicate for live texture extraction.
inline bool ShouldReuseLiveTexture(bool dirty, const std::array<uint32_t, 6>& cached_fetch,
                                   const std::array<uint32_t, 6>& current_fetch, bool has_spans) {
  return !dirty && has_spans && cached_fetch == current_fetch;
}

// Logical guest resolution for main Xbox 360 swap surfaces (16:9).
inline constexpr uint32_t kLogicalScreenWidth = 1280;
inline constexpr uint32_t kLogicalScreenHeight = 720;

// Target output dimensions and inscribed 16:9 viewport (with letterbox/pillarbox offsets).
struct TargetViewport {
  uint32_t output_w = kLogicalScreenWidth;
  uint32_t output_h = kLogicalScreenHeight;
  uint32_t vp_x = 0;
  uint32_t vp_y = 0;
  uint32_t vp_w = kLogicalScreenWidth;
  uint32_t vp_h = kLogicalScreenHeight;

  bool IsNative720p() const noexcept {
    return output_w == kLogicalScreenWidth && output_h == kLogicalScreenHeight &&
           vp_x == 0 && vp_y == 0 && vp_w == kLogicalScreenWidth && vp_h == kLogicalScreenHeight;
  }

  bool operator==(const TargetViewport&) const noexcept = default;
};

struct PhysicalViewport {
  float x = 0.0f;
  float y = 0.0f;
  float w = static_cast<float>(kLogicalScreenWidth);
  float h = static_cast<float>(kLogicalScreenHeight);
  int32_t scissor_left = 0;
  int32_t scissor_top = 0;
  int32_t scissor_right = static_cast<int32_t>(kLogicalScreenWidth);
  int32_t scissor_bottom = static_cast<int32_t>(kLogicalScreenHeight);
};

// Identifies main screen color/depth/resolve targets (offscreen asset caches stay at logical size).
inline bool IsMainScreenRt(const RtDesc& desc) noexcept {
  return desc.width == kLogicalScreenWidth &&
         (desc.height == kLogicalScreenHeight || desc.height == 736u);
}

// Computes a centered 16:9 viewport inscribed inside output_w x output_h.
TargetViewport ComputeInscribed16x9Viewport(uint32_t output_w, uint32_t output_h) noexcept;

// Computes a 16:9 target viewport from a fractional or integer render scale factor.
TargetViewport ComputeScaled16x9Viewport(double scale) noexcept;

// Maps a logical 1280x720 viewport/scissor into physical pixels of a scaled main RT.
PhysicalViewport ScaleLogicalViewport(const TargetViewport& target, uint32_t logical_x,
                                      uint32_t logical_y, uint32_t logical_w,
                                      uint32_t logical_h, uint32_t target_rt_w,
                                      uint32_t target_rt_h) noexcept;

// Maps a logical [left, top, right, bottom] rect from 1280x720 into target_rt_w x target_rt_h.
void ScaleLogicalRect(int32_t lx0, int32_t ly0, int32_t lx1, int32_t ly1,
                      uint32_t target_rt_w, uint32_t target_rt_h,
                      int32_t& out_x0, int32_t& out_y0, int32_t& out_x1, int32_t& out_y1) noexcept;

// Parses "<W>x<H>" (or "<W>X<H>") resolution specifications; returns false if invalid.
bool ParseResolutionString(std::string_view text, uint32_t& out_w, uint32_t& out_h) noexcept;

// Parses fractional or integer render scale strings (e.g. "1", "1.5", "2"); returns false if invalid.
bool ParseRenderScaleValue(std::string_view text, double& out_scale) noexcept;

}  // namespace pvz::render
