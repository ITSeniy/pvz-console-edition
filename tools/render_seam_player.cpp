#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ============================================================================
// Transparent String Hash & Minimal Streaming JSON Parser
// ============================================================================

struct StringHash {
  using is_transparent = void;
  size_t operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
  }
  size_t operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
  }
};

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::unordered_map<std::string, JsonValue, StringHash, std::equal_to<>>;

struct JsonValue {
  using Storage = std::variant<std::nullptr_t, bool, int64_t, double, std::string, JsonArray, JsonObject>;
  Storage data = nullptr;

  bool IsNull() const { return std::holds_alternative<std::nullptr_t>(data); }
  bool IsString() const { return std::holds_alternative<std::string>(data); }
  bool IsArray() const { return std::holds_alternative<JsonArray>(data); }
  bool IsObject() const { return std::holds_alternative<JsonObject>(data); }

  std::string_view AsStringView() const {
    if (const auto* s = std::get_if<std::string>(&data)) return *s;
    return {};
  }
  std::string AsString(std::string_view def = {}) const {
    if (const auto* s = std::get_if<std::string>(&data)) return *s;
    return std::string(def);
  }
  int64_t AsInt(int64_t def = 0) const {
    if (const auto* i = std::get_if<int64_t>(&data)) return *i;
    if (const auto* d = std::get_if<double>(&data)) return static_cast<int64_t>(*d);
    if (const auto* b = std::get_if<bool>(&data)) return *b ? 1 : 0;
    return def;
  }
  uint64_t AsUInt64(uint64_t def = 0) const {
    if (const auto* i = std::get_if<int64_t>(&data)) return static_cast<uint64_t>(*i);
    if (const auto* d = std::get_if<double>(&data)) return static_cast<uint64_t>(*d);
    return def;
  }
  uint32_t AsUInt32(uint32_t def = 0) const { return static_cast<uint32_t>(AsUInt64(def)); }
  const JsonArray& AsArray() const {
    static const JsonArray kEmpty;
    if (const auto* a = std::get_if<JsonArray>(&data)) return *a;
    return kEmpty;
  }
  const JsonValue* Get(std::string_view key) const {
    const auto* o = std::get_if<JsonObject>(&data);
    if (!o) return nullptr;
    auto it = o->find(key);
    return it == o->end() ? nullptr : &it->second;
  }
  std::string_view GetStringView(std::string_view key, std::string_view def = {}) const {
    const auto* v = Get(key);
    return v && v->IsString() ? v->AsStringView() : def;
  }
  std::string GetString(std::string_view key, std::string_view def = {}) const {
    const auto* v = Get(key);
    return v ? v->AsString(def) : std::string(def);
  }
  int64_t GetInt(std::string_view key, int64_t def = 0) const {
    const auto* v = Get(key);
    return v ? v->AsInt(def) : def;
  }
  uint64_t GetUInt64(std::string_view key, uint64_t def = 0) const {
    const auto* v = Get(key);
    return v ? v->AsUInt64(def) : def;
  }
  uint32_t GetUInt32(std::string_view key, uint32_t def = 0) const {
    const auto* v = Get(key);
    return v ? v->AsUInt32(def) : def;
  }
};

class JsonParser {
 public:
  explicit JsonParser(std::string_view src) : src_(src) {}

  JsonValue Parse() {
    SkipWs();
    JsonValue val = ParseValue();
    SkipWs();
    if (pos_ != src_.size()) {
      throw std::runtime_error("Trailing characters in JSON");
    }
    return val;
  }

 private:
  void SkipWs() {
    while (pos_ < src_.size()) {
      char c = src_[pos_];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
      else break;
    }
  }
  char Peek() const {
    if (pos_ >= src_.size()) throw std::runtime_error("Unexpected end of JSON");
    return src_[pos_];
  }
  char Consume() {
    char c = Peek();
    ++pos_;
    return c;
  }
  void Expect(std::string_view lit) {
    if (src_.substr(pos_, lit.size()) != lit) {
      throw std::runtime_error(std::string("Expected ") + std::string(lit));
    }
    pos_ += lit.size();
  }

  JsonValue ParseValue() {
    SkipWs();
    char c = Peek();
    if (c == '{') return ParseObject();
    if (c == '[') return ParseArray();
    if (c == '"') return JsonValue{ParseString()};
    if (c == 't') { Expect("true"); return JsonValue{true}; }
    if (c == 'f') { Expect("false"); return JsonValue{false}; }
    if (c == 'n') { Expect("null"); return JsonValue{nullptr}; }
    if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber();
    throw std::runtime_error(std::string("Unexpected JSON token: ") + c);
  }

  std::string ParseString() {
    if (Consume() != '"') throw std::runtime_error("Expected '\"'");
    const size_t start = pos_;
    while (pos_ < src_.size()) {
      char c = src_[pos_];
      if (c == '"') {
        std::string s(src_.substr(start, pos_ - start));
        ++pos_;
        return s;
      }
      if (c == '\\') break;
      ++pos_;
    }
    std::string out(src_.substr(start, pos_ - start));
    while (pos_ < src_.size()) {
      char c = Consume();
      if (c == '"') return out;
      if (c == '\\') {
        char e = Consume();
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            if (pos_ + 4 > src_.size()) throw std::runtime_error("Invalid \\u escape");
            uint32_t cp = 0;
            for (int i = 0; i < 4; ++i) {
              char h = Consume();
              cp <<= 4;
              if (h >= '0' && h <= '9') cp |= uint32_t(h - '0');
              else if (h >= 'a' && h <= 'f') cp |= uint32_t(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F') cp |= uint32_t(h - 'A' + 10);
              else throw std::runtime_error("Invalid hex in \\u");
            }
            if (cp < 0x80) out.push_back(static_cast<char>(cp));
            else if (cp < 0x800) {
              out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
              out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
              out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
              out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
              out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
            break;
          }
          default:
            throw std::runtime_error("Unsupported string escape");
        }
      } else {
        out.push_back(c);
      }
    }
    throw std::runtime_error("Unterminated string");
  }

  JsonValue ParseNumber() {
    const size_t start = pos_;
    const bool neg = (src_[pos_] == '-');
    if (neg) ++pos_;
    bool is_float = false;
    uint64_t int_acc = 0;
    while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
      int_acc = int_acc * 10u + static_cast<uint64_t>(src_[pos_] - '0');
      ++pos_;
    }
    if (pos_ < src_.size() && src_[pos_] == '.') {
      is_float = true;
      ++pos_;
      while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
    }
    if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
      is_float = true;
      ++pos_;
      if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
      while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
    }
    if (!is_float) {
      if (neg) {
        std::string tok(src_.substr(start, pos_ - start));
        return JsonValue{static_cast<int64_t>(std::stoll(tok))};
      }
      return JsonValue{static_cast<int64_t>(int_acc)};
    }
    std::string token(src_.substr(start, pos_ - start));
    return JsonValue{std::stod(token)};
  }

  JsonValue ParseArray() {
    Consume();
    JsonArray arr;
    SkipWs();
    if (Peek() == ']') {
      Consume();
      return JsonValue{std::move(arr)};
    }
    while (true) {
      arr.push_back(ParseValue());
      SkipWs();
      char c = Consume();
      if (c == ']') break;
      if (c != ',') throw std::runtime_error("Expected ',' or ']' in JSON array");
    }
    return JsonValue{std::move(arr)};
  }

  JsonValue ParseObject() {
    Consume();
    JsonObject obj;
    SkipWs();
    if (Peek() == '}') {
      Consume();
      return JsonValue{std::move(obj)};
    }
    while (true) {
      SkipWs();
      std::string key = ParseString();
      SkipWs();
      if (Consume() != ':') throw std::runtime_error("Expected ':' in JSON object");
      obj.emplace(std::move(key), ParseValue());
      SkipWs();
      char c = Consume();
      if (c == '}') break;
      if (c != ',') throw std::runtime_error("Expected ',' or '}' in JSON object");
    }
    return JsonValue{std::move(obj)};
  }

  std::string_view src_;
  size_t pos_ = 0;
};

JsonValue ParseJson(std::string_view line) {
  return JsonParser(line).Parse();
}

// ============================================================================
// Big-Endian & Hex Helpers
// ============================================================================

inline uint32_t ReadBE32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
inline int32_t ReadBES32(const uint8_t* p) {
  return static_cast<int32_t>(ReadBE32(p));
}
inline float ReadBEF32(const uint8_t* p) {
  uint32_t u = ReadBE32(p);
  float f = 0.0f;
  std::memcpy(&f, &u, sizeof(f));
  return f;
}
inline uint16_t ReadLE16(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint32_t ReadLE32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

std::vector<uint8_t> DecodeHex(std::string_view hex) {
  if (hex.size() % 2 != 0) throw std::runtime_error("Odd hex length");
  std::vector<uint8_t> out(hex.size() / 2);
  auto nibble = [](char c) -> uint8_t {
    if (c >= '0' && c <= '9') return uint8_t(c - '0');
    if (c >= 'a' && c <= 'f') return uint8_t(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return uint8_t(c - 'A' + 10);
    throw std::runtime_error("Invalid hex char");
  };
  for (size_t i = 0; i < out.size(); ++i) {
    out[i] = uint8_t((nibble(hex[i * 2]) << 4) | nibble(hex[i * 2 + 1]));
  }
  return out;
}

inline uint8_t FloatToUnorm8(float v) {
  const float clamped = std::clamp(v, 0.0f, 1.0f);
  return static_cast<uint8_t>(std::lround(clamped * 255.0f));
}

// ============================================================================
// Zero-Copy Blob Store (preloads data.bin when <= 1 GiB)
// ============================================================================

struct BlobSpan {
  uint64_t offset = 0;
  uint64_t size = 0;
};

class BlobStore {
 public:
  void Open(const fs::path& trace_path) {
    const fs::path blob_dir(trace_path.string() + ".blobs");
    const fs::path index_path = blob_dir / "index.jsonl";
    const fs::path data_path = blob_dir / "data.bin";
    std::ifstream idx(index_path, std::ios::binary);
    if (!idx) throw std::runtime_error("Missing blob index: " + index_path.string());

    std::string line;
    while (std::getline(idx, line)) {
      if (line.empty()) continue;
      if (line.back() == '\r') line.pop_back();
      auto extract_str = [&](std::string_view key) -> std::string {
        const size_t k = line.find(key);
        if (k == std::string::npos) return {};
        size_t s = line.find('"', k + key.size());
        if (s == std::string::npos) return {};
        ++s;
        size_t e = line.find('"', s);
        return (e == std::string::npos) ? std::string{} : line.substr(s, e - s);
      };
      auto extract_u64 = [&](std::string_view key) -> uint64_t {
        const size_t k = line.find(key);
        return (k == std::string::npos) ? 0 : std::strtoull(line.c_str() + k + key.size(), nullptr, 10);
      };
      std::string sha = extract_str("\"sha256\":");
      BlobSpan span{extract_u64("\"offset\":"), extract_u64("\"size\":")};
      if (!sha.empty()) index_.emplace(std::move(sha), span);
    }

    data_.open(data_path, std::ios::binary | std::ios::ate);
    if (!data_) throw std::runtime_error("Missing blob data: " + data_path.string());
    const auto total_size = static_cast<uint64_t>(data_.tellg());
    data_.seekg(0);
    if (total_size <= uint64_t(1024) * 1024 * 1024) {
      in_memory_.resize(static_cast<size_t>(total_size));
      if (total_size > 0) {
        data_.read(reinterpret_cast<char*>(in_memory_.data()), static_cast<std::streamsize>(total_size));
        if (!data_) throw std::runtime_error("Short preload on blob data: " + data_path.string());
      }
      preloaded_ = true;
    }
  }

  void AddMemoryBlob(const std::string& sha, std::vector<uint8_t> bytes) {
    memory_blobs_[sha] = std::move(bytes);
  }

  std::span<const uint8_t> View(std::string_view sha, std::vector<uint8_t>& scratch) {
    if (auto mit = memory_blobs_.find(sha); mit != memory_blobs_.end()) {
      return mit->second;
    }
    auto it = index_.find(sha);
    if (it == index_.end()) {
      throw std::runtime_error("Unknown blob sha256: " + std::string(sha));
    }
    if (preloaded_) {
      if (it->second.offset + it->second.size > in_memory_.size()) {
        throw std::runtime_error("Out-of-bounds blob sha256: " + std::string(sha));
      }
      return {in_memory_.data() + it->second.offset, static_cast<size_t>(it->second.size)};
    }
    scratch.resize(static_cast<size_t>(it->second.size));
    if (!scratch.empty()) {
      data_.seekg(static_cast<std::streamoff>(it->second.offset));
      data_.read(reinterpret_cast<char*>(scratch.data()), static_cast<std::streamsize>(scratch.size()));
      if (!data_) throw std::runtime_error("Short read on blob sha256: " + std::string(sha));
    }
    return scratch;
  }

 private:
  std::unordered_map<std::string, BlobSpan, StringHash, std::equal_to<>> index_;
  std::unordered_map<std::string, std::vector<uint8_t>, StringHash, std::equal_to<>> memory_blobs_;
  std::vector<uint8_t> in_memory_;
  bool preloaded_ = false;
  std::ifstream data_;
};

// ============================================================================
// Decoded Textures, Render Targets & Xbox 360 Display Gamma PWL LUT
// ============================================================================

struct Float4 {
  float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
};

struct DecodedMip {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<float> rgba;  // width * height * 4 normalized [0..1] (swizzled)
};

struct DecodedTexture {
  std::vector<DecodedMip> mips;
};

struct RenderTarget {
  std::string id;
  std::string role;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t format = 6;
  std::vector<uint8_t> rgba;
  std::vector<float> depth;
};

struct PipelineState {
  std::array<Float4, 256> vs_c{};
  std::array<Float4, 256> ps_c{};
  std::array<uint32_t, 12> gp{};
};

void ApplyEndianSwap(std::vector<uint8_t>& bytes, uint32_t endian) {
  if (endian == 1) {
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) std::swap(bytes[i], bytes[i + 1]);
  } else if (endian == 2) {
    for (size_t i = 0; i + 3 < bytes.size(); i += 4) {
      std::swap(bytes[i + 0], bytes[i + 3]);
      std::swap(bytes[i + 1], bytes[i + 2]);
    }
  } else if (endian == 3) {
    for (size_t i = 0; i + 3 < bytes.size(); i += 4) {
      std::swap(bytes[i + 0], bytes[i + 2]);
      std::swap(bytes[i + 1], bytes[i + 3]);
    }
  }
}

void DecodeRGB565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
  uint8_t r5 = static_cast<uint8_t>((c >> 11) & 0x1F);
  uint8_t g6 = static_cast<uint8_t>((c >> 5) & 0x3F);
  uint8_t b5 = static_cast<uint8_t>(c & 0x1F);
  r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
  g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
  b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}

void DecodeBc1Colors(const uint8_t* blk, bool allow_transparent, bool nvidia_bc_quirk,
                     uint8_t cr[4], uint8_t cg[4], uint8_t cb[4], uint8_t ca[4]) {
  const uint16_t c0 = ReadLE16(blk);
  const uint16_t c1 = ReadLE16(blk + 2);
  DecodeRGB565(c0, cr[0], cg[0], cb[0]);
  DecodeRGB565(c1, cr[1], cg[1], cb[1]);
  ca[0] = ca[1] = ca[2] = 255;

  if (!allow_transparent || c0 > c1) {
    if (nvidia_bc_quirk) {
      // Matches NVIDIA hardware BC1/BC3 decompressor (8-bit RB 43/21, 6-bit G 80.25/256).
      const int r0 = cr[0], r1 = cr[1], b0 = cb[0], b1 = cb[1];
      cr[2] = static_cast<uint8_t>((r0 * 43 + r1 * 21 + 32) >> 6);
      cr[3] = static_cast<uint8_t>((r0 * 21 + r1 * 43 + 32) >> 6);
      cb[2] = static_cast<uint8_t>((b0 * 43 + b1 * 21 + 32) >> 6);
      cb[3] = static_cast<uint8_t>((b0 * 21 + b1 * 43 + 32) >> 6);
      const int ae = cg[0], be = cg[1];
      const int diff = be - ae;
      const int scaled = 80 * diff + (diff >> 2);
      cg[2] = static_cast<uint8_t>(ae + ((128 + scaled) >> 8));
      cg[3] = static_cast<uint8_t>(be + ((128 - scaled) >> 8));
    } else {
      cr[2] = static_cast<uint8_t>((2 * int(cr[0]) + int(cr[1]) + 1) / 3);
      cg[2] = static_cast<uint8_t>((2 * int(cg[0]) + int(cg[1]) + 1) / 3);
      cb[2] = static_cast<uint8_t>((2 * int(cb[0]) + int(cb[1]) + 1) / 3);
      cr[3] = static_cast<uint8_t>((int(cr[0]) + 2 * int(cr[1]) + 1) / 3);
      cg[3] = static_cast<uint8_t>((int(cg[0]) + 2 * int(cg[1]) + 1) / 3);
      cb[3] = static_cast<uint8_t>((int(cb[0]) + 2 * int(cb[1]) + 1) / 3);
    }
    ca[3] = 255;
  } else {
    if (nvidia_bc_quirk) {
      const int r0 = (c0 >> 11) & 31, r1 = (c1 >> 11) & 31;
      const int b0 = c0 & 31, b1 = c1 & 31;
      cr[2] = static_cast<uint8_t>(((r0 + r1) * 33) >> 3);
      cb[2] = static_cast<uint8_t>(((b0 + b1) * 33) >> 3);
      cg[2] = static_cast<uint8_t>((int(cg[0]) + int(cg[1]) + 1) / 2);
    } else {
      cr[2] = static_cast<uint8_t>((int(cr[0]) + int(cr[1])) / 2);
      cg[2] = static_cast<uint8_t>((int(cg[0]) + int(cg[1])) / 2);
      cb[2] = static_cast<uint8_t>((int(cb[0]) + int(cb[1])) / 2);
    }
    cr[3] = cg[3] = cb[3] = 0;
    ca[3] = 0;
  }
}

void ApplySwizzle(float raw[4], uint32_t swizzle, float out[4]) {
  const uint32_t sw = (swizzle >> 1) & 0xFFF;
  for (int i = 0; i < 4; ++i) {
    uint32_t sel = (sw >> (3 * i)) & 7;
    if (sel < 4) out[i] = raw[sel];
    else if (sel == 4) out[i] = 0.0f;
    else out[i] = 1.0f;
  }
}

DecodedMip DecodeLevelPixels(std::span<const uint8_t> raw_span, uint32_t width, uint32_t height,
                             uint32_t format, uint32_t endian, uint32_t swizzle, bool nvidia_bc_quirk) {
  std::vector<uint8_t> raw_bytes(raw_span.begin(), raw_span.end());
  ApplyEndianSwap(raw_bytes, endian);
  DecodedMip mip;
  mip.width = width;
  mip.height = height;
  mip.rgba.resize(size_t(width) * height * 4);

  auto write_px = [&](uint32_t x, uint32_t y, float raw[4]) {
    float swz[4];
    ApplySwizzle(raw, swizzle, swz);
    float* dst = mip.rgba.data() + (size_t(y) * width + x) * 4;
    dst[0] = swz[0]; dst[1] = swz[1]; dst[2] = swz[2]; dst[3] = swz[3];
  };

  if (format == 2 || format == 8 || format == 9) {
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        size_t idx = size_t(y) * width + x;
        float v = idx < raw_bytes.size() ? raw_bytes[idx] / 255.0f : 0.0f;
        float raw[4] = {v, v, v, v};
        write_px(x, y, raw);
      }
    }
    return mip;
  }

  if (format == 3) {
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        size_t off = (size_t(y) * width + x) * 2;
        float raw[4] = {raw_bytes[off] / 255.0f, raw_bytes[off + 1] / 255.0f, 0.0f, 1.0f};
        write_px(x, y, raw);
      }
    }
    return mip;
  }

  if (format == 4 || format == 5 || format == 15) {
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        size_t off = (size_t(y) * width + x) * 2;
        uint16_t v = ReadLE16(raw_bytes.data() + off);
        float raw[4]{};
        if (format == 4) {
          raw[0] = ((v & 0x1F) * 255 / 31) / 255.0f;
          raw[1] = (((v >> 5) & 0x1F) * 255 / 31) / 255.0f;
          raw[2] = (((v >> 10) & 0x1F) * 255 / 31) / 255.0f;
          raw[3] = ((v >> 15) & 1) ? 1.0f : 0.0f;
        } else if (format == 5) {
          raw[0] = ((v & 0x1F) * 255 / 31) / 255.0f;
          raw[1] = (((v >> 5) & 0x3F) * 255 / 63) / 255.0f;
          raw[2] = (((v >> 11) & 0x1F) * 255 / 31) / 255.0f;
          raw[3] = 1.0f;
        } else {
          raw[0] = (v & 0xF) / 15.0f;
          raw[1] = ((v >> 4) & 0xF) / 15.0f;
          raw[2] = ((v >> 8) & 0xF) / 15.0f;
          raw[3] = ((v >> 12) & 0xF) / 15.0f;
        }
        write_px(x, y, raw);
      }
    }
    return mip;
  }

  if (format == 6 || format == 7 || format == 16 || format == 25) {
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        size_t off = (size_t(y) * width + x) * 4;
        float raw[4] = {
            raw_bytes[off + 0] / 255.0f,
            raw_bytes[off + 1] / 255.0f,
            raw_bytes[off + 2] / 255.0f,
            raw_bytes[off + 3] / 255.0f,
        };
        write_px(x, y, raw);
      }
    }
    return mip;
  }

  if (format == 18 || format == 19 || format == 20) {
    const uint32_t bx_count = (width + 3) / 4;
    const uint32_t by_count = (height + 3) / 4;
    const size_t bpb = (format == 18) ? 8 : 16;
    for (uint32_t by = 0; by < by_count; ++by) {
      for (uint32_t bx = 0; bx < bx_count; ++bx) {
        const size_t blk_off = (size_t(by) * bx_count + bx) * bpb;
        if (blk_off + bpb > raw_bytes.size()) throw std::runtime_error("Truncated BC texture blob");
        const uint8_t* blk = raw_bytes.data() + blk_off;
        const uint8_t* color_blk = (format == 18) ? blk : (blk + 8);
        uint8_t cr[4], cg[4], cb[4], ca[4];
        DecodeBc1Colors(color_blk, format == 18, nvidia_bc_quirk, cr, cg, cb, ca);
        const uint32_t color_idx = ReadLE32(color_blk + 4);

        uint8_t alpha_pal[8]{};
        uint64_t alpha_bits = 0;
        if (format == 19) {
          for (int i = 0; i < 8; ++i) alpha_bits |= uint64_t(blk[i]) << (8 * i);
        } else if (format == 20) {
          const uint32_t a0 = blk[0], a1 = blk[1];
          alpha_pal[0] = static_cast<uint8_t>(a0);
          alpha_pal[1] = static_cast<uint8_t>(a1);
          if (a0 > a1) {
            for (int k = 1; k <= 6; ++k) alpha_pal[1 + k] = static_cast<uint8_t>(((7 - k) * a0 + k * a1 + 3) / 7);
          } else {
            for (int k = 1; k <= 4; ++k) alpha_pal[1 + k] = static_cast<uint8_t>(((5 - k) * a0 + k * a1 + 2) / 5);
            alpha_pal[6] = 0;
            alpha_pal[7] = 255;
          }
          for (int i = 0; i < 6; ++i) alpha_bits |= uint64_t(blk[2 + i]) << (8 * i);
        }

        for (uint32_t py = 0; py < 4; ++py) {
          const uint32_t y = by * 4 + py;
          if (y >= height) continue;
          for (uint32_t px = 0; px < 4; ++px) {
            const uint32_t x = bx * 4 + px;
            if (x >= width) continue;
            const uint32_t p = py * 4 + px;
            const uint32_t ci = (color_idx >> (2 * p)) & 3;
            uint8_t a = ca[ci];
            if (format == 19) {
              uint32_t a4 = static_cast<uint32_t>((alpha_bits >> (4 * p)) & 0xF);
              a = static_cast<uint8_t>((a4 << 4) | a4);
            } else if (format == 20) {
              uint32_t ai = static_cast<uint32_t>((alpha_bits >> (3 * p)) & 7);
              a = alpha_pal[ai];
            }
            float raw[4] = {cr[ci] / 255.0f, cg[ci] / 255.0f, cb[ci] / 255.0f, a / 255.0f};
            write_px(x, y, raw);
          }
        }
      }
    }
    return mip;
  }

  throw std::runtime_error("Unsupported texture format in player: " + std::to_string(format));
}

std::array<uint8_t, 256> BuildXbox360DefaultGammaLut() {
  // Mirrors Xbox 360 D3D9 SetGammaRamp default PWL LUT (sub_822B7BF0 + sub_822B7A40) +
  // Xenos Present apply_gamma_pwl.cs.hlsl (128 segments, step 8 in 10-bit).
  auto srgb_to_lin = [](float u) -> float {
    return (u <= 0.04045f) ? (u * 0.0773993805f) : std::pow((u + 0.055f) * 0.94786733f, 2.4f);
  };
  auto lin_to_tv = [](float u) -> float {
    return (u < 0.018f) ? (u * 4.5f) : (1.099f * std::pow(u, 0.45f) - 0.099f);
  };
  std::array<uint16_t, 1024> lut{};
  for (int i = 0; i < 1024; ++i) {
    float v = lin_to_tv(srgb_to_lin(static_cast<float>(i) / 1023.0f));
    int q = static_cast<int>(v * 1023.0f + 0.5f);
    lut[i] = static_cast<uint16_t>(std::clamp(q, 0, 1023));
  }
  struct PwlSeg { uint16_t base; uint16_t delta; };
  std::array<PwlSeg, 128> pwl{};
  for (int seg = 0; seg < 128; ++seg) {
    const int i0 = seg * 8;
    const int i1 = std::min(1023, i0 + 8);
    pwl[seg].base = static_cast<uint16_t>((lut[i0] << 6) & 0xFFC0);
    pwl[seg].delta = static_cast<uint16_t>(((lut[i1] - lut[i0]) << 6) & 0xFFC0);
  }
  std::array<uint8_t, 256> table{};
  for (int k = 0; k < 256; ++k) {
    const int i10 = static_cast<int>((static_cast<float>(k) / 255.0f) * 1023.0f + 0.5f);
    const PwlSeg& s = pwl[i10 >> 3];
    const float out_f = std::min(1.0f, (static_cast<float>(s.base) + static_cast<float>((i10 & 7) * s.delta) * 0.125f) / 65472.0f);
    table[k] = static_cast<uint8_t>(std::clamp(static_cast<int>(out_f * 255.0f + 0.5f), 0, 255));
  }
  return table;
}

// ============================================================================
// Texture Sampling
// ============================================================================

inline int WrapClampCoord(int idx, int dim, uint32_t clamp_mode, bool& is_border) {
  is_border = false;
  if (dim <= 0) return 0;
  switch (clamp_mode) {
    case 0: {
      int m = idx % dim;
      return m < 0 ? m + dim : m;
    }
    case 1: {
      int period = dim * 2;
      int m = idx % period;
      if (m < 0) m += period;
      return m < dim ? m : (period - 1 - m);
    }
    case 3:
    case 5: {
      int m = idx < 0 ? -1 - idx : idx;
      return std::clamp(m, 0, dim - 1);
    }
    case 6:
    case 7: {
      if (clamp_mode == 7 && idx < 0) idx = -1 - idx;
      if (idx < 0 || idx >= dim) {
        is_border = true;
        return 0;
      }
      return idx;
    }
    default:
      return std::clamp(idx, 0, dim - 1);
  }
}

inline Float4 FetchTexel(const DecodedMip& mip, int x, int y, uint32_t clamp_x, uint32_t clamp_y) {
  bool bx = false, by = false;
  int cx = WrapClampCoord(x, static_cast<int>(mip.width), clamp_x, bx);
  int cy = WrapClampCoord(y, static_cast<int>(mip.height), clamp_y, by);
  if (bx || by) return {0.0f, 0.0f, 0.0f, 0.0f};
  const float* p = mip.rgba.data() + (size_t(cy) * mip.width + cx) * 4;
  return {p[0], p[1], p[2], p[3]};
}

inline Float4 FetchRtTexel(const RenderTarget& rt, int x, int y, uint32_t clamp_x, uint32_t clamp_y) {
  bool bx = false, by = false;
  int cx = WrapClampCoord(x, static_cast<int>(rt.width), clamp_x, bx);
  int cy = WrapClampCoord(y, static_cast<int>(rt.height), clamp_y, by);
  if (bx || by) return {0.0f, 0.0f, 0.0f, 0.0f};
  const uint8_t* p = rt.rgba.data() + (size_t(cy) * rt.width + cx) * 4;
  return {p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, p[3] / 255.0f};
}

template<typename TexLike, typename FetchFn>
Float4 Sample2DMip(const TexLike& mip, float u, float v,
                   uint32_t clamp_x, uint32_t clamp_y, uint32_t filter_mode, FetchFn fetch) {
  if (mip.width == 0 || mip.height == 0) return {0.0f, 0.0f, 0.0f, 1.0f};
  if (clamp_x == 4) {
    const float hu = 0.5f / static_cast<float>(mip.width);
    u = std::clamp(u, hu, 1.0f - hu);
  }
  if (clamp_y == 4) {
    const float hv = 0.5f / static_cast<float>(mip.height);
    v = std::clamp(v, hv, 1.0f - hv);
  }

  if (filter_mode == 0) {
    const int ix = static_cast<int>(std::floor(u * static_cast<float>(mip.width)));
    const int iy = static_cast<int>(std::floor(v * static_cast<float>(mip.height)));
    return fetch(mip, ix, iy, clamp_x, clamp_y);
  }

  const float tx = u * static_cast<float>(mip.width) - 0.5f;
  const float ty = v * static_cast<float>(mip.height) - 0.5f;
  const int x0 = static_cast<int>(std::floor(tx));
  const int y0 = static_cast<int>(std::floor(ty));
  const float fx = tx - static_cast<float>(x0);
  const float fy = ty - static_cast<float>(y0);

  const Float4 c00 = fetch(mip, x0, y0, clamp_x, clamp_y);
  const Float4 c10 = fetch(mip, x0 + 1, y0, clamp_x, clamp_y);
  const Float4 c01 = fetch(mip, x0, y0 + 1, clamp_x, clamp_y);
  const Float4 c11 = fetch(mip, x0 + 1, y0 + 1, clamp_x, clamp_y);

  const float w00 = (1.0f - fx) * (1.0f - fy);
  const float w10 = fx * (1.0f - fy);
  const float w01 = (1.0f - fx) * fy;
  const float w11 = fx * fy;
  return {
      c00.x * w00 + c10.x * w10 + c01.x * w01 + c11.x * w11,
      c00.y * w00 + c10.y * w10 + c01.y * w01 + c11.y * w11,
      c00.z * w00 + c10.z * w10 + c01.z * w01 + c11.z * w11,
      c00.w * w00 + c10.w * w10 + c01.w * w01 + c11.w * w11,
  };
}

struct SamplerBinding {
  const DecodedTexture* decoded = nullptr;
  const RenderTarget* rt = nullptr;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t clamp_x = 2;
  uint32_t clamp_y = 2;
  uint32_t mag_filter = 1;
  uint32_t min_filter = 1;
  uint32_t mip_filter = 1;
  uint32_t mip_min = 0;
  uint32_t mip_max = 0;
  float lod_bias = 0.0f;

  Float4 Sample(float u, float v, float rho) const {
    const uint32_t filter = (rho <= 1.0f) ? mag_filter : min_filter;
    if (rt) return Sample2DMip(*rt, u, v, clamp_x, clamp_y, filter, FetchRtTexel);
    if (!decoded || decoded->mips.empty()) return {0.0f, 0.0f, 0.0f, 1.0f};
    if (decoded->mips.size() == 1 || mip_filter == 2 || mip_max == 0) {
      return Sample2DMip(decoded->mips[0], u, v, clamp_x, clamp_y, filter, FetchTexel);
    }
    float lod = std::log2(std::max(rho, 1e-6f)) + lod_bias;
    const float max_l = static_cast<float>(std::min<uint32_t>(mip_max, uint32_t(decoded->mips.size() - 1)));
    lod = std::clamp(lod, static_cast<float>(mip_min), max_l);
    if (mip_filter == 0) {
      uint32_t lvl = static_cast<uint32_t>(std::clamp<int>(static_cast<int>(std::floor(lod + 0.5f)), 0, static_cast<int>(decoded->mips.size() - 1)));
      return Sample2DMip(decoded->mips[lvl], u, v, clamp_x, clamp_y, filter, FetchTexel);
    }
    uint32_t l0 = static_cast<uint32_t>(std::floor(lod));
    uint32_t l1 = std::min<uint32_t>(l0 + 1, static_cast<uint32_t>(decoded->mips.size() - 1));
    float f = lod - static_cast<float>(l0);
    Float4 s0 = Sample2DMip(decoded->mips[l0], u, v, clamp_x, clamp_y, filter, FetchTexel);
    Float4 s1 = Sample2DMip(decoded->mips[l1], u, v, clamp_x, clamp_y, filter, FetchTexel);
    return {s0.x + (s1.x - s0.x) * f, s0.y + (s1.y - s0.y) * f,
            s0.z + (s1.z - s0.z) * f, s0.w + (s1.w - s0.w) * f};
  }
};

// ============================================================================
// Blend & Depth Operations
// ============================================================================

inline float EvalBlendFactor(uint32_t factor, float src, float dst, float src_a, float dst_a, bool is_alpha) {
  switch (factor) {
    case 0: return 0.0f;
    case 1: return 1.0f;
    case 4: return src;
    case 5: return 1.0f - src;
    case 6: return src_a;
    case 7: return 1.0f - src_a;
    case 8: return dst;
    case 9: return 1.0f - dst;
    case 10: return dst_a;
    case 11: return 1.0f - dst_a;
    case 16: return is_alpha ? 1.0f : std::min(src_a, 1.0f - dst_a);
    default: return 1.0f;
  }
}

inline float EvalBlendOp(uint32_t op, float s, float d) {
  switch (op) {
    case 0: return s + d;
    case 1: return s - d;
    case 2: return std::min(s, d);
    case 3: return std::max(s, d);
    case 4: return d - s;
    default: return s + d;
  }
}

inline bool EvalDepthFunc(uint32_t func, float z, float ref) {
  switch (func) {
    case 0: return false;
    case 1: return z < ref;
    case 2: return z == ref;
    case 3: return z <= ref;
    case 4: return z > ref;
    case 5: return z != ref;
    case 6: return z >= ref;
    case 7: return true;
    default: return true;
  }
}

// ============================================================================
// Shader Evaluators (VS0, VS1, Bink_VS, PS0..PS12, Bink_PS0..PS1)
// ============================================================================

struct VertexOut {
  float sx = 0.0f, sy = 0.0f, z = 0.0f, w = 1.0f;
  float u = 0.0f, v = 0.0f;
  Float4 col{1.0f, 1.0f, 1.0f, 1.0f};
};

Float4 EvalPixelShader(std::string_view ps, float u, float v, const Float4& vc,
                       const std::array<SamplerBinding, 3>& tex,
                       const PipelineState& st, float rho) {
  if (ps == "ps0") {
    const Float4 t = tex[0].Sample(u, v, rho);
    const float a = t.w * vc.w;
    if (st.ps_c[50].x > 0.0f) return {vc.x, vc.y, vc.z, a};
    return {t.x * vc.x, t.y * vc.y, t.z * vc.z, a};
  }
  if (ps == "ps1") return vc;
  if (ps == "ps12") {
    const Float4 t = tex[0].Sample(u, v, rho);
    const float inv = 1.0f - st.ps_c[0].w;
    return {
        t.x * vc.x * inv + st.ps_c[0].x * st.ps_c[0].w,
        t.y * vc.y * inv + st.ps_c[0].y * st.ps_c[0].w,
        t.z * vc.z * inv + st.ps_c[0].z * st.ps_c[0].w,
        t.w * vc.w,
    };
  }
  if (ps == "ps11") {
    const Float4 t = tex[0].Sample(u, v, rho);
    return {vc.x, vc.y, vc.z, t.w * vc.w};
  }
  if (ps == "ps2") {
    const Float4 t = tex[0].Sample(u, v, rho);
    const Float4 tv{t.x * vc.x, t.y * vc.y, t.z * vc.z, t.w * vc.w};
    const float lum = tv.x * 0.299f + tv.y * 0.587f + tv.z * 0.114f;
    const float k = -st.ps_c[1].z * 2.0f + 1.0f;
    const float scale = st.ps_c[1].y * 2.0f;
    return {
        ((lum - tv.x) * k + tv.x) * scale,
        ((lum - tv.y) * k + tv.y) * scale,
        ((lum - tv.z) * k + tv.z) * scale,
        tv.w,
    };
  }
  if (ps == "ps3") {
    const float y_val = tex[0].Sample(u, v, rho).x;
    const float u_val = tex[1].Sample(u * 0.5f, v * 0.5f, rho * 0.5f).x;
    const float v_val = tex[2].Sample(u * 0.5f, v * 0.5f, rho * 0.5f).x;
    const float y16 = 1.164f * y_val - 0.07275f;
    const float r = y16 + 1.596f * v_val - 0.798f;
    const float g = y16 - (0.391f * u_val - 0.1955f) - (0.813f * v_val - 0.4065f);
    const float b = y16 + 2.018f * u_val - 1.009f;
    return {r * vc.x, g * vc.y, b * vc.z, vc.w};
  }
  if (ps == "ps5") {
    Float4 sum{};
    for (int i = 0; i < 16; ++i) {
      Float4 s = tex[0].Sample(u + st.ps_c[i].x, v + st.ps_c[i].y, rho);
      sum.x += s.x; sum.y += s.y; sum.z += s.z; sum.w += s.w;
    }
    return {sum.x * 0.0625f, sum.y * 0.0625f, sum.z * 0.0625f, sum.w * 0.0625f};
  }
  if (ps == "ps6") {
    Float4 sum{};
    for (int i = 0; i < 13; ++i) {
      Float4 s = tex[0].Sample(u + st.ps_c[i].x, v + st.ps_c[i].y, rho);
      const Float4& w = st.ps_c[16 + i];
      sum.x += s.x * w.x; sum.y += s.y * w.y; sum.z += s.z * w.z; sum.w += s.w * w.w;
    }
    return sum;
  }
  if (ps == "ps7") {
    Float4 sum{};
    for (int i = 0; i < 16; ++i) {
      float k = static_cast<float>(i);
      Float4 s = tex[0].Sample(u + st.ps_c[0].x * k, v + st.ps_c[0].y * k, rho);
      sum.x += s.x; sum.y += s.y; sum.z += s.z; sum.w += s.w;
    }
    return {sum.x * 0.0625f, sum.y * 0.0625f, sum.z * 0.0625f, sum.w * 0.0625f};
  }
  if (ps == "ps8") {
    const float w = st.ps_c[64].x, h = st.ps_c[64].y;
    const float iw = st.ps_c[65].x, ih = st.ps_c[65].y;
    const float ix = std::floor(u * w), iy = std::floor(v * h);
    const float u0 = ix * iw, v0 = iy * ih, u1 = u0 + iw, v1 = v0 + ih;
    auto sample_clamped = [&](float su, float sv) -> Float4 {
      if (su > st.ps_c[66].x || sv > st.ps_c[66].y || su < st.ps_c[67].x || sv < st.ps_c[67].y) {
        return {0.0f, 0.0f, 0.0f, 0.0f};
      }
      return tex[0].Sample(su, sv, rho);
    };
    const Float4 c00 = sample_clamped(u0, v0), c10 = sample_clamped(u1, v0);
    const Float4 c01 = sample_clamped(u0, v1), c11 = sample_clamped(u1, v1);
    const float fx = u * w - ix, fy = v * h - iy;
    auto interp = [&](float f00, float f10, float f01, float f11) {
      float top = f00 + (f10 - f00) * fx;
      float bot = f01 + (f11 - f01) * fx;
      return top + (bot - top) * fy;
    };
    return {
        interp(c00.x, c10.x, c01.x, c11.x) * vc.x,
        interp(c00.y, c10.y, c01.y, c11.y) * vc.y,
        interp(c00.z, c10.z, c01.z, c11.z) * vc.z,
        interp(c00.w, c10.w, c01.w, c11.w) * vc.w,
    };
  }
  if (ps == "ps9" || ps == "ps10") {
    const float k_dot = (ps == "ps9") ? 0.495f : 0.33f;
    const float k_rgb = (ps == "ps9") ? 0.3f : 0.2f;
    const Float4 t = tex[0].Sample(u, v, rho);
    const float d = (t.x * vc.x + t.y * vc.y + t.z * vc.z) * k_dot;
    return {t.x * k_rgb * vc.x + d, t.y * k_rgb * vc.y + d, t.z * k_rgb * vc.z + d, t.w * vc.w};
  }
  if (ps == "bink_ps0" || ps == "bink_ps1") {
    const float y = tex[0].Sample(u, v, rho).x;
    const float cb = tex[1].Sample(u, v, rho).x;
    const float cr = tex[2].Sample(u, v, rho).x;
    if (ps == "bink_ps0") {
      return {1.16438f * y + 1.59603f * cr - 0.870788f,
              1.16438f * y - 0.393316f * cb - 0.813391f * cr + 0.53058f,
              1.16438f * y + 2.01624f * cb - 1.08089f, 1.0f};
    }
    return {1.16438f * y + 1.79265f * cr - 0.9691f,
            1.16438f * y - 0.213238f * cb - 0.533004f * cr + 0.300347f,
            1.16438f * y + 2.11242f * cb - 1.12898f, 1.0f};
  }
  throw std::runtime_error("Unsupported pixel shader: " + std::string(ps));
}

// ============================================================================
// Offline Player with Sound Backward Liveness Analysis
// ============================================================================

struct PlayerOptions {
  bool apply_gamma = true;
  bool nvidia_bc_quirk = false;
};

class OfflinePlayer {
 public:
  explicit OfflinePlayer(PlayerOptions opts = {})
      : opts_(opts), gamma_lut_(BuildXbox360DefaultGammaLut()) {}

  void Replay(const fs::path& trace_path, const fs::path& out_dir,
              const std::unordered_set<uint64_t>* filter_steps,
              const fs::path* manifest_path) {
    blobs_.Open(trace_path);
    fs::create_directories(out_dir);

    std::ofstream manifest_out;
    if (manifest_path && !manifest_path->empty()) {
      fs::create_directories(manifest_path->parent_path());
      manifest_out.open(*manifest_path, std::ios::binary);
      if (!manifest_out) throw std::runtime_error("Failed to open manifest path");
    }

    uint64_t max_wanted = 0;
    if (filter_steps && !filter_steps->empty()) {
      for (uint64_t s : *filter_steps) max_wanted = std::max(max_wanted, s);
    }

    // When filtering a subset of steps, run a sound backward liveness pass so
    // frames whose writes are overwritten before any wanted Present are skipped.
    std::unordered_set<uint64_t> active_frames;
    const bool use_liveness = (filter_steps != nullptr && !filter_steps->empty());
    if (use_liveness) {
      active_frames = ComputeLiveFrames(trace_path, *filter_steps, max_wanted);
    }

    std::ifstream in(trace_path, std::ios::binary);
    if (!in) throw std::runtime_error("Failed to open trace: " + trace_path.string());

    std::string line;
    bool first_record = true;
    while (std::getline(in, line)) {
      if (line.empty()) continue;
      if (line.back() == '\r') line.pop_back();

      // Quick header / step filter before full JSON parse when skipping dead frames.
      if (!first_record && use_liveness && line.find("\"record\":\"frame\"") != std::string::npos) {
        const size_t spos = line.find("\"step\":");
        if (spos != std::string::npos) {
          uint64_t step = std::strtoull(line.c_str() + spos + 7, nullptr, 10);
          if (step > max_wanted) break;
          if (!active_frames.contains(step) && line.find("\"rt_create\"") == std::string::npos &&
              line.find("\"rt_destroy\"") == std::string::npos) {
            continue;
          }
        }
      }

      JsonValue rec = ParseJson(line);
      std::string_view rtype = rec.GetStringView("record");
      if (first_record) {
        first_record = false;
        if (rtype != "header" || rec.GetInt("schema") != 4) {
          throw std::runtime_error("Expected schema 4 trace header");
        }
        continue;
      }
      if (rtype == "prelude") {
        ExecuteCommands(rec.Get("commands"), std::numeric_limits<uint64_t>::max(), out_dir, filter_steps, manifest_out, false);
      } else if (rtype == "frame") {
        uint64_t step = rec.GetUInt64("step");
        const bool metadata_only = use_liveness && !active_frames.contains(step);
        ExecuteCommands(rec.Get("commands"), step, out_dir, filter_steps, manifest_out, metadata_only);
        if (use_liveness && step >= max_wanted) break;
      } else if (rtype == "teardown") {
        ExecuteCommands(rec.Get("commands"), std::numeric_limits<uint64_t>::max(), out_dir, filter_steps, manifest_out, false);
      }
    }
  }

  void ExecuteSingleStepForTest(std::vector<std::string_view> lines, BlobStore&& blobs,
                                const fs::path& out_dir) {
    blobs_ = std::move(blobs);
    fs::create_directories(out_dir);
    std::ofstream unused;
    for (std::string_view l : lines) {
      JsonValue rec = ParseJson(l);
      std::string_view rtype = rec.GetStringView("record");
      if (rtype == "prelude" || rtype == "teardown") {
        ExecuteCommands(rec.Get("commands"), std::numeric_limits<uint64_t>::max(), out_dir, nullptr, unused, false);
      } else if (rtype == "frame") {
        ExecuteCommands(rec.Get("commands"), rec.GetUInt64("step"), out_dir, nullptr, unused, false);
      }
    }
  }

 private:
  struct CmdSummary {
    enum Kind : uint8_t { kDraw, kClear, kResolve, kPresent, kRtCreate, kRtDestroy } kind;
    std::string target;
    std::string depth;
    std::string aux;  // rtt for draw, destination for resolve, clear_surface
    uint32_t flags = 0;
    bool full_overwrite = false;
  };
  struct FrameSummary {
    uint64_t step = 0;
    std::vector<CmdSummary> cmds;
  };

  static bool ScanFrameCommandsFast(std::string_view line, uint64_t& out_step, std::vector<CmdSummary>& out_cmds) {
    if (line.find("\"record\":\"frame\"") == std::string_view::npos) return false;
    const size_t spos = line.find("\"step\":");
    if (spos == std::string_view::npos) return false;
    out_step = std::strtoull(line.data() + spos + 7, nullptr, 10);
    const size_t cpos = line.find("\"commands\":[");
    if (cpos == std::string_view::npos) return false;

    size_t i = cpos + 12;
    const size_t n = line.size();
    auto skip_ws = [&]() { while (i < n && (line[i] == ' ' || line[i] == ',' || line[i] == '\t')) ++i; };
    auto read_str = [&]() -> std::string_view {
      ++i;  // skip opening '"'
      const size_t s = i;
      while (i < n) {
        if (line[i] == '\\') { i += 2; continue; }
        if (line[i] == '"') { std::string_view sv = line.substr(s, i - s); ++i; return sv; }
        ++i;
      }
      return {};
    };
    auto skip_value = [&]() {
      if (i >= n) return;
      if (line[i] == '"') { read_str(); return; }
      if (line[i] == '{' || line[i] == '[') {
        int depth = 0;
        while (i < n) {
          if (line[i] == '"') { read_str(); continue; }
          if (line[i] == '{' || line[i] == '[') ++depth;
          else if (line[i] == '}' || line[i] == ']') { if (--depth == 0) { ++i; return; } }
          ++i;
        }
        return;
      }
      while (i < n && line[i] != ',' && line[i] != '}' && line[i] != ']') ++i;
    };

    while (i < n) {
      skip_ws();
      if (i >= n || line[i] == ']') break;
      if (line[i] != '{') { ++i; continue; }
      ++i;  // enter command object at depth 1
      std::string_view op, target, depth_rt, rtt, src, dst;
      uint32_t flags = 0;
      bool full_clear = true;
      bool full_resolve = true;
      while (i < n) {
        skip_ws();
        if (i >= n || line[i] == '}') { if (i < n) ++i; break; }
        if (line[i] != '"') { ++i; continue; }
        std::string_view key = read_str();
        while (i < n && line[i] != ':') ++i;
        if (i < n) ++i;
        while (i < n && line[i] == ' ') ++i;
        if (i >= n) break;
        if (line[i] == '"') {
          std::string_view val = read_str();
          if (key == "op") op = val;
          else if (key == "target") target = val;
          else if (key == "depth") depth_rt = val;
          else if (key == "render_target_texture") rtt = val;
          else if (key == "source") src = val;
          else if (key == "destination") dst = val;
          else if (key == "rects_be" && !val.empty()) full_clear = false;
          else if ((key == "source_rect_be" || key == "destination_point_be") && !val.empty()) full_resolve = false;
        } else if (key == "flags" && (line[i] >= '0' && line[i] <= '9')) {
          flags = static_cast<uint32_t>(std::strtoul(line.data() + i, nullptr, 10));
          skip_value();
        } else {
          skip_value();
        }
      }
      CmdSummary cs{};
      if (op == "draw") {
        cs.kind = CmdSummary::kDraw;
        cs.target = std::string(target);
        cs.depth = std::string(depth_rt);
        cs.aux = std::string(rtt);
      } else if (op == "clear") {
        cs.kind = CmdSummary::kClear;
        cs.target = std::string(target);
        cs.depth = std::string(depth_rt);
        cs.flags = flags;
        cs.full_overwrite = full_clear;
      } else if (op == "resolve") {
        cs.kind = CmdSummary::kResolve;
        cs.target = std::string(src);
        cs.aux = std::string(dst);
        cs.full_overwrite = full_resolve;
      } else if (op == "present") {
        cs.kind = CmdSummary::kPresent;
        cs.target = std::string(src);
      } else if (op == "rt_create") {
        cs.kind = CmdSummary::kRtCreate;
        cs.target = std::string(target);
      } else if (op == "rt_destroy") {
        cs.kind = CmdSummary::kRtDestroy;
        cs.target = std::string(target);
      } else {
        continue;
      }
      out_cmds.push_back(std::move(cs));
    }
    return true;
  }

  std::unordered_set<uint64_t> ComputeLiveFrames(const fs::path& trace_path,
                                                 const std::unordered_set<uint64_t>& wanted_steps,
                                                 uint64_t max_wanted) {
    std::ifstream in(trace_path, std::ios::binary);
    std::vector<FrameSummary> frames;
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
      if (line.empty()) continue;
      if (line.back() == '\r') line.pop_back();
      if (first) { first = false; continue; }
      uint64_t step = 0;
      std::vector<CmdSummary> cmds;
      if (!ScanFrameCommandsFast(line, step, cmds)) continue;
      if (step > max_wanted) break;
      frames.push_back(FrameSummary{step, std::move(cmds)});
    }

    std::unordered_set<uint64_t> keep;
    std::unordered_set<std::string, StringHash, std::equal_to<>> live_rts;
    for (auto fit = frames.rbegin(); fit != frames.rend(); ++fit) {
      bool frame_needed = wanted_steps.contains(fit->step);
      for (auto cit = fit->cmds.rbegin(); cit != fit->cmds.rend(); ++cit) {
        switch (cit->kind) {
          case CmdSummary::kPresent:
            if (wanted_steps.contains(fit->step) && !cit->target.empty()) {
              live_rts.insert(cit->target);
              frame_needed = true;
            }
            break;
          case CmdSummary::kResolve:
            if (live_rts.contains(cit->aux)) {
              frame_needed = true;
              if (cit->full_overwrite) live_rts.erase(cit->aux);
              if (!cit->target.empty()) live_rts.insert(cit->target);
            }
            break;
          case CmdSummary::kDraw:
            if (live_rts.contains(cit->target)) {
              frame_needed = true;
              if (!cit->aux.empty()) live_rts.insert(cit->aux);
              if (!cit->depth.empty()) live_rts.insert(cit->depth);
            }
            break;
          case CmdSummary::kClear:
            if ((cit->flags & 1u) && !cit->target.empty() && live_rts.contains(cit->target)) {
              frame_needed = true;
              if (cit->full_overwrite) live_rts.erase(cit->target);
            }
            if ((cit->flags & 0x20u) && !cit->depth.empty() && live_rts.contains(cit->depth)) {
              frame_needed = true;
              if (cit->full_overwrite) live_rts.erase(cit->depth);
            }
            break;
          case CmdSummary::kRtDestroy:
            live_rts.erase(cit->target);
            break;
          case CmdSummary::kRtCreate:
            break;
        }
      }
      if (frame_needed) keep.insert(fit->step);
    }
    return keep;
  }

  void ExecuteCommands(const JsonValue* cmds_val, uint64_t step, const fs::path& out_dir,
                       const std::unordered_set<uint64_t>* filter_steps, std::ofstream& manifest_out,
                       bool metadata_only) {
    if (!cmds_val || !cmds_val->IsArray()) return;
    for (const JsonValue& cmd : cmds_val->AsArray()) {
      std::string_view op = cmd.GetStringView("op");
      if (op == "rt_create") {
        HandleRtCreate(cmd);
      } else if (op == "rt_destroy") {
        rts_.erase(std::string(cmd.GetStringView("target")));
      } else if (metadata_only) {
        continue;
      } else if (op == "clear") {
        HandleClear(cmd);
      } else if (op == "draw") {
        HandleDraw(cmd);
      } else if (op == "resolve") {
        HandleResolve(cmd);
      } else if (op == "present") {
        HandlePresent(cmd, step, out_dir, filter_steps, manifest_out);
      }
    }
  }

  RenderTarget& RequireRt(std::string_view name) {
    auto it = rts_.find(name);
    if (it == rts_.end()) throw std::runtime_error("Unknown RT: " + std::string(name));
    return it->second;
  }

  void HandleRtCreate(const JsonValue& cmd) {
    RenderTarget rt;
    rt.id = cmd.GetString("target");
    rt.role = cmd.GetString("role");
    rt.width = cmd.GetUInt32("width");
    rt.height = cmd.GetUInt32("height");
    rt.format = cmd.GetUInt32("format", 6);
    rt.rgba.assign(size_t(rt.width) * rt.height * 4, 0);
    rt.depth.assign(size_t(rt.width) * rt.height, 1.0f);
    rts_[rt.id] = std::move(rt);
  }

  void HandleClear(const JsonValue& cmd) {
    const uint32_t flags = cmd.GetUInt32("flags");
    std::vector<uint8_t> rect_bytes = DecodeHex(cmd.GetStringView("rects_be"));
    auto clamp_rect = [&](uint32_t w, uint32_t h) -> std::array<uint32_t, 4> {
      if (rect_bytes.size() == 16) {
        int32_t x0 = std::clamp<int32_t>(ReadBES32(rect_bytes.data() + 0), 0, static_cast<int32_t>(w));
        int32_t y0 = std::clamp<int32_t>(ReadBES32(rect_bytes.data() + 4), 0, static_cast<int32_t>(h));
        int32_t x1 = std::clamp<int32_t>(ReadBES32(rect_bytes.data() + 8), 0, static_cast<int32_t>(w));
        int32_t y1 = std::clamp<int32_t>(ReadBES32(rect_bytes.data() + 12), 0, static_cast<int32_t>(h));
        return {static_cast<uint32_t>(x0), static_cast<uint32_t>(y0),
                static_cast<uint32_t>(std::max(x0, x1)), static_cast<uint32_t>(std::max(y0, y1))};
      }
      return {0u, 0u, w, h};
    };

    const std::string_view target = cmd.GetStringView("target");
    if ((flags & 1u) && !target.empty()) {
      RenderTarget& rt = RequireRt(target);
      std::vector<uint8_t> col_bytes = DecodeHex(cmd.GetStringView("color_f32_be"));
      uint8_t cr = 0, cg = 0, cb = 0, ca = 0;
      if (col_bytes.size() == 16) {
        cr = FloatToUnorm8(ReadBEF32(col_bytes.data() + 0));
        cg = FloatToUnorm8(ReadBEF32(col_bytes.data() + 4));
        cb = FloatToUnorm8(ReadBEF32(col_bytes.data() + 8));
        ca = FloatToUnorm8(ReadBEF32(col_bytes.data() + 12));
      }
      auto [x0, y0, x1, y1] = clamp_rect(rt.width, rt.height);
      for (uint32_t y = y0; y < y1; ++y) {
        uint8_t* row = rt.rgba.data() + (size_t(y) * rt.width + x0) * 4;
        for (uint32_t x = x0; x < x1; ++x) {
          row[0] = cr; row[1] = cg; row[2] = cb; row[3] = ca;
          row += 4;
        }
      }
    }

    const std::string_view depth_name = cmd.GetStringView("depth");
    if ((flags & 0x20u) && !depth_name.empty()) {
      RenderTarget& ds = RequireRt(depth_name);
      uint64_t bits = cmd.GetUInt64("depth_bits");
      double d = 1.0;
      std::memcpy(&d, &bits, sizeof(d));
      float zf = static_cast<float>(d);
      auto [x0, y0, x1, y1] = clamp_rect(ds.width, ds.height);
      for (uint32_t y = y0; y < y1; ++y) {
        std::fill(ds.depth.data() + size_t(y) * ds.width + x0,
                  ds.depth.data() + size_t(y) * ds.width + x1, zf);
      }
    }
  }

  void HandleResolve(const JsonValue& cmd) {
    RenderTarget& src = RequireRt(cmd.GetStringView("source"));
    RenderTarget& dst = RequireRt(cmd.GetStringView("destination"));

    std::vector<uint8_t> srect_bytes = DecodeHex(cmd.GetStringView("source_rect_be"));
    std::vector<uint8_t> dpt_bytes = DecodeHex(cmd.GetStringView("destination_point_be"));

    int32_t sx0 = 0, sy0 = 0;
    int32_t copy_w = static_cast<int32_t>(std::min(src.width, dst.width));
    int32_t copy_h = static_cast<int32_t>(std::min(src.height, dst.height));
    if (srect_bytes.size() == 16) {
      sx0 = ReadBES32(srect_bytes.data() + 0);
      sy0 = ReadBES32(srect_bytes.data() + 4);
      int32_t sx1 = ReadBES32(srect_bytes.data() + 8);
      int32_t sy1 = ReadBES32(srect_bytes.data() + 12);
      copy_w = std::max(0, sx1 - sx0);
      copy_h = std::max(0, sy1 - sy0);
    }
    int32_t dx0 = 0, dy0 = 0;
    if (dpt_bytes.size() == 8) {
      dx0 = ReadBES32(dpt_bytes.data() + 0);
      dy0 = ReadBES32(dpt_bytes.data() + 4);
    }
    for (int32_t y = 0; y < copy_h; ++y) {
      int32_t sy = sy0 + y, dy = dy0 + y;
      if (sy < 0 || sy >= static_cast<int32_t>(src.height)) continue;
      if (dy < 0 || dy >= static_cast<int32_t>(dst.height)) continue;
      const int32_t x_start = std::max<int32_t>(0, std::max(-sx0, -dx0));
      const int32_t x_end = std::min<int32_t>(
          copy_w, std::min(static_cast<int32_t>(src.width) - sx0, static_cast<int32_t>(dst.width) - dx0));
      if (x_start < x_end) {
        std::copy_n(src.rgba.data() + (size_t(sy) * src.width + sx0 + x_start) * 4,
                    size_t(x_end - x_start) * 4,
                    dst.rgba.data() + (size_t(dy) * dst.width + dx0 + x_start) * 4);
      }
    }

    const std::string_view clear_col = cmd.GetStringView("clear_color_f32_be");
    const std::string_view clear_surf = cmd.GetStringView("clear_surface");
    if (!clear_col.empty() && clear_col.size() == 32) {
      RenderTarget& ct = (!clear_surf.empty()) ? RequireRt(clear_surf) : src;
      std::vector<uint8_t> cb = DecodeHex(clear_col);
      uint8_t r = FloatToUnorm8(ReadBEF32(cb.data() + 0));
      uint8_t g = FloatToUnorm8(ReadBEF32(cb.data() + 4));
      uint8_t b = FloatToUnorm8(ReadBEF32(cb.data() + 8));
      uint8_t a = FloatToUnorm8(ReadBEF32(cb.data() + 12));
      for (size_t i = 0; i < ct.rgba.size(); i += 4) {
        ct.rgba[i + 0] = r; ct.rgba[i + 1] = g; ct.rgba[i + 2] = b; ct.rgba[i + 3] = a;
      }
    }
  }

  const PipelineState& LoadState(std::string_view sha) {
    if (auto it = state_cache_.find(sha); it != state_cache_.end()) return it->second;
    std::vector<uint8_t> scratch;
    std::span<const uint8_t> data = blobs_.View(sha, scratch);
    if (data.size() < 0x2030) throw std::runtime_error("Short state blob: " + std::string(sha));
    PipelineState st;
    for (int i = 0; i < 256; ++i) {
      const uint8_t* vp = data.data() + i * 16;
      st.vs_c[i] = {ReadBEF32(vp), ReadBEF32(vp + 4), ReadBEF32(vp + 8), ReadBEF32(vp + 12)};
      const uint8_t* pp = data.data() + 0x1000 + i * 16;
      st.ps_c[i] = {ReadBEF32(pp), ReadBEF32(pp + 4), ReadBEF32(pp + 8), ReadBEF32(pp + 12)};
    }
    for (int i = 0; i < 12; ++i) {
      st.gp[i] = ReadBE32(data.data() + 0x2000 + i * 4);
    }
    return state_cache_.emplace(std::string(sha), std::move(st)).first->second;
  }

  const DecodedTexture* LoadTexture(const JsonValue* tex_val) {
    if (!tex_val || tex_val->IsNull()) return nullptr;
    if (const auto* rt_ref = tex_val->Get("rt"); rt_ref && rt_ref->IsString()) return nullptr;
    const std::string_view pix_sha = tex_val->GetStringView("pixels_sha256");
    if (pix_sha.empty()) return nullptr;
    const uint32_t w = tex_val->GetUInt32("width");
    const uint32_t h = tex_val->GetUInt32("height");
    const uint32_t fmt = tex_val->GetUInt32("format");
    const uint32_t endian = tex_val->GetUInt32("endian");
    const uint32_t swizzle = tex_val->GetUInt32("swizzle");

    std::string key;
    key.reserve(pix_sha.size() + 24);
    key.append(pix_sha);
    key.push_back(':'); key.append(std::to_string(fmt));
    key.push_back(':'); key.append(std::to_string(endian));
    key.push_back(':'); key.append(std::to_string(swizzle));
    if (auto it = tex_cache_.find(key); it != tex_cache_.end()) return &it->second;

    DecodedTexture dt;
    std::vector<uint8_t> scratch;
    dt.mips.push_back(DecodeLevelPixels(blobs_.View(pix_sha, scratch), w, h, fmt, endian, swizzle, opts_.nvidia_bc_quirk));
    if (const auto* mips_val = tex_val->Get("mips"); mips_val && mips_val->IsArray()) {
      for (const auto& m : mips_val->AsArray()) {
        std::string_view msha = m.GetStringView("pixels_sha256");
        uint32_t mw = m.GetUInt32("width"), mh = m.GetUInt32("height");
        if (!msha.empty() && mw > 0 && mh > 0) {
          dt.mips.push_back(DecodeLevelPixels(blobs_.View(msha, scratch), mw, mh, fmt, endian, swizzle, opts_.nvidia_bc_quirk));
        }
      }
    }
    return &tex_cache_.emplace(std::move(key), std::move(dt)).first->second;
  }

  SamplerBinding BindTexture(const JsonValue* tex_val, const std::array<uint32_t, 6>& sampler_dwords) {
    SamplerBinding b;
    if (!tex_val || tex_val->IsNull()) return b;
    if (const auto* rt_ref = tex_val->Get("rt"); rt_ref && rt_ref->IsString()) {
      b.rt = &RequireRt(rt_ref->AsStringView());
      b.width = b.rt->width;
      b.height = b.rt->height;
    } else {
      b.decoded = LoadTexture(tex_val);
      b.width = tex_val->GetUInt32("width");
      b.height = tex_val->GetUInt32("height");
    }
    const uint32_t dw0 = sampler_dwords[0];
    const uint32_t dw3 = sampler_dwords[3];
    const uint32_t dw4 = sampler_dwords[4];
    b.clamp_x = (dw0 >> 10) & 7u;
    b.clamp_y = (dw0 >> 13) & 7u;
    b.mag_filter = (dw3 >> 19) & 3u;
    b.min_filter = (dw3 >> 21) & 3u;
    b.mip_filter = (dw3 >> 23) & 3u;
    b.mip_min = tex_val->GetUInt32("mip_min", (dw4 >> 2) & 15u);
    b.mip_max = tex_val->GetUInt32("mip_max", (dw4 >> 6) & 15u);
    int32_t bias_raw = static_cast<int32_t>(dw4 >> 12) & 0x3FF;
    if (bias_raw & 0x200) bias_raw |= ~0x3FF;
    b.lod_bias = static_cast<float>(bias_raw) / 32.0f;
    return b;
  }

  void HandleDraw(const JsonValue& cmd) {
    RenderTarget& rt = RequireRt(cmd.GetStringView("target"));
    const std::string_view depth_name = cmd.GetStringView("depth");
    RenderTarget* ds = depth_name.empty() ? nullptr : &RequireRt(depth_name);

    const std::string_view vs = cmd.GetStringView("vs");
    const std::string_view ps = cmd.GetStringView("ps");
    const uint32_t prim = cmd.GetUInt32("primitive");
    const uint32_t count = cmd.GetUInt32("count");
    const uint32_t stride = cmd.GetUInt32("stride");
    if (count < 3 || stride != 32) return;

    const PipelineState& st = LoadState(cmd.GetStringView("state_sha256"));
    std::vector<uint8_t> vp_bytes = DecodeHex(cmd.GetStringView("viewport_be"));
    uint32_t vp_x = 0, vp_y = 0, vp_w = rt.width, vp_h = rt.height;
    float vp_minz = 0.0f, vp_maxz = 1.0f;
    if (vp_bytes.size() == 24) {
      vp_x = ReadBE32(vp_bytes.data() + 0);
      vp_y = ReadBE32(vp_bytes.data() + 4);
      vp_w = ReadBE32(vp_bytes.data() + 8);
      vp_h = ReadBE32(vp_bytes.data() + 12);
      vp_minz = ReadBEF32(vp_bytes.data() + 16);
      vp_maxz = ReadBEF32(vp_bytes.data() + 20);
    }

    std::array<uint32_t, 6> samp_dw{};
    if (const auto* s_val = cmd.Get("sampler"); s_val && s_val->IsArray()) {
      const auto& sa = s_val->AsArray();
      for (size_t i = 0; i < std::min<size_t>(6, sa.size()); ++i) samp_dw[i] = sa[i].AsUInt32();
    }

    std::array<SamplerBinding, 3> tex{};
    tex[0] = BindTexture(cmd.Get("texture"), samp_dw);
    if (const auto* extra = cmd.Get("textures"); extra && extra->IsArray()) {
      const auto& ea = extra->AsArray();
      if (ea.size() >= 1) tex[1] = BindTexture(&ea[0], samp_dw);
      if (ea.size() >= 2) tex[2] = BindTexture(&ea[1], samp_dw);
    }

    std::vector<uint8_t> vb_scratch;
    std::span<const uint8_t> vb = blobs_.View(cmd.GetStringView("vertices_sha256"), vb_scratch);
    if (vb.size() < size_t(count) * 32) throw std::runtime_error("Short vertex buffer blob");

    const bool vport_scale = (st.gp[6] & 1u) != 0;
    const bool pix_center_d3d = (st.gp[8] & 1u) == 0;
    const float half_offset = pix_center_d3d ? 0.5f : 0.0f;
    const int16_t win_off_x = static_cast<int16_t>(st.gp[3] & 0xFFFFu);
    const int16_t win_off_y = static_cast<int16_t>((st.gp[3] >> 16) & 0xFFFFu);

    verts_scratch_.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      const uint8_t* p = vb.data() + size_t(i) * 32;
      float px = ReadBEF32(p + 0);
      float py = ReadBEF32(p + 4);
      float pz = ReadBEF32(p + 8);
      float pw = ReadBEF32(p + 12);
      Float4 col{p[17] / 255.0f, p[18] / 255.0f, p[19] / 255.0f, p[16] / 255.0f};
      float u = ReadBEF32(p + 20);
      float v = ReadBEF32(p + 24);

      if (vs == "vs0") {
        px = px * st.vs_c[0].z + st.vs_c[0].x;
        py = py * st.vs_c[0].w + st.vs_c[0].y;
      } else if (vs != "vs1" && vs != "bink_vs") {
        throw std::runtime_error("Unsupported vertex shader: " + std::string(vs));
      }

      VertexOut& vo = verts_scratch_[i];
      if (vport_scale) {
        const float inv_w = (pw != 0.0f) ? (1.0f / pw) : 1.0f;
        vo.sx = static_cast<float>(vp_x) + (px * inv_w * 0.5f + 0.5f) * static_cast<float>(vp_w);
        vo.sy = static_cast<float>(vp_y) + (-py * inv_w * 0.5f + 0.5f) * static_cast<float>(vp_h);
        vo.z = vp_minz + (pz * inv_w) * (vp_maxz - vp_minz);
      } else {
        vo.sx = px + half_offset + static_cast<float>(win_off_x);
        vo.sy = py + half_offset + static_cast<float>(win_off_y);
        vo.z = pz;
      }
      vo.w = pw; vo.u = u; vo.v = v; vo.col = col;
    }

    auto emit_tri = [&](uint32_t i0, uint32_t i1, uint32_t i2) {
      RasterTriangle(verts_scratch_[i0], verts_scratch_[i1], verts_scratch_[i2], ps, tex, st,
                     vp_x, vp_y, vp_w, vp_h, rt, ds);
    };

    if (prim == 4) {
      for (uint32_t i = 0; i + 2 < count; i += 3) emit_tri(i, i + 1, i + 2);
    } else if (prim == 5) {
      for (uint32_t i = 1; i + 1 < count; ++i) emit_tri(0, i, i + 1);
    } else if (prim == 6) {
      for (uint32_t i = 0; i + 2 < count; ++i) {
        if ((i & 1u) == 0) emit_tri(i, i + 1, i + 2);
        else emit_tri(i, i + 2, i + 1);
      }
    } else {
      throw std::runtime_error("Unsupported primitive type: " + std::to_string(prim));
    }
  }

  void RasterTriangle(VertexOut v0, VertexOut v1, VertexOut v2, std::string_view ps,
                      const std::array<SamplerBinding, 3>& tex, const PipelineState& st,
                      uint32_t vp_x, uint32_t vp_y, uint32_t vp_w, uint32_t vp_h,
                      RenderTarget& rt, RenderTarget* ds) {
    // Snap vertex positions to Xenos 24.8 fixed-point so edge stepping and top-left tie-breaking
    // have zero floating-point drift across large quads.
    int64_t x0 = std::llround(static_cast<double>(v0.sx) * 256.0);
    int64_t y0 = std::llround(static_cast<double>(v0.sy) * 256.0);
    int64_t x1 = std::llround(static_cast<double>(v1.sx) * 256.0);
    int64_t y1 = std::llround(static_cast<double>(v1.sy) * 256.0);
    int64_t x2 = std::llround(static_cast<double>(v2.sx) * 256.0);
    int64_t y2 = std::llround(static_cast<double>(v2.sy) * 256.0);

    int64_t area2 = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (area2 == 0) return;
    if (area2 < 0) {
      std::swap(v1, v2);
      std::swap(x1, x2);
      std::swap(y1, y2);
      area2 = -area2;
    }
    const double inv_area2 = 1.0 / static_cast<double>(area2);
    const float inv_area = static_cast<float>(65536.0 / static_cast<double>(area2));

    auto edge_ccw_fp = [](int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t px, int64_t py) -> int64_t {
      return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    };
    auto top_left_ccw_fp = [](int64_t ax, int64_t ay, int64_t bx, int64_t by) -> bool {
      const int64_t dy = by - ay;
      const int64_t dx = bx - ax;
      return (dy < 0) || (dy == 0 && dx > 0);
    };

    const int32_t min_x = std::max<int32_t>(
        static_cast<int32_t>(vp_x),
        static_cast<int32_t>(std::floor((static_cast<double>(std::min({x0, x1, x2})) - 128.0) / 256.0)));
    const int32_t max_x = std::min<int32_t>(
        static_cast<int32_t>(std::min(rt.width, vp_x + vp_w)) - 1,
        static_cast<int32_t>(std::ceil((static_cast<double>(std::max({x0, x1, x2})) - 128.0) / 256.0)));
    const int32_t min_y = std::max<int32_t>(
        static_cast<int32_t>(vp_y),
        static_cast<int32_t>(std::floor((static_cast<double>(std::min({y0, y1, y2})) - 128.0) / 256.0)));
    const int32_t max_y = std::min<int32_t>(
        static_cast<int32_t>(std::min(rt.height, vp_y + vp_h)) - 1,
        static_cast<int32_t>(std::ceil((static_cast<double>(std::max({y0, y1, y2})) - 128.0) / 256.0)));
    if (min_x > max_x || min_y > max_y) return;

    const bool tl0 = top_left_ccw_fp(x1, y1, x2, y2);
    const bool tl1 = top_left_ccw_fp(x2, y2, x0, y0);
    const bool tl2 = top_left_ccw_fp(x0, y0, x1, y1);

    float rho = 1.0f;
    if (tex[0].decoded && tex[0].decoded->mips.size() > 1 && tex[0].mip_filter != 2 && tex[0].mip_max > 0) {
      const float dudx = ((v0.u - v2.u) * (v1.sy - v2.sy) - (v1.u - v2.u) * (v0.sy - v2.sy)) * inv_area;
      const float dvdx = ((v0.v - v2.v) * (v1.sy - v2.sy) - (v1.v - v2.v) * (v0.sy - v2.sy)) * inv_area;
      const float dudy = ((v1.u - v2.u) * (v0.sx - v2.sx) - (v0.u - v2.u) * (v1.sx - v2.sx)) * inv_area;
      const float dvdy = ((v1.v - v2.v) * (v0.sx - v2.sx) - (v0.v - v2.v) * (v1.sx - v2.sx)) * inv_area;
      const float tw = static_cast<float>(tex[0].width);
      const float th = static_cast<float>(tex[0].height);
      const float dx2 = (dudx * tw) * (dudx * tw) + (dvdx * th) * (dvdx * th);
      const float dy2 = (dudy * tw) * (dudy * tw) + (dvdy * th) * (dvdy * th);
      rho = std::sqrt(std::max(dx2, dy2));
    }

    const uint32_t depth_ctrl = st.gp[0];
    const bool z_enable = ds != nullptr && ((depth_ctrl >> 1) & 1u) != 0;
    const bool z_write = ds != nullptr && ((depth_ctrl >> 2) & 1u) != 0;
    const uint32_t z_func = (depth_ctrl >> 4) & 7u;

    const uint32_t blend0 = st.gp[1];
    const uint32_t c_src = blend0 & 0x1Fu;
    const uint32_t c_op = (blend0 >> 5) & 7u;
    const uint32_t c_dst = (blend0 >> 8) & 0x1Fu;
    const uint32_t a_src = (blend0 >> 16) & 0x1Fu;
    const uint32_t a_op = (blend0 >> 21) & 7u;
    const uint32_t a_dst = (blend0 >> 24) & 0x1Fu;
    const bool blend_replace = (c_src == 1 && c_op == 0 && c_dst == 0 && a_src == 1 && a_op == 0 && a_dst == 0);
    const bool persp = (v0.w != 1.0f || v1.w != 1.0f || v2.w != 1.0f);

    const int64_t dx0 = -(y2 - y1) * 256, dy0 = (x2 - x1) * 256;
    const int64_t dx1 = -(y0 - y2) * 256, dy1 = (x0 - x2) * 256;
    const int64_t dx2 = -(y1 - y0) * 256, dy2 = (x1 - x0) * 256;
    const int64_t start_x = static_cast<int64_t>(min_x) * 256 + 128;
    const int64_t start_y = static_cast<int64_t>(min_y) * 256 + 128;
    int64_t e0_row = edge_ccw_fp(x1, y1, x2, y2, start_x, start_y);
    int64_t e1_row = edge_ccw_fp(x2, y2, x0, y0, start_x, start_y);
    int64_t e2_row = edge_ccw_fp(x0, y0, x1, y1, start_x, start_y);

    for (int32_t py = min_y; py <= max_y; ++py) {
      int64_t e0 = e0_row, e1 = e1_row, e2 = e2_row;
      for (int32_t px = min_x; px <= max_x; ++px) {
        if ((e0 > 0 || (e0 == 0 && tl0)) &&
            (e1 > 0 || (e1 == 0 && tl1)) &&
            (e2 > 0 || (e2 == 0 && tl2))) {
          float b0 = static_cast<float>(static_cast<double>(e0) * inv_area2);
          float b1 = static_cast<float>(static_cast<double>(e1) * inv_area2);
          float b2 = static_cast<float>(static_cast<double>(e2) * inv_area2);
          if (persp) {
            float q0 = b0 / v0.w, q1 = b1 / v1.w, q2 = b2 / v2.w;
            float sum = q0 + q1 + q2;
            if (sum != 0.0f) {
              float inv = 1.0f / sum;
              b0 = q0 * inv; b1 = q1 * inv; b2 = q2 * inv;
            }
          }

          bool passed = true;
          if (z_enable || z_write) {
            const float z = b0 * v0.z + b1 * v1.z + b2 * v2.z;
            const size_t di = size_t(py) * ds->width + px;
            if (z_enable && !EvalDepthFunc(z_func, z, ds->depth[di])) passed = false;
            else if (z_write) ds->depth[di] = z;
          }

          if (passed) {
            const float iu = b0 * v0.u + b1 * v1.u + b2 * v2.u;
            const float iv = b0 * v0.v + b1 * v1.v + b2 * v2.v;
            const Float4 icol{
                b0 * v0.col.x + b1 * v1.col.x + b2 * v2.col.x,
                b0 * v0.col.y + b1 * v1.col.y + b2 * v2.col.y,
                b0 * v0.col.z + b1 * v1.col.z + b2 * v2.col.z,
                b0 * v0.col.w + b1 * v1.col.w + b2 * v2.col.w,
            };

            const Float4 out = EvalPixelShader(ps, iu, iv, icol, tex, st, rho);
            uint8_t* dst = rt.rgba.data() + (size_t(py) * rt.width + px) * 4;
            if (blend_replace) {
              dst[0] = FloatToUnorm8(out.x);
              dst[1] = FloatToUnorm8(out.y);
              dst[2] = FloatToUnorm8(out.z);
              dst[3] = FloatToUnorm8(out.w);
            } else {
              const float dr = dst[0] / 255.0f, dg = dst[1] / 255.0f, db = dst[2] / 255.0f, da = dst[3] / 255.0f;
              const float sr = std::clamp(out.x, 0.0f, 1.0f);
              const float sg = std::clamp(out.y, 0.0f, 1.0f);
              const float sb = std::clamp(out.z, 0.0f, 1.0f);
              const float sa = std::clamp(out.w, 0.0f, 1.0f);
              dst[0] = FloatToUnorm8(EvalBlendOp(c_op, sr * EvalBlendFactor(c_src, sr, dr, sa, da, false), dr * EvalBlendFactor(c_dst, sr, dr, sa, da, false)));
              dst[1] = FloatToUnorm8(EvalBlendOp(c_op, sg * EvalBlendFactor(c_src, sg, dg, sa, da, false), dg * EvalBlendFactor(c_dst, sg, dg, sa, da, false)));
              dst[2] = FloatToUnorm8(EvalBlendOp(c_op, sb * EvalBlendFactor(c_src, sb, db, sa, da, false), db * EvalBlendFactor(c_dst, sb, db, sa, da, false)));
              dst[3] = FloatToUnorm8(EvalBlendOp(a_op, sa * EvalBlendFactor(a_src, sa, da, sa, da, true), da * EvalBlendFactor(a_dst, sa, da, sa, da, true)));
            }
          }
        }
        e0 += dx0; e1 += dx1; e2 += dx2;
      }
      e0_row += dy0; e1_row += dy1; e2_row += dy2;
    }
  }

  void HandlePresent(const JsonValue& cmd, uint64_t step, const fs::path& out_dir,
                     const std::unordered_set<uint64_t>* filter_steps, std::ofstream& manifest_out) {
    if (filter_steps && !filter_steps->empty() && !filter_steps->contains(step)) return;
    const RenderTarget& src = RequireRt(cmd.GetStringView("source"));
    char name[64];
    std::snprintf(name, sizeof(name), "step-%08llu.ppm", static_cast<unsigned long long>(step));
    WritePpm(out_dir / name, src);
    if (manifest_out.is_open()) {
      manifest_out << "{\"step\":" << step << ",\"width\":" << src.width << ",\"height\":" << src.height
                   << ",\"file\":\"" << name << "\"}\n";
    }
  }

  void WritePpm(const fs::path& path, const RenderTarget& rt) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Failed to open PPM: " + path.string());
    out << "P6\n" << rt.width << " " << rt.height << "\n255\n";
    const size_t n = size_t(rt.width) * rt.height;
    std::vector<uint8_t> rgb(n * 3);
    if (opts_.apply_gamma) {
      for (size_t i = 0; i < n; ++i) {
        rgb[i * 3 + 0] = gamma_lut_[rt.rgba[i * 4 + 0]];
        rgb[i * 3 + 1] = gamma_lut_[rt.rgba[i * 4 + 1]];
        rgb[i * 3 + 2] = gamma_lut_[rt.rgba[i * 4 + 2]];
      }
    } else {
      for (size_t i = 0; i < n; ++i) {
        rgb[i * 3 + 0] = rt.rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rt.rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rt.rgba[i * 4 + 2];
      }
    }
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    if (!out) throw std::runtime_error("Failed to write PPM: " + path.string());
  }

  PlayerOptions opts_;
  std::array<uint8_t, 256> gamma_lut_;
  BlobStore blobs_;
  std::unordered_map<std::string, RenderTarget, StringHash, std::equal_to<>> rts_;
  std::unordered_map<std::string, PipelineState, StringHash, std::equal_to<>> state_cache_;
  std::unordered_map<std::string, DecodedTexture, StringHash, std::equal_to<>> tex_cache_;
  std::vector<VertexOut> verts_scratch_;
};

// ============================================================================
// Built-in Self Test (Portable CTest without external assets)
// ============================================================================

void PushBE32(std::vector<uint8_t>& dst, uint32_t v) {
  dst.push_back(static_cast<uint8_t>(v >> 24));
  dst.push_back(static_cast<uint8_t>(v >> 16));
  dst.push_back(static_cast<uint8_t>(v >> 8));
  dst.push_back(static_cast<uint8_t>(v));
}
void PushBEF32(std::vector<uint8_t>& dst, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, sizeof(u));
  PushBE32(dst, u);
}

int RunSelfTest() {
  BlobStore blobs;
  std::vector<uint8_t> tex_bytes;
  for (int i = 0; i < 4; ++i) {
    tex_bytes.push_back(255); tex_bytes.push_back(100); tex_bytes.push_back(150); tex_bytes.push_back(200);
  }
  blobs.AddMemoryBlob("tex_sha", std::move(tex_bytes));

  std::vector<uint8_t> st_bytes(0x2030, 0);
  auto write_be_f = [&](size_t off, float f) {
    uint32_t u = 0; std::memcpy(&u, &f, sizeof(u));
    st_bytes[off + 0] = uint8_t(u >> 24); st_bytes[off + 1] = uint8_t(u >> 16);
    st_bytes[off + 2] = uint8_t(u >> 8); st_bytes[off + 3] = uint8_t(u);
  };
  auto write_be_u = [&](size_t off, uint32_t u) {
    st_bytes[off + 0] = uint8_t(u >> 24); st_bytes[off + 1] = uint8_t(u >> 16);
    st_bytes[off + 2] = uint8_t(u >> 8); st_bytes[off + 3] = uint8_t(u);
  };
  write_be_f(8, 1.0f); write_be_f(12, 1.0f);
  write_be_u(0x2000 + 4, 0x01010706u);
  write_be_u(0x2000 + 24, 0x00000400u);
  write_be_u(0x2000 + 32, 0x00000004u);
  blobs.AddMemoryBlob("state_sha", std::move(st_bytes));

  std::vector<uint8_t> vb;
  auto push_v = [&](float x, float y, float u, float v) {
    PushBEF32(vb, x); PushBEF32(vb, y); PushBEF32(vb, 0.0f); PushBEF32(vb, 1.0f);
    PushBE32(vb, 0xFFFFFFFFu);
    PushBEF32(vb, u); PushBEF32(vb, v);
    PushBE32(vb, 0u);
  };
  push_v(-0.5f, -0.5f, 0.0f, 0.0f);
  push_v(-0.5f, 3.5f, 0.0f, 1.0f);
  push_v(3.5f, -0.5f, 1.0f, 0.0f);
  push_v(3.5f, 3.5f, 1.0f, 1.0f);
  blobs.AddMemoryBlob("vb_sha", std::move(vb));

  const fs::path tmp = fs::temp_directory_path() / "pvz_render_seam_player_selftest";
  fs::remove_all(tmp);

  std::vector<std::string> lines = {
      R"({"record":"prelude","commands":[{"op":"rt_create","target":"rt/1","role":"color_surface","width":4,"height":4,"format":6},{"op":"rt_create","target":"rt/2","role":"resolve_texture","width":4,"height":4,"format":6}]})",
      R"({"record":"frame","step":0,"commands":[{"op":"clear","target":"rt/1","depth":null,"flags":1,"color_f32_be":"0000000000000000000000003f800000","depth_bits":0,"stencil":0,"rects_be":""},{"op":"draw","seam":"824A17F8","vs":"vs0","ps":"ps0","target":"rt/1","depth":null,"primitive":6,"count":4,"stride":32,"vertices_sha256":"vb_sha","texture":{"id":"t1","pixels_sha256":"tex_sha","width":2,"height":2,"format":6,"endian":2,"swizzle":3092,"tiled":0,"mip_min":0,"mip_max":0},"sampler":[16795650,84,172075,11013392,3,512],"state_sha256":"state_sha","viewport_be":"00000000000000000000000400000004000000003f800000","render_target_texture":null},{"op":"resolve","seam":"824A2990","flags":0,"source":"rt/1","destination":"rt/2","descriptor":[0,0,0,0,0,0],"source_rect_be":"","destination_point_be":"","dest_slice":0,"dest_mip":0,"clear_color_f32_be":"","clear_depth_bits":0,"clear_stencil":0,"clear_surface":null},{"op":"present","source":"rt/2"}]})",
      R"({"record":"teardown","commands":[{"op":"rt_destroy","target":"rt/2"},{"op":"rt_destroy","target":"rt/1"}]})",
  };
  std::vector<std::string_view> views(lines.begin(), lines.end());
  OfflinePlayer player(PlayerOptions{.apply_gamma = false});
  player.ExecuteSingleStepForTest(views, std::move(blobs), tmp);

  const fs::path ppm = tmp / "step-00000000.ppm";
  std::string content;
  {
    std::ifstream in(ppm, std::ios::binary);
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const std::string header = "P6\n4 4\n255\n";
  if (content.size() != header.size() + 48 || content.compare(0, header.size(), header) != 0) {
    std::cerr << "Self-test PPM header/size mismatch\n";
    return 1;
  }
  const uint8_t* px = reinterpret_cast<const uint8_t*>(content.data() + header.size());
  for (int i = 0; i < 16; ++i) {
    if (px[i * 3 + 0] != 100 || px[i * 3 + 1] != 150 || px[i * 3 + 2] != 200) {
      std::cerr << "Self-test pixel " << i << " mismatch: "
                << int(px[i * 3 + 0]) << "," << int(px[i * 3 + 1]) << "," << int(px[i * 3 + 2]) << "\n";
      return 1;
    }
  }
  fs::remove_all(tmp);
  std::cout << "render_seam_player self-test passed (4x4 RGBA8 + draw + resolve + present -> PPM)\n";
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc >= 2 && std::string_view(argv[1]) == "--self-test") {
      return RunSelfTest();
    }
    if (argc < 2) {
      std::cerr << "Usage: render_seam_player <trace.jsonl> --output <dir> [--steps s1,s2,... | --all] [--manifest <path>] [--no-gamma] [--nvidia-bc-quirk]\n";
      return 2;
    }
    fs::path trace_path = argv[1];
    fs::path out_dir;
    fs::path manifest_path;
    bool all_steps = false;
    PlayerOptions opts{};
    std::unordered_set<uint64_t> filter_steps;

    for (int i = 2; i < argc; ++i) {
      std::string_view arg = argv[i];
      if (arg == "--output" && i + 1 < argc) {
        out_dir = argv[++i];
      } else if (arg == "--manifest" && i + 1 < argc) {
        manifest_path = argv[++i];
      } else if (arg == "--all") {
        all_steps = true;
      } else if (arg == "--no-gamma") {
        opts.apply_gamma = false;
      } else if (arg == "--nvidia-bc-quirk") {
        opts.nvidia_bc_quirk = true;
      } else if (arg == "--steps" && i + 1 < argc) {
        std::stringstream ss(argv[++i]);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
          if (!tok.empty()) filter_steps.insert(std::stoull(tok));
        }
      } else {
        std::cerr << "Unknown or incomplete argument: " << arg << "\n";
        return 2;
      }
    }
    if (out_dir.empty()) {
      std::cerr << "--output <dir> is required\n";
      return 2;
    }
    if (!all_steps && filter_steps.empty()) {
      all_steps = true;
    }

    OfflinePlayer player(opts);
    player.Replay(trace_path, out_dir, all_steps ? nullptr : &filter_steps,
                  manifest_path.empty() ? nullptr : &manifest_path);
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "render_seam_player error: " << ex.what() << "\n";
    return 1;
  }
}
