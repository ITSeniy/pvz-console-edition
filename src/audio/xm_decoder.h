#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pvz::audio {

struct XmSample {
  uint32_t length_samples = 0;
  uint32_t loop_start = 0;
  uint32_t loop_length = 0;
  uint8_t loop_type = 0;  // 0 = none, 1 = forward, 2 = ping-pong
  uint8_t volume = 64;
  int8_t finetune = 0;
  uint8_t panning = 128;
  int8_t relative_note = 0;
  std::vector<float> pcm;  // Normalized [-1, 1] mono samples
};

struct XmEnvelopePoint {
  uint16_t frame = 0;
  uint16_t value = 0;
};

struct XmEnvelope {
  std::vector<XmEnvelopePoint> points;
  uint8_t sustain_point = 0;
  uint8_t loop_start = 0;
  uint8_t loop_end = 0;
  uint8_t type = 0;  // bit0=enabled, bit1=sustain, bit2=loop
};

struct XmInstrument {
  std::array<uint8_t, 96> keymap{};
  XmEnvelope vol_env;
  XmEnvelope pan_env;
  uint8_t vibrato_type = 0;
  uint8_t vibrato_sweep = 0;
  uint8_t vibrato_depth = 0;
  uint8_t vibrato_rate = 0;
  uint16_t volume_fadeout = 0;
  std::vector<XmSample> samples;
};

struct XmCell {
  uint8_t note = 0;     // 1..96, 97 = key-off, 0 = none
  uint8_t inst = 0;     // 1..128, 0 = none
  uint8_t vol = 0;      // FT2 raw volume column byte (0 = none)
  uint8_t effect = 0;   // 0..35
  uint8_t param = 0;
};

struct XmPattern {
  uint16_t num_rows = 64;
  std::vector<XmCell> cells;  // row * num_channels + ch
};

struct XmModule {
  uint16_t song_length = 1;
  uint16_t restart_pos = 0;
  uint16_t num_channels = 0;
  uint16_t flags = 1;  // bit 0 = linear frequency table
  uint16_t default_speed = 6;
  uint16_t default_bpm = 125;
  std::array<uint8_t, 256> order_table{};
  std::vector<XmPattern> patterns;
  std::vector<XmInstrument> instruments;
};

// Clean-room FastTracker II (XM 1.04) parser + real-time stereo float32 renderer.
// Supports per-channel volume muting (FMOD Sound::setMusicChannelVolume) and
// order/row queries & jumps (FMOD_TIMEUNIT_MODORDER).
class XmPlayer {
 public:
  bool LoadFromMemory(const uint8_t* data, size_t size);
  void Reset(bool reset_channel_gains = true);

  void SetSampleRate(uint32_t sample_rate);
  void SetLooping(bool loop) { loop_ = loop; }
  bool IsFinished() const { return finished_; }

  uint16_t NumChannels() const { return module_.num_channels; }
  uint16_t SongLength() const { return module_.song_length; }
  uint32_t GetOrderRow() const;  // (row << 16) | order
  uint16_t OrderAfterFrames(uint32_t frames) const;
  void SetOrder(int32_t order);
  void SetChannelGain(int32_t channel, float vol_0_to_100);

  void Render(float* stereo_out, size_t frames);

 private:
  struct ChannelState {
    uint8_t note = 0;
    uint8_t inst = 0;
    const XmSample* sample = nullptr;
    double sample_pos = 0.0;
    bool pingpong_rev = false;
    bool active = false;
    bool key_off = false;

    float volume = 64.0f;       // 0..64
    float env_vol = 1.0f;       // 0..1
    float pan = 128.0f;         // 0..255
    float env_pan = 32.0f;      // 0..64
    float fadeout = 1.0f;       // 0..1
    uint16_t vol_env_tick = 0;
    uint16_t pan_env_tick = 0;

    float period = 0.0f;
    float target_period = 0.0f;
    int8_t finetune = 0;
    int8_t rel_note = 0;

    uint8_t effect = 0;
    uint8_t param = 0;
    uint8_t vol_col = 0;

    // Effect memory
    uint8_t mem_porta_up = 0;
    uint8_t mem_porta_down = 0;
    uint8_t mem_tone_porta = 0;
    uint8_t mem_vibrato_speed = 0;
    uint8_t mem_vibrato_depth = 0;
    uint8_t mem_vol_slide = 0;
    uint8_t mem_fine_vol_up = 0;
    uint8_t mem_fine_vol_down = 0;
    uint8_t mem_pan_slide = 0;
    uint8_t mem_sample_offset = 0;
    uint8_t mem_retrig = 0;
    uint8_t vibrato_pos = 0;
    float channel_mute = 1.0f;  // 0..1 controlled via SetChannelGain
  };

  void ProcessTick();
  void ProcessRow();
  static void ApplyVolumeColumn(ChannelState& ch, uint8_t vol);
  void TriggerNote(ChannelState& ch, uint8_t note, uint8_t inst_idx, bool reset_pos);
  float NoteToPeriod(int note, int8_t finetune) const;
  double PeriodToStep(float period) const;
  void AdvanceEnvelopes(ChannelState& ch);

  XmModule module_;
  bool loaded_ = false;
  bool loop_ = true;
  bool finished_ = false;
  uint32_t sample_rate_ = 48000;

  // The game queries the decoder's read position ahead of the audible mix.
  // Only sequence state is needed to look ahead, never samples or voices.
  struct Sequence {
    uint16_t order = 0, row = 0, tick = 0;
    uint16_t speed = 6, bpm = 125;
    int jump = -1, break_row = -1;
    std::array<uint16_t, 32> loop_row{};
    std::array<uint8_t, 32> loop_count{};
  };
  bool BeginTick(Sequence& pos) const;
  double TickFrames(const Sequence& pos) const;
  Sequence seq_;
  float global_vol_ = 64.0f;
  double tick_sample_accum_ = 0.0;

  std::array<ChannelState, 32> channels_{};
};

}  // namespace pvz::audio
