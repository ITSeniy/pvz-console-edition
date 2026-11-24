// T21: independent seam/XDK counters and lowered, address-free draw commands.
// Xbox evidence, format and limitations: docs/native-port/render-seam.md.
#include "render_seam_trace.h"
#include "render_trace.h"
#include "guest_memory.h"
#include "portable_hash.h"
#include <rex/hook.h>
#include <rex/cvar.h>
#include <rex/system/kernel_state.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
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
thread_local bool taking = false;
thread_local std::vector<std::string> commands;
std::atomic<uint64_t> drawn_step{0};
std::atomic<uint64_t> last_root_return{0}, skipped_draws{0};
std::recursive_mutex mutex;
std::ofstream output;
std::ofstream blob_data, blob_index;
std::filesystem::path blobs;
uint64_t frames = 0;
std::set<std::string> written_blobs;
struct Counts { uint64_t calls = 0, outside = 0; std::map<uint32_t, uint64_t> outside_lr; };
std::map<uint32_t, Counts> seam_counts, xdk_counts;
struct TextureSnapshot { std::vector<uint8_t> bytes; std::string description, json; };
std::map<uint32_t, TextureSnapshot> textures;
std::map<uint32_t, uint64_t> render_textures;
std::map<uint32_t, uint32_t> particle_ids;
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
uint64_t crt_initial_seeds = 0, crt_particle_seeds = 0;
std::map<uint32_t, std::array<uint8_t, 24>> viewports;
std::vector<uint8_t> last_state;
std::string last_state_hash;

std::string Hash(const void* data, size_t size) {
  pvz::PortableHasher hasher(pvz::HashAlgorithm::kSha256);
  hasher.Update(data, size);
  return hasher.Hex();
}
uint32_t StableSeed() {
  static const uint32_t seed = [] {
    const auto text = REXCVAR_GET(pvz_deterministic_seed);
    uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size())
      throw std::runtime_error("T21 requires a decimal u32 pvz_deterministic_seed");
    return value;
  }();
  return seed;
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
void Open() {
  if (output.is_open()) return;
  StableSeed();
  const std::filesystem::path path(REXCVAR_GET(pvz_render_seam_trace));
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
  blobs = path; blobs += ".blobs";
  std::filesystem::create_directories(blobs);
  blob_data.open(blobs / "data.bin", std::ios::binary | std::ios::trunc);
  blob_index.open(blobs / "index.jsonl", std::ios::binary | std::ios::trunc);
  if (!blob_data || !blob_index) throw std::runtime_error("T21 cannot open blob store");
  output.open(path, std::ios::binary | std::ios::trunc);
  if (!output) throw std::runtime_error("T21 cannot open trace");
  output << "{\"record\":\"header\",\"schema\":3,\"selection\":\"first-root-draw-after-each-logical-step-from-wait-title\",\"first_step\":" << StartStep() << ","
      "\"image_sha256\":\"27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea\","
      "\"vertex_endian\":\"big\",\"rng_policy\":\"crt-initial-seed-and-particle-encounter-id\",\"replayable\":false}\n";
}

// Descriptors contain GPU addresses; they are consumed here, never serialized.
// Store only the used rows (no allocation padding or uninitialized tail).
std::string Texture(uint8_t* b, uint32_t texture) {
  if (!texture) return "null";
  const uint32_t fetch0 = Read(b, texture + 0x1c), fetch1 = Read(b, texture + 0x20);
  const uint32_t size = Read(b, texture + 0x24);
  const uint32_t width = (size & 8191) + 1, height = ((size >> 13) & 8191) + 1;
  const uint32_t format = fetch1 & 63, pitch_pixels = ((fetch0 >> 22) & 511) * 32;
  const uint32_t block = format >= 18 && format <= 20 ? 4 : 1;
  const uint32_t bpp = format == 18 ? 8 : (format == 19 || format == 20) ? 16 : format == 6 ? 4 : format == 2 ? 1 : 0;
  if (!bpp || fetch0 >> 31 || width > 8192 || height > 8192 || pitch_pixels < width)
    return fmt::format("{{\"unsupported_format\":{},\"tiled\":{},\"width\":{},\"height\":{}}}", format, fetch0 >> 31, width, height);
  const size_t row_bytes = ((width + block - 1) / block) * bpp;
  const size_t stride = (pitch_pixels / block) * bpp, rows = (height + block - 1) / block;
  if (stride * rows > 64 * 1024 * 1024) throw std::runtime_error("T21 invalid texture extent");
  // The header holds the CPU (virtual) base. XDK SetTexture converts it to the
  // GPU address at 822C78E4..793C: clrlwi r30,fetch1,3 plus bit 12 of
  // (fetch1 >> 20) + 0x200, i.e. +0x1000 for the 0xE0000000 4 KB heap.
  // CPU decoders write through that virtual mapping (PNG 8247DC44..DC7C,
  // GIF 824EABA8), so the unconverted base is one page early: it hashed 4 KB
  // of foreign heap and wrapped row padding into the image.
  const auto physical = (fetch1 & 0x1ffff000) + (((fetch1 >> 20) + 0x200) & 0x1000);
  const auto* source = rex::system::kernel_memory()->TranslatePhysical(physical);
    const auto swizzle = Read(b, texture + 0x28) & 0x1fff;
  auto& snapshot = textures[texture];
  const auto description = fmt::format("{}/{}/{}/{}/{}", width, height, format, (fetch1 >> 6) & 3, swizzle);
  bool equal = snapshot.description == description && snapshot.bytes.size() == row_bytes * rows;
  if (equal) for (size_t y = 0; y < rows; ++y) {
    if (std::memcmp(source + stride * y, snapshot.bytes.data() + row_bytes * y, row_bytes)) { equal = false; break; }
  }
  if (equal) return snapshot.json;
  snapshot.bytes.resize(row_bytes * rows);
  for (size_t y = 0; y < rows; ++y) std::copy_n(source + stride * y, row_bytes, snapshot.bytes.data() + row_bytes * y);
  const auto hash = Blob(snapshot.bytes.data(), snapshot.bytes.size());
  const auto id = fmt::format("{}/{}/{}/{}/{}/{}", width, height, format, (fetch1 >> 6) & 3, swizzle, hash);
  snapshot.description = description;
  snapshot.json = fmt::format("{{\"id\":\"{}\",\"pixels_sha256\":\"{}\",\"width\":{},\"height\":{},\"format\":{},\"endian\":{},\"swizzle\":{}}}",
      Hash(id.data(), id.size()), hash, width, height, format, (fetch1 >> 6) & 3, swizzle);
  return snapshot.json;
}

void Draw(const PPCContext& c, uint8_t* b) {
  const uint64_t size = uint64_t(c.r5.u32) * c.r7.u32;
  if (size > 16 * 1024 * 1024 || !c.r6.u32 || c.r7.u32 != 32)
    throw std::runtime_error("T21 unsupported vertex extent");
  const auto device = c.r3.u32;
  // The XDK table at device+31B0 stores the texture object for sampler zero.
  const auto bound_texture = Read(b, device + 0x31b0);
  const auto texture = Texture(b, bound_texture);
  // Cross-check the header against the GPU fetch constant actually written by
  // SetTexture (device+484 = slot 0 dword 1). Audit only, never serialized.
  if (bound_texture) {
    const uint32_t fetch1 = Read(b, bound_texture + 0x20);
    const uint32_t gpu = (fetch1 & 0x1ffff000) + (((fetch1 >> 20) + 0x200) & 0x1000);
    ++(gpu == (Read(b, device + 0x484) & 0xfffff000) ? texture_base_matches : texture_base_mismatches);
  }
  const auto rt = render_textures.find(bound_texture);
  const auto render_target = rt == render_textures.end() ? "null" : fmt::format("\"rt/{}\"", rt->second);
  // The actual Xbox declaration has FLOAT4@0, D3DCOLOR@16, FLOAT2@20.
  // DWORD@28 is never fetched and is uninitialized in triangle batching.
  // Validate the active declaration before excluding those padding bytes.
  const auto declaration = Read(b, device + 0x2ed8);
  constexpr uint32_t offsets[]{0, 16, 20};
  constexpr uint32_t types[]{0x001a23a6, 0x00182886, 0x002a23b9};
  if (!declaration || Read(b, declaration + 0x18) != 3)
    throw std::runtime_error("T21 unsupported vertex declaration");
  for (uint32_t i = 0; i < 3; ++i)
    if (Read(b, declaration + 0x34 + i * 12) != offsets[i] || Read(b, declaration + 0x38 + i * 12) != types[i])
      throw std::runtime_error("T21 unsupported vertex attributes");
  std::vector<uint8_t> vertex_bytes(size_t(size), 0);
  for (uint32_t i = 0; i < c.r5.u32; ++i)
    std::copy_n(b + c.r6.u32 + i * 32, 28, vertex_bytes.data() + i * 32);
  const auto vertices = Blob(vertex_bytes.data(), vertex_bytes.size());
  // Snapshot inline state too: PoolEffect never calls a sampler setter.
  // Physical addresses in texture fetch words 1 and 5 are removed.
  std::array<uint32_t, 6> sampler{};
  for (uint32_t i = 0; i < 6; ++i) sampler[i] = Read(b, device + 0x480 + i * 4);
  sampler[1] &= 0xfff; sampler[5] &= 0xfff;
  constexpr size_t constants_size = 0x2000; // VS +780..177F, PS +1780..277F.
  std::vector<uint8_t> state(constants_size + 0x30);
  std::copy_n(b + device + 0x780, constants_size, state.data());
  std::copy_n(b + device + 0x2934, 0x30, state.data() + constants_size);
  // RB_DEPTHCONTROL (2934: 822AD9D8/822ADA18) has all three enable bits clear in
  // Sexy's 2D pipeline. The depth surface format then has no raster effect.
  // XDK SetDepthStencilSurface (822B02EC..300) may change it asynchronously
  // during loading. Do not make unused surface metadata a draw argument.
  if ((Read(b, device + 0x2934) & 7) == 0)
    std::fill_n(state.data() + constants_size + 12, 4, uint8_t(0));
  if (last_state != state) {
    last_state_hash = Blob(state.data(), state.size());
    last_state = std::move(state);
  }
  const auto viewport = viewports.find(device);
  if (viewport == viewports.end()) throw std::runtime_error("T21 unobserved viewport");
  commands.push_back(fmt::format("{{\"op\":\"draw\",\"seam\":\"{:08X}\",\"primitive\":{},\"count\":{},\"stride\":{},\"vertices_sha256\":\"{}\",\"texture\":{},"
      "\"sampler\":[{},{},{},{},{},{}],\"state_sha256\":\"{}\",\"viewport_be\":\"{}\",\"render_target_texture\":{}}}",
      scopes.empty() ? 0u : scopes.back(), c.r4.u32, c.r5.u32, c.r7.u32, vertices, texture, sampler[0], sampler[1], sampler[2], sampler[3], sampler[4], sampler[5],
      last_state_hash, Hex(viewport->second.data(), viewport->second.size()), render_target));
}

template<uint32_t Address>
void Seam(PPCFunc* body, PPCContext& c, uint8_t* b) {
  if (!pvz::native::RenderSeamTracing()) { body(c, b); return; }
  {
    std::lock_guard lock(mutex);
    ++seam_counts[Address].calls;
  }
  struct Scope { Scope() { scopes.push_back(Address); } ~Scope() { scopes.pop_back(); } } guard;
  // Initialization and redundant state setters are counted independently.
  // Draw snapshots consume their resulting state; the canonical stream has
  // one record per raster operation, without duplicate nested wrapper calls.
  body(c, b);
}
template<uint32_t Address>
void Xdk(PPCFunc* body, PPCContext& c, uint8_t* b) {
  if (!pvz::native::RenderSeamTracing()) { body(c, b); return; }
  struct Depth { Depth() { ++xdk_depth; } ~Depth() { --xdk_depth; } } guard;
  {
    std::lock_guard lock(mutex);
    auto& n = xdk_counts[Address]; ++n.calls;
    if (scopes.empty() && xdk_depth == 1) { ++n.outside; ++n.outside_lr[uint32_t(c.lr)]; }
    if constexpr (Address == 0x826156D0) if (taking) Draw(c, b);
    if constexpr (Address == 0x822AFE30) {
      if (!c.r4.u32) throw std::runtime_error("T21 null viewport");
      std::copy_n(b + c.r4.u32, 24, viewports[c.r3.u32].data());
    }
    if constexpr (Address == 0x822BC9A8) if (taking) {
      // Resolve writes to a texture; r6 is a texture object, never a color.
      const auto destination = c.r6.u32;
      const auto it = render_textures.try_emplace(destination, render_textures.size() + 1).first;
      std::array<uint32_t, 6> descriptor{};
      if (!destination) throw std::runtime_error("T21 resolve without destination texture");
      for (uint32_t i = 0; i < 6; ++i) descriptor[i] = Read(b, destination + 0x1c + i * 4);
      descriptor[1] &= 0xfff; descriptor[5] &= 0xfff;
      commands.push_back(fmt::format("{{\"op\":\"resolve\",\"flags\":{},\"destination\":\"rt/{}\",\"descriptor\":[{},{},{},{},{},{}],"
          "\"source_rect_be\":\"{}\",\"destination_point_be\":\"{}\",\"level\":{},\"slice\":{},\"default_surface\":{},"
          "\"f1_bits\":{},\"stack_5c\":{},\"stack_64\":{}}}", c.r4.u32, it->second,
          descriptor[0], descriptor[1], descriptor[2], descriptor[3], descriptor[4], descriptor[5],
          c.r5.u32 ? Hex(b + c.r5.u32, 16) : "", c.r7.u32 ? Hex(b + c.r7.u32, 8) : "",
          c.r8.u32, c.r9.u32, c.r10.u32 == 0, c.f1.u64, Read(b, c.r1.u32 + 0x5c), Read(b, c.r1.u32 + 0x64)));
    }
    if constexpr (Address == 0x822B1868) if (taking) {
      if (c.r4.u32 > 4096 || (c.r4.u32 && !c.r5.u32)) throw std::runtime_error("T21 invalid clear rectangles");
      commands.push_back(fmt::format("{{\"op\":\"clear\",\"flags\":{},\"color_argb\":{},\"depth_bits\":{},\"stencil\":{},\"rects_be\":\"{}\"}}",
          c.r6.u32, c.r7.u32, c.f1.u64, c.r9.u32, c.r4.u32 ? Hex(b + c.r5.u32, size_t(c.r4.u32) * 16) : ""));
    }
  }
  body(c, b);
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
}

namespace pvz::native {
bool HoldRenderUpdate() {
  return T14HoldRenderUpdate() || (RenderSeamTracing() && REXCVAR_GET(pvz_replay_frame_locked) && pvz::replay_step.load() > t21::drawn_step.load());
}
int64_t RenderClockSeconds() {
  return RenderSeamTracing() ? int64_t(pvz::replay_step.load() / 100) : T14RenderClockSeconds();
}
}
REX_EXTERN(t21_original_root);
REX_HOOK_RAW(sub_824A7190) {
  if (!pvz::native::RenderSeamTracing()) { t21_original_root(ctx, base); return; }
  if (!REXCVAR_GET(pvz_replay_frame_locked)) throw std::runtime_error("T21 requires frame-locked replay");
  { std::lock_guard lock(t21::mutex); t21::Open(); }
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
  t21::taking = step >= t21::StartStep() && step > t21::drawn_step.load() && t21::frames < REXCVAR_GET(pvz_render_seam_steps);
  t21::commands.clear();
  try { t21_original_root(ctx, base); } catch (...) { t21::taking = false; throw; }
  t21::last_root_return.store(ctx.r3.u64);
  const bool take = t21::taking; t21::taking = false;
  t21::drawn_step.store(step);
  if (!take) return;
  std::lock_guard lock(t21::mutex);
  t21::blob_data.flush(); t21::blob_index.flush();
  if (!t21::blob_data || !t21::blob_index) throw std::runtime_error("T21 blob flush failed");
  t21::output << "{\"record\":\"frame\",\"step\":" << step << ",\"commands\":[";
  for (size_t i = 0; i < t21::commands.size(); ++i) t21::output << (i ? "," : "") << t21::commands[i];
  t21::output << "]}\n";
  if (++t21::frames == REXCVAR_GET(pvz_render_seam_steps)) {
    t21::output << "{\"record\":\"totals\",\"frames\":" << t21::frames << "}\n";
    // Loading and unselected redraw counts are process diagnostics. Keeping
    // them separate avoids weakening byte equality for the command stream.
    std::ofstream audit(std::filesystem::path(REXCVAR_GET(pvz_render_seam_trace) + ".audit.json"), std::ios::binary);
    t21::output.swap(audit);
    t21::output << "{\"record\":\"audit\",\"frames\":" << t21::frames << ",\"skipped_duplicate_draws\":" << t21::skipped_draws.load()
        << ",\"crt_initial_seeds\":" << t21::crt_initial_seeds << ",\"crt_particle_reseeds\":" << t21::crt_particle_seeds
        << ",\"particle_ids\":" << t21::particle_ids.size()
        << ",\"poison\":" << t21::Poison() << ",\"poisoned_mallocs\":" << t21::poisoned_mallocs.load()
        << ",\"poisoned_physical\":" << t21::poisoned_physical.load()
        << ",\"texture_base_matches\":" << t21::texture_base_matches << ",\"texture_base_mismatches\":" << t21::texture_base_mismatches;
    t21::CountsJson("seam", t21::seam_counts); t21::CountsJson("xdk", t21::xdk_counts);
    t21::output << "}\n";
    if (!t21::output) throw std::runtime_error("T21 audit write failed");
    t21::output.swap(audit);
    REXLOG_INFO("PvZ render seam completed steps {}", t21::frames);
  }
  t21::output.flush();
  if (!t21::output) throw std::runtime_error("T21 trace write failed");
}

// Owner-approved diagnostic input policy. Xbox seeds the CRT from host ticks
// at 82482114, then reseeds particle noise from an allocation address at
// 8228170C / 8228176C. Preserve the multiply and the original CRT generator;
// substitute only those two unstable inputs while T21 is enabled.
REX_EXTERN(__imp__sub_825F9810);
REX_HOOK_RAW(sub_825F9810) {
  if (pvz::native::RenderSeamTracing()) {
    std::lock_guard lock(t21::mutex);
    const auto caller = uint32_t(ctx.lr);
    if (caller == 0x82482118) {
      ctx.r3.u64 = t21::StableSeed();
      ++t21::crt_initial_seeds;
    } else if (caller == 0x82281714 || caller == 0x82281784) {
      const auto particle = ctx.r31.u32;
      const auto id = t21::particle_ids.try_emplace(particle, uint32_t(t21::particle_ids.size() + 1)).first->second;
      uint32_t multiplier = pvz::guest::Read(base, particle + 0x24);
      if (caller == 0x82281714) {
        --multiplier;
        if (multiplier == UINT32_MAX) multiplier = pvz::guest::Read(base, particle + 0x20) - 1;
      }
      ctx.r3.u64 = multiplier * id;
      ++t21::crt_particle_seeds;
    }
  }
  __imp__sub_825F9810(ctx, base);
}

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
REX_EXTERN(t21_original_present);
REX_HOOK_RAW(sub_822B2138) { t21::Xdk<0x822B2138>(t21_original_present, ctx, base); }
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
XDK(82617A38)
XDK(82617C48)
XDK(82617CB8)
#undef SEAM
#undef XDK
