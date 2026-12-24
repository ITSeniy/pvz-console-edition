// T21/T21b: independent seam/XDK counters and replayable, address-free render stream.
// Xbox evidence, format and specifications: docs/native-port/render-seam.md.
#include "render_seam_trace.h"
#include "diagnostic_policy.h"
#include "render_trace.h"
#include "guest_memory.h"
#include "native_log.h"
#include "portable_hash.h"
#include "render/native_renderer.h"
#include "render/xenos_common.h"
#include <rex/hook.h>
#include <rex/cvar.h>
#include <rex/system/kernel_state.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

REXCVAR_DEFINE_STRING(pvz_render_seam_trace, "", "Diagnostics", "T21 address-free render seam JSONL and content blobs")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_UINT32(pvz_render_seam_steps, 5000, "Diagnostics", "T21 complete logical-step draws to record")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_UINT32(pvz_render_seam_start_step, 0, "Diagnostics", "T21 first step; zero selects the replay's first wait_title (owner-approved loading gate)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(pvz_render_seam_poison, -1, "Diagnostics", "T21 only: fill fresh CRT malloc and XDK physical allocations with this byte (0..255; -1 off)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DECLARE(bool, pvz_replay_frame_locked);
REXCVAR_DECLARE(std::string, pvz_input_replay);
REXCVAR_DECLARE(std::string, pvz_deterministic_seed);
namespace pvz { extern std::atomic<uint64_t> replay_step; }
namespace pvz::native {
bool T14HoldRenderUpdate();
int64_t T14RenderClockSeconds();
bool RenderSeamTracing() {
  static const bool enabled = !REXCVAR_GET(pvz_render_seam_trace).empty();
  return enabled;
}
}

namespace t21 {
using pvz::guest::Read;
thread_local std::vector<uint32_t> scopes;
thread_local unsigned xdk_depth = 0;

std::atomic<uint64_t> drawn_step{0}, completed_step{0};
std::atomic<uint64_t> last_root_return{0}, skipped_draws{0};
std::recursive_mutex mutex;
std::ofstream output;
std::ofstream blob_data, blob_index;
std::filesystem::path blobs;
uint64_t frames = 0;
bool prelude_emitted = false;
std::atomic<bool> finalized{false};
uint64_t active_step = 0;
std::vector<std::string> step_commands;
std::set<std::string> written_blobs;

struct Counts { uint64_t calls = 0, outside = 0; std::map<uint32_t, uint64_t> outside_lr; };
std::map<uint32_t, Counts> seam_counts, xdk_counts;
struct TextureSnapshot {
  std::vector<uint8_t> bytes;
  std::string description, json;
};
std::map<uint32_t, TextureSnapshot> textures;

uint64_t texture_base_matches = 0, texture_base_mismatches = 0;
std::atomic<uint64_t> poisoned_mallocs{0}, poisoned_physical{0};

int Poison() {
  static const int value = [] {
    const auto v = REXCVAR_GET(pvz_render_seam_poison);
    if (v < -1 || v > 255) throw std::runtime_error("T21 pvz_render_seam_poison must be -1..255");
    return pvz::native::RenderSeamTracing() ? v : -1;
  }();
  return value;
}

std::map<uint32_t, std::array<uint8_t, 24>> viewports;
std::vector<uint8_t> last_state;
std::string last_state_hash;

// Verified Xbox 360 shader catalog from .cache/pvz-image.bin (824E643C..824E656C and 822DD9D8).
struct KnownShader {
  const char* name;
  bool is_vs;
  const char* ucode_sha256;
};
constexpr std::array<KnownShader, 18> kKnownShaders{{
    {"vs0",      true,  "4654bc6c617207fd936b7428fd0fc015f20450ceb48e31c62d091509c01df645"},
    {"vs1",      true,  "fc62197475dbd5ead184d8004063b359f66c1cd2fca1e96ec262a2528a72393c"},
    {"ps0",      false, "2a754c07baaf3ad50520a099cdfaa5c165ad3c517b55d44c4706c06318832ee5"},
    {"ps1",      false, "a876096d00742e718f660fa4b8711515684c3b47fd54b3fbfce0c2678f09ea00"},
    {"ps2",      false, "a5427ce952aa7d3ddbf49911c231b5a17c9ed6b88e4489d0a3bf51d05e69ebee"},
    {"ps3",      false, "e092ac258577544e923e71a16cb577fb132737692b4ae15f0463dffeeb3ee578"},
    {"ps4",      false, "33ed6042d06594a67b7dffe3118b14a3582773ae76e0856160d8a45f0a538740"},
    {"ps5",      false, "2fcf830d72c3ca403054e92dad5c557b6263db0c380ce07d7e28c8ca4a2041f1"},
    {"ps6",      false, "72d41ee0f5f4e099492d00c0d4cc0565b5e84f159d94c5e318357a980a8186b8"},
    {"ps7",      false, "3ef80e8d5d510b4509eb19d704826283369fdb8edec017995463be746d70f512"},
    {"ps8",      false, "0d82e0e1f7e7cca202e4c53399473ba8b5441198c8a5afc5b38b362ab3e6cc22"},
    {"ps9",      false, "3227b2f69219149bc5da42eaa20bc9cfe504d80ae59c63672299738ab3c9693e"},
    {"ps10",     false, "30cbccc12801c621a43b604e215544b0c88eb7570432c488a4b091ac286d9cb2"},
    {"ps11",     false, "e1147edbed750b6a01574c2189bb2016beb7f153e3d9be896050be5ed7569de1"},
    {"ps12",     false, "2e5a9efb4d596860a7fc1e78efcbf96b1233e1b5546705dfbe8535caa23b5e1d"},
    {"bink_vs",  true,  "b88a0cadefb415d93a12db89b588f4e60981972193c654c9bc523c02eb2fc4bf"},
    {"bink_ps0", false, "b319cc8e2d3d0258158958c02d57b2aab54c495de1e1586eaa3d858cfb3da65d"},
    {"bink_ps1", false, "628b90b14d538f4c481bd1233e3a489c5881c1a112f72e80102bc7ff3fac5d52"},
}};
std::unordered_map<uint32_t, std::string> vs_names, ps_names;

// Render target & surface lifecycle tracking (no raw guest pointers ever leave this file).
struct RtSpec {
  enum class Role { ColorSurface, DepthSurface, ResolveTexture } role = Role::ColorSurface;
  uint32_t width = 0, height = 0, format = 0, tiled = 0, pitch_pixels = 0, msaa = 0, edram_base = 0;
  uint64_t seq = 0;
  uint64_t id = 0;          // 0 until emitted into the JSONL stream (rt/<id>).
  bool created = false;     // rt_create emitted into JSONL stream and not yet destroyed.
  bool written = false;     // Cleared, drawn to, or resolved into since creation.
  uint64_t live_id = 0;     // Independent ID for in-process T23 native backend.
  bool live_created = false;
};
uint64_t next_rt_seq = 1;
uint64_t next_rt_id = 1;
uint64_t next_live_rt_id = 1;
std::unordered_map<uint32_t, RtSpec> rt_specs;
std::map<uint64_t, uint32_t> live_rt_by_id;  // rt/<id> -> guest ptr (or 0 if finalized)

struct LiveTextureCacheEntry {
  std::array<uint32_t, 6> fetch{};
  bool dirty = true;
  uint64_t content_key = 0;
  uint32_t width = 0, height = 0, format = 0, endian = 0, swizzle = 0, mip_min = 0, mip_max = 0;
  bool tiled = false;
  std::vector<uint8_t> extracted;
  struct Span { uint32_t level, w, h; size_t offset, len; };
  std::vector<Span> spans;
};
std::unordered_map<uint32_t, LiveTextureCacheEntry> live_textures;

void MarkLiveTextureDirty(uint32_t texture) {
  if (!texture) return;
  if (auto it = live_textures.find(texture); it != live_textures.end()) {
    it->second.dirty = true;
  }
}

bool LiveSinkActive() {
  return pvz::render::IsNativeRenderActive();
}

pvz::render::RtRole ToRenderRtRole(RtSpec::Role r) {
  switch (r) {
    case RtSpec::Role::ColorSurface: return pvz::render::RtRole::kColorSurface;
    case RtSpec::Role::DepthSurface: return pvz::render::RtRole::kDepthSurface;
    case RtSpec::Role::ResolveTexture: return pvz::render::RtRole::kResolveTexture;
  }
  return pvz::render::RtRole::kColorSurface;
}

// Pre-StartStep offscreen render passes keyed by surface/texture guest pointer so only
// deterministic live offscreen caches are replayed into the stream prelude.
struct PrePass {
  uint64_t resolve_seq = 0;
  std::vector<std::string> commands;
  std::set<uint32_t> deps;
};
uint64_t next_pre_pass_seq = 1;
std::unordered_map<uint32_t, PrePass> pre_surface_passes;
std::unordered_map<uint32_t, PrePass> pre_resolved_passes;
uint32_t last_display_swap_tex = 0;

std::string Hash(const void* data, size_t size) {
  pvz::PortableHasher hasher(pvz::HashAlgorithm::kSha256);
  hasher.Update(data, size);
  return hasher.Hex();
}

uint64_t StartStep() {
  static const uint64_t value = []() -> uint64_t {
    if (const auto explicit_step = REXCVAR_GET(pvz_render_seam_start_step)) return explicit_step;
    std::ifstream replay(REXCVAR_GET(pvz_input_replay));
    std::string line;
    while (std::getline(replay, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty() && line.front() != '#' && line.ends_with(",wait_title"))
        return std::max<uint64_t>(1, std::stoull(line.substr(0, line.find(','))));
    }
    throw std::runtime_error("T21 fixed-step replay has no wait_title gate");
  }();
  return value;
}

std::string Hex(const uint8_t* p, size_t n) {
  constexpr char digits[] = "0123456789abcdef";
  std::string s; s.reserve(n * 2);
  for (size_t i = 0; i < n; ++i) { s += digits[p[i] >> 4]; s += digits[p[i] & 15]; }
  return s;
}

std::string Blob(const void* data, size_t size) {
  const auto hash = Hash(data, size);
  if (written_blobs.insert(hash).second) {
    const auto offset = blob_data.tellp();
    if (offset < 0) throw std::runtime_error("T21 invalid blob offset");
    blob_data.write(static_cast<const char*>(data), std::streamsize(size));
    blob_index << fmt::format("{{\"sha256\":\"{}\",\"offset\":{},\"size\":{}}}\n", hash, uint64_t(offset), size);
    if (!blob_data || !blob_index) throw std::runtime_error("T21 cannot write content blob");
  }
  return hash;
}

const char* RoleName(RtSpec::Role r) {
  switch (r) {
    case RtSpec::Role::ColorSurface: return "color_surface";
    case RtSpec::Role::DepthSurface: return "depth_surface";
    case RtSpec::Role::ResolveTexture: return "resolve_texture";
  }
  return "color_surface";
}

bool IsDepthD3dFormat(uint32_t fmt) {
  const uint32_t f = fmt & 0x3f;
  return f == 22 || f == 23 || f == 54;
}

RtSpec SpecFromSurface(uint8_t* b, uint32_t surf) {
  RtSpec s;
  const uint32_t w24 = Read(b, surf + 0x18);
  const uint32_t w28 = Read(b, surf + 0x1c);
  const uint32_t w36 = Read(b, surf + 0x24);
  const uint32_t w40 = Read(b, surf + 0x28);
  s.width = ((w36 >> 18) & 0x3fff) + 1;
  s.height = ((w36 >> 3) & 0x7fff) + 1;
  s.format = w40 & 0x3f;
  s.msaa = w24 & 3;
  s.edram_base = w28 & 0xfff;
  s.role = IsDepthD3dFormat(s.format) ? RtSpec::Role::DepthSurface : RtSpec::Role::ColorSurface;
  return s;
}

RtSpec SpecFromTexture(uint8_t* b, uint32_t tex) {
  RtSpec s;
  const uint32_t fetch0 = Read(b, tex + 0x1c);
  const uint32_t fetch1 = Read(b, tex + 0x20);
  const uint32_t size = Read(b, tex + 0x24);
  s.role = RtSpec::Role::ResolveTexture;
  s.width = (size & 8191) + 1;
  s.height = ((size >> 13) & 8191) + 1;
  s.format = fetch1 & 63;
  s.tiled = (fetch0 >> 31) & 1;
  s.pitch_pixels = ((fetch0 >> 22) & 511) * 32;
  return s;
}

RtSpec& RegisterRt(uint32_t ptr, RtSpec spec) {
  auto [it, inserted] = rt_specs.try_emplace(ptr, std::move(spec));
  if (inserted) it->second.seq = next_rt_seq++;
  return it->second;
}

std::string MakeRtCreateCmd(const RtSpec& spec) {
  return fmt::format(
      "{{\"op\":\"rt_create\",\"target\":\"rt/{}\",\"role\":\"{}\",\"width\":{},\"height\":{},"
      "\"format\":{},\"tiled\":{},\"pitch_pixels\":{},\"msaa\":{},\"edram_base\":{}}}",
      spec.id, RoleName(spec.role), spec.width, spec.height, spec.format,
      spec.tiled, spec.pitch_pixels, spec.msaa, spec.edram_base);
}

// Ensures rt/<id> is assigned and rt_create has been emitted into `out` before use.
std::string EnsureRtEmitted(uint8_t* b, uint32_t ptr, RtSpec::Role fallback_role, std::vector<std::string>& out) {
  auto it = rt_specs.find(ptr);
  if (it == rt_specs.end()) {
    RtSpec spec = (fallback_role == RtSpec::Role::ResolveTexture) ? SpecFromTexture(b, ptr) : SpecFromSurface(b, ptr);
    if (fallback_role != RtSpec::Role::ResolveTexture) spec.role = fallback_role;
    it = rt_specs.emplace(ptr, std::move(spec)).first;
    it->second.seq = next_rt_seq++;
  }
  auto& spec = it->second;
  if (!spec.id) {
    spec.id = next_rt_id++;
  }
  if (!spec.created) {
    spec.created = true;
    live_rt_by_id[spec.id] = ptr;
    out.push_back(MakeRtCreateCmd(spec));
  }
  return fmt::format("rt/{}", spec.id);
}

std::string RtRefIfTracked(uint32_t ptr) {
  auto it = rt_specs.find(ptr);
  if (it == rt_specs.end() || !it->second.id) return "";
  return fmt::format("rt/{}", it->second.id);
}

std::string MatchShader(uint8_t* b, uint32_t shader_bin, bool is_vs) {
  const uint32_t ucode_off = Read(b, shader_bin + 4);
  const uint32_t ucode_size = Read(b, shader_bin + 8);
  if (ucode_size > 1024 * 1024) throw std::runtime_error("T21b invalid shader ucode size");
  const auto digest = Hash(b + shader_bin + ucode_off, ucode_size);
  for (const auto& s : kKnownShaders) {
    if (s.is_vs == is_vs && digest == s.ucode_sha256) return s.name;
  }
  REXLOG_ERROR("T21b uncatalogued {} shader addr={:08X} size={} sha256={}", is_vs ? "VS" : "PS", shader_bin, ucode_size, digest);
  return fmt::format("uncatalogued_{}_{}", is_vs ? "vs" : "ps", digest.substr(0, 12));
}

bool PsUsesTexture(std::string_view ps, uint32_t slot) {
  if (ps == "ps1" || ps == "null") return false;
  if (slot == 0) return true;
  if (slot == 1 || slot == 2) return ps == "ps3" || ps == "bink_ps0" || ps == "bink_ps1";
  return false;
}

void FinalizeTrace();

void Open() {
  if (output.is_open()) return;
  pvz::native::ValidateRenderDiagnosticSeed();
  const std::filesystem::path path(REXCVAR_GET(pvz_render_seam_trace));
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
  blobs = path; blobs += ".blobs";
  std::filesystem::create_directories(blobs);
  blob_data.open(blobs / "data.bin", std::ios::binary | std::ios::trunc);
  blob_index.open(blobs / "index.jsonl", std::ios::binary | std::ios::trunc);
  if (!blob_data || !blob_index) throw std::runtime_error("T21 cannot open blob store");
  output.open(path, std::ios::binary | std::ios::trunc);
  if (!output) throw std::runtime_error("T21 cannot open trace");
  output << "{\"record\":\"header\",\"schema\":4,\"selection\":\"first-frame-cycle-after-each-logical-step-from-wait-title\",\"first_step\":" << StartStep() << ","
      "\"image_sha256\":\"27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea\","
      "\"vertex_endian\":\"big\",\"texture_base\":\"xdk-gpu-address-822C78E4\","
      "\"rng_policy\":\"crt-initial-seed-and-particle-encounter-id\",\"replayable\":true}\n";
  std::atexit([] {
    std::lock_guard lock(mutex);
    try {
      if (output.is_open() && !finalized.load()) FinalizeTrace();
    } catch (const std::exception& e) {
      pvz::native::FailRenderDiagnostic(e.what());
    }
  });
}

void EmitPreludeIfNeeded(uint8_t* b) {
  if (prelude_emitted) return;
  Open();
  prelude_emitted = true;
  std::vector<std::string> prelude_cmds;
  // Emit pre-StartStep resolved offscreen textures in chronological resolve order,
  // excluding transient loading-screen swapchain resolves.
  std::vector<std::pair<uint64_t, uint32_t>> sorted_resolved;
  for (const auto& [tex_ptr, pass] : pre_resolved_passes) {
    if (tex_ptr == last_display_swap_tex) continue;
    if (!rt_specs.contains(tex_ptr)) continue;
    sorted_resolved.emplace_back(pass.resolve_seq, tex_ptr);
  }
  std::sort(sorted_resolved.begin(), sorted_resolved.end());
  for (const auto& [seq, tex_ptr] : sorted_resolved) {
    (void)seq;
    const auto& pass = pre_resolved_passes[tex_ptr];
    std::vector<std::pair<uint64_t, uint32_t>> deps;
    for (uint32_t d : pass.deps) {
      auto dit = rt_specs.find(d);
      if (dit != rt_specs.end()) deps.emplace_back(dit->second.seq, d);
    }
    std::sort(deps.begin(), deps.end());
    for (const auto& [dseq, dptr] : deps) {
      (void)dseq;
      EnsureRtEmitted(b, dptr, rt_specs[dptr].role, prelude_cmds);
    }
    EnsureRtEmitted(b, tex_ptr, RtSpec::Role::ResolveTexture, prelude_cmds);
    for (const auto& cmd : pass.commands) prelude_cmds.push_back(cmd);
  }
  pre_surface_passes.clear();
  pre_resolved_passes.clear();
  output << "{\"record\":\"prelude\",\"commands\":[";
  for (size_t i = 0; i < prelude_cmds.size(); ++i) output << (i ? "," : "") << prelude_cmds[i];
  output << "]}\n";
  output.flush();
}

void CountsJson(const char* name, const std::map<uint32_t, Counts>& table) {
  output << ",\"" << name << "\":["; bool comma = false;
  for (const auto& [address, n] : table) {
    output << (comma ? "," : "") << fmt::format("{{\"address\":\"{:08X}\",\"calls\":{},\"outside\":{},\"outside_lr\":[", address, n.calls, n.outside);
    bool inner = false;
    for (const auto& [lr, count] : n.outside_lr) {
      output << (inner ? "," : "") << fmt::format("{{\"lr\":\"{:08X}\",\"calls\":{}}}", lr, count); inner = true;
    }
    output << "]}"; comma = true;
  }
  output << "]";
}

void FinalizeTrace() {
  if (finalized.load() || !output.is_open()) return;
  finalized.store(true);
  if (!step_commands.empty() && active_step) {
    // Discard an incomplete trailing frame rather than emitting partial commands without a step completion.
    step_commands.clear();
  }
  std::vector<std::string> teardown_cmds;
  for (const auto& [id, ptr] : live_rt_by_id) {
    (void)ptr;
    teardown_cmds.push_back(fmt::format("{{\"op\":\"rt_destroy\",\"target\":\"rt/{}\"}}", id));
  }
  live_rt_by_id.clear();
  for (auto& [ptr, spec] : rt_specs) { (void)ptr; spec.created = false; }
  output << "{\"record\":\"teardown\",\"commands\":[";
  for (size_t i = 0; i < teardown_cmds.size(); ++i) output << (i ? "," : "") << teardown_cmds[i];
  output << "]}\n";
  output << "{\"record\":\"totals\",\"frames\":" << frames << "}\n";
  output.flush();
  blob_data.flush();
  blob_index.flush();
  std::ofstream audit(std::filesystem::path(REXCVAR_GET(pvz_render_seam_trace) + ".audit.json"), std::ios::binary);
  output.swap(audit);
  output << "{\"record\":\"audit\",\"frames\":" << frames << ",\"skipped_duplicate_draws\":" << skipped_draws.load()
      << ",\"crt_initial_seeds\":" << pvz::native::RenderDiagnosticCounts().initial_seeds
      << ",\"crt_particle_reseeds\":" << pvz::native::RenderDiagnosticCounts().particle_reseeds
      << ",\"particle_ids\":" << pvz::native::RenderDiagnosticCounts().particle_ids
      << ",\"poison\":" << Poison() << ",\"poisoned_mallocs\":" << poisoned_mallocs.load()
      << ",\"poisoned_physical\":" << poisoned_physical.load()
      << ",\"texture_base_matches\":" << texture_base_matches << ",\"texture_base_mismatches\":" << texture_base_mismatches;
  CountsJson("seam", seam_counts); CountsJson("xdk", xdk_counts);
  output << "}\n";
  if (!output) throw std::runtime_error("T21 audit write failed");
  output.flush();
  if (!output) throw std::runtime_error("T21 audit flush failed");
  output.swap(audit);
  if (!output) throw std::runtime_error("T21 trace write failed");
  REXLOG_INFO("PvZ render seam completed steps {}", frames);
}

void FlushStepFrame(uint64_t step) {
  if (!prelude_emitted || !active_step || active_step != step || finalized) return;
  blob_data.flush();
  blob_index.flush();
  if (!blob_data || !blob_index) throw std::runtime_error("T21 blob flush failed");
  output << "{\"record\":\"frame\",\"step\":" << step << ",\"commands\":[";
  for (size_t i = 0; i < step_commands.size(); ++i) output << (i ? "," : "") << step_commands[i];
  output << "]}\n";
  step_commands.clear();
  active_step = 0;
  ++frames;
  if (frames == REXCVAR_GET(pvz_render_seam_steps)) {
    FinalizeTrace();
  } else {
    output.flush();
    if (!output) throw std::runtime_error("T21 trace write failed");
  }
}

// Xenos texture format geometry and 2D Xbox 360 detiling matching rexglue-sdk/src/graphics/pipeline/texture/util.cpp.
struct FormatSpec {
  uint32_t block_w = 0;
  uint32_t block_h = 0;
  uint32_t bpb = 0;
  uint32_t bpb_log2 = 0;
};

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
  if (log2_size > 4 + mip) { x_blocks = 0; y_blocks = 0; return false; }
  uint32_t packed_base = log2_size > 4 ? (log2_size - 4) : 0;
  uint32_t packed_mip = mip - packed_base;
  if (packed_mip < 3) {
    if (log2_w > log2_h) { x_blocks = 0; y_blocks = 16 >> packed_mip; }
    else { x_blocks = 16 >> packed_mip; y_blocks = 0; }
  } else {
    if (log2_w > log2_h) { x_blocks = (1u << (log2_w - packed_base)) >> (packed_mip - 2); y_blocks = 0; }
    else { x_blocks = 0; y_blocks = (1u << (log2_h - packed_base)) >> (packed_mip - 2); }
  }
  x_blocks /= spec.block_w;
  y_blocks /= spec.block_h;
  return true;
}

void ExtractLevelBytes(const uint8_t* src, uint32_t level_w, uint32_t level_h, uint32_t pitch_blocks,
                       bool tiled, uint32_t offset_x_blocks, uint32_t offset_y_blocks,
                       const FormatSpec& spec, std::vector<uint8_t>& out) {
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
      std::copy_n(src + size_t(offset_y_blocks + y) * src_stride + x_byte_off, row_bytes, dst + size_t(y) * row_bytes);
    }
  } else {
    for (uint32_t y = 0; y < by_count; ++y) {
      for (uint32_t x = 0; x < bx_count; ++x) {
        const int32_t off = GetTiledOffset2D(int32_t(offset_x_blocks + x), int32_t(offset_y_blocks + y),
                                             pitch_blocks, spec.bpb_log2);
        std::copy_n(src + off, spec.bpb, dst + (size_t(y) * bx_count + x) * spec.bpb);
      }
    }
  }
}

uint32_t GuestGpuAddress(uint32_t addr_field_dword) {
  return (addr_field_dword & 0x1ffff000u) + (((addr_field_dword >> 20) + 0x200u) & 0x1000u);
}

std::string Texture(uint8_t* b, uint32_t texture, bool is_rt_texture) {
  if (!texture) return "null";
  const uint32_t fetch0 = Read(b, texture + 0x1c), fetch1 = Read(b, texture + 0x20);
  const uint32_t size = Read(b, texture + 0x24);
  const uint32_t fetch3 = Read(b, texture + 0x28);
  const uint32_t fetch4 = Read(b, texture + 0x2c);
  const uint32_t fetch5 = Read(b, texture + 0x30);
  const uint32_t width = (size & 8191) + 1, height = ((size >> 13) & 8191) + 1;
  const uint32_t format = fetch1 & 63, endian = (fetch1 >> 6) & 3;
  const uint32_t swizzle = fetch3 & 0x1fff;
  const bool tiled = (fetch0 >> 31) != 0;
  const uint32_t pitch_pixels = ((fetch0 >> 22) & 511) * 32;
  const uint32_t mip_min = (fetch4 >> 2) & 15, mip_max = (fetch4 >> 6) & 15;
  const bool packed_mips = ((fetch5 >> 11) & 1) != 0;
  const uint32_t dim = (fetch5 >> 9) & 3;

  // GPU-resolved render-target textures get their pixels inside the stream from clear/draw/resolve.
  if (is_rt_texture) {
    const std::string rt_ref = RtRefIfTracked(texture);
    return fmt::format(
        "{{\"rt\":\"{}\",\"width\":{},\"height\":{},\"format\":{},\"endian\":{},\"swizzle\":{},\"tiled\":{},\"mip_min\":{},\"mip_max\":{}}}",
        rt_ref, width, height, format, endian, swizzle, tiled ? 1 : 0, mip_min, mip_max);
  }

  const FormatSpec spec = GetFormatSpec(format);
  if (!spec.bpb || dim != 1 || width > 8192 || height > 8192 || pitch_pixels < width)
    return fmt::format("{{\"unsupported_format\":{},\"tiled\":{},\"dim\":{},\"width\":{},\"height\":{}}}",
                       format, tiled ? 1 : 0, dim, width, height);

  const uint32_t base_pitch_blocks = pitch_pixels / spec.block_w;
  const uint32_t base_tiled_pitch = AlignUp(base_pitch_blocks, 32);
  const uint32_t base_stride_check = tiled ? base_tiled_pitch * spec.bpb : base_pitch_blocks * spec.bpb;
  const uint32_t rows = (height + spec.block_h - 1) / spec.block_h;
  if (uint64_t(base_stride_check) * rows > 64 * 1024 * 1024)
    throw std::runtime_error("T21 invalid texture extent");

  const uint32_t base_phys = GuestGpuAddress(fetch1);
  const auto* base_src = rex::system::kernel_memory()->TranslatePhysical(base_phys);

  uint32_t packed_level = packed_mips ? GetPackedMipLevel(width, height) : UINT32_MAX;
  uint32_t base_x_off = 0, base_y_off = 0;
  if (packed_level == 0) GetPackedMipOffset(width, height, spec, 0, base_x_off, base_y_off);

  std::vector<uint8_t> extracted;
  ExtractLevelBytes(base_src, width, height, tiled ? base_tiled_pitch : base_pitch_blocks,
                    tiled, base_x_off, base_y_off, spec, extracted);
  const size_t base_byte_len = extracted.size();

  struct MipSpan { uint32_t level, w, h; size_t offset, len; };
  std::vector<MipSpan> mip_spans;
  const uint32_t max_possible_mip = Log2Ceil(std::max(width, height));
  const uint32_t clamped_mip_max = std::min(mip_max, max_possible_mip);
  const uint32_t mip_addr_bits = fetch5 >> 12;
  if (clamped_mip_max > 0 && (mip_addr_bits != 0 || packed_mips)) {
    const uint32_t mip_base_phys = mip_addr_bits ? GuestGpuAddress(fetch5) : base_phys;
    const auto* mip_base_src = rex::system::kernel_memory()->TranslatePhysical(mip_base_phys);
    uint32_t slab_offset = 0;
    uint32_t packed_slab_offset = 0;
    uint32_t packed_pitch_blocks = 0;
    const bool has_separate_mip_chain = mip_addr_bits != 0;
    if (has_separate_mip_chain || packed_level == 0) {
      for (uint32_t lvl = 1; lvl <= clamped_mip_max; ++lvl) {
        const uint32_t lw = std::max(width >> lvl, 1u);
        const uint32_t lh = std::max(height >> lvl, 1u);
        const uint32_t pow_w = std::max(NextPow2(width) >> lvl, 1u);
        const uint32_t pow_h = std::max(NextPow2(height) >> lvl, 1u);
        if (packed_mips && lvl >= packed_level) {
          if (lvl == packed_level) {
            packed_slab_offset = slab_offset;
            const uint32_t pb = AlignUp(AlignUp(pow_w, spec.block_w) / spec.block_w, 32);
            packed_pitch_blocks = (!tiled) ? (AlignUp(pb * spec.bpb, 256) / spec.bpb) : pb;
          }
          uint32_t px = 0, py = 0;
          GetPackedMipOffset(width, height, spec, lvl, px, py);
          const uint8_t* lvl_src = (packed_level == 0) ? base_src : (mip_base_src + packed_slab_offset);
          const uint32_t pitch_b = (packed_level == 0) ? (tiled ? base_tiled_pitch : base_pitch_blocks) : packed_pitch_blocks;
          const size_t off = extracted.size();
          ExtractLevelBytes(lvl_src, lw, lh, pitch_b, tiled, px, py, spec, extracted);
          mip_spans.push_back({lvl, lw, lh, off, extracted.size() - off});
        } else if (has_separate_mip_chain) {
          const uint32_t pb = AlignUp(AlignUp(pow_w, spec.block_w) / spec.block_w, 32);
          const uint32_t pitch_b = (!tiled) ? (AlignUp(pb * spec.bpb, 256) / spec.bpb) : pb;
          const uint32_t rows_aligned = AlignUp(AlignUp(pow_h, spec.block_h) / spec.block_h, 32);
          const size_t off = extracted.size();
          ExtractLevelBytes(mip_base_src + slab_offset, lw, lh, pitch_b, tiled, 0, 0, spec, extracted);
          mip_spans.push_back({lvl, lw, lh, off, extracted.size() - off});
          slab_offset += AlignUp(pitch_b * spec.bpb * rows_aligned, 4096);
        }
      }
    }
  }

  auto& snapshot = textures[texture];
  const auto description = fmt::format("{}/{}/{}/{}/{}/{}/{}", width, height, format, endian, swizzle,
                                       tiled ? 1 : 0, mip_spans.size());
  if (snapshot.description == description && snapshot.bytes == extracted) {
    return snapshot.json;
  }
  snapshot.bytes = std::move(extracted);
  const auto base_hash = Blob(snapshot.bytes.data(), base_byte_len);
  std::string mips_json;
  std::string mips_id_part;
  if (!mip_spans.empty()) {
    mips_json = ",\"mips\":[";
    for (size_t i = 0; i < mip_spans.size(); ++i) {
      const auto& m = mip_spans[i];
      const auto mhash = Blob(snapshot.bytes.data() + m.offset, m.len);
      mips_json += fmt::format("{}{{\"level\":{},\"width\":{},\"height\":{},\"pixels_sha256\":\"{}\"}}",
                               i ? "," : "", m.level, m.w, m.h, mhash);
      mips_id_part += "/" + mhash;
    }
    mips_json += "]";
  }
  const auto id = fmt::format("{}/{}/{}/{}/{}/{}{}", width, height, format, endian, swizzle, base_hash, mips_id_part);
  snapshot.description = description;
  snapshot.json = fmt::format(
      "{{\"id\":\"{}\",\"pixels_sha256\":\"{}\",\"width\":{},\"height\":{},\"format\":{},\"endian\":{},\"swizzle\":{},\"tiled\":{},\"mip_min\":{},\"mip_max\":{}{}}}",
      Hash(id.data(), id.size()), base_hash, width, height, format, endian, swizzle, tiled ? 1 : 0,
      mip_min, mip_max, mips_json);
  return snapshot.json;
}

bool ShouldRecordActiveStep(uint64_t step) {
  return step >= StartStep() && step > completed_step.load() && frames < REXCVAR_GET(pvz_render_seam_steps);
}

void RecordRtDestroyIfActive(uint32_t ptr, uint64_t step) {
  auto it = rt_specs.find(ptr);
  if (it == rt_specs.end()) return;
  if (it->second.created && prelude_emitted && !finalized) {
    const uint64_t id = it->second.id;
    live_rt_by_id.erase(id);
    if (ShouldRecordActiveStep(step)) {
      active_step = step;
      step_commands.push_back(fmt::format("{{\"op\":\"rt_destroy\",\"target\":\"rt/{}\"}}", id));
    }
  }
  pre_surface_passes.erase(ptr);
  pre_resolved_passes.erase(ptr);
  rt_specs.erase(it);
}

void Draw(const PPCContext& c, uint8_t* b) {
  const uint64_t step = pvz::replay_step.load();
  const bool pre_phase = !prelude_emitted && step < StartStep();
  const bool active_phase = ShouldRecordActiveStep(step);
  if (!pre_phase && !active_phase) return;
  if (active_phase) {
    EmitPreludeIfNeeded(b);
    active_step = step;
  }

  const uint64_t size = uint64_t(c.r5.u32) * c.r7.u32;
  if (size > 16 * 1024 * 1024 || !c.r6.u32 || c.r7.u32 != 32) {
    REXLOG_ERROR("T21 unsupported vertex extent count={} r6={:08X} stride={}", c.r5.u32, c.r6.u32, c.r7.u32);
    throw std::runtime_error("T21 unsupported vertex extent");
  }
  const auto device = c.r3.u32;
  const uint32_t active_rt0 = Read(b, device + 0x3148);
  if (!active_rt0) {
    REXLOG_ERROR("T21b draw without active render target");
    throw std::runtime_error("T21b draw without active render target");
  }
  const bool in_offscreen =
      (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DDC38)) ||
      (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DDFE8)) ||
      (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824A3BE0));
  if (pre_phase && !in_offscreen && !pre_surface_passes.contains(active_rt0)) return;

  const uint32_t vs_ptr = Read(b, device + 0x3248);
  const uint32_t ps_ptr = Read(b, device + 0x3244);
  auto vs_it = vs_names.find(vs_ptr);
  auto ps_it = ps_names.find(ps_ptr);
  if (vs_it == vs_names.end() || ps_it == ps_names.end()) {
    REXLOG_ERROR("T21b unbound/unknown shader vs={:08X} ps={:08X}", vs_ptr, ps_ptr);
    throw std::runtime_error(fmt::format("T21b unbound/unknown shader vs={:08X} ps={:08X}", vs_ptr, ps_ptr));
  }
  const std::string& vs_name = vs_it->second;
  const std::string& ps_name = ps_it->second;

  const uint32_t depth_ctrl = Read(b, device + 0x2934);
  const uint32_t active_ds = (depth_ctrl & 7) ? Read(b, device + 0x3158) : 0;

  // The XDK table at device+31B0 stores the texture objects for samplers 0..5.
  const bool uses_tex0 = PsUsesTexture(ps_name, 0);
  const uint32_t bound_texture = uses_tex0 ? Read(b, device + 0x31b0) : 0;
  if (bound_texture) {
    const uint32_t fetch1 = Read(b, bound_texture + 0x20);
    const uint32_t gpu = GuestGpuAddress(fetch1);
    ++(gpu == (Read(b, device + 0x484) & 0xfffff000) ? texture_base_matches : texture_base_mismatches);
  }
  const bool is_rt_tex = bound_texture != 0 && rt_specs.contains(bound_texture);
  const auto texture = Texture(b, bound_texture, is_rt_tex);

  std::string extra_textures;
  if (PsUsesTexture(ps_name, 1)) {
    const uint32_t t1 = Read(b, device + 0x31b4), t2 = Read(b, device + 0x31b8);
    extra_textures = fmt::format(",\"textures\":[{},{}]",
        Texture(b, t1, t1 && rt_specs.contains(t1)),
        Texture(b, t2, t2 && rt_specs.contains(t2)));
  }

  // Validate active vertex declaration: FLOAT4@0, D3DCOLOR@16, FLOAT2@20, stride 32 (4 padding bytes excluded).
  const auto declaration = Read(b, device + 0x2ed8);
  constexpr uint32_t offsets[]{0, 16, 20};
  constexpr uint32_t types[]{0x001a23a6, 0x00182886, 0x002a23b9};
  if (!declaration || Read(b, declaration + 0x18) != 3) {
    REXLOG_ERROR("T21 unsupported vertex declaration decl={:08X}", declaration);
    throw std::runtime_error("T21 unsupported vertex declaration");
  }
  for (uint32_t i = 0; i < 3; ++i)
    if (Read(b, declaration + 0x34 + i * 12) != offsets[i] || Read(b, declaration + 0x38 + i * 12) != types[i]) {
      REXLOG_ERROR("T21 unsupported vertex attr i={} off={} type={:08X}", i, Read(b, declaration + 0x34 + i * 12), Read(b, declaration + 0x38 + i * 12));
      throw std::runtime_error("T21 unsupported vertex attributes");
    }
  std::vector<uint8_t> vertex_bytes(size_t(size), 0);
  for (uint32_t i = 0; i < c.r5.u32; ++i)
    std::copy_n(b + c.r6.u32 + i * 32, 28, vertex_bytes.data() + i * 32);
  const auto vertices = Blob(vertex_bytes.data(), vertex_bytes.size());

  std::array<uint32_t, 6> sampler{};
  for (uint32_t i = 0; i < 6; ++i) sampler[i] = uses_tex0 ? Read(b, device + 0x480 + i * 4) : 0;
  sampler[1] &= 0xfff; sampler[5] &= 0xfff;

  constexpr size_t constants_size = 0x2000; // VS +780..177F, PS +1780..277F.
  std::vector<uint8_t> state(constants_size + 0x30);
  std::copy_n(b + device + 0x780, constants_size, state.data());
  std::copy_n(b + device + 0x2934, 0x30, state.data() + constants_size);
  if ((depth_ctrl & 7) == 0)
    std::fill_n(state.data() + constants_size + 12, 4, uint8_t(0));
  if (last_state != state) {
    last_state_hash = Blob(state.data(), state.size());
    last_state = std::move(state);
  }
  const auto viewport = viewports.find(device);
  if (viewport == viewports.end()) {
    REXLOG_ERROR("T21 unobserved viewport device={:08X}", device);
    throw std::runtime_error("T21 unobserved viewport");
  }

  if (pre_phase) {
    // Preserve pre-StartStep offscreen draws inside Canvas / render-to-image scopes (or passes started by Clear).
    const bool in_offscreen =
        (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DDC38)) ||
        (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DDFE8)) ||
        (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824A3BE0));
    auto sit = pre_surface_passes.find(active_rt0);
    if (sit == pre_surface_passes.end()) {
      if (!in_offscreen) return;
      RegisterRt(active_rt0, SpecFromSurface(b, active_rt0));
      sit = pre_surface_passes.emplace(active_rt0, PrePass{}).first;
    }
    if (bound_texture && is_rt_tex) {
      if (!pre_resolved_passes.contains(bound_texture)) return;
      sit->second.deps.insert(bound_texture);
      for (uint32_t d : pre_resolved_passes[bound_texture].deps) sit->second.deps.insert(d);
    }
    RegisterRt(active_rt0, SpecFromSurface(b, active_rt0));
    if (!rt_specs[active_rt0].id) rt_specs[active_rt0].id = next_rt_id++;
    rt_specs[active_rt0].written = true;
    sit->second.deps.insert(active_rt0);
    if (active_ds) {
      RegisterRt(active_ds, SpecFromSurface(b, active_ds));
      if (!rt_specs[active_ds].id) rt_specs[active_ds].id = next_rt_id++;
      rt_specs[active_ds].written = true;
      sit->second.deps.insert(active_ds);
    }
    const std::string rt_ref = fmt::format("rt/{}", rt_specs[active_rt0].id);
    const std::string ds_json = active_ds ? fmt::format("\"rt/{}\"", rt_specs[active_ds].id) : "null";
    const std::string rt_tex_json = is_rt_tex ? fmt::format("\"rt/{}\"", rt_specs[bound_texture].id ? rt_specs[bound_texture].id : (rt_specs[bound_texture].id = next_rt_id++)) : "null";
    sit->second.commands.push_back(fmt::format(
        "{{\"op\":\"draw\",\"seam\":\"{:08X}\",\"vs\":\"{}\",\"ps\":\"{}\",\"target\":\"{}\",\"depth\":{},\"primitive\":{},\"count\":{},\"stride\":{},"
        "\"vertices_sha256\":\"{}\",\"texture\":{}{},\"sampler\":[{},{},{},{},{},{}],\"state_sha256\":\"{}\",\"viewport_be\":\"{}\",\"render_target_texture\":{}}}",
        scopes.empty() ? 0u : scopes.back(), vs_name, ps_name, rt_ref, ds_json, c.r4.u32, c.r5.u32, c.r7.u32,
        vertices, texture, extra_textures, sampler[0], sampler[1], sampler[2], sampler[3], sampler[4], sampler[5],
        last_state_hash, Hex(viewport->second.data(), viewport->second.size()), rt_tex_json));
    return;
  }

  const std::string rt_ref = EnsureRtEmitted(b, active_rt0, RtSpec::Role::ColorSurface, step_commands);
  rt_specs[active_rt0].written = true;
  const std::string ds_json = active_ds ? fmt::format("\"{}\"", EnsureRtEmitted(b, active_ds, RtSpec::Role::DepthSurface, step_commands)) : "null";
  std::string rt_tex_json = "null";
  if (is_rt_tex) {
    const std::string tex_rt_ref = EnsureRtEmitted(b, bound_texture, RtSpec::Role::ResolveTexture, step_commands);
    auto& bound_spec = rt_specs[bound_texture];
    if (!bound_spec.written) {
      // Guest can sample a freshly allocated resolve_texture on its creation frame before
      // its first Resolve (e.g. Versus step 3851 rt/335); unpoisoned VRAM starts zeroed.
      step_commands.push_back(fmt::format(
          "{{\"op\":\"clear\",\"target\":\"{}\",\"depth\":null,\"flags\":1,"
          "\"color_f32_be\":\"00000000000000000000000000000000\",\"depth_bits\":0,\"stencil\":0,\"rects_be\":\"\"}}",
          tex_rt_ref));
      bound_spec.written = true;
    }
    rt_tex_json = fmt::format("\"{}\"", tex_rt_ref);
  }
  const auto tex_json_final = is_rt_tex ? Texture(b, bound_texture, true) : texture;
  step_commands.push_back(fmt::format(
      "{{\"op\":\"draw\",\"seam\":\"{:08X}\",\"vs\":\"{}\",\"ps\":\"{}\",\"target\":\"{}\",\"depth\":{},\"primitive\":{},\"count\":{},\"stride\":{},"
      "\"vertices_sha256\":\"{}\",\"texture\":{}{},\"sampler\":[{},{},{},{},{},{}],\"state_sha256\":\"{}\",\"viewport_be\":\"{}\",\"render_target_texture\":{}}}",
      scopes.empty() ? 0u : scopes.back(), vs_name, ps_name, rt_ref, ds_json, c.r4.u32, c.r5.u32, c.r7.u32,
      vertices, tex_json_final, extra_textures, sampler[0], sampler[1], sampler[2], sampler[3], sampler[4], sampler[5],
      last_state_hash, Hex(viewport->second.data(), viewport->second.size()), rt_tex_json));
}

// ============================================================================
// T23: Direct in-process command dispatch to native GPU backend (no JSONL/disk)
// ============================================================================

uint64_t EnsureLiveRt(pvz::render::ISeamSink* sink, uint8_t* b, uint32_t ptr, RtSpec::Role fallback_role) {
  if (!sink || !ptr) return 0;
  auto it = rt_specs.find(ptr);
  if (it == rt_specs.end()) {
    RtSpec spec = (fallback_role == RtSpec::Role::ResolveTexture) ? SpecFromTexture(b, ptr) : SpecFromSurface(b, ptr);
    if (fallback_role != RtSpec::Role::ResolveTexture) spec.role = fallback_role;
    it = rt_specs.emplace(ptr, std::move(spec)).first;
    it->second.seq = next_rt_seq++;
  }
  auto& spec = it->second;
  if (!spec.live_id) spec.live_id = next_live_rt_id++;
  if (!spec.live_created) {
    spec.live_created = true;
    pvz::render::RtDesc desc{};
    desc.id = spec.live_id;
    desc.role = ToRenderRtRole(spec.role);
    desc.width = spec.width;
    desc.height = spec.height;
    desc.format = spec.format;
    desc.tiled = spec.tiled;
    desc.pitch_pixels = spec.pitch_pixels;
    desc.msaa = spec.msaa;
    desc.edram_base = spec.edram_base;
    sink->OnRtCreate(desc);
    pvz::layers::render.surfaces.fetch_add(1, std::memory_order_relaxed);
  }
  return spec.live_id;
}

pvz::render::TextureBinding BuildLiveTexture(pvz::render::ISeamSink* sink, uint8_t* b, uint32_t texture) {
  pvz::render::TextureBinding out{};
  if (!texture) return out;
  const uint32_t fetch0 = Read(b, texture + 0x1c);
  const uint32_t fetch1 = Read(b, texture + 0x20);
  const uint32_t size = Read(b, texture + 0x24);
  const uint32_t fetch3 = Read(b, texture + 0x28);
  const uint32_t fetch4 = Read(b, texture + 0x2c);
  const uint32_t fetch5 = Read(b, texture + 0x30);
  const uint32_t width = (size & 8191) + 1;
  const uint32_t height = ((size >> 13) & 8191) + 1;
  const uint32_t format = fetch1 & 63;
  const uint32_t endian = (fetch1 >> 6) & 3;
  const uint32_t swizzle = fetch3 & 0x1fff;
  const bool tiled = (fetch0 >> 31) != 0;
  const uint32_t pitch_pixels = ((fetch0 >> 22) & 511) * 32;
  const uint32_t mip_min = (fetch4 >> 2) & 15;
  const uint32_t mip_max = (fetch4 >> 6) & 15;
  const bool packed_mips = ((fetch5 >> 11) & 1) != 0;
  const uint32_t dim = (fetch5 >> 9) & 3;

  out.width = width;
  out.height = height;
  out.format = format;
  out.endian = endian;
  out.swizzle = swizzle;
  out.mip_min = mip_min;
  out.mip_max = mip_max;
  out.tiled = tiled;

  if (rt_specs.contains(texture)) {
    out.valid = true;
    out.rt_id = EnsureLiveRt(sink, b, texture, RtSpec::Role::ResolveTexture);
    return out;
  }

  const FormatSpec spec = GetFormatSpec(format);
  if (!spec.bpb || dim != 1 || width > 8192 || height > 8192 || pitch_pixels < width) return out;

  const uint32_t base_pitch_blocks = pitch_pixels / spec.block_w;
  const uint32_t base_tiled_pitch = AlignUp(base_pitch_blocks, 32);
  const uint32_t base_stride_check = tiled ? base_tiled_pitch * spec.bpb : base_pitch_blocks * spec.bpb;
  const uint32_t rows = (height + spec.block_h - 1) / spec.block_h;
  const uint64_t raw_base_bytes = uint64_t(base_stride_check) * rows;
  if (raw_base_bytes > 64 * 1024 * 1024) return out;

  const uint32_t base_phys = GuestGpuAddress(fetch1);
  const auto* base_src = rex::system::kernel_memory()->TranslatePhysical(base_phys);

  const std::array<uint32_t, 6> fetch_arr{fetch0, fetch1, size, fetch3, fetch4, fetch5};
  const uint32_t max_possible_mip = Log2Ceil(std::max(width, height));
  const uint32_t clamped_mip_max = std::min(mip_max, max_possible_mip);
  const uint32_t mip_addr_bits = fetch5 >> 12;

  auto& entry = live_textures[texture];
  if (pvz::render::ShouldReuseLiveTexture(entry.dirty, entry.fetch, fetch_arr, !entry.spans.empty())) {
    out.valid = true;
    out.content_key = entry.content_key;
    out.mips.reserve(entry.spans.size());
    for (const auto& sp : entry.spans) {
      out.mips.push_back({sp.level, sp.w, sp.h, entry.extracted.data() + sp.offset, sp.len});
    }
    return out;
  }

  entry.fetch = fetch_arr;
  entry.dirty = false;
  entry.width = width;
  entry.height = height;
  entry.format = format;
  entry.endian = endian;
  entry.swizzle = swizzle;
  entry.mip_min = mip_min;
  entry.mip_max = mip_max;
  entry.tiled = tiled;
  entry.extracted.clear();
  entry.spans.clear();

  const uint32_t packed_level = packed_mips ? GetPackedMipLevel(width, height) : UINT32_MAX;
  uint32_t base_x_off = 0, base_y_off = 0;
  if (packed_level == 0) GetPackedMipOffset(width, height, spec, 0, base_x_off, base_y_off);
  ExtractLevelBytes(base_src, width, height, tiled ? base_tiled_pitch : base_pitch_blocks,
                    tiled, base_x_off, base_y_off, spec, entry.extracted);
  entry.spans.push_back({0, width, height, 0, entry.extracted.size()});

  if (clamped_mip_max > 0 && (mip_addr_bits != 0 || packed_mips)) {
    const uint32_t mip_base_phys = mip_addr_bits ? GuestGpuAddress(fetch5) : base_phys;
    const auto* mip_base_src = rex::system::kernel_memory()->TranslatePhysical(mip_base_phys);
    uint32_t slab_offset = 0;
    uint32_t packed_slab_offset = 0;
    uint32_t packed_pitch_blocks = 0;
    const bool has_separate_mip_chain = mip_addr_bits != 0;
    if (has_separate_mip_chain || packed_level == 0) {
      for (uint32_t lvl = 1; lvl <= clamped_mip_max; ++lvl) {
        const uint32_t lw = std::max(width >> lvl, 1u);
        const uint32_t lh = std::max(height >> lvl, 1u);
        const uint32_t pow_w = std::max(NextPow2(width) >> lvl, 1u);
        const uint32_t pow_h = std::max(NextPow2(height) >> lvl, 1u);
        if (packed_mips && lvl >= packed_level) {
          if (lvl == packed_level) {
            packed_slab_offset = slab_offset;
            const uint32_t pb = AlignUp(AlignUp(pow_w, spec.block_w) / spec.block_w, 32);
            packed_pitch_blocks = (!tiled) ? (AlignUp(pb * spec.bpb, 256) / spec.bpb) : pb;
          }
          uint32_t px = 0, py = 0;
          GetPackedMipOffset(width, height, spec, lvl, px, py);
          const uint8_t* lvl_src = (packed_level == 0) ? base_src : (mip_base_src + packed_slab_offset);
          const uint32_t pitch_b = (packed_level == 0) ? (tiled ? base_tiled_pitch : base_pitch_blocks) : packed_pitch_blocks;
          const size_t off = entry.extracted.size();
          ExtractLevelBytes(lvl_src, lw, lh, pitch_b, tiled, px, py, spec, entry.extracted);
          entry.spans.push_back({lvl, lw, lh, off, entry.extracted.size() - off});
        } else if (has_separate_mip_chain) {
          const uint32_t pb = AlignUp(AlignUp(pow_w, spec.block_w) / spec.block_w, 32);
          const uint32_t pitch_b = (!tiled) ? (AlignUp(pb * spec.bpb, 256) / spec.bpb) : pb;
          const uint32_t rows_aligned = AlignUp(AlignUp(pow_h, spec.block_h) / spec.block_h, 32);
          const size_t off = entry.extracted.size();
          ExtractLevelBytes(mip_base_src + slab_offset, lw, lh, pitch_b, tiled, 0, 0, spec, entry.extracted);
          entry.spans.push_back({lvl, lw, lh, off, entry.extracted.size() - off});
          slab_offset += AlignUp(pitch_b * spec.bpb * rows_aligned, 4096);
        }
      }
    }
  }

  uint64_t key = pvz::render::FastHash64(entry.extracted.data(), entry.extracted.size());
  const uint32_t meta[6]{width, height, format, endian, swizzle, static_cast<uint32_t>(entry.spans.size())};
  key = pvz::render::FastHash64(meta, sizeof(meta), key);
  entry.content_key = key;

  out.valid = true;
  out.content_key = entry.content_key;
  out.mips.reserve(entry.spans.size());
  for (const auto& sp : entry.spans) {
    out.mips.push_back({sp.level, sp.w, sp.h, entry.extracted.data() + sp.offset, sp.len});
  }
  return out;
}

void LiveClear(const PPCContext& c, uint8_t* b) {
  auto* sink = pvz::render::GetNativeRenderSink();
  if (!sink) return;
  const uint32_t device = c.r3.u32;
  const uint32_t flags = c.r4.u32;
  const uint32_t prect = c.r5.u32;
  const uint32_t pcolor = c.r6.u32;
  const uint64_t depth_bits = c.f1.u64;
  const uint32_t stencil = c.r8.u32;
  const uint32_t active_rt0 = (flags & 1) ? Read(b, device + 0x3148) : 0;
  const uint32_t active_ds = (flags & 48) ? Read(b, device + 0x3158) : 0;

  pvz::render::ClearCmd cmd{};
  cmd.target_id = active_rt0 ? EnsureLiveRt(sink, b, active_rt0, RtSpec::Role::ColorSurface) : 0;
  cmd.depth_id = active_ds ? EnsureLiveRt(sink, b, active_ds, RtSpec::Role::DepthSurface) : 0;
  cmd.flags = flags;
  if (pcolor) {
    for (int i = 0; i < 4; ++i) cmd.color[i] = pvz::render::ReadBEF32(b + pcolor + i * 4);
  }
  double d = 1.0;
  std::memcpy(&d, &depth_bits, sizeof(d));
  cmd.depth = static_cast<float>(d);
  cmd.stencil = stencil;
  if (prect) {
    cmd.has_rect = true;
    for (int i = 0; i < 4; ++i) cmd.rect[i] = static_cast<int32_t>(Read(b, prect + i * 4));
  }
  sink->OnClear(cmd);
}

void LiveDraw(const PPCContext& c, uint8_t* b, bool from_vb) {
  auto* sink = pvz::render::GetNativeRenderSink();
  if (!sink) return;
  const uint32_t device = c.r3.u32;
  const uint32_t prim_type = c.r4.u32;
  uint32_t vertex_count = 0;
  uint32_t stride = 32;
  const uint8_t* verts_be = nullptr;
  if (!from_vb) {
    vertex_count = c.r5.u32;
    stride = c.r7.u32;
    const uint64_t size = uint64_t(vertex_count) * stride;
    if (size > 16 * 1024 * 1024 || !c.r6.u32 || stride != 32 || vertex_count < 3) return;
    verts_be = b + c.r6.u32;
  } else {
    const uint32_t start_vertex = c.r5.u32;
    vertex_count = c.r6.u32;
    if (vertex_count < 3) return;
    const uint32_t vb = Read(b, device + 0x315c);
    stride = uint32_t(b[device + 0x31a0]) * 4;
    if (!vb || (stride != 20 && stride != 32)) return;
    const uint64_t size = uint64_t(vertex_count) * stride;
    if (size > 16 * 1024 * 1024) return;
    const uint32_t fetch0 = Read(b, device + 0x778);
    const uint32_t vb_phys = (fetch0 & ~3u) + start_vertex * stride;
    verts_be = rex::system::kernel_memory()->TranslatePhysical(vb_phys);
    if (!verts_be) return;
  }
  const uint32_t active_rt0 = Read(b, device + 0x3148);
  if (!active_rt0) return;

  const uint32_t vs_ptr = Read(b, device + 0x3248);
  const uint32_t ps_ptr = Read(b, device + 0x3244);
  auto vs_it = vs_names.find(vs_ptr);
  auto ps_it = ps_names.find(ps_ptr);
  if (vs_it == vs_names.end() || ps_it == ps_names.end()) return;
  const auto vs_id = pvz::render::ShaderIdFromName(vs_it->second);
  const auto ps_id = pvz::render::ShaderIdFromName(ps_it->second);
  if (vs_id == pvz::render::ShaderId::kUnknown || ps_id == pvz::render::ShaderId::kUnknown) return;

  const uint32_t depth_ctrl = Read(b, device + 0x2934);
  const uint32_t active_ds = (depth_ctrl & 7) ? Read(b, device + 0x3158) : 0;

  pvz::render::DrawCmd cmd{};
  cmd.seam_addr = scopes.empty() ? 0u : scopes.back();
  cmd.vs = vs_id;
  cmd.ps = ps_id;
  cmd.target_id = EnsureLiveRt(sink, b, active_rt0, RtSpec::Role::ColorSurface);
  cmd.depth_id = active_ds ? EnsureLiveRt(sink, b, active_ds, RtSpec::Role::DepthSurface) : 0;
  cmd.primitive_type = prim_type;
  cmd.vertex_count = vertex_count;
  cmd.vertex_stride = stride;
  cmd.vertices_be = verts_be;
  cmd.constants_be = b + device + 0x780;
  for (uint32_t i = 0; i < 12; ++i) cmd.gp_regs[i] = Read(b, device + 0x2934 + i * 4);
  if ((depth_ctrl & 7) == 0) cmd.gp_regs[3] = 0;

  const bool uses_tex0 = PsUsesTexture(ps_it->second, 0);
  if (uses_tex0) {
    const uint32_t t0 = Read(b, device + 0x31b0);
    cmd.textures[0] = BuildLiveTexture(sink, b, t0);
    cmd.texture_count = 1;
    for (uint32_t i = 0; i < 6; ++i) cmd.sampler.dwords[i] = Read(b, device + 0x480 + i * 4);
    cmd.sampler.dwords[1] &= 0xfffu;
    cmd.sampler.dwords[5] &= 0xfffu;
  }
  if (PsUsesTexture(ps_it->second, 1)) {
    const uint32_t t1 = Read(b, device + 0x31b4);
    const uint32_t t2 = Read(b, device + 0x31b8);
    cmd.textures[1] = BuildLiveTexture(sink, b, t1);
    cmd.textures[2] = BuildLiveTexture(sink, b, t2);
    cmd.texture_count = 3;
  }

  if (auto vp_it = viewports.find(device); vp_it != viewports.end()) {
    const uint8_t* vp = vp_it->second.data();
    cmd.vp_x = pvz::render::ReadBE32(vp + 0);
    cmd.vp_y = pvz::render::ReadBE32(vp + 4);
    cmd.vp_w = pvz::render::ReadBE32(vp + 8);
    cmd.vp_h = pvz::render::ReadBE32(vp + 12);
    cmd.vp_minz = pvz::render::ReadBEF32(vp + 16);
    cmd.vp_maxz = pvz::render::ReadBEF32(vp + 20);
  }
  sink->OnDraw(cmd);
  pvz::layers::render.draws.fetch_add(1, std::memory_order_relaxed);
}

void LiveResolve(const PPCContext& c, uint8_t* b) {
  auto* sink = pvz::render::GetNativeRenderSink();
  if (!sink) return;
  const uint32_t device = c.r3.u32;
  const uint32_t flags = c.r4.u32;
  const uint32_t rt_slot = flags & 7;
  const uint32_t src_surf = (rt_slot == 4) ? Read(b, device + 0x3158) : Read(b, device + 0x3148 + rt_slot * 4);
  const uint32_t dst_tex = c.r6.u32;
  const uint32_t clear_surf_ptr = Read(b, c.r1.u32 + 0x64);
  if (!src_surf || !dst_tex) return;

  pvz::render::ResolveCmd cmd{};
  cmd.seam_addr = scopes.empty() ? 0u : scopes.back();
  cmd.flags = flags;
  cmd.source_id = EnsureLiveRt(sink, b, src_surf, RtSpec::Role::ColorSurface);
  cmd.dest_id = EnsureLiveRt(sink, b, dst_tex, RtSpec::Role::ResolveTexture);
  if (c.r5.u32) {
    cmd.has_src_rect = true;
    for (int i = 0; i < 4; ++i) cmd.src_rect[i] = static_cast<int32_t>(Read(b, c.r5.u32 + i * 4));
  }
  if (c.r7.u32) {
    cmd.has_dst_point = true;
    cmd.dst_point[0] = static_cast<int32_t>(Read(b, c.r7.u32 + 0));
    cmd.dst_point[1] = static_cast<int32_t>(Read(b, c.r7.u32 + 4));
  }
  cmd.dest_slice = c.r8.u32;
  cmd.dest_mip = c.r9.u32;
  if (c.r10.u32) {
    cmd.has_clear_color = true;
    for (int i = 0; i < 4; ++i) cmd.clear_color[i] = pvz::render::ReadBEF32(b + c.r10.u32 + i * 4);
  }
  if (clear_surf_ptr) {
    cmd.clear_surface_id = EnsureLiveRt(sink, b, clear_surf_ptr, RtSpec::Role::ColorSurface);
  }
  sink->OnResolve(cmd);
  pvz::layers::render.resolves.fetch_add(1, std::memory_order_relaxed);
}

void LivePresent(uint8_t* b, uint32_t present_tex) {
  auto* sink = pvz::render::GetNativeRenderSink();
  if (!sink || !present_tex) return;
  const uint64_t src_id = EnsureLiveRt(sink, b, present_tex, RtSpec::Role::ResolveTexture);
  sink->OnPresent({src_id, drawn_step.load()});
  pvz::layers::render.frames.fetch_add(1, std::memory_order_relaxed);
}

void LiveRtDestroy(uint32_t ptr) {
  live_textures.erase(ptr);
  auto it = rt_specs.find(ptr);
  if (it == rt_specs.end() || !it->second.live_created) return;
  if (auto* sink = pvz::render::GetNativeRenderSink()) {
    sink->OnRtDestroy(it->second.live_id);
  }
  it->second.live_created = false;
}

template<uint32_t Address>
void Seam(PPCFunc* body, PPCContext& c, uint8_t* b) try {
  const bool tracing = pvz::native::RenderSeamTracing();
  const bool live = LiveSinkActive();
  if (!tracing && !live) { body(c, b); return; }
  if (tracing) {
    std::lock_guard lock(mutex);
    ++seam_counts[Address].calls;
  }
  struct Scope { Scope() { scopes.push_back(Address); } ~Scope() { scopes.pop_back(); } } guard;
  body(c, b);
  if constexpr (Address == 0x824E56F0) {
    if (tracing) {
      std::lock_guard lock(mutex);
      const uint64_t step = drawn_step.load();
      if (step >= StartStep() && completed_step.load() < step && active_step == step) {
        FlushStepFrame(step);
        completed_step.store(step);
      }
    }
  }
} catch (const std::exception& e) {
  pvz::native::FailRenderDiagnostic(e.what());
}

template<uint32_t Address>
void Xdk(PPCFunc* body, PPCContext& c, uint8_t* b) try {
  const bool tracing = pvz::native::RenderSeamTracing();
  const bool live = LiveSinkActive();
  if (!tracing && !live) { body(c, b); return; }
  const bool bypass_xenos = !tracing && pvz::render::IsBypassXenos();
  const uint32_t in_r3 = c.r3.u32;
  if (bypass_xenos) {
    auto sync_writeback = [&](uint32_t device) {
      if (!device) return;
      const uint32_t wb = Read(b, device + 10896);
      if (wb) {
        const uint32_t fence = Read(b, device + 10908);
        *reinterpret_cast<volatile uint32_t*>(b + wb) = std::byteswap(fence);
      }
    };
    if constexpr (Address == 0x822B5B00) {
      sync_writeback(in_r3);
      if (!in_r3) { c.r3.u64 = 0; return; }
      const uint32_t write = Read(b, in_r3 + 48);
      const uint32_t next = pvz::render::BypassedCommandWrite(write, Read(b, in_r3 + 56), Read(b, in_r3 + 15136));
      if (next != write) pvz::guest::Write(b, in_r3 + 48, next);
      c.r3.u64 = next;
      return;
    } else if constexpr (Address == 0x822B5C00) {
      const uint32_t fence = in_r3 ? Read(b, in_r3 + 10908) : 0;
      if (in_r3) *reinterpret_cast<volatile uint32_t*>(b + in_r3 + 10928) = std::byteswap(fence);
      sync_writeback(in_r3);
      c.r3.u64 = fence;
      return;
    } else if constexpr (Address == 0x822B4D00) {
      sync_writeback(in_r3);
      return;
    }
  }
  struct Depth { Depth() { ++xdk_depth; } ~Depth() { --xdk_depth; } } guard;
  const bool in_canvas_or_tex_ctor = (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DE320)) ||
                                     (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824E5E40));
  const uint32_t present_tex = (Address == 0x822B2138) ? c.r4.u32 : 0;
  {
    std::lock_guard lock(mutex);
    if (tracing) {
      auto& n = xdk_counts[Address]; ++n.calls;
      if (scopes.empty() && xdk_depth == 1) { ++n.outside; ++n.outside_lr[uint32_t(c.lr)]; }
    }
    if constexpr (Address == 0x826156D0 || Address == 0x82615718) {
      if (tracing && Address == 0x826156D0) Draw(c, b);
      if (live) LiveDraw(c, b, Address == 0x82615718);
    }
    if constexpr (Address == 0x822AFE30) {
      if (!c.r4.u32) throw std::runtime_error("T21 null viewport");
      std::copy_n(b + c.r4.u32, 24, viewports[c.r3.u32].data());
    }
    if constexpr (Address == 0x822B1740) {
      if (live) LiveClear(c, b);
      if (tracing) {
      // Internal XDK Clear helper called by both 822B1868 (Clear) and 824DDC38 (Canvas clear).
      // r3=device, r4=flags, r5=pRect(single rect or null), r6=pColor4f, f1=depth, r8=stencil.
      const uint64_t step = pvz::replay_step.load();
      const bool pre_phase = !prelude_emitted && step < StartStep();
      const bool active_phase = ShouldRecordActiveStep(step);
      if (pre_phase || active_phase) {
        const uint32_t device = c.r3.u32;
        const uint32_t flags = c.r4.u32;
        const uint32_t prect = c.r5.u32;
        const uint32_t pcolor = c.r6.u32;
        const uint64_t depth_bits = c.f1.u64;
        const uint32_t stencil = c.r8.u32;
        const uint32_t active_rt0 = (flags & 1) ? Read(b, device + 0x3148) : 0;
        const uint32_t active_ds = (flags & 48) ? Read(b, device + 0x3158) : 0;
        const std::string color_hex = pcolor ? Hex(b + pcolor, 16) : std::string(32, '0');
        const std::string rects_hex = prect ? Hex(b + prect, 16) : "";
        if (active_phase) {
          EmitPreludeIfNeeded(b);
          active_step = step;
          const std::string rt_json = active_rt0 ? fmt::format("\"{}\"", EnsureRtEmitted(b, active_rt0, RtSpec::Role::ColorSurface, step_commands)) : "null";
          const std::string ds_json = active_ds ? fmt::format("\"{}\"", EnsureRtEmitted(b, active_ds, RtSpec::Role::DepthSurface, step_commands)) : "null";
          if (active_rt0) rt_specs[active_rt0].written = true;
          if (active_ds) rt_specs[active_ds].written = true;
          step_commands.push_back(fmt::format(
              "{{\"op\":\"clear\",\"target\":{},\"depth\":{},\"flags\":{},\"color_f32_be\":\"{}\",\"depth_bits\":{},\"stencil\":{},\"rects_be\":\"{}\"}}",
              rt_json, ds_json, flags, color_hex, depth_bits, stencil, rects_hex));
        } else if (pre_phase && active_rt0 && scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824DDC38)) {
          // Track offscreen Canvas pre-StartStep clears (skipping loading-screen Display backbuffer clears).
          RegisterRt(active_rt0, SpecFromSurface(b, active_rt0));
          if (!rt_specs[active_rt0].id) rt_specs[active_rt0].id = next_rt_id++;
          rt_specs[active_rt0].written = true;
          if (active_ds) {
            RegisterRt(active_ds, SpecFromSurface(b, active_ds));
            if (!rt_specs[active_ds].id) rt_specs[active_ds].id = next_rt_id++;
            rt_specs[active_ds].written = true;
          }
          auto& pass = pre_surface_passes[active_rt0];
          if (!prect) { pass.commands.clear(); pass.deps.clear(); }
          pass.deps.insert(active_rt0);
          if (active_ds) pass.deps.insert(active_ds);
          const std::string rt_json = fmt::format("\"rt/{}\"", rt_specs[active_rt0].id);
          const std::string ds_json = active_ds ? fmt::format("\"rt/{}\"", rt_specs[active_ds].id) : "null";
          pass.commands.push_back(fmt::format(
              "{{\"op\":\"clear\",\"target\":{},\"depth\":{},\"flags\":{},\"color_f32_be\":\"{}\",\"depth_bits\":{},\"stencil\":{},\"rects_be\":\"{}\"}}",
              rt_json, ds_json, flags, color_hex, depth_bits, stencil, rects_hex));
        }
      }
      }
    }
    if constexpr (Address == 0x822BC9A8) {
      if (live) LiveResolve(c, b);
      if (tracing) {
      // r3=device, r4=flags, r5=pSrcRect, r6=pDestTexture, r7=pDestPoint, r8=destSlice, r9=destMip,
      // r10=pClearColor4f, f1=ClearZ, +5c=ClearStencil, +64=pClearSurface.
      const uint64_t step = pvz::replay_step.load();
      const bool pre_phase = !prelude_emitted && step < StartStep();
      const bool active_phase = ShouldRecordActiveStep(step);
      if (pre_phase || active_phase) {
        const uint32_t device = c.r3.u32;
        const uint32_t flags = c.r4.u32;
        const uint32_t rt_slot = flags & 7;
        const uint32_t src_surf = (rt_slot == 4) ? Read(b, device + 0x3158) : Read(b, device + 0x3148 + rt_slot * 4);
        const uint32_t dst_tex = c.r6.u32;
        const uint32_t clear_surf_ptr = Read(b, c.r1.u32 + 0x64);
        if (!dst_tex || !src_surf) {
          REXLOG_ERROR("T21b resolve missing dst_tex={:08X} src_surf={:08X}", dst_tex, src_surf);
          throw std::runtime_error("T21b resolve missing source surface or destination texture");
        }
        std::array<uint32_t, 6> descriptor{};
        for (uint32_t i = 0; i < 6; ++i) descriptor[i] = Read(b, dst_tex + 0x1c + i * 4);
        descriptor[1] &= 0xfff; descriptor[5] &= 0xfff;
        const std::string clear_col_hex = c.r10.u32 ? Hex(b + c.r10.u32, 16) : "";
        const std::string src_rect_hex = c.r5.u32 ? Hex(b + c.r5.u32, 16) : "";
        const std::string dst_pt_hex = c.r7.u32 ? Hex(b + c.r7.u32, 8) : "";
        const uint32_t clear_stencil = Read(b, c.r1.u32 + 0x5c);

        if (active_phase) {
          EmitPreludeIfNeeded(b);
          active_step = step;
          const std::string src_ref = EnsureRtEmitted(b, src_surf, RtSpec::Role::ColorSurface, step_commands);
          const std::string dst_ref = EnsureRtEmitted(b, dst_tex, RtSpec::Role::ResolveTexture, step_commands);
          rt_specs[dst_tex].written = true;
          const std::string cs_json = clear_surf_ptr
              ? fmt::format("\"{}\"", EnsureRtEmitted(b, clear_surf_ptr, RtSpec::Role::ColorSurface, step_commands))
              : "null";
          if (clear_surf_ptr) rt_specs[clear_surf_ptr].written = true;
          step_commands.push_back(fmt::format(
              "{{\"op\":\"resolve\",\"seam\":\"{:08X}\",\"flags\":{},\"source\":\"{}\",\"destination\":\"{}\","
              "\"descriptor\":[{},{},{},{},{},{}],\"source_rect_be\":\"{}\",\"destination_point_be\":\"{}\","
              "\"dest_slice\":{},\"dest_mip\":{},\"clear_color_f32_be\":\"{}\",\"clear_depth_bits\":{},\"clear_stencil\":{},\"clear_surface\":{}}}",
              scopes.empty() ? 0u : scopes.back(), flags, src_ref, dst_ref,
              descriptor[0], descriptor[1], descriptor[2], descriptor[3], descriptor[4], descriptor[5],
              src_rect_hex, dst_pt_hex, c.r8.u32, c.r9.u32, clear_col_hex, c.f1.u64, clear_stencil, cs_json));
        } else if (pre_phase) {
          if (scopes.end() != std::find(scopes.begin(), scopes.end(), 0x824A2990)) {
            last_display_swap_tex = dst_tex;
          } else if (auto sit = pre_surface_passes.find(src_surf); sit != pre_surface_passes.end()) {
            RegisterRt(dst_tex, SpecFromTexture(b, dst_tex));
            if (!rt_specs[dst_tex].id) rt_specs[dst_tex].id = next_rt_id++;
            if (!rt_specs[src_surf].id) rt_specs[src_surf].id = next_rt_id++;
            rt_specs[dst_tex].written = true;
            std::string cs_json = "null";
            if (clear_surf_ptr) {
              RegisterRt(clear_surf_ptr, SpecFromSurface(b, clear_surf_ptr));
              if (!rt_specs[clear_surf_ptr].id) rt_specs[clear_surf_ptr].id = next_rt_id++;
              rt_specs[clear_surf_ptr].written = true;
              sit->second.deps.insert(clear_surf_ptr);
              cs_json = fmt::format("\"rt/{}\"", rt_specs[clear_surf_ptr].id);
            }
            auto& out_pass = pre_resolved_passes[dst_tex];
            out_pass = sit->second;
            out_pass.resolve_seq = next_pre_pass_seq++;
            out_pass.deps.insert(src_surf);
            out_pass.deps.insert(dst_tex);
            out_pass.commands.push_back(fmt::format(
                "{{\"op\":\"resolve\",\"seam\":\"{:08X}\",\"flags\":{},\"source\":\"rt/{}\",\"destination\":\"rt/{}\","
                "\"descriptor\":[{},{},{},{},{},{}],\"source_rect_be\":\"{}\",\"destination_point_be\":\"{}\","
                "\"dest_slice\":{},\"dest_mip\":{},\"clear_color_f32_be\":\"{}\",\"clear_depth_bits\":{},\"clear_stencil\":{},\"clear_surface\":{}}}",
                scopes.empty() ? 0u : scopes.back(), flags, rt_specs[src_surf].id, rt_specs[dst_tex].id,
                descriptor[0], descriptor[1], descriptor[2], descriptor[3], descriptor[4], descriptor[5],
                src_rect_hex, dst_pt_hex, c.r8.u32, c.r9.u32, clear_col_hex, c.f1.u64, clear_stencil, cs_json));
          }
        }
      }
      }
    }
    if constexpr (Address == 0x822B2138) {
      // Present the native shadow frame BEFORE calling body (pvz_present_capture) so T22 step
      // capture can read back the matching native frame on the exact same Present.
      if (live && present_tex) LivePresent(b, present_tex);
    }
  }

  if constexpr (Address == 0x826156D0 || Address == 0x82615718 ||
                Address == 0x822B1740 || Address == 0x822BC9A8) {
    if (bypass_xenos) return;
  }

  // Capture shader binary hash before CreateVertexShader/CreatePixelShader constructs the object.
  std::string pending_shader;
  if constexpr (Address == 0x822B4478) {
    if (in_r3) pending_shader = MatchShader(b, in_r3, true);
  } else if constexpr (Address == 0x822B4290) {
    if (in_r3) pending_shader = MatchShader(b, in_r3, false);
  }
  const uint32_t cs_w = (Address == 0x822C7670) ? c.r3.u32 : 0;
  const uint32_t cs_h = (Address == 0x822C7670) ? c.r4.u32 : 0;
  const uint32_t cs_fmt = (Address == 0x822C7670) ? (c.r5.u32 & 0x3f) : 0;
  const uint32_t cs_msaa = (Address == 0x822C7670) ? c.r6.u32 : 0;
  const uint32_t cs_edram = (Address == 0x822C7670 && c.r7.u32) ? Read(b, c.r7.u32) : 0;
  const uint32_t dirty_tex =
      (Address == 0x822C5B28 || Address == 0x82617C48 || Address == 0x82617CB8) ? in_r3
      : (Address == 0x822C5B40 && in_r3) ? Read(b, in_r3 + 24)
      : 0;

  body(c, b);

  std::lock_guard lock(mutex);
  if constexpr (Address == 0x822B4478) {
    if (c.r3.u32 && !pending_shader.empty()) vs_names[c.r3.u32] = std::move(pending_shader);
  } else if constexpr (Address == 0x822B4290) {
    if (c.r3.u32 && !pending_shader.empty()) ps_names[c.r3.u32] = std::move(pending_shader);
  } else if constexpr (Address == 0x822C7670) {
    if (c.r3.u32) {
      RtSpec spec;
      spec.role = IsDepthD3dFormat(cs_fmt) ? RtSpec::Role::DepthSurface : RtSpec::Role::ColorSurface;
      spec.width = cs_w; spec.height = cs_h; spec.format = cs_fmt; spec.msaa = cs_msaa; spec.edram_base = cs_edram;
      RegisterRt(c.r3.u32, std::move(spec));
    }
  } else if constexpr (Address == 0x822C7550) {
    if (live && c.r3.u32) MarkLiveTextureDirty(c.r3.u32);
    if (c.r3.u32 && in_canvas_or_tex_ctor) {
      RegisterRt(c.r3.u32, SpecFromTexture(b, c.r3.u32));
    }
  } else if constexpr (Address == 0x822C5B28 || Address == 0x822C5B40 ||
                       Address == 0x82617C48 || Address == 0x82617CB8) {
    if (live && dirty_tex) MarkLiveTextureDirty(dirty_tex);
  } else if constexpr (Address == 0x822B7928) {
    if (in_r3 && c.r3.u32 == 0) {
      vs_names.erase(in_r3);
      ps_names.erase(in_r3);
      if (live) LiveRtDestroy(in_r3);
      RecordRtDestroyIfActive(in_r3, pvz::replay_step.load());
    }
  } else if constexpr (Address == 0x822B2138) {
    if (tracing) {
      const uint64_t step = drawn_step.load();
      if (step >= StartStep() && completed_step.load() < step && active_step == step && ShouldRecordActiveStep(step)) {
        if (present_tex) {
          const std::string src_ref = EnsureRtEmitted(b, present_tex, RtSpec::Role::ResolveTexture, step_commands);
          auto& present_spec = rt_specs[present_tex];
          if (!present_spec.written) {
            step_commands.push_back(fmt::format(
                "{{\"op\":\"clear\",\"target\":\"{}\",\"depth\":null,\"flags\":1,"
                "\"color_f32_be\":\"00000000000000000000000000000000\",\"depth_bits\":0,\"stencil\":0,\"rects_be\":\"\"}}",
                src_ref));
            present_spec.written = true;
          }
          step_commands.push_back(fmt::format("{{\"op\":\"present\",\"source\":\"{}\"}}", src_ref));
        }
        FlushStepFrame(step);
        completed_step.store(step);
      }
    }
  }
} catch (const std::exception& e) {
  pvz::native::FailRenderDiagnostic(e.what());
}
}

namespace pvz::native {
void PrepareRenderSeamTrace() {
  t21::Poison();
  if (!RenderSeamTracing()) return;
  if (!REXCVAR_GET(pvz_render_seam_steps)) FailRenderDiagnostic("T21 requires a positive step count");
  t21::StartStep();
  t21::Open();
}
bool HoldRenderUpdate() {
  return T14HoldRenderUpdate() || (RenderDiagnosticPolicy() && REXCVAR_GET(pvz_replay_frame_locked) && pvz::replay_step.load() > t21::completed_step.load());
}
int64_t RenderClockSeconds() {
  return RenderDiagnosticPolicy() ? int64_t(pvz::replay_step.load() / 100) : T14RenderClockSeconds();
}
}
REX_EXTERN(t21_original_root);
REX_HOOK_RAW(sub_824A7190) {
  if (!pvz::native::RenderDiagnosticPolicy()) { t21_original_root(ctx, base); return; }
  const bool tracing = pvz::native::RenderSeamTracing();
  const auto step = pvz::replay_step.load();
  // Drawing is not a pure query: Board/Reanimation draw counters advance.
  // T14 holds the next update until a draw; T21 additionally suppresses a
  // second root draw of the same logical step. The Xbox root returns a bool
  // (r19 at 824A75E4); preserve the first call's result for its caller.
  if (step && step <= t21::drawn_step.load()) {
    ++t21::skipped_draws;
    ctx.r3.u64 = t21::last_root_return.load();
    return;
  }
  if (tracing && t21::ShouldRecordActiveStep(step)) {
    std::lock_guard lock(t21::mutex);
    try {
      t21::EmitPreludeIfNeeded(base);
    } catch (const std::exception& e) {
      pvz::native::FailRenderDiagnostic(e.what());
    }
    t21::active_step = step;
  }
  t21_original_root(ctx, base);
  t21::last_root_return.store(ctx.r3.u64);
  t21::drawn_step.store(step);
  if (!tracing || step < t21::StartStep() || t21::finalized.load()) {
    t21::completed_step.store(step);
  }
}

// CRT seed / particle-id policy shared with T22: native/diagnostic_policy.cpp.

// Diagnostic heap variation (T21 rework). Fresh allocations have undefined
// contents; filling them with a per-run byte makes any dependence of the
// command stream on uninitialized memory visible as a byte difference.
// 825F91C8 is CRT malloc(size) -> 822D3D30 heap allocation; 822CB398 is the
// XDK physical allocator (r3=size) -> MmAllocatePhysicalMemoryEx at 822CB3F0,
// used by D3D resource creation through 822CBBB0. Off unless both the T21
// trace and pvz_render_seam_poison are set.
REX_EXTERN(__imp__sub_825F91C8);
REX_HOOK_RAW(sub_825F91C8) {
  const uint32_t size = ctx.r3.u32;
  __imp__sub_825F91C8(ctx, base);
  if (const int poison = t21::Poison(); poison >= 0 && ctx.r3.u32 && size) {
    std::memset(rex::memory::GuestPtr(base, ctx.r3.u32), poison, size);
    ++t21::poisoned_mallocs;
  }
}
REX_EXTERN(__imp__sub_822CB398);
REX_HOOK_RAW(sub_822CB398) {
  const uint32_t size = ctx.r3.u32;
  __imp__sub_822CB398(ctx, base);
  if (const int poison = t21::Poison(); poison >= 0 && ctx.r3.u32 && size) {
    std::memset(rex::memory::GuestPtr(base, ctx.r3.u32), poison, size);
    ++t21::poisoned_physical;
  }
}

// Existing hook bodies retain their conditional delegation and side effects.
REX_EXTERN(pvz_present_capture);  // T22 hook in frame_capture.cpp (renamed by CMake)
REX_HOOK_RAW(sub_822B2138) { t21::Xdk<0x822B2138>(pvz_present_capture, ctx, base); }
REX_EXTERN(t21_original_clip);
REX_HOOK_RAW(sub_8249C4E0) { t21::Seam<0x8249C4E0>(t21_original_clip, ctx, base); }
REX_EXTERN(t21_original_alpha_grid);
REX_HOOK_RAW(sub_824BEE48) { t21::Seam<0x824BEE48>(t21_original_alpha_grid, ctx, base); }
REX_EXTERN(t21_original_alpha);
REX_HOOK_RAW(sub_824BF168) { t21::Seam<0x824BF168>(t21_original_alpha, ctx, base); }

#define SEAM(A) REX_EXTERN(__imp__sub_##A); REX_HOOK_RAW(sub_##A) { t21::Seam<0x##A>(__imp__sub_##A, ctx, base); }
#define XDK(A) REX_EXTERN(__imp__sub_##A); REX_HOOK_RAW(sub_##A) { t21::Xdk<0x##A>(__imp__sub_##A, ctx, base); }
// Inventory checked against the CSV and direct-call audit.
SEAM(8219FB78)
SEAM(821DA128)
SEAM(822ACFC0)
SEAM(82477958)
SEAM(824779A8)
SEAM(8247D7D0)
SEAM(8247DE10)
SEAM(8247E638)
SEAM(82480430)
SEAM(8249B478)
SEAM(8249C378)
SEAM(8249F810)
SEAM(8249F918)
SEAM(8249F948)
SEAM(8249F9E0)
SEAM(8249FE18)
SEAM(824A03F0)
SEAM(824A0600)
SEAM(824A0960)
SEAM(824A0D50)
SEAM(824A0FF8)
SEAM(824A1228)
SEAM(824A1520)
SEAM(824A17F8)
SEAM(824A1EB0)
SEAM(824A21C8)
SEAM(824A2990)
SEAM(824A2A80)
SEAM(824A2C58)
SEAM(824A2EA8)
SEAM(824A31F0)
SEAM(824A3298)
SEAM(824A33B8)
SEAM(824A3EF0)
SEAM(824A3FB8)
SEAM(824A4370)
SEAM(824A45C0)
SEAM(824A46E0)
SEAM(824A4818)
SEAM(824A48D0)
SEAM(824A48F8)
SEAM(824A49D8)
SEAM(824A4A78)
SEAM(824A4BC0)
SEAM(824A4CF0)
SEAM(824A4DA8)
SEAM(824A4E48)
SEAM(824C7618)
SEAM(824C7758)
SEAM(824C77E0)
SEAM(824C7A98)
SEAM(824C8C78)
SEAM(824C92C0)
SEAM(824CFDB0)
SEAM(824D0DD0)
SEAM(824D3028)
SEAM(824D3118)
SEAM(824DD9B0)
SEAM(824DDAB8)
SEAM(824DDAE8)
SEAM(824DDB80)
SEAM(824DDC38)
SEAM(824DDFE8)
SEAM(824DE320)
SEAM(824E55B0)
SEAM(824E56F0)
SEAM(824E5E40)
XDK(822AD2B0)
XDK(822AD348)
XDK(822AD468)
XDK(822AD4F8)
XDK(822AD588)
XDK(822AD5F8)
XDK(822AD668)
XDK(822AD6D8)
XDK(822AD9D8)
XDK(822ADA18)
XDK(822AE4E0)
XDK(822AE838)
XDK(822AEB20)
XDK(822AEB30)
XDK(822AEB50)
XDK(822AECF8)
XDK(822AFE30)
XDK(822B02B0)
XDK(822B0588)
XDK(822B1740)
XDK(822B1868)
XDK(822B2130)
XDK(822B2798)
XDK(822B2AD0)
XDK(822B2B28)
XDK(822B2B78)
XDK(822B2C10)
XDK(822B2FC8)
XDK(822B3978)
XDK(822B3A50)
XDK(822B3B60)
XDK(822B3D20)
XDK(822B3EF0)
XDK(822B3FF8)
XDK(822B4290)
XDK(822B4478)
XDK(822B4D00)
XDK(822B4E30)
XDK(822B5B00)
XDK(822B5C00)
XDK(822B6968)
XDK(822B7928)
XDK(822BC9A8)
XDK(822BD8B0)
XDK(822C5B28)
XDK(822C5B40)
XDK(822C7468)
XDK(822C7520)
XDK(822C7540)
XDK(822C7550)
XDK(822C7670)
XDK(822C77A8)
XDK(822C7840)
XDK(822C78B0)
XDK(826156D0)
XDK(82615718)
XDK(82617A38)
XDK(82617C48)
XDK(82617CB8)
#undef SEAM
#undef XDK
