#ifndef _WIN32

#include "vulkan_backend.h"
#include "native_renderer.h"
#include "vulkan_shaders.h"
#include "xenos_common.h"

#include <rex/logging.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/vulkan/provider.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

// T33: Vulkan implementation of ISeamSink with functional parity to the D3D12 backend
// (src/render/d3d12_backend.cpp): SPIR-V pipelines for the 18-shader catalog, texture upload
// (BC1-3, RGBA8, R8/R8G8 with swizzle, mips), sampler / pipeline caches, T27 viewport scaling,
// rt/N + Resolve, Display Gamma PWL present, clean shutdown. Shaders come from vulkan_shaders.h
// (scripts/compile_vulkan_shaders.py).

namespace pvz::render {

namespace {

static_assert(sizeof(HostVertex) == 40, "HostVertex must match the Vulkan vertex input layout");

constexpr VkDeviceSize kRingSize = 32ull * 1024 * 1024;  // vertices + uniforms + texture uploads
constexpr uint32_t kMaxDescriptorSets = 4096;
constexpr size_t kMaxCachedTextures = 1024;
constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;

VkBlendFactor MapVkBlendFactor(uint32_t factor, bool is_alpha) {
  switch (factor) {
    case 0: return VK_BLEND_FACTOR_ZERO;
    case 1: return VK_BLEND_FACTOR_ONE;
    case 4: return is_alpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_SRC_COLOR;
    case 5: return is_alpha ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 6: return VK_BLEND_FACTOR_SRC_ALPHA;
    case 7: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 8: return is_alpha ? VK_BLEND_FACTOR_DST_ALPHA : VK_BLEND_FACTOR_DST_COLOR;
    case 9: return is_alpha ? VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case 10: return VK_BLEND_FACTOR_DST_ALPHA;
    case 11: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 16: return is_alpha ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default: return VK_BLEND_FACTOR_ONE;
  }
}

VkBlendOp MapVkBlendOp(uint32_t op) {
  switch (op) {
    case 0: return VK_BLEND_OP_ADD;
    case 1: return VK_BLEND_OP_SUBTRACT;
    case 2: return VK_BLEND_OP_MIN;
    case 3: return VK_BLEND_OP_MAX;
    case 4: return VK_BLEND_OP_REVERSE_SUBTRACT;
    default: return VK_BLEND_OP_ADD;
  }
}

VkCompareOp MapVkCompareOp(uint32_t func) {
  switch (func) {
    case 0: return VK_COMPARE_OP_NEVER;
    case 1: return VK_COMPARE_OP_LESS;
    case 2: return VK_COMPARE_OP_EQUAL;
    case 3: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case 4: return VK_COMPARE_OP_GREATER;
    case 5: return VK_COMPARE_OP_NOT_EQUAL;
    case 6: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    default: return VK_COMPARE_OP_ALWAYS;
  }
}

VkSamplerAddressMode MapVkAddressMode(uint32_t clamp, bool mirror_clamp_supported) {
  switch (clamp) {
    case 0: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case 1: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case 3:
    case 5:
      return mirror_clamp_supported ? VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE
                                    : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    case 6:
    case 7: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  }
}

VkComponentSwizzle MapVkSwizzleComp(uint8_t sel, bool single_ch) {
  if (sel < 4) {
    if (single_ch) return VK_COMPONENT_SWIZZLE_R;
    switch (sel) {
      case 0: return VK_COMPONENT_SWIZZLE_R;
      case 1: return VK_COMPONENT_SWIZZLE_G;
      case 2: return VK_COMPONENT_SWIZZLE_B;
      default: return VK_COMPONENT_SWIZZLE_A;
    }
  }
  return (sel == 4) ? VK_COMPONENT_SWIZZLE_ZERO : VK_COMPONENT_SWIZZLE_ONE;
}

VkComponentMapping BuildVkSwizzle(uint32_t swizzle, bool single_ch) {
  const auto sw = DecodeSwizzle(swizzle);
  return {MapVkSwizzleComp(sw[0], single_ch), MapVkSwizzleComp(sw[1], single_ch),
          MapVkSwizzleComp(sw[2], single_ch), MapVkSwizzleComp(sw[3], single_ch)};
}

constexpr VkComponentMapping kIdentityMapping{VK_COMPONENT_SWIZZLE_IDENTITY,
                                              VK_COMPONENT_SWIZZLE_IDENTITY,
                                              VK_COMPONENT_SWIZZLE_IDENTITY,
                                              VK_COMPONENT_SWIZZLE_IDENTITY};

struct FbKey {
  uint64_t color = 0;
  uint64_t depth = 0;
  bool operator==(const FbKey&) const = default;
};
struct FbKeyHash {
  size_t operator()(const FbKey& k) const noexcept {
    return static_cast<size_t>(k.color * 0x9e3779b97f4a7c15ull ^ (k.depth + 0x7f4a7c15ull));
  }
};

class VulkanBackend final : public ISeamSink {
 public:
  VulkanBackend(rex::ui::vulkan::VulkanProvider* provider, bool inject_error)
      : provider_(provider),
        vk_dev_(provider ? provider->vulkan_device() : nullptr),
        inject_error_(inject_error) {}

  ~VulkanBackend() override { Shutdown(); }

  bool Initialize() {
    if (!provider_ || !vk_dev_ || !vk_dev_->device()) return false;
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    const auto get_proc = vk_dev_->vulkan_instance()->functions().vkGetDeviceProcAddr;
    if (!get_proc) return false;
    pfn_cmd_copy_image_ = reinterpret_cast<PFN_vkCmdCopyImage>(get_proc(dev, "vkCmdCopyImage"));
    pfn_cmd_clear_depth_stencil_ = reinterpret_cast<PFN_vkCmdClearDepthStencilImage>(
        get_proc(dev, "vkCmdClearDepthStencilImage"));
    pfn_reset_cmd_buf_ =
        reinterpret_cast<PFN_vkResetCommandBuffer>(get_proc(dev, "vkResetCommandBuffer"));
    pfn_cmd_blit_image_ = reinterpret_cast<PFN_vkCmdBlitImage>(get_proc(dev, "vkCmdBlitImage"));
    pfn_device_wait_idle_ =
        reinterpret_cast<PFN_vkDeviceWaitIdle>(get_proc(dev, "vkDeviceWaitIdle"));
    if (!pfn_cmd_copy_image_ || !pfn_cmd_clear_depth_stencil_ || !pfn_reset_cmd_buf_ ||
        !pfn_cmd_blit_image_ || !pfn_device_wait_idle_) {
      return false;
    }
    const uint32_t qfamily = vk_dev_->queue_family_graphics_compute();
    if (qfamily == UINT32_MAX) return false;

    ProbeFormats();

    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_ci.queueFamilyIndex = qfamily;
    if (dfn.vkCreateCommandPool(dev, &pool_ci, nullptr, &cmd_pool_) != VK_SUCCESS) return false;

    VkCommandBufferAllocateInfo cb_ai{};
    cb_ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_ai.commandPool = cmd_pool_;
    cb_ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_ai.commandBufferCount = 1;
    if (dfn.vkAllocateCommandBuffers(dev, &cb_ai, &cmd_buf_) != VK_SUCCESS) return false;

    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (dfn.vkCreateFence(dev, &fence_ci, nullptr, &fence_) != VK_SUCCESS) return false;

    // Host-visible ring: vertices, DrawUniforms and texture uploads (reset on every FlushAndWait).
    const uint32_t host_mem = vk_dev_->memory_types().host_visible &
                              vk_dev_->memory_types().host_coherent;
    if (!CreateBuffer(kRingSize,
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      host_mem, ring_, &ring_mapped_)) {
      return false;
    }
    ubo_align_ = std::max<VkDeviceSize>(256, vk_dev_->properties().minUniformBufferOffsetAlignment);

    if (!CreateRenderPasses()) return false;
    if (!CreateDescriptorObjects()) return false;
    if (!CreateShaderModules()) return false;

    active_tv_ = GetTargetViewport();
    EnsureCmdOpen();
    if (!CreateStaticTextures()) return false;
    if (!CreatePresentPipeline()) return false;
    if (!EnsurePresentResources(active_tv_)) return false;
    FlushAndWait();
    initialized_ = true;
    return true;
  }

  void OnRtCreate(const RtDesc& desc) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || desc.id == 0 || desc.width == 0 || desc.height == 0) return;
    if (rts_.contains(desc.id)) OnRtDestroyUnlocked(desc.id);

    const TargetViewport tv = GetTargetViewport();
    active_tv_ = tv;
    GpuRt rt{};
    rt.desc = desc;
    rt.is_main = IsMainScreenRt(desc);
    rt.phys_w = (rt.is_main && !tv.IsNative720p()) ? tv.vp_w : desc.width;
    rt.phys_h = (rt.is_main && !tv.IsNative720p()) ? tv.vp_h : desc.height;
    EnsureCmdOpen();
    if (!InitRtResources(rt, /*clear_initial=*/true)) {
      DestroyImageNow(rt.img);
      return;
    }
    rts_.emplace(desc.id, std::move(rt));
  }

  void OnRtDestroy(uint64_t rt_id) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    OnRtDestroyUnlocked(rt_id);
  }

  void OnClear(const ClearCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    EnsureMainRtSizesLocked(GetTargetViewport());
    EnsureCmdOpen();
    const auto& dfn = vk_dev_->functions();

    GpuRt* color = nullptr;
    if ((cmd.flags & 1u) && cmd.target_id) {
      auto it = rts_.find(cmd.target_id);
      if (it != rts_.end() && it->second.desc.role != RtRole::kDepthSurface) color = &it->second;
    }
    GpuRt* depth = nullptr;
    VkImageAspectFlags depth_aspect = 0;
    if (cmd.flags & 0x20u) depth_aspect |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if (cmd.flags & 0x10u) depth_aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    if (depth_aspect && cmd.depth_id) {
      auto it = rts_.find(cmd.depth_id);
      if (it != rts_.end() && it->second.desc.role == RtRole::kDepthSurface) depth = &it->second;
    }

    if (color) {
      if (!cmd.has_rect) {
        TransitionImage(color->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue ccv{};
        std::memcpy(ccv.float32, cmd.color.data(), sizeof(ccv.float32));
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        dfn.vkCmdClearColorImage(cmd_buf_, color->img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 &ccv, 1, &range);
      } else {
        ClearRectAttachments(*color, nullptr, cmd.rect, &cmd.color, 0, 0.0f, 0);
      }
    }

    if (depth) {
      if (!cmd.has_rect) {
        TransitionImage(depth->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkClearDepthStencilValue cdv{cmd.depth, cmd.stencil};
        const VkImageSubresourceRange range{depth_aspect, 0, 1, 0, 1};
        pfn_cmd_clear_depth_stencil_(cmd_buf_, depth->img.image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cdv, 1, &range);
      } else {
        // A depth-only render pass does not exist; clear inside the pass of the colour target.
        GpuRt* pass_color = color;
        if (!pass_color && cmd.target_id) {
          auto it = rts_.find(cmd.target_id);
          if (it != rts_.end() && it->second.desc.role != RtRole::kDepthSurface) {
            pass_color = &it->second;
          }
        }
        if (pass_color) {
          ClearRectAttachments(*pass_color, depth, cmd.rect, nullptr, depth_aspect, cmd.depth,
                               cmd.stencil);
        } else {
          TransitionImage(depth->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
          const VkClearDepthStencilValue cdv{cmd.depth, cmd.stencil};
          const VkImageSubresourceRange range{depth_aspect, 0, 1, 0, 1};
          pfn_cmd_clear_depth_stencil_(cmd_buf_, depth->img.image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cdv, 1, &range);
        }
      }
    }
  }

  void OnDraw(const DrawCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || cmd.vertex_count < 3 || !cmd.vertices_be) return;

    auto rt_it = rts_.find(cmd.target_id);
    if (rt_it == rts_.end() || rt_it->second.desc.role == RtRole::kDepthSurface) return;
    GpuRt& rt = rt_it->second;
    GpuRt* ds = nullptr;
    if (cmd.depth_id) {
      auto ds_it = rts_.find(cmd.depth_id);
      if (ds_it != rts_.end() && ds_it->second.desc.role == RtRole::kDepthSurface) {
        ds = &ds_it->second;
      }
    }

    ExpandVerticesToTriangleList(cmd.vertices_be, cmd.vertex_count, cmd.primitive_type,
                                 verts_scratch_, cmd.vertex_stride);
    if (verts_scratch_.empty()) return;

    const VkPipeline pipeline =
        GetOrCreatePipeline(cmd.vs, cmd.ps, cmd.gp_regs[1], cmd.gp_regs[0], ds != nullptr);
    if (pipeline == VK_NULL_HANDLE) return;

    VkViewport vp{};
    VkRect2D scissor{};
    if (!ComputeViewportScissor(rt, cmd, vp, scissor)) return;

    EnsureCmdOpen();
    ++draw_seq_;
    if (descriptor_sets_used_ >= kMaxDescriptorSets) FlushAndWait();

    // Bound textures 0..2: uploaded / transitioned before the render pass opens.
    std::array<VkImageView, 3> views{null_tex_.view, null_tex_.view, null_tex_.view};
    for (uint32_t slot = 0; slot < std::min<uint32_t>(3, cmd.texture_count); ++slot) {
      const auto& tb = cmd.textures[slot];
      if (!tb.valid) continue;
      if (tb.rt_id) {
        auto tit = rts_.find(tb.rt_id);
        // Sampling the target that is being rendered to is undefined on Xbox as well; bind the
        // transparent null texture instead of creating a feedback loop.
        if (tit != rts_.end() && tit->first != rt.desc.id &&
            tit->second.desc.role != RtRole::kDepthSurface) {
          TransitionImage(tit->second.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
          views[slot] = tit->second.img.view;
        }
      } else if (const GpuTexture* tex = GetOrUploadTexture(tb)) {
        views[slot] = tex->img.view;
      }
    }

    TransitionImage(rt.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (ds) TransitionImage(ds->img, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

    // Sampler (same mip policy as the D3D12 backend).
    uint32_t mip_min = cmd.textures[0].valid ? cmd.textures[0].mip_min : cmd.sampler.mip_min_reg();
    uint32_t mip_max = cmd.textures[0].valid ? cmd.textures[0].mip_max : cmd.sampler.mip_max_reg();
    if (cmd.textures[0].valid && (cmd.textures[0].rt_id != 0 || cmd.textures[0].mips.size() <= 1)) {
      mip_min = 0;
      mip_max = 0;
    }
    const VkSampler sampler = GetOrCreateSampler(MakeVulkanSamplerKey(cmd.sampler, mip_min, mip_max));

    // Vertices + DrawUniforms in the ring (one allocation so a flush cannot split them).
    DrawUniforms uniforms{};
    const float sx = (rt.is_main && !active_tv_.IsNative720p())
                         ? (static_cast<float>(rt.phys_w) / static_cast<float>(kLogicalScreenWidth))
                         : 1.0f;
    const float sy = (rt.is_main && !active_tv_.IsNative720p())
                         ? (static_cast<float>(rt.phys_h) / static_cast<float>(kLogicalScreenHeight))
                         : 1.0f;
    FillDrawUniforms(cmd, inject_error_, uniforms, sx, sy);
    const size_t vb_bytes = verts_scratch_.size() * sizeof(HostVertex);
    const size_t ub_off = (vb_bytes + ubo_align_ - 1) & ~(size_t(ubo_align_) - 1);
    VkDeviceSize base = 0;
    if (!RingAlloc(ub_off + sizeof(DrawUniforms), ubo_align_, base)) return;
    std::memcpy(ring_mapped_ + base, verts_scratch_.data(), vb_bytes);
    std::memcpy(ring_mapped_ + base + ub_off, &uniforms, sizeof(uniforms));

    const VkDescriptorSet set = AllocateDescriptorSet(base + ub_off, sizeof(DrawUniforms), views,
                                                      sampler);
    if (set == VK_NULL_HANDLE) return;

    const auto& dfn = vk_dev_->functions();
    BeginPass(rt, ds);
    dfn.vkCmdBindPipeline(cmd_buf_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    dfn.vkCmdBindDescriptorSets(cmd_buf_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1,
                                &set, 0, nullptr);
    dfn.vkCmdSetViewport(cmd_buf_, 0, 1, &vp);
    dfn.vkCmdSetScissor(cmd_buf_, 0, 1, &scissor);
    const VkDeviceSize vb_offset = base;
    dfn.vkCmdBindVertexBuffers(cmd_buf_, 0, 1, &ring_, &vb_offset);
    dfn.vkCmdDraw(cmd_buf_, static_cast<uint32_t>(verts_scratch_.size()), 1, 0, 0);
  }

  void OnResolve(const ResolveCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    auto sit = rts_.find(cmd.source_id);
    auto dit = rts_.find(cmd.dest_id);
    if (sit == rts_.end() || dit == rts_.end()) return;
    GpuRt& src = sit->second;
    GpuRt& dst = dit->second;
    if (src.desc.role == RtRole::kDepthSurface || dst.desc.role == RtRole::kDepthSurface) return;
    EnsureCmdOpen();

    int32_t sx0 = 0, sy0 = 0;
    int32_t copy_w = static_cast<int32_t>(std::min(src.phys_w, dst.phys_w));
    int32_t copy_h = static_cast<int32_t>(std::min(src.phys_h, dst.phys_h));
    if (cmd.has_src_rect) {
      if (src.is_main && !active_tv_.IsNative720p()) {
        int32_t sx1 = 0, sy1 = 0;
        ScaleLogicalRect(cmd.src_rect[0], cmd.src_rect[1], cmd.src_rect[2], cmd.src_rect[3],
                         src.phys_w, src.phys_h, sx0, sy0, sx1, sy1);
        copy_w = std::max(0, sx1 - sx0);
        copy_h = std::max(0, sy1 - sy0);
      } else {
        sx0 = cmd.src_rect[0];
        sy0 = cmd.src_rect[1];
        copy_w = std::max(0, cmd.src_rect[2] - sx0);
        copy_h = std::max(0, cmd.src_rect[3] - sy0);
      }
    }
    int32_t dx0 = cmd.has_dst_point ? cmd.dst_point[0] : 0;
    int32_t dy0 = cmd.has_dst_point ? cmd.dst_point[1] : 0;
    if (cmd.has_dst_point && dst.is_main && !active_tv_.IsNative720p()) {
      int32_t dummy_x1 = 0, dummy_y1 = 0;
      ScaleLogicalRect(dx0, dy0, dx0, dy0, dst.phys_w, dst.phys_h, dx0, dy0, dummy_x1, dummy_y1);
    }
    // Clamp the copy box to both extents.
    if (sx0 < 0) { dx0 -= sx0; copy_w += sx0; sx0 = 0; }
    if (sy0 < 0) { dy0 -= sy0; copy_h += sy0; sy0 = 0; }
    if (dx0 < 0) { sx0 -= dx0; copy_w += dx0; dx0 = 0; }
    if (dy0 < 0) { sy0 -= dy0; copy_h += dy0; dy0 = 0; }
    copy_w = std::min<int32_t>(copy_w, std::min<int32_t>(int32_t(src.phys_w) - sx0,
                                                         int32_t(dst.phys_w) - dx0));
    copy_h = std::min<int32_t>(copy_h, std::min<int32_t>(int32_t(src.phys_h) - sy0,
                                                         int32_t(dst.phys_h) - dy0));

    if (copy_w > 0 && copy_h > 0 && &src != &dst) {
      TransitionImage(src.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      TransitionImage(dst.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkImageCopy region{};
      region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.srcOffset = {sx0, sy0, 0};
      region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.dstOffset = {dx0, dy0, 0};
      region.extent = {static_cast<uint32_t>(copy_w), static_cast<uint32_t>(copy_h), 1};
      pfn_cmd_copy_image_(cmd_buf_, src.img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          dst.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    }

    if (cmd.has_clear_color) {
      GpuRt* ct = &src;
      if (cmd.clear_surface_id) {
        auto cit = rts_.find(cmd.clear_surface_id);
        if (cit != rts_.end()) ct = &cit->second;
      }
      if (ct->desc.role != RtRole::kDepthSurface) {
        TransitionImage(ct->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue ccv{};
        std::memcpy(ccv.float32, cmd.clear_color.data(), sizeof(ccv.float32));
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk_dev_->functions().vkCmdClearColorImage(
            cmd_buf_, ct->img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &ccv, 1, &range);
      }
    }
  }

  void OnPresent(const PresentCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    auto it = rts_.find(cmd.source_id);
    if (it == rts_.end() || it->second.desc.role == RtRole::kDepthSurface) {
      FlushAndWait();
      return;
    }
    GpuRt& src = it->second;
    const TargetViewport tv = GetTargetViewport();
    if (!EnsurePresentResources(tv)) return;
    EnsureCmdOpen();
    if (descriptor_sets_used_ >= kMaxDescriptorSets) FlushAndWait();

    const auto& dfn = vk_dev_->functions();
    TransitionImage(src.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    const bool letterboxed =
        tv.vp_x > 0 || tv.vp_y > 0 || tv.vp_w < tv.output_w || tv.vp_h < tv.output_h;
    if (letterboxed) {
      TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkClearColorValue black{};
      black.float32[3] = 1.0f;
      const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      dfn.vkCmdClearColorImage(cmd_buf_, shadow_output_.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    }
    TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    VkDeviceSize ubo_off = 0;
    DrawUniforms zero{};
    if (!RingAlloc(sizeof(zero), ubo_align_, ubo_off)) return;
    std::memcpy(ring_mapped_ + ubo_off, &zero, sizeof(zero));
    const std::array<VkImageView, 3> views{src.img.view, gamma_lut_.view, null_tex_.view};
    const VkSampler sampler = GetOrCreateSampler(VulkanSamplerKey{});
    const VkDescriptorSet set = AllocateDescriptorSet(ubo_off, sizeof(DrawUniforms), views, sampler);
    if (set == VK_NULL_HANDLE) return;

    BeginPassRaw(color_render_pass_, shadow_output_fb_, shadow_output_w_, shadow_output_h_,
                 /*key=*/UINT64_MAX, 0);
    dfn.vkCmdBindPipeline(cmd_buf_, VK_PIPELINE_BIND_POINT_GRAPHICS, present_pipeline_);
    dfn.vkCmdBindDescriptorSets(cmd_buf_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1,
                                &set, 0, nullptr);
    const VkViewport vp{float(tv.vp_x), float(tv.vp_y), float(tv.vp_w), float(tv.vp_h), 0.0f, 1.0f};
    const VkRect2D sc{{int32_t(tv.vp_x), int32_t(tv.vp_y)}, {tv.vp_w, tv.vp_h}};
    dfn.vkCmdSetViewport(cmd_buf_, 0, 1, &vp);
    dfn.vkCmdSetScissor(cmd_buf_, 0, 1, &sc);
    dfn.vkCmdDraw(cmd_buf_, 3, 1, 0, 0);
    EndPass();
    has_presented_frame_ = true;

    if (auto* presenter = GetNativePresenter()) {
      // Record the present pass and its blit in one submission. Waiting on
      // both separately can cost two display refreshes on a FIFO Metal queue.
      presenter->RefreshGuestOutput(
          shadow_output_w_, shadow_output_h_, shadow_output_w_, shadow_output_h_,
          [this](rex::ui::Presenter::GuestOutputRefreshContext& ctx) -> bool {
            auto& vk_ctx =
                static_cast<rex::ui::vulkan::VulkanPresenter::VulkanGuestOutputRefreshContext&>(
                    ctx);
            VkImage dst_img = vk_ctx.image();
            if (!dst_img) return false;
            EnsureCmdOpen();
            TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            VkImageMemoryBarrier to_dst{};
            to_dst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            to_dst.oldLayout = vk_ctx.image_ever_written_previously()
                                   ? rex::ui::vulkan::VulkanPresenter::kGuestOutputInternalLayout
                                   : VK_IMAGE_LAYOUT_UNDEFINED;
            to_dst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            to_dst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_dst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_dst.image = dst_img;
            to_dst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            to_dst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vk_dev_->functions().vkCmdPipelineBarrier(
                cmd_buf_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                nullptr, 0, nullptr, 1, &to_dst);

            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.srcOffsets[1] = {int32_t(shadow_output_w_), int32_t(shadow_output_h_), 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.dstOffsets[1] = {int32_t(shadow_output_w_), int32_t(shadow_output_h_), 1};
            pfn_cmd_blit_image_(cmd_buf_, shadow_output_.image,
                                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_img,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);

            VkImageMemoryBarrier to_read{};
            to_read.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            to_read.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            to_read.newLayout = rex::ui::vulkan::VulkanPresenter::kGuestOutputInternalLayout;
            to_read.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_read.image = dst_img;
            to_read.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            to_read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            to_read.dstAccessMask = rex::ui::vulkan::VulkanPresenter::kGuestOutputInternalAccessMask;
            vk_dev_->functions().vkCmdPipelineBarrier(
                cmd_buf_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                rex::ui::vulkan::VulkanPresenter::kGuestOutputInternalStageMask, 0, 0, nullptr, 0,
                nullptr, 1, &to_read);

            FlushAndWait();
            vk_ctx.SetIs8bpc(true);
            return true;
          });
    }
    // A disconnected presenter may skip the refresh callback.
    if (cmd_open_) FlushAndWait();
    EnsureMainRtSizesLocked(GetTargetViewport());
  }

  bool ReadbackOutputRgb(uint32_t& out_width, uint32_t& out_height,
                         std::vector<uint8_t>& out_rgb) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || !has_presented_frame_ || readback_ == VK_NULL_HANDLE) return false;
    EnsureCmdOpen();
    TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {shadow_output_w_, shadow_output_h_, 1};
    vk_dev_->functions().vkCmdCopyImageToBuffer(cmd_buf_, shadow_output_.image,
                                                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback_, 1,
                                                &copy);
    FlushAndWait();

    // The Display Gamma PWL was already applied by the present pass (same as D3D12).
    out_width = shadow_output_w_;
    out_height = shadow_output_h_;
    const size_t pixels = size_t(shadow_output_w_) * shadow_output_h_;
    out_rgb.resize(pixels * 3);
    const uint8_t* src = readback_mapped_;
    for (size_t i = 0; i < pixels; ++i) {
      out_rgb[i * 3 + 0] = src[i * 4 + 0];
      out_rgb[i * 3 + 1] = src[i * 4 + 1];
      out_rgb[i * 3 + 2] = src[i * 4 + 2];
    }
    return true;
  }

  void Shutdown() override {
    std::lock_guard lock(mutex_);
    ShutdownLocked();
  }

 private:
  struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t mips = 1;
  };
  struct GpuRt {
    RtDesc desc{};
    GpuImage img{};
    uint32_t phys_w = 0;
    uint32_t phys_h = 0;
    bool is_main = false;
  };
  struct GpuTexture {
    GpuImage img{};
    uint64_t last_used_seq = 0;
  };

  // ---------------------------------------------------------------------------------------
  // Device capability probing
  // ---------------------------------------------------------------------------------------
  void ProbeFormats() {
    const auto& ifn = vk_dev_->vulkan_instance()->functions();
    const VkPhysicalDevice phys = vk_dev_->physical_device();
    auto features_of = [&](VkFormat f) {
      VkFormatProperties p{};
      ifn.vkGetPhysicalDeviceFormatProperties(phys, f, &p);
      return p.optimalTilingFeatures;
    };
    VkPhysicalDeviceFeatures feats{};
    ifn.vkGetPhysicalDeviceFeatures(phys, &feats);
    const VkFormatFeatureFlags sampled =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    bc_supported_ = feats.textureCompressionBC &&
                    (features_of(VK_FORMAT_BC1_RGBA_UNORM_BLOCK) & sampled) == sampled &&
                    (features_of(VK_FORMAT_BC2_UNORM_BLOCK) & sampled) == sampled &&
                    (features_of(VK_FORMAT_BC3_UNORM_BLOCK) & sampled) == sampled;
    const VkFormatFeatureFlags ds_feat = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                         VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    depth_format_ = ((features_of(VK_FORMAT_D24_UNORM_S8_UINT) & ds_feat) == ds_feat)
                        ? VK_FORMAT_D24_UNORM_S8_UINT
                        : VK_FORMAT_D32_SFLOAT_S8_UINT;
  }

  // ---------------------------------------------------------------------------------------
  // Static object creation
  // ---------------------------------------------------------------------------------------
  bool CreateRenderPasses() {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    for (int with_depth = 0; with_depth < 2; ++with_depth) {
      std::array<VkAttachmentDescription, 2> atts{};
      atts[0].format = kColorFormat;
      atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
      atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      atts[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
      atts[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
      atts[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      atts[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      atts[1] = atts[0];
      atts[1].format = depth_format_;
      atts[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      atts[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
      atts[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
      atts[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

      const VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
      const VkAttachmentReference depth_ref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
      VkSubpassDescription subpass{};
      subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
      subpass.colorAttachmentCount = 1;
      subpass.pColorAttachments = &color_ref;
      subpass.pDepthStencilAttachment = with_depth ? &depth_ref : nullptr;

      const VkPipelineStageFlags stages =
          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
          (with_depth ? (VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                         VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT)
                      : 0);
      const VkAccessFlags access =
          VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
          (with_depth ? (VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
                      : 0);
      std::array<VkSubpassDependency, 2> deps{};
      deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
      deps[0].dstSubpass = 0;
      deps[0].srcStageMask = stages | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
      deps[0].dstStageMask = stages;
      deps[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | access;
      deps[0].dstAccessMask = access;
      deps[1].srcSubpass = 0;
      deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
      deps[1].srcStageMask = stages;
      deps[1].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
      deps[1].srcAccessMask = access;
      deps[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;

      VkRenderPassCreateInfo rp_ci{};
      rp_ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
      rp_ci.attachmentCount = with_depth ? 2 : 1;
      rp_ci.pAttachments = atts.data();
      rp_ci.subpassCount = 1;
      rp_ci.pSubpasses = &subpass;
      rp_ci.dependencyCount = static_cast<uint32_t>(deps.size());
      rp_ci.pDependencies = deps.data();
      VkRenderPass& out = with_depth ? depth_render_pass_ : color_render_pass_;
      if (dfn.vkCreateRenderPass(dev, &rp_ci, nullptr, &out) != VK_SUCCESS) return false;
    }
    return true;
  }

  bool CreateDescriptorObjects() {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    // Set 0: binding 0 = DrawUniforms, 1..3 = tex0..tex2, 4 = sampler (matches vulkan_shaders.h).
    std::array<VkDescriptorSetLayoutBinding, 5> bindings{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (uint32_t i = 0; i < 3; ++i) {
      bindings[1 + i] = {1 + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
                         nullptr};
    }
    bindings[4] = {4, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dsl_ci{};
    dsl_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl_ci.bindingCount = static_cast<uint32_t>(bindings.size());
    dsl_ci.pBindings = bindings.data();
    if (dfn.vkCreateDescriptorSetLayout(dev, &dsl_ci, nullptr, &desc_layout_) != VK_SUCCESS) {
      return false;
    }

    VkPipelineLayoutCreateInfo pl_ci{};
    pl_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl_ci.setLayoutCount = 1;
    pl_ci.pSetLayouts = &desc_layout_;
    if (dfn.vkCreatePipelineLayout(dev, &pl_ci, nullptr, &pipeline_layout_) != VK_SUCCESS) {
      return false;
    }

    const std::array<VkDescriptorPoolSize, 3> sizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kMaxDescriptorSets},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxDescriptorSets * 3},
        {VK_DESCRIPTOR_TYPE_SAMPLER, kMaxDescriptorSets},
    }};
    VkDescriptorPoolCreateInfo dp_ci{};
    dp_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dp_ci.maxSets = kMaxDescriptorSets;
    dp_ci.poolSizeCount = static_cast<uint32_t>(sizes.size());
    dp_ci.pPoolSizes = sizes.data();
    return dfn.vkCreateDescriptorPool(dev, &dp_ci, nullptr, &desc_pool_) == VK_SUCCESS;
  }

  bool CreateShaderModules() {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    for (size_t i = 0; i < vulkan::kSpirvModuleCount; ++i) {
      const auto& m = vulkan::kSpirvModules[i];
      if (!m.words || m.word_count < 5 || m.words[0] != 0x07230203u) {
        REXLOG_ERROR("T33 Vulkan: SPIR-V module {} is malformed", m.name);
        return false;
      }
      VkShaderModuleCreateInfo ci{};
      ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
      ci.codeSize = m.word_count * sizeof(uint32_t);
      ci.pCode = m.words;
      if (dfn.vkCreateShaderModule(dev, &ci, nullptr, &shader_modules_[i]) != VK_SUCCESS) {
        REXLOG_ERROR("T33 Vulkan: vkCreateShaderModule failed for {}", m.name);
        return false;
      }
    }
    return true;
  }

  // 1x1 transparent "null" texture (D3D12 null SRV semantics) and the 256x1 PWL gamma LUT.
  bool CreateStaticTextures() {
    const auto& dfn = vk_dev_->functions();
    if (!CreateImage2D(1, 1, 1, VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, kIdentityMapping, null_tex_)) {
      return false;
    }
    TransitionImage(null_tex_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearColorValue zero{};
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    dfn.vkCmdClearColorImage(cmd_buf_, null_tex_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &zero, 1, &range);
    TransitionImage(null_tex_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    if (!CreateImage2D(256, 1, 1, VK_FORMAT_R8_UNORM,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, kIdentityMapping, gamma_lut_)) {
      return false;
    }
    const auto lut = BuildXbox360DefaultGammaLut();
    VkDeviceSize off = 0;
    if (!RingAlloc(lut.size(), 16, off)) return false;
    std::memcpy(ring_mapped_ + off, lut.data(), lut.size());
    TransitionImage(gamma_lut_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy{};
    copy.bufferOffset = off;
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {256, 1, 1};
    dfn.vkCmdCopyBufferToImage(cmd_buf_, ring_, gamma_lut_.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    TransitionImage(gamma_lut_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
  }

  VkPipelineShaderStageCreateInfo ShaderStage(size_t module_index, VkShaderStageFlagBits stage) {
    VkPipelineShaderStageCreateInfo s{};
    s.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    s.stage = stage;
    s.module = shader_modules_[module_index];
    s.pName = vulkan::kSpirvModules[module_index].entry;
    return s;
  }

  bool CreatePresentPipeline() {
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{
        ShaderStage(vulkan::kSpirvPresentVsIndex, VK_SHADER_STAGE_VERTEX_BIT),
        ShaderStage(vulkan::kSpirvPresentPsIndex, VK_SHADER_STAGE_FRAGMENT_BIT)};
    present_pipeline_ =
        BuildPipeline(stages, /*vertex_input=*/false, /*blend=*/nullptr, /*depth=*/nullptr,
                      color_render_pass_);
    return present_pipeline_ != VK_NULL_HANDLE;
  }

  // ---------------------------------------------------------------------------------------
  // Pipelines / samplers
  // ---------------------------------------------------------------------------------------
  struct BlendDesc {
    DecodedBlendState state;
  };

  VkPipeline BuildPipeline(const std::array<VkPipelineShaderStageCreateInfo, 2>& stages,
                           bool vertex_input, const DecodedBlendState* blend,
                           const DecodedDepthState* depth, VkRenderPass render_pass) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();

    const VkVertexInputBindingDescription binding{0, sizeof(HostVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> attrs{{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(HostVertex, pos)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(HostVertex, col)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(HostVertex, uv)},
    }};
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    if (vertex_input) {
      vi.vertexBindingDescriptionCount = 1;
      vi.pVertexBindingDescriptions = &binding;
      vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
      vi.pVertexAttributeDescriptions = attrs.data();
    }
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vps{};
    vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    rs.depthClampEnable = vk_dev_->properties().depthClamp ? VK_TRUE : VK_FALSE;  // D3D: clip off
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo dss{};
    dss.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    if (depth) {
      dss.depthTestEnable = depth->z_enable ? VK_TRUE : VK_FALSE;
      dss.depthWriteEnable = depth->z_write ? VK_TRUE : VK_FALSE;
      dss.depthCompareOp = MapVkCompareOp(depth->z_func);
    }

    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (blend) {
      att.blendEnable = blend->blend_enable ? VK_TRUE : VK_FALSE;
      att.srcColorBlendFactor = MapVkBlendFactor(blend->c_src, false);
      att.dstColorBlendFactor = MapVkBlendFactor(blend->c_dst, false);
      att.colorBlendOp = MapVkBlendOp(blend->c_op);
      att.srcAlphaBlendFactor = MapVkBlendFactor(blend->a_src, true);
      att.dstAlphaBlendFactor = MapVkBlendFactor(blend->a_dst, true);
      att.alphaBlendOp = MapVkBlendOp(blend->a_op);
    }
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &att;

    const std::array<VkDynamicState, 2> dyn{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = static_cast<uint32_t>(dyn.size());
    ds.pDynamicStates = dyn.data();

    VkGraphicsPipelineCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    ci.stageCount = static_cast<uint32_t>(stages.size());
    ci.pStages = stages.data();
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vps;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pDepthStencilState = &dss;
    ci.pColorBlendState = &cb;
    ci.pDynamicState = &ds;
    ci.layout = pipeline_layout_;
    ci.renderPass = render_pass;
    ci.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (dfn.vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline) !=
        VK_SUCCESS) {
      return VK_NULL_HANDLE;
    }
    return pipeline;
  }

  VkPipeline GetOrCreatePipeline(ShaderId vs, ShaderId ps, uint32_t blend0, uint32_t depth_ctrl,
                                 bool has_depth) {
    const VulkanPipelineKey key = MakeVulkanPipelineKey(vs, ps, blend0, depth_ctrl, has_depth);
    if (auto it = pipelines_.find(key); it != pipelines_.end()) return it->second;

    const auto* vs_mod = vulkan::FindSpirvModule(vs);
    const auto* ps_mod = vulkan::FindSpirvModule(ps);
    if (!vs_mod || !ps_mod || !vs_mod->vertex || ps_mod->vertex) return VK_NULL_HANDLE;
    const size_t vs_idx = static_cast<size_t>(vs_mod - vulkan::kSpirvModules);
    const size_t ps_idx = static_cast<size_t>(ps_mod - vulkan::kSpirvModules);
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{
        ShaderStage(vs_idx, VK_SHADER_STAGE_VERTEX_BIT),
        ShaderStage(ps_idx, VK_SHADER_STAGE_FRAGMENT_BIT)};
    const DecodedBlendState bs = DecodeBlendState(blend0);
    const DecodedDepthState dsd = DecodeDepthState(depth_ctrl);
    const VkPipeline pipeline = BuildPipeline(stages, true, &bs, has_depth ? &dsd : nullptr,
                                              has_depth ? depth_render_pass_ : color_render_pass_);
    if (pipeline == VK_NULL_HANDLE) {
      REXLOG_ERROR("T33 Vulkan: vkCreateGraphicsPipelines failed vs={} ps={} blend={:08X}",
                   ShaderName(vs), ShaderName(ps), blend0);
      return VK_NULL_HANDLE;
    }
    pipelines_.emplace(key, pipeline);
    return pipeline;
  }

  VkSampler GetOrCreateSampler(const VulkanSamplerKey& key) {
    if (auto it = samplers_.find(key); it != samplers_.end()) return it->second;
    VkSamplerCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    ci.minFilter = (key.min_filter == 0) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    ci.magFilter = (key.mag_filter == 0) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    ci.mipmapMode = (key.mip_filter == 1) ? VK_SAMPLER_MIPMAP_MODE_LINEAR
                                          : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    const bool mirror_clamp = vk_dev_->properties().samplerMirrorClampToEdge;
    ci.addressModeU = MapVkAddressMode(key.clamp_x, mirror_clamp);
    ci.addressModeV = MapVkAddressMode(key.clamp_y, mirror_clamp);
    ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.mipLodBias = float(key.lod_bias_q) / 32.0f;
    ci.maxAnisotropy = 1.0f;
    ci.minLod = float(key.mip_min);
    ci.maxLod = float(key.mip_max);
    ci.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VkSampler sampler = VK_NULL_HANDLE;
    if (vk_dev_->functions().vkCreateSampler(vk_dev_->device(), &ci, nullptr, &sampler) !=
        VK_SUCCESS) {
      return default_sampler_;
    }
    if (default_sampler_ == VK_NULL_HANDLE) default_sampler_ = sampler;
    samplers_.emplace(key, sampler);
    return sampler;
  }

  VkDescriptorSet AllocateDescriptorSet(VkDeviceSize ubo_offset, VkDeviceSize ubo_range,
                                        const std::array<VkImageView, 3>& views,
                                        VkSampler sampler) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = desc_pool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &desc_layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (dfn.vkAllocateDescriptorSets(dev, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
    ++descriptor_sets_used_;

    const VkDescriptorBufferInfo bi{ring_, ubo_offset, ubo_range};
    std::array<VkDescriptorImageInfo, 3> ii{};
    for (size_t i = 0; i < 3; ++i) {
      ii[i] = {VK_NULL_HANDLE, views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }
    const VkDescriptorImageInfo si{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    std::array<VkWriteDescriptorSet, 5> w{};
    for (auto& x : w) {
      x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      x.dstSet = set;
      x.descriptorCount = 1;
    }
    w[0].dstBinding = 0;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    w[0].pBufferInfo = &bi;
    for (uint32_t i = 0; i < 3; ++i) {
      w[1 + i].dstBinding = 1 + i;
      w[1 + i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      w[1 + i].pImageInfo = &ii[i];
    }
    w[4].dstBinding = 4;
    w[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    w[4].pImageInfo = &si;
    dfn.vkUpdateDescriptorSets(dev, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    return set;
  }

  // ---------------------------------------------------------------------------------------
  // Viewport / scissor / clears (T27 target scaling, identical rules to D3D12)
  // ---------------------------------------------------------------------------------------
  bool ComputeViewportScissor(const GpuRt& rt, const DrawCmd& cmd, VkViewport& vp,
                              VkRect2D& scissor) const {
    int32_t sl, st, sr, sb;
    if (rt.is_main && !active_tv_.IsNative720p()) {
      const PhysicalViewport pv = ScaleLogicalViewport(active_tv_, cmd.vp_x, cmd.vp_y, cmd.vp_w,
                                                       cmd.vp_h, rt.phys_w, rt.phys_h);
      vp.x = pv.x;
      vp.y = pv.y;
      vp.width = pv.w;
      vp.height = pv.h;
      sl = pv.scissor_left;
      st = pv.scissor_top;
      sr = pv.scissor_right;
      sb = pv.scissor_bottom;
    } else {
      const uint32_t w = cmd.vp_w ? cmd.vp_w : rt.phys_w;
      const uint32_t h = cmd.vp_h ? cmd.vp_h : rt.phys_h;
      vp.x = static_cast<float>(cmd.vp_x);
      vp.y = static_cast<float>(cmd.vp_y);
      vp.width = static_cast<float>(w);
      vp.height = static_cast<float>(h);
      sl = static_cast<int32_t>(cmd.vp_x);
      st = static_cast<int32_t>(cmd.vp_y);
      sr = static_cast<int32_t>(std::min<uint32_t>(rt.phys_w, cmd.vp_x + w));
      sb = static_cast<int32_t>(std::min<uint32_t>(rt.phys_h, cmd.vp_y + h));
    }
    vp.minDepth = std::clamp(cmd.vp_minz, 0.0f, 1.0f);
    vp.maxDepth = std::clamp(cmd.vp_maxz, 0.0f, 1.0f);
    sl = std::clamp<int32_t>(sl, 0, int32_t(rt.phys_w));
    st = std::clamp<int32_t>(st, 0, int32_t(rt.phys_h));
    sr = std::clamp<int32_t>(sr, sl, int32_t(rt.phys_w));
    sb = std::clamp<int32_t>(sb, st, int32_t(rt.phys_h));
    if (!(vp.width > 0.0f) || !(vp.height > 0.0f) || sr <= sl || sb <= st) return false;
    scissor.offset = {sl, st};
    scissor.extent = {static_cast<uint32_t>(sr - sl), static_cast<uint32_t>(sb - st)};
    return true;
  }

  // Rect clear of colour (colour != nullptr) and/or depth/stencil inside the colour target's
  // render pass (vkCmdClearAttachments), rect = logical [x0,y0,x1,y1] of the target.
  void ClearRectAttachments(GpuRt& color, GpuRt* depth, const std::array<int32_t, 4>& rect,
                            const std::array<float, 4>* color_value, VkImageAspectFlags depth_aspect,
                            float depth_value, uint32_t stencil_value) {
    int32_t x0, y0, x1, y1;
    const GpuRt& ref = (color_value || !depth) ? color : *depth;
    if (ref.is_main && !active_tv_.IsNative720p() && ref.desc.width && ref.desc.height) {
      const double sx = double(ref.phys_w) / double(ref.desc.width);
      const double sy = double(ref.phys_h) / double(ref.desc.height);
      x0 = std::clamp<int32_t>(int32_t(std::llround(double(rect[0]) * sx)), 0, int32_t(ref.phys_w));
      y0 = std::clamp<int32_t>(int32_t(std::llround(double(rect[1]) * sy)), 0, int32_t(ref.phys_h));
      x1 = std::clamp<int32_t>(int32_t(std::llround(double(rect[2]) * sx)), x0, int32_t(ref.phys_w));
      y1 = std::clamp<int32_t>(int32_t(std::llround(double(rect[3]) * sy)), y0, int32_t(ref.phys_h));
    } else {
      x0 = std::clamp<int32_t>(rect[0], 0, int32_t(ref.phys_w));
      y0 = std::clamp<int32_t>(rect[1], 0, int32_t(ref.phys_h));
      x1 = std::clamp<int32_t>(rect[2], x0, int32_t(ref.phys_w));
      y1 = std::clamp<int32_t>(rect[3], y0, int32_t(ref.phys_h));
    }
    if (x0 >= x1 || y0 >= y1) return;

    TransitionImage(color.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (depth) TransitionImage(depth->img, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    BeginPass(color, depth);

    std::array<VkClearAttachment, 2> clears{};
    uint32_t count = 0;
    if (color_value) {
      clears[count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      clears[count].colorAttachment = 0;
      std::memcpy(clears[count].clearValue.color.float32, color_value->data(), 16);
      ++count;
    }
    if (depth && depth_aspect) {
      clears[count].aspectMask = depth_aspect;
      clears[count].clearValue.depthStencil = {depth_value, stencil_value};
      ++count;
    }
    VkClearRect cr{};
    cr.rect.offset = {x0, y0};
    cr.rect.extent = {static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0)};
    cr.layerCount = 1;
    vk_dev_->functions().vkCmdClearAttachments(cmd_buf_, count, clears.data(), 1, &cr);
  }

  // ---------------------------------------------------------------------------------------
  // Render targets / present resources
  // ---------------------------------------------------------------------------------------
  bool InitRtResources(GpuRt& rt, bool clear_initial) {
    const bool is_depth = (rt.desc.role == RtRole::kDepthSurface);
    const VkFormat fmt = is_depth ? depth_format_ : kColorFormat;
    const VkImageUsageFlags usage =
        is_depth ? (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
                 : (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const VkImageAspectFlags aspect =
        is_depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                 : VK_IMAGE_ASPECT_COLOR_BIT;
    if (!CreateImage2D(rt.phys_w, rt.phys_h, 1, fmt, usage, aspect, kIdentityMapping, rt.img)) {
      REXLOG_ERROR("T33 Vulkan: failed to create RT {} ({}x{})", rt.desc.id, rt.phys_w, rt.phys_h);
      return false;
    }
    if (clear_initial) {
      EnsureCmdOpen();
      TransitionImage(rt.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      const VkImageSubresourceRange range{aspect, 0, 1, 0, 1};
      if (is_depth) {
        const VkClearDepthStencilValue cdv{1.0f, 0};
        pfn_cmd_clear_depth_stencil_(cmd_buf_, rt.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                     &cdv, 1, &range);
      } else {
        const VkClearColorValue ccv{};
        vk_dev_->functions().vkCmdClearColorImage(
            cmd_buf_, rt.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &ccv, 1, &range);
      }
    }
    return true;
  }

  void OnRtDestroyUnlocked(uint64_t rt_id) {
    auto it = rts_.find(rt_id);
    if (it == rts_.end()) return;
    if (pass_active_ && (active_color_id_ == rt_id || active_depth_id_ == rt_id)) EndPass();
    PurgeFramebuffers(rt_id);
    deferred_images_.push_back(it->second.img);
    rts_.erase(it);
  }

  void EnsureMainRtSizesLocked(const TargetViewport& tv) {
    if (tv == active_tv_) return;
    bool need_resize = false;
    for (const auto& [id, rt] : rts_) {
      (void)id;
      if (!rt.is_main) continue;
      const uint32_t want_w = tv.IsNative720p() ? rt.desc.width : tv.vp_w;
      const uint32_t want_h = tv.IsNative720p() ? rt.desc.height : tv.vp_h;
      if (rt.phys_w != want_w || rt.phys_h != want_h) {
        need_resize = true;
        break;
      }
    }
    active_tv_ = tv;
    if (!need_resize) return;
    FlushAndWait();
    for (auto& [id, rt] : rts_) {
      if (!rt.is_main) continue;
      const uint32_t want_w = tv.IsNative720p() ? rt.desc.width : tv.vp_w;
      const uint32_t want_h = tv.IsNative720p() ? rt.desc.height : tv.vp_h;
      if (rt.phys_w == want_w && rt.phys_h == want_h) continue;
      PurgeFramebuffers(id);
      deferred_images_.push_back(rt.img);
      rt.img = GpuImage{};
      rt.phys_w = want_w;
      rt.phys_h = want_h;
      EnsureCmdOpen();
      InitRtResources(rt, /*clear_initial=*/true);
    }
  }

  bool EnsurePresentResources(const TargetViewport& tv) {
    if (shadow_output_.image != VK_NULL_HANDLE && shadow_output_w_ == tv.output_w &&
        shadow_output_h_ == tv.output_h) {
      return true;
    }
    FlushAndWait();
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (shadow_output_fb_) {
      dfn.vkDestroyFramebuffer(dev, shadow_output_fb_, nullptr);
      shadow_output_fb_ = VK_NULL_HANDLE;
    }
    DestroyImageNow(shadow_output_);
    DestroyBufferNow(readback_, readback_mem_, readback_mapped_);
    shadow_output_w_ = tv.output_w;
    shadow_output_h_ = tv.output_h;
    if (!CreateImage2D(tv.output_w, tv.output_h, 1, kColorFormat,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, kIdentityMapping, shadow_output_)) {
      return false;
    }
    VkFramebufferCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fci.renderPass = color_render_pass_;
    fci.attachmentCount = 1;
    fci.pAttachments = &shadow_output_.view;
    fci.width = tv.output_w;
    fci.height = tv.output_h;
    fci.layers = 1;
    if (dfn.vkCreateFramebuffer(dev, &fci, nullptr, &shadow_output_fb_) != VK_SUCCESS) return false;
    const uint32_t host_mem = vk_dev_->memory_types().host_visible &
                              vk_dev_->memory_types().host_coherent;
    void* mapped = nullptr;
    if (!CreateBuffer(VkDeviceSize(tv.output_w) * tv.output_h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      host_mem, readback_, readback_mem_, &mapped)) {
      return false;
    }
    readback_mapped_ = static_cast<const uint8_t*>(mapped);
    return true;
  }

  // ---------------------------------------------------------------------------------------
  // Render pass / framebuffer management
  // ---------------------------------------------------------------------------------------
  VkFramebuffer GetOrCreateFramebuffer(GpuRt& color, GpuRt* depth) {
    const FbKey key{color.desc.id, depth ? depth->desc.id : 0};
    if (auto it = framebuffers_.find(key); it != framebuffers_.end()) return it->second;
    const std::array<VkImageView, 2> views{color.img.view, depth ? depth->img.view : VK_NULL_HANDLE};
    VkFramebufferCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fci.renderPass = depth ? depth_render_pass_ : color_render_pass_;
    fci.attachmentCount = depth ? 2 : 1;
    fci.pAttachments = views.data();
    fci.width = depth ? std::min(color.phys_w, depth->phys_w) : color.phys_w;
    fci.height = depth ? std::min(color.phys_h, depth->phys_h) : color.phys_h;
    fci.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    if (vk_dev_->functions().vkCreateFramebuffer(vk_dev_->device(), &fci, nullptr, &fb) !=
        VK_SUCCESS) {
      return VK_NULL_HANDLE;
    }
    framebuffers_.emplace(key, fb);
    return fb;
  }

  void PurgeFramebuffers(uint64_t rt_id) {
    for (auto it = framebuffers_.begin(); it != framebuffers_.end();) {
      if (it->first.color == rt_id || it->first.depth == rt_id) {
        deferred_fbs_.push_back(it->second);
        it = framebuffers_.erase(it);
      } else {
        ++it;
      }
    }
  }

  void BeginPass(GpuRt& color, GpuRt* depth) {
    const VkFramebuffer fb = GetOrCreateFramebuffer(color, depth);
    if (fb == VK_NULL_HANDLE) return;
    BeginPassRaw(depth ? depth_render_pass_ : color_render_pass_, fb,
                 depth ? std::min(color.phys_w, depth->phys_w) : color.phys_w,
                 depth ? std::min(color.phys_h, depth->phys_h) : color.phys_h, color.desc.id,
                 depth ? depth->desc.id : 0);
  }

  void BeginPassRaw(VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h, uint64_t color_id,
                    uint64_t depth_id) {
    if (pass_active_ && active_fb_ == fb && active_rp_ == rp) return;
    EndPass();
    VkRenderPassBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    bi.renderPass = rp;
    bi.framebuffer = fb;
    bi.renderArea = {{0, 0}, {w, h}};
    vk_dev_->functions().vkCmdBeginRenderPass(cmd_buf_, &bi, VK_SUBPASS_CONTENTS_INLINE);
    pass_active_ = true;
    active_fb_ = fb;
    active_rp_ = rp;
    active_color_id_ = color_id;
    active_depth_id_ = depth_id;
  }

  void EndPass() {
    if (!pass_active_) return;
    vk_dev_->functions().vkCmdEndRenderPass(cmd_buf_);
    pass_active_ = false;
    active_fb_ = VK_NULL_HANDLE;
    active_rp_ = VK_NULL_HANDLE;
    active_color_id_ = active_depth_id_ = 0;
  }

  // ---------------------------------------------------------------------------------------
  // Vulkan object helpers
  // ---------------------------------------------------------------------------------------
  uint32_t FindMemoryType(uint32_t type_bits, uint32_t preferred_mask) const {
    uint32_t mask = type_bits & preferred_mask;
    if (!mask) mask = type_bits;
    for (uint32_t i = 0; i < 32; ++i) {
      if (mask & (1u << i)) return i;
    }
    return UINT32_MAX;
  }

  bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, uint32_t mem_mask,
                    VkBuffer& out_buf, VkDeviceMemory& out_mem, void** out_map) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (dfn.vkCreateBuffer(dev, &bci, nullptr, &out_buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    dfn.vkGetBufferMemoryRequirements(dev, out_buf, &req);
    const uint32_t type_idx = FindMemoryType(req.memoryTypeBits, mem_mask);
    if (type_idx == UINT32_MAX) return false;
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = type_idx;
    if (dfn.vkAllocateMemory(dev, &mai, nullptr, &out_mem) != VK_SUCCESS) return false;
    if (dfn.vkBindBufferMemory(dev, out_buf, out_mem, 0) != VK_SUCCESS) return false;
    if (out_map && dfn.vkMapMemory(dev, out_mem, 0, size, 0, out_map) != VK_SUCCESS) return false;
    return true;
  }

  bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, uint32_t mem_mask,
                    VkBuffer& out_buf, uint8_t** out_mapped) {
    void* mapped = nullptr;
    if (!CreateBuffer(size, usage, mem_mask, out_buf, ring_mem_, &mapped)) return false;
    *out_mapped = static_cast<uint8_t*>(mapped);
    return true;
  }

  void DestroyBufferNow(VkBuffer& buf, VkDeviceMemory& mem, const uint8_t*& mapped) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (mapped && mem) dfn.vkUnmapMemory(dev, mem);
    mapped = nullptr;
    if (buf) { dfn.vkDestroyBuffer(dev, buf, nullptr); buf = VK_NULL_HANDLE; }
    if (mem) { dfn.vkFreeMemory(dev, mem, nullptr); mem = VK_NULL_HANDLE; }
  }

  bool CreateImage2D(uint32_t w, uint32_t h, uint32_t mips, VkFormat fmt, VkImageUsageFlags usage,
                     VkImageAspectFlags aspect, VkComponentMapping mapping, GpuImage& out) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    out = GpuImage{};
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = mips;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (dfn.vkCreateImage(dev, &ici, nullptr, &out.image) != VK_SUCCESS) {
      out = GpuImage{};
      return false;
    }
    VkMemoryRequirements req{};
    dfn.vkGetImageMemoryRequirements(dev, out.image, &req);
    const uint32_t type_idx = FindMemoryType(req.memoryTypeBits, vk_dev_->memory_types().device_local);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = type_idx;
    if (type_idx == UINT32_MAX ||
        dfn.vkAllocateMemory(dev, &mai, nullptr, &out.memory) != VK_SUCCESS ||
        dfn.vkBindImageMemory(dev, out.image, out.memory, 0) != VK_SUCCESS) {
      DestroyImageNow(out);
      return false;
    }
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = out.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.components = mapping;
    vci.subresourceRange = {aspect, 0, mips, 0, 1};
    if (dfn.vkCreateImageView(dev, &vci, nullptr, &out.view) != VK_SUCCESS) {
      DestroyImageNow(out);
      return false;
    }
    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    out.aspect = aspect;
    out.mips = mips;
    return true;
  }

  void DestroyImageNow(GpuImage& img) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (img.view) dfn.vkDestroyImageView(dev, img.view, nullptr);
    if (img.image) dfn.vkDestroyImage(dev, img.image, nullptr);
    if (img.memory) dfn.vkFreeMemory(dev, img.memory, nullptr);
    img = GpuImage{};
  }

  // Layout transition with a full memory dependency (also orders consecutive transfer writes).
  // Ends the active render pass first: barriers/copies are illegal inside it.
  void TransitionImage(GpuImage& img, VkImageLayout new_layout) {
    const bool same_layout_is_safe = img.layout == new_layout &&
                                     (new_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ||
                                      new_layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
                                      new_layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL ||
                                      new_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    if (same_layout_is_safe) return;
    EndPass();
    EnsureCmdOpen();
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = img.layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image;
    b.subresourceRange = {img.aspect, 0, img.mips, 0, 1};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vk_dev_->functions().vkCmdPipelineBarrier(cmd_buf_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                                              nullptr, 1, &b);
    img.layout = new_layout;
  }

  void EnsureCmdOpen() {
    if (cmd_open_) return;
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_dev_->functions().vkBeginCommandBuffer(cmd_buf_, &bi);
    cmd_open_ = true;
  }

  bool RingAlloc(size_t size, size_t align, VkDeviceSize& out_offset) {
    if (size > kRingSize) return false;
    size_t aligned = (ring_offset_ + align - 1) & ~(align - 1);
    if (aligned + size > kRingSize) {
      FlushAndWait();
      aligned = 0;
    }
    ring_offset_ = aligned + size;
    out_offset = aligned;
    return true;
  }

  // Submits the recorded work, waits for it, then recycles every per-flush resource.
  void FlushAndWait() {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (cmd_open_) {
      EndPass();
      dfn.vkEndCommandBuffer(cmd_buf_);
      cmd_open_ = false;
      dfn.vkResetFences(dev, 1, &fence_);
      VkSubmitInfo si{};
      si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
      si.commandBufferCount = 1;
      si.pCommandBuffers = &cmd_buf_;
      VkResult submitted;
      {
        auto queue_acq = vk_dev_->AcquireQueue(vk_dev_->queue_family_graphics_compute(), 0);
        submitted = dfn.vkQueueSubmit(queue_acq.queue(), 1, &si, fence_);
      }
      const VkResult waited = dfn.vkWaitForFences(dev, 1, &fence_, VK_TRUE, UINT64_MAX);
      if ((submitted != VK_SUCCESS || waited != VK_SUCCESS) &&
          !std::exchange(device_error_logged_, true)) {
        REXLOG_ERROR("PvZ layer render: Vulkan stopped drawing (submit {}, wait {})",
                     int(submitted), int(waited));
      }
      pfn_reset_cmd_buf_(cmd_buf_, 0);
    }
    ring_offset_ = 0;
    if (desc_pool_ && descriptor_sets_used_) {
      dfn.vkResetDescriptorPool(dev, desc_pool_, 0);
    }
    descriptor_sets_used_ = 0;
    ReleaseDeferred();
  }

  void ReleaseDeferred() {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    for (auto& img : deferred_images_) DestroyImageNow(img);
    deferred_images_.clear();
    for (VkFramebuffer fb : deferred_fbs_) dfn.vkDestroyFramebuffer(dev, fb, nullptr);
    deferred_fbs_.clear();
  }

  // ---------------------------------------------------------------------------------------
  // Guest textures
  // ---------------------------------------------------------------------------------------
  const GpuTexture* GetOrUploadTexture(const TextureBinding& tb) {
    if (!tb.valid || tb.mips.empty() || tb.width == 0 || tb.height == 0) return nullptr;
    if (auto it = tex_cache_.find(tb.content_key); it != tex_cache_.end()) {
      it->second.last_used_seq = draw_seq_;
      return &it->second;
    }
    if (tex_cache_.size() >= kMaxCachedTextures) EvictOldTextures(256);

    const uint32_t fmt = tb.format;
    VkFormat vk_fmt = VK_FORMAT_R8G8B8A8_UNORM;
    bool hw_bc = false;
    bool fallback_rgba8 = false;
    bool single_ch = false;
    uint32_t block = 1, bpb = 4;
    if (fmt == 18 || fmt == 19 || fmt == 20) {
      if (bc_supported_ && (tb.width % 4) == 0 && (tb.height % 4) == 0) {
        hw_bc = true;
        block = 4;
        bpb = (fmt == 18) ? 8 : 16;
        vk_fmt = (fmt == 18) ? VK_FORMAT_BC1_RGBA_UNORM_BLOCK
                             : (fmt == 19 ? VK_FORMAT_BC2_UNORM_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK);
      } else {
        fallback_rgba8 = true;
      }
    } else if (fmt == 2 || fmt == 8 || fmt == 9) {
      vk_fmt = VK_FORMAT_R8_UNORM;
      single_ch = true;
      bpb = 1;
    } else if (fmt == 3) {
      vk_fmt = VK_FORMAT_R8G8_UNORM;
      bpb = 2;
    } else if (fmt == 6 || fmt == 7 || fmt == 16 || fmt == 25) {
      vk_fmt = VK_FORMAT_R8G8B8A8_UNORM;
      bpb = 4;
    } else {
      fallback_rgba8 = true;
    }

    uint32_t max_levels = 1;
    for (uint32_t d = std::max(tb.width, tb.height); d > 1; d >>= 1) ++max_levels;
    const uint32_t mip_count =
        std::min<uint32_t>(static_cast<uint32_t>(tb.mips.size()), max_levels);

    GpuTexture tex{};
    if (!CreateImage2D(tb.width, tb.height, mip_count, vk_fmt,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT,
                       fallback_rgba8 ? kIdentityMapping : BuildVkSwizzle(tb.swizzle, single_ch),
                       tex.img)) {
      REXLOG_ERROR("T33 Vulkan: failed to create texture {}x{} fmt={}", tb.width, tb.height, fmt);
      return nullptr;
    }

    TransitionImage(tex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);  // also ends the render pass
    std::vector<uint8_t> temp;
    for (uint32_t m = 0; m < mip_count; ++m) {
      const auto& mip = tb.mips[m];
      const uint32_t lvl_w = std::max(1u, tb.width >> m);
      const uint32_t lvl_h = std::max(1u, tb.height >> m);
      if (!mip.data || mip.width != lvl_w || mip.height != lvl_h) continue;  // keep level undefined
      temp.assign(mip.data, mip.data + mip.size);
      ApplyEndianSwap(temp, tb.endian);
      if (fallback_rgba8) temp = DecodeFallbackToRgba8(temp, mip.width, mip.height, fmt, tb.swizzle);

      const uint32_t bx = (mip.width + block - 1) / block;
      const uint32_t by = (mip.height + block - 1) / block;
      const size_t level_bytes = size_t(bx) * by * bpb;
      VkDeviceSize off = 0;
      if (!RingAlloc(level_bytes, 16, off)) continue;
      uint8_t* dst = ring_mapped_ + off;
      std::memset(dst, 0, level_bytes);
      std::memcpy(dst, temp.data(), std::min(level_bytes, temp.size()));

      TransitionImage(tex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkBufferImageCopy copy{};
      copy.bufferOffset = off;
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
      copy.imageExtent = {mip.width, mip.height, 1};
      vk_dev_->functions().vkCmdCopyBufferToImage(cmd_buf_, ring_, tex.img.image,
                                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    }
    TransitionImage(tex.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    tex.last_used_seq = draw_seq_;
    return &tex_cache_.emplace(tb.content_key, tex).first->second;
  }

  // Evicts least recently used textures; textures used by the draw being recorded are pinned.
  void EvictOldTextures(size_t count) {
    std::vector<std::pair<uint64_t, uint64_t>> items;
    items.reserve(tex_cache_.size());
    for (const auto& [k, v] : tex_cache_) {
      if (v.last_used_seq != draw_seq_) items.emplace_back(v.last_used_seq, k);
    }
    std::sort(items.begin(), items.end());
    const size_t n = std::min(count, items.size());
    for (size_t i = 0; i < n; ++i) {
      auto it = tex_cache_.find(items[i].second);
      if (it == tex_cache_.end()) continue;
      deferred_images_.push_back(it->second.img);
      tex_cache_.erase(it);
    }
  }

  // ---------------------------------------------------------------------------------------
  // Teardown
  // ---------------------------------------------------------------------------------------
  void ShutdownLocked() {
    if (!vk_dev_ || !vk_dev_->device()) return;
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (cmd_open_) {
      EndPass();
      dfn.vkEndCommandBuffer(cmd_buf_);  // recorded but never submitted: dropped
      cmd_open_ = false;
    }
    if (pfn_device_wait_idle_) pfn_device_wait_idle_(dev);
    initialized_ = false;

    ReleaseDeferred();
    for (auto& [id, rt] : rts_) { (void)id; DestroyImageNow(rt.img); }
    rts_.clear();
    for (auto& [k, tex] : tex_cache_) { (void)k; DestroyImageNow(tex.img); }
    tex_cache_.clear();
    for (auto& [k, fb] : framebuffers_) { (void)k; dfn.vkDestroyFramebuffer(dev, fb, nullptr); }
    framebuffers_.clear();
    for (auto& [k, p] : pipelines_) { (void)k; dfn.vkDestroyPipeline(dev, p, nullptr); }
    pipelines_.clear();
    if (present_pipeline_) { dfn.vkDestroyPipeline(dev, present_pipeline_, nullptr); present_pipeline_ = VK_NULL_HANDLE; }
    for (auto& [k, s] : samplers_) { (void)k; dfn.vkDestroySampler(dev, s, nullptr); }
    samplers_.clear();
    default_sampler_ = VK_NULL_HANDLE;
    for (auto& m : shader_modules_) {
      if (m) { dfn.vkDestroyShaderModule(dev, m, nullptr); m = VK_NULL_HANDLE; }
    }
    if (shadow_output_fb_) { dfn.vkDestroyFramebuffer(dev, shadow_output_fb_, nullptr); shadow_output_fb_ = VK_NULL_HANDLE; }
    DestroyImageNow(shadow_output_);
    DestroyImageNow(null_tex_);
    DestroyImageNow(gamma_lut_);
    DestroyBufferNow(readback_, readback_mem_, readback_mapped_);
    {
      const uint8_t* mapped = ring_mapped_;
      DestroyBufferNow(ring_, ring_mem_, mapped);
      ring_mapped_ = nullptr;
    }
    if (desc_pool_) { dfn.vkDestroyDescriptorPool(dev, desc_pool_, nullptr); desc_pool_ = VK_NULL_HANDLE; }
    if (pipeline_layout_) { dfn.vkDestroyPipelineLayout(dev, pipeline_layout_, nullptr); pipeline_layout_ = VK_NULL_HANDLE; }
    if (desc_layout_) { dfn.vkDestroyDescriptorSetLayout(dev, desc_layout_, nullptr); desc_layout_ = VK_NULL_HANDLE; }
    if (color_render_pass_) { dfn.vkDestroyRenderPass(dev, color_render_pass_, nullptr); color_render_pass_ = VK_NULL_HANDLE; }
    if (depth_render_pass_) { dfn.vkDestroyRenderPass(dev, depth_render_pass_, nullptr); depth_render_pass_ = VK_NULL_HANDLE; }
    if (fence_) { dfn.vkDestroyFence(dev, fence_, nullptr); fence_ = VK_NULL_HANDLE; }
    if (cmd_pool_) { dfn.vkDestroyCommandPool(dev, cmd_pool_, nullptr); cmd_pool_ = VK_NULL_HANDLE; cmd_buf_ = VK_NULL_HANDLE; }
    descriptor_sets_used_ = 0;
    ring_offset_ = 0;
  }

  std::mutex mutex_;
  rex::ui::vulkan::VulkanProvider* provider_ = nullptr;
  rex::ui::vulkan::VulkanDevice* vk_dev_ = nullptr;
  bool inject_error_ = false;
  bool initialized_ = false;
  bool cmd_open_ = false;
  bool device_error_logged_ = false;
  bool has_presented_frame_ = false;
  bool bc_supported_ = false;
  VkFormat depth_format_ = VK_FORMAT_D24_UNORM_S8_UINT;

  VkCommandPool cmd_pool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_buf_ = VK_NULL_HANDLE;
  VkFence fence_ = VK_NULL_HANDLE;
  PFN_vkCmdCopyImage pfn_cmd_copy_image_ = nullptr;
  PFN_vkCmdClearDepthStencilImage pfn_cmd_clear_depth_stencil_ = nullptr;
  PFN_vkResetCommandBuffer pfn_reset_cmd_buf_ = nullptr;
  PFN_vkCmdBlitImage pfn_cmd_blit_image_ = nullptr;
  PFN_vkDeviceWaitIdle pfn_device_wait_idle_ = nullptr;

  // Upload / vertex / uniform ring (host visible, reset on FlushAndWait).
  VkBuffer ring_ = VK_NULL_HANDLE;
  VkDeviceMemory ring_mem_ = VK_NULL_HANDLE;
  uint8_t* ring_mapped_ = nullptr;
  size_t ring_offset_ = 0;
  VkDeviceSize ubo_align_ = 256;

  // Present read-back buffer (output_w x output_h RGBA8).
  VkBuffer readback_ = VK_NULL_HANDLE;
  VkDeviceMemory readback_mem_ = VK_NULL_HANDLE;
  const uint8_t* readback_mapped_ = nullptr;

  VkRenderPass color_render_pass_ = VK_NULL_HANDLE;
  VkRenderPass depth_render_pass_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout desc_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
  VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
  uint32_t descriptor_sets_used_ = 0;
  std::array<VkShaderModule, vulkan::kSpirvModuleCount> shader_modules_{};
  VkPipeline present_pipeline_ = VK_NULL_HANDLE;
  VkSampler default_sampler_ = VK_NULL_HANDLE;

  GpuImage null_tex_{};
  GpuImage gamma_lut_{};
  GpuImage shadow_output_{};
  VkFramebuffer shadow_output_fb_ = VK_NULL_HANDLE;
  uint32_t shadow_output_w_ = kLogicalScreenWidth;
  uint32_t shadow_output_h_ = kLogicalScreenHeight;
  TargetViewport active_tv_{};

  bool pass_active_ = false;
  VkFramebuffer active_fb_ = VK_NULL_HANDLE;
  VkRenderPass active_rp_ = VK_NULL_HANDLE;
  uint64_t active_color_id_ = 0;
  uint64_t active_depth_id_ = 0;
  uint64_t draw_seq_ = 0;

  std::unordered_map<uint64_t, GpuRt> rts_;
  std::unordered_map<uint64_t, GpuTexture> tex_cache_;
  std::unordered_map<VulkanPipelineKey, VkPipeline, VulkanPipelineKeyHash> pipelines_;
  std::unordered_map<VulkanSamplerKey, VkSampler, VulkanSamplerKeyHash> samplers_;
  std::unordered_map<FbKey, VkFramebuffer, FbKeyHash> framebuffers_;
  std::vector<GpuImage> deferred_images_;
  std::vector<VkFramebuffer> deferred_fbs_;
  std::vector<HostVertex> verts_scratch_;
};

}  // namespace

std::unique_ptr<ISeamSink> CreateVulkanBackend(rex::ui::GraphicsProvider* provider,
                                               bool inject_error) {
  auto* vk_provider = static_cast<rex::ui::vulkan::VulkanProvider*>(provider);
  auto backend = std::make_unique<VulkanBackend>(vk_provider, inject_error);
  if (!backend->Initialize()) return nullptr;
  return backend;
}

}  // namespace pvz::render

#endif  // !_WIN32
