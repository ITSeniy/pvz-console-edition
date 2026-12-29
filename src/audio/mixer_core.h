#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "audio/xm_decoder.h"
#include "audio/xma_decoder.h"

namespace pvz::audio {

// Thread-safe software stereo float32 mixer shared between the SDL3 runtime
// audio backend and portable CTest unit tests (no OS audio device required).
class MixerCore {
 public:
  static constexpr uint32_t kOutputSampleRate = 48000;
  static constexpr size_t kMaxPlayingVoices = 32;

  explicit MixerCore(uint32_t sample_rate = kOutputSampleRate);

  void Reset();

  // SFX asset and voice management
  void SetSoundAsset(uint32_t sound_id, DecodedPcm pcm);
  void ReleaseSoundAsset(uint32_t sound_id);
  void SetSfxMasterVolume(double volume);

  uint32_t CreateSoundInstance(uint32_t sound_id);
  void ReleaseSoundInstance(uint32_t inst_handle);
  void InstancePlay(uint32_t inst_handle, bool looping, bool auto_release);
  void InstanceStop(uint32_t inst_handle);
  bool InstanceIsPlaying(uint32_t inst_handle) const;
  void InstanceSetVolume(uint32_t inst_handle, double volume);
  void InstanceSetPan(uint32_t inst_handle, int pan);
  void InstanceAdjustPitch(uint32_t inst_handle, double steps);
  double InstanceGetVolume(uint32_t inst_handle) const;
  void ReleaseFreeChannels();
  size_t ActiveVoiceCount() const;

  // Music track management (XM + OGG/PCM)
  bool LoadMusicBytes(int32_t song_id, const uint8_t* data, size_t size);
  void SetMusicAssetPcm(int32_t song_id, DecodedPcm pcm);
  void UnloadMusic(int32_t song_id);
  void PlayMusic(int32_t song_id, int32_t offset, bool no_loop, bool keep_volume);
  void StopMusic(int32_t song_id);
  void PauseMusic(int32_t song_id);
  void ResumeMusic(int32_t song_id);
  void FadeIn(int32_t song_id, int32_t offset, double speed, bool no_loop);
  void FadeOut(int32_t song_id, bool stop_on_fade, double speed);
  void FadeOutFirst(bool stop_on_fade, double speed);
  void SetSongVolume(int32_t song_id, double volume);
  void SetMusicMasterVolume(double volume);
  void SetMusicMaxVolume(double volume);
  bool IsMusicPlaying(int32_t song_id) const;
  void UpdateMusic();
  uint32_t GetMusicOrderPos(int32_t song_id, bool night_burst = false) const;
  void SetMusicOrderPos(int32_t song_id, int32_t order);
  void SetMusicChannelVolume(int32_t song_id, int32_t channel, float volume);

  // Mixes `frames` stereo float32 samples into `stereo_out` (size frames * 2).
  void MixFrames(float* stereo_out, size_t frames);

 private:
  struct Voice {
    uint32_t handle = 0;
    uint32_t sound_id = 0;
    std::shared_ptr<const DecodedPcm> asset;
    double cursor = 0.0;
    double pitch_ratio = 1.0;
    float volume = 1.0f;
    float pan = 0.0f;  // [-1, 1]
    bool playing = false;
    bool looping = false;
    bool auto_release = false;
    bool released = false;
    uint64_t play_seq = 0;
  };

  struct MusicTrack {
    int32_t song_id = 0;
    bool is_xm = false;
    std::unique_ptr<XmPlayer> xm;
    std::shared_ptr<const DecodedPcm> pcm;
    double pcm_cursor = 0.0;
    float volume = 1.0f;
    float volume_add = 0.0f;
    float volume_cap = 1.0f;
    bool stop_on_fade = false;
    bool no_loop = false;
    bool playing = false;
    bool paused = false;
  };

  void EnforceVoiceLimitLocked();

  uint32_t sample_rate_ = kOutputSampleRate;
  mutable std::mutex mu_;

  std::unordered_map<uint32_t, std::shared_ptr<const DecodedPcm>> sound_assets_;
  std::unordered_map<uint32_t, Voice> voices_;
  uint32_t next_voice_handle_ = 1;
  uint64_t next_play_seq_ = 1;
  float sfx_master_volume_ = 1.0f;

  std::unordered_map<int32_t, MusicTrack> music_tracks_;
  float music_master_volume_ = 1.0f;
  float music_max_volume_ = 1.0f;
  std::vector<float> scratch_music_;
};

}  // namespace pvz::audio
