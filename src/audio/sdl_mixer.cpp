#include "audio/mixer_core.h"
#include "audio/music_probe.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

#include <SDL3/SDL.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>

#include "audio/native_audio.h"
#include "audio/ogg_decoder.h"
#include "audio/xm_decoder.h"
#include "audio/xma_decoder.h"
#include "native_log.h"

REXCVAR_DECLARE(bool, pvz_audio_trace);

namespace pvz::audio {

namespace {

float Clamp01(double v) {
  return static_cast<float>(std::clamp(v, 0.0, 1.0));
}

void ComputePanGains(float pan, float& out_left, float& out_right) {
  // Match FMOD/XAudio2 linear-to-constant-power balance in [-1, 1]
  const float p = std::clamp(pan, -1.0f, 1.0f);
  out_left = (p <= 0.0f) ? 1.0f : (1.0f - p);
  out_right = (p >= 0.0f) ? 1.0f : (1.0f + p);
}

struct SdlBackendState {
  MixerCore mixer;
  std::mutex sdl_mu;
  std::atomic_bool initialized{false};
  bool sdl_audio_opened = false;
  SDL_AudioStream* stream = nullptr;

  // Per-second RMS telemetry for --pvz_audio_trace
  uint64_t trace_frames = 0;
  double trace_sum_sq = 0.0;
  float trace_peak = 0.0f;
  std::vector<float> callback_buf;
};

SdlBackendState& GetBackend() {
  static SdlBackendState state;
  return state;
}

void SDLCALL AudioStreamCallback(void* userdata, SDL_AudioStream* stream,
                                 int additional_amount, int /*total_amount*/) {
  if (additional_amount <= 0 || !userdata || !stream) return;
  auto* backend = static_cast<SdlBackendState*>(userdata);
  const size_t frame_bytes = sizeof(float) * 2u;
  const size_t frames = static_cast<size_t>(additional_amount) / frame_bytes;
  if (frames == 0) return;

  backend->callback_buf.resize(frames * 2u);
  backend->mixer.MixFrames(backend->callback_buf.data(), frames);
  auto& counters = pvz::layers::audio;
  counters.mixed_frames.fetch_add(frames, std::memory_order_relaxed);
  if (pvz::layers::Detailed()) {
    float peak = counters.peak.load(std::memory_order_relaxed);
    for (float s : backend->callback_buf) peak = std::max(peak, std::abs(s));
    counters.peak.store(peak, std::memory_order_relaxed);
  }

  if (REXCVAR_GET(pvz_audio_trace)) {
    if (MusicProbeEnabled()) {
      static MusicProbe probe;
      for (size_t i = 0; i < frames; ++i) {
        probe.Add(backend->callback_buf[2 * i] + backend->callback_buf[2 * i + 1]);
      }
    }
    for (float s : backend->callback_buf) {
      backend->trace_sum_sq += static_cast<double>(s) * static_cast<double>(s);
      backend->trace_peak = std::max(backend->trace_peak, std::abs(s));
    }
    backend->trace_frames += frames;
    if (backend->trace_frames >= MixerCore::kOutputSampleRate) {
      const double denom = static_cast<double>(backend->trace_frames) * 2.0;
      const double rms = std::sqrt(backend->trace_sum_sq / std::max(1.0, denom));
      REXLOG_INFO("PvZ audio output RMS {}", rms);
      REXLOG_INFO(
          "PvZ NativeAudio: frames={} rms={:.6f} peak={:.6f} voices={}",
          backend->trace_frames, rms, backend->trace_peak,
          backend->mixer.ActiveVoiceCount());
      backend->trace_frames = 0;
      backend->trace_sum_sq = 0.0;
      backend->trace_peak = 0.0f;
    }
  }

  SDL_PutAudioStreamData(stream, backend->callback_buf.data(),
                         static_cast<int>(frames * frame_bytes));
}

}  // namespace

// ---- MixerCore ----

MixerCore::MixerCore(uint32_t sample_rate)
    : sample_rate_(std::max<uint32_t>(8000u, sample_rate)) {}

void MixerCore::Reset() {
  std::lock_guard<std::mutex> lock(mu_);
  sound_assets_.clear();
  voices_.clear();
  music_tracks_.clear();
  next_voice_handle_ = 1;
  next_play_seq_ = 1;
  sfx_master_volume_ = 1.0f;
  music_master_volume_ = 1.0f;
  music_max_volume_ = 1.0f;
}

void MixerCore::SetSoundAsset(uint32_t sound_id, DecodedPcm pcm) {
  auto shared = std::make_shared<DecodedPcm>(std::move(pcm));
  std::lock_guard<std::mutex> lock(mu_);
  sound_assets_[sound_id] = std::move(shared);
}

void MixerCore::ReleaseSoundAsset(uint32_t sound_id) {
  std::lock_guard<std::mutex> lock(mu_);
  sound_assets_.erase(sound_id);
  for (auto& [handle, voice] : voices_) {
    if (voice.sound_id == sound_id) {
      voice.playing = false;
      voice.asset.reset();
    }
  }
}

void MixerCore::SetSfxMasterVolume(double volume) {
  std::lock_guard<std::mutex> lock(mu_);
  sfx_master_volume_ = Clamp01(volume);
}

void MixerCore::EnforceVoiceLimitLocked() {
  size_t playing_count = 0;
  uint32_t oldest_handle = 0;
  uint64_t oldest_seq = UINT64_MAX;
  for (const auto& [h, v] : voices_) {
    if (!v.playing) continue;
    ++playing_count;
    if (v.play_seq < oldest_seq) {
      oldest_seq = v.play_seq;
      oldest_handle = h;
    }
  }
  while (playing_count >= kMaxPlayingVoices && oldest_handle != 0) {
    voices_[oldest_handle].playing = false;
    --playing_count;
    oldest_handle = 0;
    oldest_seq = UINT64_MAX;
    for (const auto& [h, v] : voices_) {
      if (v.playing && v.play_seq < oldest_seq) {
        oldest_seq = v.play_seq;
        oldest_handle = h;
      }
    }
  }
}

uint32_t MixerCore::CreateSoundInstance(uint32_t sound_id) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = sound_assets_.find(sound_id);
  if (it == sound_assets_.end() || !it->second || it->second->stereo_samples.empty()) {
    return 0;
  }
  const uint32_t handle = next_voice_handle_++;
  Voice v;
  v.handle = handle;
  v.sound_id = sound_id;
  v.asset = it->second;
  voices_.emplace(handle, std::move(v));
  return handle;
}

void MixerCore::ReleaseSoundInstance(uint32_t inst_handle) {
  if (!inst_handle) return;
  std::lock_guard<std::mutex> lock(mu_);
  voices_.erase(inst_handle);
}

void MixerCore::InstancePlay(uint32_t inst_handle, bool looping, bool auto_release) {
  if (!inst_handle) return;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it == voices_.end() || !it->second.asset) return;
  EnforceVoiceLimitLocked();
  it->second.looping = looping;
  it->second.auto_release = auto_release;
  it->second.released = false;
  it->second.playing = true;
  it->second.play_seq = next_play_seq_++;
}

void MixerCore::InstanceStop(uint32_t inst_handle) {
  if (!inst_handle) return;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it == voices_.end()) return;
  it->second.playing = false;
  it->second.cursor = 0.0;
}

bool MixerCore::InstanceIsPlaying(uint32_t inst_handle) const {
  if (!inst_handle) return false;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  return it != voices_.end() && it->second.playing;
}

void MixerCore::InstanceSetVolume(uint32_t inst_handle, double volume) {
  if (!inst_handle) return;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it != voices_.end()) it->second.volume = Clamp01(volume);
}

void MixerCore::InstanceSetPan(uint32_t inst_handle, int pan) {
  if (!inst_handle) return;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it != voices_.end()) it->second.pan = std::clamp(static_cast<float>(pan), -1.0f, 1.0f);
}

void MixerCore::InstanceAdjustPitch(uint32_t inst_handle, double steps) {
  if (!inst_handle) return;
  const double freq = std::clamp(std::pow(1.0594630943592953, steps) * 44100.0,
                                 -100000.0, 100000.0);
  const double ratio = std::max(0.05, freq / 44100.0);
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it != voices_.end()) it->second.pitch_ratio = ratio;
}

double MixerCore::InstanceGetVolume(uint32_t inst_handle) const {
  if (!inst_handle) return -1.0;
  std::lock_guard<std::mutex> lock(mu_);
  auto it = voices_.find(inst_handle);
  if (it == voices_.end()) return -1.0;
  return static_cast<double>(it->second.volume);
}

void MixerCore::ReleaseFreeChannels() {
  std::lock_guard<std::mutex> lock(mu_);
  for (auto it = voices_.begin(); it != voices_.end();) {
    if (it->second.released || (!it->second.playing && it->second.auto_release)) {
      it = voices_.erase(it);
    } else {
      ++it;
    }
  }
}

size_t MixerCore::ActiveVoiceCount() const {
  std::lock_guard<std::mutex> lock(mu_);
  size_t n = 0;
  for (const auto& [h, v] : voices_) {
    if (v.playing) ++n;
  }
  return n;
}

bool MixerCore::LoadMusicBytes(int32_t song_id, const uint8_t* data, size_t size) {
  if (!data || size < 16) return false;

  MusicTrack track;
  track.song_id = song_id;
  if (size >= 17 && std::memcmp(data, "Extended Module: ", 17) == 0) {
    track.is_xm = true;
    track.xm = std::make_unique<XmPlayer>();
    track.xm->SetSampleRate(sample_rate_);
    if (!track.xm->LoadFromMemory(data, size)) return false;
  } else if (size >= 4 && std::memcmp(data, "OggS", 4) == 0) {
    DecodedPcm pcm;
    if (!DecodeOggVorbis(data, size, pcm)) return false;
    track.is_xm = false;
    track.pcm = std::make_shared<DecodedPcm>(std::move(pcm));
  } else if (size >= 12 && std::memcmp(data, "RIFF", 4) == 0) {
    DecodedPcm pcm;
    auto* rt = rex::Runtime::instance();
    auto* mem = (rt && rt->kernel_state()) ? rt->kernel_state()->memory() : nullptr;
    if (!DecodeWavOrXma(mem, data, size, pcm)) return false;
    track.is_xm = false;
    track.pcm = std::make_shared<DecodedPcm>(std::move(pcm));
  } else {
    return false;
  }

  std::lock_guard<std::mutex> lock(mu_);
  music_tracks_[song_id] = std::move(track);
  return true;
}

void MixerCore::SetMusicAssetPcm(int32_t song_id, DecodedPcm pcm) {
  MusicTrack track;
  track.song_id = song_id;
  track.is_xm = false;
  track.pcm = std::make_shared<DecodedPcm>(std::move(pcm));
  std::lock_guard<std::mutex> lock(mu_);
  music_tracks_[song_id] = std::move(track);
}

void MixerCore::UnloadMusic(int32_t song_id) {
  std::lock_guard<std::mutex> lock(mu_);
  music_tracks_.erase(song_id);
}

void MixerCore::PlayMusic(int32_t song_id, int32_t offset, bool no_loop, bool keep_volume) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end()) return;
  MusicTrack& tr = it->second;
  tr.volume_add = 0.0f;
  tr.stop_on_fade = false;
  tr.no_loop = no_loop;
  if (!keep_volume) tr.volume = tr.volume_cap;
  if (tr.is_xm && tr.xm) {
    tr.xm->Reset(false);
    tr.xm->SetLooping(!no_loop);
    tr.xm->SetOrder(std::max<int32_t>(0, offset));
  } else {
    tr.pcm_cursor = 0.0;
  }
  tr.paused = false;
  tr.playing = true;
}

void MixerCore::StopMusic(int32_t song_id) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end()) return;
  it->second.playing = false;
  it->second.paused = false;
  it->second.volume_add = 0.0f;
}

void MixerCore::PauseMusic(int32_t song_id) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it != music_tracks_.end()) it->second.paused = true;
}

void MixerCore::ResumeMusic(int32_t song_id) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it != music_tracks_.end()) it->second.paused = false;
}

void MixerCore::FadeIn(int32_t song_id, int32_t offset, double speed, bool no_loop) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end()) return;
  MusicTrack& tr = it->second;
  tr.volume_add = static_cast<float>(speed);
  tr.stop_on_fade = false;
  tr.no_loop = no_loop;
  tr.volume = 0.0f;
  if (tr.is_xm && tr.xm) {
    tr.xm->Reset(false);
    tr.xm->SetLooping(!no_loop);
    if (offset >= 0) tr.xm->SetOrder(offset);
  } else {
    tr.pcm_cursor = 0.0;
  }
  tr.paused = false;
  tr.playing = true;
}

void MixerCore::FadeOut(int32_t song_id, bool stop_on_fade, double speed) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end()) return;
  it->second.volume_add = -static_cast<float>(speed);
  it->second.stop_on_fade = stop_on_fade;
}

void MixerCore::FadeOutFirst(bool stop_on_fade, double speed) {
  std::lock_guard<std::mutex> lock(mu_);
  if (music_tracks_.empty()) return;
  int32_t min_id = INT32_MAX;
  for (const auto& [id, tr] : music_tracks_) {
    if (id < min_id) min_id = id;
  }
  auto it = music_tracks_.find(min_id);
  if (it != music_tracks_.end()) {
    it->second.volume_add = -static_cast<float>(speed);
    it->second.stop_on_fade = stop_on_fade;
  }
}

void MixerCore::SetSongVolume(int32_t song_id, double volume) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end()) return;
  it->second.volume = std::clamp(static_cast<float>(volume), 0.0f, 1.0f);
  it->second.volume_add = 0.0f;
}

void MixerCore::SetMusicMasterVolume(double volume) {
  std::lock_guard<std::mutex> lock(mu_);
  music_master_volume_ = Clamp01(volume);
}

void MixerCore::SetMusicMaxVolume(double volume) {
  std::lock_guard<std::mutex> lock(mu_);
  music_max_volume_ = Clamp01(volume);
}

bool MixerCore::IsMusicPlaying(int32_t song_id) const {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  return it != music_tracks_.end() && it->second.playing && !it->second.paused;
}

void MixerCore::UpdateMusic() {
  std::lock_guard<std::mutex> lock(mu_);
  for (auto& [id, tr] : music_tracks_) {
    if (tr.volume_add != 0.0f) {
      tr.volume += tr.volume_add;
      if (tr.volume >= tr.volume_cap) {
        tr.volume = tr.volume_cap;
        tr.volume_add = 0.0f;
      } else if (tr.volume <= 0.0f) {
        tr.volume = 0.0f;
        tr.volume_add = 0.0f;
        if (tr.stop_on_fade) tr.playing = false;
      }
    }
  }
}

uint32_t MixerCore::GetMusicOrderPos(int32_t song_id, bool night_burst) const {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it == music_tracks_.end() || !it->second.is_xm || !it->second.xm) return 0;
  const auto& player = *it->second.xm;
  if (night_burst && it->second.playing && !it->second.paused) {
    // Xbox FMOD reports MODORDER ahead of the mix. The night replay
    // reaches the next 4 s order after 3.62-3.64 s on the original path.
    // Predict on the XM timeline, including breaks and changes of tempo.
    constexpr unsigned kNightOrderLeadMs = 375;
    return player.OrderAfterFrames(sample_rate_ * kNightOrderLeadMs / 1000);
  }
  return player.GetOrderRow();
}

void MixerCore::SetMusicOrderPos(int32_t song_id, int32_t order) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it != music_tracks_.end() && it->second.is_xm && it->second.xm) {
    it->second.xm->SetOrder(order);
  }
}

void MixerCore::SetMusicChannelVolume(int32_t song_id, int32_t channel, float volume) {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = music_tracks_.find(song_id);
  if (it != music_tracks_.end() && it->second.is_xm && it->second.xm) {
    it->second.xm->SetChannelGain(channel, volume);
  }
}

void MixerCore::MixFrames(float* stereo_out, size_t frames) {
  if (!stereo_out || frames == 0) return;
  std::fill_n(stereo_out, frames * 2u, 0.0f);

  std::lock_guard<std::mutex> lock(mu_);

  // Mix music tracks
  scratch_music_.resize(frames * 2u);
  const float m_master = music_master_volume_ * music_max_volume_;
  for (auto& [id, tr] : music_tracks_) {
    if (!tr.playing || tr.paused) continue;
    const float gain = tr.volume * m_master;
    if (tr.is_xm && tr.xm) {
      tr.xm->Render(scratch_music_.data(), frames);
      if (tr.xm->IsFinished()) tr.playing = false;
      if (gain > 0.0f) {
        for (size_t i = 0; i < frames * 2u; ++i) {
          stereo_out[i] += scratch_music_[i] * gain;
        }
      }
    } else if (tr.pcm && !tr.pcm->stereo_samples.empty()) {
      const size_t total_frames = tr.pcm->stereo_samples.size() / 2u;
      const double step =
          static_cast<double>(tr.pcm->sample_rate) / static_cast<double>(sample_rate_);
      for (size_t f = 0; f < frames; ++f) {
        const size_t i0 = static_cast<size_t>(tr.pcm_cursor);
        if (i0 >= total_frames) {
          if (tr.no_loop) {
            tr.playing = false;
            break;
          }
          tr.pcm_cursor = std::fmod(tr.pcm_cursor, static_cast<double>(total_frames));
        }
        const size_t idx0 = static_cast<size_t>(tr.pcm_cursor);
        const size_t idx1 = (idx0 + 1u < total_frames) ? (idx0 + 1u)
                                                       : (tr.no_loop ? idx0 : 0u);
        const float frac = static_cast<float>(tr.pcm_cursor - static_cast<double>(idx0));
        const float l0 = tr.pcm->stereo_samples[idx0 * 2u + 0u];
        const float r0 = tr.pcm->stereo_samples[idx0 * 2u + 1u];
        const float l1 = tr.pcm->stereo_samples[idx1 * 2u + 0u];
        const float r1 = tr.pcm->stereo_samples[idx1 * 2u + 1u];
        if (gain > 0.0f) {
          stereo_out[f * 2u + 0u] += (l0 + (l1 - l0) * frac) * gain;
          stereo_out[f * 2u + 1u] += (r0 + (r1 - r0) * frac) * gain;
        }
        tr.pcm_cursor += step;
        if (tr.pcm_cursor >= static_cast<double>(total_frames)) {
          if (tr.no_loop) {
            tr.playing = false;
            break;
          }
          tr.pcm_cursor -= static_cast<double>(total_frames);
        }
      }
    }
  }

  // Mix SFX voices
  for (auto& [handle, v] : voices_) {
    if (!v.playing || !v.asset || v.asset->stereo_samples.empty()) continue;
    const size_t total_frames = v.asset->stereo_samples.size() / 2u;
    const double step =
        (static_cast<double>(v.asset->sample_rate) / static_cast<double>(sample_rate_)) *
        v.pitch_ratio;
    const float base_gain = v.volume * sfx_master_volume_;
    float gl = 1.0f;
    float gr = 1.0f;
    ComputePanGains(v.pan, gl, gr);
    gl *= base_gain;
    gr *= base_gain;

    for (size_t f = 0; f < frames; ++f) {
      if (v.cursor >= static_cast<double>(total_frames)) {
        if (v.looping) {
          v.cursor = std::fmod(v.cursor, static_cast<double>(total_frames));
        } else {
          v.playing = false;
          if (v.auto_release) v.released = true;
          break;
        }
      }
      const size_t idx0 = static_cast<size_t>(v.cursor);
      const size_t idx1 = (idx0 + 1u < total_frames) ? (idx0 + 1u)
                                                     : (v.looping ? 0u : idx0);
      const float frac = static_cast<float>(v.cursor - static_cast<double>(idx0));
      if (gl > 0.0f || gr > 0.0f) {
        const float l0 = v.asset->stereo_samples[idx0 * 2u + 0u];
        const float r0 = v.asset->stereo_samples[idx0 * 2u + 1u];
        const float l1 = v.asset->stereo_samples[idx1 * 2u + 0u];
        const float r1 = v.asset->stereo_samples[idx1 * 2u + 1u];
        stereo_out[f * 2u + 0u] += (l0 + (l1 - l0) * frac) * gl;
        stereo_out[f * 2u + 1u] += (r0 + (r1 - r0) * frac) * gr;
      }
      v.cursor += step;
      if (v.cursor >= static_cast<double>(total_frames)) {
        if (v.looping) {
          v.cursor = std::fmod(v.cursor, static_cast<double>(total_frames));
        } else {
          v.playing = false;
          if (v.auto_release) v.released = true;
          break;
        }
      }
    }
  }

  for (size_t i = 0; i < frames * 2u; ++i) {
    stereo_out[i] = std::clamp(stereo_out[i], -1.0f, 1.0f);
  }
}

// ---- NativeAudioEngine ----

NativeAudioEngine& NativeAudioEngine::Instance() {
  static NativeAudioEngine instance;
  return instance;
}

NativeAudioEngine::~NativeAudioEngine() {
  Shutdown();
}

void NativeAudioEngine::Initialize() {
  auto& b = GetBackend();
  std::lock_guard<std::mutex> lock(b.sdl_mu);
  if (b.initialized) return;

  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    REXLOG_WARN("PvZ layer audio: SDL_InitSubSystem(AUDIO) failed: {}", SDL_GetError());
    return;
  }
  b.sdl_audio_opened = true;

  SDL_AudioSpec spec{};
  spec.format = SDL_AUDIO_F32;
  spec.channels = 2;
  spec.freq = static_cast<int>(MixerCore::kOutputSampleRate);

  b.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                         AudioStreamCallback, &b);
  if (!b.stream || !SDL_ResumeAudioStreamDevice(b.stream)) {
    REXLOG_WARN("PvZ layer audio: unable to start SDL stream: {}", SDL_GetError());
    if (b.stream) SDL_DestroyAudioStream(b.stream);
    b.stream = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    b.sdl_audio_opened = false;
    return;
  }
  b.initialized = true;
  REXLOG_INFO("PvZ NativeAudio: SDL3 audio stream initialized ({} Hz stereo f32)",
              MixerCore::kOutputSampleRate);
}

void NativeAudioEngine::Shutdown() {
  auto& b = GetBackend();
  std::lock_guard<std::mutex> lock(b.sdl_mu);
  if (!b.initialized) return;
  if (b.stream) {
    SDL_DestroyAudioStream(b.stream);
    b.stream = nullptr;
  }
  if (b.sdl_audio_opened) {
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    b.sdl_audio_opened = false;
  }
  b.mixer.Reset();
  b.initialized = false;
}

bool NativeAudioEngine::IsInitialized() const {
  return GetBackend().initialized;
}

bool NativeAudioEngine::LoadSound(uint32_t sound_id, const std::string& resolved_name,
                                  const uint8_t* data, size_t size) {
  if (!data || size == 0) return false;
  DecodedPcm pcm;
  bool ok = false;
  if (size >= 4 && std::memcmp(data, "OggS", 4) == 0) {
    ok = DecodeOggVorbis(data, size, pcm);
  } else {
    auto* rt = rex::Runtime::instance();
    auto* mem = (rt && rt->kernel_state()) ? rt->kernel_state()->memory() : nullptr;
    ok = DecodeWavOrXma(mem, data, size, pcm);
  }
  if (!ok) {
    pvz::layers::audio.failures.fetch_add(1, std::memory_order_relaxed);
    REXLOG_WARN("PvZ layer audio: failed to decode SFX id={} file='{}' size={}",
                sound_id, resolved_name, size);
    return false;
  }
  GetBackend().mixer.SetSoundAsset(sound_id, std::move(pcm));
  pvz::layers::audio.sounds.fetch_add(1, std::memory_order_relaxed);
  PVZ_LAYER_DETAIL("audio", "sound {} '{}' loaded ({} B)", sound_id, resolved_name, size);
  return true;
}

void NativeAudioEngine::ReleaseSound(uint32_t sound_id) {
  GetBackend().mixer.ReleaseSoundAsset(sound_id);
}

void NativeAudioEngine::SetSfxMasterVolume(double volume) {
  GetBackend().mixer.SetSfxMasterVolume(volume);
}

uint32_t NativeAudioEngine::CreateSoundInstance(uint32_t sound_id) {
  return GetBackend().mixer.CreateSoundInstance(sound_id);
}

void NativeAudioEngine::ReleaseSoundInstance(uint32_t inst_handle) {
  GetBackend().mixer.ReleaseSoundInstance(inst_handle);
}

void NativeAudioEngine::InstancePlay(uint32_t inst_handle, bool looping, bool auto_release) {
  GetBackend().mixer.InstancePlay(inst_handle, looping, auto_release);
}

void NativeAudioEngine::InstanceStop(uint32_t inst_handle) {
  GetBackend().mixer.InstanceStop(inst_handle);
}

bool NativeAudioEngine::InstanceIsPlaying(uint32_t inst_handle) {
  return GetBackend().mixer.InstanceIsPlaying(inst_handle);
}

void NativeAudioEngine::InstanceSetVolume(uint32_t inst_handle, double volume) {
  GetBackend().mixer.InstanceSetVolume(inst_handle, volume);
}

void NativeAudioEngine::InstanceSetPan(uint32_t inst_handle, int pan) {
  GetBackend().mixer.InstanceSetPan(inst_handle, pan);
}

void NativeAudioEngine::InstanceAdjustPitch(uint32_t inst_handle, double steps) {
  GetBackend().mixer.InstanceAdjustPitch(inst_handle, steps);
}

double NativeAudioEngine::InstanceGetVolume(uint32_t inst_handle) {
  return GetBackend().mixer.InstanceGetVolume(inst_handle);
}

void NativeAudioEngine::ReleaseFreeChannels() {
  GetBackend().mixer.ReleaseFreeChannels();
}

bool NativeAudioEngine::LoadMusic(int32_t song_id, const std::string& resolved_name,
                                  const uint8_t* data, size_t size) {
  const bool ok = GetBackend().mixer.LoadMusicBytes(song_id, data, size);
  if (!ok) {
    pvz::layers::audio.failures.fetch_add(1, std::memory_order_relaxed);
    REXLOG_WARN("PvZ layer audio: failed to load music id={} file='{}' size={}",
                song_id, resolved_name, size);
  } else {
    pvz::layers::audio.songs.fetch_add(1, std::memory_order_relaxed);
    PVZ_LAYER_DETAIL("audio", "song {} '{}' loaded ({} B)", song_id, resolved_name, size);
  }
  return ok;
}

void NativeAudioEngine::UnloadMusic(int32_t song_id) {
  GetBackend().mixer.UnloadMusic(song_id);
}

void NativeAudioEngine::PlayMusic(int32_t song_id, int32_t offset, bool no_loop, bool keep_volume) {
  PVZ_LAYER_DETAIL("audio", "play song {} from {}", song_id, offset);
  GetBackend().mixer.PlayMusic(song_id, offset, no_loop, keep_volume);
}

void NativeAudioEngine::StopMusic(int32_t song_id) {
  PVZ_LAYER_DETAIL("audio", "stop song {}", song_id);
  GetBackend().mixer.StopMusic(song_id);
}

void NativeAudioEngine::PauseMusic(int32_t song_id) {
  GetBackend().mixer.PauseMusic(song_id);
}

void NativeAudioEngine::ResumeMusic(int32_t song_id) {
  GetBackend().mixer.ResumeMusic(song_id);
}

void NativeAudioEngine::FadeIn(int32_t song_id, int32_t offset, double speed, bool no_loop) {
  GetBackend().mixer.FadeIn(song_id, offset, speed, no_loop);
}

void NativeAudioEngine::FadeOut(int32_t song_id, bool stop_on_fade, double speed) {
  GetBackend().mixer.FadeOut(song_id, stop_on_fade, speed);
}

void NativeAudioEngine::FadeOutFirst(bool stop_on_fade, double speed) {
  GetBackend().mixer.FadeOutFirst(stop_on_fade, speed);
}

void NativeAudioEngine::SetSongVolume(int32_t song_id, double volume) {
  GetBackend().mixer.SetSongVolume(song_id, volume);
}

void NativeAudioEngine::SetMusicMasterVolume(double volume) {
  GetBackend().mixer.SetMusicMasterVolume(volume);
}

void NativeAudioEngine::SetMusicMaxVolume(double volume) {
  GetBackend().mixer.SetMusicMaxVolume(volume);
}

bool NativeAudioEngine::IsMusicPlaying(int32_t song_id) {
  return GetBackend().mixer.IsMusicPlaying(song_id);
}

void NativeAudioEngine::UpdateMusic() {
  GetBackend().mixer.UpdateMusic();
}

uint32_t NativeAudioEngine::GetMusicOrderPos(int32_t song_id, bool night_burst) {
  return GetBackend().mixer.GetMusicOrderPos(song_id, night_burst);
}

void NativeAudioEngine::SetMusicOrderPos(int32_t song_id, int32_t order) {
  GetBackend().mixer.SetMusicOrderPos(song_id, order);
}

void NativeAudioEngine::SetMusicChannelVolume(int32_t song_id, int32_t channel, float volume) {
  GetBackend().mixer.SetMusicChannelVolume(song_id, channel, volume);
}

}  // namespace pvz::audio
