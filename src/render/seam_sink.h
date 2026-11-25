#pragma once
// T23: Direct in-process render seam command interface.
// Portable header (no Windows.h, D3D12, or Vulkan headers).

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace pvz::render {

enum class ShaderId : uint8_t {
  kUnknown = 0,
  // Vertex shaders (3)
  kVs0,
  kVs1,
  kBinkVs,
  // Pixel shaders (15)
  kPs0,
  kPs1,
  kPs2,
  kPs3,
  kPs4,
  kPs5,
  kPs6,
  kPs7,
  kPs8,
  kPs9,
  kPs10,
  kPs11,
  kPs12,
  kBinkPs0,
  kBinkPs1,
};

inline constexpr ShaderId ShaderIdFromName(std::string_view name) {
  if (name == "vs0") return ShaderId::kVs0;
  if (name == "vs1") return ShaderId::kVs1;
  if (name == "bink_vs") return ShaderId::kBinkVs;
  if (name == "ps0") return ShaderId::kPs0;
  if (name == "ps1") return ShaderId::kPs1;
  if (name == "ps2") return ShaderId::kPs2;
  if (name == "ps3") return ShaderId::kPs3;
  if (name == "ps4") return ShaderId::kPs4;
  if (name == "ps5") return ShaderId::kPs5;
  if (name == "ps6") return ShaderId::kPs6;
  if (name == "ps7") return ShaderId::kPs7;
  if (name == "ps8") return ShaderId::kPs8;
  if (name == "ps9") return ShaderId::kPs9;
  if (name == "ps10") return ShaderId::kPs10;
  if (name == "ps11") return ShaderId::kPs11;
  if (name == "ps12") return ShaderId::kPs12;
  if (name == "bink_ps0") return ShaderId::kBinkPs0;
  if (name == "bink_ps1") return ShaderId::kBinkPs1;
  return ShaderId::kUnknown;
}

inline constexpr const char* ShaderName(ShaderId id) {
  switch (id) {
    case ShaderId::kVs0: return "vs0";
    case ShaderId::kVs1: return "vs1";
    case ShaderId::kBinkVs: return "bink_vs";
    case ShaderId::kPs0: return "ps0";
    case ShaderId::kPs1: return "ps1";
    case ShaderId::kPs2: return "ps2";
    case ShaderId::kPs3: return "ps3";
    case ShaderId::kPs4: return "ps4";
    case ShaderId::kPs5: return "ps5";
    case ShaderId::kPs6: return "ps6";
    case ShaderId::kPs7: return "ps7";
    case ShaderId::kPs8: return "ps8";
    case ShaderId::kPs9: return "ps9";
    case ShaderId::kPs10: return "ps10";
    case ShaderId::kPs11: return "ps11";
    case ShaderId::kPs12: return "ps12";
    case ShaderId::kBinkPs0: return "bink_ps0";
    case ShaderId::kBinkPs1: return "bink_ps1";
    default: return "unknown";
  }
}

enum class RtRole : uint8_t {
  kColorSurface = 0,
  kDepthSurface = 1,
  kResolveTexture = 2,
};

struct RtDesc {
  uint64_t id = 0;
  RtRole role = RtRole::kColorSurface;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t format = 6;
  uint32_t tiled = 0;
  uint32_t pitch_pixels = 0;
  uint32_t msaa = 0;
  uint32_t edram_base = 0;
};

struct ClearCmd {
  uint64_t target_id = 0;
  uint64_t depth_id = 0;
  uint32_t flags = 0;  // bit 0 = color, bit 5 (0x20) = depth, bit 4 (0x10) = stencil
  std::array<float, 4> color{0.0f, 0.0f, 0.0f, 0.0f};
  float depth = 1.0f;
  uint32_t stencil = 0;
  bool has_rect = false;
  std::array<int32_t, 4> rect{0, 0, 0, 0};  // x0, y0, x1, y1
};

struct TextureMipData {
  uint32_t level = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  const uint8_t* data = nullptr;  // Detiled (but original endian) bytes
  size_t size = 0;
};

struct TextureBinding {
  bool valid = false;
  uint64_t rt_id = 0;        // Non-zero when sampling a GPU render target / resolve texture
  uint64_t content_key = 0;  // Fast content hash for GPU texture cache lookup
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t format = 0;
  uint32_t endian = 0;
  uint32_t swizzle = 0;
  uint32_t mip_min = 0;
  uint32_t mip_max = 0;
  bool tiled = false;
  // Populated when !rt_id and valid (level 0 + optional mip chain).
  std::vector<TextureMipData> mips;
};

struct SamplerState {
  std::array<uint32_t, 6> dwords{};
  uint32_t clamp_x() const { return (dwords[0] >> 10) & 7u; }
  uint32_t clamp_y() const { return (dwords[0] >> 13) & 7u; }
  uint32_t mag_filter() const { return (dwords[3] >> 19) & 3u; }
  uint32_t min_filter() const { return (dwords[3] >> 21) & 3u; }
  uint32_t mip_filter() const { return (dwords[3] >> 23) & 3u; }
  uint32_t mip_min_reg() const { return (dwords[4] >> 2) & 15u; }
  uint32_t mip_max_reg() const { return (dwords[4] >> 6) & 15u; }
  float lod_bias() const {
    int32_t raw = static_cast<int32_t>((dwords[4] >> 12) & 0x3FFu);
    if (raw & 0x200) raw |= ~0x3FF;
    return static_cast<float>(raw) / 32.0f;
  }
};

struct DrawCmd {
  uint32_t seam_addr = 0;
  ShaderId vs = ShaderId::kUnknown;
  ShaderId ps = ShaderId::kUnknown;
  uint64_t target_id = 0;
  uint64_t depth_id = 0;
  uint32_t primitive_type = 4;  // 4=trilist, 5=trifan, 6=tristrip
  uint32_t vertex_count = 0;
  uint32_t vertex_stride = 32;  // 32-byte standard or 20-byte XMV (FLOAT3 + FLOAT2)
  const uint8_t* vertices_be = nullptr;  // Big-endian vertices
  uint32_t texture_count = 0;
  std::array<TextureBinding, 3> textures{};
  SamplerState sampler{};
  const uint8_t* constants_be = nullptr;  // 0x2000 bytes: VS c0..255 + PS c0..255 (big-endian)
  std::array<uint32_t, 12> gp_regs{};     // host-endian device+2934..2963
  uint32_t vp_x = 0;
  uint32_t vp_y = 0;
  uint32_t vp_w = 1280;
  uint32_t vp_h = 720;
  float vp_minz = 0.0f;
  float vp_maxz = 1.0f;
};

struct ResolveCmd {
  uint32_t seam_addr = 0;
  uint32_t flags = 0;
  uint64_t source_id = 0;
  uint64_t dest_id = 0;
  bool has_src_rect = false;
  std::array<int32_t, 4> src_rect{0, 0, 0, 0};  // x0, y0, x1, y1
  bool has_dst_point = false;
  std::array<int32_t, 2> dst_point{0, 0};  // x, y
  uint32_t dest_slice = 0;
  uint32_t dest_mip = 0;
  bool has_clear_color = false;
  std::array<float, 4> clear_color{0.0f, 0.0f, 0.0f, 0.0f};
  uint64_t clear_surface_id = 0;  // 0 means source_id
};

struct PresentCmd {
  uint64_t source_id = 0;
  uint64_t step = 0;
};

// Abstract in-process command sink implemented by D3D12 / Vulkan / mock backends.
class ISeamSink {
 public:
  virtual ~ISeamSink() = default;
  virtual void OnRtCreate(const RtDesc& desc) = 0;
  virtual void OnRtDestroy(uint64_t rt_id) = 0;
  virtual void OnClear(const ClearCmd& cmd) = 0;
  virtual void OnDraw(const DrawCmd& cmd) = 0;
  virtual void OnResolve(const ResolveCmd& cmd) = 0;
  virtual void OnPresent(const PresentCmd& cmd) = 0;

  // Reads back the latest presented 1280x720 RGB24 frame (with Display Gamma PWL applied).
  virtual bool ReadbackOutputRgb(uint32_t& out_width, uint32_t& out_height,
                                 std::vector<uint8_t>& out_rgb) = 0;
  virtual void Shutdown() = 0;
};

}  // namespace pvz::render
