#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace pvz::audio {

// Portable SDL3-based host audio backend sitting behind the Sexy::FMod* seam.
// No GPL/LGPL dependencies and no platform-specific Windows headers.
class NativeAudioEngine {
 public:
  static NativeAudioEngine& Instance();

  void Initialize();
  void Shutdown();
  bool IsInitialized() const;

  // SFX (FModSoundManager / FModSoundInstance)
  bool LoadSound(uint32_t sound_id, const std::string& resolved_name,
                 const uint8_t* data, size_t size);
  void ReleaseSound(uint32_t sound_id);
  void SetSfxMasterVolume(double volume);
  // Plays a loaded SFX whose resolved path contains name_substr (case-insensitive).
  bool PlaySoundByName(std::string_view name_substr, double volume = 1.0);

  // Returns deterministic handle >= 1 on success, or 0 on failure.
  uint32_t CreateSoundInstance(uint32_t sound_id);
  void ReleaseSoundInstance(uint32_t inst_handle);
  void InstancePlay(uint32_t inst_handle, bool looping, bool auto_release);
  void InstanceStop(uint32_t inst_handle);
  bool InstanceIsPlaying(uint32_t inst_handle);
  void InstanceSetVolume(uint32_t inst_handle, double volume);
  void InstanceSetPan(uint32_t inst_handle, int pan);
  void InstanceAdjustPitch(uint32_t inst_handle, double steps);
  double InstanceGetVolume(uint32_t inst_handle);
  void ReleaseFreeChannels();

  // Music (FModMusicInterface + Music XM layer mute / order jump)
  bool LoadMusic(int32_t song_id, const std::string& resolved_name,
                 const uint8_t* data, size_t size);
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
  bool IsMusicPlaying(int32_t song_id);
  void UpdateMusic();
  uint32_t GetMusicOrderPos(int32_t song_id);
  void SetMusicOrderPos(int32_t song_id, int32_t order);
  void SetMusicChannelVolume(int32_t song_id, int32_t channel, float volume);

 private:
  NativeAudioEngine() = default;
  ~NativeAudioEngine();
  NativeAudioEngine(const NativeAudioEngine&) = delete;
  NativeAudioEngine& operator=(const NativeAudioEngine&) = delete;
};

}  // namespace pvz::audio
