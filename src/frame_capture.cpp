#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/ui/presenter.h>
#include <rex/logging.h>
#include <rex/hook.h>
#include <rex/graphics/graphics_system.h>
#include <rex/system/kernel_state.h>
#include <fstream>
#include <filesystem>
#include <thread>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <vector>
#include <array>
#include <bit>
#include <charconv>
#include <set>
#include <mutex>
#include "portable_hash.h"
#include "native/render_trace.h"
#include "native/diagnostic_policy.h"
#include "render/native_renderer.h"
#include "guest_memory.h"
#include "replay_fixtures.h"
#include "bridge_mnk_driver.h"
#ifdef _WIN32
#include <wincodec.h>
#include <wrl/client.h>
#endif

REXCVAR_DEFINE_STRING(pvz_capture_frame, "", "Diagnostics", "Save guest frame(s) as PPM after startup");
REXCVAR_DEFINE_UINT32(pvz_capture_delay, 8, "Diagnostics", "Seconds before guest frame capture");
REXCVAR_DEFINE_UINT32(pvz_capture_count, 1, "Diagnostics", "Number of guest frames to capture (1-16)");
REXCVAR_DEFINE_UINT32(pvz_capture_interval, 4, "Diagnostics", "Seconds between diagnostic frame captures");
REXCVAR_DEFINE_BOOL(pvz_screenshots, true, "PvZ", "F12 saves the game picture as a PNG in the screenshots folder");
REXCVAR_DEFINE_STRING(pvz_capture_steps, "", "Diagnostics", "T22 comma-separated logical steps to capture at their first Present")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pvz_capture_step_directory, "", "Diagnostics", "T22 new output directory for step PPMs and manifest.jsonl")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_UINT32(pvz_capture_intro_step, 0, "Diagnostics", "T26 1-based intro present index to capture before replay steps start")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pvz_capture_intro_dir, "", "Diagnostics", "T26 new output directory for intro PPM and manifest.jsonl")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace pvz { extern std::atomic<uint64_t> replay_step; }

namespace t22 {
std::atomic<uint64_t> drawn{0}, presented{0};
std::atomic<uint64_t> intro_count{0};
std::atomic<uint32_t> read_pointer_physical{0};
std::mutex mutex;
std::ofstream manifest;
std::ofstream shadow_manifest;
size_t saved = 0;
size_t shadow_saved = 0;
const std::set<uint64_t>& Steps() {
  static const auto steps = [] {
    std::set<uint64_t> result;
    const auto text = REXCVAR_GET(pvz_capture_steps);
    size_t begin = 0;
    while (begin < text.size()) {
      const auto comma = text.find(',', begin);
      const auto end = comma == std::string::npos ? text.size() : comma;
      uint64_t value = 0;
      const auto [last, error] = std::from_chars(text.data() + begin, text.data() + end, value);
      if (error != std::errc{} || last != text.data() + end || !value || !result.insert(value).second)
        throw std::runtime_error("T22 capture steps must be unique positive integers");
      if (comma == text.size() - 1) throw std::runtime_error("T22 empty final capture step");
      begin = end + 1;
    }
    return result;
  }();
  return steps;
}
std::filesystem::path Directory() {
  const std::filesystem::path path(REXCVAR_GET(pvz_capture_step_directory));
  if (path.empty()) throw std::runtime_error("T22 requires pvz_capture_step_directory");
  return path;
}
std::filesystem::path ShadowDirectoryFor(const std::filesystem::path& base_dir) {
  const auto explicit_dir = pvz::render::ShadowCaptureDirectory();
  if (!explicit_dir.empty()) return std::filesystem::path(explicit_dir);
  return std::filesystem::path(base_dir.string() + "-shadow");
}
void OpenManifestHeader(std::ofstream& out, const std::set<uint64_t>& steps,
                        uint32_t width = 1280, uint32_t height = 720) {
  out << "{\"record\":\"header\",\"schema\":1,\"width\":" << width << ",\"height\":" << height << ","
      "\"selection\":\"first-present-after-logical-step\","
      "\"rng_policy\":\"crt-initial-seed-and-particle-encounter-id\","
      "\"title_pulse\":\"logical-step-sine-inputs\",\"steps\":[";
  bool comma = false;
  for (auto step : steps) { out << (comma ? "," : "") << step; comma = true; }
  out << "]}\n"; out.flush();
}
void OpenManifestFile(const std::filesystem::path& path, std::ofstream& out, const std::set<uint64_t>& steps,
                      const char* label, uint32_t width = 1280, uint32_t height = 720) {
  if (std::filesystem::exists(path) && !std::filesystem::is_empty(path))
    throw std::runtime_error(std::string(label) + " capture directory must be new or empty");
  std::filesystem::create_directories(path);
  out.open(path / "manifest.jsonl", std::ios::binary);
  if (!out) throw std::runtime_error(std::string(label) + " cannot create capture manifest");
  OpenManifestHeader(out, steps, width, height);
}
void Open() {
  if (manifest.is_open()) return;
  const auto path = Directory();
  uint32_t cap_w = 1280, cap_h = 720;
  if (pvz::render::IsPresentEnabled()) {
    const auto vp = pvz::render::GetTargetViewport();
    if (vp.output_w && vp.output_h) { cap_w = vp.output_w; cap_h = vp.output_h; }
  }
  OpenManifestFile(path, manifest, Steps(), "T22", cap_w, cap_h);
  if (pvz::render::IsShadowEnabled()) {
    OpenManifestFile(ShadowDirectoryFor(path), shadow_manifest, Steps(), "T23 shadow");
  }
}
rex::graphics::GraphicsSystem* Graphics() {
  auto* runtime = rex::Runtime::instance();
  // static_cast avoids RTTI typeinfo dependency on librexruntime.so (Linux -fno-rtti).
  auto* graphics = runtime ? static_cast<rex::graphics::GraphicsSystem*>(runtime->graphics_system()) : nullptr;
  if (!graphics) throw std::runtime_error("T22 requires the Xenos graphics system");
  return graphics;
}
uint32_t Submitted(rex::graphics::GraphicsSystem* graphics) {
  return graphics->register_file()->values[0x1c5]; // CP_RB_WPTR
}
void WriteRgbFrameRecord(const std::filesystem::path& dir, std::ofstream& out_manifest,
                         uint64_t step, uint32_t width, uint32_t height,
                         const std::vector<uint8_t>& rgb,
                         uint32_t rec_before, uint32_t rec_read, uint32_t rec_submitted,
                         size_t& saved_counter, size_t total_steps, const char* tag) {
  const auto filename = fmt::format("step-{:08}.ppm", step);
  std::ofstream out(dir / filename, std::ios::binary);
  out << fmt::format("P6\n{} {}\n255\n", width, height);
  out.write(reinterpret_cast<const char*>(rgb.data()), rgb.size());
  out.close();
  if (!out) throw std::runtime_error(std::string(tag) + " cannot write frame");
  pvz::PortableHasher hash(pvz::HashAlgorithm::kSha256);
  hash.Update(rgb.data(), rgb.size());
  out_manifest << fmt::format(
      "{{\"record\":\"frame\",\"step\":{},\"file\":\"{}\",\"rgb_sha256\":\"{}\",\"queue_before\":{},\"queue_read\":{},\"queue_write\":{}}}\n",
      step, filename, hash.Hex(), rec_before, rec_read, rec_submitted);
  if (++saved_counter == total_steps) {
    out_manifest << "{\"record\":\"complete\",\"frames\":" << saved_counter << "}\n";
    REXLOG_INFO("PvZ {} capture completed frames {} final_step {}", tag, saved_counter, step);
  }
  out_manifest.flush();
  if (!out_manifest) throw std::runtime_error(std::string(tag) + " cannot write manifest");
}
void CaptureTo(const std::filesystem::path& dir, std::ofstream& out_manifest,
               std::ofstream& out_shadow_manifest, uint64_t step,
               rex::graphics::GraphicsSystem* graphics, uint32_t before,
               size_t& saved_counter, size_t& shadow_saved_counter, size_t total_steps) {
  rex::ui::RawImage frame;
  uint32_t rec_before = before;
  uint32_t rec_read = 0;
  uint32_t rec_submitted = 0;
  if (pvz::render::IsPresentEnabled()) {
    // Stage B: capture the shown native frame directly from the attached native Presenter.
    auto* native_presenter = pvz::render::GetNativePresenter();
    if (!native_presenter || !native_presenter->CaptureGuestOutput(frame))
      throw std::runtime_error("T23 native presenter frame readback failed");
    rec_before = 0;
    rec_read = 1;
    rec_submitted = 1;
  } else {
    auto* presenter = graphics->presenter();
    const auto physical = read_pointer_physical.load();
    if (!presenter || !physical || (physical & 3)) throw std::runtime_error("T22 GPU writeback is unavailable");
    // Use the Xbox driver's aligned big-endian ring read-pointer writeback.
    // SDK CP writes this only AFTER ExecutePrimaryBuffer (including XE_SWAP).
    // CP_RB_WPTR is published by the guest thread before Present returns.
    // This thread cannot submit a later frame while waiting/copying. The
    // presenter's copy submits after IssueSwap and waits its host GPU fence.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    rec_submitted = Submitted(graphics);
    if (rec_submitted == before) throw std::runtime_error("T22 selected Present did not submit GPU commands");
    const auto* consumed = reinterpret_cast<const volatile uint32_t*>(rex::system::kernel_memory()->TranslatePhysical(physical));
    while ((rec_read = std::byteswap(*consumed)) != rec_submitted) {
      if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("T22 timed out draining GPU commands");
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!presenter->CaptureGuestOutput(frame)) throw std::runtime_error("T22 frame readback failed");
  }
  if ((!pvz::render::IsPresentEnabled() && (frame.width != 1280 || frame.height != 720)) ||
      !frame.width || !frame.height || frame.stride < frame.width * 4 ||
      frame.data.size() < size_t(frame.stride) * frame.height)
    throw std::runtime_error("T22 requires a complete 1280x720 image (render scale 1)");
  std::vector<uint8_t> rgb(size_t(frame.width) * frame.height * 3);
  for (uint32_t y = 0; y < frame.height; ++y)
    for (uint32_t x = 0; x < frame.width; ++x)
      std::copy_n(frame.data.data() + y * frame.stride + x * 4, 3, rgb.data() + (size_t(y) * frame.width + x) * 3);
  WriteRgbFrameRecord(dir, out_manifest, step, frame.width, frame.height, rgb, rec_before, rec_read, rec_submitted, saved_counter, total_steps, "T22");

  if (pvz::render::IsShadowEnabled()) {
    uint32_t sw = 0, sh = 0;
    std::vector<uint8_t> srgb;
    if (!pvz::render::ReadbackShadowRgb(sw, sh, srgb) || sw != 1280 || sh != 720 ||
        srgb.size() != size_t(sw) * sh * 3) {
      throw std::runtime_error("T23 shadow frame readback failed");
    }
    WriteRgbFrameRecord(ShadowDirectoryFor(dir), out_shadow_manifest, step, sw, sh, srgb, 0, 1, 1,
                        shadow_saved_counter, total_steps, "T23 shadow");
  }
}
void Capture(uint64_t step, rex::graphics::GraphicsSystem* graphics, uint32_t before) {
  CaptureTo(Directory(), manifest, shadow_manifest, step, graphics, before, saved, shadow_saved, Steps().size());
}
void CaptureIntro(uint64_t step, rex::graphics::GraphicsSystem* graphics, uint32_t before) {
  const std::filesystem::path dir(REXCVAR_GET(pvz_capture_intro_dir));
  const std::set<uint64_t> steps{step};
  std::ofstream imanifest;
  std::ofstream ishadow_manifest;
  OpenManifestFile(dir, imanifest, steps, "T26 intro");
  if (pvz::render::IsShadowEnabled()) {
    OpenManifestFile(ShadowDirectoryFor(dir), ishadow_manifest, steps, "T26 intro shadow");
  }
  size_t isaved = 0;
  size_t ishadow_saved = 0;
  CaptureTo(dir, imanifest, ishadow_manifest, step, graphics, before, isaved, ishadow_saved, 1);
}
}
namespace pvz::native {
bool StepCaptureEnabled() { static const bool enabled = !REXCVAR_GET(pvz_capture_steps).empty(); return enabled; }
bool IntroCaptureEnabled() {
  static const bool enabled = REXCVAR_GET(pvz_capture_intro_step) > 0 && !REXCVAR_GET(pvz_capture_intro_dir).empty();
  return enabled;
}
void ValidateStepCapture() {
  t22::Steps();
  const auto dir = t22::Directory();
  if (std::filesystem::exists(dir) &&
      (!std::filesystem::is_directory(dir) || !std::filesystem::is_empty(dir)))
    FailRenderDiagnostic("T22 capture directory must be new or empty");
}
bool HoldStepCaptureUpdate() { return StepCaptureEnabled() && pvz::replay_step.load() > t22::presented.load(); }
void BeginStepCaptureDraw(uint64_t step) {
  if (!StepCaptureEnabled()) return;
  try {
    std::lock_guard lock(t22::mutex);
    t22::Open();
    t22::drawn.store(step);
  } catch (const std::exception& e) {
    FailRenderDiagnostic(e.what());
  }
}
}
REX_EXTERN(__imp__sub_822B5E78);
REX_HOOK_RAW(sub_822B5E78) {
  const auto device = ctx.r3.u32;
  __imp__sub_822B5E78(ctx, base);
  if (!pvz::native::StepCaptureEnabled() && !pvz::native::IntroCaptureEnabled()) return;
  // Xbox 822B6098..60B4 constructs VdEnableRingBufferRPtrWriteBack's
  // physical argument from the allocation at device+2A90, plus 60 bytes.
  const uint32_t pointer = pvz::guest::Read(base, device + 0x2a90) + 60;
  const uint32_t correction = ((std::rotl(pointer, 12) & 0xfff) + 512) & 0x1000;
  t22::read_pointer_physical.store((pointer & 0x1fffffff) + correction);
}
REX_EXTERN(t22_original_present);
REX_HOOK_RAW(sub_822B2138) try {
  const bool step_cap = pvz::native::StepCaptureEnabled();
  const bool intro_cap = pvz::native::IntroCaptureEnabled();
  if (!step_cap && !intro_cap) { t22_original_present(ctx, base); return; }
  std::lock_guard lock(t22::mutex);
  const auto step = t22::drawn.load();
  const bool capture_intro = intro_cap && step == 0 && (++t22::intro_count == REXCVAR_GET(pvz_capture_intro_step));
  const bool first = step_cap && step > t22::presented.load();
  auto* graphics = (capture_intro || (first && t22::Steps().contains(step))) ? t22::Graphics() : nullptr;
  const auto before = graphics ? t22::Submitted(graphics) : 0;
  t22_original_present(ctx, base);
  if (capture_intro && graphics) t22::CaptureIntro(REXCVAR_GET(pvz_capture_intro_step), graphics, before);
  else if (graphics) t22::Capture(step, graphics, before);
  if (first) t22::presented.store(step);
} catch (const std::exception& e) {
  pvz::native::FailRenderDiagnostic(e.what());
}

namespace {
// Frames requested by the input replay's capture action, taken ~50 ms apart.
std::atomic<uint32_t> replay_frames{0};

// Lossless PNG through the Windows Imaging Component: the game picture only,
// at its render resolution (see resolution_scale), without the system cursor.
bool SavePng(const rex::ui::RawImage& frame, const std::filesystem::path& target) {
#ifdef _WIN32
  using Microsoft::WRL::ComPtr;
  const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  bool saved = false;
  {
    // The PNG encoder takes BGR; the captured frame is RGBA.
    std::vector<uint8_t> rgb(size_t(frame.width) * frame.height * 3);
    for (uint32_t y = 0; y < frame.height; ++y)
      for (uint32_t x = 0; x < frame.width; ++x) {
        const auto* in = frame.data.data() + y * frame.stride + x * 4;
        auto* out = rgb.data() + (size_t(y) * frame.width + x) * 3;
        out[0] = in[2]; out[1] = in[1]; out[2] = in[0];
      }
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> image;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    saved = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(target.wstring().c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&image, nullptr)) &&
        SUCCEEDED(image->Initialize(nullptr)) &&
        SUCCEEDED(image->SetSize(frame.width, frame.height)) &&
        SUCCEEDED(image->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR &&
        SUCCEEDED(image->WritePixels(frame.height, frame.width * 3, UINT(rgb.size()), rgb.data())) &&
        SUCCEEDED(image->Commit()) && SUCCEEDED(encoder->Commit());
  }
  if (SUCCEEDED(init)) CoUninitialize();
  return saved;
#else
  if (!frame.width || !frame.height || frame.stride < frame.width * 4) return false;
  const size_t min_bytes = size_t(frame.height - 1) * frame.stride + size_t(frame.width) * 4;
  if (frame.data.size() < min_bytes) return false;

  const auto be32 = [](std::vector<uint8_t>& dst, uint32_t v) {
    dst.push_back(uint8_t(v >> 24));
    dst.push_back(uint8_t(v >> 16));
    dst.push_back(uint8_t(v >> 8));
    dst.push_back(uint8_t(v));
  };
  const auto crc32 = [](const uint8_t* data, size_t len) -> uint32_t {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
      c ^= data[i];
      for (int bit = 0; bit < 8; ++bit) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c ^ 0xFFFFFFFFu;
  };
  const auto write_chunk = [&](std::vector<uint8_t>& dst, const char type[4],
                               const uint8_t* payload, size_t len) {
    be32(dst, uint32_t(len));
    const size_t start = dst.size();
    dst.insert(dst.end(), type, type + 4);
    if (len) dst.insert(dst.end(), payload, payload + len);
    be32(dst, crc32(dst.data() + start, 4 + len));
  };

  const size_t row_bytes = 1 + size_t(frame.width) * 3;
  std::vector<uint8_t> raw;
  raw.reserve(size_t(frame.height) * row_bytes);
  for (uint32_t y = 0; y < frame.height; ++y) {
    raw.push_back(0);  // PNG filter type 0 (None)
    const uint8_t* row = frame.data.data() + size_t(y) * frame.stride;
    for (uint32_t x = 0; x < frame.width; ++x) {
      const uint8_t* px = row + size_t(x) * 4;
      raw.push_back(px[0]);
      raw.push_back(px[1]);
      raw.push_back(px[2]);
    }
  }

  // RFC 1950 zlib stream with RFC 1951 uncompressed (stored) DEFLATE blocks.
  constexpr size_t kBlockMax = 65535;
  std::vector<uint8_t> zstream;
  zstream.reserve(2 + raw.size() + (raw.size() / kBlockMax + 1) * 5 + 4);
  zstream.push_back(0x78);
  zstream.push_back(0x01);
  for (size_t pos = 0; pos < raw.size();) {
    const size_t n = std::min(kBlockMax, raw.size() - pos);
    const bool final_block = (pos + n == raw.size());
    const uint16_t len16 = uint16_t(n);
    const uint16_t nlen16 = uint16_t(~len16);
    zstream.push_back(final_block ? 0x01 : 0x00);
    zstream.push_back(uint8_t(len16 & 0xFF));
    zstream.push_back(uint8_t(len16 >> 8));
    zstream.push_back(uint8_t(nlen16 & 0xFF));
    zstream.push_back(uint8_t(nlen16 >> 8));
    zstream.insert(zstream.end(), raw.begin() + ptrdiff_t(pos), raw.begin() + ptrdiff_t(pos + n));
    pos += n;
  }
  uint32_t s1 = 1, s2 = 0;
  for (uint8_t b : raw) {
    s1 += b;
    if (s1 >= 65521u) s1 -= 65521u;
    s2 += s1;
    if (s2 >= 65521u) s2 -= 65521u;
  }
  be32(zstream, (s2 << 16) | s1);

  std::vector<uint8_t> png;
  png.reserve(8 + 25 + zstream.size() + 24);
  static constexpr uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  png.insert(png.end(), std::begin(kSig), std::end(kSig));
  std::vector<uint8_t> ihdr;
  ihdr.reserve(13);
  be32(ihdr, frame.width);
  be32(ihdr, frame.height);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB, deflate, adaptive, non-interlaced
  write_chunk(png, "IHDR", ihdr.data(), ihdr.size());
  write_chunk(png, "IDAT", zstream.data(), zstream.size());
  write_chunk(png, "IEND", nullptr, 0);

  std::ofstream out(target, std::ios::binary);
  out.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  return bool(out);
#endif
}

std::filesystem::path ScreenshotPath() {
  const auto now = std::chrono::system_clock::now();
  const auto time = std::chrono::system_clock::to_time_t(now);
  const int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &time);
#else
  localtime_r(&time, &local);
#endif
  char name[64];
  std::snprintf(name, sizeof(name), "pvz-%04d%02d%02d-%02d%02d%02d-%03d.png", local.tm_year + 1900,
      local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec, ms);
  std::error_code error;
  std::filesystem::create_directories("screenshots", error);
  return std::filesystem::absolute(std::filesystem::path("screenshots") / name, error);
}
}
void pvz::RequestReplayCapture(uint32_t frames) { replay_frames.fetch_add(std::min(frames, 32u)); }

std::jthread StartFrameCapture(rex::Runtime* runtime) {
  const auto path = REXCVAR_GET(pvz_capture_frame);
  const bool screenshots = REXCVAR_GET(pvz_screenshots);
  const auto delay = std::min(REXCVAR_GET(pvz_capture_delay), uint32_t(180));
  const auto count = std::clamp(REXCVAR_GET(pvz_capture_count), uint32_t(1), uint32_t(16));
  const auto interval = std::clamp(REXCVAR_GET(pvz_capture_interval), uint32_t(1), uint32_t(180));
  if (path.empty() && !screenshots) return {};
  return std::jthread([runtime, path, screenshots, delay, count, interval](std::stop_token stop) {
    auto grab = [&](rex::ui::RawImage& frame) {
      auto* presenter = pvz::render::GetNativePresenter();
      if (!presenter) {
        auto* graphics = runtime->graphics_system();
        presenter = graphics ? graphics->presenter() : nullptr;
      }
      if (!presenter || !presenter->CaptureGuestOutput(frame) || !frame.width || !frame.height) {
        REXLOG_WARN("Guest frame capture unavailable");
        return false;
      }
      return true;
    };
    auto save = [&](const std::string& suffix) {
      rex::ui::RawImage frame;
      if (!grab(frame)) return;
      auto target = std::filesystem::path(path);
      if (!suffix.empty()) target.replace_filename(target.stem().string() + suffix + target.extension().string());
      std::ofstream out(target, std::ios::binary);
      out << "P6\n" << frame.width << ' ' << frame.height << "\n255\n";
      for (uint32_t y = 0; y < frame.height; ++y)
        for (uint32_t x = 0; x < frame.width; ++x)
          out.write(reinterpret_cast<const char*>(frame.data.data() + y * frame.stride + x * 4), 3);
      if (out) REXLOG_INFO("Captured guest frame {}x{} to {}", frame.width, frame.height, target.string());
    };
    auto screenshot = [&] {
      rex::ui::RawImage frame;
      if (!grab(frame)) return;
      const auto target = ScreenshotPath();
      if (SavePng(frame, target)) REXLOG_INFO("PvZ screenshot {}x{} saved to {}", frame.width, frame.height, target.string());
      else REXLOG_WARN("PvZ screenshot could not be saved to {}", target.string());
    };
    using Clock = std::chrono::steady_clock;
    auto next = Clock::now() + std::chrono::seconds(delay);
    uint32_t timed = 0, replayed = 0;
    while (!stop.stop_requested()) {
      if (screenshots && pvz::ScreenshotRequested().exchange(false)) screenshot();
      if (!path.empty() && timed < count && Clock::now() >= next) {
        save(count > 1 ? "-" + std::to_string(++timed) : (++timed, std::string()));
        next = Clock::now() + std::chrono::seconds(interval);
      }
      if (!path.empty() && replay_frames.load() && replay_frames.fetch_sub(1)) {
        save("-r" + std::to_string(++replayed));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        continue;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
}
