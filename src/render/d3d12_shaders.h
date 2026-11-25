#pragma once
// T23: Complete HLSL catalog of all 18 Xbox 360 PvZ shaders + Display Gamma PWL Present pass.
// Semantics verified in T21b (docs/native-port/render-seam.md, tools/render_seam_player.cpp).

namespace pvz::render::d3d12 {

inline constexpr const char* kHlslShaderSource = R"HLSL(
cbuffer DrawCB : register(b0) {
  float4 vs_c0;
  float4 vp_params;    // x=vp_x, y=vp_y, z=vp_w, w=vp_h
  float4 pa_params;    // x=vport_scale, y=off_x, z=off_y, w=inject_x_shift
  float4 depth_params; // x=vp_minz, y=vp_maxz, z=vs_id, w=ps_id
  float4 ps_c[68];
};

Texture2D<float4> tex0 : register(t0);
Texture2D<float4> tex1 : register(t1);
Texture2D<float4> tex2 : register(t2);
SamplerState samp0 : register(s0);

struct VSInput {
  float4 pos : POSITION;
  float4 col : COLOR;
  float2 uv  : TEXCOORD0;
};

struct PSInput {
  float4 pos : SV_POSITION;
  float4 col : COLOR;
  float2 uv  : TEXCOORD0;
};

float4 TransformPosition(float4 p) {
  float px = p.x;
  float py = p.y;
  float pz = p.z;
  float pw = p.w;
  if (pa_params.x > 0.5) {
    float shift_ndc = (pa_params.w * 2.0) / max(vp_params.z, 1.0);
    return float4(px + shift_ndc * pw, py, pz, pw);
  }
  float sx = px + pa_params.y + pa_params.w;
  float sy = py + pa_params.z;
  float ndc_x = ((sx - vp_params.x) / max(vp_params.z, 1.0)) * 2.0 - 1.0;
  float ndc_y = 1.0 - ((sy - vp_params.y) / max(vp_params.w, 1.0)) * 2.0;
  float z_span = depth_params.y - depth_params.x;
  float ndc_z = (abs(z_span) > 1e-6) ? ((pz - depth_params.x) / z_span) : pz;
  float w_val = (abs(pw) > 1e-6) ? pw : 1.0;
  return float4(ndc_x * w_val, ndc_y * w_val, ndc_z * w_val, w_val);
}

PSInput vs0_main(VSInput input) {
  PSInput o;
  float4 p = input.pos;
  p.x = p.x * vs_c0.z + vs_c0.x;
  p.y = p.y * vs_c0.w + vs_c0.y;
  o.pos = TransformPosition(p);
  o.col = input.col;
  o.uv = input.uv;
  return o;
}

PSInput vs1_main(VSInput input) {
  PSInput o;
  o.pos = TransformPosition(input.pos);
  o.col = input.col;
  o.uv = input.uv;
  return o;
}

PSInput bink_vs_main(VSInput input) {
  PSInput o;
  o.pos = TransformPosition(float4(input.pos.xyz, 1.0));
  o.col = input.col;
  o.uv = input.uv;
  return o;
}

float4 ps0_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  float a = t.a * input.col.a;
  if (ps_c[50].x > 0.0) {
    return float4(input.col.rgb, a);
  }
  return float4(t.rgb * input.col.rgb, a);
}

float4 ps1_main(PSInput input) : SV_TARGET {
  return input.col;
}

float4 ps2_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  float4 tv = t * input.col;
  float lum = dot(tv.rgb, float3(0.299, 0.587, 0.114));
  float k = -ps_c[1].z * 2.0 + 1.0;
  float scale = ps_c[1].y * 2.0;
  return float4(lerp(tv.rgb, lum.xxx, k) * scale, tv.a);
}

float4 ps3_main(PSInput input) : SV_TARGET {
  float y_val = tex0.Sample(samp0, input.uv).r;
  float u_val = tex1.Sample(samp0, input.uv * 0.5).r;
  float v_val = tex2.Sample(samp0, input.uv * 0.5).r;
  float y16 = 1.164 * y_val - 0.07275;
  float r = y16 + 1.596 * v_val - 0.798;
  float g = y16 - (0.391 * u_val - 0.1955) - (0.813 * v_val - 0.4065);
  float b = y16 + 2.018 * u_val - 1.009;
  return float4(float3(r, g, b) * input.col.rgb, input.col.a);
}

float4 ps4_main(PSInput input) : SV_TARGET {
  float4 yuv = tex0.Sample(samp0, input.uv);
  float y16 = 1.164 * yuv.r - 0.07275;
  float r = y16 + 1.596 * yuv.b - 0.798;
  float g = y16 - (0.391 * yuv.g - 0.1955) - (0.813 * yuv.b - 0.4065);
  float b = y16 + 2.018 * yuv.g - 1.009;
  return float4(float3(r, g, b) * input.col.rgb, input.col.a);
}

float4 ps5_main(PSInput input) : SV_TARGET {
  float4 sum = float4(0, 0, 0, 0);
  [unroll]
  for (int i = 0; i < 16; ++i) {
    sum += tex0.Sample(samp0, input.uv + ps_c[i].xy);
  }
  return sum * 0.0625;
}

float4 ps6_main(PSInput input) : SV_TARGET {
  float4 sum = float4(0, 0, 0, 0);
  [unroll]
  for (int i = 0; i < 13; ++i) {
    sum += tex0.Sample(samp0, input.uv + ps_c[i].xy) * ps_c[16 + i];
  }
  return sum;
}

float4 ps7_main(PSInput input) : SV_TARGET {
  float4 sum = float4(0, 0, 0, 0);
  [unroll]
  for (int i = 0; i < 16; ++i) {
    sum += tex0.Sample(samp0, input.uv + ps_c[0].xy * float(i));
  }
  return sum * 0.0625;
}

float4 SampleClampedPs8(float2 uv) {
  if (uv.x > ps_c[66].x || uv.y > ps_c[66].y || uv.x < ps_c[67].x || uv.y < ps_c[67].y) {
    return float4(0, 0, 0, 0);
  }
  return tex0.Sample(samp0, uv);
}

float4 ps8_main(PSInput input) : SV_TARGET {
  float w = ps_c[64].x;
  float h = ps_c[64].y;
  float iw = ps_c[65].x;
  float ih = ps_c[65].y;
  float ix = floor(input.uv.x * w);
  float iy = floor(input.uv.y * h);
  float u0 = ix * iw;
  float v0 = iy * ih;
  float u1 = u0 + iw;
  float v1 = v0 + ih;
  float4 c00 = SampleClampedPs8(float2(u0, v0));
  float4 c10 = SampleClampedPs8(float2(u1, v0));
  float4 c01 = SampleClampedPs8(float2(u0, v1));
  float4 c11 = SampleClampedPs8(float2(u1, v1));
  float fx = input.uv.x * w - ix;
  float fy = input.uv.y * h - iy;
  float4 top = lerp(c00, c10, fx);
  float4 bot = lerp(c01, c11, fx);
  return lerp(top, bot, fy) * input.col;
}

float4 ps9_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  float3 m = t.rgb * input.col.rgb;
  float d = (m.r + m.g + m.b) * 0.495;
  return float4(m * 0.3 + d, t.a * input.col.a);
}

float4 ps10_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  float3 m = t.rgb * input.col.rgb;
  float d = (m.r + m.g + m.b) * 0.33;
  return float4(m * 0.2 + d, t.a * input.col.a);
}

float4 ps11_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  return float4(input.col.rgb, t.a * input.col.a);
}

float4 ps12_main(PSInput input) : SV_TARGET {
  float4 t = tex0.Sample(samp0, input.uv);
  float inv = 1.0 - ps_c[0].a;
  return float4(t.rgb * input.col.rgb * inv + ps_c[0].rgb * ps_c[0].a, t.a * input.col.a);
}

float4 bink_ps0_main(PSInput input) : SV_TARGET {
  float y = tex0.Sample(samp0, input.uv).r;
  float cb = tex1.Sample(samp0, input.uv).r;
  float cr = tex2.Sample(samp0, input.uv).r;
  return float4(
      1.16438 * y + 1.59603 * cr - 0.870788,
      1.16438 * y - 0.393316 * cb - 0.813391 * cr + 0.53058,
      1.16438 * y + 2.01624 * cb - 1.08089,
      1.0);
}

float4 bink_ps1_main(PSInput input) : SV_TARGET {
  float y = tex0.Sample(samp0, input.uv).r;
  float cb = tex1.Sample(samp0, input.uv).r;
  float cr = tex2.Sample(samp0, input.uv).r;
  return float4(
      1.16438 * y + 1.79265 * cr - 0.9691,
      1.16438 * y - 0.213238 * cb - 0.533004 * cr + 0.300347,
      1.16438 * y + 2.11242 * cb - 1.12898,
      1.0);
}

// Present pass: exact 1:1 texel fetch + Xbox 360 Display Gamma PWL LUT (256x1 R8_UNORM in tex1).
struct PresentVSOut {
  float4 pos : SV_POSITION;
  float2 uv  : TEXCOORD0;
};

PresentVSOut present_vs_main(uint vid : SV_VertexID) {
  PresentVSOut o;
  float2 uv = float2((vid << 1) & 2, vid & 2);
  o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
  o.uv = uv;
  return o;
}

float4 present_ps_main(PresentVSOut input) : SV_TARGET {
  uint src_w = 1;
  uint src_h = 1;
  tex0.GetDimensions(src_w, src_h);
  int2 coord = clamp(int2(floor(input.uv * float2(src_w, src_h))),
                     int2(0, 0), int2(int(src_w) - 1, int(src_h) - 1));
  float4 src = tex0.Load(int3(coord, 0));
  int ir = clamp(int(floor(src.r * 255.0 + 0.5)), 0, 255);
  int ig = clamp(int(floor(src.g * 255.0 + 0.5)), 0, 255);
  int ib = clamp(int(floor(src.b * 255.0 + 0.5)), 0, 255);
  float r = tex1.Load(int3(ir, 0, 0)).r;
  float g = tex1.Load(int3(ig, 0, 0)).r;
  float b = tex1.Load(int3(ib, 0, 0)).r;
  return float4(r, g, b, 1.0);
}

// Compute shader for Stage B: copies the PWL-adjusted RGBA8 frame into the
// SDK D3D12Presenter's R10G10B10A2_UNORM UAV guest-output texture.
RWTexture2D<float4> presenter_out : register(u0);

[numthreads(8, 8, 1)]
void blit_to_presenter_cs(uint3 dtid : SV_DispatchThreadID) {
  uint dst_w = 0;
  uint dst_h = 0;
  presenter_out.GetDimensions(dst_w, dst_h);
  if (dtid.x >= dst_w || dtid.y >= dst_h) return;
  float4 c = tex0.Load(int3(dtid.xy, 0));
  presenter_out[dtid.xy] = float4(c.rgb, 1.0);
}
)HLSL";

}  // namespace pvz::render::d3d12
