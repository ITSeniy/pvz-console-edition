#include "linux_desktop.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef __linux__
#include <SDL3/SDL.h>
#endif

namespace {

std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("Cannot open " + path.string());
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
}

void Check(bool cond, const char* msg) {
  if (!cond) throw std::runtime_error(msg);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "Usage: linux_desktop_test <app.ico> <game.png>\n";
    return 1;
  }

  // Video driver preference logic.
  Check(pvz::PreferredLinuxVideoDriver("wayland-0", nullptr, nullptr) != nullptr &&
            std::strcmp(pvz::PreferredLinuxVideoDriver("wayland-0", nullptr, nullptr), "wayland,x11") == 0,
        "Wayland session should prefer wayland,x11");
  Check(pvz::PreferredLinuxVideoDriver("wayland-0", "", "") != nullptr &&
            std::strcmp(pvz::PreferredLinuxVideoDriver("wayland-0", "", ""), "wayland,x11") == 0,
        "Empty env overrides should still prefer wayland,x11");
  Check(pvz::PreferredLinuxVideoDriver(nullptr, nullptr, nullptr) == nullptr,
        "X11 session without WAYLAND_DISPLAY should keep SDL default");
  Check(pvz::PreferredLinuxVideoDriver("", nullptr, nullptr) == nullptr,
        "Empty WAYLAND_DISPLAY should keep SDL default");
  Check(pvz::PreferredLinuxVideoDriver("wayland-0", "x11", nullptr) == nullptr,
        "Explicit SDL_VIDEO_DRIVER must override default");
  Check(pvz::PreferredLinuxVideoDriver("wayland-0", nullptr, "x11") == nullptr,
        "Explicit legacy SDL_VIDEODRIVER must override default");

  // Malformed ICO handling.
  Check(pvz::ExtractIcoPngFrames(nullptr, 0).empty(), "Null ICO returns empty");
  const uint8_t truncated[4] = {0, 0, 1, 0};
  Check(pvz::ExtractIcoPngFrames(truncated, sizeof(truncated)).empty(), "Truncated ICO returns empty");
  const uint8_t bad_type[6] = {0, 0, 2, 0, 1, 0};
  Check(pvz::ExtractIcoPngFrames(bad_type, sizeof(bad_type)).empty(), "CUR type ignored");

  // Real embedded icons.
  const auto ico = ReadFile(argv[1]);
  const auto png = ReadFile(argv[2]);
  const auto frames = pvz::ExtractIcoPngFrames(ico.data(), ico.size());
  Check(frames.size() == 5, "app.ico should contain 5 PNG frames");
  Check(frames[0].width == 64 && frames[0].height == 64, "Largest frame should be 64x64 first");
  Check(frames[1].width == 48 && frames[1].height == 48, "Second frame should be 48x48");
  Check(frames[2].width == 32 && frames[2].height == 32, "Third frame should be 32x32");
  Check(frames[3].width == 24 && frames[3].height == 24, "Fourth frame should be 24x24");
  Check(frames[4].width == 16 && frames[4].height == 16, "Fifth frame should be 16x16");

#ifdef __linux__
  size_t image_count = 0;
  SDL_Surface* ico_surface =
      pvz::CreateLinuxIconSurface(ico.data(), ico.size(), png.data(), png.size(), &image_count);
  Check(ico_surface != nullptr, "CreateLinuxIconSurface failed on app.ico");
  Check(image_count == 5, "CreateLinuxIconSurface should attach all 5 icon sizes");
  Check(ico_surface->w == 64 && ico_surface->h == 64, "Primary icon surface should be 64x64");
  int surface_count = 0;
  SDL_Surface** images = SDL_GetSurfaceImages(ico_surface, &surface_count);
  Check(images != nullptr && surface_count == 5, "SDL_GetSurfaceImages should expose 5 images");
  SDL_free(images);
  SDL_DestroySurface(ico_surface);

  size_t fallback_count = 0;
  SDL_Surface* png_surface =
      pvz::CreateLinuxIconSurface(nullptr, 0, png.data(), png.size(), &fallback_count);
  Check(png_surface != nullptr, "CreateLinuxIconSurface PNG fallback failed");
  Check(fallback_count == 1 && png_surface->w == 64 && png_surface->h == 64,
        "PNG fallback should produce 64x64 surface");
  SDL_DestroySurface(png_surface);

  // Verify SDL_HINT_DEFAULT priority allows SDL_SetHint (SDL_HINT_NORMAL, used by ReXGlue's
  // video_driver cvar) to override our default.
  Check(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "wayland,x11", SDL_HINT_DEFAULT),
        "Setting default video driver hint failed");
  Check(SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11"),
        "Normal-priority video_driver cvar must override default hint");
  const char* effective = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  Check(effective != nullptr && std::strcmp(effective, "x11") == 0,
        "Effective SDL_VIDEO_DRIVER should reflect normal-priority override");
#endif

  std::cout << "linux_desktop_test: all checks passed\n";
  return 0;
}
