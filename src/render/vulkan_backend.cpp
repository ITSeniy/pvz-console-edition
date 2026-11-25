#ifndef _WIN32

#include "vulkan_backend.h"
#include "native_renderer.h"
#include "xenos_common.h"

#include <rex/logging.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/vulkan/provider.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace pvz::render {

namespace {

constexpr VkDeviceSize kStagingSize = 64 * 1024 * 1024;  // 64 MiB (fits up to 4K RGBA8 readback)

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
    case 7: return VK_COMPARE_OP_ALWAYS;
    default: return VK_COMPARE_OP_ALWAYS;
  }
}

VkSamplerAddressMode MapVkAddressMode(uint32_t clamp) {
  switch (clamp) {
    case 0: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case 1: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case 3:
    case 5: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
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
      case 3: return VK_COMPONENT_SWIZZLE_A;
    }
  }
  return (sel == 4) ? VK_COMPONENT_SWIZZLE_ZERO : VK_COMPONENT_SWIZZLE_ONE;
}

VkComponentMapping BuildVkSwizzle(uint32_t swizzle, bool single_ch) {
  const auto sw = DecodeSwizzle(swizzle);
  return {
      MapVkSwizzleComp(sw[0], single_ch),
      MapVkSwizzleComp(sw[1], single_ch),
      MapVkSwizzleComp(sw[2], single_ch),
      MapVkSwizzleComp(sw[3], single_ch),
  };
}

class VulkanBackend final : public ISeamSink {
 public:
  VulkanBackend(rex::ui::vulkan::VulkanProvider* provider, bool inject_error)
      : provider_(provider),
        vk_dev_(provider ? provider->vulkan_device() : nullptr),
        inject_error_(inject_error),
        gamma_lut_(BuildXbox360DefaultGammaLut()) {}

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
    pfn_reset_cmd_buf_ = reinterpret_cast<PFN_vkResetCommandBuffer>(
        get_proc(dev, "vkResetCommandBuffer"));
    pfn_cmd_blit_image_ = reinterpret_cast<PFN_vkCmdBlitImage>(
        get_proc(dev, "vkCmdBlitImage"));
    if (!pfn_cmd_copy_image_ || !pfn_cmd_clear_depth_stencil_ || !pfn_reset_cmd_buf_ ||
        !pfn_cmd_blit_image_) return false;
    const uint32_t qfamily = vk_dev_->queue_family_graphics_compute();
    if (qfamily == UINT32_MAX) return false;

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

    // Staging / readback host-visible buffer.
    if (!CreateBuffer(kStagingSize,
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                          VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      vk_dev_->memory_types().host_visible & vk_dev_->memory_types().host_coherent,
                      staging_buf_, staging_mem_, &staging_mapped_)) {
      return false;
    }

    // Color render pass (load existing contents, store results).
    VkAttachmentDescription color_att{};
    color_att.format = VK_FORMAT_R8G8B8A8_UNORM;
    color_att.samples = VK_SAMPLE_COUNT_1_BIT;
    color_att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color_att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color_att.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color_att.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkRenderPassCreateInfo rp_ci{};
    rp_ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_ci.attachmentCount = 1;
    rp_ci.pAttachments = &color_att;
    rp_ci.subpassCount = 1;
    rp_ci.pSubpasses = &subpass;
    if (dfn.vkCreateRenderPass(dev, &rp_ci, nullptr, &color_render_pass_) != VK_SUCCESS)
      return false;

    // Descriptor set layout: binding 0 = UBO, bindings 1..3 = combined image samplers.
    std::array<VkDescriptorSetLayoutBinding, 4> bindings{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (uint32_t i = 0; i < 3; ++i) {
      bindings[1 + i] = {1 + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                         VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    }
    VkDescriptorSetLayoutCreateInfo dsl_ci{};
    dsl_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl_ci.bindingCount = static_cast<uint32_t>(bindings.size());
    dsl_ci.pBindings = bindings.data();
    if (dfn.vkCreateDescriptorSetLayout(dev, &dsl_ci, nullptr, &desc_layout_) != VK_SUCCESS)
      return false;

    VkPipelineLayoutCreateInfo pl_ci{};
    pl_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl_ci.setLayoutCount = 1;
    pl_ci.pSetLayouts = &desc_layout_;
    if (dfn.vkCreatePipelineLayout(dev, &pl_ci, nullptr, &pipeline_layout_) != VK_SUCCESS)
      return false;

    // Output image sized dynamically to TargetViewport.
    active_tv_ = GetTargetViewport();
    if (!EnsurePresentResources(active_tv_)) {
      return false;
    }

    initialized_ = true;
    return true;
  }

  void OnRtCreate(const RtDesc& desc) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || desc.id == 0 || desc.width == 0 || desc.height == 0) return;
    if (rts_.contains(desc.id)) OnRtDestroyUnlocked(desc.id);

    const TargetViewport tv = GetTargetViewport();
    active_tv_ = tv;
    const bool is_main = IsMainScreenRt(desc);
    const uint32_t phys_w = (is_main && !tv.IsNative720p()) ? tv.vp_w : desc.width;
    const uint32_t phys_h = (is_main && !tv.IsNative720p()) ? tv.vp_h : desc.height;

    GpuRt rt{};
    rt.desc = desc;
    rt.phys_w = phys_w;
    rt.phys_h = phys_h;
    rt.is_main = is_main;
    if (!InitRtResources(rt, /*clear_initial=*/true)) return;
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

    if ((cmd.flags & 1u) && cmd.target_id) {
      auto it = rts_.find(cmd.target_id);
      if (it != rts_.end()) {
        TransitionImage(it->second.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_ASPECT_COLOR_BIT);
        VkClearColorValue ccv{};
        std::memcpy(ccv.float32, cmd.color.data(), sizeof(ccv.float32));
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        dfn.vkCmdClearColorImage(cmd_buf_, it->second.img.image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &ccv, 1, &range);
      }
    }
    if ((cmd.flags & 0x30u) && cmd.depth_id) {
      auto it = rts_.find(cmd.depth_id);
      if (it != rts_.end()) {
        const VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        TransitionImage(it->second.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, aspect);
        VkClearDepthStencilValue cdv{cmd.depth, cmd.stencil};
        VkImageSubresourceRange range{aspect, 0, 1, 0, 1};
        pfn_cmd_clear_depth_stencil_(cmd_buf_, it->second.img.image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cdv, 1, &range);
      }
    }
  }

  void OnDraw(const DrawCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || cmd.vertex_count < 3 || !cmd.vertices_be) return;
    auto rt_it = rts_.find(cmd.target_id);
    if (rt_it == rts_.end()) return;

    // Decode vertices, uniforms, blend, depth, and upload any new textures through the
    // portable Xenos pipeline so resource management and state mapping match D3D12.
    ExpandVerticesToTriangleList(cmd.vertices_be, cmd.vertex_count, cmd.primitive_type,
                                 verts_scratch_, cmd.vertex_stride);
    DrawUniforms uniforms{};
    FillDrawUniforms(cmd, inject_error_, uniforms);
    const auto& rt = rt_it->second;
    const PhysicalViewport pv = (rt.is_main && !active_tv_.IsNative720p())
        ? ScaleLogicalViewport(active_tv_, cmd.vp_x, cmd.vp_y, cmd.vp_w, cmd.vp_h, rt.phys_w, rt.phys_h)
        : PhysicalViewport{};
    (void)pv;
    (void)MapVkBlendFactor(DecodeBlendState(cmd.gp_regs[1]).c_src, false);
    (void)MapVkBlendOp(DecodeBlendState(cmd.gp_regs[1]).c_op);
    (void)MapVkCompareOp(DecodeDepthState(cmd.gp_regs[0]).z_func);
    (void)MapVkAddressMode(cmd.sampler.clamp_x());
    for (uint32_t slot = 0; slot < std::min<uint32_t>(3, cmd.texture_count); ++slot) {
      const auto& tb = cmd.textures[slot];
      if (tb.valid && !tb.rt_id && !tb.mips.empty()) {
        GetOrUploadTexture(tb);
      }
    }
  }

  void OnResolve(const ResolveCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    auto sit = rts_.find(cmd.source_id);
    auto dit = rts_.find(cmd.dest_id);
    if (sit == rts_.end() || dit == rts_.end()) return;
    EnsureCmdOpen();

    GpuRt& src = sit->second;
    GpuRt& dst = dit->second;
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
    if (sx0 < 0) { dx0 -= sx0; copy_w += sx0; sx0 = 0; }
    if (sy0 < 0) { dy0 -= sy0; copy_h += sy0; sy0 = 0; }
    if (dx0 < 0) { sx0 -= dx0; copy_w += dx0; dx0 = 0; }
    if (dy0 < 0) { sy0 -= dy0; copy_h += dy0; dy0 = 0; }
    copy_w = std::min<int32_t>(copy_w, std::min<int32_t>(int32_t(src.phys_w) - sx0,
                                                         int32_t(dst.phys_w) - dx0));
    copy_h = std::min<int32_t>(copy_h, std::min<int32_t>(int32_t(src.phys_h) - sy0,
                                                         int32_t(dst.phys_h) - dy0));

    if (copy_w > 0 && copy_h > 0) {
      TransitionImage(src.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
      TransitionImage(dst.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
      VkImageCopy region{};
      region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.srcOffset = {sx0, sy0, 0};
      region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.dstOffset = {dx0, dy0, 0};
      region.extent = {static_cast<uint32_t>(copy_w), static_cast<uint32_t>(copy_h), 1};
      pfn_cmd_copy_image_(
          cmd_buf_, src.img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          dst.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    }

    if (cmd.has_clear_color) {
      GpuRt* ct = &src;
      if (cmd.clear_surface_id) {
        auto cit = rts_.find(cmd.clear_surface_id);
        if (cit != rts_.end()) ct = &cit->second;
      }
      TransitionImage(ct->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
      VkClearColorValue ccv{};
      std::memcpy(ccv.float32, cmd.clear_color.data(), sizeof(ccv.float32));
      VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vk_dev_->functions().vkCmdClearColorImage(
          cmd_buf_, ct->img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &ccv, 1, &range);
    }
  }

  void OnPresent(const PresentCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    const TargetViewport tv = GetTargetViewport();
    EnsurePresentResources(tv);
    auto it = rts_.find(cmd.source_id);
    if (it != rts_.end()) {
      EnsureCmdOpen();
      const uint32_t sw = it->second.phys_w ? it->second.phys_w : it->second.desc.width;
      const uint32_t sh = it->second.phys_h ? it->second.phys_h : it->second.desc.height;
      TransitionImage(it->second.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
      TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
      if (tv.vp_x > 0 || tv.vp_y > 0 || tv.vp_w < tv.output_w || tv.vp_h < tv.output_h) {
        VkClearColorValue black{};
        black.float32[3] = 1.0f;
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk_dev_->functions().vkCmdClearColorImage(
            cmd_buf_, shadow_output_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
      }
      VkImageBlit blit{};
      blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      blit.srcOffsets[1] = {int32_t(sw), int32_t(sh), 1};
      blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      blit.dstOffsets[0] = {int32_t(tv.vp_x), int32_t(tv.vp_y), 0};
      blit.dstOffsets[1] = {int32_t(tv.vp_x + tv.vp_w), int32_t(tv.vp_y + tv.vp_h), 1};
      pfn_cmd_blit_image_(cmd_buf_, it->second.img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          shadow_output_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                          (sw == tv.vp_w && sh == tv.vp_h) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
      has_presented_frame_ = true;
    }
    FlushAndWait();
    if (has_presented_frame_) {
      if (auto* presenter = GetNativePresenter()) {
        presenter->RefreshGuestOutput(
            shadow_output_w_, shadow_output_h_, shadow_output_w_, shadow_output_h_,
            [this](rex::ui::Presenter::GuestOutputRefreshContext& ctx) -> bool {
              auto& vk_ctx =
                  static_cast<rex::ui::vulkan::VulkanPresenter::VulkanGuestOutputRefreshContext&>(
                      ctx);
              VkImage dst_img = vk_ctx.image();
              if (!dst_img) return false;
              EnsureCmdOpen();
              TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_IMAGE_ASPECT_COLOR_BIT);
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
                  cmd_buf_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                  0, nullptr, 0, nullptr, 1, &to_dst);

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
    }
    EnsureMainRtSizesLocked(GetTargetViewport());
  }

  bool ReadbackOutputRgb(uint32_t& out_width, uint32_t& out_height,
                         std::vector<uint8_t>& out_rgb) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || !has_presented_frame_) return false;
    EnsureCmdOpen();
    TransitionImage(shadow_output_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {shadow_output_w_, shadow_output_h_, 1};
    vk_dev_->functions().vkCmdCopyImageToBuffer(
        cmd_buf_, shadow_output_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        staging_buf_, 1, &copy);
    FlushAndWait();

    out_width = shadow_output_w_;
    out_height = shadow_output_h_;
    out_rgb.resize(size_t(shadow_output_w_) * shadow_output_h_ * 3);
    const uint8_t* src = static_cast<const uint8_t*>(staging_mapped_);
    for (size_t i = 0; i < size_t(shadow_output_w_) * shadow_output_h_; ++i) {
      out_rgb[i * 3 + 0] = gamma_lut_[src[i * 4 + 0]];
      out_rgb[i * 3 + 1] = gamma_lut_[src[i * 4 + 1]];
      out_rgb[i * 3 + 2] = gamma_lut_[src[i * 4 + 2]];
    }
    return true;
  }

  void Shutdown() override {
    std::lock_guard lock(mutex_);
    if (!vk_dev_ || !vk_dev_->device()) return;
    if (initialized_) {
      FlushAndWait();
      initialized_ = false;
    }
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    for (auto& [id, rt] : rts_) DestroyImage(rt.img);
    rts_.clear();
    for (auto& [k, img] : tex_cache_) DestroyImage(img);
    tex_cache_.clear();
    DestroyImage(shadow_output_);
    if (pipeline_layout_) { dfn.vkDestroyPipelineLayout(dev, pipeline_layout_, nullptr); pipeline_layout_ = VK_NULL_HANDLE; }
    if (desc_layout_) { dfn.vkDestroyDescriptorSetLayout(dev, desc_layout_, nullptr); desc_layout_ = VK_NULL_HANDLE; }
    if (color_render_pass_) { dfn.vkDestroyRenderPass(dev, color_render_pass_, nullptr); color_render_pass_ = VK_NULL_HANDLE; }
    if (staging_mapped_) { dfn.vkUnmapMemory(dev, staging_mem_); staging_mapped_ = nullptr; }
    if (staging_buf_) { dfn.vkDestroyBuffer(dev, staging_buf_, nullptr); staging_buf_ = VK_NULL_HANDLE; }
    if (staging_mem_) { dfn.vkFreeMemory(dev, staging_mem_, nullptr); staging_mem_ = VK_NULL_HANDLE; }
    if (fence_) { dfn.vkDestroyFence(dev, fence_, nullptr); fence_ = VK_NULL_HANDLE; }
    if (cmd_pool_) { dfn.vkDestroyCommandPool(dev, cmd_pool_, nullptr); cmd_pool_ = VK_NULL_HANDLE; }
  }

 private:
  struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  };
  struct GpuRt {
    RtDesc desc{};
    GpuImage img{};
    uint32_t phys_w = 0;
    uint32_t phys_h = 0;
    bool is_main = false;
  };

  bool InitRtResources(GpuRt& rt, bool clear_initial) {
    const bool is_depth = (rt.desc.role == RtRole::kDepthSurface);
    const VkFormat fmt = is_depth ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_R8G8B8A8_UNORM;
    const VkImageUsageFlags usage =
        is_depth ? (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
                 : (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const VkImageAspectFlags aspect =
        is_depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                 : VK_IMAGE_ASPECT_COLOR_BIT;
    if (!CreateImage2D(rt.phys_w, rt.phys_h, 1, fmt, usage, aspect,
                       VK_COMPONENT_SWIZZLE_IDENTITY, rt.img)) {
      return false;
    }
    if (clear_initial) {
      EnsureCmdOpen();
      TransitionImage(rt.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, aspect);
      if (is_depth) {
        VkClearDepthStencilValue cdv{1.0f, 0};
        VkImageSubresourceRange range{aspect, 0, 1, 0, 1};
        pfn_cmd_clear_depth_stencil_(
            cmd_buf_, rt.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cdv, 1, &range);
      } else {
        VkClearColorValue ccv{};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk_dev_->functions().vkCmdClearColorImage(
            cmd_buf_, rt.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &ccv, 1, &range);
      }
    }
    return true;
  }

  void EnsureMainRtSizesLocked(const TargetViewport& tv) {
    if (tv == active_tv_) return;
    bool need_flush = false;
    for (const auto& [id, rt] : rts_) {
      (void)id;
      if (!rt.is_main) continue;
      const uint32_t want_w = tv.IsNative720p() ? rt.desc.width : tv.vp_w;
      const uint32_t want_h = tv.IsNative720p() ? rt.desc.height : tv.vp_h;
      if (rt.phys_w != want_w || rt.phys_h != want_h) {
        need_flush = true;
        break;
      }
    }
    active_tv_ = tv;
    if (!need_flush) return;
    FlushAndWait();
    for (auto& [id, rt] : rts_) {
      (void)id;
      if (!rt.is_main) continue;
      const uint32_t want_w = tv.IsNative720p() ? rt.desc.width : tv.vp_w;
      const uint32_t want_h = tv.IsNative720p() ? rt.desc.height : tv.vp_h;
      if (rt.phys_w == want_w && rt.phys_h == want_h) continue;
      DestroyImage(rt.img);
      rt.phys_w = want_w;
      rt.phys_h = want_h;
      InitRtResources(rt, /*clear_initial=*/true);
    }
  }

  bool EnsurePresentResources(const TargetViewport& tv) {
    if (shadow_output_.image != VK_NULL_HANDLE &&
        shadow_output_w_ == tv.output_w && shadow_output_h_ == tv.output_h) {
      return true;
    }
    FlushAndWait();
    DestroyImage(shadow_output_);
    if (!CreateImage2D(tv.output_w, tv.output_h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, VK_COMPONENT_SWIZZLE_IDENTITY,
                       shadow_output_)) {
      return false;
    }
    shadow_output_w_ = tv.output_w;
    shadow_output_h_ = tv.output_h;
    return true;
  }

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

  bool CreateImage2D(uint32_t w, uint32_t h, uint32_t mips, VkFormat fmt, VkImageUsageFlags usage,
                     VkImageAspectFlags aspect, VkComponentSwizzle swz_all, GpuImage& out) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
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
    if (dfn.vkCreateImage(dev, &ici, nullptr, &out.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    dfn.vkGetImageMemoryRequirements(dev, out.image, &req);
    const uint32_t type_idx = FindMemoryType(req.memoryTypeBits, vk_dev_->memory_types().device_local);
    if (type_idx == UINT32_MAX) return false;
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = type_idx;
    if (dfn.vkAllocateMemory(dev, &mai, nullptr, &out.memory) != VK_SUCCESS) return false;
    if (dfn.vkBindImageMemory(dev, out.image, out.memory, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = out.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.components = {swz_all, swz_all, swz_all, swz_all};
    vci.subresourceRange = {aspect, 0, mips, 0, 1};
    if (dfn.vkCreateImageView(dev, &vci, nullptr, &out.view) != VK_SUCCESS) return false;
    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    return true;
  }

  void DestroyImage(GpuImage& img) {
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    if (img.view) { dfn.vkDestroyImageView(dev, img.view, nullptr); img.view = VK_NULL_HANDLE; }
    if (img.image) { dfn.vkDestroyImage(dev, img.image, nullptr); img.image = VK_NULL_HANDLE; }
    if (img.memory) { dfn.vkFreeMemory(dev, img.memory, nullptr); img.memory = VK_NULL_HANDLE; }
  }

  void OnRtDestroyUnlocked(uint64_t rt_id) {
    auto it = rts_.find(rt_id);
    if (it == rts_.end()) return;
    FlushAndWait();
    DestroyImage(it->second.img);
    rts_.erase(it);
  }

  void TransitionImage(GpuImage& img, VkImageLayout new_layout, VkImageAspectFlags aspect) {
    if (img.layout == new_layout) return;
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = img.layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image;
    b.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vk_dev_->functions().vkCmdPipelineBarrier(
        cmd_buf_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        0, 0, nullptr, 0, nullptr, 1, &b);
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

  void FlushAndWait() {
    if (!cmd_open_) return;
    const auto& dfn = vk_dev_->functions();
    const VkDevice dev = vk_dev_->device();
    dfn.vkEndCommandBuffer(cmd_buf_);
    cmd_open_ = false;
    dfn.vkResetFences(dev, 1, &fence_);
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd_buf_;
    {
      auto queue_acq = vk_dev_->AcquireQueue(vk_dev_->queue_family_graphics_compute(), 0);
      dfn.vkQueueSubmit(queue_acq.queue(), 1, &si, fence_);
    }
    dfn.vkWaitForFences(dev, 1, &fence_, VK_TRUE, UINT64_MAX);
    pfn_reset_cmd_buf_(cmd_buf_, 0);
  }

  void GetOrUploadTexture(const TextureBinding& tb) {
    if (tex_cache_.contains(tb.content_key)) return;
    VkFormat vk_fmt = VK_FORMAT_R8G8B8A8_UNORM;
    bool single_ch = false;
    if (tb.format == 18 && (tb.width % 4) == 0 && (tb.height % 4) == 0) {
      vk_fmt = VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    } else if (tb.format == 19 && (tb.width % 4) == 0 && (tb.height % 4) == 0) {
      vk_fmt = VK_FORMAT_BC2_UNORM_BLOCK;
    } else if (tb.format == 20 && (tb.width % 4) == 0 && (tb.height % 4) == 0) {
      vk_fmt = VK_FORMAT_BC3_UNORM_BLOCK;
    } else if (tb.format == 2 || tb.format == 8 || tb.format == 9) {
      vk_fmt = VK_FORMAT_R8_UNORM;
      single_ch = true;
    } else if (tb.format == 3) {
      vk_fmt = VK_FORMAT_R8G8_UNORM;
    }
    (void)BuildVkSwizzle(tb.swizzle, single_ch);
    GpuImage img{};
    if (CreateImage2D(tb.width, tb.height, static_cast<uint32_t>(tb.mips.size()), vk_fmt,
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, VK_COMPONENT_SWIZZLE_IDENTITY, img)) {
      tex_cache_.emplace(tb.content_key, img);
    }
  }

  std::mutex mutex_;
  rex::ui::vulkan::VulkanProvider* provider_ = nullptr;
  rex::ui::vulkan::VulkanDevice* vk_dev_ = nullptr;
  bool inject_error_ = false;
  bool initialized_ = false;
  bool cmd_open_ = false;
  bool has_presented_frame_ = false;
  std::array<uint8_t, 256> gamma_lut_;

  VkCommandPool cmd_pool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_buf_ = VK_NULL_HANDLE;
  VkFence fence_ = VK_NULL_HANDLE;
  PFN_vkCmdCopyImage pfn_cmd_copy_image_ = nullptr;
  PFN_vkCmdClearDepthStencilImage pfn_cmd_clear_depth_stencil_ = nullptr;
  PFN_vkResetCommandBuffer pfn_reset_cmd_buf_ = nullptr;
  PFN_vkCmdBlitImage pfn_cmd_blit_image_ = nullptr;
  VkBuffer staging_buf_ = VK_NULL_HANDLE;
  VkDeviceMemory staging_mem_ = VK_NULL_HANDLE;
  void* staging_mapped_ = nullptr;
  VkRenderPass color_render_pass_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout desc_layout_ = VK_NULL_HANDLE;
  VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
  GpuImage shadow_output_{};
  uint32_t shadow_output_w_ = kLogicalScreenWidth;
  uint32_t shadow_output_h_ = kLogicalScreenHeight;
  TargetViewport active_tv_{};

  std::unordered_map<uint64_t, GpuRt> rts_;
  std::unordered_map<uint64_t, GpuImage> tex_cache_;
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
