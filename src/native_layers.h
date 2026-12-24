#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace pvz::layers {

// The native replacements a player can turn off when one misbehaves. The
// original Xbox 360 code then runs through the SDK, as before the port had them.
enum class Layer : uint8_t { Render, Audio, Io, Input };
struct LayerInfo {
  std::string_view name;     // in the log
  std::string_view setting;  // cvar and pvz.toml key
};
inline constexpr std::array kLayers{
    LayerInfo{"render", "pvz_native_render"}, LayerInfo{"audio", "pvz_native_audio"},
    LayerInfo{"io", "pvz_native_io"}, LayerInfo{"input", "pvz_native_input"}};

// Whether this launch uses the layer. Never changes while the game runs: guest
// objects made by one implementation cannot be handed to the other.
bool Running(Layer layer);
// The choice for the next launch; the same as Running until it is toggled.
bool Chosen(Layer layer);
// Saves the opposite choice to pvz.toml. False, with the choice unchanged, if
// the file could not be written.
bool Toggle(Layer layer);

// Applies pvz_native_log now.
void SetDetailed(bool on);
// After the backends start: logs what each layer really does, then a summary
// every few seconds while the detailed log is on.
void StartLog();
// Before the backends shut down: logs the totals.
void StopLog();

}  // namespace pvz::layers
