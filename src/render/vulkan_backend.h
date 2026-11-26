#pragma once
// T23/T33: Vulkan native render backend factory (Linux / non-Windows) plus the portable cache-key
// helpers it uses. The key helpers have no Vulkan/Windows dependencies so tests/native_render_test.cpp
// can exercise them on every platform.

#include "seam_sink.h"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace pvz::render {

// Bits of RB_BLENDCONTROL0 that DecodeBlendState() reads (c_src 0..4, c_op 5..7, c_dst 8..12,
// a_src 16..20, a_op 21..23, a_dst 24..28). Everything else cannot change the pipeline.
inline constexpr uint32_t kVulkanBlendKeyMask = 0x1FFF1FFFu;
// Bits of RB_DEPTHCONTROL that DecodeDepthState() reads (z_enable 1, z_write 2, z_func 4..6).
inline constexpr uint32_t kVulkanDepthKeyMask = 0x76u;

// Render-target colour formats a graphics pipeline can be compiled for.
enum class VulkanColorFormat : uint8_t { kRgba8Unorm = 0 };

// Key of the VkPipeline cache: (vs, ps, blend_state, depth_state, color_format, has_depth).
struct VulkanPipelineKey {
  uint8_t vs = 0;
  uint8_t ps = 0;
  uint8_t color_format = 0;
  uint8_t has_depth = 0;
  uint32_t blend_state = 0;
  uint32_t depth_state = 0;
  bool operator==(const VulkanPipelineKey&) const = default;
};

struct VulkanPipelineKeyHash {
  size_t operator()(const VulkanPipelineKey& k) const noexcept {
    uint64_t h = (uint64_t(k.vs) << 56) | (uint64_t(k.ps) << 48) |
                 (uint64_t(k.color_format) << 40) | (uint64_t(k.has_depth) << 32) |
                 uint64_t(k.blend_state);
    h ^= uint64_t(k.depth_state) * 0x9e3779b97f4a7c15ull;
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 29;
    return static_cast<size_t>(h);
  }
};

// Depth state only matters when a depth attachment is bound; unused register bits are masked so
// equivalent register values share one pipeline.
inline VulkanPipelineKey MakeVulkanPipelineKey(ShaderId vs, ShaderId ps, uint32_t blend0_reg,
                                               uint32_t depth_ctrl_reg, bool has_depth,
                                               VulkanColorFormat color_format =
                                                   VulkanColorFormat::kRgba8Unorm) {
  VulkanPipelineKey k;
  k.vs = static_cast<uint8_t>(vs);
  k.ps = static_cast<uint8_t>(ps);
  k.color_format = static_cast<uint8_t>(color_format);
  k.has_depth = has_depth ? 1 : 0;
  k.blend_state = blend0_reg & kVulkanBlendKeyMask;
  k.depth_state = has_depth ? (depth_ctrl_reg & kVulkanDepthKeyMask) : 0u;
  return k;
}

// Key of the VkSampler cache: filtering, AddressU/AddressV (CLAMP / WRAP / ...), mip range, bias.
struct VulkanSamplerKey {
  uint32_t clamp_x = 0;
  uint32_t clamp_y = 0;
  uint32_t mag_filter = 0;
  uint32_t min_filter = 0;
  uint32_t mip_filter = 2;  // 2 = no mip filtering
  uint32_t mip_min = 0;
  uint32_t mip_max = 0;
  int32_t lod_bias_q = 0;  // 1/32 LOD units
  bool operator==(const VulkanSamplerKey&) const = default;
};

struct VulkanSamplerKeyHash {
  size_t operator()(const VulkanSamplerKey& k) const noexcept {
    uint64_t a = uint64_t(k.clamp_x) | (uint64_t(k.clamp_y) << 4) | (uint64_t(k.mag_filter) << 8) |
                 (uint64_t(k.min_filter) << 12) | (uint64_t(k.mip_filter) << 16) |
                 (uint64_t(k.mip_min) << 20) | (uint64_t(k.mip_max) << 24) |
                 (uint64_t(static_cast<uint32_t>(k.lod_bias_q)) << 32);
    a ^= a >> 33;
    a *= 0xff51afd7ed558ccdull;
    a ^= a >> 29;
    return static_cast<size_t>(a);
  }
};

// Normalises sampler state exactly like the D3D12 backend: mip parameters only count when mip
// filtering is enabled and the bound texture really has more than one level.
inline VulkanSamplerKey MakeVulkanSamplerKey(const SamplerState& s, uint32_t mip_min,
                                             uint32_t mip_max) {
  const uint32_t mip_filter = s.mip_filter();
  const bool use_mips = (mip_filter != 2 && mip_max > 0);
  VulkanSamplerKey k;
  k.clamp_x = s.clamp_x();
  k.clamp_y = s.clamp_y();
  k.mag_filter = s.mag_filter();
  k.min_filter = s.min_filter();
  k.mip_filter = use_mips ? mip_filter : 2u;
  k.mip_min = use_mips ? mip_min : 0u;
  k.mip_max = use_mips ? mip_max : 0u;
  k.lod_bias_q = use_mips ? static_cast<int32_t>(s.lod_bias() * 32.0f) : 0;
  return k;
}

}  // namespace pvz::render

#ifndef _WIN32
namespace rex::ui {
class GraphicsProvider;
}

namespace pvz::render {

std::unique_ptr<ISeamSink> CreateVulkanBackend(rex::ui::GraphicsProvider* provider,
                                               bool inject_error);

}  // namespace pvz::render
#endif
