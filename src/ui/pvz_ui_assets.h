#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <rex/ui/immediate_drawer.h>

namespace pvz::ui {

// Decodes a PvZ Xbox 360 .ptx texture (linear byte-swapped DXT5/BC3 with
// 16-byte BE footer: width, height, stride, format 0x5400201A) into RGBA8.
bool DecodePvzPtxToRgba8(std::span<const uint8_t> ptx_bytes,
                         uint32_t& out_width,
                         uint32_t& out_height,
                         std::vector<uint8_t>& out_rgba);

class GameUiTextureCache;

// PopCap SexyFramework bitmap font loaded directly from mounted PAK assets
// (`data/<Name>.txt` or `fonts/<Name>.txt` + its `.ptx` glyph atlas layers).
class PvzBitmapFont {
 public:
  struct Glyph {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    int ox = 0;
    int oy = 0;
    int advance = 0;
    bool has_rect = false;
  };

  struct Layer {
    std::string name;
    rex::ui::ImmediateTexture* tex = nullptr;
    int ascent = 16;
    int ascent_padding = 0;
    int line_spacing_offset = 0;
    int point_size = 16;
    int base_ox = 0;
    int base_oy = 0;
    std::unordered_map<uint32_t, Glyph> glyphs;
    std::unordered_map<uint64_t, int> kerning;
  };

  bool Load(std::string_view font_name, GameUiTextureCache& textures);
  bool IsLoaded() const { return !layers_.empty(); }

  float LineHeight(float scale = 1.0f) const;
  float MeasureWidth(std::string_view utf8_text, float scale = 1.0f) const;

  // Draws single-line UTF-8 text at `pos` (top-left of line box).
  void DrawText(ImDrawList* dl,
                ImVec2 pos,
                std::string_view utf8_text,
                ImU32 color,
                float scale = 1.0f) const;

  // Draws word-wrapped UTF-8 text within `max_width` and up to `max_lines`.
  void DrawTextWrapped(ImDrawList* dl,
                       ImVec2 pos,
                       float max_width,
                       std::string_view utf8_text,
                       ImU32 color,
                       float scale = 1.0f,
                       int max_lines = 4) const;

 private:
  const Layer* PrimaryLayer() const;
  int KerningFor(const Layer& layer, uint32_t a, uint32_t b) const;
  std::vector<Layer> layers_;
  int default_point_size_ = 16;
};

struct AlmanacCardMetrics {
  bool valid = false;
  // Solid terracotta clay band between portrait cutout and parchment.
  ImVec2 clay_uv0{0, 0};
  ImVec2 clay_uv1{0, 0};
  // Recessed portrait bezel (includes beveled rim + transparent center).
  ImVec2 cutout_uv0{0, 0};
  ImVec2 cutout_uv1{0, 0};
  float cutout_border_px = 10.0f;
  // Hand-drawn cream parchment sheet (includes rough inked border).
  ImVec2 parchment_uv0{0, 0};
  ImVec2 parchment_uv1{0, 0};
};

// Caches game .ptx textures and PopCap bitmap fonts loaded live from the
// mounted AssetVfs (main.pak + active language PAK).
class GameUiTextureCache {
 public:
  explicit GameUiTextureCache(rex::ui::ImmediateDrawer* immediate)
      : immediate_(immediate) {}

  rex::ui::ImmediateTexture* GetPtx(std::string_view asset_path);
  // Loads any game image (.ptx, .png, .gif, .jpg) from AssetVfs. When
  // `alpha_mask_from_luma` is true (PopCap `Name_.gif` / `_Name.png` alpha
  // masks), converts luminance into alpha with white RGB for clean tinting.
  rex::ui::ImmediateTexture* GetImage(std::string_view asset_path,
                                      bool alpha_mask_from_luma = false);
  const PvzBitmapFont* GetFont(std::string_view font_name);
  const AlmanacCardMetrics& GetAlmanacCardMetrics();

  void Clear() {
    cache_.clear();
    failed_.clear();
    fonts_.clear();
    failed_fonts_.clear();
    almanac_metrics_ = {};
  }

 private:
  rex::ui::ImmediateDrawer* immediate_ = nullptr;
  std::unordered_map<std::string, std::unique_ptr<rex::ui::ImmediateTexture>> cache_;
  std::unordered_map<std::string, bool> failed_;
  std::unordered_map<std::string, std::unique_ptr<PvzBitmapFont>> fonts_;
  std::unordered_map<std::string, bool> failed_fonts_;
  AlmanacCardMetrics almanac_metrics_;
};

// Draws a 9-slice stretched texture into [p0..p1] preserving crisp border
// pixels (in source texture pixels, scaled by `border_scale`).
void DrawNineSlice(ImDrawList* dl,
                   rex::ui::ImmediateTexture* tex,
                   ImVec2 p0,
                   ImVec2 p1,
                   float src_left,
                   float src_top,
                   float src_right,
                   float src_bottom,
                   float border_scale,
                   ImU32 tint);

// Draws a 9-slice from a normalized UV sub-rectangle [uv0..uv1] of `tex`.
void DrawSubNineSlice(ImDrawList* dl,
                      rex::ui::ImmediateTexture* tex,
                      ImVec2 p0,
                      ImVec2 p1,
                      ImVec2 uv0,
                      ImVec2 uv1,
                      float src_left,
                      float src_top,
                      float src_right,
                      float src_bottom,
                      float border_scale,
                      ImU32 tint);

// Draws a native PvZ 3-slice stone button (`button_left/middle/right.ptx` or
// `button_down_*`) with centered bitmap-font text (or matching stone fallback
// before `main.pak` is mounted on first run).
bool DrawPvzStoneButton(ImDrawList* dl,
                        GameUiTextureCache& assets,
                        ImVec2 p0,
                        ImVec2 p1,
                        std::string_view label,
                        float text_scale,
                        bool hovered,
                        bool pressed,
                        ImU32 tint = IM_COL32(255, 255, 255, 255));

// Draws a native PvZ `LawnDialog` tombstone frame (`dialog_topleft..bottomright.ptx`
// + `dialog_header.ptx` skull crest) with a centered gold header title.
// Automatically falls back to a matching dark slate stone frame when `main.pak`
// is not yet mounted (e.g. first-run ImportDialog before extraction).
void DrawPvzLawnDialogFrame(ImDrawList* dl,
                            GameUiTextureCache& assets,
                            ImVec2 p0,
                            ImVec2 p1,
                            float scale,
                            std::string_view title,
                            bool big_bottom = true);

// Draws wrapped body text using `BrianneTod16` when available, else ImGui font.
void DrawPvzBodyText(ImDrawList* dl,
                     GameUiTextureCache& assets,
                     ImVec2 pos,
                     float max_width,
                     std::string_view utf8_text,
                     ImU32 color,
                     float scale,
                     int max_lines = 8);

}  // namespace pvz::ui
