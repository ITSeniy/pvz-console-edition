#include "linux_desktop.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <unordered_set>

#ifdef __linux__
#include <cstdlib>

#include <SDL3/SDL.h>
#include <rex/logging.h>
#include <rex/ui/image_decode.h>
#endif

namespace pvz {

namespace {

constexpr std::array<uint8_t, 8> kPngSignature = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
};

uint16_t ReadLE16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t ReadLE32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool HasPngSignature(const uint8_t* data, size_t size) {
  return data != nullptr && size >= kPngSignature.size() &&
         std::memcmp(data, kPngSignature.data(), kPngSignature.size()) == 0;
}

#ifdef __linux__
SDL_Surface* DecodePngToSurface(const uint8_t* data, size_t size) {
  if (!data || size == 0) return nullptr;
  int width = 0;
  int height = 0;
  const auto rgba = rex::ui::DecodeImageRGBA(data, size, width, height);
  if (rgba.empty() || width <= 0 || height <= 0) return nullptr;
  const size_t row_bytes = static_cast<size_t>(width) * 4u;
  if (rgba.size() < row_bytes * static_cast<size_t>(height)) return nullptr;

  SDL_Surface* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
  if (!surface) return nullptr;
  auto* dst = static_cast<uint8_t*>(surface->pixels);
  const size_t dst_pitch = static_cast<size_t>(surface->pitch);
  for (int y = 0; y < height; ++y) {
    std::memcpy(dst + static_cast<size_t>(y) * dst_pitch,
                rgba.data() + static_cast<size_t>(y) * row_bytes, row_bytes);
  }
  return surface;
}
#endif

}  // namespace

std::vector<IcoPngFrame> ExtractIcoPngFrames(const uint8_t* data, size_t size) {
  std::vector<IcoPngFrame> frames;
  if (!data || size < 6) return frames;
  const uint16_t reserved = ReadLE16(data + 0);
  const uint16_t type = ReadLE16(data + 2);
  const uint16_t count = ReadLE16(data + 4);
  if (reserved != 0 || type != 1 || count == 0) return frames;
  const size_t dir_end = 6u + static_cast<size_t>(count) * 16u;
  if (dir_end > size) return frames;

  frames.reserve(count);
  for (uint16_t i = 0; i < count; ++i) {
    const uint8_t* entry = data + 6u + static_cast<size_t>(i) * 16u;
    const uint32_t width = entry[0] == 0 ? 256u : static_cast<uint32_t>(entry[0]);
    const uint32_t height = entry[1] == 0 ? 256u : static_cast<uint32_t>(entry[1]);
    const uint32_t bytes_in_res = ReadLE32(entry + 8);
    const uint32_t image_offset = ReadLE32(entry + 12);
    if (bytes_in_res < kPngSignature.size() || image_offset > size ||
        bytes_in_res > size - image_offset) {
      continue;
    }
    const uint8_t* payload = data + image_offset;
    if (!HasPngSignature(payload, bytes_in_res)) continue;
    frames.push_back({payload, bytes_in_res, width, height});
  }

  std::stable_sort(frames.begin(), frames.end(), [](const IcoPngFrame& a, const IcoPngFrame& b) {
    const uint64_t area_a = static_cast<uint64_t>(a.width) * a.height;
    const uint64_t area_b = static_cast<uint64_t>(b.width) * b.height;
    return area_a > area_b;
  });

  std::unordered_set<uint64_t> seen_dims;
  std::vector<IcoPngFrame> unique;
  unique.reserve(frames.size());
  for (const auto& frame : frames) {
    const uint64_t key = (static_cast<uint64_t>(frame.width) << 32) | frame.height;
    if (seen_dims.insert(key).second) unique.push_back(frame);
  }
  return unique;
}

const char* PreferredLinuxVideoDriver(const char* wayland_display,
                                      const char* sdl_video_driver,
                                      const char* sdl_videodriver_legacy) {
  if (sdl_video_driver && *sdl_video_driver) return nullptr;
  if (sdl_videodriver_legacy && *sdl_videodriver_legacy) return nullptr;
  if (wayland_display && *wayland_display) return "wayland,x11";
  return nullptr;
}

#ifdef __linux__
void ConfigureLinuxDesktop(const char* app_version) {
  SDL_SetAppMetadata(kLinuxAppName, (app_version && *app_version) ? app_version : nullptr,
                     kLinuxAppId);
  SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_TYPE_STRING, "game");
  if (const char* driver = PreferredLinuxVideoDriver(std::getenv("WAYLAND_DISPLAY"),
                                                     std::getenv("SDL_VIDEO_DRIVER"),
                                                     std::getenv("SDL_VIDEODRIVER"))) {
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, driver, SDL_HINT_DEFAULT);
  }
}

SDL_Surface* CreateLinuxIconSurface(const uint8_t* ico_data, size_t ico_size,
                                    const uint8_t* png_fallback_data,
                                    size_t png_fallback_size,
                                    size_t* out_image_count) {
  if (out_image_count) *out_image_count = 0;
  SDL_Surface* primary = nullptr;
  size_t image_count = 0;

  for (const auto& frame : ExtractIcoPngFrames(ico_data, ico_size)) {
    SDL_Surface* surface = DecodePngToSurface(frame.data, frame.size);
    if (!surface) continue;
    if (!primary) {
      primary = surface;
      image_count = 1;
    } else {
      if (SDL_AddSurfaceAlternateImage(primary, surface)) ++image_count;
      SDL_DestroySurface(surface);
    }
  }

  if (!primary && png_fallback_data && png_fallback_size > 0) {
    primary = DecodePngToSurface(png_fallback_data, png_fallback_size);
    if (primary) image_count = 1;
  }

  if (out_image_count) *out_image_count = image_count;
  return primary;
}

bool ApplyLinuxWindowIcon(const uint8_t* ico_data, size_t ico_size,
                          const uint8_t* png_fallback_data,
                          size_t png_fallback_size) {
  if (!SDL_WasInit(SDL_INIT_VIDEO)) return false;
  int window_count = 0;
  SDL_Window** windows = SDL_GetWindows(&window_count);
  if (!windows || window_count <= 0) {
    if (windows) SDL_free(windows);
    return false;
  }

  size_t image_count = 0;
  SDL_Surface* icon =
      CreateLinuxIconSurface(ico_data, ico_size, png_fallback_data, png_fallback_size, &image_count);
  if (!icon) {
    SDL_free(windows);
    REXLOG_WARN("PvZ Linux window icon unavailable: failed to decode embedded icon");
    return true;
  }

  const char* driver = SDL_GetCurrentVideoDriver();
  const char* driver_name = driver ? driver : "unknown";
  bool any_ok = false;
  std::string last_error;
  for (int i = 0; i < window_count; ++i) {
    if (!windows[i]) continue;
    if (SDL_SetWindowIcon(windows[i], icon)) {
      any_ok = true;
    } else {
      const char* err = SDL_GetError();
      if (err && *err) last_error = err;
    }
  }

  SDL_DestroySurface(icon);
  SDL_free(windows);

  if (any_ok) {
    REXLOG_INFO("PvZ Linux window icon applied ({} size(s), driver={})", image_count, driver_name);
  } else {
    REXLOG_INFO("PvZ Linux window icon not applied (driver={}): {}", driver_name,
                last_error.empty() ? "unsupported" : last_error);
  }
  return true;
}
#endif

}  // namespace pvz
