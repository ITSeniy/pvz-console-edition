#include "native_layers.h"

#include "audio/audio_seam.h"
#include "audio/native_audio.h"
#include "game_settings.h"
#include "input/xinput_seam.h"
#include "io/io_seam.h"
#include "native_log.h"
#include "render/native_renderer.h"
#include "render_scale.h"

#include <rex/cvar.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

REXCVAR_DEFINE_BOOL(pvz_native_log, false, "PvZ",
                    "Log details of the native render, audio, file and input layers (startup state and failures are always logged)");

namespace pvz::layers {
namespace {

constexpr auto kSummaryInterval = std::chrono::seconds(10);

std::array<std::optional<bool>, kLayers.size()> chosen;
std::jthread reporter;
std::chrono::steady_clock::time_point started;
std::mutex wake_mutex;
std::condition_variable_any wake;

const LayerInfo& Info(Layer layer) { return kLayers[size_t(layer)]; }

// What the layer is doing: turning it on does not mean its backend started.
std::string State(Layer layer) {
  if (!Running(layer)) return "off, using the original implementation";
  switch (layer) {
    case Layer::Render: {
      if (!render::GetNativePresenter()) return "FAILED to start, using the original renderer";
      uint32_t width = 0, height = 0;
      GetTargetRenderSize(width, height);
#ifdef _WIN32
      return fmt::format("on, Direct3D 12, {}x{}", width, height);
#else
      return fmt::format("on, Vulkan, {}x{}", width, height);
#endif
    }
    case Layer::Audio:
      return pvz::audio::NativeAudioEngine::Instance().IsInitialized()
                 ? "on, SDL3 output open"
                 : "FAILED to open an output device, the game will be silent";
    case Layer::Io: return "on, host files";
    case Layer::Input: return "on, SDL3 controllers";
  }
  return {};
}

void LogTotals(double seconds, uint64_t frames) {
  if (Running(Layer::Render)) {
    REXLOG_INFO("PvZ layer render: frames={} ({:.1f}/s) draws={} resolves={} surfaces={} xenos_bypassed={}",
                render.frames.load(), seconds > 0 ? double(frames) / seconds : 0.0,
                render.draws.load(), render.resolves.load(), render.surfaces.load(),
                pvz::render::IsBypassXenos());
  }
  if (Running(Layer::Audio)) {
    // The peak is only measured for the detailed log.
    const auto peak = Detailed() ? fmt::format("{:.4f}", audio.peak.exchange(0.0f)) : std::string("-");
    REXLOG_INFO("PvZ layer audio: open={} mixed_frames={} peak={} sounds={} songs={} failures={}",
                pvz::audio::NativeAudioEngine::Instance().IsInitialized(), audio.mixed_frames.load(),
                peak, audio.sounds.load(), audio.songs.load(), audio.failures.load());
  }
  // Network play uses native storage and pad reads even with those layers off.
  const auto files = io::SnapshotIoSeamStats();
  if (Running(Layer::Io) || files.xdk_bypasses) {
    const auto& s = files;
    REXLOG_INFO("PvZ layer io: paks={} pak_reads={}/{} missing opens={}/{} missing loose={} saves={} loads={} "
                "deletes={} profile={} read {} written",
                s.pak_mounts, s.pak_read_file_hits, s.pak_read_file_misses, s.pak_fopen_hits,
                s.pak_fopen_misses, s.loose_reads, s.save_writes, s.save_loads, s.save_deletes,
                s.profile_reads, s.profile_writes);
  }
  const auto s = input::seam::GetAuditStats();
  REXLOG_INFO("PvZ layer input: reads={} native {} original, rumble={} native {} original",
              s.native_get_state, s.xdk_get_state, s.native_set_state, s.xdk_set_state);
}

}  // namespace

bool Running(Layer layer) {
  if (layer == Layer::Render) return pvz::render::IsPresentEnabled();
  if (layer == Layer::Audio) return pvz::audio::IsNativeAudioEnabled();
  return rex::cvar::Query<bool>(Info(layer).setting);
}

bool Chosen(Layer layer) { return chosen[size_t(layer)].value_or(Running(layer)); }

bool Toggle(Layer layer) {
  const bool value = !Chosen(layer);
  const auto& info = Info(layer);
  const bool saved = SaveSetting(info.setting, value ? "true" : "false");
  if (saved) chosen[size_t(layer)] = value;
  REXLOG_INFO("PvZ in-game setting {} = {} (saved {}), now {}, applies on the next launch",
              info.setting, value, saved, Running(layer));
  return saved;
}

void SetDetailed(bool on) { detailed.store(on, std::memory_order_relaxed); }

void StartLog() {
  SetDetailed(REXCVAR_GET(pvz_native_log));
  for (size_t i = 0; i < kLayers.size(); ++i) {
    const auto state = State(Layer(i));
    if (state.starts_with("FAILED")) REXLOG_ERROR("PvZ layer {}: {}", kLayers[i].name, state);
    else REXLOG_INFO("PvZ layer {}: {}", kLayers[i].name, state);
  }
  REXLOG_INFO("PvZ layer log: detailed={}", Detailed());
  started = std::chrono::steady_clock::now();
  reporter = std::jthread([](std::stop_token stop) {
    uint64_t last_frames = render.frames.load();
    auto last_time = std::chrono::steady_clock::now();
    std::unique_lock lock(wake_mutex);
    while (!stop.stop_requested()) {
      wake.wait_for(lock, stop, kSummaryInterval, [] { return false; });
      if (stop.stop_requested()) break;
      const auto now = std::chrono::steady_clock::now();
      const uint64_t frames = render.frames.load();
      if (Detailed())
        LogTotals(std::chrono::duration<double>(now - last_time).count(), frames - last_frames);
      last_frames = frames;
      last_time = now;
    }
  });
}

void StopLog() {
  if (!reporter.joinable()) return;
  reporter.request_stop();
  reporter.join();
  REXLOG_INFO("PvZ layer log: totals at exit");
  // The rate is the average of the whole run.
  LogTotals(std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count(),
            render.frames.load());
}

}  // namespace pvz::layers
