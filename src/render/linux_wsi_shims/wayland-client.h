#pragma once
// Minimal opaque Wayland declarations for cross-compiling VulkanProvider headers
// against a sysroot without libwayland-dev. Used only as an AFTER fallback.
struct wl_display;
struct wl_surface;
