#include "audio/xm_decoder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pvz::audio {

namespace {

uint16_t ReadLe16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8));
}

int16_t ReadLeS16(const uint8_t* p) {
  return static_cast<int16_t>(ReadLe16(p));
}

uint32_t ReadLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0] | (uint32_t(p[1]) << 8) |
                               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24));
}

float EvalEnvelope(const XmEnvelope& env, uint16_t tick, float default_val) {
  if ((env.type & 1u) == 0u || env.points.empty()) return default_val;
  if (env.points.size() == 1 || tick <= env.points.front().frame) {
    return static_cast<float>(env.points.front().value);
  }
  for (size_t i = 1; i < env.points.size(); ++i) {
    if (tick <= env.points[i].frame) {
      const auto& a = env.points[i - 1];
      const auto& b = env.points[i];
      if (b.frame == a.frame) return static_cast<float>(b.value);
      const float t = static_cast<float>(tick - a.frame) / static_cast<float>(b.frame - a.frame);
      return static_cast<float>(a.value) + t * static_cast<float>(int32_t(b.value) - int32_t(a.value));
    }
  }
  return static_cast<float>(env.points.back().value);
}

constexpr uint16_t kAmigaPeriods[12] = {
    1712, 1616, 1524, 1440, 1356, 1280, 1208, 1140, 1076, 1016, 960, 907};

float SineTable(uint8_t pos) {
  constexpr double kTwoPi = 6.28318530717958647692;
  return static_cast<float>(std::sin((static_cast<double>(pos & 63u) / 64.0) * kTwoPi));
}

}  // namespace

bool XmPlayer::LoadFromMemory(const uint8_t* data, size_t size) {
  loaded_ = false;
  module_ = XmModule{};
  if (!data || size < 80) return false;
  if (std::memcmp(data, "Extended Module: ", 17) != 0) return false;

  const uint16_t version = ReadLe16(data + 58);
  if (version < 0x0102) return false;

  const uint32_t hdr_size = ReadLe32(data + 60);
  if (60u + hdr_size > size || hdr_size < 20u) return false;

  module_.song_length = std::max<uint16_t>(1u, std::min<uint16_t>(256u, ReadLe16(data + 64)));
  module_.restart_pos = ReadLe16(data + 66);
  module_.num_channels = std::min<uint16_t>(32u, ReadLe16(data + 68));
  const uint16_t num_patterns = ReadLe16(data + 70);
  const uint16_t num_instruments = ReadLe16(data + 72);
  module_.flags = ReadLe16(data + 74);
  module_.default_speed = std::max<uint16_t>(1u, ReadLe16(data + 76));
  module_.default_bpm = std::max<uint16_t>(32u, ReadLe16(data + 78));
  if (module_.num_channels == 0) return false;

  const size_t order_avail = std::min<size_t>(256u, hdr_size - 20u);
  std::memcpy(module_.order_table.data(), data + 80, order_avail);

  size_t pos = 60u + hdr_size;
  module_.patterns.resize(num_patterns);
  for (uint16_t p = 0; p < num_patterns; ++p) {
    if (pos + 9 > size) return false;
    const uint32_t pat_hdr_len = ReadLe32(data + pos);
    const uint16_t num_rows = std::max<uint16_t>(1u, ReadLe16(data + pos + 5));
    const uint16_t packed_size = ReadLe16(data + pos + 7);
    if (pos + pat_hdr_len + packed_size > size) return false;
    pos += pat_hdr_len;

    XmPattern& pat = module_.patterns[p];
    pat.num_rows = num_rows;
    pat.cells.assign(size_t(num_rows) * module_.num_channels, XmCell{});

    const uint8_t* pdata = data + pos;
    const uint8_t* pend = pdata + packed_size;
    for (uint16_t r = 0; r < num_rows && pdata < pend; ++r) {
      for (uint16_t c = 0; c < module_.num_channels && pdata < pend; ++c) {
        XmCell& cell = pat.cells[size_t(r) * module_.num_channels + c];
        const uint8_t b = *pdata++;
        if (b & 0x80u) {
          if ((b & 0x01u) && pdata < pend) cell.note = *pdata++;
          if ((b & 0x02u) && pdata < pend) cell.inst = *pdata++;
          if ((b & 0x04u) && pdata < pend) cell.vol = *pdata++;
          if ((b & 0x08u) && pdata < pend) cell.effect = *pdata++;
          if ((b & 0x10u) && pdata < pend) cell.param = *pdata++;
        } else {
          cell.note = b;
          if (pdata < pend) cell.inst = *pdata++;
          if (pdata < pend) cell.vol = *pdata++;
          if (pdata < pend) cell.effect = *pdata++;
          if (pdata < pend) cell.param = *pdata++;
        }
      }
    }
    pos += packed_size;
  }

  module_.instruments.resize(num_instruments);
  for (uint16_t inst_i = 0; inst_i < num_instruments; ++inst_i) {
    if (pos + 29 > size) break;
    const uint32_t inst_hdr_size = ReadLe32(data + pos);
    if (inst_hdr_size < 4 || pos + inst_hdr_size > size) return false;
    const uint16_t num_samples = (inst_hdr_size >= 29) ? ReadLe16(data + pos + 27) : 0;

    XmInstrument& inst = module_.instruments[inst_i];
    if (num_samples > 0 && inst_hdr_size >= 241) {
      const uint8_t* ih = data + pos;
      // Offset 29: sample_header_size (4), +33: keymap[96], +129: vol_pts[48], +177: pan_pts[48]
      std::memcpy(inst.keymap.data(), ih + 33, 96);
      const uint8_t n_vol = std::min<uint8_t>(12u, ih[225]);
      const uint8_t n_pan = std::min<uint8_t>(12u, ih[226]);
      inst.vol_env.points.resize(n_vol);
      for (uint8_t k = 0; k < n_vol; ++k) {
        inst.vol_env.points[k].frame = ReadLe16(ih + 129 + k * 4);
        inst.vol_env.points[k].value = ReadLe16(ih + 129 + k * 4 + 2);
      }
      inst.pan_env.points.resize(n_pan);
      for (uint8_t k = 0; k < n_pan; ++k) {
        inst.pan_env.points[k].frame = ReadLe16(ih + 177 + k * 4);
        inst.pan_env.points[k].value = ReadLe16(ih + 177 + k * 4 + 2);
      }
      inst.vol_env.sustain_point = ih[227];
      inst.vol_env.loop_start = ih[228];
      inst.vol_env.loop_end = ih[229];
      inst.pan_env.sustain_point = ih[230];
      inst.pan_env.loop_start = ih[231];
      inst.pan_env.loop_end = ih[232];
      inst.vol_env.type = ih[233];
      inst.pan_env.type = ih[234];
      inst.vibrato_type = ih[235];
      inst.vibrato_sweep = ih[236];
      inst.vibrato_depth = ih[237];
      inst.vibrato_rate = ih[238];
      inst.volume_fadeout = ReadLe16(ih + 239);
    }
    pos += inst_hdr_size;

    struct RawSampleHdr {
      uint32_t len_bytes = 0;
      uint32_t loop_start_bytes = 0;
      uint32_t loop_len_bytes = 0;
      bool is_16bit = false;
    };
    std::vector<RawSampleHdr> raw_hdrs(num_samples);
    inst.samples.resize(num_samples);

    for (uint16_t s = 0; s < num_samples; ++s) {
      if (pos + 40 > size) return false;
      const uint8_t* sh = data + pos;
      raw_hdrs[s].len_bytes = ReadLe32(sh + 0);
      raw_hdrs[s].loop_start_bytes = ReadLe32(sh + 4);
      raw_hdrs[s].loop_len_bytes = ReadLe32(sh + 8);
      const uint8_t type = sh[14];
      raw_hdrs[s].is_16bit = (type & 0x10u) != 0;

      XmSample& samp = inst.samples[s];
      samp.volume = std::min<uint8_t>(64u, sh[12]);
      samp.finetune = static_cast<int8_t>(sh[13]);
      samp.loop_type = type & 0x03u;
      samp.panning = sh[15];
      samp.relative_note = static_cast<int8_t>(sh[16]);
      if (raw_hdrs[s].is_16bit) {
        samp.length_samples = raw_hdrs[s].len_bytes / 2u;
        samp.loop_start = raw_hdrs[s].loop_start_bytes / 2u;
        samp.loop_length = raw_hdrs[s].loop_len_bytes / 2u;
      } else {
        samp.length_samples = raw_hdrs[s].len_bytes;
        samp.loop_start = raw_hdrs[s].loop_start_bytes;
        samp.loop_length = raw_hdrs[s].loop_len_bytes;
      }
      if (samp.loop_start >= samp.length_samples || samp.loop_length == 0) {
        samp.loop_type = 0;
      } else if (samp.loop_start + samp.loop_length > samp.length_samples) {
        samp.loop_length = samp.length_samples - samp.loop_start;
      }
      pos += 40u;
    }

    for (uint16_t s = 0; s < num_samples; ++s) {
      const uint32_t bytes = raw_hdrs[s].len_bytes;
      if (pos + bytes > size) return false;
      XmSample& samp = inst.samples[s];
      samp.pcm.resize(samp.length_samples);
      if (raw_hdrs[s].is_16bit) {
        int16_t acc = 0;
        for (uint32_t i = 0; i < samp.length_samples; ++i) {
          acc = static_cast<int16_t>(acc + ReadLeS16(data + pos + i * 2u));
          samp.pcm[i] = static_cast<float>(acc) / 32768.0f;
        }
      } else {
        int8_t acc = 0;
        for (uint32_t i = 0; i < samp.length_samples; ++i) {
          acc = static_cast<int8_t>(acc + static_cast<int8_t>(data[pos + i]));
          samp.pcm[i] = static_cast<float>(acc) / 128.0f;
        }
      }
      pos += bytes;
    }
  }

  loaded_ = true;
  Reset(true);
  return true;
}

void XmPlayer::Reset(bool reset_channel_gains) {
  std::array<float, 32> saved_gains{};
  for (size_t i = 0; i < 32; ++i) saved_gains[i] = channels_[i].channel_mute;
  channels_.fill(ChannelState{});
  if (!reset_channel_gains) {
    for (size_t i = 0; i < 32; ++i) channels_[i].channel_mute = saved_gains[i];
  }
  seq_ = {};
  seq_.speed = module_.default_speed;
  seq_.bpm = module_.default_bpm;
  global_vol_ = 64.0f;
  tick_sample_accum_ = 0.0;
  finished_ = !loaded_;
}

void XmPlayer::SetSampleRate(uint32_t sample_rate) {
  sample_rate_ = std::max<uint32_t>(8000u, sample_rate);
}

uint32_t XmPlayer::GetOrderRow() const {
  return (static_cast<uint32_t>(seq_.row) << 16) | static_cast<uint32_t>(seq_.order);
}

void XmPlayer::SetOrder(int32_t order) {
  if (!loaded_ || module_.song_length == 0) return;
  int32_t clamped = std::max<int32_t>(0, order);
  if (clamped >= module_.song_length) clamped %= module_.song_length;
  // A seek starts fresh voices. Retain the current tempo and the game's
  // channel mask, including channels muted before the original PlayMusic.
  const auto speed = seq_.speed, bpm = seq_.bpm;
  Reset(false);
  seq_.order = static_cast<uint16_t>(clamped);
  seq_.speed = speed;
  seq_.bpm = bpm;
}

void XmPlayer::SetChannelGain(int32_t channel, float vol_0_to_100) {
  if (channel < 0 || channel >= 32) return;
  channels_[channel].channel_mute = std::clamp(vol_0_to_100 / 100.0f, 0.0f, 1.0f);
}

float XmPlayer::NoteToPeriod(int note, int8_t finetune) const {
  if (note <= 0 || note > 119) return 0.0f;
  if (module_.flags & 1u) {
    return 10.0f * 12.0f * 16.0f * 4.0f - static_cast<float>(note) * 64.0f -
           static_cast<float>(finetune) * 0.5f;
  }
  const int octave = note / 12;
  const int semi = note % 12;
  const float base = static_cast<float>(kAmigaPeriods[semi] * 16) /
                     static_cast<float>(1 << std::min(octave, 10));
  return base;
}

double XmPlayer::PeriodToStep(float period) const {
  if (period <= 1.0f || sample_rate_ == 0) return 0.0;
  double freq = 8363.0;
  if (module_.flags & 1u) {
    freq = 8363.0 * std::pow(2.0, (4608.0 - static_cast<double>(period)) / 768.0);
  } else {
    freq = (8363.0 * 1712.0) / static_cast<double>(period);
  }
  return freq / static_cast<double>(sample_rate_);
}

void XmPlayer::TriggerNote(ChannelState& ch, uint8_t note, uint8_t inst_idx, bool reset_pos) {
  if (inst_idx > 0 && inst_idx <= module_.instruments.size()) {
    ch.inst = inst_idx;
  }
  const XmInstrument* inst =
      (ch.inst > 0 && ch.inst <= module_.instruments.size())
          ? &module_.instruments[ch.inst - 1]
          : nullptr;

  if (note == 97u) {
    ch.key_off = true;
    if (inst && (inst->vol_env.type & 1u) == 0u) ch.active = false;
    return;
  }

  if (note > 0 && note <= 96u && inst && !inst->samples.empty()) {
    const uint8_t s_idx = inst->keymap[note - 1];
    const XmSample& samp = inst->samples[(s_idx < inst->samples.size()) ? s_idx : 0u];
    ch.sample = &samp;
    ch.rel_note = samp.relative_note;
    ch.finetune = samp.finetune;
    if (reset_pos) {
      const int real_note = static_cast<int>(note) - 1 + samp.relative_note;
      if (real_note >= 0 && real_note < 120) {
        ch.note = note;
        ch.period = NoteToPeriod(real_note, samp.finetune);
        ch.target_period = ch.period;
        ch.sample_pos = 0.0;
        ch.pingpong_rev = false;
        ch.active = (samp.length_samples > 0);
      }
    } else {
      const int real_note = static_cast<int>(note) - 1 + samp.relative_note;
      if (real_note >= 0 && real_note < 120) {
        ch.target_period = NoteToPeriod(real_note, samp.finetune);
      }
    }
  }

  if (inst_idx > 0 && ch.sample) {
    ch.volume = static_cast<float>(ch.sample->volume);
    ch.pan = static_cast<float>(ch.sample->panning);
    ch.key_off = false;
    ch.fadeout = 1.0f;
    ch.vol_env_tick = 0;
    ch.pan_env_tick = 0;
    ch.vibrato_pos = 0;
  }
}

void XmPlayer::AdvanceEnvelopes(ChannelState& ch) {
  if (ch.inst == 0 || ch.inst > module_.instruments.size()) {
    ch.env_vol = 1.0f;
    ch.env_pan = 32.0f;
    return;
  }
  const XmInstrument& inst = module_.instruments[ch.inst - 1];

  if (inst.vol_env.type & 1u) {
    ch.env_vol = std::clamp(EvalEnvelope(inst.vol_env, ch.vol_env_tick, 64.0f) / 64.0f, 0.0f, 1.0f);
    if (!ch.key_off && (inst.vol_env.type & 2u) &&
        inst.vol_env.sustain_point < inst.vol_env.points.size() &&
        ch.vol_env_tick == inst.vol_env.points[inst.vol_env.sustain_point].frame) {
      // Hold sustain frame
    } else {
      ++ch.vol_env_tick;
      if ((inst.vol_env.type & 4u) &&
          inst.vol_env.loop_end < inst.vol_env.points.size() &&
          inst.vol_env.loop_start < inst.vol_env.loop_end &&
          ch.vol_env_tick >= inst.vol_env.points[inst.vol_env.loop_end].frame) {
        ch.vol_env_tick = inst.vol_env.points[inst.vol_env.loop_start].frame;
      }
    }
  } else {
    ch.env_vol = ch.key_off ? 0.0f : 1.0f;
  }

  if (inst.pan_env.type & 1u) {
    ch.env_pan = std::clamp(EvalEnvelope(inst.pan_env, ch.pan_env_tick, 32.0f), 0.0f, 64.0f);
    ++ch.pan_env_tick;
    if ((inst.pan_env.type & 4u) &&
        inst.pan_env.loop_end < inst.pan_env.points.size() &&
        inst.pan_env.loop_start < inst.pan_env.loop_end &&
        ch.pan_env_tick >= inst.pan_env.points[inst.pan_env.loop_end].frame) {
      ch.pan_env_tick = inst.pan_env.points[inst.pan_env.loop_start].frame;
    }
  } else {
    ch.env_pan = 32.0f;
  }

  if (ch.key_off) {
    const float fade_step = static_cast<float>(inst.volume_fadeout) / 32768.0f;
    ch.fadeout = std::max(0.0f, ch.fadeout - fade_step);
    if (ch.fadeout <= 0.0f) ch.active = false;
  }
}

double XmPlayer::TickFrames(const Sequence& pos) const {
  return std::max(1.0, sample_rate_ * 2.5 / pos.bpm);
}

bool XmPlayer::BeginTick(Sequence& pos) const {
  if (module_.patterns.empty()) return false;
  if (pos.tick >= pos.speed) {
    // Advance only after the last tick has actually sounded.
    const auto index = module_.order_table[pos.order];
    const auto& pattern = module_.patterns[index < module_.patterns.size() ? index : 0];
    if (pos.jump >= 0 || pos.break_row >= 0 || pos.row + 1 >= pattern.num_rows) {
      const auto next = pos.jump >= 0 ? pos.jump : pos.order + 1;
      if (next >= module_.song_length && !loop_) return false;
      pos.order = next < module_.song_length ? next :
          (module_.restart_pos < module_.song_length ? module_.restart_pos : 0);
      pos.row = std::max(0, pos.break_row);
      pos.jump = pos.break_row = -1;
    } else {
      ++pos.row;
    }
    pos.tick = 0;
  }
  if (pos.tick != 0) return true;
  const auto index = module_.order_table[pos.order];
  const auto& pattern = module_.patterns[index < module_.patterns.size() ? index : 0];
  if (pos.row >= pattern.num_rows) pos.row = 0;
  for (unsigned c = 0; c < module_.num_channels; ++c) {
    const auto& cell = pattern.cells[size_t(pos.row) * module_.num_channels + c];
    switch (cell.effect) {
      case 0x0B: pos.jump = cell.param; break;
      case 0x0D: pos.break_row = (cell.param >> 4) * 10 + (cell.param & 15); break;
      case 0x0E:
        if ((cell.param >> 4) == 6) {
          const auto count = cell.param & 15;
          if (!count) {
            pos.loop_row[c] = pos.row;
          } else {
            auto& left = pos.loop_count[c];
            left = left ? left - 1 : count;
            if (left) {
              pos.jump = pos.order;
              pos.break_row = pos.loop_row[c];
            }
          }
        }
        break;
      case 0x0F:
        if (cell.param >= 32) pos.bpm = cell.param;
        else if (cell.param) pos.speed = cell.param;
        break;
    }
  }
  return true;
}

uint16_t XmPlayer::OrderAfterFrames(uint32_t frames) const {
  if (!loaded_ || finished_) return seq_.order;
  Sequence pos = seq_;
  double next = tick_sample_accum_;
  while (next <= frames && BeginTick(pos)) {
    next += (pos.speed - pos.tick) * TickFrames(pos);
    pos.tick = pos.speed;
  }
  return pos.order;
}

void XmPlayer::ApplyVolumeColumn(ChannelState& ch, uint8_t vol) {
  if (vol >= 0x10 && vol <= 0x50) {
    ch.volume = static_cast<float>(vol - 0x10);
  } else if (vol >= 0xC0 && vol <= 0xCF) {
    ch.pan = static_cast<float>((vol - 0xC0) * 16 + 8);
  }
}

void XmPlayer::ProcessRow() {
  const auto index = module_.order_table[seq_.order];
  const auto& pat = module_.patterns[index < module_.patterns.size() ? index : 0];
  for (uint16_t c = 0; c < module_.num_channels; ++c) {
    const XmCell& cell = pat.cells[size_t(seq_.row) * module_.num_channels + c];
    ChannelState& ch = channels_[c];
    ch.effect = cell.effect;
    ch.param = cell.param;
    ch.vol_col = cell.vol;

    const bool is_tone_porta =
        (cell.effect == 0x03 || cell.effect == 0x05 ||
         (cell.vol >= 0xF0 && cell.vol <= 0xFF));
    const bool is_note_delay = (cell.effect == 0x0E && (cell.param >> 4) == 0x0D && (cell.param & 0x0F) > 0);

    if (!is_note_delay && (cell.note > 0 || cell.inst > 0)) {
      TriggerNote(ch, cell.note, cell.inst, !is_tone_porta);
      if (cell.effect == 0x09) {
        if (cell.param) ch.mem_sample_offset = cell.param;
        ch.sample_pos = static_cast<double>(ch.mem_sample_offset) * 256.0;
      }
    }

    // EDx leaves the previous voice alone until tick x. TriggerNote resets
    // instrument volume and pan, so apply this column after the trigger.
    if (!is_note_delay) ApplyVolumeColumn(ch, cell.vol);

    switch (cell.effect) {
      case 0x01: if (cell.param) ch.mem_porta_up = cell.param; break;
      case 0x02: if (cell.param) ch.mem_porta_down = cell.param; break;
      case 0x03: if (cell.param) ch.mem_tone_porta = cell.param; break;
      case 0x04:
        if (cell.param >> 4) ch.mem_vibrato_speed = cell.param >> 4;
        if (cell.param & 0x0F) ch.mem_vibrato_depth = cell.param & 0x0F;
        break;
      case 0x08: ch.pan = static_cast<float>(cell.param); break;
      case 0x0A: if (cell.param) ch.mem_vol_slide = cell.param; break;
      case 0x0C: ch.volume = static_cast<float>(std::min<uint8_t>(64u, cell.param)); break;
      case 0x0E: {
        const uint8_t sub = cell.param >> 4;
        const uint8_t val = cell.param & 0x0F;
        if (sub == 0x0A) {
          if (val) ch.mem_fine_vol_up = val;
          ch.volume = std::min(64.0f, ch.volume + ch.mem_fine_vol_up);
        } else if (sub == 0x0B) {
          if (val) ch.mem_fine_vol_down = val;
          ch.volume = std::max(0.0f, ch.volume - ch.mem_fine_vol_down);
        } else if (sub == 0x0C && val == 0) {
          ch.volume = 0.0f;
        }
        break;
      }
      case 0x10:  // G
        global_vol_ = static_cast<float>(std::min<uint8_t>(64u, cell.param));
        break;
      case 0x14:  // K (key off)
        if (cell.param == 0) ch.key_off = true;
        break;
      default: break;
    }
  }
}

void XmPlayer::ProcessTick() {
  if (finished_) return;
  if (!BeginTick(seq_)) {
    finished_ = true;
    return;
  }
  if (seq_.tick == 0) {
    ProcessRow();
  } else {
    for (uint16_t c = 0; c < module_.num_channels; ++c) {
      ChannelState& ch = channels_[c];
      // Volume column slides
      if (ch.vol_col >= 0x60 && ch.vol_col <= 0x6F) {
        ch.volume = std::max(0.0f, ch.volume - static_cast<float>(ch.vol_col & 0x0F));
      } else if (ch.vol_col >= 0x70 && ch.vol_col <= 0x7F) {
        ch.volume = std::min(64.0f, ch.volume + static_cast<float>(ch.vol_col & 0x0F));
      }

      switch (ch.effect) {
        case 0x01:
          ch.period = std::max(1.0f, ch.period - static_cast<float>(ch.mem_porta_up) * 4.0f);
          break;
        case 0x02:
          ch.period += static_cast<float>(ch.mem_porta_down) * 4.0f;
          break;
        case 0x03:
        case 0x05: {
          const float step = static_cast<float>(ch.mem_tone_porta) * 4.0f;
          if (ch.period < ch.target_period) {
            ch.period = std::min(ch.target_period, ch.period + step);
          } else if (ch.period > ch.target_period) {
            ch.period = std::max(ch.target_period, ch.period - step);
          }
          if (ch.effect == 0x05) {
            const uint8_t up = ch.mem_vol_slide >> 4;
            const uint8_t dn = ch.mem_vol_slide & 0x0F;
            ch.volume = std::clamp(ch.volume + float(up) - float(dn), 0.0f, 64.0f);
          }
          break;
        }
        case 0x04:
        case 0x06:
          ch.vibrato_pos = static_cast<uint8_t>((ch.vibrato_pos + ch.mem_vibrato_speed) & 63u);
          if (ch.effect == 0x06) {
            const uint8_t up = ch.mem_vol_slide >> 4;
            const uint8_t dn = ch.mem_vol_slide & 0x0F;
            ch.volume = std::clamp(ch.volume + float(up) - float(dn), 0.0f, 64.0f);
          }
          break;
        case 0x0A: {
          const uint8_t up = ch.mem_vol_slide >> 4;
          const uint8_t dn = ch.mem_vol_slide & 0x0F;
          ch.volume = std::clamp(ch.volume + float(up) - float(dn), 0.0f, 64.0f);
          break;
        }
        case 0x0E: {
          const uint8_t sub = ch.param >> 4;
          const uint8_t val = ch.param & 0x0F;
          if (sub == 0x0C && seq_.tick == val) ch.volume = 0.0f;
          else if (sub == 0x0D && seq_.tick == val) {
            const uint8_t pat_idx = module_.order_table[seq_.order];
            const auto& pat = module_.patterns[(pat_idx < module_.patterns.size()) ? pat_idx : 0u];
            const auto& cell = pat.cells[size_t(seq_.row) * module_.num_channels + c];
            TriggerNote(ch, cell.note, cell.inst, true);
            ApplyVolumeColumn(ch, cell.vol);
          }
          break;
        }
        case 0x14:
          if (seq_.tick == ch.param) ch.key_off = true;
          break;
        default: break;
      }
    }
  }

  for (uint16_t c = 0; c < module_.num_channels; ++c) {
    if (channels_[c].active) AdvanceEnvelopes(channels_[c]);
  }

  ++seq_.tick;
}

void XmPlayer::Render(float* stereo_out, size_t frames) {
  std::fill_n(stereo_out, frames * 2u, 0.0f);
  if (!loaded_ || finished_ || frames == 0) return;

  for (size_t f = 0; f < frames; ++f) {
    if (tick_sample_accum_ <= 0.0) {
      ProcessTick();
      if (finished_) break;
      tick_sample_accum_ += TickFrames(seq_);
    }
    tick_sample_accum_ -= 1.0;

    const float master_norm = (global_vol_ / 64.0f) * 0.35f;
    float mix_l = 0.0f;
    float mix_r = 0.0f;
    for (uint16_t c = 0; c < module_.num_channels; ++c) {
      ChannelState& ch = channels_[c];
      if (!ch.active || !ch.sample || ch.sample->pcm.empty()) continue;

      float eff_period = ch.period;
      if (ch.effect == 0x04 || ch.effect == 0x06) {
        eff_period += SineTable(ch.vibrato_pos) * static_cast<float>(ch.mem_vibrato_depth) * 8.0f;
      }
      const double step = PeriodToStep(eff_period);
      if (step <= 0.0) continue;

      const XmSample& samp = *ch.sample;
      const uint32_t idx0 = static_cast<uint32_t>(ch.sample_pos);
      if (idx0 >= samp.length_samples) {
        ch.active = false;
        continue;
      }
      uint32_t idx1 = idx0 + 1u;
      if (idx1 >= samp.length_samples) {
        idx1 = (samp.loop_type == 1u) ? samp.loop_start : idx0;
      }
      const float frac = static_cast<float>(ch.sample_pos - static_cast<double>(idx0));
      const float s = samp.pcm[idx0] + (samp.pcm[idx1] - samp.pcm[idx0]) * frac;

      const float gain = (ch.volume / 64.0f) * ch.env_vol * ch.fadeout *
                         ch.channel_mute * master_norm;
      if (gain > 0.0f) {
        const float pan_eff = std::clamp(
            ch.pan + (ch.env_pan - 32.0f) * (128.0f - std::abs(ch.pan - 128.0f)) / 32.0f,
            0.0f, 255.0f) / 255.0f;
        const float gl = gain * std::sqrt(1.0f - pan_eff);
        const float gr = gain * std::sqrt(pan_eff);
        mix_l += s * gl;
        mix_r += s * gr;
      }

      if (ch.pingpong_rev) {
        ch.sample_pos -= step;
        if (samp.loop_type == 2u && ch.sample_pos < static_cast<double>(samp.loop_start)) {
          ch.sample_pos = static_cast<double>(samp.loop_start) +
                          (static_cast<double>(samp.loop_start) - ch.sample_pos);
          ch.pingpong_rev = false;
        }
      } else {
        ch.sample_pos += step;
        const uint32_t loop_end = samp.loop_start + samp.loop_length;
        if (samp.loop_type == 1u && ch.sample_pos >= static_cast<double>(loop_end)) {
          ch.sample_pos = static_cast<double>(samp.loop_start) +
                          std::fmod(ch.sample_pos - static_cast<double>(samp.loop_start),
                                    static_cast<double>(samp.loop_length));
        } else if (samp.loop_type == 2u && ch.sample_pos >= static_cast<double>(loop_end)) {
          ch.sample_pos = static_cast<double>(loop_end) -
                          (ch.sample_pos - static_cast<double>(loop_end)) - 1.0;
          if (ch.sample_pos < static_cast<double>(samp.loop_start)) {
            ch.sample_pos = static_cast<double>(samp.loop_start);
          }
          ch.pingpong_rev = true;
        } else if (samp.loop_type == 0u && ch.sample_pos >= static_cast<double>(samp.length_samples)) {
          ch.active = false;
        }
      }
    }
    stereo_out[f * 2u + 0u] = mix_l;
    stereo_out[f * 2u + 1u] = mix_r;
  }
}

}  // namespace pvz::audio
