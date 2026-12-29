#ifdef _WIN32

#include "d3d12_backend.h"
#include "d3d12_shaders.h"
#include "native_renderer.h"
#include "xenos_common.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <rex/logging.h>
#include <rex/ui/d3d12/d3d12_presenter.h>
#include <rex/ui/d3d12/d3d12_provider.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pvz::render {

namespace {

using Microsoft::WRL::ComPtr;

constexpr uint32_t kMaxRtvs = 512;
constexpr uint32_t kMaxDsvs = 64;
constexpr uint32_t kMaxCpuSrvs = 4096;
constexpr uint32_t kMaxGpuSrvs = 65536;
constexpr uint32_t kMaxSamplers = 256;
constexpr size_t kUploadRingSize = 64 * 1024 * 1024;  // 64 MiB
constexpr uint64_t kTexHeapChunkSize = 16ull * 1024ull * 1024ull;  // 16 MiB per placed texture heap
constexpr uint64_t kTexHeapMaxAlloc = 4ull * 1024ull * 1024ull;    // Larger textures use committed resources

D3D12_BLEND MapBlendFactor(uint32_t factor, bool is_alpha) {
  switch (factor) {
    case 0: return D3D12_BLEND_ZERO;
    case 1: return D3D12_BLEND_ONE;
    case 4: return is_alpha ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_SRC_COLOR;
    case 5: return is_alpha ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_INV_SRC_COLOR;
    case 6: return D3D12_BLEND_SRC_ALPHA;
    case 7: return D3D12_BLEND_INV_SRC_ALPHA;
    case 8: return is_alpha ? D3D12_BLEND_DEST_ALPHA : D3D12_BLEND_DEST_COLOR;
    case 9: return is_alpha ? D3D12_BLEND_INV_DEST_ALPHA : D3D12_BLEND_INV_DEST_COLOR;
    case 10: return D3D12_BLEND_DEST_ALPHA;
    case 11: return D3D12_BLEND_INV_DEST_ALPHA;
    case 16: return is_alpha ? D3D12_BLEND_ONE : D3D12_BLEND_SRC_ALPHA_SAT;
    default: return D3D12_BLEND_ONE;
  }
}

D3D12_BLEND_OP MapBlendOp(uint32_t op) {
  switch (op) {
    case 0: return D3D12_BLEND_OP_ADD;
    case 1: return D3D12_BLEND_OP_SUBTRACT;
    case 2: return D3D12_BLEND_OP_MIN;
    case 3: return D3D12_BLEND_OP_MAX;
    case 4: return D3D12_BLEND_OP_REV_SUBTRACT;
    default: return D3D12_BLEND_OP_ADD;
  }
}

D3D12_COMPARISON_FUNC MapDepthFunc(uint32_t func) {
  switch (func) {
    case 0: return D3D12_COMPARISON_FUNC_NEVER;
    case 1: return D3D12_COMPARISON_FUNC_LESS;
    case 2: return D3D12_COMPARISON_FUNC_EQUAL;
    case 3: return D3D12_COMPARISON_FUNC_LESS_EQUAL;
    case 4: return D3D12_COMPARISON_FUNC_GREATER;
    case 5: return D3D12_COMPARISON_FUNC_NOT_EQUAL;
    case 6: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
    case 7: return D3D12_COMPARISON_FUNC_ALWAYS;
    default: return D3D12_COMPARISON_FUNC_ALWAYS;
  }
}

D3D12_TEXTURE_ADDRESS_MODE MapAddressMode(uint32_t clamp) {
  switch (clamp) {
    case 0: return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    case 1: return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
    case 3:
    case 5: return D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
    case 6:
    case 7: return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
    default: return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  }
}

UINT BuildShader4ComponentMapping(uint32_t swizzle, bool single_channel_r8) {
  const auto sw = DecodeSwizzle(swizzle);
  UINT comps[4]{};
  for (int i = 0; i < 4; ++i) {
    if (sw[i] < 4) {
      comps[i] = single_channel_r8 ? D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0
                                   : static_cast<UINT>(sw[i]);
    } else if (sw[i] == 4) {
      comps[i] = D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_0;
    } else {
      comps[i] = D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1;
    }
  }
  return D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(comps[0], comps[1], comps[2], comps[3]);
}

struct PsoKey {
  uint8_t vs = 0;
  uint8_t ps = 0;
  uint8_t has_ds = 0;
  uint8_t pad = 0;
  uint32_t blend0 = 0;
  uint32_t depth_ctrl = 0;
  bool operator==(const PsoKey& o) const = default;
};

struct PsoKeyHash {
  size_t operator()(const PsoKey& k) const noexcept {
    uint64_t h = (uint64_t(k.vs) << 56) | (uint64_t(k.ps) << 48) | (uint64_t(k.has_ds) << 40) |
                 uint64_t(k.blend0);
    h ^= uint64_t(k.depth_ctrl) * 0x9e3779b97f4a7c15ull;
    return static_cast<size_t>(h ^ (h >> 33));
  }
};

struct SamplerKey {
  uint32_t clamp_x = 0;
  uint32_t clamp_y = 0;
  uint32_t mag_filter = 0;
  uint32_t min_filter = 0;
  uint32_t mip_filter = 0;
  uint32_t mip_min = 0;
  uint32_t mip_max = 0;
  int32_t lod_bias_q = 0;
  bool operator==(const SamplerKey& o) const = default;
};

struct SamplerKeyHash {
  size_t operator()(const SamplerKey& k) const noexcept {
    uint64_t a = uint64_t(k.clamp_x) | (uint64_t(k.clamp_y) << 4) | (uint64_t(k.mag_filter) << 8) |
                 (uint64_t(k.min_filter) << 12) | (uint64_t(k.mip_filter) << 16) |
                 (uint64_t(k.mip_min) << 20) | (uint64_t(k.mip_max) << 24) |
                 (uint64_t(uint32_t(k.lod_bias_q)) << 32);
    return std::hash<uint64_t>{}(a);
  }
};

class D3D12Backend final : public ISeamSink {
 public:
  D3D12Backend(rex::ui::d3d12::D3D12Provider* provider, bool inject_error)
      : provider_(provider),
        device_(provider ? provider->GetDevice() : nullptr),
        queue_(provider ? provider->GetDirectQueue() : nullptr),
        inject_error_(inject_error) {}

  ~D3D12Backend() override { Shutdown(); }

  bool Initialize() {
    if (!provider_ || !device_ || !queue_) return false;

    // Load D3DCompile dynamically from d3dcompiler_47.dll (zero extra link dependencies).
    d3dcompiler_lib_ = LoadLibraryW(L"d3dcompiler_47.dll");
    if (!d3dcompiler_lib_) {
      REXLOG_ERROR("T23 D3D12: failed to load d3dcompiler_47.dll");
      return false;
    }
    pfn_d3d_compile_ = reinterpret_cast<pD3DCompile>(GetProcAddress(d3dcompiler_lib_, "D3DCompile"));
    if (!pfn_d3d_compile_) {
      REXLOG_ERROR("T23 D3D12: D3DCompile entry point not found");
      return false;
    }

    rtv_inc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    dsv_inc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    srv_inc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    samp_inc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

    if (FAILED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                               IID_PPV_ARGS(&cmd_alloc_)))) return false;
    if (FAILED(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, cmd_alloc_.Get(),
                                          nullptr, IID_PPV_ARGS(&cmd_list_)))) return false;
    if (FAILED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) return false;
    fence_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!fence_event_) return false;
    cmd_open_ = true;

    // Descriptor heaps.
    auto create_heap = [&](D3D12_DESCRIPTOR_HEAP_TYPE type, UINT count, bool shader_visible,
                           ComPtr<ID3D12DescriptorHeap>& out) -> bool {
      D3D12_DESCRIPTOR_HEAP_DESC d{};
      d.Type = type;
      d.NumDescriptors = count;
      d.Flags = shader_visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE
                               : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
      return SUCCEEDED(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&out)));
    };
    if (!create_heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kMaxRtvs, false, rtv_heap_)) return false;
    if (!create_heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kMaxDsvs, false, dsv_heap_)) return false;
    if (!create_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kMaxCpuSrvs, false, cpu_srv_heap_))
      return false;
    if (!create_heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kMaxGpuSrvs, true, gpu_srv_heap_))
      return false;
    if (!create_heap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, kMaxSamplers, true, sampler_heap_))
      return false;

    for (uint32_t i = 0; i < kMaxRtvs; ++i) free_rtvs_.push_back(kMaxRtvs - 1 - i);
    for (uint32_t i = 0; i < kMaxDsvs; ++i) free_dsvs_.push_back(kMaxDsvs - 1 - i);
    for (uint32_t i = 1; i < kMaxCpuSrvs; ++i) free_cpu_srvs_.push_back(kMaxCpuSrvs - i);
    // Slot 0 of cpu_srv_heap_ is reserved for the null/dummy SRV.
    D3D12_SHADER_RESOURCE_VIEW_DESC null_srv{};
    null_srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    null_srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    null_srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    null_srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(nullptr, &null_srv, CpuSrvHandle(0));

    // Upload ring buffer.
    D3D12_HEAP_PROPERTIES up_heap{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC up_desc{};
    up_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    up_desc.Width = kUploadRingSize;
    up_desc.Height = 1;
    up_desc.DepthOrArraySize = 1;
    up_desc.MipLevels = 1;
    up_desc.Format = DXGI_FORMAT_UNKNOWN;
    up_desc.SampleDesc.Count = 1;
    up_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device_->CreateCommittedResource(&up_heap, D3D12_HEAP_FLAG_NONE, &up_desc,
                                                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                IID_PPV_ARGS(&upload_buf_)))) return false;
    if (FAILED(upload_buf_->Map(0, nullptr, reinterpret_cast<void**>(&upload_mapped_)))) return false;
    upload_gpu_base_ = upload_buf_->GetGPUVirtualAddress();

    // Root signature: [0]=CBV(b0), [1]=DescriptorTable(t0..t2), [2]=DescriptorTable(s0).
    D3D12_DESCRIPTOR_RANGE srv_range{};
    srv_range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    srv_range.NumDescriptors = 3;
    srv_range.BaseShaderRegister = 0;

    D3D12_DESCRIPTOR_RANGE samp_range{};
    samp_range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    samp_range.NumDescriptors = 1;
    samp_range.BaseShaderRegister = 0;

    D3D12_ROOT_PARAMETER params[3]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[0].Descriptor.ShaderRegister = 0;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable.NumDescriptorRanges = 1;
    params[1].DescriptorTable.pDescriptorRanges = &srv_range;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[2].DescriptorTable.NumDescriptorRanges = 1;
    params[2].DescriptorTable.pDescriptorRanges = &samp_range;
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rs_desc{};
    rs_desc.NumParameters = 3;
    rs_desc.pParameters = params;
    rs_desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> rs_blob, rs_err;
    if (FAILED(provider_->SerializeRootSignature(&rs_desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                                 &rs_blob, &rs_err))) {
      if (rs_err) {
        REXLOG_ERROR("T23 D3D12 root signature error: {}",
                     static_cast<const char*>(rs_err->GetBufferPointer()));
      }
      return false;
    }
    if (FAILED(device_->CreateRootSignature(0, rs_blob->GetBufferPointer(),
                                            rs_blob->GetBufferSize(),
                                            IID_PPV_ARGS(&root_sig_)))) return false;

    active_tv_ = GetTargetViewport();
    if (!CompileAllShaders()) return false;
    if (!CreatePresentResources(active_tv_)) return false;

    // Pre-warm the most frequent startup & UI PSOs so the first intro video
    // and loading frames do not stall in CreateGraphicsPipelineState.
    GetOrCreatePso(ShaderId::kBinkVs, ShaderId::kBinkPs1, 0x00010001u, 0, false);
    GetOrCreatePso(ShaderId::kVs0, ShaderId::kPs0, 0x01010706u, 0, false);
    GetOrCreatePso(ShaderId::kVs0, ShaderId::kPs1, 0x01010706u, 0, false);
    GetOrCreatePso(ShaderId::kVs1, ShaderId::kPs0, 0x01010706u, 0, false);
    GetOrCreatePso(ShaderId::kVs1, ShaderId::kPs1, 0x01010706u, 0, false);
    GetOrCreatePso(ShaderId::kVs1, ShaderId::kPs1, 0x00010001u, 0, false);

    FlushAndWait();
    initialized_ = true;
    return true;
  }

  void OnRtCreate(const RtDesc& desc) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || desc.id == 0 || desc.width == 0 || desc.height == 0) return;
    if (rts_.contains(desc.id)) OnRtDestroyUnlocked(desc.id);

    GpuRt rt{};
    rt.desc = desc;
    rt.is_main = IsMainScreenRt(desc);
    const TargetViewport tv = GetTargetViewport();
    active_tv_ = tv;
    if (rt.is_main && !tv.IsNative720p()) {
      rt.phys_w = tv.vp_w;
      rt.phys_h = tv.vp_h;
    } else {
      rt.phys_w = desc.width;
      rt.phys_h = desc.height;
    }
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

    if ((cmd.flags & 1u) && cmd.target_id) {
      auto it = rts_.find(cmd.target_id);
      if (it != rts_.end() && it->second.rtv_idx != UINT32_MAX) {
        GpuRt& rt = it->second;
        Transition(rt.resource.Get(), rt.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        if (!cmd.has_rect) {
          cmd_list_->ClearRenderTargetView(RtvHandle(rt.rtv_idx), cmd.color.data(), 0, nullptr);
        } else {
          DrawSolidRectClear(rt, cmd.rect, cmd.color);
        }
      }
    }

    if ((cmd.flags & 0x30u) && cmd.depth_id) {
      auto it = rts_.find(cmd.depth_id);
      if (it != rts_.end() && it->second.dsv_idx != UINT32_MAX) {
        GpuRt& ds = it->second;
        Transition(ds.resource.Get(), ds.state, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        D3D12_CLEAR_FLAGS cf = {};
        if (cmd.flags & 0x20u) cf |= D3D12_CLEAR_FLAG_DEPTH;
        if (cmd.flags & 0x10u) cf |= D3D12_CLEAR_FLAG_STENCIL;
        if (cf) {
          D3D12_RECT r{};
          UINT num_rects = 0;
          if (cmd.has_rect) {
            if (ds.is_main && !active_tv_.IsNative720p() && ds.desc.width && ds.desc.height) {
              const double sx = double(ds.phys_w) / double(ds.desc.width);
              const double sy = double(ds.phys_h) / double(ds.desc.height);
              r.left = std::clamp<LONG>(static_cast<LONG>(std::llround(double(cmd.rect[0]) * sx)), 0, LONG(ds.phys_w));
              r.top = std::clamp<LONG>(static_cast<LONG>(std::llround(double(cmd.rect[1]) * sy)), 0, LONG(ds.phys_h));
              r.right = std::clamp<LONG>(static_cast<LONG>(std::llround(double(cmd.rect[2]) * sx)), r.left, LONG(ds.phys_w));
              r.bottom = std::clamp<LONG>(static_cast<LONG>(std::llround(double(cmd.rect[3]) * sy)), r.top, LONG(ds.phys_h));
            } else {
              r.left = std::clamp<LONG>(cmd.rect[0], 0, LONG(ds.phys_w));
              r.top = std::clamp<LONG>(cmd.rect[1], 0, LONG(ds.phys_h));
              r.right = std::clamp<LONG>(cmd.rect[2], r.left, LONG(ds.phys_w));
              r.bottom = std::clamp<LONG>(cmd.rect[3], r.top, LONG(ds.phys_h));
            }
            num_rects = 1;
          }
          cmd_list_->ClearDepthStencilView(DsvHandle(ds.dsv_idx), cf, cmd.depth,
                                           static_cast<UINT8>(cmd.stencil),
                                           num_rects, num_rects ? &r : nullptr);
        }
      }
    }
  }

  void OnDraw(const DrawCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || cmd.vertex_count < 3 || !cmd.vertices_be) return;

    auto rt_it = rts_.find(cmd.target_id);
    if (rt_it == rts_.end() || rt_it->second.rtv_idx == UINT32_MAX) return;
    GpuRt& rt = rt_it->second;

    GpuRt* ds = nullptr;
    if (cmd.depth_id) {
      auto ds_it = rts_.find(cmd.depth_id);
      if (ds_it != rts_.end() && ds_it->second.dsv_idx != UINT32_MAX) ds = &ds_it->second;
    }

    ExpandVerticesToTriangleList(cmd.vertices_be, cmd.vertex_count, cmd.primitive_type,
                                 verts_scratch_, cmd.vertex_stride);
    if (verts_scratch_.empty()) return;

    const size_t vb_bytes = verts_scratch_.size() * sizeof(HostVertex);
    const size_t cb_bytes = sizeof(DrawUniforms);
    if (upload_offset_ + vb_bytes + cb_bytes + 512 > kUploadRingSize ||
        gpu_srv_cursor_ + 3 > kMaxGpuSrvs) {
      FlushAndWait();
    }
    EnsureCmdOpen();

    // Resolve bound textures (0..2) to CPU SRV indices.
    uint32_t bound_srvs[3] = {0, 0, 0};
    for (uint32_t slot = 0; slot < std::min<uint32_t>(3, cmd.texture_count); ++slot) {
      const auto& tb = cmd.textures[slot];
      if (!tb.valid) continue;
      if (tb.rt_id) {
        auto tit = rts_.find(tb.rt_id);
        if (tit != rts_.end() && tit->second.srv_idx != UINT32_MAX) {
          if (tit->first != rt.desc.id) {
            Transition(tit->second.resource.Get(), tit->second.state,
                       D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
          }
          bound_srvs[slot] = tit->second.srv_idx;
        }
      } else {
        bound_srvs[slot] = GetOrUploadTexture(tb);
      }
    }

    Transition(rt.resource.Get(), rt.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (ds) Transition(ds->resource.Get(), ds->state, D3D12_RESOURCE_STATE_DEPTH_WRITE);

    ID3D12PipelineState* pso = GetOrCreatePso(cmd.vs, cmd.ps, cmd.gp_regs[1], cmd.gp_regs[0], ds != nullptr);
    if (!pso) return;

    // Upload CB and VB into ring buffer.
    DrawUniforms cb{};
    const float sx = (rt.is_main && !active_tv_.IsNative720p())
                         ? (static_cast<float>(rt.phys_w) / static_cast<float>(kLogicalScreenWidth))
                         : 1.0f;
    const float sy = (rt.is_main && !active_tv_.IsNative720p())
                         ? (static_cast<float>(rt.phys_h) / static_cast<float>(kLogicalScreenHeight))
                         : 1.0f;
    FillDrawUniforms(cmd, inject_error_, cb, sx, sy);
    const D3D12_GPU_VIRTUAL_ADDRESS cb_gpu = UploadBytes(&cb, sizeof(cb), 256);
    const D3D12_GPU_VIRTUAL_ADDRESS vb_gpu = UploadBytes(verts_scratch_.data(), vb_bytes, 16);

    // Copy 3 SRVs into shader-visible SRV ring.
    const uint32_t table_base = gpu_srv_cursor_;
    gpu_srv_cursor_ += 3;
    for (uint32_t i = 0; i < 3; ++i) {
      device_->CopyDescriptorsSimple(1, GpuSrvCpuHandle(table_base + i),
                                     CpuSrvHandle(bound_srvs[i]),
                                     D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }

    // Sampler descriptor.
    uint32_t mip_min = cmd.textures[0].valid ? cmd.textures[0].mip_min : cmd.sampler.mip_min_reg();
    uint32_t mip_max = cmd.textures[0].valid ? cmd.textures[0].mip_max : cmd.sampler.mip_max_reg();
    if (cmd.textures[0].valid && (cmd.textures[0].rt_id != 0 || cmd.textures[0].mips.size() <= 1)) {
      mip_min = 0;
      mip_max = 0;
    }
    const uint32_t samp_idx = GetOrCreateSampler(cmd.sampler, mip_min, mip_max);

    ID3D12DescriptorHeap* heaps[2] = {gpu_srv_heap_.Get(), sampler_heap_.Get()};
    cmd_list_->SetDescriptorHeaps(2, heaps);
    cmd_list_->SetGraphicsRootSignature(root_sig_.Get());
    cmd_list_->SetPipelineState(pso);
    cmd_list_->SetGraphicsRootConstantBufferView(0, cb_gpu);
    cmd_list_->SetGraphicsRootDescriptorTable(1, GpuSrvGpuHandle(table_base));
    cmd_list_->SetGraphicsRootDescriptorTable(2, SamplerGpuHandle(samp_idx));

    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = RtvHandle(rt.rtv_idx);
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = ds ? DsvHandle(ds->dsv_idx) : D3D12_CPU_DESCRIPTOR_HANDLE{};
    cmd_list_->OMSetRenderTargets(1, &rtv, FALSE, ds ? &dsv : nullptr);

    D3D12_VIEWPORT vp{};
    D3D12_RECT scissor{};
    if (rt.is_main && !active_tv_.IsNative720p()) {
      const PhysicalViewport pv = ScaleLogicalViewport(
          active_tv_, cmd.vp_x, cmd.vp_y, cmd.vp_w, cmd.vp_h, rt.phys_w, rt.phys_h);
      vp.TopLeftX = pv.x;
      vp.TopLeftY = pv.y;
      vp.Width = pv.w;
      vp.Height = pv.h;
      scissor.left = pv.scissor_left;
      scissor.top = pv.scissor_top;
      scissor.right = pv.scissor_right;
      scissor.bottom = pv.scissor_bottom;
    } else {
      vp.TopLeftX = static_cast<float>(cmd.vp_x);
      vp.TopLeftY = static_cast<float>(cmd.vp_y);
      vp.Width = static_cast<float>(cmd.vp_w ? cmd.vp_w : rt.phys_w);
      vp.Height = static_cast<float>(cmd.vp_h ? cmd.vp_h : rt.phys_h);
      scissor.left = static_cast<LONG>(cmd.vp_x);
      scissor.top = static_cast<LONG>(cmd.vp_y);
      scissor.right = static_cast<LONG>(std::min<uint32_t>(rt.phys_w, cmd.vp_x + (cmd.vp_w ? cmd.vp_w : rt.phys_w)));
      scissor.bottom = static_cast<LONG>(std::min<uint32_t>(rt.phys_h, cmd.vp_y + (cmd.vp_h ? cmd.vp_h : rt.phys_h)));
    }
    vp.MinDepth = cmd.vp_minz;
    vp.MaxDepth = cmd.vp_maxz;
    cmd_list_->RSSetViewports(1, &vp);
    cmd_list_->RSSetScissorRects(1, &scissor);

    D3D12_VERTEX_BUFFER_VIEW vbv{};
    vbv.BufferLocation = vb_gpu;
    vbv.SizeInBytes = static_cast<UINT>(vb_bytes);
    vbv.StrideInBytes = sizeof(HostVertex);
    cmd_list_->IASetVertexBuffers(0, 1, &vbv);
    cmd_list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd_list_->DrawInstanced(static_cast<UINT>(verts_scratch_.size()), 1, 0, 0);
  }

  void OnResolve(const ResolveCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    auto sit = rts_.find(cmd.source_id);
    auto dit = rts_.find(cmd.dest_id);
    if (sit == rts_.end() || dit == rts_.end()) return;
    GpuRt& src = sit->second;
    GpuRt& dst = dit->second;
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

    // Clamp copy box to both src and dst extents.
    if (sx0 < 0) { dx0 -= sx0; copy_w += sx0; sx0 = 0; }
    if (sy0 < 0) { dy0 -= sy0; copy_h += sy0; sy0 = 0; }
    if (dx0 < 0) { sx0 -= dx0; copy_w += dx0; dx0 = 0; }
    if (dy0 < 0) { sy0 -= dy0; copy_h += dy0; dy0 = 0; }
    copy_w = std::min<int32_t>(copy_w, std::min<int32_t>(int32_t(src.phys_w) - sx0,
                                                         int32_t(dst.phys_w) - dx0));
    copy_h = std::min<int32_t>(copy_h, std::min<int32_t>(int32_t(src.phys_h) - sy0,
                                                         int32_t(dst.phys_h) - dy0));

    if (copy_w > 0 && copy_h > 0) {
      Transition(src.resource.Get(), src.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
      Transition(dst.resource.Get(), dst.state, D3D12_RESOURCE_STATE_COPY_DEST);

      D3D12_TEXTURE_COPY_LOCATION src_loc{};
      src_loc.pResource = src.resource.Get();
      src_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      src_loc.SubresourceIndex = 0;

      D3D12_TEXTURE_COPY_LOCATION dst_loc{};
      dst_loc.pResource = dst.resource.Get();
      dst_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      dst_loc.SubresourceIndex = 0;

      D3D12_BOX box{};
      box.left = static_cast<UINT>(sx0);
      box.top = static_cast<UINT>(sy0);
      box.right = static_cast<UINT>(sx0 + copy_w);
      box.bottom = static_cast<UINT>(sy0 + copy_h);
      box.front = 0;
      box.back = 1;

      cmd_list_->CopyTextureRegion(&dst_loc, static_cast<UINT>(dx0), static_cast<UINT>(dy0), 0,
                                   &src_loc, &box);
    }

    if (cmd.has_clear_color) {
      GpuRt* ct = &src;
      if (cmd.clear_surface_id) {
        auto cit = rts_.find(cmd.clear_surface_id);
        if (cit != rts_.end()) ct = &cit->second;
      }
      if (ct && ct->rtv_idx != UINT32_MAX) {
        Transition(ct->resource.Get(), ct->state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        cmd_list_->ClearRenderTargetView(RtvHandle(ct->rtv_idx), cmd.clear_color.data(), 0, nullptr);
      }
    }
  }

  void OnPresent(const PresentCmd& cmd) override {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    auto it = rts_.find(cmd.source_id);
    if (it == rts_.end() || it->second.srv_idx == UINT32_MAX) {
      FlushAndWait();
      return;
    }
    GpuRt& src = it->second;
    const TargetViewport tv = GetTargetViewport();
    EnsurePresentResources(tv);
    // Reserve descriptors for both the final draw and the presenter blit.
    if (gpu_srv_cursor_ + 5 > kMaxGpuSrvs) FlushAndWait();
    EnsureCmdOpen();

    Transition(src.resource.Get(), src.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    Transition(shadow_output_.Get(), shadow_output_state_, D3D12_RESOURCE_STATE_RENDER_TARGET);

    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = RtvHandle(shadow_output_rtv_);
    if (tv.vp_x > 0 || tv.vp_y > 0 || tv.vp_w < tv.output_w || tv.vp_h < tv.output_h) {
      const float black[4]{0.0f, 0.0f, 0.0f, 1.0f};
      cmd_list_->ClearRenderTargetView(rtv, black, 0, nullptr);
    }

    const uint32_t table_base = gpu_srv_cursor_;
    gpu_srv_cursor_ += 3;
    device_->CopyDescriptorsSimple(1, GpuSrvCpuHandle(table_base + 0), CpuSrvHandle(src.srv_idx),
                                   D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    device_->CopyDescriptorsSimple(1, GpuSrvCpuHandle(table_base + 1), CpuSrvHandle(gamma_lut_srv_),
                                   D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    device_->CopyDescriptorsSimple(1, GpuSrvCpuHandle(table_base + 2), CpuSrvHandle(0),
                                   D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    ID3D12DescriptorHeap* heaps[2] = {gpu_srv_heap_.Get(), sampler_heap_.Get()};
    cmd_list_->SetDescriptorHeaps(2, heaps);
    cmd_list_->SetGraphicsRootSignature(root_sig_.Get());
    cmd_list_->SetPipelineState(present_pso_.Get());
    cmd_list_->SetGraphicsRootDescriptorTable(1, GpuSrvGpuHandle(table_base));

    cmd_list_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT vp{float(tv.vp_x), float(tv.vp_y), float(tv.vp_w), float(tv.vp_h), 0.0f, 1.0f};
    D3D12_RECT scissor{LONG(tv.vp_x), LONG(tv.vp_y), LONG(tv.vp_x + tv.vp_w), LONG(tv.vp_y + tv.vp_h)};
    cmd_list_->RSSetViewports(1, &vp);
    cmd_list_->RSSetScissorRects(1, &scissor);
    cmd_list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd_list_->DrawInstanced(3, 1, 0, 0);

    // The presenter invokes the refresh callback synchronously. Its resource
    // barrier orders the blit after this draw on the same command list.
    if (auto* presenter = GetNativePresenter()) {
      presenter->RefreshGuestOutput(
          shadow_output_w_, shadow_output_h_, shadow_output_w_, shadow_output_h_,
          [this](rex::ui::Presenter::GuestOutputRefreshContext& ctx) -> bool {
            auto& d3d_ctx =
                static_cast<rex::ui::d3d12::D3D12Presenter::D3D12GuestOutputRefreshContext&>(ctx);
            ID3D12Resource* dst = d3d_ctx.resource_uav_capable();
            if (!dst || !blit_cs_pso_ || !blit_cs_root_sig_) return false;
            Transition(shadow_output_.Get(), shadow_output_state_,
                       D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            D3D12_RESOURCE_STATES dst_state =
                rex::ui::d3d12::D3D12Presenter::kGuestOutputInternalState;
            Transition(dst, dst_state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

            const uint32_t base = gpu_srv_cursor_;
            gpu_srv_cursor_ += 2;
            device_->CopyDescriptorsSimple(1, GpuSrvCpuHandle(base + 0),
                                           CpuSrvHandle(shadow_output_srv_),
                                           D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
            uav.Format = rex::ui::d3d12::D3D12Presenter::kGuestOutputFormat;
            uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
            device_->CreateUnorderedAccessView(dst, nullptr, &uav, GpuSrvCpuHandle(base + 1));

            ID3D12DescriptorHeap* heaps[1] = {gpu_srv_heap_.Get()};
            cmd_list_->SetDescriptorHeaps(1, heaps);
            cmd_list_->SetComputeRootSignature(blit_cs_root_sig_.Get());
            cmd_list_->SetPipelineState(blit_cs_pso_.Get());
            cmd_list_->SetComputeRootDescriptorTable(0, GpuSrvGpuHandle(base + 0));
            cmd_list_->SetComputeRootDescriptorTable(1, GpuSrvGpuHandle(base + 1));
            cmd_list_->Dispatch((shadow_output_w_ + 7) / 8, (shadow_output_h_ + 7) / 8, 1);

            Transition(dst, dst_state, rex::ui::d3d12::D3D12Presenter::kGuestOutputInternalState);
            FlushAndWait();
            d3d_ctx.SetIs8bpc(true);
            return true;
          });
    }
    // With no presenter or a failed refresh, finish the draw for readback.
    if (cmd_open_) FlushAndWait();
    has_presented_frame_ = true;
    EnsureMainRtSizesLocked(GetTargetViewport());
  }

  bool ReadbackOutputRgb(uint32_t& out_width, uint32_t& out_height,
                         std::vector<uint8_t>& out_rgb) override {
    std::lock_guard lock(mutex_);
    if (!initialized_ || !has_presented_frame_) return false;
    EnsureCmdOpen();

    Transition(shadow_output_.Get(), shadow_output_state_, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION src_loc{};
    src_loc.pResource = shadow_output_.Get();
    src_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src_loc.SubresourceIndex = 0;

    D3D12_TEXTURE_COPY_LOCATION dst_loc{};
    dst_loc.pResource = readback_buf_.Get();
    dst_loc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst_loc.PlacedFootprint.Offset = 0;
    dst_loc.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    dst_loc.PlacedFootprint.Footprint.Width = shadow_output_w_;
    dst_loc.PlacedFootprint.Footprint.Height = shadow_output_h_;
    dst_loc.PlacedFootprint.Footprint.Depth = 1;
    dst_loc.PlacedFootprint.Footprint.RowPitch = readback_row_pitch_;

    cmd_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);
    FlushAndWait();

    uint8_t* mapped = nullptr;
    D3D12_RANGE range{0, size_t(readback_row_pitch_) * shadow_output_h_};
    if (FAILED(readback_buf_->Map(0, &range, reinterpret_cast<void**>(&mapped)))) return false;

    out_width = shadow_output_w_;
    out_height = shadow_output_h_;
    out_rgb.resize(size_t(shadow_output_w_) * shadow_output_h_ * 3);
    for (uint32_t y = 0; y < shadow_output_h_; ++y) {
      const uint8_t* src_row = mapped + size_t(y) * readback_row_pitch_;
      uint8_t* dst_row = out_rgb.data() + size_t(y) * shadow_output_w_ * 3;
      for (uint32_t x = 0; x < shadow_output_w_; ++x) {
        dst_row[x * 3 + 0] = src_row[x * 4 + 0];
        dst_row[x * 3 + 1] = src_row[x * 4 + 1];
        dst_row[x * 3 + 2] = src_row[x * 4 + 2];
      }
    }
    D3D12_RANGE empty{0, 0};
    readback_buf_->Unmap(0, &empty);
    return true;
  }

  void Shutdown() override {
    std::lock_guard lock(mutex_);
    if (initialized_) {
      FlushAndWait();
      initialized_ = false;
    }
    rts_.clear();
    tex_cache_.clear();
    psos_.clear();
    present_pso_.Reset();
    blit_cs_pso_.Reset();
    blit_cs_root_sig_.Reset();
    shaders_.clear();
    present_vs_.Reset();
    present_ps_.Reset();
    blit_cs_.Reset();
    deferred_release_.clear();
    deferred_heap_releases_.clear();
    tex_heaps_.clear();
    readback_buf_.Reset();
    shadow_output_.Reset();
    gamma_lut_tex_.Reset();
    if (upload_buf_ && upload_mapped_) {
      upload_buf_->Unmap(0, nullptr);
      upload_mapped_ = nullptr;
    }
    upload_buf_.Reset();
    root_sig_.Reset();
    sampler_heap_.Reset();
    gpu_srv_heap_.Reset();
    cpu_srv_heap_.Reset();
    dsv_heap_.Reset();
    rtv_heap_.Reset();
    cmd_list_.Reset();
    cmd_alloc_.Reset();
    fence_.Reset();
    if (fence_event_) {
      CloseHandle(fence_event_);
      fence_event_ = nullptr;
    }
    if (d3dcompiler_lib_) {
      FreeLibrary(d3dcompiler_lib_);
      d3dcompiler_lib_ = nullptr;
      pfn_d3d_compile_ = nullptr;
    }
  }

 private:
  struct GpuRt {
    RtDesc desc{};
    uint32_t phys_w = 0;
    uint32_t phys_h = 0;
    bool is_main = false;
    ComPtr<ID3D12Resource> resource;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    uint32_t rtv_idx = UINT32_MAX;
    uint32_t dsv_idx = UINT32_MAX;
    uint32_t srv_idx = UINT32_MAX;
  };

  struct GpuTexture {
    ComPtr<ID3D12Resource> resource;
    uint32_t srv_idx = UINT32_MAX;
    uint64_t last_used_seq = 0;
    int32_t heap_idx = -1;
  };

  struct TextureHeapChunk {
    ComPtr<ID3D12Heap> heap;
    uint64_t offset = 0;
    uint64_t size = 0;
    uint32_t live_count = 0;
  };

  D3D12_CPU_DESCRIPTOR_HANDLE RtvHandle(uint32_t idx) const {
    auto h = rtv_heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(idx) * rtv_inc_;
    return h;
  }
  D3D12_CPU_DESCRIPTOR_HANDLE DsvHandle(uint32_t idx) const {
    auto h = dsv_heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(idx) * dsv_inc_;
    return h;
  }
  D3D12_CPU_DESCRIPTOR_HANDLE CpuSrvHandle(uint32_t idx) const {
    auto h = cpu_srv_heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(idx) * srv_inc_;
    return h;
  }
  D3D12_CPU_DESCRIPTOR_HANDLE GpuSrvCpuHandle(uint32_t idx) const {
    auto h = gpu_srv_heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(idx) * srv_inc_;
    return h;
  }
  D3D12_GPU_DESCRIPTOR_HANDLE GpuSrvGpuHandle(uint32_t idx) const {
    auto h = gpu_srv_heap_->GetGPUDescriptorHandleForHeapStart();
    h.ptr += UINT64(idx) * srv_inc_;
    return h;
  }
  D3D12_CPU_DESCRIPTOR_HANDLE SamplerCpuHandle(uint32_t idx) const {
    auto h = sampler_heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(idx) * samp_inc_;
    return h;
  }
  D3D12_GPU_DESCRIPTOR_HANDLE SamplerGpuHandle(uint32_t idx) const {
    auto h = sampler_heap_->GetGPUDescriptorHandleForHeapStart();
    h.ptr += UINT64(idx) * samp_inc_;
    return h;
  }

  uint32_t AllocRtv() {
    if (free_rtvs_.empty()) return UINT32_MAX;
    uint32_t idx = free_rtvs_.back();
    free_rtvs_.pop_back();
    return idx;
  }
  uint32_t AllocDsv() {
    if (free_dsvs_.empty()) return UINT32_MAX;
    uint32_t idx = free_dsvs_.back();
    free_dsvs_.pop_back();
    return idx;
  }
  uint32_t AllocCpuSrv() {
    if (free_cpu_srvs_.empty()) return UINT32_MAX;
    uint32_t idx = free_cpu_srvs_.back();
    free_cpu_srvs_.pop_back();
    return idx;
  }

  void OnRtDestroyUnlocked(uint64_t rt_id) {
    auto it = rts_.find(rt_id);
    if (it == rts_.end()) return;
    if (it->second.resource) deferred_release_.push_back(it->second.resource);
    if (it->second.rtv_idx != UINT32_MAX) deferred_rtvs_.push_back(it->second.rtv_idx);
    if (it->second.dsv_idx != UINT32_MAX) deferred_dsvs_.push_back(it->second.dsv_idx);
    if (it->second.srv_idx != UINT32_MAX) deferred_srvs_.push_back(it->second.srv_idx);
    rts_.erase(it);
  }

  void Transition(ID3D12Resource* res, D3D12_RESOURCE_STATES& cur, D3D12_RESOURCE_STATES dst) {
    if (cur == dst) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = cur;
    b.Transition.StateAfter = dst;
    cmd_list_->ResourceBarrier(1, &b);
    cur = dst;
  }

  void EnsureCmdOpen() {
    if (cmd_open_) return;
    cmd_alloc_->Reset();
    cmd_list_->Reset(cmd_alloc_.Get(), nullptr);
    cmd_open_ = true;
  }

  void FlushAndWait() {
    if (cmd_open_) {
      const HRESULT recorded = cmd_list_->Close();
      cmd_open_ = false;
      ID3D12CommandList* lists[1] = {cmd_list_.Get()};
      queue_->ExecuteCommandLists(1, lists);
      const uint64_t val = ++fence_value_;
      queue_->Signal(fence_.Get(), val);
      if (fence_->GetCompletedValue() < val) {
        fence_->SetEventOnCompletion(val, fence_event_);
        WaitForSingleObject(fence_event_, INFINITE);
      }
      // A lost device completes every fence and draws nothing from then on.
      const HRESULT removed = device_->GetDeviceRemovedReason();
      if ((FAILED(recorded) || FAILED(removed)) && !std::exchange(device_error_logged_, true)) {
        REXLOG_ERROR("PvZ layer render: Direct3D 12 stopped drawing (command list {:08X}, device {:08X})",
                     uint32_t(recorded), uint32_t(removed));
      }
    }
    upload_offset_ = 0;
    gpu_srv_cursor_ = 0;
    deferred_release_.clear();
    for (int32_t hi : deferred_heap_releases_) {
      if (hi >= 0 && static_cast<size_t>(hi) < tex_heaps_.size()) {
        auto& chunk = tex_heaps_[static_cast<size_t>(hi)];
        if (chunk.live_count > 0 && --chunk.live_count == 0) {
          chunk.offset = 0;
        }
      }
    }
    deferred_heap_releases_.clear();
    for (uint32_t i : deferred_rtvs_) free_rtvs_.push_back(i);
    deferred_rtvs_.clear();
    for (uint32_t i : deferred_dsvs_) free_dsvs_.push_back(i);
    deferred_dsvs_.clear();
    for (uint32_t i : deferred_srvs_) free_cpu_srvs_.push_back(i);
    deferred_srvs_.clear();
  }

  D3D12_GPU_VIRTUAL_ADDRESS UploadBytes(const void* data, size_t size, size_t alignment) {
    const size_t aligned = (upload_offset_ + alignment - 1) & ~(alignment - 1);
    if (aligned + size > kUploadRingSize) {
      FlushAndWait();
      EnsureCmdOpen();
      std::memcpy(upload_mapped_, data, size);
      upload_offset_ = size;
      return upload_gpu_base_;
    }
    std::memcpy(upload_mapped_ + aligned, data, size);
    upload_offset_ = aligned + size;
    return upload_gpu_base_ + aligned;
  }

  bool CompileShader(const char* entry, const char* target, ComPtr<ID3DBlob>& out) {
    ComPtr<ID3DBlob> err;
    const size_t len = std::strlen(d3d12::kHlslShaderSource);
    const HRESULT hr = pfn_d3d_compile_(d3d12::kHlslShaderSource, len, "pvz_t23_shaders.hlsl",
                                        nullptr, nullptr, entry, target,
                                        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &err);
    if (FAILED(hr)) {
      REXLOG_ERROR("T23 D3D12: shader compile failed ({} {}): {}", entry, target,
                   err ? static_cast<const char*>(err->GetBufferPointer()) : "unknown");
      return false;
    }
    return true;
  }

  bool CompileAllShaders() {
    struct Entry { ShaderId id; const char* fn; const char* target; };
    constexpr Entry kEntries[] = {
        {ShaderId::kVs0, "vs0_main", "vs_5_0"},
        {ShaderId::kVs1, "vs1_main", "vs_5_0"},
        {ShaderId::kBinkVs, "bink_vs_main", "vs_5_0"},
        {ShaderId::kPs0, "ps0_main", "ps_5_0"},
        {ShaderId::kPs1, "ps1_main", "ps_5_0"},
        {ShaderId::kPs2, "ps2_main", "ps_5_0"},
        {ShaderId::kPs3, "ps3_main", "ps_5_0"},
        {ShaderId::kPs4, "ps4_main", "ps_5_0"},
        {ShaderId::kPs5, "ps5_main", "ps_5_0"},
        {ShaderId::kPs6, "ps6_main", "ps_5_0"},
        {ShaderId::kPs7, "ps7_main", "ps_5_0"},
        {ShaderId::kPs8, "ps8_main", "ps_5_0"},
        {ShaderId::kPs9, "ps9_main", "ps_5_0"},
        {ShaderId::kPs10, "ps10_main", "ps_5_0"},
        {ShaderId::kPs11, "ps11_main", "ps_5_0"},
        {ShaderId::kPs12, "ps12_main", "ps_5_0"},
        {ShaderId::kBinkPs0, "bink_ps0_main", "ps_5_0"},
        {ShaderId::kBinkPs1, "bink_ps1_main", "ps_5_0"},
    };
    for (const auto& e : kEntries) {
      ComPtr<ID3DBlob> blob;
      if (!CompileShader(e.fn, e.target, blob)) return false;
      shaders_[static_cast<uint8_t>(e.id)] = std::move(blob);
    }
    if (!CompileShader("present_vs_main", "vs_5_0", present_vs_)) return false;
    if (!CompileShader("present_ps_main", "ps_5_0", present_ps_)) return false;
    if (!CompileShader("blit_to_presenter_cs", "cs_5_0", blit_cs_)) return false;
    return true;
  }

  bool InitRtResources(GpuRt& rt, bool clear_initial) {
    const bool is_depth = (rt.desc.role == RtRole::kDepthSurface);
    D3D12_HEAP_PROPERTIES def_heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = rt.phys_w;
    rd.Height = rt.phys_h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    D3D12_CLEAR_VALUE cv{};
    if (is_depth) {
      rd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
      rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
      rt.state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
      cv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
      cv.DepthStencil.Depth = 1.0f;
      cv.DepthStencil.Stencil = 0;
    } else {
      rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
      rt.state = D3D12_RESOURCE_STATE_RENDER_TARGET;
      cv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    }

    if (FAILED(device_->CreateCommittedResource(&def_heap, D3D12_HEAP_FLAG_NONE, &rd, rt.state,
                                                &cv, IID_PPV_ARGS(&rt.resource)))) {
      REXLOG_ERROR("T23 D3D12: failed to create RT {} ({}x{})", rt.desc.id, rt.phys_w, rt.phys_h);
      return false;
    }

    EnsureCmdOpen();
    if (is_depth) {
      if (rt.dsv_idx == UINT32_MAX) rt.dsv_idx = AllocDsv();
      if (rt.dsv_idx == UINT32_MAX) return false;
      device_->CreateDepthStencilView(rt.resource.Get(), nullptr, DsvHandle(rt.dsv_idx));
      if (clear_initial) {
        cmd_list_->ClearDepthStencilView(DsvHandle(rt.dsv_idx),
                                         D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                         1.0f, 0, 0, nullptr);
      }
    } else {
      if (rt.rtv_idx == UINT32_MAX) rt.rtv_idx = AllocRtv();
      if (rt.srv_idx == UINT32_MAX) rt.srv_idx = AllocCpuSrv();
      if (rt.rtv_idx == UINT32_MAX || rt.srv_idx == UINT32_MAX) return false;
      device_->CreateRenderTargetView(rt.resource.Get(), nullptr, RtvHandle(rt.rtv_idx));
      D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
      srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.Texture2D.MipLevels = 1;
      device_->CreateShaderResourceView(rt.resource.Get(), &srv, CpuSrvHandle(rt.srv_idx));
      if (clear_initial) {
        const float zero[4]{0.0f, 0.0f, 0.0f, 0.0f};
        cmd_list_->ClearRenderTargetView(RtvHandle(rt.rtv_idx), zero, 0, nullptr);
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
      rt.resource.Reset();
      rt.phys_w = want_w;
      rt.phys_h = want_h;
      InitRtResources(rt, /*clear_initial=*/true);
    }
  }

  bool EnsurePresentResources(const TargetViewport& tv) {
    if (shadow_output_ && shadow_output_w_ == tv.output_w && shadow_output_h_ == tv.output_h) {
      return true;
    }
    FlushAndWait();
    return CreatePresentResources(tv);
  }

  bool CreatePresentResources(const TargetViewport& tv) {
    D3D12_HEAP_PROPERTIES def_heap{D3D12_HEAP_TYPE_DEFAULT};
    const uint32_t out_w = tv.output_w;
    const uint32_t out_h = tv.output_h;
    shadow_output_.Reset();
    readback_buf_.Reset();

    D3D12_RESOURCE_DESC out_desc{};
    out_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    out_desc.Width = out_w;
    out_desc.Height = out_h;
    out_desc.DepthOrArraySize = 1;
    out_desc.MipLevels = 1;
    out_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    out_desc.SampleDesc.Count = 1;
    out_desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE cv{};
    cv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (FAILED(device_->CreateCommittedResource(&def_heap, D3D12_HEAP_FLAG_NONE, &out_desc,
                                                D3D12_RESOURCE_STATE_RENDER_TARGET, &cv,
                                                IID_PPV_ARGS(&shadow_output_)))) return false;
    shadow_output_state_ = D3D12_RESOURCE_STATE_RENDER_TARGET;
    shadow_output_w_ = out_w;
    shadow_output_h_ = out_h;
    if (shadow_output_rtv_ == UINT32_MAX) shadow_output_rtv_ = AllocRtv();
    if (shadow_output_srv_ == UINT32_MAX) shadow_output_srv_ = AllocCpuSrv();
    if (shadow_output_rtv_ == UINT32_MAX || shadow_output_srv_ == UINT32_MAX) return false;
    device_->CreateRenderTargetView(shadow_output_.Get(), nullptr, RtvHandle(shadow_output_rtv_));
    D3D12_SHADER_RESOURCE_VIEW_DESC out_srv{};
    out_srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    out_srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    out_srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    out_srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(shadow_output_.Get(), &out_srv, CpuSrvHandle(shadow_output_srv_));

    readback_row_pitch_ = AlignUp(out_w * 4, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    D3D12_HEAP_PROPERTIES rb_heap{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC rb_desc{};
    rb_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rb_desc.Width = UINT64(readback_row_pitch_) * out_h;
    rb_desc.Height = 1;
    rb_desc.DepthOrArraySize = 1;
    rb_desc.MipLevels = 1;
    rb_desc.Format = DXGI_FORMAT_UNKNOWN;
    rb_desc.SampleDesc.Count = 1;
    rb_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device_->CreateCommittedResource(&rb_heap, D3D12_HEAP_FLAG_NONE, &rb_desc,
                                                D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&readback_buf_)))) return false;

    if (gamma_lut_tex_) return true;

    // 256x1 R8_UNORM Display Gamma PWL LUT texture.
    const auto lut = BuildXbox360DefaultGammaLut();
    D3D12_RESOURCE_DESC lut_desc{};
    lut_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    lut_desc.Width = 256;
    lut_desc.Height = 1;
    lut_desc.DepthOrArraySize = 1;
    lut_desc.MipLevels = 1;
    lut_desc.Format = DXGI_FORMAT_R8_UNORM;
    lut_desc.SampleDesc.Count = 1;
    if (FAILED(device_->CreateCommittedResource(&def_heap, D3D12_HEAP_FLAG_NONE, &lut_desc,
                                                D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&gamma_lut_tex_)))) return false;
    const size_t up_off = (upload_offset_ + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                          ~(size_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) - 1);
    std::memcpy(upload_mapped_ + up_off, lut.data(), 256);
    upload_offset_ = up_off + 256;
    D3D12_TEXTURE_COPY_LOCATION dst_loc{};
    dst_loc.pResource = gamma_lut_tex_.Get();
    dst_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    D3D12_TEXTURE_COPY_LOCATION src_loc{};
    src_loc.pResource = upload_buf_.Get();
    src_loc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src_loc.PlacedFootprint.Offset = up_off;
    src_loc.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8_UNORM;
    src_loc.PlacedFootprint.Footprint.Width = 256;
    src_loc.PlacedFootprint.Footprint.Height = 1;
    src_loc.PlacedFootprint.Footprint.Depth = 1;
    src_loc.PlacedFootprint.Footprint.RowPitch = 256;
    cmd_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);
    D3D12_RESOURCE_STATES lut_state = D3D12_RESOURCE_STATE_COPY_DEST;
    Transition(gamma_lut_tex_.Get(), lut_state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    gamma_lut_srv_ = AllocCpuSrv();
    if (gamma_lut_srv_ == UINT32_MAX) return false;
    D3D12_SHADER_RESOURCE_VIEW_DESC lut_srv{};
    lut_srv.Format = DXGI_FORMAT_R8_UNORM;
    lut_srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    lut_srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    lut_srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(gamma_lut_tex_.Get(), &lut_srv, CpuSrvHandle(gamma_lut_srv_));

    // Present PSO.
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
    pd.pRootSignature = root_sig_.Get();
    pd.VS = {present_vs_->GetBufferPointer(), present_vs_->GetBufferSize()};
    pd.PS = {present_ps_->GetBufferPointer(), present_ps_->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.SampleMask = UINT_MAX;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pd.SampleDesc.Count = 1;
    if (FAILED(device_->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&present_pso_)))) return false;

    // Compute root signature + PSO for Stage B presenter blit (t0 -> u0).
    D3D12_DESCRIPTOR_RANGE cs_srv{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_DESCRIPTOR_RANGE cs_uav{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER cs_params[2]{};
    cs_params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    cs_params[0].DescriptorTable = {1, &cs_srv};
    cs_params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    cs_params[1].DescriptorTable = {1, &cs_uav};
    D3D12_ROOT_SIGNATURE_DESC cs_rs_desc{};
    cs_rs_desc.NumParameters = 2;
    cs_rs_desc.pParameters = cs_params;
    ComPtr<ID3DBlob> cs_rs_blob, cs_rs_err;
    if (FAILED(provider_->SerializeRootSignature(&cs_rs_desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                                 &cs_rs_blob, &cs_rs_err))) return false;
    if (FAILED(device_->CreateRootSignature(0, cs_rs_blob->GetBufferPointer(),
                                            cs_rs_blob->GetBufferSize(),
                                            IID_PPV_ARGS(&blit_cs_root_sig_)))) return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cpd{};
    cpd.pRootSignature = blit_cs_root_sig_.Get();
    cpd.CS = {blit_cs_->GetBufferPointer(), blit_cs_->GetBufferSize()};
    return SUCCEEDED(device_->CreateComputePipelineState(&cpd, IID_PPV_ARGS(&blit_cs_pso_)));
  }

  ID3D12PipelineState* GetOrCreatePso(ShaderId vs, ShaderId ps, uint32_t blend0,
                                      uint32_t depth_ctrl, bool has_ds) {
    PsoKey key{static_cast<uint8_t>(vs), static_cast<uint8_t>(ps), has_ds ? uint8_t(1) : uint8_t(0),
               0, blend0, has_ds ? (depth_ctrl & 0x7Fu) : 0u};
    if (auto it = psos_.find(key); it != psos_.end()) return it->second.Get();

    auto vs_it = shaders_.find(static_cast<uint8_t>(vs));
    auto ps_it = shaders_.find(static_cast<uint8_t>(ps));
    if (vs_it == shaders_.end() || ps_it == shaders_.end()) return nullptr;

    static constexpr D3D12_INPUT_ELEMENT_DESC kLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };

    const auto bs = DecodeBlendState(blend0);
    const auto ds = DecodeDepthState(depth_ctrl);

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = root_sig_.Get();
    d.VS = {vs_it->second->GetBufferPointer(), vs_it->second->GetBufferSize()};
    d.PS = {ps_it->second->GetBufferPointer(), ps_it->second->GetBufferSize()};
    d.InputLayout = {kLayout, _countof(kLayout)};
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = FALSE;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.DSVFormat = has_ds ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_UNKNOWN;
    d.SampleDesc.Count = 1;

    auto& rt_blend = d.BlendState.RenderTarget[0];
    rt_blend.BlendEnable = bs.blend_enable ? TRUE : FALSE;
    rt_blend.SrcBlend = MapBlendFactor(bs.c_src, false);
    rt_blend.DestBlend = MapBlendFactor(bs.c_dst, false);
    rt_blend.BlendOp = MapBlendOp(bs.c_op);
    rt_blend.SrcBlendAlpha = MapBlendFactor(bs.a_src, true);
    rt_blend.DestBlendAlpha = MapBlendFactor(bs.a_dst, true);
    rt_blend.BlendOpAlpha = MapBlendOp(bs.a_op);
    rt_blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    d.DepthStencilState.DepthEnable = (has_ds && ds.z_enable) ? TRUE : FALSE;
    d.DepthStencilState.DepthWriteMask = (has_ds && ds.z_write) ? D3D12_DEPTH_WRITE_MASK_ALL
                                                                : D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthStencilState.DepthFunc = MapDepthFunc(ds.z_func);

    ComPtr<ID3D12PipelineState> pso;
    if (FAILED(device_->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso)))) {
      REXLOG_ERROR("T23 D3D12: CreateGraphicsPipelineState failed vs={} ps={} blend={:08X}",
                   ShaderName(vs), ShaderName(ps), blend0);
      return nullptr;
    }
    ID3D12PipelineState* raw = pso.Get();
    psos_.emplace(key, std::move(pso));
    return raw;
  }

  uint32_t GetOrCreateSampler(const SamplerState& s, uint32_t mip_min, uint32_t mip_max) {
    const uint32_t mip_filter = s.mip_filter();
    const bool use_mips = (mip_filter != 2 && mip_max > 0);
    const int32_t bias_q = use_mips ? static_cast<int32_t>(s.lod_bias() * 32.0f) : 0;
    SamplerKey key{s.clamp_x(), s.clamp_y(), s.mag_filter(), s.min_filter(),
                   use_mips ? mip_filter : 2u, use_mips ? mip_min : 0u,
                   use_mips ? mip_max : 0u, bias_q};
    if (auto it = samplers_.find(key); it != samplers_.end()) return it->second;
    if (sampler_cursor_ >= kMaxSamplers) return 0;

    const uint32_t idx = sampler_cursor_++;
    D3D12_SAMPLER_DESC sd{};
    const D3D12_FILTER_TYPE fmin = (key.min_filter == 0) ? D3D12_FILTER_TYPE_POINT : D3D12_FILTER_TYPE_LINEAR;
    const D3D12_FILTER_TYPE fmag = (key.mag_filter == 0) ? D3D12_FILTER_TYPE_POINT : D3D12_FILTER_TYPE_LINEAR;
    const D3D12_FILTER_TYPE fmip = (key.mip_filter == 1) ? D3D12_FILTER_TYPE_LINEAR : D3D12_FILTER_TYPE_POINT;
    sd.Filter = D3D12_ENCODE_BASIC_FILTER(fmin, fmag, fmip, D3D12_FILTER_REDUCTION_TYPE_STANDARD);
    sd.AddressU = MapAddressMode(key.clamp_x);
    sd.AddressV = MapAddressMode(key.clamp_y);
    sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sd.MipLODBias = use_mips ? (float(bias_q) / 32.0f) : 0.0f;
    sd.MaxAnisotropy = 1;
    sd.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sd.MinLOD = use_mips ? float(key.mip_min) : 0.0f;
    sd.MaxLOD = use_mips ? float(key.mip_max) : 0.0f;
    device_->CreateSampler(&sd, SamplerCpuHandle(idx));
    samplers_.emplace(key, idx);
    return idx;
  }

  uint32_t GetOrUploadTexture(const TextureBinding& tb) {
    if (!tb.valid || tb.mips.empty()) return 0;
    if (auto it = tex_cache_.find(tb.content_key); it != tex_cache_.end()) {
      it->second.last_used_seq = ++tex_use_seq_;
      return it->second.srv_idx;
    }

    // Evict oldest textures if cache exceeds limit.
    if (tex_cache_.size() >= 1024 || free_cpu_srvs_.size() < 16) {
      EvictOldTextures(256);
    }

    const uint32_t fmt = tb.format;
    DXGI_FORMAT dxgi_fmt = DXGI_FORMAT_R8G8B8A8_UNORM;
    bool hw_bc = false;
    bool fallback_rgba8 = false;
    bool single_ch = false;
    uint32_t block_w = 1, block_h = 1, bpb = 4;

    if (fmt == 18 || fmt == 19 || fmt == 20) {
      if ((tb.width % 4) == 0 && (tb.height % 4) == 0) {
        hw_bc = true;
        block_w = 4;
        block_h = 4;
        bpb = (fmt == 18) ? 8 : 16;
        dxgi_fmt = (fmt == 18) ? DXGI_FORMAT_BC1_UNORM
                               : (fmt == 19 ? DXGI_FORMAT_BC2_UNORM : DXGI_FORMAT_BC3_UNORM);
      } else {
        fallback_rgba8 = true;
      }
    } else if (fmt == 2 || fmt == 8 || fmt == 9) {
      dxgi_fmt = DXGI_FORMAT_R8_UNORM;
      single_ch = true;
      bpb = 1;
    } else if (fmt == 3) {
      dxgi_fmt = DXGI_FORMAT_R8G8_UNORM;
      bpb = 2;
    } else if (fmt == 6 || fmt == 7 || fmt == 16 || fmt == 25) {
      dxgi_fmt = DXGI_FORMAT_R8G8B8A8_UNORM;
      bpb = 4;
    } else {
      fallback_rgba8 = true;
    }

    const uint32_t mip_count = static_cast<uint32_t>(tb.mips.size());
    D3D12_HEAP_PROPERTIES def_heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = tb.width;
    rd.Height = tb.height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = static_cast<UINT16>(mip_count);
    rd.Format = dxgi_fmt;
    rd.SampleDesc.Count = 1;

    ComPtr<ID3D12Resource> res;
    int32_t heap_idx = -1;
    const D3D12_RESOURCE_ALLOCATION_INFO alloc = device_->GetResourceAllocationInfo(0, 1, &rd);
    if (alloc.SizeInBytes > 0 && alloc.SizeInBytes <= kTexHeapMaxAlloc) {
      const uint64_t align = std::max<uint64_t>(alloc.Alignment, 65536ull);
      for (size_t i = 0; i < tex_heaps_.size(); ++i) {
        auto& chunk = tex_heaps_[i];
        const uint64_t aligned = (chunk.offset + align - 1ull) & ~(align - 1ull);
        if (aligned + alloc.SizeInBytes <= chunk.size) {
          if (SUCCEEDED(device_->CreatePlacedResource(chunk.heap.Get(), aligned, &rd,
                                                      D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                      IID_PPV_ARGS(&res)))) {
            chunk.offset = aligned + alloc.SizeInBytes;
            ++chunk.live_count;
            heap_idx = static_cast<int32_t>(i);
            break;
          }
        }
      }
      if (!res) {
        D3D12_HEAP_DESC hd{};
        hd.SizeInBytes = kTexHeapChunkSize;
        hd.Properties = def_heap;
        hd.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
        hd.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
        ComPtr<ID3D12Heap> new_heap;
        if (SUCCEEDED(device_->CreateHeap(&hd, IID_PPV_ARGS(&new_heap)))) {
          if (SUCCEEDED(device_->CreatePlacedResource(new_heap.Get(), 0, &rd,
                                                      D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                      IID_PPV_ARGS(&res)))) {
            heap_idx = static_cast<int32_t>(tex_heaps_.size());
            tex_heaps_.push_back(TextureHeapChunk{std::move(new_heap), alloc.SizeInBytes,
                                                  kTexHeapChunkSize, 1u});
          }
        }
      }
    }
    if (!res) {
      if (FAILED(device_->CreateCommittedResource(&def_heap, D3D12_HEAP_FLAG_NONE, &rd,
                                                  D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                  IID_PPV_ARGS(&res)))) {
        REXLOG_ERROR("T23 D3D12: failed to create texture {}x{} fmt={}", tb.width, tb.height, fmt);
        return 0;
      }
    }

    for (uint32_t m = 0; m < mip_count; ++m) {
      const auto& mip = tb.mips[m];
      const uint8_t* src_bytes = mip.data;
      size_t src_size = mip.size;
      if (tb.endian != 0 || fallback_rgba8) {
        tex_upload_scratch_.assign(mip.data, mip.data + mip.size);
        ApplyEndianSwap(tex_upload_scratch_, tb.endian);
        if (fallback_rgba8) {
          tex_upload_scratch_ =
              DecodeFallbackToRgba8(tex_upload_scratch_, mip.width, mip.height, fmt, tb.swizzle);
        }
        src_bytes = tex_upload_scratch_.data();
        src_size = tex_upload_scratch_.size();
      }

      const uint32_t bx = (mip.width + block_w - 1) / block_w;
      const uint32_t by = (mip.height + block_h - 1) / block_h;
      const uint32_t src_row_bytes = bx * bpb;
      const uint32_t dst_row_pitch = AlignUp(src_row_bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
      const size_t total_upload = size_t(dst_row_pitch) * by;

      size_t aligned_off = (upload_offset_ + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                           ~(size_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) - 1);
      if (aligned_off + total_upload > kUploadRingSize) {
        FlushAndWait();
        EnsureCmdOpen();
        aligned_off = 0;
      }
      for (uint32_t y = 0; y < by; ++y) {
        const size_t src_off = size_t(y) * src_row_bytes;
        const size_t copy_len = (src_off + src_row_bytes <= src_size) ? src_row_bytes : 0;
        if (copy_len) {
          std::memcpy(upload_mapped_ + aligned_off + size_t(y) * dst_row_pitch,
                      src_bytes + src_off, copy_len);
        }
      }
      upload_offset_ = aligned_off + total_upload;

      D3D12_TEXTURE_COPY_LOCATION dst_loc{};
      dst_loc.pResource = res.Get();
      dst_loc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      dst_loc.SubresourceIndex = m;

      D3D12_TEXTURE_COPY_LOCATION src_loc{};
      src_loc.pResource = upload_buf_.Get();
      src_loc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
      src_loc.PlacedFootprint.Offset = aligned_off;
      src_loc.PlacedFootprint.Footprint.Format = dxgi_fmt;
      src_loc.PlacedFootprint.Footprint.Width = hw_bc ? AlignUp(mip.width, 4) : mip.width;
      src_loc.PlacedFootprint.Footprint.Height = hw_bc ? AlignUp(mip.height, 4) : mip.height;
      src_loc.PlacedFootprint.Footprint.Depth = 1;
      src_loc.PlacedFootprint.Footprint.RowPitch = dst_row_pitch;

      cmd_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);
    }

    D3D12_RESOURCE_STATES st = D3D12_RESOURCE_STATE_COPY_DEST;
    Transition(res.Get(), st, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    const uint32_t srv_idx = AllocCpuSrv();
    if (srv_idx == UINT32_MAX) return 0;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = dxgi_fmt;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = fallback_rgba8
                                      ? D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING
                                      : BuildShader4ComponentMapping(tb.swizzle, single_ch);
    srv.Texture2D.MipLevels = mip_count;
    device_->CreateShaderResourceView(res.Get(), &srv, CpuSrvHandle(srv_idx));

    tex_cache_.emplace(tb.content_key, GpuTexture{std::move(res), srv_idx, ++tex_use_seq_, heap_idx});
    return srv_idx;
  }

  void EvictOldTextures(size_t count) {
    std::vector<std::pair<uint64_t, uint64_t>> items;
    items.reserve(tex_cache_.size());
    for (const auto& [k, v] : tex_cache_) items.emplace_back(v.last_used_seq, k);
    std::sort(items.begin(), items.end());
    const size_t n = std::min(count, items.size());
    for (size_t i = 0; i < n; ++i) {
      auto it = tex_cache_.find(items[i].second);
      if (it != tex_cache_.end()) {
        deferred_release_.push_back(it->second.resource);
        deferred_srvs_.push_back(it->second.srv_idx);
        if (it->second.heap_idx >= 0) {
          deferred_heap_releases_.push_back(it->second.heap_idx);
        }
        tex_cache_.erase(it);
      }
    }
  }

  void DrawSolidRectClear(GpuRt& rt, const std::array<int32_t, 4>& rect,
                          const std::array<float, 4>& color) {
    const int32_t x0 = std::clamp<int32_t>(rect[0], 0, int32_t(rt.desc.width));
    const int32_t y0 = std::clamp<int32_t>(rect[1], 0, int32_t(rt.desc.height));
    const int32_t x1 = std::clamp<int32_t>(rect[2], x0, int32_t(rt.desc.width));
    const int32_t y1 = std::clamp<int32_t>(rect[3], y0, int32_t(rt.desc.height));
    if (x0 >= x1 || y0 >= y1) return;

    // Replace blend: c_src=1, c_op=0, c_dst=0, a_src=1, a_op=0, a_dst=0 -> 0x00010001.
    ID3D12PipelineState* pso = GetOrCreatePso(ShaderId::kVs1, ShaderId::kPs1, 0x00010001u, 0, false);
    if (!pso) return;

    DrawUniforms cb{};
    cb.vp_params[2] = float(rt.desc.width);
    cb.vp_params[3] = float(rt.desc.height);
    const D3D12_GPU_VIRTUAL_ADDRESS cb_gpu = UploadBytes(&cb, sizeof(cb), 256);

    auto make_v = [&](float x, float y) -> HostVertex {
      HostVertex v{};
      v.pos[0] = x; v.pos[1] = y; v.pos[2] = 0.0f; v.pos[3] = 1.0f;
      v.col[0] = color[0]; v.col[1] = color[1]; v.col[2] = color[2]; v.col[3] = color[3];
      return v;
    };
    const HostVertex quad[6] = {
        make_v(float(x0), float(y0)), make_v(float(x1), float(y0)), make_v(float(x0), float(y1)),
        make_v(float(x1), float(y0)), make_v(float(x1), float(y1)), make_v(float(x0), float(y1)),
    };
    const D3D12_GPU_VIRTUAL_ADDRESS vb_gpu = UploadBytes(quad, sizeof(quad), 16);

    cmd_list_->SetGraphicsRootSignature(root_sig_.Get());
    cmd_list_->SetPipelineState(pso);
    cmd_list_->SetGraphicsRootConstantBufferView(0, cb_gpu);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = RtvHandle(rt.rtv_idx);
    cmd_list_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT vp{0.0f, 0.0f, float(rt.phys_w), float(rt.phys_h), 0.0f, 1.0f};
    D3D12_RECT sc{x0, y0, x1, y1};
    if (rt.is_main && !active_tv_.IsNative720p() && rt.desc.width && rt.desc.height) {
      const double sx = double(rt.phys_w) / double(rt.desc.width);
      const double sy = double(rt.phys_h) / double(rt.desc.height);
      sc.left = std::clamp<LONG>(static_cast<LONG>(std::llround(double(x0) * sx)), 0, LONG(rt.phys_w));
      sc.top = std::clamp<LONG>(static_cast<LONG>(std::llround(double(y0) * sy)), 0, LONG(rt.phys_h));
      sc.right = std::clamp<LONG>(static_cast<LONG>(std::llround(double(x1) * sx)), sc.left, LONG(rt.phys_w));
      sc.bottom = std::clamp<LONG>(static_cast<LONG>(std::llround(double(y1) * sy)), sc.top, LONG(rt.phys_h));
    }
    cmd_list_->RSSetViewports(1, &vp);
    cmd_list_->RSSetScissorRects(1, &sc);
    D3D12_VERTEX_BUFFER_VIEW vbv{vb_gpu, sizeof(quad), sizeof(HostVertex)};
    cmd_list_->IASetVertexBuffers(0, 1, &vbv);
    cmd_list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd_list_->DrawInstanced(6, 1, 0, 0);
  }

  std::mutex mutex_;
  rex::ui::d3d12::D3D12Provider* provider_ = nullptr;
  ID3D12Device* device_ = nullptr;
  ID3D12CommandQueue* queue_ = nullptr;
  bool inject_error_ = false;
  bool initialized_ = false;
  bool cmd_open_ = false;
  bool device_error_logged_ = false;
  bool has_presented_frame_ = false;

  HMODULE d3dcompiler_lib_ = nullptr;
  pD3DCompile pfn_d3d_compile_ = nullptr;

  UINT rtv_inc_ = 0, dsv_inc_ = 0, srv_inc_ = 0, samp_inc_ = 0;

  ComPtr<ID3D12CommandAllocator> cmd_alloc_;
  ComPtr<ID3D12GraphicsCommandList> cmd_list_;
  ComPtr<ID3D12Fence> fence_;
  HANDLE fence_event_ = nullptr;
  uint64_t fence_value_ = 0;

  ComPtr<ID3D12DescriptorHeap> rtv_heap_;
  ComPtr<ID3D12DescriptorHeap> dsv_heap_;
  ComPtr<ID3D12DescriptorHeap> cpu_srv_heap_;
  ComPtr<ID3D12DescriptorHeap> gpu_srv_heap_;
  ComPtr<ID3D12DescriptorHeap> sampler_heap_;

  std::vector<uint32_t> free_rtvs_, free_dsvs_, free_cpu_srvs_;
  uint32_t gpu_srv_cursor_ = 0;
  uint32_t sampler_cursor_ = 0;

  ComPtr<ID3D12Resource> upload_buf_;
  uint8_t* upload_mapped_ = nullptr;
  D3D12_GPU_VIRTUAL_ADDRESS upload_gpu_base_ = 0;
  size_t upload_offset_ = 0;

  ComPtr<ID3D12RootSignature> root_sig_;
  ComPtr<ID3D12RootSignature> blit_cs_root_sig_;
  std::unordered_map<uint8_t, ComPtr<ID3DBlob>> shaders_;
  ComPtr<ID3DBlob> present_vs_, present_ps_, blit_cs_;
  std::unordered_map<PsoKey, ComPtr<ID3D12PipelineState>, PsoKeyHash> psos_;
  ComPtr<ID3D12PipelineState> present_pso_;
  ComPtr<ID3D12PipelineState> blit_cs_pso_;
  std::unordered_map<SamplerKey, uint32_t, SamplerKeyHash> samplers_;

  std::unordered_map<uint64_t, GpuRt> rts_;
  std::unordered_map<uint64_t, GpuTexture> tex_cache_;
  uint64_t tex_use_seq_ = 0;

  ComPtr<ID3D12Resource> shadow_output_;
  D3D12_RESOURCE_STATES shadow_output_state_ = D3D12_RESOURCE_STATE_COMMON;
  uint32_t shadow_output_rtv_ = UINT32_MAX;
  uint32_t shadow_output_srv_ = UINT32_MAX;
  uint32_t shadow_output_w_ = kLogicalScreenWidth;
  uint32_t shadow_output_h_ = kLogicalScreenHeight;
  TargetViewport active_tv_{};
  ComPtr<ID3D12Resource> readback_buf_;
  uint32_t readback_row_pitch_ = 0;

  ComPtr<ID3D12Resource> gamma_lut_tex_;
  uint32_t gamma_lut_srv_ = UINT32_MAX;

  std::vector<TextureHeapChunk> tex_heaps_;
  std::vector<int32_t> deferred_heap_releases_;
  std::vector<ComPtr<ID3D12Resource>> deferred_release_;
  std::vector<uint32_t> deferred_rtvs_, deferred_dsvs_, deferred_srvs_;
  std::vector<HostVertex> verts_scratch_;
  std::vector<uint8_t> tex_upload_scratch_;
};

}  // namespace

std::unique_ptr<ISeamSink> CreateD3D12Backend(rex::ui::GraphicsProvider* provider,
                                              bool inject_error) {
  auto* d3d12_provider = static_cast<rex::ui::d3d12::D3D12Provider*>(provider);
  auto backend = std::make_unique<D3D12Backend>(d3d12_provider, inject_error);
  if (!backend->Initialize()) return nullptr;
  return backend;
}

}  // namespace pvz::render

#endif  // _WIN32
