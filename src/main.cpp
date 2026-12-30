// pvz - ReXGlue Recompiled Project

#include "generated/default/pvz_init.h"

#include "pvz_app.h"

#ifdef __APPLE__
#include <SDL3/SDL_hints.h>
#include <cstdlib>

// ReXGlue initializes Cocoa before calling PvzApp::Create. Keep fullscreen in
// the current Space so the Metal view survives resizing. Allow an override.
namespace {
const int fullscreen_hint = setenv(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "0", 0);
}
#elif defined(__linux__)
#include "linux_desktop.h"

#ifndef PVZ_APP_VERSION
#define PVZ_APP_VERSION ""
#endif

// ReXGlue initializes SDL video before calling PvzApp::Create. Register app
// metadata (Wayland app_id / X11 WM_CLASS) and prefer native Wayland over
// XWayland when WAYLAND_DISPLAY is active, while letting SDL_VIDEO_DRIVER and
// the video_driver cvar override it.
namespace {
const int linux_desktop_init = [] {
  pvz::ConfigureLinuxDesktop(PVZ_APP_VERSION);
  return 0;
}();
}
#endif

REX_DEFINE_APP(pvz, PvzApp::Create)
