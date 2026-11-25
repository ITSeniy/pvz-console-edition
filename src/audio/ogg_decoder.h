#pragma once

#include <cstddef>
#include <cstdint>

#include "audio/xma_decoder.h"

namespace pvz::audio {

// Clean-room Ogg Vorbis I decoder (no GPL/LGPL code).
// Decodes an in-memory .ogg (Vorbis I) stream into interleaved stereo float32 PCM.
bool DecodeOggVorbis(const uint8_t* data, size_t size, DecodedPcm& out_pcm);

}  // namespace pvz::audio
