#include "audio/audio_seam.h"

#include <atomic>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>

#include <rex/audio/audio_system.h>
#include <rex/audio/xma/decoder.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc/context.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>

#include "audio/native_audio.h"
#include "audio/music_probe.h"

REXCVAR_DEFINE_STRING(pvz_audio_seam_trace, "", "Diagnostics",
                      "T30 deterministic JSONL log of audio seam commands");
REXCVAR_DEFINE_UINT32(pvz_audio_seam_max_step, 0, "Diagnostics",
                      "T30 stop recording seam trace after logical step N (0=unlimited)");
REXCVAR_DEFINE_BOOL(pvz_audio_audit, false, "Diagnostics",
                    "T30 audit summary of XDK/FMOD/WMV audio calls");
REXCVAR_DEFINE_BOOL(pvz_native_audio, true, "PvZ",
                    "T30 route game SFX/music through native SDL3 audio backend");
REXCVAR_DECLARE(bool, pvz_skip_intro);

namespace pvz {
extern std::atomic<uint64_t> replay_step;
}  // namespace pvz

REX_EXTERN(pvz_orig_8254ABD8);
REX_EXTERN(pvz_orig_8254ACD8);
REX_EXTERN(pvz_orig_8254A2E8);
REX_EXTERN(pvz_orig_8254A7B8);
REX_EXTERN(pvz_orig_8254A4E8);
REX_EXTERN(pvz_orig_8254A558);
REX_EXTERN(pvz_orig_8254A360);
REX_EXTERN(pvz_orig_8254A3C0);
REX_EXTERN(pvz_orig_8254A668);

REX_EXTERN(pvz_orig_82592AF8);
REX_EXTERN(pvz_orig_82592B80);
REX_EXTERN(pvz_orig_82592BD8);
REX_EXTERN(pvz_orig_82592E90);
REX_EXTERN(pvz_orig_82592F48);
REX_EXTERN(pvz_orig_82592D90);
REX_EXTERN(pvz_orig_82592DF0);
REX_EXTERN(pvz_orig_82592E58);
REX_EXTERN(pvz_orig_82593038);
REX_EXTERN(pvz_orig_82593148);
REX_EXTERN(pvz_orig_82592FB8);

REX_EXTERN(pvz_orig_82558DE0);
REX_EXTERN(pvz_orig_82559C10);
REX_EXTERN(pvz_orig_82558BB0);
REX_EXTERN(pvz_orig_82558288);
REX_EXTERN(pvz_orig_82558598);
REX_EXTERN(pvz_orig_82558418);
REX_EXTERN(pvz_orig_825584D8);
REX_EXTERN(pvz_orig_82557E78);
REX_EXTERN(pvz_orig_82558668);
REX_EXTERN(pvz_orig_825587E0);
REX_EXTERN(pvz_orig_82557F50);
REX_EXTERN(pvz_orig_82558898);
REX_EXTERN(pvz_orig_82558978);
REX_EXTERN(pvz_orig_82557FE8);
REX_EXTERN(pvz_orig_825580C0);
REX_EXTERN(pvz_orig_82558AE8);
REX_EXTERN(pvz_orig_82558A50);

REX_EXTERN(pvz_orig_821C7638);
REX_EXTERN(pvz_orig_821C81F0);
REX_EXTERN(pvz_orig_824E50C0);

REX_EXTERN(pvz_orig_823B7520);
REX_EXTERN(pvz_orig_823B76A0);
REX_EXTERN(pvz_orig_823B78E0);
REX_EXTERN(pvz_orig_823B7700);
REX_EXTERN(pvz_orig_823B7A20);
REX_EXTERN(pvz_orig_823B7AD0);
REX_EXTERN(pvz_orig_823B7A38);
REX_EXTERN(pvz_orig_823B79A8);

REX_EXTERN(pvz_orig_822DAC48);
REX_EXTERN(pvz_wmv_create_body);
REX_EXTERN(pvz_wmv_render_body);
REX_EXTERN(pvz_xaudio_submit_body);

REX_EXTERN(sub_824B2D20);
REX_EXTERN(sub_825DDB78);

namespace {

constexpr uint32_t kFModSoundInstanceVtable = 0x82081EC4u;
constexpr uint32_t kPakInterfaceGlobalPtr = 0x828A3498u;
constexpr uint32_t kMusicSoundTag = 0x4D550000u;
constexpr uint32_t kMusicChannelTag = 0x4D430000u;

inline uint32_t GuestLoadU32(uint8_t* base, uint32_t addr) {
  uint32_t be = 0;
  std::memcpy(&be, rex::memory::GuestPtr<const void*>(base, addr), sizeof(be));
  return std::byteswap(be);
}

inline void GuestStoreU32(uint8_t* base, uint32_t addr, uint32_t val) {
  const uint32_t be = std::byteswap(val);
  std::memcpy(rex::memory::GuestPtr<void*>(base, addr), &be, sizeof(be));
}

inline uint8_t GuestLoadU8(uint8_t* base, uint32_t addr) {
  return *rex::memory::GuestPtr<const uint8_t*>(base, addr);
}

inline void GuestStoreU8(uint8_t* base, uint32_t addr, uint8_t val) {
  *rex::memory::GuestPtr<uint8_t*>(base, addr) = val;
}

thread_local int g_seam_depth = 0;
thread_local int g_load_sound_depth = 0;
thread_local std::string g_last_resolved_sound_path;

struct SeamAuditCounters {
  std::atomic<uint64_t> seam_calls{0};
  std::atomic<uint64_t> fmod_bypass_calls{0};
  std::atomic<uint64_t> xaudio_submit_total{0};
  std::atomic<uint64_t> xaudio_submit_during_wmv{0};
  std::atomic<uint64_t> xaudio_submit_outside_wmv{0};
  std::atomic<uint64_t> xma_create_total{0};
  std::atomic<uint64_t> xma_create_outside_seam_and_wmv{0};
  std::atomic<uint64_t> wmv_create_total{0};
  std::atomic<uint64_t> wmv_render_total{0};
  std::atomic<uint64_t> wmv_release_total{0};
};

struct SeamTraceState {
  std::mutex mu;
  std::ofstream out;
  bool opened = false;
  bool open_failed = false;
  uint64_t seq = 0;
  uint32_t next_inst_id = 1;
  std::unordered_map<uint32_t, uint32_t> guest_inst_to_id;
  std::unordered_map<uint32_t, uint32_t> guest_inst_to_sound;
  uint32_t shim_guest_base = 0;
  std::atomic<bool> wmv_active{false};
  std::atomic<bool> audit_registered{false};
  std::atomic<bool> has_main_thread{false};
  std::thread::id main_thread_id{};
};

SeamAuditCounters g_audit;
SeamTraceState g_trace;

struct SeamScope {
  SeamScope() {
    ++g_seam_depth;
    g_audit.seam_calls.fetch_add(1, std::memory_order_relaxed);
  }
  ~SeamScope() { --g_seam_depth; }
};

void RegisterExitAudit() {
  bool expected = false;
  if (g_trace.audit_registered.compare_exchange_strong(expected, true)) {
    std::atexit([]() { pvz::audio::FlushAudioSeamAudit(); });
  }
}

void EnsureTraceOpenLocked() {
  if (g_trace.opened || g_trace.open_failed) return;
  const std::string path = REXCVAR_GET(pvz_audio_seam_trace);
  if (path.empty()) return;
  RegisterExitAudit();
  std::error_code ec;
  auto parent = std::filesystem::path(path).parent_path();
  if (!parent.empty()) std::filesystem::create_directories(parent, ec);
  g_trace.out.open(path, std::ios::binary | std::ios::trunc);
  if (!g_trace.out) {
    g_trace.open_failed = true;
    REXLOG_WARN("PvZ AudioSeam: failed to open trace '{}'", path);
    return;
  }
  g_trace.opened = true;
}

std::string JsonEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
  return out;
}

std::string NormalizePath(std::string s) {
  for (char& ch : s) {
    if (ch == '\\') ch = '/';
    else ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

bool HasExtensionAfterSlash(const std::string& path) {
  const auto slash = path.find_last_of("/\\");
  const auto dot = path.find_last_of('.');
  return dot != std::string::npos && (slash == std::string::npos || dot > slash);
}

std::string ReadGuestStdString(uint8_t* base, uint32_t str_addr) {
  if (!str_addr || !base) return {};
  const uint32_t size = GuestLoadU32(base, str_addr + 20);
  const uint32_t cap = GuestLoadU32(base, str_addr + 24);
  if (size == 0 || size > 4096) return {};
  uint32_t data_addr = (cap >= 16) ? GuestLoadU32(base, str_addr + 4) : (str_addr + 4);
  if (!data_addr) return {};
  const char* chars = rex::memory::GuestPtr<const char*>(base, data_addr);
  return std::string(chars, size);
}

void EmitTraceLine(const std::string& body) {
  if (!pvz::audio::IsAudioSeamTraceEnabled()) return;
  std::lock_guard<std::mutex> lock(g_trace.mu);
  EnsureTraceOpenLocked();
  if (!g_trace.opened) return;
  const bool on_main = !g_trace.has_main_thread.load(std::memory_order_acquire) ||
                       (std::this_thread::get_id() == g_trace.main_thread_id);
  const uint64_t step = on_main ? pvz::replay_step.load(std::memory_order_relaxed) : 0ULL;
  static const uint32_t max_step = REXCVAR_GET(pvz_audio_seam_max_step);
  if (max_step > 0 && on_main && step > max_step) return;
  const uint64_t seq = ++g_trace.seq;
  g_trace.out << "{\"step\":" << step << ",\"seq\":" << seq << "," << body << "}\n";
  g_trace.out.flush();
}

void RecordMainThread() {
  if (!g_trace.has_main_thread.load(std::memory_order_acquire)) {
    std::lock_guard<std::mutex> lock(g_trace.mu);
    if (!g_trace.has_main_thread.load(std::memory_order_relaxed)) {
      g_trace.main_thread_id = std::this_thread::get_id();
      g_trace.has_main_thread.store(true, std::memory_order_release);
    }
  }
}

uint32_t AssignOrLookupInstId(uint32_t guest_inst, uint32_t sound_id = 0xFFFFFFFFu) {
  std::lock_guard<std::mutex> lock(g_trace.mu);
  auto it = g_trace.guest_inst_to_id.find(guest_inst);
  if (it != g_trace.guest_inst_to_id.end()) return it->second;
  const uint32_t id = g_trace.next_inst_id++;
  g_trace.guest_inst_to_id[guest_inst] = id;
  if (sound_id != 0xFFFFFFFFu) g_trace.guest_inst_to_sound[guest_inst] = sound_id;
  return id;
}

uint32_t LookupInstId(uint32_t guest_inst) {
  std::lock_guard<std::mutex> lock(g_trace.mu);
  auto it = g_trace.guest_inst_to_id.find(guest_inst);
  return (it != g_trace.guest_inst_to_id.end()) ? it->second : 0u;
}

void EraseInstMapping(uint32_t guest_inst) {
  std::lock_guard<std::mutex> lock(g_trace.mu);
  g_trace.guest_inst_to_id.erase(guest_inst);
  g_trace.guest_inst_to_sound.erase(guest_inst);
}

bool TryGetPakFile(PPCContext& ctx, uint8_t* base, const std::string& path,
                   uint32_t& out_ptr, uint32_t& out_size) {
  out_ptr = 0;
  out_size = 0;
  const uint32_t pak_mgr = GuestLoadU32(base, kPakInterfaceGlobalPtr);
  if (!pak_mgr || path.empty() || path.size() >= 380) {
    REXLOG_WARN("PvZ AudioSeam: TryGetPakFile skipped pak_mgr=0x{:08X} path='{}'", pak_mgr, path);
    return false;
  }

  const uint32_t frame = (ctx.r1.u32 - 512u) & ~15u;
  GuestStoreU32(base, frame + 0x10u, 0u);
  GuestStoreU32(base, frame + 0x14u, 0u);
  std::memcpy(rex::memory::GuestPtr<void*>(base, frame + 0x40u), path.c_str(), path.size() + 1);

  PPCContext sub_ctx = ctx;
  sub_ctx.r1.u64 = frame - 0x80u;
  sub_ctx.r3.u64 = pak_mgr;
  sub_ctx.r4.u64 = frame + 0x40u;
  sub_ctx.r5.u64 = frame + 0x10u;
  sub_ctx.r6.u64 = frame + 0x14u;
  sub_824B2D20(sub_ctx, base);
  const uint32_t ret = sub_ctx.r3.u32 & 0xFFu;
  out_ptr = GuestLoadU32(base, frame + 0x10u);
  out_size = GuestLoadU32(base, frame + 0x14u);
  if (ret == 0 || out_ptr == 0 || out_size == 0) {
    if (REXCVAR_GET(pvz_audio_audit)) {
      REXLOG_INFO("PvZ AudioSeam: TryGetPakFile('{}') -> ret={} ptr=0x{:08X} size={}",
                  path, ret, out_ptr, out_size);
    }
    return false;
  }
  return true;
}

constexpr uint32_t kMusicShimStride = 32u;

uint32_t GetOrAllocMusicShim(uint8_t* base, int32_t song_id) {
  std::lock_guard<std::mutex> lock(g_trace.mu);
  if (!g_trace.shim_guest_base) {
    auto* rt = rex::Runtime::instance();
    if (!rt || !rt->kernel_state() || !rt->kernel_state()->memory()) return 0;
    g_trace.shim_guest_base =
        rt->kernel_state()->memory()->SystemHeapAlloc(64u * kMusicShimStride, 0x10u);
    if (g_trace.shim_guest_base && base) {
      std::memset(base + g_trace.shim_guest_base, 0, 64u * kMusicShimStride);
      const float one = 1.0f;
      uint32_t one_bits = 0;
      std::memcpy(&one_bits, &one, sizeof(one_bits));
      for (uint32_t i = 0; i < 64u; ++i) {
        const uint32_t slot = g_trace.shim_guest_base + i * kMusicShimStride;
        GuestStoreU32(base, slot + 8u, one_bits);   // mVolume = 1.0f
        GuestStoreU32(base, slot + 16u, one_bits);  // mVolumeCap = 1.0f
      }
    }
  }
  if (!g_trace.shim_guest_base) return 0;
  return g_trace.shim_guest_base + static_cast<uint32_t>(song_id & 63) * kMusicShimStride;
}

uint32_t EncodeMusicSongId(int32_t song_id) {
  return static_cast<uint32_t>(song_id) & 0xFFFFu;
}

}  // namespace

namespace pvz::audio {

bool IsNativeAudioEnabled() {
  static const bool enabled = []() {
    if (REXCVAR_GET(pvz_native_audio)) return true;
    const char* env = std::getenv("PVZ_NATIVE_AUDIO");
    return env && env[0] == '1';
  }();
  return enabled;
}

bool IsAudioSeamTraceEnabled() {
  static const bool enabled = !REXCVAR_GET(pvz_audio_seam_trace).empty();
  return enabled;
}

void NoteWmvStart(const char* name, bool skipped) {
  g_audit.wmv_create_total.fetch_add(1, std::memory_order_relaxed);
  if (!skipped) g_trace.wmv_active.store(true, std::memory_order_relaxed);
  std::ostringstream oss;
  oss << "\"cmd\":\"WmvStart\",\"file\":\"" << JsonEscape(name ? name : "")
      << "\",\"skip\":" << (skipped ? "true" : "false");
  EmitTraceLine(oss.str());
}

void NoteWmvStop(const char* reason) {
  if (g_trace.wmv_active.exchange(false, std::memory_order_relaxed)) {
    std::ostringstream oss;
    oss << "\"cmd\":\"WmvStop\",\"reason\":\"" << JsonEscape(reason ? reason : "") << "\"";
    EmitTraceLine(oss.str());
  }
}

void FlushAudioSeamAudit() {
  const bool audit_enabled = REXCVAR_GET(pvz_audio_audit) || IsAudioSeamTraceEnabled() ||
                             IsNativeAudioEnabled();
  {
    std::lock_guard<std::mutex> lock(g_trace.mu);
    if (g_trace.out.is_open()) g_trace.out.flush();
  }
  if (!audit_enabled) return;
  REXLOG_INFO(
      "PvZ AudioSeam Audit: native={} seam_calls={} fmod_bypass={} "
      "xaudio_submit={} (during_wmv={} outside_wmv={}) "
      "xma_create={} (outside_seam_wmv={}) wmv_create={} wmv_render={} wmv_release={}",
      IsNativeAudioEnabled() ? 1 : 0,
      g_audit.seam_calls.load(std::memory_order_relaxed),
      g_audit.fmod_bypass_calls.load(std::memory_order_relaxed),
      g_audit.xaudio_submit_total.load(std::memory_order_relaxed),
      g_audit.xaudio_submit_during_wmv.load(std::memory_order_relaxed),
      g_audit.xaudio_submit_outside_wmv.load(std::memory_order_relaxed),
      g_audit.xma_create_total.load(std::memory_order_relaxed),
      g_audit.xma_create_outside_seam_and_wmv.load(std::memory_order_relaxed),
      g_audit.wmv_create_total.load(std::memory_order_relaxed),
      g_audit.wmv_render_total.load(std::memory_order_relaxed),
      g_audit.wmv_release_total.load(std::memory_order_relaxed));
}

}  // namespace pvz::audio

// ---- Audio bootstrap / FMOD / XDK audit hooks ----

REX_HOOK_RAW(sub_824E50C0) {
  SeamScope scope;
  RegisterExitAudit();
  RecordMainThread();
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().Initialize();
  }
  pvz_orig_824E50C0(ctx, base);
}

REX_HOOK_RAW(sub_823B7520) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (g_seam_depth == 0) g_audit.fmod_bypass_calls.fetch_add(1, std::memory_order_relaxed);
    if (ctx.r3.u32) GuestStoreU32(base, ctx.r3.u32, 0xF00D0001u);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B7520(ctx, base);
}

REX_HOOK_RAW(sub_823B76A0) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (g_seam_depth == 0) g_audit.fmod_bypass_calls.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B76A0(ctx, base);
}

REX_HOOK_RAW(sub_823B78E0) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (ctx.r5.u32) GuestStoreU32(base, ctx.r5.u32, 0xF00D0002u);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B78E0(ctx, base);
}

REX_HOOK_RAW(sub_823B7700) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (g_seam_depth == 0) g_audit.fmod_bypass_calls.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B7700(ctx, base);
}

REX_HOOK_RAW(sub_823B7A38) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (g_seam_depth == 0) g_audit.fmod_bypass_calls.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B7A38(ctx, base);
}

REX_HOOK_RAW(sub_823B79A8) {
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (g_seam_depth == 0) g_audit.fmod_bypass_calls.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B79A8(ctx, base);
}

REX_HOOK_RAW(sub_823B7A20) {
  const uint32_t handle = ctx.r3.u32;
  const int32_t ch = ctx.r4.s32;
  const float vol = static_cast<float>(ctx.f1.f64);
  if (g_seam_depth > 0) {
    std::ostringstream oss;
    oss << "\"cmd\":\"SetLayerVolume\",\"channel\":" << ch << ",\"volume\":" << vol;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if ((handle & 0xFFFF0000u) == kMusicSoundTag) {
      const int32_t song_id = static_cast<int32_t>(handle & 0xFFFFu);
      pvz::audio::NativeAudioEngine::Instance().SetMusicChannelVolume(song_id, ch, vol);
    }
    ctx.r3.s64 = 0;
    return;
  }
  pvz_orig_823B7A20(ctx, base);
}

REX_HOOK_RAW(sub_823B7AD0) {
  const uint32_t handle = ctx.r3.u32;
  const int32_t pos = ctx.r4.s32;
  const uint32_t postype = ctx.r5.u32;
  if (pvz::audio::IsNativeAudioEnabled()) {
    if ((handle & 0xFFFF0000u) == kMusicChannelTag && postype == 256u) {
      const int32_t song_id = static_cast<int32_t>(handle & 0xFFFFu);
      std::ostringstream oss;
      oss << "\"cmd\":\"SetMusicOrder\",\"song_id\":" << song_id << ",\"order\":" << pos;
      EmitTraceLine(oss.str());
      pvz::audio::NativeAudioEngine::Instance().SetMusicOrderPos(song_id, pos);
    }
    ctx.r3.s64 = 0;
    return;
  }
  if (g_seam_depth > 0 && postype == 256u) {
    std::ostringstream oss;
    oss << "\"cmd\":\"SetMusicOrder\",\"song_id\":-1,\"order\":" << pos;
    EmitTraceLine(oss.str());
  }
  pvz_orig_823B7AD0(ctx, base);
}

// ---- XDK & WMV audit + trace hooks (chained via CMake COMPILE_DEFINITIONS) ----

REX_HOOK_RAW(sub_822DB228) {
  SeamScope scope;
  RegisterExitAudit();
  RecordMainThread();
  pvz_wmv_create_body(ctx, base);
  const bool skipped = REXCVAR_GET(pvz_skip_intro) || (ctx.r3.s32 < 0);
  pvz::audio::NoteWmvStart("PopCap_Logo_MedQual_720p.wmv", skipped);
}

REX_HOOK_RAW(sub_822DAC58) {
  SeamScope scope;
  g_audit.wmv_render_total.fetch_add(1, std::memory_order_relaxed);
  pvz_wmv_render_body(ctx, base);
  if (ctx.r3.u32 == 1u) {
    g_trace.wmv_active.store(true, std::memory_order_relaxed);
  } else {
    pvz::audio::NoteWmvStop("ended");
  }
}

REX_HOOK_RAW(sub_822DAC48) {
  SeamScope scope;
  g_audit.wmv_release_total.fetch_add(1, std::memory_order_relaxed);
  pvz::audio::NoteWmvStop("released");
  pvz_orig_822DAC48(ctx, base);
}

REX_HOOK_RAW(__imp__XAudioSubmitRenderDriverFrame) {
  g_audit.xaudio_submit_total.fetch_add(1, std::memory_order_relaxed);
  if (g_trace.wmv_active.load(std::memory_order_relaxed)) {
    g_audit.xaudio_submit_during_wmv.fetch_add(1, std::memory_order_relaxed);
  } else {
    g_audit.xaudio_submit_outside_wmv.fetch_add(1, std::memory_order_relaxed);
    if (pvz::audio::IsNativeAudioEnabled()) {
      auto* rt = rex::Runtime::instance();
      auto* audio = rt ? static_cast<rex::audio::AudioSystem*>(rt->audio_system()) : nullptr;
      if (audio) audio->SubmitFrame(static_cast<size_t>(ctx.r3.u32 & 0xFFFFu), ctx.r4.u32);
      ctx.r3.u64 = 0;
      return;
    }
  }
  pvz_xaudio_submit_body(ctx, base);
}

REX_HOOK_RAW(__imp__XMACreateContext) {
  g_audit.xma_create_total.fetch_add(1, std::memory_order_relaxed);
  if (g_seam_depth == 0 && !g_trace.wmv_active.load(std::memory_order_relaxed)) {
    g_audit.xma_create_outside_seam_and_wmv.fetch_add(1, std::memory_order_relaxed);
  }
  auto* rt = rex::Runtime::instance();
  auto* ks = rt ? rt->kernel_state() : nullptr;
  auto* audio = rt ? static_cast<rex::audio::AudioSystem*>(rt->audio_system()) : nullptr;
  auto* xma = audio ? audio->xma_decoder() : nullptr;
  if (!xma || !ctx.r3.u32) {
    ctx.r3.s64 = static_cast<int32_t>(0xC0000017u);
    return;
  }
  const uint32_t ptr = xma->AllocateContext();
  GuestStoreU32(base, ctx.r3.u32, ptr);
  ctx.r3.s64 = ptr ? 0 : static_cast<int32_t>(0xC0000017u);
}

// ---- Sexy::FModSoundManager ----

REX_HOOK_RAW(sub_8254ABD8) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().Initialize();
  }
  pvz_orig_8254ABD8(ctx, base);
}

REX_HOOK_RAW(sub_8254ACD8) {
  SeamScope scope;
  pvz_orig_8254ACD8(ctx, base);
}

REX_HOOK_RAW(sub_8254A2E8) {
  SeamScope scope;
  pvz_orig_8254A2E8(ctx, base);
}

REX_HOOK_RAW(sub_8254A7B8) {
  SeamScope scope;
  const uint32_t self = ctx.r3.u32;
  const uint32_t sound_id = ctx.r4.u32;
  const std::string raw_name = ReadGuestStdString(base, ctx.r5.u32);
  const bool wait_flag = (ctx.r6.u32 & 0xFFu) != 0;

  if (pvz::audio::IsNativeAudioEnabled()) {
    if (sound_id >= 256u) {
      ctx.r3.u64 = 0;
      return;
    }
    std::string resolved;
    uint32_t data_ptr = 0;
    uint32_t data_size = 0;
    bool loaded = false;
    if (HasExtensionAfterSlash(raw_name)) {
      if (TryGetPakFile(ctx, base, raw_name, data_ptr, data_size)) {
        resolved = raw_name;
        loaded = pvz::audio::NativeAudioEngine::Instance().LoadSound(
            sound_id, NormalizePath(resolved),
            rex::memory::GuestPtr<const uint8_t*>(base, data_ptr), data_size);
      }
    } else {
      static constexpr const char* kExts[] = {".xma", ".wav", ".mp3", ".ogg", ".au"};
      for (const char* ext : kExts) {
        const std::string cand = raw_name + ext;
        if (TryGetPakFile(ctx, base, cand, data_ptr, data_size)) {
          resolved = cand;
          loaded = pvz::audio::NativeAudioEngine::Instance().LoadSound(
              sound_id, NormalizePath(resolved),
              rex::memory::GuestPtr<const uint8_t*>(base, data_ptr), data_size);
          if (loaded) break;
        }
      }
    }
    if (loaded) {
      GuestStoreU32(base, self + (sound_id + 2u) * 4u, sound_id + 1u);
    }
    std::ostringstream oss;
    oss << "\"cmd\":\"LoadSound\",\"sound_id\":" << sound_id
        << ",\"file\":\"" << JsonEscape(NormalizePath(loaded ? resolved : raw_name))
        << "\",\"wait\":" << (wait_flag ? "true" : "false")
        << ",\"ok\":" << (loaded ? "true" : "false");
    EmitTraceLine(oss.str());
    ctx.r3.u64 = loaded ? 1u : 0u;
    return;
  }

  ++g_load_sound_depth;
  if (HasExtensionAfterSlash(raw_name)) {
    g_last_resolved_sound_path = raw_name;
  } else if (g_load_sound_depth == 1) {
    g_last_resolved_sound_path.clear();
  }
  pvz_orig_8254A7B8(ctx, base);
  const bool ok = (ctx.r3.u32 & 0xFFu) != 0;
  --g_load_sound_depth;
  if (g_load_sound_depth == 0) {
    const std::string& chosen =
        g_last_resolved_sound_path.empty() ? raw_name : g_last_resolved_sound_path;
    std::ostringstream oss;
    oss << "\"cmd\":\"LoadSound\",\"sound_id\":" << sound_id
        << ",\"file\":\"" << JsonEscape(NormalizePath(chosen))
        << "\",\"wait\":" << (wait_flag ? "true" : "false")
        << ",\"ok\":" << (ok ? "true" : "false");
    EmitTraceLine(oss.str());
  }
}

REX_HOOK_RAW(sub_8254A4E8) {
  SeamScope scope;
  const uint32_t self = ctx.r3.u32;
  const uint32_t sound_id = ctx.r4.u32;
  std::ostringstream oss;
  oss << "\"cmd\":\"ReleaseSound\",\"sound_id\":" << sound_id;
  EmitTraceLine(oss.str());
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (sound_id < 256u) {
      GuestStoreU32(base, self + (sound_id + 2u) * 4u, 0u);
      pvz::audio::NativeAudioEngine::Instance().ReleaseSound(sound_id);
    }
    return;
  }
  pvz_orig_8254A4E8(ctx, base);
}

REX_HOOK_RAW(sub_8254A558) {
  SeamScope scope;
  pvz_orig_8254A558(ctx, base);
}

REX_HOOK_RAW(sub_8254A360) {
  SeamScope scope;
  if (pvz::audio::MusicProbeEnabled()) ctx.f1.f64 = 0.0;
  const uint32_t self = ctx.r3.u32;
  const double vol = ctx.f1.f64;
  std::ostringstream oss;
  oss << "\"cmd\":\"SetSfxMasterVolume\",\"volume\":" << vol;
  EmitTraceLine(oss.str());
  if (pvz::audio::IsNativeAudioEnabled()) {
    const float fvol = static_cast<float>(vol);
    uint32_t raw = 0;
    std::memcpy(&raw, &fvol, sizeof(raw));
    GuestStoreU32(base, self + 4u, raw);
    pvz::audio::NativeAudioEngine::Instance().SetSfxMasterVolume(vol);
    return;
  }
  pvz_orig_8254A360(ctx, base);
}

REX_HOOK_RAW(sub_8254A3C0) {
  SeamScope scope;
  const uint32_t self = ctx.r3.u32;
  const uint32_t sound_id = ctx.r4.u32;

  if (pvz::audio::IsNativeAudioEnabled()) {
    if (sound_id >= 256u || GuestLoadU32(base, self + (sound_id + 2u) * 4u) == 0u) {
      ctx.r3.u64 = 0;
      return;
    }
    const uint32_t handle = pvz::audio::NativeAudioEngine::Instance().CreateSoundInstance(sound_id);
    if (!handle) {
      ctx.r3.u64 = 0;
      return;
    }
    PPCContext alloc_ctx = ctx;
    alloc_ctx.r3.u64 = 20u;
    sub_825DDB78(alloc_ctx, base);
    const uint32_t guest_inst = alloc_ctx.r3.u32;
    if (!guest_inst) {
      pvz::audio::NativeAudioEngine::Instance().ReleaseSoundInstance(handle);
      ctx.r3.u64 = 0;
      return;
    }
    GuestStoreU32(base, guest_inst + 0u, kFModSoundInstanceVtable);
    GuestStoreU32(base, guest_inst + 4u, self);
    GuestStoreU8(base, guest_inst + 8u, 0u);
    GuestStoreU8(base, guest_inst + 9u, 1u);
    GuestStoreU8(base, guest_inst + 10u, 0u);
    GuestStoreU8(base, guest_inst + 11u, 0u);
    GuestStoreU32(base, guest_inst + 12u, sound_id + 1u);
    GuestStoreU32(base, guest_inst + 16u, handle);
    {
      std::lock_guard<std::mutex> lock(g_trace.mu);
      g_trace.guest_inst_to_id[guest_inst] = handle;
      g_trace.guest_inst_to_sound[guest_inst] = sound_id;
    }
    std::ostringstream oss;
    oss << "\"cmd\":\"CreateSoundInstance\",\"inst_id\":" << handle
        << ",\"sound_id\":" << sound_id;
    EmitTraceLine(oss.str());
    ctx.r3.u64 = guest_inst;
    return;
  }

  pvz_orig_8254A3C0(ctx, base);
  const uint32_t guest_inst = ctx.r3.u32;
  if (guest_inst) {
    const uint32_t id = AssignOrLookupInstId(guest_inst, sound_id);
    std::ostringstream oss;
    oss << "\"cmd\":\"CreateSoundInstance\",\"inst_id\":" << id
        << ",\"sound_id\":" << sound_id;
    EmitTraceLine(oss.str());
  }
}

REX_HOOK_RAW(sub_8254A668) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().ReleaseFreeChannels();
  }
  pvz_orig_8254A668(ctx, base);
}

// ---- Sexy::FModSoundInstance ----

REX_HOOK_RAW(sub_82593038) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  const bool looping = (ctx.r4.u32 & 0xFFu) != 0;
  const bool auto_release = (ctx.r5.u32 & 0xFFu) != 0;
  const uint32_t inst_id = LookupInstId(inst);
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstancePlay\",\"inst_id\":" << inst_id
        << ",\"looping\":" << (looping ? "true" : "false")
        << ",\"auto_release\":" << (auto_release ? "true" : "false");
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (!inst || GuestLoadU8(base, inst + 9u) == 0u) {
      ctx.r3.u64 = 0;
      return;
    }
    const uint32_t handle = GuestLoadU32(base, inst + 16u);
    GuestStoreU8(base, inst + 8u, auto_release ? 1u : 0u);
    pvz::audio::NativeAudioEngine::Instance().InstancePlay(handle, looping, auto_release);
    ctx.r3.u64 = (handle != 0u) ? 1u : 0u;
    return;
  }
  pvz_orig_82593038(ctx, base);
}

REX_HOOK_RAW(sub_82592D90) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstanceStop\",\"inst_id\":" << LookupInstId(inst);
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (inst) {
      const uint32_t handle = GuestLoadU32(base, inst + 16u);
      pvz::audio::NativeAudioEngine::Instance().InstanceStop(handle);
    }
    return;
  }
  pvz_orig_82592D90(ctx, base);
}

REX_HOOK_RAW(sub_82592AF8) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  if (g_seam_depth == 1) {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstanceRelease\",\"inst_id\":" << LookupInstId(inst);
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (inst) {
      const uint32_t handle = GuestLoadU32(base, inst + 16u);
      pvz::audio::NativeAudioEngine::Instance().InstanceStop(handle);
      pvz::audio::NativeAudioEngine::Instance().ReleaseSoundInstance(handle);
      GuestStoreU32(base, inst + 16u, 0u);
      GuestStoreU8(base, inst + 10u, 1u);
    }
    return;
  }
  pvz_orig_82592AF8(ctx, base);
}

REX_HOOK_RAW(sub_82592B80) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  const double vol = ctx.f1.f64;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstanceSetVolume\",\"inst_id\":" << LookupInstId(inst)
        << ",\"volume\":" << vol;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (inst) {
      pvz::audio::NativeAudioEngine::Instance().InstanceSetVolume(GuestLoadU32(base, inst + 16u), vol);
    }
    return;
  }
  pvz_orig_82592B80(ctx, base);
}

REX_HOOK_RAW(sub_82592BD8) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  const int32_t pan = ctx.r4.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstanceSetPan\",\"inst_id\":" << LookupInstId(inst)
        << ",\"pan\":" << pan;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (inst) {
      pvz::audio::NativeAudioEngine::Instance().InstanceSetPan(GuestLoadU32(base, inst + 16u), pan);
    }
    return;
  }
  pvz_orig_82592BD8(ctx, base);
}

REX_HOOK_RAW(sub_82592E90) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  const double steps = ctx.f1.f64;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"InstanceAdjustPitch\",\"inst_id\":" << LookupInstId(inst)
        << ",\"steps\":" << steps;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (inst) {
      pvz::audio::NativeAudioEngine::Instance().InstanceAdjustPitch(GuestLoadU32(base, inst + 16u), steps);
    }
    return;
  }
  pvz_orig_82592E90(ctx, base);
}

REX_HOOK_RAW(sub_82592DF0) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    const uint32_t inst = ctx.r3.u32;
    const bool playing =
        inst && GuestLoadU8(base, inst + 9u) != 0u &&
        pvz::audio::NativeAudioEngine::Instance().InstanceIsPlaying(GuestLoadU32(base, inst + 16u));
    ctx.r3.u64 = playing ? 1u : 0u;
    return;
  }
  pvz_orig_82592DF0(ctx, base);
}

REX_HOOK_RAW(sub_82592E58) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    const uint32_t inst = ctx.r3.u32;
    ctx.r3.u64 = (inst && GuestLoadU8(base, inst + 10u) != 0u) ? 1u : 0u;
    return;
  }
  pvz_orig_82592E58(ctx, base);
}

REX_HOOK_RAW(sub_82592F48) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    const uint32_t inst = ctx.r3.u32;
    ctx.f1.f64 = inst
        ? pvz::audio::NativeAudioEngine::Instance().InstanceGetVolume(GuestLoadU32(base, inst + 16u))
        : -1.0;
    return;
  }
  pvz_orig_82592F48(ctx, base);
}

REX_HOOK_RAW(sub_82592FB8) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  if (pvz::audio::IsNativeAudioEnabled() && inst) {
    const uint32_t handle = GuestLoadU32(base, inst + 16u);
    if (handle) {
      pvz::audio::NativeAudioEngine::Instance().InstanceStop(handle);
      pvz::audio::NativeAudioEngine::Instance().ReleaseSoundInstance(handle);
      GuestStoreU32(base, inst + 16u, 0u);
    }
    GuestStoreU8(base, inst + 10u, 1u);
  }
  EraseInstMapping(inst);
  pvz_orig_82592FB8(ctx, base);
}

REX_HOOK_RAW(sub_82593148) {
  SeamScope scope;
  const uint32_t inst = ctx.r3.u32;
  if (pvz::audio::IsNativeAudioEnabled() && inst) {
    const uint32_t handle = GuestLoadU32(base, inst + 16u);
    if (handle) {
      pvz::audio::NativeAudioEngine::Instance().InstanceStop(handle);
      pvz::audio::NativeAudioEngine::Instance().ReleaseSoundInstance(handle);
      GuestStoreU32(base, inst + 16u, 0u);
    }
    GuestStoreU8(base, inst + 10u, 1u);
  }
  EraseInstMapping(inst);
  pvz_orig_82593148(ctx, base);
}

// ---- Sexy::FModMusicInterface ----

REX_HOOK_RAW(sub_82558DE0) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().Initialize();
  }
  pvz_orig_82558DE0(ctx, base);
}

REX_HOOK_RAW(sub_82559C10) {
  SeamScope scope;
  pvz_orig_82559C10(ctx, base);
}

REX_HOOK_RAW(sub_82558BB0) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  const std::string name = ReadGuestStdString(base, ctx.r5.u32);
  if (pvz::audio::IsNativeAudioEnabled()) {
    uint32_t data_ptr = 0;
    uint32_t data_size = 0;
    bool loaded = false;
    if (TryGetPakFile(ctx, base, name, data_ptr, data_size)) {
      loaded = pvz::audio::NativeAudioEngine::Instance().LoadMusic(
          song_id, NormalizePath(name),
          rex::memory::GuestPtr<const uint8_t*>(base, data_ptr), data_size);
    }
    std::ostringstream oss;
    oss << "\"cmd\":\"LoadMusic\",\"song_id\":" << song_id
        << ",\"file\":\"" << JsonEscape(NormalizePath(name))
        << "\",\"ok\":" << (loaded ? "true" : "false");
    EmitTraceLine(oss.str());
    ctx.r3.u64 = loaded ? 1u : 0u;
    return;
  }
  pvz_orig_82558BB0(ctx, base);
  const bool ok = (ctx.r3.u32 & 0xFFu) != 0;
  std::ostringstream oss;
  oss << "\"cmd\":\"LoadMusic\",\"song_id\":" << song_id
      << ",\"file\":\"" << JsonEscape(NormalizePath(name))
      << "\",\"ok\":" << (ok ? "true" : "false");
  EmitTraceLine(oss.str());
}

REX_HOOK_RAW(sub_82558288) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  const int32_t offset = ctx.r5.s32;
  const bool no_loop = (ctx.r6.u32 & 0xFFu) != 0;
  const bool keep_volume = (ctx.r7.u32 & 0xFFu) != 0;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"PlayMusic\",\"song_id\":" << song_id
        << ",\"offset\":" << offset
        << ",\"no_loop\":" << (no_loop ? "true" : "false")
        << ",\"keep_volume\":" << (keep_volume ? "true" : "false");
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    if (keep_volume) {
      const uint32_t shim = GetOrAllocMusicShim(base, song_id);
      if (shim && base) {
        const uint32_t bits = GuestLoadU32(base, shim + 8u);
        float shim_vol = 1.0f;
        std::memcpy(&shim_vol, &bits, sizeof(shim_vol));
        if (std::isfinite(shim_vol)) {
          pvz::audio::NativeAudioEngine::Instance().SetSongVolume(
              song_id, std::clamp(static_cast<double>(shim_vol), 0.0, 1.0));
        }
      }
    }
    pvz::audio::NativeAudioEngine::Instance().PlayMusic(song_id, offset, no_loop, keep_volume);
    return;
  }
  pvz_orig_82558288(ctx, base);
}

REX_HOOK_RAW(sub_82558598) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"StopMusic\",\"song_id\":" << song_id;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().StopMusic(song_id);
    return;
  }
  pvz_orig_82558598(ctx, base);
}

REX_HOOK_RAW(sub_82558418) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"PauseMusic\",\"song_id\":" << song_id;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().PauseMusic(song_id);
    return;
  }
  pvz_orig_82558418(ctx, base);
}

REX_HOOK_RAW(sub_825584D8) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"ResumeMusic\",\"song_id\":" << song_id;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().ResumeMusic(song_id);
    return;
  }
  pvz_orig_825584D8(ctx, base);
}

REX_HOOK_RAW(sub_82557E78) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"UnloadMusic\",\"song_id\":" << song_id;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().UnloadMusic(song_id);
    return;
  }
  pvz_orig_82557E78(ctx, base);
}

REX_HOOK_RAW(sub_82558668) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  const int32_t offset = ctx.r5.s32;
  const double speed = ctx.f1.f64;
  const bool no_loop = (ctx.r7.u32 & 0xFFu) != 0;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"FadeIn\",\"song_id\":" << song_id
        << ",\"offset\":" << offset
        << ",\"speed\":" << speed
        << ",\"no_loop\":" << (no_loop ? "true" : "false");
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().FadeIn(song_id, offset, speed, no_loop);
    return;
  }
  pvz_orig_82558668(ctx, base);
}

REX_HOOK_RAW(sub_825587E0) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  const bool stop_on_fade = (ctx.r5.u32 & 0xFFu) != 0;
  const double speed = ctx.f1.f64;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"FadeOut\",\"song_id\":" << song_id
        << ",\"stop_on_fade\":" << (stop_on_fade ? "true" : "false")
        << ",\"speed\":" << speed;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().FadeOut(song_id, stop_on_fade, speed);
    return;
  }
  pvz_orig_825587E0(ctx, base);
}

REX_HOOK_RAW(sub_82557F50) {
  SeamScope scope;
  const bool stop_on_fade = (ctx.r4.u32 & 0xFFu) != 0;
  const double speed = ctx.f1.f64;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"FadeOutFirst\",\"stop_on_fade\":"
        << (stop_on_fade ? "true" : "false") << ",\"speed\":" << speed;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().FadeOutFirst(stop_on_fade, speed);
    return;
  }
  pvz_orig_82557F50(ctx, base);
}

REX_HOOK_RAW(sub_82558898) {
  SeamScope scope;
  const int32_t song_id = ctx.r4.s32;
  const double volume = ctx.f1.f64;
  if (pvz::audio::MusicProbeEnabled() && (song_id == 3 || song_id == 4)) {
    static bool audible[5]{};
    if (audible[song_id] != (volume > 0)) {
      audible[song_id] = volume > 0;
      REXLOG_INFO("PvZ wave layer {} active {} step {} frame {}", song_id, audible[song_id],
                  pvz::replay_step.load(), pvz::audio::music_probe_frames.load());
    }
  }
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"SetSongVolume\",\"song_id\":" << song_id << ",\"volume\":" << volume;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    const uint32_t shim = GetOrAllocMusicShim(base, song_id);
    if (shim && base) {
      const float fvol = std::clamp(static_cast<float>(volume), 0.0f, 1.0f);
      uint32_t raw = 0;
      std::memcpy(&raw, &fvol, sizeof(raw));
      GuestStoreU32(base, shim + 8u, raw);
    }
    pvz::audio::NativeAudioEngine::Instance().SetSongVolume(song_id, volume);
    return;
  }
  pvz_orig_82558898(ctx, base);
}

REX_HOOK_RAW(sub_82558978) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    ctx.r3.u64 = pvz::audio::NativeAudioEngine::Instance().IsMusicPlaying(ctx.r4.s32) ? 1u : 0u;
    return;
  }
  pvz_orig_82558978(ctx, base);
}

REX_HOOK_RAW(sub_82557FE8) {
  SeamScope scope;
  const uint32_t self = ctx.r3.u32;
  const double volume = ctx.f1.f64;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"SetMusicMasterVolume\",\"volume\":" << volume;
    EmitTraceLine(oss.str());
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    const float fvol = static_cast<float>(volume);
    uint32_t raw = 0;
    std::memcpy(&raw, &fvol, sizeof(raw));
    GuestStoreU32(base, self + 36u, raw);
    pvz::audio::NativeAudioEngine::Instance().SetMusicMasterVolume(volume);
    return;
  }
  pvz_orig_82557FE8(ctx, base);
}

REX_HOOK_RAW(sub_825580C0) {
  SeamScope scope;
  static uint64_t audit_tick = 0;
  if (REXCVAR_GET(pvz_audio_audit) && (++audit_tick % 1000u) == 0u) {
    pvz::audio::FlushAudioSeamAudit();
  }
  if (pvz::audio::IsNativeAudioEnabled()) {
    pvz::audio::NativeAudioEngine::Instance().UpdateMusic();
    return;
  }
  pvz_orig_825580C0(ctx, base);
}

REX_HOOK_RAW(sub_82558AE8) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    // Only the night burst controller uses order changes to restart the
    // drum module. Other consumers (e.g. animations) need the current row.
    const bool night = ctx.lr == 0x821C826C && GuestLoadU32(base, ctx.r31.u32 + 36) == 2;
    const auto pos = pvz::audio::NativeAudioEngine::Instance().GetMusicOrderPos(ctx.r4.s32, night);
    ctx.r3.u64 = pos;
    return;
  }
  pvz_orig_82558AE8(ctx, base);
}

REX_HOOK_RAW(sub_82558A50) {
  SeamScope scope;
  if (pvz::audio::IsNativeAudioEnabled()) {
    const int32_t song_id = ctx.r4.s32;
    const uint32_t shim = GetOrAllocMusicShim(base, song_id);
    if (shim) {
      GuestStoreU32(base, shim + 0u, kMusicSoundTag | EncodeMusicSongId(song_id));
      GuestStoreU32(base, shim + 4u, kMusicChannelTag | EncodeMusicSongId(song_id));
    }
    ctx.r3.u64 = shim;
    return;
  }
  pvz_orig_82558A50(ctx, base);
}

// ---- Music XM tune layer / burst hooks ----

REX_HOOK_RAW(sub_821C7638) {
  SeamScope scope;
  const int32_t music_file = ctx.r4.s32;
  const int32_t music_tune = ctx.r5.s32;
  const int32_t max_channels = ctx.r6.s32;
  {
    std::ostringstream oss;
    oss << "\"cmd\":\"SetupMusicTune\",\"music_file\":" << music_file
        << ",\"tune\":" << music_tune << ",\"max_channels\":" << max_channels;
    EmitTraceLine(oss.str());
  }
  pvz_orig_821C7638(ctx, base);
}

REX_HOOK_RAW(sub_821C81F0) {
  SeamScope scope;
  if (pvz::audio::MusicProbeEnabled()) {
    // Give both backends the same one-update Music::Burst request. The
    // original game still chooses the order, channel gains and fade times.
    const uint32_t music = ctx.r3.u32;
    static unsigned night_ticks = 0;
    if (GuestLoadU32(base, music + 36) == 2) {
      if (++night_ticks == 450) {
        const uint32_t previous = GuestLoadU32(base, music + 56);
        GuestStoreU32(base, music + 56, 1);
        REXLOG_INFO("PvZ wave request step {}", pvz::replay_step.load());
        pvz_orig_821C81F0(ctx, base);
        GuestStoreU32(base, music + 56, previous);
        return;
      }
    } else {
      night_ticks = 0;
    }
  }
  pvz_orig_821C81F0(ctx, base);
}
