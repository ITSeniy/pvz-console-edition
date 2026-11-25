#include "audio/xma_decoder.h"

#include <algorithm>
#include <cstring>

#include <rex/audio/xma/context.h>
#include <rex/logging.h>
#include <rex/memory.h>

namespace pvz::audio {

namespace {

uint16_t ReadLe16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8));
}

uint32_t ReadLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0] | (uint32_t(p[1]) << 8) |
                               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24));
}

int16_t ReadBeS16(const uint8_t* p) {
  return static_cast<int16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

int16_t ReadLeS16(const uint8_t* p) {
  return static_cast<int16_t>(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}

uint32_t XmaRateEnumFromHz(uint32_t hz) {
  if (hz <= 26000u) return 0u;  // 24000 / 22050
  if (hz <= 36000u) return 1u;  // 32000
  if (hz <= 46000u) return 2u;  // 44100
  return 3u;                    // 48000
}

bool DecodePcmWav(const XmaWavInfo& info, const uint8_t* data, size_t size,
                  DecodedPcm& out_pcm) {
  if (info.data_offset + info.data_size > size) return false;
  if (info.channels != 1 && info.channels != 2) return false;
  if (info.bits_per_sample != 16 && info.bits_per_sample != 8) return false;

  const uint8_t* src = data + info.data_offset;
  const size_t bytes_per_sample = info.bits_per_sample / 8u;
  const size_t frame_bytes = bytes_per_sample * info.channels;
  if (frame_bytes == 0) return false;
  const size_t frames = info.data_size / frame_bytes;

  out_pcm.sample_rate = info.sample_rate;
  out_pcm.stereo_samples.resize(frames * 2u);
  for (size_t i = 0; i < frames; ++i) {
    float l = 0.0f;
    float r = 0.0f;
    if (info.bits_per_sample == 16) {
      l = static_cast<float>(ReadLeS16(src + i * frame_bytes)) / 32768.0f;
      r = (info.channels == 2)
              ? static_cast<float>(ReadLeS16(src + i * frame_bytes + 2)) / 32768.0f
              : l;
    } else {
      l = (static_cast<int>(src[i * frame_bytes]) - 128) / 128.0f;
      r = (info.channels == 2)
              ? (static_cast<int>(src[i * frame_bytes + 1]) - 128) / 128.0f
              : l;
    }
    out_pcm.stereo_samples[i * 2u + 0u] = l;
    out_pcm.stereo_samples[i * 2u + 1u] = r;
  }
  return true;
}

}  // namespace

bool ParseXmaWav(const uint8_t* data, size_t size, XmaWavInfo& out_info) {
  out_info = XmaWavInfo{};
  if (!data || size < 12) return false;
  if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
    return false;
  }

  bool have_fmt = false;
  bool have_data = false;
  size_t pos = 12;
  while (pos + 8 <= size) {
    const uint8_t* chunk_hdr = data + pos;
    const uint32_t chunk_size = ReadLe32(chunk_hdr + 4);
    const size_t payload_off = pos + 8;
    const size_t avail = (payload_off <= size) ? (size - payload_off) : 0;
    const size_t actual_chunk_size = std::min<size_t>(chunk_size, avail);

    if (std::memcmp(chunk_hdr, "fmt ", 4) == 0 && actual_chunk_size >= 16) {
      const uint8_t* fmt = data + payload_off;
      out_info.format_tag = ReadLe16(fmt + 0);
      out_info.channels = ReadLe16(fmt + 2);
      out_info.sample_rate = ReadLe32(fmt + 4);
      out_info.bits_per_sample = ReadLe16(fmt + 14);
      if (out_info.format_tag == 0x0166 && actual_chunk_size >= 52) {
        out_info.num_streams = ReadLe16(fmt + 18);
        out_info.samples_encoded = ReadLe32(fmt + 24);
        out_info.bytes_per_block = ReadLe32(fmt + 28);
        out_info.play_begin = ReadLe32(fmt + 32);
        out_info.play_length = ReadLe32(fmt + 36);
      } else if (out_info.format_tag == 0x0165 && actual_chunk_size >= 32) {
        out_info.num_streams = fmt[8];
        if (actual_chunk_size >= 34) {
          out_info.channels = fmt[33];
          out_info.sample_rate = ReadLe32(fmt + 24);
        }
      }
      have_fmt = true;
    } else if (std::memcmp(chunk_hdr, "data", 4) == 0) {
      out_info.data_offset = static_cast<uint32_t>(payload_off);
      out_info.data_size = static_cast<uint32_t>(actual_chunk_size);
      have_data = true;
    }

    const size_t padded = (static_cast<size_t>(chunk_size) + 1u) & ~size_t(1);
    if (payload_off + padded <= pos) break;
    pos = payload_off + padded;
  }

  return have_fmt && have_data && out_info.sample_rate > 0 && out_info.channels > 0;
}

bool DecodeWavOrXma(rex::memory::Memory* memory, const uint8_t* data, size_t size,
                    DecodedPcm& out_pcm) {
  XmaWavInfo info;
  if (!ParseXmaWav(data, size, info)) {
    REXLOG_WARN("XMA: ParseXmaWav failed size={} hdr={:02X}{:02X}{:02X}{:02X}",
                size, size > 0 ? data[0] : 0, size > 1 ? data[1] : 0,
                size > 2 ? data[2] : 0, size > 3 ? data[3] : 0);
    return false;
  }

  if (info.format_tag == 0x0001) {
    return DecodePcmWav(info, data, size, out_pcm);
  }
  if (info.format_tag != 0x0166 && info.format_tag != 0x0165) {
    REXLOG_WARN("XMA: unsupported format_tag=0x{:04X}", info.format_tag);
    return false;
  }
  if (!memory) return false;

  const uint8_t* xma_data = data + info.data_offset;
  const size_t xma_size = info.data_size;
  if (xma_size < 4) return false;

  constexpr uint32_t kPacketBytes = rex::audio::XmaContext::kBytesPerPacket;
  constexpr uint32_t kBlockBytes = rex::audio::XmaContext::kOutputBytesPerBlock;
  constexpr uint32_t kMaxBlocks = 31u;
  constexpr uint32_t kOutBufBytes = kMaxBlocks * kBlockBytes;

  const uint32_t total_packets =
      static_cast<uint32_t>((xma_size + kPacketBytes - 1u) / kPacketBytes);
  if (total_packets == 0) return false;

  // Cap chunk size cleanly to fit 12-bit input_buffer_0_packet_count.
  const uint32_t chunk_packets = std::min<uint32_t>(total_packets, 256u);
  const uint32_t ctx_guest = memory->SystemHeapAlloc(
      sizeof(rex::audio::XMA_CONTEXT_DATA), 0x20u, rex::memory::kSystemHeapPhysical);
  const uint32_t in_guest = memory->SystemHeapAlloc(
      chunk_packets * kPacketBytes, 0x800u, rex::memory::kSystemHeapPhysical);
  const uint32_t out_guest = memory->SystemHeapAlloc(
      kOutBufBytes, 0x800u, rex::memory::kSystemHeapPhysical);

  auto cleanup = [&]() {
    if (ctx_guest) memory->SystemHeapFree(ctx_guest);
    if (in_guest) memory->SystemHeapFree(in_guest);
    if (out_guest) memory->SystemHeapFree(out_guest);
  };

  if (!ctx_guest || !in_guest || !out_guest) {
    cleanup();
    return false;
  }

  const uint32_t ctx_phys = memory->GetPhysicalAddress(ctx_guest);
  const uint32_t in_phys = memory->GetPhysicalAddress(in_guest);
  const uint32_t out_phys = memory->GetPhysicalAddress(out_guest);
  uint8_t* ctx_host = memory->TranslateVirtual<uint8_t*>(ctx_guest);
  uint8_t* in_host = memory->TranslateVirtual<uint8_t*>(in_guest);
  uint8_t* out_host = memory->TranslateVirtual<uint8_t*>(out_guest);

  std::memset(ctx_host, 0, sizeof(rex::audio::XMA_CONTEXT_DATA));
  rex::audio::XmaContext xma_ctx;
  if (xma_ctx.Setup(0u, memory, ctx_guest) != 0) {
    cleanup();
    return false;
  }
  xma_ctx.set_is_allocated(true);

  const uint32_t channels = std::min<uint32_t>(info.channels, 2u);
  {
    rex::audio::XMA_CONTEXT_DATA d(ctx_host);
    d.is_stereo = (channels >= 2u) ? 1u : 0u;
    d.sample_rate = XmaRateEnumFromHz(info.sample_rate);
    d.subframe_decode_count = 4u;
    d.output_buffer_ptr = out_phys;
    d.output_buffer_block_count = kMaxBlocks;
    d.output_buffer_valid = 1u;
    d.Store(ctx_host);
  }
  xma_ctx.Enable();

  out_pcm.sample_rate = info.sample_rate;
  out_pcm.stereo_samples.clear();
  if (info.samples_encoded > 0) {
    out_pcm.stereo_samples.reserve(size_t(info.samples_encoded) * 2u);
  }

  uint32_t pkt_cursor = 0;
  uint32_t iter_guard = 0;
  const uint32_t max_iters = total_packets * 16u + 64u;
  while (pkt_cursor < total_packets && iter_guard++ < max_iters) {
    const uint32_t batch = std::min<uint32_t>(chunk_packets, total_packets - pkt_cursor);
    const size_t byte_off = size_t(pkt_cursor) * kPacketBytes;
    const size_t copy_bytes = std::min<size_t>(batch * kPacketBytes, xma_size - byte_off);
    std::memset(in_host, 0, batch * kPacketBytes);
    std::memcpy(in_host, xma_data + byte_off, copy_bytes);

    {
      rex::audio::XMA_CONTEXT_DATA d(ctx_host);
      d.input_buffer_0_ptr = in_phys;
      d.input_buffer_0_packet_count = batch;
      d.input_buffer_read_offset = 32u;
      d.input_buffer_0_valid = 1u;
      d.current_buffer = 0u;
      d.output_buffer_ptr = out_phys;
      d.output_buffer_block_count = kMaxBlocks;
      d.output_buffer_read_offset = 0u;
      d.output_buffer_write_offset = 0u;
      d.output_buffer_valid = 1u;
      d.error_status = 0u;
      d.Store(ctx_host);
    }

    bool batch_done = false;
    while (!batch_done && iter_guard++ < max_iters) {
      std::memset(out_host, 0, kOutBufBytes);
      xma_ctx.Enable();
      xma_ctx.Work();

      rex::audio::XMA_CONTEXT_DATA d(ctx_host);
      const uint32_t write_blocks = d.output_buffer_write_offset;
      const uint32_t produced_bytes = std::min<uint32_t>(write_blocks, kMaxBlocks) * kBlockBytes;
      if (produced_bytes > 0) {
        const size_t total_i16 = produced_bytes / 2u;
        if (channels == 2u) {
          const size_t frames = total_i16 / 2u;
          const size_t base_out = out_pcm.stereo_samples.size();
          out_pcm.stereo_samples.resize(base_out + frames * 2u);
          for (size_t i = 0; i < frames; ++i) {
            out_pcm.stereo_samples[base_out + i * 2u + 0u] =
                static_cast<float>(ReadBeS16(out_host + i * 4u + 0u)) / 32768.0f;
            out_pcm.stereo_samples[base_out + i * 2u + 1u] =
                static_cast<float>(ReadBeS16(out_host + i * 4u + 2u)) / 32768.0f;
          }
        } else {
          const size_t base_out = out_pcm.stereo_samples.size();
          out_pcm.stereo_samples.resize(base_out + total_i16 * 2u);
          for (size_t i = 0; i < total_i16; ++i) {
            const float s = static_cast<float>(ReadBeS16(out_host + i * 2u)) / 32768.0f;
            out_pcm.stereo_samples[base_out + i * 2u + 0u] = s;
            out_pcm.stereo_samples[base_out + i * 2u + 1u] = s;
          }
        }
      }

      if (d.input_buffer_0_valid == 0u || d.error_status != 0u) {
        batch_done = true;
      } else {
        d.output_buffer_read_offset = 0u;
        d.output_buffer_write_offset = 0u;
        d.output_buffer_valid = 1u;
        d.Store(ctx_host);
      }
    }
    pkt_cursor += batch;
  }

  cleanup();

  if (info.samples_encoded > 0) {
    const size_t max_floats = size_t(info.samples_encoded) * 2u;
    if (out_pcm.stereo_samples.size() > max_floats) {
      out_pcm.stereo_samples.resize(max_floats);
    }
  }
  if (out_pcm.stereo_samples.empty()) {
    REXLOG_WARN("XMA: decoded 0 samples! tag=0x{:04X} ch={} rate={} data_size={} enc={}",
                info.format_tag, info.channels, info.sample_rate, info.data_size,
                info.samples_encoded);
  }
  return !out_pcm.stereo_samples.empty();
}

}  // namespace pvz::audio
