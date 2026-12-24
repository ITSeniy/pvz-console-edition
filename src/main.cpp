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
#endif

REX_DEFINE_APP(pvz, PvzApp::Create)
