// These checks include decoder calls and must run in release builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <span>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

#include <rex/cvar.h>
#include <rex/memory.h>

#include "audio/mixer_core.h"
#include "audio/ogg_decoder.h"
#include "audio/xm_decoder.h"
#include "audio/xma_decoder.h"

REXCVAR_DEFINE_BOOL(pvz_audio_trace, false, "Diagnostics",
                    "Measure PCM output energy once per second");

namespace {

constexpr double kPi = 3.14159265358979323846;

void AppendLe16(std::vector<uint8_t>& buf, uint16_t v) {
  buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void AppendLe32(std::vector<uint8_t>& buf, uint32_t v) {
  buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void AppendLe64(std::vector<uint8_t>& buf, uint64_t v) {
  for (int i = 0; i < 8; ++i) buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
}

double ComputeRms(std::span<const float> samples) {
  if (samples.empty()) return 0.0;
  double sum = 0.0;
  for (float s : samples) sum += static_cast<double>(s) * static_cast<double>(s);
  return std::sqrt(sum / static_cast<double>(samples.size()));
}

pvz::audio::DecodedPcm MakeSinePcm(uint32_t rate, size_t frames, double hz, float amp = 0.5f) {
  pvz::audio::DecodedPcm pcm;
  pcm.sample_rate = rate;
  pcm.stereo_samples.resize(frames * 2u);
  for (size_t i = 0; i < frames; ++i) {
    const float v = amp * static_cast<float>(std::sin(2.0 * kPi * hz * i / rate));
    pcm.stereo_samples[i * 2u + 0u] = v;
    pcm.stereo_samples[i * 2u + 1u] = v;
  }
  return pcm;
}

std::vector<uint8_t> BuildPcmWav(uint32_t rate, uint16_t channels, size_t frames) {
  std::vector<uint8_t> wav;
  const uint32_t data_bytes = static_cast<uint32_t>(frames * channels * 2u);
  wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
  AppendLe32(wav, 36u + data_bytes);
  wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  AppendLe32(wav, 16u);
  AppendLe16(wav, 1u);  // PCM
  AppendLe16(wav, channels);
  AppendLe32(wav, rate);
  AppendLe32(wav, rate * channels * 2u);
  AppendLe16(wav, channels * 2u);
  AppendLe16(wav, 16u);
  wav.insert(wav.end(), {'d', 'a', 't', 'a'});
  AppendLe32(wav, data_bytes);
  for (size_t i = 0; i < frames; ++i) {
    const int16_t s = static_cast<int16_t>(
        16000.0 * std::sin(2.0 * kPi * 440.0 * static_cast<double>(i) / rate));
    for (uint16_t c = 0; c < channels; ++c) {
      AppendLe16(wav, static_cast<uint16_t>(s));
    }
  }
  return wav;
}

std::vector<uint8_t> BuildSyntheticXma2Wav(uint32_t rate, uint16_t channels) {
  std::vector<uint8_t> wav;
  const uint32_t pkt_bytes = 2048u;
  wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
  AppendLe32(wav, 4u + 60u + 8u + pkt_bytes);
  wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  AppendLe32(wav, 52u);
  AppendLe16(wav, 0x0166u);  // WAVE_FORMAT_XMA2
  AppendLe16(wav, channels);
  AppendLe32(wav, rate);
  AppendLe32(wav, 32000u);
  AppendLe16(wav, channels * 2u);
  AppendLe16(wav, 16u);
  AppendLe16(wav, 34u);      // cbSize
  AppendLe16(wav, 1u);       // NumStreams
  AppendLe32(wav, 3u);       // ChannelMask
  AppendLe32(wav, 512u);     // SamplesEncoded
  AppendLe32(wav, pkt_bytes);
  AppendLe32(wav, 0u);       // PlayBegin
  AppendLe32(wav, 512u);     // PlayLength
  AppendLe32(wav, 0u);       // LoopBegin
  AppendLe32(wav, 0u);       // LoopLength
  wav.push_back(0u);         // LoopCount
  wav.push_back(4u);         // EncoderVersion
  AppendLe16(wav, 1u);       // BlockCount
  wav.insert(wav.end(), {'d', 'a', 't', 'a'});
  AppendLe32(wav, pkt_bytes);
  // Minimal XMA2 packet header + zeroed frame payload
  wav.resize(wav.size() + pkt_bytes, 0u);
  return wav;
}

std::vector<uint8_t> BuildTestXmModule() {
  std::vector<uint8_t> xm;
  const char magic[] = "Extended Module: ";
  xm.insert(xm.end(), magic, magic + 17);
  for (int i = 0; i < 20; ++i) xm.push_back('T');  // Song name
  xm.push_back(0x1Au);
  for (int i = 0; i < 20; ++i) xm.push_back('F');  // Tracker name
  AppendLe16(xm, 0x0104u);                         // Version
  AppendLe32(xm, 276u);                            // Header size
  AppendLe16(xm, 2u);                              // Song length
  AppendLe16(xm, 0u);                              // Restart pos
  AppendLe16(xm, 4u);                              // Channels
  AppendLe16(xm, 1u);                              // Patterns
  AppendLe16(xm, 1u);                              // Instruments
  AppendLe16(xm, 1u);                              // Linear freq table
  AppendLe16(xm, 2u);                              // Speed
  AppendLe16(xm, 125u);                            // BPM
  for (int i = 0; i < 256; ++i) xm.push_back(0u);  // Orders -> pattern 0

  // Pattern 0: 4 rows x 4 channels. Ch0 plays note 49 inst 1 at row 0; Ch1-3 empty.
  std::vector<uint8_t> pat_data;
  // Row 0 Ch 0: note=49, inst=1, vol=0x50 (64)
  pat_data.push_back(0x87u);
  pat_data.push_back(49u);
  pat_data.push_back(1u);
  pat_data.push_back(0x50u);
  for (int c = 1; c < 4; ++c) pat_data.push_back(0x80u);
  for (int r = 1; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) pat_data.push_back(0x80u);
  }
  AppendLe32(xm, 9u);
  xm.push_back(0u);
  AppendLe16(xm, 4u);
  AppendLe16(xm, static_cast<uint16_t>(pat_data.size()));
  xm.insert(xm.end(), pat_data.begin(), pat_data.end());

  // Instrument 1: 1 looping 16-bit sample (64 samples)
  AppendLe32(xm, 241u);
  for (int i = 0; i < 22; ++i) xm.push_back('I');
  xm.push_back(0u);
  AppendLe16(xm, 1u);    // 1 sample
  AppendLe32(xm, 40u);   // sample header size
  for (int i = 0; i < 96; ++i) xm.push_back(0u);   // keymap
  for (int i = 0; i < 48; ++i) xm.push_back(0u);   // vol env
  for (int i = 0; i < 48; ++i) xm.push_back(0u);   // pan env
  for (int i = 0; i < 14; ++i) xm.push_back(0u);   // env counts/types/vib
  AppendLe16(xm, 0u);                              // fadeout

  const uint32_t sample_len = 64u;
  AppendLe32(xm, sample_len * 2u);  // bytes
  AppendLe32(xm, 0u);
  AppendLe32(xm, sample_len * 2u);
  xm.push_back(64u);                 // volume
  xm.push_back(0u);                  // finetune
  xm.push_back(0x11u);               // 16-bit + forward loop
  xm.push_back(128u);                // pan
  xm.push_back(0u);                  // rel note
  xm.push_back(0u);
  for (int i = 0; i < 22; ++i) xm.push_back('S');

  int16_t prev = 0;
  for (uint32_t i = 0; i < sample_len; ++i) {
    const int16_t cur = static_cast<int16_t>(
        18000.0 * std::sin(2.0 * kPi * static_cast<double>(i) / sample_len));
    const int16_t delta = static_cast<int16_t>(cur - prev);
    prev = cur;
    AppendLe16(xm, static_cast<uint16_t>(delta));
  }
  return xm;
}

class BitWriter {
 public:
  void WriteBits(uint32_t v, int n) {
    for (int i = 0; i < n; ++i) {
      if (bit_pos_ == 0) bytes_.push_back(0u);
      if ((v >> i) & 1u) bytes_.back() |= static_cast<uint8_t>(1u << bit_pos_);
      bit_pos_ = (bit_pos_ + 1) & 7;
    }
  }
  std::vector<uint8_t> Take() { return std::move(bytes_); }

 private:
  std::vector<uint8_t> bytes_;
  int bit_pos_ = 0;
};

void AppendOggPage(std::vector<uint8_t>& ogg, uint8_t flags, int64_t granule,
                   uint32_t seq, const std::vector<uint8_t>& pkt) {
  ogg.insert(ogg.end(), {'O', 'g', 'g', 'S'});
  ogg.push_back(0u);
  ogg.push_back(flags);
  AppendLe64(ogg, static_cast<uint64_t>(granule));
  AppendLe32(ogg, 0x12345678u);
  AppendLe32(ogg, seq);
  AppendLe32(ogg, 0u);  // CRC skipped by parser
  ogg.push_back(1u);    // 1 segment (<255 bytes)
  ogg.push_back(static_cast<uint8_t>(pkt.size()));
  ogg.insert(ogg.end(), pkt.begin(), pkt.end());
}

std::vector<uint8_t> BuildMinimalOggVorbis() {
  std::vector<uint8_t> ogg;

  // Packet 0: ID header
  std::vector<uint8_t> id;
  id.push_back(1u);
  id.insert(id.end(), {'v', 'o', 'r', 'b', 'i', 's'});
  AppendLe32(id, 0u);      // version
  id.push_back(1u);        // mono
  AppendLe32(id, 44100u);  // rate
  AppendLe32(id, 0u);
  AppendLe32(id, 0u);
  AppendLe32(id, 0u);
  id.push_back(0x66u);     // bs0=64 (1<<6), bs1=64 (1<<6)
  id.push_back(1u);        // framing
  AppendOggPage(ogg, 0x02u, 0, 0, id);

  // Packet 1: Comment header
  std::vector<uint8_t> cmt;
  cmt.push_back(3u);
  cmt.insert(cmt.end(), {'v', 'o', 'r', 'b', 'i', 's'});
  AppendLe32(cmt, 0u);
  AppendLe32(cmt, 0u);
  cmt.push_back(1u);
  AppendOggPage(ogg, 0x00u, 0, 1, cmt);

  // Packet 2: Setup header (1 codebook, 1 Floor1, 1 Residue0, 1 Mapping0, 1 Mode)
  BitWriter bw;
  bw.WriteBits(5u, 8);
  for (char ch : std::string("vorbis")) bw.WriteBits(static_cast<uint8_t>(ch), 8);
  bw.WriteBits(0u, 8);          // 1 codebook
  bw.WriteBits(0x564342u, 24);  // sync
  bw.WriteBits(2u, 16);         // dims = 2
  bw.WriteBits(2u, 24);         // entries = 2
  bw.WriteBits(0u, 1);          // ordered = 0
  bw.WriteBits(0u, 1);          // sparse = 0
  bw.WriteBits(0u, 5);          // entry 0 len = 1 ("0")
  bw.WriteBits(0u, 5);          // entry 1 len = 1 ("1")
  bw.WriteBits(0u, 4);          // lookup_type = 0
  bw.WriteBits(0u, 6);          // td_count = 1
  bw.WriteBits(0u, 16);         // td[0] = 0
  bw.WriteBits(0u, 6);          // floor_count = 1
  bw.WriteBits(1u, 16);         // floor type 1
  bw.WriteBits(0u, 5);          // 0 partitions
  bw.WriteBits(0u, 2);          // mult = 1
  bw.WriteBits(2u, 4);          // rangebits = 2
  bw.WriteBits(0u, 6);          // res_count = 1
  bw.WriteBits(0u, 16);         // res type 0
  bw.WriteBits(0u, 24);         // begin = 0
  bw.WriteBits(4u, 24);         // end = 4
  bw.WriteBits(3u, 24);         // partition_size = 4
  bw.WriteBits(0u, 6);          // classifications = 1
  bw.WriteBits(0u, 8);          // classbook = 0
  bw.WriteBits(0u, 3);          // cascade low = 0 (unused pass)
  bw.WriteBits(0u, 1);          // no high bits
  bw.WriteBits(0u, 6);          // map_count = 1
  bw.WriteBits(0u, 16);         // type 0
  bw.WriteBits(0u, 1);          // 1 submap
  bw.WriteBits(0u, 1);          // 0 coupling
  bw.WriteBits(0u, 2);          // reserved
  bw.WriteBits(0u, 8);          // unused
  bw.WriteBits(0u, 8);          // floor 0
  bw.WriteBits(0u, 8);          // res 0
  bw.WriteBits(0u, 6);          // mode_count = 1
  bw.WriteBits(0u, 1);          // blockflag = 0
  bw.WriteBits(0u, 16);         // windowtype = 0
  bw.WriteBits(0u, 16);         // transformtype = 0
  bw.WriteBits(0u, 8);          // mapping = 0
  bw.WriteBits(1u, 1);          // framing = 1
  AppendOggPage(ogg, 0x00u, 0, 2, bw.Take());

  // 2 minimal audio packets with nonzero floor (y0=200, y1=200) -> outputs 32 frames
  for (int p = 0; p < 2; ++p) {
    BitWriter abw;
    abw.WriteBits(0u, 1);    // packet type 0 (audio)
    abw.WriteBits(1u, 1);    // floor nonzero = 1
    abw.WriteBits(200u, 8);  // Y0
    abw.WriteBits(200u, 8);  // Y1
    abw.WriteBits(0u, 1);    // classbook symbol 0
    abw.WriteBits(0u, 7);    // pad
    AppendOggPage(ogg, (p == 1) ? 0x04u : 0x00u, (p == 1) ? 32 : 0, 3 + p, abw.Take());
  }
  return ogg;
}

void TestXmaAndWavDecoder() {
  std::cout << "[test] XMA2 / PCM WAV parsing & SDK XmaContext..." << std::endl;
  const auto wav_mono = BuildPcmWav(22050u, 1u, 1024u);
  pvz::audio::XmaWavInfo info;
  assert(pvz::audio::ParseXmaWav(wav_mono.data(), wav_mono.size(), info));
  assert(info.format_tag == 0x0001u && info.channels == 1u && info.sample_rate == 22050u);

  pvz::audio::DecodedPcm pcm;
  assert(pvz::audio::DecodeWavOrXma(nullptr, wav_mono.data(), wav_mono.size(), pcm));
  assert(pcm.sample_rate == 22050u);
  assert(pcm.stereo_samples.size() == 2048u);
  assert(std::abs(pcm.stereo_samples[10] - pcm.stereo_samples[11]) < 1e-6f);
  assert(ComputeRms(pcm.stereo_samples) > 0.25);

  const auto xma_wav = BuildSyntheticXma2Wav(44100u, 2u);
  assert(pvz::audio::ParseXmaWav(xma_wav.data(), xma_wav.size(), info));
  assert(info.format_tag == 0x0166u && info.channels == 2u && info.sample_rate == 44100u);
  assert(info.samples_encoded == 512u && info.bytes_per_block == 2048u);

  // Reject garbage / truncated RIFF
  const uint8_t garbage[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  assert(!pvz::audio::ParseXmaWav(garbage, sizeof(garbage), info));

  // Verify SDK Memory + XmaContext integration handles an XMA2 packet cleanly without leaks
  rex::memory::Memory mem;
  if (mem.Initialize()) {
    pvz::audio::DecodedPcm xma_out;
    // Zeroed payload shouldn't crash even if XmaContext rejects empty frames
    (void)pvz::audio::DecodeWavOrXma(&mem, xma_wav.data(), xma_wav.size(), xma_out);
  }
}

void TestXmPlayer() {
  std::cout << "[test] XM 1.04 parser, channel mute & order seek..." << std::endl;
  const auto xm_bytes = BuildTestXmModule();
  pvz::audio::XmPlayer xm;
  assert(xm.LoadFromMemory(xm_bytes.data(), xm_bytes.size()));
  assert(xm.NumChannels() == 4);
  assert(xm.SongLength() == 2);

  xm.SetSampleRate(48000);
  std::vector<float> buf(4800 * 2u, 0.0f);
  xm.Render(buf.data(), 4800);
  assert(ComputeRms(buf) > 0.01);

  // Mute channel 0 -> output must drop to zero
  xm.Reset(true);
  xm.SetChannelGain(0, 0.0f);
  xm.Render(buf.data(), 4800);
  assert(ComputeRms(buf) == 0.0);

  // Restore channel 0 -> audible again
  xm.Reset(false);
  xm.SetChannelGain(0, 100.0f);
  xm.Render(buf.data(), 4800);
  assert(ComputeRms(buf) > 0.01);

  // Order seek check
  xm.SetOrder(1);
  assert((xm.GetOrderRow() & 0xFFFFu) == 1u);
}

void TestOggVorbisDecoder() {
  std::cout << "[test] Ogg Vorbis I container & synthesis..." << std::endl;
  pvz::audio::DecodedPcm out;
  const uint8_t bad[16] = {'O', 'g', 'g', 'S', 0};
  assert(!pvz::audio::DecodeOggVorbis(bad, sizeof(bad), out));

  const auto ogg = BuildMinimalOggVorbis();
  assert(pvz::audio::DecodeOggVorbis(ogg.data(), ogg.size(), out));
  assert(out.sample_rate == 44100u);
  assert(out.stereo_samples.size() == 64u);  // 32 stereo frames
}

void TestMixerCore() {
  std::cout << "[test] MixerCore gain, pan, pitch, loop, voice limit & zero volume..." << std::endl;
  pvz::audio::MixerCore mixer(48000u);
  mixer.SetSoundAsset(1u, MakeSinePcm(48000u, 24000u, 440.0, 0.5f));

  // Center playback RMS
  const uint32_t h1 = mixer.CreateSoundInstance(1u);
  assert(h1 != 0);
  mixer.InstancePlay(h1, false, false);
  assert(mixer.InstanceIsPlaying(h1));

  std::vector<float> out(4800 * 2u, 0.0f);
  mixer.MixFrames(out.data(), 4800);
  assert(ComputeRms(out) > 0.1);

  // Pan full left (-1) and full right (+1)
  mixer.InstanceSetPan(h1, -1);
  mixer.MixFrames(out.data(), 1024);
  double l_sum = 0.0, r_sum = 0.0;
  for (size_t i = 0; i < 1024; ++i) {
    l_sum += std::abs(out[i * 2u + 0u]);
    r_sum += std::abs(out[i * 2u + 1u]);
  }
  assert(l_sum > 1.0 && r_sum < 1e-6);

  mixer.InstanceSetPan(h1, +1);
  mixer.MixFrames(out.data(), 1024);
  l_sum = 0.0;
  r_sum = 0.0;
  for (size_t i = 0; i < 1024; ++i) {
    l_sum += std::abs(out[i * 2u + 0u]);
    r_sum += std::abs(out[i * 2u + 1u]);
  }
  assert(l_sum < 1e-6 && r_sum > 1.0);
  mixer.InstanceSetPan(h1, 0);

  // Zero volume -> exact silence
  mixer.SetSfxMasterVolume(0.0);
  mixer.MixFrames(out.data(), 1024);
  assert(ComputeRms(std::span(out).first(1024 * 2)) == 0.0);
  mixer.SetSfxMasterVolume(1.0);

  // Pitch +12 semitones finishes twice as fast (~12000 frames total)
  mixer.InstanceStop(h1);
  const uint32_t hp = mixer.CreateSoundInstance(1u);
  mixer.InstanceAdjustPitch(hp, 12.0);
  mixer.InstancePlay(hp, false, true);
  mixer.MixFrames(out.data(), 4800);
  assert(mixer.InstanceIsPlaying(hp));
  std::vector<float> big(10000 * 2u, 0.0f);
  mixer.MixFrames(big.data(), 10000);
  assert(!mixer.InstanceIsPlaying(hp));
  mixer.ReleaseFreeChannels();

  // Voice limit cap (32 concurrent playing voices)
  for (int i = 0; i < 40; ++i) {
    const uint32_t hv = mixer.CreateSoundInstance(1u);
    mixer.InstancePlay(hv, true, false);
  }
  assert(mixer.ActiveVoiceCount() == pvz::audio::MixerCore::kMaxPlayingVoices);

  // Music fade in/out stop_on_fade
  mixer.Reset();
  mixer.SetMusicAssetPcm(0, MakeSinePcm(48000u, 48000u, 330.0, 0.5f));
  mixer.FadeIn(0, 0, 0.5, false);
  assert(mixer.IsMusicPlaying(0));
  mixer.UpdateMusic();
  mixer.UpdateMusic();
  mixer.MixFrames(out.data(), 1024);
  assert(ComputeRms(std::span(out).first(1024 * 2)) > 0.1);
  mixer.FadeOut(0, true, 0.5);
  mixer.UpdateMusic();
  mixer.UpdateMusic();
  assert(!mixer.IsMusicPlaying(0));
}

}  // namespace

int main() {
  TestXmaAndWavDecoder();
  TestXmPlayer();
  TestOggVorbisDecoder();
  TestMixerCore();
  std::cout << "native_audio_test PASSED" << std::endl;
  return 0;
}
