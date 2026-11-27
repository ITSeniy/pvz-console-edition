#include "ui/pvz_ui_assets.h"

#include "io/asset_vfs.h"
#include <rex/logging.h>
#include <rex/ui/image_decode.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>

namespace pvz::ui {

namespace {

uint32_t ReadBe32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

void DecodeRgb565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
  r = static_cast<uint8_t>(((c >> 11) & 31u) * 255u / 31u);
  g = static_cast<uint8_t>(((c >> 5) & 63u) * 255u / 63u);
  b = static_cast<uint8_t>((c & 31u) * 255u / 31u);
}

void DecodeBc3Block(const uint8_t blk[16], uint8_t out_rgba[16 * 4]) {
  const uint8_t a0 = blk[0];
  const uint8_t a1 = blk[1];
  std::array<uint8_t, 8> alphas{};
  alphas[0] = a0;
  alphas[1] = a1;
  if (a0 > a1) {
    for (int i = 1; i <= 6; ++i) {
      alphas[static_cast<size_t>(i + 1)] =
          static_cast<uint8_t>(((7 - i) * int(a0) + i * int(a1) + 3) / 7);
    }
  } else {
    for (int i = 1; i <= 4; ++i) {
      alphas[static_cast<size_t>(i + 1)] =
          static_cast<uint8_t>(((5 - i) * int(a0) + i * int(a1) + 2) / 5);
    }
    alphas[6] = 0;
    alphas[7] = 255;
  }
  uint64_t abits = 0;
  for (int i = 0; i < 6; ++i) {
    abits |= uint64_t(blk[2 + i]) << (i * 8);
  }

  const uint16_t c0 = uint16_t(blk[8]) | (uint16_t(blk[9]) << 8);
  const uint16_t c1 = uint16_t(blk[10]) | (uint16_t(blk[11]) << 8);
  std::array<std::array<uint8_t, 3>, 4> cols{};
  DecodeRgb565(c0, cols[0][0], cols[0][1], cols[0][2]);
  DecodeRgb565(c1, cols[1][0], cols[1][1], cols[1][2]);
  for (int k = 0; k < 3; ++k) {
    cols[2][k] = static_cast<uint8_t>((2 * int(cols[0][k]) + int(cols[1][k]) + 1) / 3);
    cols[3][k] = static_cast<uint8_t>((int(cols[0][k]) + 2 * int(cols[1][k]) + 1) / 3);
  }
  const uint32_t cbits = uint32_t(blk[12]) | (uint32_t(blk[13]) << 8) |
                         (uint32_t(blk[14]) << 16) | (uint32_t(blk[15]) << 24);

  for (int p = 0; p < 16; ++p) {
    const uint32_t ai = static_cast<uint32_t>((abits >> (p * 3)) & 7u);
    const uint32_t ci = (cbits >> (p * 2)) & 3u;
    out_rgba[p * 4 + 0] = cols[ci][0];
    out_rgba[p * 4 + 1] = cols[ci][1];
    out_rgba[p * 4 + 2] = cols[ci][2];
    out_rgba[p * 4 + 3] = alphas[ai];
  }
}

// Decodes next UTF-8 codepoint from `s` starting at `pos`.
uint32_t NextUtf8Codepoint(std::string_view s, size_t& pos) {
  const uint8_t b0 = static_cast<uint8_t>(s[pos++]);
  if (b0 < 0x80u) return b0;
  if ((b0 & 0xE0u) == 0xC0u && pos < s.size()) {
    const uint8_t b1 = static_cast<uint8_t>(s[pos++]);
    return ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
  }
  if ((b0 & 0xF0u) == 0xE0u && pos + 1 < s.size()) {
    const uint8_t b1 = static_cast<uint8_t>(s[pos++]);
    const uint8_t b2 = static_cast<uint8_t>(s[pos++]);
    return ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
  }
  if ((b0 & 0xF8u) == 0xF0u && pos + 2 < s.size()) {
    const uint8_t b1 = static_cast<uint8_t>(s[pos++]);
    const uint8_t b2 = static_cast<uint8_t>(s[pos++]);
    const uint8_t b3 = static_cast<uint8_t>(s[pos++]);
    return ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) |
           ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
  }
  return b0;
}

std::vector<uint32_t> DecodeUtf8(std::string_view s) {
  std::vector<uint32_t> out;
  out.reserve(s.size());
  size_t pos = 0;
  while (pos < s.size()) {
    out.push_back(NextUtf8Codepoint(s, pos));
  }
  return out;
}

std::string EncodeUtf8Single(uint32_t cp) {
  std::string out;
  if (cp < 0x80u) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800u) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp < 0x10000u) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else {
    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
  return out;
}

// Decodes a PopCap font .txt file (UTF-16BE, UTF-16LE, or Latin-1/ASCII) into
// a sequence of Unicode codepoints for uniform parsing.
std::vector<uint32_t> DecodeFontScriptToCodepoints(std::span<const uint8_t> raw) {
  std::vector<uint32_t> out;
  if (raw.size() >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
    out.reserve((raw.size() - 2) / 2);
    for (size_t i = 2; i + 1 < raw.size(); i += 2) {
      out.push_back((uint32_t(raw[i]) << 8) | uint32_t(raw[i + 1]));
    }
    return out;
  }
  if (raw.size() >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
    out.reserve((raw.size() - 2) / 2);
    for (size_t i = 2; i + 1 < raw.size(); i += 2) {
      out.push_back(uint32_t(raw[i]) | (uint32_t(raw[i + 1]) << 8));
    }
    return out;
  }
  out.reserve(raw.size());
  for (uint8_t b : raw) {
    out.push_back(static_cast<uint32_t>(b));
  }
  return out;
}

// Minimal recursive-descent parser for PopCap SexyFramework font scripts.
struct FontVal {
  enum class Kind { kNone, kInt, kString, kList };
  Kind kind = Kind::kNone;
  int int_val = 0;
  std::vector<uint32_t> str_val;
  std::vector<FontVal> list_val;

  std::string AsAscii() const {
    std::string s;
    s.reserve(str_val.size());
    for (uint32_t c : str_val) {
      s.push_back(c < 128 ? static_cast<char>(c) : '?');
    }
    return s;
  }
};

struct FontParser {
  const std::vector<uint32_t>& src;
  size_t pos = 0;
  std::unordered_map<std::string, FontVal> defines;

  void SkipWs() {
    while (pos < src.size()) {
      const uint32_t c = src[pos];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        ++pos;
      } else if (c == '/' && pos + 1 < src.size() && src[pos + 1] == '/') {
        while (pos < src.size() && src[pos] != '\n') ++pos;
      } else {
        break;
      }
    }
  }

  bool Eof() {
    SkipWs();
    return pos >= src.size();
  }

  std::string ReadIdent() {
    SkipWs();
    std::string id;
    while (pos < src.size()) {
      const uint32_t c = src[pos];
      if (c < 128 && (std::isalnum(static_cast<unsigned char>(c)) || c == '_')) {
        id.push_back(static_cast<char>(c));
        ++pos;
      } else {
        break;
      }
    }
    return id;
  }

  FontVal ReadValue() {
    SkipWs();
    FontVal v;
    if (pos >= src.size()) return v;
    const uint32_t c = src[pos];
    if (c == '\'' || c == '"') {
      const uint32_t quote = c;
      ++pos;
      v.kind = FontVal::Kind::kString;
      while (pos < src.size() && src[pos] != quote) {
        if (src[pos] == '\\' && pos + 1 < src.size()) {
          ++pos;
          v.str_val.push_back(src[pos++]);
        } else {
          v.str_val.push_back(src[pos++]);
        }
      }
      if (pos < src.size() && src[pos] == quote) ++pos;
      return v;
    }
    if (c == '(') {
      ++pos;
      v.kind = FontVal::Kind::kList;
      while (true) {
        SkipWs();
        if (pos >= src.size() || src[pos] == ')') {
          if (pos < src.size()) ++pos;
          break;
        }
        v.list_val.push_back(ReadValue());
        SkipWs();
        if (pos < src.size() && src[pos] == ',') ++pos;
      }
      return v;
    }
    if (c == '-' || c == '+' || (c >= '0' && c <= '9')) {
      int sign = 1;
      if (c == '-') { sign = -1; ++pos; }
      else if (c == '+') { ++pos; }
      int num = 0;
      while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
        num = num * 10 + int(src[pos++] - '0');
      }
      v.kind = FontVal::Kind::kInt;
      v.int_val = sign * num;
      return v;
    }
    // Identifier: resolve Define if present, otherwise return as string.
    std::string id = ReadIdent();
    auto it = defines.find(id);
    if (it != defines.end()) return it->second;
    v.kind = FontVal::Kind::kString;
    for (char ch : id) v.str_val.push_back(static_cast<uint8_t>(ch));
    return v;
  }

  void SkipToSemicolon() {
    while (pos < src.size() && src[pos] != ';') ++pos;
    if (pos < src.size() && src[pos] == ';') ++pos;
  }
};

}  // namespace

bool DecodePvzPtxToRgba8(std::span<const uint8_t> ptx_bytes,
                         uint32_t& out_width,
                         uint32_t& out_height,
                         std::vector<uint8_t>& out_rgba) {
  if (ptx_bytes.size() < 32u) return false;
  const uint8_t* footer = ptx_bytes.data() + ptx_bytes.size() - 16u;
  const uint32_t w = ReadBe32(footer + 0);
  const uint32_t h = ReadBe32(footer + 4);
  const uint32_t stride = ReadBe32(footer + 8);
  const uint32_t fmt = ReadBe32(footer + 12);
  if (w == 0 || h == 0 || w > 4096 || h > 4096) return false;
  if (fmt != 0x5400201Au) return false;

  const uint32_t bw = (w + 3u) / 4u;
  const uint32_t bh = (h + 3u) / 4u;
  const uint32_t row_bytes = bw * 16u;
  if (stride < row_bytes) return false;
  if (size_t(bh) * size_t(stride) > ptx_bytes.size() - 16u) return false;

  out_width = w;
  out_height = h;
  out_rgba.assign(size_t(w) * size_t(h) * 4u, 0);

  uint8_t swapped[16];
  uint8_t block_rgba[16 * 4];
  for (uint32_t by = 0; by < bh; ++by) {
    const uint8_t* row_ptr = ptx_bytes.data() + size_t(by) * size_t(stride);
    for (uint32_t bx = 0; bx < bw; ++bx) {
      const uint8_t* src = row_ptr + size_t(bx) * 16u;
      for (int i = 0; i < 16; i += 2) {
        swapped[i] = src[i + 1];
        swapped[i + 1] = src[i];
      }
      DecodeBc3Block(swapped, block_rgba);
      for (uint32_t py = 0; py < 4u; ++py) {
        const uint32_t y = by * 4u + py;
        if (y >= h) break;
        for (uint32_t px = 0; px < 4u; ++px) {
          const uint32_t x = bx * 4u + px;
          if (x >= w) break;
          const uint8_t* s = block_rgba + (py * 4u + px) * 4u;
          uint8_t* d = out_rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4u;
          d[0] = s[0];
          d[1] = s[1];
          d[2] = s[2];
          d[3] = s[3];
        }
      }
    }
  }
  return true;
}

// Self-contained single-frame GIF87a/89a decoder for PopCap bitmap font atlases
// (e.g. `data/BrianneTod16_.gif`, `data/HouseofTerror20_.gif`).
bool DecodeGifToRgba8(std::span<const uint8_t> data,
                      uint32_t& out_width,
                      uint32_t& out_height,
                      std::vector<uint8_t>& out_rgba) {
  if (data.size() < 14) return false;
  if (std::memcmp(data.data(), "GIF87a", 6) != 0 &&
      std::memcmp(data.data(), "GIF89a", 6) != 0) {
    return false;
  }

  auto rd16 = [&](size_t off) -> uint16_t {
    return uint16_t(data[off]) | (uint16_t(data[off + 1]) << 8);
  };

  const uint32_t screen_w = rd16(6);
  const uint32_t screen_h = rd16(8);
  const uint8_t packed = data[10];
  const bool has_gct = (packed & 0x80u) != 0;
  const uint32_t gct_size = has_gct ? (1u << ((packed & 0x07u) + 1u)) : 0u;
  size_t pos = 13;
  if (screen_w == 0 || screen_h == 0 || screen_w > 8192 || screen_h > 4096) return false;

  const uint8_t* gct = nullptr;
  if (has_gct) {
    if (pos + gct_size * 3u > data.size()) return false;
    gct = data.data() + pos;
    pos += gct_size * 3u;
  }

  int transparent_idx = -1;

  while (pos < data.size()) {
    const uint8_t intro = data[pos++];
    if (intro == 0x3Bu) break;  // Trailer
    if (intro == 0x21u) {       // Extension
      if (pos >= data.size()) return false;
      const uint8_t label = data[pos++];
      if (label == 0xF9u && pos + 5 <= data.size() && data[pos] == 4) {
        const uint8_t gce_flags = data[pos + 1];
        if (gce_flags & 0x01u) transparent_idx = data[pos + 4];
      }
      while (pos < data.size()) {
        const uint8_t sz = data[pos++];
        if (sz == 0) break;
        if (pos + sz > data.size()) return false;
        pos += sz;
      }
      continue;
    }
    if (intro != 0x2Cu) continue;  // Wait for Image Descriptor

    if (pos + 9 > data.size()) return false;
    const uint32_t img_x = rd16(pos + 0);
    const uint32_t img_y = rd16(pos + 2);
    const uint32_t img_w = rd16(pos + 4);
    const uint32_t img_h = rd16(pos + 6);
    const uint8_t ipacked = data[pos + 8];
    pos += 9;

    const bool has_lct = (ipacked & 0x80u) != 0;
    const bool interlaced = (ipacked & 0x40u) != 0;
    const uint32_t lct_size = has_lct ? (1u << ((ipacked & 0x07u) + 1u)) : 0u;
    const uint8_t* palette = gct;
    uint32_t palette_size = gct_size;
    if (has_lct) {
      if (pos + lct_size * 3u > data.size()) return false;
      palette = data.data() + pos;
      palette_size = lct_size;
      pos += lct_size * 3u;
    }
    if (!palette || palette_size == 0 || pos >= data.size()) return false;

    const uint8_t min_code_size = data[pos++];
    if (min_code_size < 2 || min_code_size > 11) return false;

    // Collect LZW sub-blocks into a contiguous byte stream.
    std::vector<uint8_t> lzw;
    while (pos < data.size()) {
      const uint8_t sz = data[pos++];
      if (sz == 0) break;
      if (pos + sz > data.size()) return false;
      lzw.insert(lzw.end(), data.data() + pos, data.data() + pos + sz);
      pos += sz;
    }

    const uint32_t clear_code = 1u << min_code_size;
    const uint32_t eoi_code = clear_code + 1u;
    uint32_t code_size = min_code_size + 1u;
    uint32_t next_code = eoi_code + 1u;

    std::array<uint16_t, 4096> prefix{};
    std::array<uint8_t, 4096> suffix{};
    std::array<uint8_t, 4096> stack{};

    std::vector<uint8_t> indices;
    indices.reserve(size_t(img_w) * size_t(img_h));

    size_t bit_pos = 0;
    const size_t total_bits = lzw.size() * 8u;
    auto read_code = [&]() -> int32_t {
      if (bit_pos + code_size > total_bits) return -1;
      uint32_t val = 0;
      for (uint32_t b = 0; b < code_size; ++b) {
        const size_t bp = bit_pos + b;
        val |= ((uint32_t(lzw[bp >> 3]) >> (bp & 7u)) & 1u) << b;
      }
      bit_pos += code_size;
      return static_cast<int32_t>(val);
    };

    int32_t old_code = -1;
    uint8_t first_char = 0;
    while (indices.size() < size_t(img_w) * size_t(img_h)) {
      const int32_t code = read_code();
      if (code < 0 || static_cast<uint32_t>(code) == eoi_code) break;
      if (static_cast<uint32_t>(code) == clear_code) {
        code_size = min_code_size + 1u;
        next_code = eoi_code + 1u;
        old_code = -1;
        continue;
      }

      uint32_t sp = 0;
      uint32_t cur = static_cast<uint32_t>(code);
      if (old_code < 0) {
        if (cur >= clear_code) return false;
        first_char = static_cast<uint8_t>(cur);
        indices.push_back(first_char);
        old_code = code;
        continue;
      }

      if (cur == next_code) {
        stack[sp++] = first_char;
        cur = static_cast<uint32_t>(old_code);
      } else if (cur > next_code) {
        return false;
      }

      while (cur >= clear_code && sp < 4096) {
        stack[sp++] = suffix[cur];
        cur = prefix[cur];
      }
      first_char = static_cast<uint8_t>(cur);
      if (sp < 4096) stack[sp++] = first_char;

      while (sp > 0 && indices.size() < size_t(img_w) * size_t(img_h)) {
        indices.push_back(stack[--sp]);
      }

      if (next_code < 4096) {
        prefix[next_code] = static_cast<uint16_t>(old_code);
        suffix[next_code] = first_char;
        ++next_code;
        if (next_code == (1u << code_size) && code_size < 12) {
          ++code_size;
        }
      }
      old_code = code;
    }

    out_width = screen_w;
    out_height = screen_h;
    out_rgba.assign(size_t(screen_w) * size_t(screen_h) * 4u, 0);

    static constexpr uint32_t kPassStart[4] = {0, 4, 2, 1};
    static constexpr uint32_t kPassStep[4] = {8, 8, 4, 2};
    auto row_y = [&](uint32_t src_row) -> uint32_t {
      if (!interlaced) return src_row;
      uint32_t r = src_row;
      for (int p = 0; p < 4; ++p) {
        const uint32_t rows_in_pass =
            (img_h > kPassStart[p]) ? ((img_h - 1 - kPassStart[p]) / kPassStep[p] + 1) : 0;
        if (r < rows_in_pass) return kPassStart[p] + r * kPassStep[p];
        r -= rows_in_pass;
      }
      return src_row;
    };

    for (uint32_t y = 0; y < img_h; ++y) {
      const uint32_t dy = img_y + row_y(y);
      if (dy >= screen_h) continue;
      for (uint32_t x = 0; x < img_w; ++x) {
        const size_t si = size_t(y) * size_t(img_w) + size_t(x);
        if (si >= indices.size()) break;
        const uint32_t dx = img_x + x;
        if (dx >= screen_w) continue;
        const uint8_t idx = indices[si];
        uint8_t* dst = out_rgba.data() + (size_t(dy) * size_t(screen_w) + size_t(dx)) * 4u;
        if (static_cast<int>(idx) == transparent_idx || idx >= palette_size) {
          dst[0] = dst[1] = dst[2] = dst[3] = 0;
        } else {
          dst[0] = palette[idx * 3u + 0];
          dst[1] = palette[idx * 3u + 1];
          dst[2] = palette[idx * 3u + 2];
          dst[3] = 255;
        }
      }
    }
    return true;
  }
  return false;
}

bool PvzBitmapFont::Load(std::string_view font_name, GameUiTextureCache& textures) {
  auto& vfs = pvz::io::AssetVfs::Global();
  if (vfs.Paks().ArchiveCount() == 0) return false;

  const std::string base(font_name);
  const std::array<std::string, 4> candidates = {
      "data/" + base + ".txt",
      "fonts/" + base + ".txt",
      "data/" + base,
      "fonts/" + base,
  };

  std::vector<uint8_t> raw;
  std::string loaded_dir;
  std::string loaded_path;
  for (const auto& cand : candidates) {
    if (auto bytes = vfs.ReadFileBytes(cand, true); bytes && !bytes->empty()) {
      raw = std::move(*bytes);
      loaded_path = cand;
      const auto slash = cand.rfind('/');
      loaded_dir = (slash != std::string::npos) ? cand.substr(0, slash + 1) : "";
      break;
    }
  }
  if (raw.empty()) {
    REXLOG_WARN("PvZ UI: font '{}' .txt not found", base);
    return false;
  }

  const auto cps = DecodeFontScriptToCodepoints(raw);
  FontParser parser{cps};
  std::unordered_map<std::string, size_t> layer_idx;

  auto get_layer = [&](const std::string& name) -> Layer* {
    auto it = layer_idx.find(name);
    if (it == layer_idx.end()) return nullptr;
    return &layers_[it->second];
  };

  while (!parser.Eof()) {
    const std::string cmd = parser.ReadIdent();
    if (cmd.empty()) {
      parser.SkipToSemicolon();
      continue;
    }
    if (cmd == "Define") {
      const std::string name = parser.ReadIdent();
      FontVal val = parser.ReadValue();
      parser.defines[name] = std::move(val);
    } else if (cmd == "CreateLayer") {
      const std::string name = parser.ReadIdent();
      if (layer_idx.find(name) == layer_idx.end()) {
        Layer layer;
        layer.name = name;
        layer_idx[name] = layers_.size();
        layers_.push_back(std::move(layer));
      }
    } else if (cmd == "LayerSetImage") {
      const std::string lname = parser.ReadIdent();
      const FontVal img_v = parser.ReadValue();
      if (auto* layer = get_layer(lname)) {
        const std::string img = img_v.AsAscii();
        struct ImgCand {
          std::string path;
          bool alpha_mask;
        };
        const std::array<ImgCand, 7> img_cands = {{
            {loaded_dir + img + ".png", false},
            {loaded_dir + img + "_.gif", true},
            {loaded_dir + img + ".ptx", false},
            {loaded_dir + img + ".gif", false},
            {loaded_dir + "_" + img + ".png", true},
            {"data/" + img + ".png", false},
            {"data/" + img + "_.gif", true},
        }};
        for (const auto& ic : img_cands) {
          if (auto* t = textures.GetImage(ic.path, ic.alpha_mask)) {
            layer->tex = t;
            break;
          }
        }
        if (!layer->tex) {
          REXLOG_WARN("PvZ UI: font '{}' layer '{}' image '{}' not found", base, lname, img);
        }
      }
    } else if (cmd == "LayerSetAscent") {
      const std::string lname = parser.ReadIdent();
      const FontVal v = parser.ReadValue();
      if (auto* layer = get_layer(lname)) layer->ascent = v.int_val;
    } else if (cmd == "LayerSetAscentPadding") {
      const std::string lname = parser.ReadIdent();
      const FontVal v = parser.ReadValue();
      if (auto* layer = get_layer(lname)) layer->ascent_padding = v.int_val;
    } else if (cmd == "LayerSetLineSpacingOffset") {
      const std::string lname = parser.ReadIdent();
      const FontVal v = parser.ReadValue();
      if (auto* layer = get_layer(lname)) layer->line_spacing_offset = v.int_val;
    } else if (cmd == "LayerSetPointSize") {
      const std::string lname = parser.ReadIdent();
      const FontVal v = parser.ReadValue();
      if (auto* layer = get_layer(lname)) layer->point_size = v.int_val;
    } else if (cmd == "LayerSetOffset") {
      const std::string lname = parser.ReadIdent();
      const FontVal v = parser.ReadValue();
      if (auto* layer = get_layer(lname); layer && v.list_val.size() >= 2) {
        layer->base_ox = v.list_val[0].int_val;
        layer->base_oy = v.list_val[1].int_val;
      }
    } else if (cmd == "LayerSetCharWidths") {
      const std::string lname = parser.ReadIdent();
      const FontVal chars = parser.ReadValue();
      const FontVal widths = parser.ReadValue();
      if (auto* layer = get_layer(lname)) {
        const size_t n = std::min(chars.list_val.size(), widths.list_val.size());
        for (size_t i = 0; i < n; ++i) {
          if (!chars.list_val[i].str_val.empty()) {
            const uint32_t cp = chars.list_val[i].str_val[0];
            layer->glyphs[cp].advance = widths.list_val[i].int_val;
          }
        }
      }
    } else if (cmd == "LayerSetImageMap") {
      const std::string lname = parser.ReadIdent();
      const FontVal chars = parser.ReadValue();
      const FontVal rects = parser.ReadValue();
      if (auto* layer = get_layer(lname)) {
        const size_t n = std::min(chars.list_val.size(), rects.list_val.size());
        for (size_t i = 0; i < n; ++i) {
          if (!chars.list_val[i].str_val.empty() && rects.list_val[i].list_val.size() >= 4) {
            const uint32_t cp = chars.list_val[i].str_val[0];
            auto& g = layer->glyphs[cp];
            g.x = rects.list_val[i].list_val[0].int_val;
            g.y = rects.list_val[i].list_val[1].int_val;
            g.w = rects.list_val[i].list_val[2].int_val;
            g.h = rects.list_val[i].list_val[3].int_val;
            g.has_rect = (g.w > 0 && g.h > 0);
          }
        }
      }
    } else if (cmd == "LayerSetCharOffsets") {
      const std::string lname = parser.ReadIdent();
      const FontVal chars = parser.ReadValue();
      const FontVal offs = parser.ReadValue();
      if (auto* layer = get_layer(lname)) {
        const size_t n = std::min(chars.list_val.size(), offs.list_val.size());
        for (size_t i = 0; i < n; ++i) {
          if (!chars.list_val[i].str_val.empty() && offs.list_val[i].list_val.size() >= 2) {
            const uint32_t cp = chars.list_val[i].str_val[0];
            auto& g = layer->glyphs[cp];
            g.ox = offs.list_val[i].list_val[0].int_val;
            g.oy = offs.list_val[i].list_val[1].int_val;
          }
        }
      }
    } else if (cmd == "LayerSetKerningPairs") {
      const std::string lname = parser.ReadIdent();
      const FontVal pairs = parser.ReadValue();
      const FontVal vals = parser.ReadValue();
      if (auto* layer = get_layer(lname)) {
        const size_t n = std::min(pairs.list_val.size(), vals.list_val.size());
        for (size_t i = 0; i < n; ++i) {
          const auto& p = pairs.list_val[i].str_val;
          if (p.size() >= 2) {
            const uint64_t key = (uint64_t(p[0]) << 32) | uint64_t(p[1]);
            layer->kerning[key] = vals.list_val[i].int_val;
          }
        }
      }
    } else if (cmd == "SetDefaultPointSize") {
      const FontVal v = parser.ReadValue();
      if (v.int_val > 0) default_point_size_ = v.int_val;
    }
    parser.SkipToSemicolon();
  }

  // Drop layers whose texture couldn't be resolved.
  layers_.erase(
      std::remove_if(layers_.begin(), layers_.end(),
                     [](const Layer& l) { return l.tex == nullptr; }),
      layers_.end());
  if (!layers_.empty()) {
    REXLOG_INFO("PvZ UI: loaded game font '{}' from '{}' ({} layer(s))",
                base, loaded_path, layers_.size());
  }
  return !layers_.empty();
}

const PvzBitmapFont::Layer* PvzBitmapFont::PrimaryLayer() const {
  if (layers_.empty()) return nullptr;
  for (const auto& l : layers_) {
    if (l.name == "Main") return &l;
  }
  return &layers_.back();
}

int PvzBitmapFont::KerningFor(const Layer& layer, uint32_t a, uint32_t b) const {
  const uint64_t key = (uint64_t(a) << 32) | uint64_t(b);
  auto it = layer.kerning.find(key);
  return (it != layer.kerning.end()) ? it->second : 0;
}

float PvzBitmapFont::LineHeight(float scale) const {
  const auto* p = PrimaryLayer();
  if (!p) return 18.0f * scale;
  int h = p->ascent + p->ascent_padding + 4 + p->line_spacing_offset;
  if (auto it = p->glyphs.find('A'); it != p->glyphs.end() && it->second.h > 0) {
    h = std::max(h, it->second.h + p->line_spacing_offset);
  }
  return static_cast<float>(std::max(h, 12)) * scale;
}

float PvzBitmapFont::MeasureWidth(std::string_view utf8_text, float scale) const {
  const auto* p = PrimaryLayer();
  if (!p) return 0.0f;
  const auto cps = DecodeUtf8(utf8_text);
  float w = 0.0f;
  for (size_t i = 0; i < cps.size(); ++i) {
    const uint32_t cp = cps[i];
    auto it = p->glyphs.find(cp);
    if (it == p->glyphs.end() && cp >= 'a' && cp <= 'z') {
      it = p->glyphs.find(cp - 'a' + 'A');
    }
    if (it != p->glyphs.end()) {
      int adv = it->second.advance;
      if (adv == 0 && it->second.has_rect) adv = it->second.w;
      w += static_cast<float>(adv) * scale;
    } else if (ImFont* fallback = ImGui::GetFont()) {
      const std::string one = EncodeUtf8Single(cp);
      w += fallback->CalcTextSizeA(LineHeight(scale) * 0.78f, FLT_MAX, 0.0f, one.c_str()).x;
    }
    if (i + 1 < cps.size()) {
      w += static_cast<float>(KerningFor(*p, cp, cps[i + 1])) * scale;
    }
  }
  return w;
}

void PvzBitmapFont::DrawText(ImDrawList* dl,
                             ImVec2 pos,
                             std::string_view utf8_text,
                             ImU32 color,
                             float scale) const {
  if (!dl || layers_.empty() || utf8_text.empty()) return;
  const auto cps = DecodeUtf8(utf8_text);
  const auto* primary = PrimaryLayer();
  if (!primary) return;

  for (const auto& layer : layers_) {
    if (!layer.tex || layer.tex->width == 0 || layer.tex->height == 0) continue;
    const float inv_w = 1.0f / static_cast<float>(layer.tex->width);
    const float inv_h = 1.0f / static_cast<float>(layer.tex->height);
    const auto tex_id = reinterpret_cast<ImTextureID>(layer.tex);
    const bool is_primary = (&layer == primary);

    float pen_x = pos.x;
    for (size_t i = 0; i < cps.size(); ++i) {
      const uint32_t cp = cps[i];
      auto it = layer.glyphs.find(cp);
      if (it == layer.glyphs.end() && cp >= 'a' && cp <= 'z') {
        it = layer.glyphs.find(cp - 'a' + 'A');
      }
      if (it != layer.glyphs.end()) {
        const auto& g = it->second;
        if (g.has_rect) {
          const float gx0 = pen_x + static_cast<float>(g.ox + layer.base_ox) * scale;
          const float gy0 = pos.y + static_cast<float>(g.oy + layer.base_oy) * scale;
          const float gx1 = gx0 + static_cast<float>(g.w) * scale;
          const float gy1 = gy0 + static_cast<float>(g.h) * scale;
          const ImVec2 uv0(static_cast<float>(g.x) * inv_w,
                           static_cast<float>(g.y) * inv_h);
          const ImVec2 uv1(static_cast<float>(g.x + g.w) * inv_w,
                           static_cast<float>(g.y + g.h) * inv_h);
          dl->AddImage(tex_id, ImVec2(gx0, gy0), ImVec2(gx1, gy1), uv0, uv1, color);
        }
        int adv = g.advance;
        if (adv == 0 && g.has_rect) adv = g.w;
        pen_x += static_cast<float>(adv) * scale;
      } else if (ImFont* fallback = ImGui::GetFont()) {
        // Fallback only for missing scripts (e.g. CJK in Japanese locale).
        const std::string one = EncodeUtf8Single(cp);
        const float fsz = LineHeight(scale) * 0.78f;
        if (is_primary) {
          dl->AddText(fallback, fsz, ImVec2(pen_x, pos.y + 1.0f * scale), color, one.c_str());
        }
        pen_x += fallback->CalcTextSizeA(fsz, FLT_MAX, 0.0f, one.c_str()).x;
      }
      if (i + 1 < cps.size()) {
        pen_x += static_cast<float>(KerningFor(layer, cp, cps[i + 1])) * scale;
      }
    }
  }
}

void PvzBitmapFont::DrawTextWrapped(ImDrawList* dl,
                                    ImVec2 pos,
                                    float max_width,
                                    std::string_view utf8_text,
                                    ImU32 color,
                                    float scale,
                                    int max_lines) const {
  if (!dl || layers_.empty() || utf8_text.empty() || max_lines <= 0) return;
  const float line_h = LineHeight(scale);
  float y = pos.y;
  int line_count = 0;

  // Split into whitespace-delimited words and wrap greedily.
  size_t i = 0;
  std::string current;
  while (i < utf8_text.size() && line_count < max_lines) {
    while (i < utf8_text.size() && utf8_text[i] == ' ') ++i;
    if (i >= utf8_text.size()) break;
    size_t start = i;
    while (i < utf8_text.size() && utf8_text[i] != ' ' && utf8_text[i] != '\n') ++i;
    const std::string word(utf8_text.substr(start, i - start));
    const std::string candidate = current.empty() ? word : (current + " " + word);
    if (!current.empty() && MeasureWidth(candidate, scale) > max_width) {
      DrawText(dl, ImVec2(pos.x, y), current, color, scale);
      y += line_h;
      ++line_count;
      current = word;
    } else {
      current = candidate;
    }
    if (i < utf8_text.size() && utf8_text[i] == '\n') {
      if (line_count < max_lines) {
        DrawText(dl, ImVec2(pos.x, y), current, color, scale);
        y += line_h;
        ++line_count;
      }
      current.clear();
      ++i;
    }
  }
  if (!current.empty() && line_count < max_lines) {
    DrawText(dl, ImVec2(pos.x, y), current, color, scale);
  }
}

rex::ui::ImmediateTexture* GameUiTextureCache::GetPtx(std::string_view asset_path) {
  return GetImage(asset_path, false);
}

rex::ui::ImmediateTexture* GameUiTextureCache::GetImage(std::string_view asset_path,
                                                        bool alpha_mask_from_luma) {
  if (!immediate_ || asset_path.empty()) return nullptr;
  const std::string cache_key =
      std::string(asset_path) + (alpha_mask_from_luma ? "#alpha" : "");
  if (auto it = cache_.find(cache_key); it != cache_.end()) {
    return it->second.get();
  }
  if (failed_.find(cache_key) != failed_.end()) {
    return nullptr;
  }

  auto& vfs = pvz::io::AssetVfs::Global();
  if (vfs.Paks().ArchiveCount() == 0) {
    return nullptr;
  }

  auto raw = vfs.ReadFileBytes(asset_path, true);
  if (!raw || raw->empty()) {
    failed_[cache_key] = true;
    return nullptr;
  }

  uint32_t w = 0;
  uint32_t h = 0;
  std::vector<uint8_t> rgba;
  const bool is_ptx = asset_path.size() >= 4 &&
                      (asset_path.ends_with(".ptx") || asset_path.ends_with(".PTX"));
  const bool is_gif = asset_path.size() >= 4 &&
                      (asset_path.ends_with(".gif") || asset_path.ends_with(".GIF"));
  if (is_ptx) {
    if (!DecodePvzPtxToRgba8(*raw, w, h, rgba)) {
      REXLOG_WARN("PvZ UI: failed to decode PTX '{}'", asset_path);
      failed_[cache_key] = true;
      return nullptr;
    }
  } else if (is_gif) {
    if (!DecodeGifToRgba8(*raw, w, h, rgba)) {
      REXLOG_WARN("PvZ UI: failed to decode GIF '{}'", asset_path);
      failed_[cache_key] = true;
      return nullptr;
    }
  } else {
    int iw = 0, ih = 0;
    rgba = rex::ui::DecodeImageRGBA(raw->data(), raw->size(), iw, ih);
    if (rgba.empty() || iw <= 0 || ih <= 0) {
      REXLOG_WARN("PvZ UI: failed to decode image '{}'", asset_path);
      failed_[cache_key] = true;
      return nullptr;
    }
    w = static_cast<uint32_t>(iw);
    h = static_cast<uint32_t>(ih);
  }

  if (alpha_mask_from_luma) {
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
      const uint8_t luma = rgba[i];  // Grayscale alpha mask: white RGB, luma -> alpha.
      rgba[i + 0] = 255;
      rgba[i + 1] = 255;
      rgba[i + 2] = 255;
      rgba[i + 3] = luma;
    }
  }

  auto tex = immediate_->CreateTexture(w, h, rex::ui::ImmediateTextureFilter::kLinear, false,
                                       rgba.data());
  if (!tex) {
    failed_[cache_key] = true;
    return nullptr;
  }
  auto* ptr = tex.get();
  cache_.emplace(cache_key, std::move(tex));
  REXLOG_INFO("PvZ UI: loaded game image '{}' ({}x{})", asset_path, w, h);

  // Measure exact sub-regions of `almanac_plantcard.ptx` directly from its
  // decoded pixels so Xbox/PC layout differences never misalign UVs.
  if (asset_path == "images/almanac_plantcard.ptx" && !almanac_metrics_.valid && w >= 64 && h >= 64) {
    uint32_t cut_x0 = w, cut_x1 = 0, cut_y0 = h, cut_y1 = 0;
    uint32_t par_x0 = w, par_x1 = 0, par_y0 = h, par_y1 = 0;
    for (uint32_t y = 16; y < h - 16; ++y) {
      for (uint32_t x = 16; x < w - 16; ++x) {
        const uint8_t* p = rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4u;
        if (y < h * 65u / 100u && p[3] < 40u) {
          cut_x0 = std::min(cut_x0, x);
          cut_x1 = std::max(cut_x1, x);
          cut_y0 = std::min(cut_y0, y);
          cut_y1 = std::max(cut_y1, y);
        } else if (y > h * 35u / 100u && p[3] > 200u &&
                   p[0] > 215u && p[1] > 170u && p[2] > 115u) {
          par_x0 = std::min(par_x0, x);
          par_x1 = std::max(par_x1, x);
          par_y0 = std::min(par_y0, y);
          par_y1 = std::max(par_y1, y);
        }
      }
    }
    if (cut_x1 > cut_x0 + 20 && cut_y1 > cut_y0 + 20 &&
        par_x1 > par_x0 + 20 && par_y1 > par_y0 + 20) {
      const float fw = static_cast<float>(w);
      const float fh = static_cast<float>(h);
      const uint32_t pad_cut = 10u;
      const uint32_t pad_par = 5u;
      const uint32_t clay_y0 = std::min(par_y0, cut_y1 + 14u);
      const uint32_t clay_y1 = (par_y0 > 8u) ? (par_y0 - 8u) : par_y0;
      almanac_metrics_.cutout_uv0 = ImVec2(float(cut_x0 > pad_cut ? cut_x0 - pad_cut : 0) / fw,
                                           float(cut_y0 > pad_cut ? cut_y0 - pad_cut : 0) / fh);
      almanac_metrics_.cutout_uv1 = ImVec2(float(std::min(w, cut_x1 + pad_cut + 1u)) / fw,
                                           float(std::min(h, cut_y1 + pad_cut + 1u)) / fh);
      almanac_metrics_.cutout_border_px = float(pad_cut + 2u);
      almanac_metrics_.parchment_uv0 = ImVec2(float(par_x0 > pad_par ? par_x0 - pad_par : 0) / fw,
                                              float(par_y0 > pad_par ? par_y0 - pad_par : 0) / fh);
      almanac_metrics_.parchment_uv1 = ImVec2(float(std::min(w, par_x1 + pad_par + 1u)) / fw,
                                              float(std::min(h, par_y1 + pad_par + 1u)) / fh);
      if (clay_y1 > clay_y0 + 6u) {
        almanac_metrics_.clay_uv0 = ImVec2(float(par_x0) / fw, float(clay_y0) / fh);
        almanac_metrics_.clay_uv1 = ImVec2(float(par_x1) / fw, float(clay_y1) / fh);
      } else {
        // Fallback solid terracotta strip from right of cutout if band is narrow.
        almanac_metrics_.clay_uv0 = ImVec2(float(std::min(w - 20u, cut_x1 + 12u)) / fw,
                                           float(cut_y0 + 10u) / fh);
        almanac_metrics_.clay_uv1 = ImVec2(float(w - 18u) / fw,
                                           float(cut_y1 - 10u) / fh);
      }
      almanac_metrics_.valid = true;
      REXLOG_INFO("PvZ UI: Almanac card metrics cutout=[{}..{}, {}..{}] parchment=[{}..{}, {}..{}] clay_y=[{}..{}]",
                  cut_x0, cut_x1, cut_y0, cut_y1, par_x0, par_x1, par_y0, par_y1, clay_y0, clay_y1);
    }
  }
  return ptr;
}

const AlmanacCardMetrics& GameUiTextureCache::GetAlmanacCardMetrics() {
  if (!almanac_metrics_.valid) {
    GetPtx("images/almanac_plantcard.ptx");
  }
  return almanac_metrics_;
}

const PvzBitmapFont* GameUiTextureCache::GetFont(std::string_view font_name) {
  if (!immediate_ || font_name.empty()) return nullptr;
  const std::string key(font_name);
  if (auto it = fonts_.find(key); it != fonts_.end()) {
    return it->second.get();
  }
  if (failed_fonts_.find(key) != failed_fonts_.end()) {
    return nullptr;
  }
  auto& vfs = pvz::io::AssetVfs::Global();
  if (vfs.Paks().ArchiveCount() == 0) return nullptr;

  auto font = std::make_unique<PvzBitmapFont>();
  if (!font->Load(key, *this)) {
    failed_fonts_[key] = true;
    return nullptr;
  }
  const auto* ptr = font.get();
  fonts_.emplace(key, std::move(font));
  return ptr;
}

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
                      ImU32 tint) {
  if (!dl || !tex || tex->width == 0 || tex->height == 0) return;
  const float tw = static_cast<float>(tex->width);
  const float th = static_cast<float>(tex->height);
  const float sub_w = (uv1.x - uv0.x) * tw;
  const float sub_h = (uv1.y - uv0.y) * th;
  if (sub_w <= 1.0f || sub_h <= 1.0f) return;

  const float sl = std::clamp(src_left, 0.0f, sub_w * 0.45f);
  const float sr = std::clamp(src_right, 0.0f, sub_w * 0.45f);
  const float st = std::clamp(src_top, 0.0f, sub_h * 0.45f);
  const float sb = std::clamp(src_bottom, 0.0f, sub_h * 0.45f);

  const float dw = p1.x - p0.x;
  const float dh = p1.y - p0.y;
  const float dl_px = std::min(sl * border_scale, dw * 0.45f);
  const float dr_px = std::min(sr * border_scale, dw * 0.45f);
  const float dt_px = std::min(st * border_scale, dh * 0.45f);
  const float db_px = std::min(sb * border_scale, dh * 0.45f);

  const float xs[4] = {p0.x, p0.x + dl_px, p1.x - dr_px, p1.x};
  const float ys[4] = {p0.y, p0.y + dt_px, p1.y - db_px, p1.y};
  const float us[4] = {uv0.x, uv0.x + sl / tw, uv1.x - sr / tw, uv1.x};
  const float vs[4] = {uv0.y, uv0.y + st / th, uv1.y - sb / th, uv1.y};

  const auto tid = reinterpret_cast<ImTextureID>(tex);
  for (int row = 0; row < 3; ++row) {
    if (ys[row + 1] <= ys[row]) continue;
    for (int col = 0; col < 3; ++col) {
      if (xs[col + 1] <= xs[col]) continue;
      dl->AddImage(tid, ImVec2(xs[col], ys[row]), ImVec2(xs[col + 1], ys[row + 1]),
                   ImVec2(us[col], vs[row]), ImVec2(us[col + 1], vs[row + 1]), tint);
    }
  }
}

void DrawNineSlice(ImDrawList* dl,
                   rex::ui::ImmediateTexture* tex,
                   ImVec2 p0,
                   ImVec2 p1,
                   float src_left,
                   float src_top,
                   float src_right,
                   float src_bottom,
                   float border_scale,
                   ImU32 tint) {
  DrawSubNineSlice(dl, tex, p0, p1, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                   src_left, src_top, src_right, src_bottom, border_scale, tint);
}

bool DrawPvzStoneButton(ImDrawList* dl,
                        GameUiTextureCache& assets,
                        ImVec2 p0,
                        ImVec2 p1,
                        std::string_view label,
                        float text_scale,
                        bool hovered,
                        bool pressed,
                        ImU32 tint) {
  if (!dl) return false;
  auto* left = assets.GetPtx(pressed ? "images/button_down_left.ptx" : "images/button_left.ptx");
  auto* mid = assets.GetPtx(pressed ? "images/button_down_middle.ptx" : "images/button_middle.ptx");
  auto* right = assets.GetPtx(pressed ? "images/button_down_right.ptx" : "images/button_right.ptx");
  if (!left || !mid || !right) {
    left = assets.GetPtx("images/button_left.ptx");
    mid = assets.GetPtx("images/button_middle.ptx");
    right = assets.GetPtx("images/button_right.ptx");
  }
  const float h = p1.y - p0.y;
  const float w = p1.x - p0.x;
  if (left && mid && right && left->height > 0 && right->height > 0) {
    const float lw = static_cast<float>(left->width) * (h / static_cast<float>(left->height));
    const float rw = static_cast<float>(right->width) * (h / static_cast<float>(right->height));
    const float clw = std::min(lw, w * 0.45f);
    const float crw = std::min(rw, w * 0.45f);
    dl->AddImage(reinterpret_cast<ImTextureID>(left), p0, ImVec2(p0.x + clw, p1.y),
                 ImVec2(0, 0), ImVec2(1, 1), tint);
    if (p1.x - crw > p0.x + clw) {
      dl->AddImage(reinterpret_cast<ImTextureID>(mid), ImVec2(p0.x + clw, p0.y),
                   ImVec2(p1.x - crw, p1.y), ImVec2(0, 0), ImVec2(1, 1), tint);
    }
    dl->AddImage(reinterpret_cast<ImTextureID>(right), ImVec2(p1.x - crw, p0.y), p1,
                 ImVec2(0, 0), ImVec2(1, 1), tint);
  } else {
    // Matching PvZ stone button fallback before main.pak is mounted.
    const float r = std::max(4.0f, h * 0.16f);
    const ImU32 bg_top = pressed ? IM_COL32(62, 66, 88, 255)
                       : hovered ? IM_COL32(108, 114, 148, 255)
                                 : IM_COL32(88, 93, 124, 255);
    const ImU32 bg_bot = pressed ? IM_COL32(44, 48, 66, 255)
                       : hovered ? IM_COL32(72, 77, 106, 255)
                                 : IM_COL32(58, 62, 86, 255);
    dl->AddRectFilled(ImVec2(p0.x + 2.0f, p0.y + 3.0f), ImVec2(p1.x + 2.0f, p1.y + 3.0f),
                      IM_COL32(8, 10, 16, 160), r);
    dl->AddRectFilledMultiColor(p0, p1, bg_top, bg_top, bg_bot, bg_bot);
    dl->AddRect(p0, p1, IM_COL32(18, 20, 30, 255), r, 0, 2.0f);
    dl->AddRect(ImVec2(p0.x + 2.0f, p0.y + 2.0f), ImVec2(p1.x - 2.0f, p1.y - 2.0f),
                hovered ? IM_COL32(146, 154, 192, 220) : IM_COL32(124, 130, 164, 180), r - 1.5f, 0, 1.5f);
  }
  const ImU32 text_col = hovered ? IM_COL32(130, 255, 90, 255) : IM_COL32(36, 224, 48, 255);
  if (const auto* font = assets.GetFont("DwarvenTodcraft18")) {
    const float tw = font->MeasureWidth(label, text_scale);
    const float th = font->LineHeight(text_scale);
    const float tx = p0.x + (w - tw) * 0.5f + (pressed ? 1.0f : 0.0f);
    const float ty = p0.y + (h - th) * 0.5f + (pressed ? 1.5f : 0.0f);
    font->DrawText(dl, ImVec2(tx + 1.5f, ty + 1.5f), label, IM_COL32(10, 20, 8, 220), text_scale);
    font->DrawText(dl, ImVec2(tx, ty), label, text_col, text_scale);
  } else if (ImFont* fallback = ImGui::GetFont()) {
    const float fsz = 16.0f * text_scale;
    const std::string s(label);
    const ImVec2 sz = fallback->CalcTextSizeA(fsz, FLT_MAX, 0.0f, s.c_str());
    const float tx = p0.x + (w - sz.x) * 0.5f + (pressed ? 1.0f : 0.0f);
    const float ty = p0.y + (h - sz.y) * 0.5f + (pressed ? 1.5f : 0.0f);
    dl->AddText(fallback, fsz, ImVec2(tx + 1.5f, ty + 1.5f), IM_COL32(10, 20, 8, 220), s.c_str());
    dl->AddText(fallback, fsz, ImVec2(tx, ty), text_col, s.c_str());
  }
  return false;
}

void DrawPvzLawnDialogFrame(ImDrawList* dl,
                            GameUiTextureCache& assets,
                            ImVec2 p0,
                            ImVec2 p1,
                            float scale,
                            std::string_view title,
                            bool big_bottom) {
  if (!dl) return;
  auto* tl = assets.GetPtx("images/dialog_topleft.ptx");
  auto* tm = assets.GetPtx("images/dialog_topmiddle.ptx");
  auto* tr = assets.GetPtx("images/dialog_topright.ptx");
  auto* cl = assets.GetPtx("images/dialog_centerleft.ptx");
  auto* cm = assets.GetPtx("images/dialog_centermiddle.ptx");
  auto* cr = assets.GetPtx("images/dialog_centerright.ptx");
  auto* bl = assets.GetPtx(big_bottom ? "images/dialog_bigbottomleft.ptx" : "images/dialog_bottomleft.ptx");
  auto* bm = assets.GetPtx(big_bottom ? "images/dialog_bigbottommiddle.ptx" : "images/dialog_bottommiddle.ptx");
  auto* br = assets.GetPtx(big_bottom ? "images/dialog_bigbottomright.ptx" : "images/dialog_bottomright.ptx");
  auto* hdr = assets.GetPtx("images/dialog_header.ptx");

  const float w = p1.x - p0.x;
  const float h = p1.y - p0.y;
  const ImU32 white = IM_COL32(255, 255, 255, 255);

  if (tl && tm && tr && cl && cm && cr && bl && bm && br) {
    const float s = 0.85f * scale;
    const float lw = std::min(static_cast<float>(tl->width) * s, w * 0.4f);
    const float rw = std::min(static_cast<float>(tr->width) * s, w * 0.4f);
    const float th = std::min(static_cast<float>(tl->height) * s, h * 0.35f);
    const float bh = std::min(static_cast<float>(bl->height) * s, h * 0.35f);

    const float x0 = p0.x, x1 = p0.x + lw, x2 = p1.x - rw, x3 = p1.x;
    const float y0 = p0.y, y1 = p0.y + th, y2 = p1.y - bh, y3 = p1.y;

    dl->AddImage(reinterpret_cast<ImTextureID>(tl), ImVec2(x0, y0), ImVec2(x1, y1), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(tm), ImVec2(x1, y0), ImVec2(x2, y1), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(tr), ImVec2(x2, y0), ImVec2(x3, y1), ImVec2(0, 0), ImVec2(1, 1), white);

    dl->AddImage(reinterpret_cast<ImTextureID>(cl), ImVec2(x0, y1), ImVec2(x1, y2), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(cm), ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(cr), ImVec2(x2, y1), ImVec2(x3, y2), ImVec2(0, 0), ImVec2(1, 1), white);

    dl->AddImage(reinterpret_cast<ImTextureID>(bl), ImVec2(x0, y2), ImVec2(x1, y3), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(bm), ImVec2(x1, y2), ImVec2(x2, y3), ImVec2(0, 0), ImVec2(1, 1), white);
    dl->AddImage(reinterpret_cast<ImTextureID>(br), ImVec2(x2, y2), ImVec2(x3, y3), ImVec2(0, 0), ImVec2(1, 1), white);

    if (hdr && hdr->width > 0 && hdr->height > 0) {
      const float hw = static_cast<float>(hdr->width) * s;
      const float hh = static_cast<float>(hdr->height) * s;
      const float hx0 = p0.x + (w - hw) * 0.5f;
      const float hy0 = p0.y - hh * 0.62f;
      dl->AddImage(reinterpret_cast<ImTextureID>(hdr), ImVec2(hx0, hy0), ImVec2(hx0 + hw, hy0 + hh),
                   ImVec2(0, 0), ImVec2(1, 1), white);
    }
  } else {
    // Matching PvZ dark slate tombstone frame before main.pak is mounted.
    const float r = 14.0f * scale;
    const float rim = 22.0f * scale;
    dl->AddRectFilled(ImVec2(p0.x + 6.0f * scale, p0.y + 8.0f * scale),
                      ImVec2(p1.x + 6.0f * scale, p1.y + 8.0f * scale),
                      IM_COL32(6, 8, 14, 175), r + 2.0f * scale);
    // Stone arch crest at top center.
    const float arch_w = std::min(190.0f * scale, w * 0.42f);
    const float arch_h = 34.0f * scale;
    const ImVec2 ap0(p0.x + (w - arch_w) * 0.5f, p0.y - arch_h * 0.55f);
    const ImVec2 ap1(ap0.x + arch_w, p0.y + arch_h * 0.55f);
    dl->AddRectFilled(ap0, ap1, IM_COL32(102, 108, 142, 255), arch_h * 0.5f);
    dl->AddRect(ap0, ap1, IM_COL32(18, 20, 32, 255), arch_h * 0.5f, 0, 2.5f * scale);

    // Outer beveled slate stone slab.
    dl->AddRectFilled(p0, p1, IM_COL32(94, 100, 134, 255), r);
    dl->AddRect(p0, p1, IM_COL32(18, 20, 32, 255), r, 0, 2.5f * scale);
    dl->AddRect(ImVec2(p0.x + 3.0f * scale, p0.y + 3.0f * scale),
                ImVec2(p1.x - 3.0f * scale, p1.y - 3.0f * scale),
                IM_COL32(138, 145, 184, 210), r - 2.0f * scale, 0, 2.0f * scale);

    // Recessed dark charcoal interior cavity.
    const ImVec2 in0(p0.x + rim, p0.y + rim);
    const ImVec2 in1(p1.x - rim, p1.y - (big_bottom ? rim * 2.9f : rim));
    dl->AddRectFilled(in0, in1, IM_COL32(31, 34, 52, 255), 8.0f * scale);
    dl->AddRect(in0, in1, IM_COL32(16, 18, 28, 255), 8.0f * scale, 0, 2.0f * scale);
  }

  if (!title.empty()) {
    const float ty = p0.y + 34.0f * scale;
    const ImU32 gold = IM_COL32(236, 198, 96, 255);
    const ImU32 shadow = IM_COL32(12, 10, 18, 230);
    if (const auto* font = assets.GetFont("DwarvenTodcraft24")) {
      const float fs = 0.88f * scale;
      const float tw = font->MeasureWidth(title, fs);
      const float tx = p0.x + (w - tw) * 0.5f;
      font->DrawText(dl, ImVec2(tx + 2.0f * scale, ty + 2.0f * scale), title, shadow, fs);
      font->DrawText(dl, ImVec2(tx, ty), title, gold, fs);
    } else if (const auto* font18 = assets.GetFont("DwarvenTodcraft18")) {
      const float fs = 1.08f * scale;
      const float tw = font18->MeasureWidth(title, fs);
      const float tx = p0.x + (w - tw) * 0.5f;
      font18->DrawText(dl, ImVec2(tx + 2.0f * scale, ty + 2.0f * scale), title, shadow, fs);
      font18->DrawText(dl, ImVec2(tx, ty), title, gold, fs);
    } else if (ImFont* fallback = ImGui::GetFont()) {
      const float fsz = 22.0f * scale;
      const std::string s(title);
      const ImVec2 sz = fallback->CalcTextSizeA(fsz, FLT_MAX, 0.0f, s.c_str());
      const float tx = p0.x + (w - sz.x) * 0.5f;
      dl->AddText(fallback, fsz, ImVec2(tx + 2.0f * scale, ty + 2.0f * scale), shadow, s.c_str());
      dl->AddText(fallback, fsz, ImVec2(tx, ty), gold, s.c_str());
    }
  }
}

void DrawPvzBodyText(ImDrawList* dl,
                     GameUiTextureCache& assets,
                     ImVec2 pos,
                     float max_width,
                     std::string_view utf8_text,
                     ImU32 color,
                     float scale,
                     int max_lines) {
  if (!dl || utf8_text.empty()) return;
  if (const auto* font = assets.GetFont("BrianneTod16")) {
    font->DrawTextWrapped(dl, pos, max_width, utf8_text, color, scale, max_lines);
  } else if (ImFont* fallback = ImGui::GetFont()) {
    const std::string s(utf8_text);
    dl->AddText(fallback, 16.5f * scale, pos, color, s.c_str(), s.c_str() + s.size(), max_width);
  }
}

}  // namespace pvz::ui
