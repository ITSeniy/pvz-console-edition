#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rex::memory {
class Memory;
}  // namespace rex::memory

namespace pvz::audio {

struct DecodedPcm {
  uint32_t sample_rate = 44100;
  std::vector<float> stereo_samples;  // Interleaved L/R float32 in [-1, 1]
};

struct XmaWavInfo {
  uint16_t format_tag = 0;  // 0x0166 = XMA2, 0x0165 = XMA1, 0x0001 = PCM
  uint16_t channels = 0;
  uint32_t sample_rate = 0;
  uint16_t bits_per_sample = 16;
  uint32_t samples_encoded = 0;
  uint32_t bytes_per_block = 0;
  uint32_t play_begin = 0;
  uint32_t play_length = 0;
  uint16_t num_streams = 1;
  uint32_t data_offset = 0;
  uint32_t data_size = 0;
};

// Parses RIFF/WAVE container metadata for XMA2 (0x0166), XMA1 (0x0165), or PCM (0x0001).
bool ParseXmaWav(const uint8_t* data, size_t size, XmaWavInfo& out_info);

// Decodes raw XMA2/PCM WAV bytes into interleaved stereo float32 PCM.
// Requires valid rex::memory::Memory* for XMA2 (uses SDK rex::audio::XmaContext);
// uncompressed PCM WAV (0x0001) can be decoded with memory == nullptr.
bool DecodeWavOrXma(rex::memory::Memory* memory, const uint8_t* data, size_t size,
                    DecodedPcm& out_pcm);

}  // namespace pvz::audio
