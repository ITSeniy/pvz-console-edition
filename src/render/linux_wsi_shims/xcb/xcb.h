#pragma once
// Minimal opaque XCB declarations for cross-compiling VulkanProvider headers
// against a sysroot without libxcb-dev. Used only as an AFTER fallback.
#include <stdint.h>
struct xcb_connection_t;
typedef uint32_t xcb_window_t;
typedef uint32_t xcb_visualid_t;
