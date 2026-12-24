#include "xenos_common.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#ifdef __APPLE__
#include <sstream>
#endif

namespace pvz::render {

FormatSpec GetFormatSpec(uint32_t format) {
  switch (format) {
    case 2: case 8: case 9:
      return {1, 1, 1, 0};
    case 3: case 4: case 5: case 10: case 15: case 24:
      return {1, 1, 2, 1};
    case 6: case 7: case 14: case 16: case 17: case 25: case 36: case 50:
      return {1, 1, 4, 2};
    case 18: case 51: case 58: case 59: case 60: case 61:
      return {4, 4, 8, 3};
    case 19: case 20: case 49: case 52: case 53:
      return {4, 4, 16, 4};
    case 26: case 32:
      return {1, 1, 8, 3};
    case 38:
      return {1, 1, 16, 4};
    default:
      return {};
  }
}

uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }
uint32_t Log2Ceil(uint32_t v) { return v <= 1 ? 0 : std::bit_width(v - 1); }
uint32_t NextPow2(uint32_t v) { return v <= 1 ? 1 : (uint32_t(1) << Log2Ceil(v)); }

int32_t GetTiledOffset2D(int32_t x, int32_t y, uint32_t pitch, uint32_t bpb_log2) {
  pitch = AlignUp(pitch, 32);
  int32_t macro = ((x >> 5) + (y >> 5) * int32_t(pitch >> 5)) << (bpb_log2 + 7);
  int32_t micro = ((x & 7) + ((y & 0xe) << 2)) << bpb_log2;
  int32_t offset = macro + ((micro & ~0xf) << 1) + (micro & 0xf) + ((y & 1) << 4);
  return ((offset & ~0x1ff) << 3) + ((y & 16) << 7) + ((offset & 0x1c0) << 2) +
         (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3f);
}

uint32_t GetPackedMipLevel(uint32_t width, uint32_t height) {
  uint32_t log2_size = std::min(Log2Ceil(width), Log2Ceil(height));
  return log2_size > 4 ? (log2_size - 4) : 0;
}

bool GetPackedMipOffset(uint32_t width, uint32_t height, const FormatSpec& spec, uint32_t mip,
                        uint32_t& x_blocks, uint32_t& y_blocks) {
  uint32_t log2_w = Log2Ceil(width), log2_h = Log2Ceil(height);
  uint32_t log2_size = std::min(log2_w, log2_h);
  if (log2_size > 4 + mip) {
    x_blocks = 0;
    y_blocks = 0;
    return false;
  }
  uint32_t packed_base = log2_size > 4 ? (log2_size - 4) : 0;
  uint32_t packed_mip = mip - packed_base;
  if (packed_mip < 3) {
    if (log2_w > log2_h) {
      x_blocks = 0;
      y_blocks = 16 >> packed_mip;
    } else {
      x_blocks = 16 >> packed_mip;
      y_blocks = 0;
    }
  } else {
    if (log2_w > log2_h) {
      x_blocks = (1u << (log2_w - packed_base)) >> (packed_mip - 2);
      y_blocks = 0;
    } else {
      x_blocks = 0;
      y_blocks = (1u << (log2_h - packed_base)) >> (packed_mip - 2);
    }
  }
  x_blocks /= spec.block_w;
  y_blocks /= spec.block_h;
  return true;
}

void ExtractLevelBytes(const uint8_t* src, uint32_t level_w, uint32_t level_h,
                       uint32_t pitch_blocks, bool tiled, uint32_t offset_x_blocks,
                       uint32_t offset_y_blocks, const FormatSpec& spec,
                       std::vector<uint8_t>& out) {
  const uint32_t bx_count = (level_w + spec.block_w - 1) / spec.block_w;
  const uint32_t by_count = (level_h + spec.block_h - 1) / spec.block_h;
  const size_t row_bytes = size_t(bx_count) * spec.bpb;
  const size_t prev_size = out.size();
  out.resize(prev_size + row_bytes * by_count);
  uint8_t* dst = out.data() + prev_size;
  if (!tiled) {
    const size_t src_stride = size_t(pitch_blocks) * spec.bpb;
    const size_t x_byte_off = size_t(offset_x_blocks) * spec.bpb;
    for (uint32_t y = 0; y < by_count; ++y) {
      std::copy_n(src + size_t(offset_y_blocks + y) * src_stride + x_byte_off, row_bytes,
                  dst + size_t(y) * row_bytes);
    }
  } else {
    for (uint32_t y = 0; y < by_count; ++y) {
      for (uint32_t x = 0; x < bx_count; ++x) {
        const int32_t off = GetTiledOffset2D(int32_t(offset_x_blocks + x),
                                             int32_t(offset_y_blocks + y),
                                             pitch_blocks, spec.bpb_log2);
        std::copy_n(src + off, spec.bpb, dst + (size_t(y) * bx_count + x) * spec.bpb);
      }
    }
  }
}

void ApplyEndianSwap(uint8_t* data, size_t size, uint32_t endian) {
  if (endian == 1) {
    for (size_t i = 0; i + 1 < size; i += 2) std::swap(data[i], data[i + 1]);
  } else if (endian == 2) {
    for (size_t i = 0; i + 3 < size; i += 4) {
      std::swap(data[i + 0], data[i + 3]);
      std::swap(data[i + 1], data[i + 2]);
    }
  } else if (endian == 3) {
    for (size_t i = 0; i + 3 < size; i += 4) {
      std::swap(data[i + 0], data[i + 2]);
      std::swap(data[i + 1], data[i + 3]);
    }
  }
}

void ApplyEndianSwap(std::vector<uint8_t>& bytes, uint32_t endian) {
  ApplyEndianSwap(bytes.data(), bytes.size(), endian);
}

std::array<uint8_t, 4> DecodeSwizzle(uint32_t swizzle) {
  const uint32_t sw = (swizzle >> 1) & 0xFFFu;
  return {
      static_cast<uint8_t>((sw >> 0) & 7u),
      static_cast<uint8_t>((sw >> 3) & 7u),
      static_cast<uint8_t>((sw >> 6) & 7u),
      static_cast<uint8_t>((sw >> 9) & 7u),
  };
}

namespace {
inline uint16_t ReadLE16(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint32_t ReadLE32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
void DecodeRGB565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
  uint8_t r5 = static_cast<uint8_t>((c >> 11) & 0x1F);
  uint8_t g6 = static_cast<uint8_t>((c >> 5) & 0x3F);
  uint8_t b5 = static_cast<uint8_t>(c & 0x1F);
  r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
  g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
  b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}
void ApplySwizzleU8(const uint8_t raw[4], const std::array<uint8_t, 4>& sw, uint8_t out[4]) {
  for (int i = 0; i < 4; ++i) {
    if (sw[i] < 4) out[i] = raw[sw[i]];
    else if (sw[i] == 4) out[i] = 0;
    else out[i] = 255;
  }
}
}  // namespace

std::vector<uint8_t> DecodeFallbackToRgba8(std::span<const uint8_t> bytes,
                                           uint32_t width, uint32_t height, uint32_t format,
                                           uint32_t swizzle) {
  std::vector<uint8_t> out(size_t(width) * height * 4, 0);
  const auto sw = DecodeSwizzle(swizzle);
  if (format == 4 || format == 5 || format == 15) {
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        const size_t off = (size_t(y) * width + x) * 2;
        if (off + 2 > bytes.size()) continue;
        const uint16_t v = ReadLE16(bytes.data() + off);
        uint8_t raw[4]{};
        if (format == 4) {
          raw[0] = static_cast<uint8_t>((v & 0x1F) * 255 / 31);
          raw[1] = static_cast<uint8_t>(((v >> 5) & 0x1F) * 255 / 31);
          raw[2] = static_cast<uint8_t>(((v >> 10) & 0x1F) * 255 / 31);
          raw[3] = ((v >> 15) & 1) ? 255 : 0;
        } else if (format == 5) {
          raw[0] = static_cast<uint8_t>((v & 0x1F) * 255 / 31);
          raw[1] = static_cast<uint8_t>(((v >> 5) & 0x3F) * 255 / 63);
          raw[2] = static_cast<uint8_t>(((v >> 11) & 0x1F) * 255 / 31);
          raw[3] = 255;
        } else {
          raw[0] = static_cast<uint8_t>((v & 0xF) * 17);
          raw[1] = static_cast<uint8_t>(((v >> 4) & 0xF) * 17);
          raw[2] = static_cast<uint8_t>(((v >> 8) & 0xF) * 17);
          raw[3] = static_cast<uint8_t>(((v >> 12) & 0xF) * 17);
        }
        ApplySwizzleU8(raw, sw, out.data() + (size_t(y) * width + x) * 4);
      }
    }
    return out;
  }

  if (format == 18 || format == 19 || format == 20) {
    const uint32_t bx_count = (width + 3) / 4;
    const uint32_t by_count = (height + 3) / 4;
    const size_t bpb = (format == 18) ? 8 : 16;
    for (uint32_t by = 0; by < by_count; ++by) {
      for (uint32_t bx = 0; bx < bx_count; ++bx) {
        const size_t blk_off = (size_t(by) * bx_count + bx) * bpb;
        if (blk_off + bpb > bytes.size()) continue;
        const uint8_t* blk = bytes.data() + blk_off;
        const uint8_t* cblk = (format == 18) ? blk : (blk + 8);
        const uint16_t c0 = ReadLE16(cblk), c1 = ReadLE16(cblk + 2);
        uint8_t cr[4], cg[4], cb[4], ca[4]{255, 255, 255, 255};
        DecodeRGB565(c0, cr[0], cg[0], cb[0]);
        DecodeRGB565(c1, cr[1], cg[1], cb[1]);
        if (format != 18 || c0 > c1) {
          cr[2] = static_cast<uint8_t>((2 * int(cr[0]) + int(cr[1]) + 1) / 3);
          cg[2] = static_cast<uint8_t>((2 * int(cg[0]) + int(cg[1]) + 1) / 3);
          cb[2] = static_cast<uint8_t>((2 * int(cb[0]) + int(cb[1]) + 1) / 3);
          cr[3] = static_cast<uint8_t>((int(cr[0]) + 2 * int(cr[1]) + 1) / 3);
          cg[3] = static_cast<uint8_t>((int(cg[0]) + 2 * int(cg[1]) + 1) / 3);
          cb[3] = static_cast<uint8_t>((int(cb[0]) + 2 * int(cb[1]) + 1) / 3);
        } else {
          cr[2] = static_cast<uint8_t>((int(cr[0]) + int(cr[1])) / 2);
          cg[2] = static_cast<uint8_t>((int(cg[0]) + int(cg[1])) / 2);
          cb[2] = static_cast<uint8_t>((int(cb[0]) + int(cb[1])) / 2);
          cr[3] = cg[3] = cb[3] = ca[3] = 0;
        }
        const uint32_t cidx = ReadLE32(cblk + 4);
        uint8_t apal[8]{};
        uint64_t abits = 0;
        if (format == 19) {
          for (int i = 0; i < 8; ++i) abits |= uint64_t(blk[i]) << (8 * i);
        } else if (format == 20) {
          const uint32_t a0 = blk[0], a1 = blk[1];
          apal[0] = static_cast<uint8_t>(a0);
          apal[1] = static_cast<uint8_t>(a1);
          if (a0 > a1) {
            for (int k = 1; k <= 6; ++k) apal[1 + k] = static_cast<uint8_t>(((7 - k) * a0 + k * a1 + 3) / 7);
          } else {
            for (int k = 1; k <= 4; ++k) apal[1 + k] = static_cast<uint8_t>(((5 - k) * a0 + k * a1 + 2) / 5);
            apal[6] = 0;
            apal[7] = 255;
          }
          for (int i = 0; i < 6; ++i) abits |= uint64_t(blk[2 + i]) << (8 * i);
        }
        for (uint32_t py = 0; py < 4; ++py) {
          const uint32_t y = by * 4 + py;
          if (y >= height) continue;
          for (uint32_t px = 0; px < 4; ++px) {
            const uint32_t x = bx * 4 + px;
            if (x >= width) continue;
            const uint32_t p = py * 4 + px;
            const uint32_t ci = (cidx >> (2 * p)) & 3u;
            uint8_t a = ca[ci];
            if (format == 19) {
              uint32_t a4 = static_cast<uint32_t>((abits >> (4 * p)) & 0xFu);
              a = static_cast<uint8_t>((a4 << 4) | a4);
            } else if (format == 20) {
              a = apal[(abits >> (3 * p)) & 7u];
            }
            const uint8_t raw[4] = {cr[ci], cg[ci], cb[ci], a};
            ApplySwizzleU8(raw, sw, out.data() + (size_t(y) * width + x) * 4);
          }
        }
      }
    }
    return out;
  }

  return out;
}

std::array<PwlSegment, 128> BuildXbox360GammaPwlSegments() {
  auto srgb_to_lin = [](float u) -> float {
    return (u <= 0.04045f) ? (u * 0.0773993805f) : std::pow((u + 0.055f) * 0.94786733f, 2.4f);
  };
  auto lin_to_tv = [](float u) -> float {
    return (u < 0.018f) ? (u * 4.5f) : (1.099f * std::pow(u, 0.45f) - 0.099f);
  };
  std::array<uint16_t, 1024> lut{};
  for (int i = 0; i < 1024; ++i) {
    const float v = lin_to_tv(srgb_to_lin(static_cast<float>(i) / 1023.0f));
    const int q = static_cast<int>(v * 1023.0f + 0.5f);
    lut[i] = static_cast<uint16_t>(std::clamp(q, 0, 1023));
  }
  std::array<PwlSegment, 128> pwl{};
  for (int seg = 0; seg < 128; ++seg) {
    const int i0 = seg * 8;
    const int i1 = std::min(1023, i0 + 8);
    pwl[seg].base = static_cast<uint16_t>((lut[i0] << 6) & 0xFFC0);
    pwl[seg].delta = static_cast<uint16_t>(((lut[i1] - lut[i0]) << 6) & 0xFFC0);
  }
  return pwl;
}

std::array<uint8_t, 256> BuildXbox360DefaultGammaLut() {
  const auto pwl = BuildXbox360GammaPwlSegments();
  std::array<uint8_t, 256> table{};
  for (int k = 0; k < 256; ++k) {
    const int i10 = static_cast<int>((static_cast<float>(k) / 255.0f) * 1023.0f + 0.5f);
    const PwlSegment& s = pwl[i10 >> 3];
    const float out_f = std::min(
        1.0f,
        (static_cast<float>(s.base) + static_cast<float>((i10 & 7) * s.delta) * 0.125f) / 65472.0f);
    table[k] = static_cast<uint8_t>(std::clamp(static_cast<int>(out_f * 255.0f + 0.5f), 0, 255));
  }
  return table;
}

void ExpandVerticesToTriangleList(const uint8_t* vertices_be, uint32_t vertex_count,
                                  uint32_t primitive_type, std::vector<HostVertex>& out_vertices,
                                  uint32_t vertex_stride) {
  out_vertices.clear();
  if (!vertices_be || vertex_count < 3 || (vertex_stride != 32 && vertex_stride != 20)) return;

  auto decode = [vertices_be, vertex_stride](uint32_t idx) -> HostVertex {
    const uint8_t* p = vertices_be + size_t(idx) * vertex_stride;
    HostVertex v{};
    if (vertex_stride == 20) {
      // XMV vertex declaration (0x827C860C): FLOAT3 pos@0, FLOAT2 uv@12.
      v.pos[0] = ReadBEF32(p + 0);
      v.pos[1] = ReadBEF32(p + 4);
      v.pos[2] = ReadBEF32(p + 8);
      v.pos[3] = 1.0f;
      v.col[0] = 1.0f;
      v.col[1] = 1.0f;
      v.col[2] = 1.0f;
      v.col[3] = 1.0f;
      v.uv[0] = ReadBEF32(p + 12);
      v.uv[1] = ReadBEF32(p + 16);
      return v;
    }
    v.pos[0] = ReadBEF32(p + 0);
    v.pos[1] = ReadBEF32(p + 4);
    v.pos[2] = ReadBEF32(p + 8);
    v.pos[3] = ReadBEF32(p + 12);
    // D3DCOLOR in big-endian memory is A, R, G, B at +16..+19.
    v.col[0] = static_cast<float>(p[17]) / 255.0f;
    v.col[1] = static_cast<float>(p[18]) / 255.0f;
    v.col[2] = static_cast<float>(p[19]) / 255.0f;
    v.col[3] = static_cast<float>(p[16]) / 255.0f;
    v.uv[0] = ReadBEF32(p + 20);
    v.uv[1] = ReadBEF32(p + 24);
    return v;
  };

  if (primitive_type == 4) {
    // D3DPT_TRIANGLELIST
    const uint32_t tris = vertex_count / 3;
    out_vertices.reserve(size_t(tris) * 3);
    for (uint32_t i = 0; i < tris * 3; ++i) out_vertices.push_back(decode(i));
  } else if (primitive_type == 5) {
    // D3DPT_TRIANGLEFAN
    const HostVertex v0 = decode(0);
    out_vertices.reserve(size_t(vertex_count - 2) * 3);
    for (uint32_t i = 1; i + 1 < vertex_count; ++i) {
      out_vertices.push_back(v0);
      out_vertices.push_back(decode(i));
      out_vertices.push_back(decode(i + 1));
    }
  } else if (primitive_type == 6) {
    // D3DPT_TRIANGLESTRIP
    out_vertices.reserve(size_t(vertex_count - 2) * 3);
    for (uint32_t i = 0; i + 2 < vertex_count; ++i) {
      if ((i & 1u) == 0) {
        out_vertices.push_back(decode(i));
        out_vertices.push_back(decode(i + 1));
        out_vertices.push_back(decode(i + 2));
      } else {
        out_vertices.push_back(decode(i));
        out_vertices.push_back(decode(i + 2));
        out_vertices.push_back(decode(i + 1));
      }
    }
  }
}

DecodedBlendState DecodeBlendState(uint32_t blend0_reg) {
  DecodedBlendState b{};
  b.c_src = blend0_reg & 0x1Fu;
  b.c_op = (blend0_reg >> 5) & 7u;
  b.c_dst = (blend0_reg >> 8) & 0x1Fu;
  b.a_src = (blend0_reg >> 16) & 0x1Fu;
  b.a_op = (blend0_reg >> 21) & 7u;
  b.a_dst = (blend0_reg >> 24) & 0x1Fu;
  const bool replace = (b.c_src == 1 && b.c_op == 0 && b.c_dst == 0 &&
                        b.a_src == 1 && b.a_op == 0 && b.a_dst == 0);
  b.blend_enable = !replace;
  return b;
}

DecodedDepthState DecodeDepthState(uint32_t depth_ctrl_reg) {
  DecodedDepthState d{};
  d.z_enable = ((depth_ctrl_reg >> 1) & 1u) != 0;
  d.z_write = ((depth_ctrl_reg >> 2) & 1u) != 0;
  d.z_func = (depth_ctrl_reg >> 4) & 7u;
  return d;
}

void FillDrawUniforms(const DrawCmd& cmd, bool inject_error, DrawUniforms& out,
                      float scale_x, float scale_y) {
  std::memset(&out, 0, sizeof(out));
  if (cmd.constants_be) {
    // VS c0 at offset 0
    for (int j = 0; j < 4; ++j) out.vs_c0[j] = ReadBEF32(cmd.constants_be + j * 4);
    // PS c0..c67 at offset 0x1000
    for (int i = 0; i < 68; ++i) {
      const uint8_t* p = cmd.constants_be + 0x1000 + i * 16;
      for (int j = 0; j < 4; ++j) out.ps_c[i][j] = ReadBEF32(p + j * 4);
    }
  }
  float vp_x0 = static_cast<float>(cmd.vp_x);
  float vp_y0 = static_cast<float>(cmd.vp_y);
  const uint32_t vp_w_u = cmd.vp_w ? cmd.vp_w : 1u;
  const uint32_t vp_h_u = cmd.vp_h ? cmd.vp_h : 1u;
  float vp_x1 = vp_x0 + static_cast<float>(vp_w_u);
  float vp_y1 = vp_y0 + static_cast<float>(vp_h_u);
  // At 1x (1280x720), Xbox 360 pixel centers span [0.5, 1279.5] x [0.5, 719.5];
  // PvZ sprites (e.g. y=[0.0, 719.1]) only guarantee coverage over that domain.
  // When upscaling >1x, inset the outer screen borders by 0.5 logical px so
  // physical edge pixels sample inside the 720p pixel-center domain without
  // breaking [-0.5, 1279.5] D3D9 quads or 1:1 present sampling.
  if (scale_x > 1.0f && vp_w_u > 1u) {
    if (cmd.vp_x == 0u) vp_x0 += 0.5f;
    if (cmd.vp_x + vp_w_u == kLogicalScreenWidth) vp_x1 -= 0.5f;
  }
  if (scale_y > 1.0f && vp_h_u > 1u) {
    if (cmd.vp_y == 0u) vp_y0 += 0.5f;
    if (cmd.vp_y + vp_h_u == kLogicalScreenHeight) vp_y1 -= 0.5f;
  }
  out.vp_params[0] = vp_x0;
  out.vp_params[1] = vp_y0;
  out.vp_params[2] = std::max(1.0f, vp_x1 - vp_x0);
  out.vp_params[3] = std::max(1.0f, vp_y1 - vp_y0);

  const bool vport_scale = (cmd.gp_regs[6] & 1u) != 0;
  const bool pix_center_d3d = (cmd.gp_regs[8] & 1u) == 0;
  const float half_offset = pix_center_d3d ? 0.5f : 0.0f;
  const int16_t win_off_x = static_cast<int16_t>(cmd.gp_regs[3] & 0xFFFFu);
  const int16_t win_off_y = static_cast<int16_t>((cmd.gp_regs[3] >> 16) & 0xFFFFu);
  out.pa_params[0] = vport_scale ? 1.0f : 0.0f;
  out.pa_params[1] = half_offset + static_cast<float>(win_off_x);
  out.pa_params[2] = half_offset + static_cast<float>(win_off_y);
  out.pa_params[3] = inject_error ? 1.0f : 0.0f;

  out.depth_params[0] = cmd.vp_minz;
  out.depth_params[1] = cmd.vp_maxz;
  out.depth_params[2] = static_cast<float>(static_cast<uint8_t>(cmd.vs));
  out.depth_params[3] = static_cast<float>(static_cast<uint8_t>(cmd.ps));
}

uint64_t FastHash64(const void* data, size_t size, uint64_t seed) {
  const auto* p = static_cast<const uint8_t*>(data);
  uint64_t h = seed;
  for (size_t i = 0; i < size; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  return h;
}

TargetViewport ComputeInscribed16x9Viewport(uint32_t output_w, uint32_t output_h) noexcept {
  TargetViewport tv{};
  tv.output_w = std::clamp(output_w, 1u, 16384u);
  tv.output_h = std::clamp(output_h, 1u, 16384u);
  if (uint64_t(tv.output_w) * 9u <= uint64_t(tv.output_h) * 16u) {
    tv.vp_w = tv.output_w;
    tv.vp_h = std::clamp(
        static_cast<uint32_t>((uint64_t(tv.output_w) * 9u + 8u) / 16u), 1u, tv.output_h);
    tv.vp_x = 0;
    tv.vp_y = (tv.output_h - tv.vp_h) / 2u;
  } else {
    tv.vp_h = tv.output_h;
    tv.vp_w = std::clamp(
        static_cast<uint32_t>((uint64_t(tv.output_h) * 16u + 4u) / 9u), 1u, tv.output_w);
    tv.vp_x = (tv.output_w - tv.vp_w) / 2u;
    tv.vp_y = 0;
  }
  return tv;
}

TargetViewport ComputeScaled16x9Viewport(double scale) noexcept {
  if (!(scale > 0.0) || !std::isfinite(scale)) {
    return TargetViewport{};
  }
  const double clamped = std::clamp(scale, 0.25, 8.0);
  const uint32_t w = std::clamp(
      static_cast<uint32_t>(std::llround(double(kLogicalScreenWidth) * clamped)), 64u, 16384u);
  const uint32_t h = std::clamp(
      static_cast<uint32_t>(std::llround(double(kLogicalScreenHeight) * clamped)), 36u, 16384u);
  return ComputeInscribed16x9Viewport(w, h);
}

void ScaleLogicalRect(int32_t lx0, int32_t ly0, int32_t lx1, int32_t ly1,
                      uint32_t target_rt_w, uint32_t target_rt_h,
                      int32_t& out_x0, int32_t& out_y0, int32_t& out_x1, int32_t& out_y1) noexcept {
  const double sx = double(target_rt_w) / double(kLogicalScreenWidth);
  const double sy = double(target_rt_h) / double(kLogicalScreenHeight);
  const int32_t max_w = static_cast<int32_t>(target_rt_w);
  const int32_t max_h = static_cast<int32_t>(target_rt_h);
  out_x0 = std::clamp(static_cast<int32_t>(std::llround(double(lx0) * sx)), 0, max_w);
  out_y0 = std::clamp(static_cast<int32_t>(std::llround(double(ly0) * sy)), 0, max_h);
  out_x1 = std::clamp(static_cast<int32_t>(std::llround(double(lx1) * sx)), out_x0, max_w);
  out_y1 = std::clamp(static_cast<int32_t>(std::llround(double(ly1) * sy)), out_y0, max_h);
}

PhysicalViewport ScaleLogicalViewport(const TargetViewport& target, uint32_t logical_x,
                                      uint32_t logical_y, uint32_t logical_w,
                                      uint32_t logical_h, uint32_t target_rt_w,
                                      uint32_t target_rt_h) noexcept {
  const uint32_t lw = logical_w ? logical_w : kLogicalScreenWidth;
  const uint32_t lh = logical_h ? logical_h : kLogicalScreenHeight;
  if (target.IsNative720p() && target_rt_w == kLogicalScreenWidth &&
      (target_rt_h == kLogicalScreenHeight || target_rt_h == 736u)) {
    PhysicalViewport pv{};
    pv.x = static_cast<float>(logical_x);
    pv.y = static_cast<float>(logical_y);
    pv.w = static_cast<float>(lw);
    pv.h = static_cast<float>(lh);
    pv.scissor_left = static_cast<int32_t>(logical_x);
    pv.scissor_top = static_cast<int32_t>(logical_y);
    pv.scissor_right = static_cast<int32_t>(std::min<uint32_t>(target_rt_w, logical_x + lw));
    pv.scissor_bottom = static_cast<int32_t>(std::min<uint32_t>(target_rt_h, logical_y + lh));
    return pv;
  }

  const double sx = double(target_rt_w) / double(kLogicalScreenWidth);
  const double sy = double(target_rt_h) / double(kLogicalScreenHeight);
  PhysicalViewport pv{};
  pv.x = static_cast<float>(double(logical_x) * sx);
  pv.y = static_cast<float>(double(logical_y) * sy);
  pv.w = static_cast<float>(double(lw) * sx);
  pv.h = static_cast<float>(double(lh) * sy);
  ScaleLogicalRect(static_cast<int32_t>(logical_x), static_cast<int32_t>(logical_y),
                   static_cast<int32_t>(logical_x + lw), static_cast<int32_t>(logical_y + lh),
                   target_rt_w, target_rt_h,
                   pv.scissor_left, pv.scissor_top, pv.scissor_right, pv.scissor_bottom);
  return pv;
}

bool ParseResolutionString(std::string_view text, uint32_t& out_w, uint32_t& out_h) noexcept {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  const size_t sep = text.find_first_of("xX");
  if (sep == std::string_view::npos || sep == 0 || sep + 1 >= text.size()) return false;
  const std::string_view lhs = text.substr(0, sep);
  const std::string_view rhs = text.substr(sep + 1);
  uint32_t w = 0, h = 0;
  const auto* lw_end = lhs.data() + lhs.size();
  const auto* rh_end = rhs.data() + rhs.size();
  auto [p1, e1] = std::from_chars(lhs.data(), lw_end, w);
  auto [p2, e2] = std::from_chars(rhs.data(), rh_end, h);
  if (e1 != std::errc{} || e2 != std::errc{} || p1 != lw_end || p2 != rh_end) return false;
  if (w < 64u || w > 16384u || h < 64u || h > 16384u) return false;
  out_w = w;
  out_h = h;
  return true;
}

bool ParseRenderScaleValue(std::string_view text, double& out_scale) noexcept {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  if (text.empty()) return false;
  double val = 0.0;
#ifdef __APPLE__
  // Apple libc++ does not provide floating-point from_chars on Xcode 16.
  // Keep the decimal point independent of the user's region and reject
  // hexadecimal numbers, leading plus signs and partial parses.
  if (text.front() == '+' || text.find_first_not_of("0123456789.eE+-") != std::string_view::npos)
    return false;
  std::istringstream input{std::string(text)};
  input.imbue(std::locale::classic());
  if (!(input >> std::noskipws >> val) || !input.eof()) return false;
#else
  const auto* end = text.data() + text.size();
  auto [ptr, ec] = std::from_chars(text.data(), end, val);
  if (ec != std::errc{} || ptr != end) return false;
#endif
  if (!std::isfinite(val) || val < 0.25 || val > 8.0) return false;
  out_scale = val;
  return true;
}

}  // namespace pvz::render
