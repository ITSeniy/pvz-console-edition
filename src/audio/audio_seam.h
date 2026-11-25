#pragma once

#include <cstdint>

namespace pvz::audio {

bool IsNativeAudioEnabled();
bool IsAudioSeamTraceEnabled();

void NoteWmvStart(const char* name, bool skipped);
void NoteWmvStop(const char* reason);

// Called by NativeAudioEngine to record audit counters / diagnostics if needed.
void FlushAudioSeamAudit();

}  // namespace pvz::audio
