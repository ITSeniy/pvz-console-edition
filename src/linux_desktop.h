#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

struct SDL_Surface;

namespace pvz {

inline constexpr const char* kLinuxAppName = "Plants vs. Zombies - Console Edition";
inline constexpr const char* kLinuxAppId = "io.github.itseniy.pvz-console-edition";

struct IcoPngFrame {
  const uint8_t* data = nullptr;
  size_t size = 0;
  uint32_t width = 0;
  uint32_t height = 0;
};

// Extracts PNG-encoded frames from a Windows .ico container, sorted largest
// first with duplicate dimensions skipped. Non-PNG entries are ignored.
std::vector<IcoPngFrame> ExtractIcoPngFrames(const uint8_t* data, size_t size);

// Returns the SDL_VIDEO_DRIVER hint value to set at SDL_HINT_DEFAULT priority
// on Linux, or nullptr when SDL's built-in selection should be left untouched.
// When WAYLAND_DISPLAY is active and the user did not specify SDL_VIDEO_DRIVER
// or legacy SDL_VIDEODRIVER, returns "wayland,x11" so SDL3 prefers native
// Wayland (even on compositors without wp_fifo_manager_v1) and falls back to
// X11 if Wayland initialization fails.
const char* PreferredLinuxVideoDriver(const char* wayland_display,
                                      const char* sdl_video_driver,
                                      const char* sdl_videodriver_legacy);

#ifdef __linux__
// Registers SDL3 desktop metadata (Wayland app_id / X11 WM_CLASS) and sets the
// default native Wayland preference before SDL_InitSubSystem(SDL_INIT_VIDEO).
void ConfigureLinuxDesktop(const char* app_version);

// Decodes embedded .ico PNG frames (or a single PNG fallback) into an owning
// SDL_Surface with alternate sizes attached for SDL_SetWindowIcon().
SDL_Surface* CreateLinuxIconSurface(const uint8_t* ico_data, size_t ico_size,
                                    const uint8_t* png_fallback_data,
                                    size_t png_fallback_size,
                                    size_t* out_image_count = nullptr);

// Applies the decoded icon to all open SDL windows. Must be called on the UI
// thread. Returns false if no SDL window exists yet (caller should retry once
// the window is open), true once icon application has been attempted.
bool ApplyLinuxWindowIcon(const uint8_t* ico_data, size_t ico_size,
                          const uint8_t* png_fallback_data,
                          size_t png_fallback_size);
#endif

}  // namespace pvz
