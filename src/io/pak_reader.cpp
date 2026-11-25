#include "io/pak_reader.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <set>

#include <rex/system/lzx.h>

namespace pvz::io {

namespace {

uint16_t ReadBe16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

uint32_t ReadBe32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint32_t ReadLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
         (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

uint64_t ReadLe64(const uint8_t* p) {
  uint64_t lo = ReadLe32(p);
  uint64_t hi = ReadLe32(p + 4);
  return lo | (hi << 32);
}

uint16_t ReadLe16(const uint8_t* p) {
  return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}

uint32_t ReadBeBits(const uint8_t* base, size_t bit_offset, uint32_t bit_width) {
  uint32_t value = 0;
  for (uint32_t i = 0; i < bit_width; ++i) {
    const size_t pos = bit_offset + i;
    const uint8_t byte = base[pos >> 3];
    const uint32_t bit = (byte >> (7u - (pos & 7u))) & 1u;
    value = (value << 1) | bit;
  }
  return value;
}

bool StartsWithIgnoreAsciiCase(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    const unsigned char a = static_cast<unsigned char>(s[i]);
    const unsigned char b = static_cast<unsigned char>(prefix[i]);
    const char la = (a >= 'A' && a <= 'Z') ? char(a - 'A' + 'a') : char(a);
    const char lb = (b >= 'A' && b <= 'Z') ? char(b - 'A' + 'a') : char(b);
    if (la != lb) return false;
  }
  return true;
}

bool WildcardMatchLower(std::string_view pattern, std::string_view text) {
  size_t pi = 0, ti = 0, star = std::string_view::npos, match = 0;
  while (ti < text.size()) {
    if (pi < pattern.size() && (pattern[pi] == '?' || pattern[pi] == text[ti])) {
      ++pi;
      ++ti;
    } else if (pi < pattern.size() && pattern[pi] == '*') {
      star = pi++;
      match = ti;
    } else if (star != std::string_view::npos) {
      pi = star + 1;
      ti = ++match;
    } else {
      return false;
    }
  }
  while (pi < pattern.size() && pattern[pi] == '*') ++pi;
  return pi == pattern.size();
}

}  // namespace

std::string LowerAscii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) {
    out.push_back((c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : char(c));
  }
  return out;
}

std::string NormalizeAssetPath(std::string_view path) {
  std::string tmp(path);
  std::replace(tmp.begin(), tmp.end(), '\\', '/');

  std::string_view sv(tmp);
  for (std::string_view prefix : {"game:", "d:", "pvzsave:"}) {
    if (StartsWithIgnoreAsciiCase(sv, prefix)) {
      sv.remove_prefix(prefix.size());
      break;
    }
  }
  while (!sv.empty() && sv.front() == '/') {
    sv.remove_prefix(1);
  }
  while (sv.starts_with("./")) {
    sv.remove_prefix(2);
    while (!sv.empty() && sv.front() == '/') sv.remove_prefix(1);
  }

  std::string result;
  result.reserve(sv.size());
  bool prev_slash = false;
  for (char c : sv) {
    if (c == '/') {
      if (!prev_slash && !result.empty()) result.push_back('/');
      prev_slash = true;
    } else {
      result.push_back(c);
      prev_slash = false;
    }
  }
  return result;
}

bool IsXctdBuffer(std::span<const uint8_t> data) {
  return data.size() >= 16 && ReadBe32(data.data()) == 0x0FF512EDu;
}

bool DecompressXctd(std::span<const uint8_t> compressed,
                    std::vector<uint8_t>& out,
                    std::string* error) {
  auto fail = [&](std::string msg) {
    if (error) *error = std::move(msg);
    return false;
  };
  if (compressed.size() < 16) return fail("XCTD buffer shorter than 16 bytes");

  const uint32_t magic = ReadBe32(compressed.data());
  const uint16_t version = ReadBe16(compressed.data() + 4);
  const uint32_t flags = ReadBe32(compressed.data() + 12);
  if (magic != 0x0FF512EDu) return fail("Invalid XCTD magic");
  if (version != 0x0100u) return fail("Unsupported XCTD version");

  const uint32_t window_bits = (flags & 0xFu) + 15u;
  if (window_bits > 24u) return fail("Invalid XCTD window bits");
  const uint32_t window_size = 1u << window_bits;
  const uint32_t zone_size = 0x8000u << ((flags >> 4) & 3u);
  const uint32_t segment_count = (flags >> 6) & 0xFFFFu;
  const uint32_t bit_width = ((flags >> 22) & 3u) ? 32u : 20u;

  const size_t table_bits = size_t(segment_count) * size_t(bit_width);
  const size_t table_bytes = ((table_bits + 31u) / 32u) * 4u;
  const size_t header_end = 16u + table_bytes;
  if (header_end > compressed.size()) {
    return fail("XCTD header extends past end of file");
  }

  std::vector<uint32_t> seg_sizes(segment_count);
  uint64_t total_out = 0;
  const uint8_t* table_ptr = compressed.data() + 16;
  for (uint32_t i = 0; i < segment_count; ++i) {
    seg_sizes[i] = ReadBeBits(table_ptr, size_t(i) * bit_width, bit_width);
    total_out += seg_sizes[i];
  }

  out.clear();
  out.resize(size_t(total_out));

  std::vector<uint8_t> seg_lzx;
  size_t out_offset = 0;
  for (uint32_t i = 0; i < segment_count; ++i) {
    const uint32_t dec_size = seg_sizes[i];
    if (dec_size == 0) continue;

    const size_t seg_start = (i == 0) ? header_end : size_t(i) * zone_size;
    const size_t seg_end = std::min<size_t>(
        compressed.size(), (size_t(i) + 1u) * zone_size);
    if (seg_start + 2 > seg_end) {
      return fail("XCTD segment truncated at header");
    }

    const uint16_t first = ReadBe16(compressed.data() + seg_start);
    if (first == 0) {
      // Xbox sub_822D5460 stores uncompressed segments with a 0x0000 prefix.
      if (seg_start + 2 + dec_size > seg_end) {
        return fail("XCTD uncompressed segment truncated");
      }
      std::memcpy(out.data() + out_offset,
                  compressed.data() + seg_start + 2,
                  dec_size);
      out_offset += dec_size;
      continue;
    }

    seg_lzx.clear();
    size_t pos = seg_start;
    uint32_t rem_frames = dec_size;
    while (rem_frames > 0 && pos + 2 <= seg_end) {
      const uint16_t chunk_len = ReadBe16(compressed.data() + pos);
      pos += 2;
      if (chunk_len == 0) break;
      if (pos + chunk_len > seg_end) {
        return fail("XCTD LZX chunk extends past zone boundary");
      }
      seg_lzx.insert(seg_lzx.end(),
                     compressed.data() + pos,
                     compressed.data() + pos + chunk_len);
      // LZX bitstreams operate on 16-bit LE words; odd chunk lengths drop the
      // trailing pad byte between frames when concatenated into one stream.
      if ((chunk_len & 1u) != 0u) {
        seg_lzx.push_back(0u);
      }
      pos += chunk_len;
      const uint32_t frame_out = std::min<uint32_t>(rem_frames, 0x8000u);
      rem_frames -= frame_out;
    }

    const int rc = lzx_decompress(seg_lzx.data(), seg_lzx.size(),
                                  out.data() + out_offset, dec_size,
                                  window_size, nullptr, 0);
    if (rc != 0) {
      return fail("XCTD LZX decompression failed (seg=" + std::to_string(i) +
                  ", dec=" + std::to_string(dec_size) +
                  ", in=" + std::to_string(seg_lzx.size()) +
                  ", rc=" + std::to_string(rc) + ")");
    }
    out_offset += dec_size;
  }

  return true;
}

bool PakArchive::LoadFromFile(const std::filesystem::path& path, std::string* error) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    if (error) *error = "Cannot open PAK file: " + path.string();
    return false;
  }
  const std::streamoff sz = in.tellg();
  if (sz < 8) {
    if (error) *error = "PAK file too small: " + path.string();
    return false;
  }
  in.seekg(0, std::ios::beg);
  std::vector<uint8_t> raw(static_cast<size_t>(sz));
  if (!in.read(reinterpret_cast<char*>(raw.data()), sz)) {
    if (error) *error = "Failed reading PAK file: " + path.string();
    return false;
  }
  return LoadFromBytes(std::move(raw), error);
}

bool PakArchive::LoadFromBytes(std::vector<uint8_t> raw_or_pak, std::string* error) {
  entries_.clear();
  index_.clear();
  if (IsXctdBuffer(raw_or_pak)) {
    std::vector<uint8_t> decoded;
    if (!DecompressXctd(raw_or_pak, decoded, error)) {
      return false;
    }
    data_ = std::move(decoded);
  } else {
    data_ = std::move(raw_or_pak);
  }
  return ParsePlainPak(error);
}

bool PakArchive::ParsePlainPak(std::string* error) {
  auto fail = [&](std::string msg) {
    if (error) *error = std::move(msg);
    entries_.clear();
    index_.clear();
    return false;
  };
  if (data_.size() < 9) return fail("PAK buffer too small");
  const uint32_t magic = ReadLe32(data_.data());
  const uint32_t version = ReadLe32(data_.data() + 4);
  if (magic != 0xBAC04AC0u || version != 0u) {
    return fail("Unsupported PAK header magic or version");
  }

  size_t pos = 8;
  struct RawEntry {
    std::string normalized;
    uint32_t size = 0;
    uint64_t filetime = 0;
  };
  std::vector<RawEntry> toc;
  while (pos < data_.size()) {
    const uint8_t flags = data_[pos];
    if (flags & 0x80u) {
      ++pos;
      break;
    }
    if (pos + 2 > data_.size()) return fail("Truncated PAK TOC entry header");
    const uint8_t name_len = data_[pos + 1];
    pos += 2;
    if (name_len == 0 || pos + name_len + 12 > data_.size()) {
      return fail("Truncated PAK TOC entry body");
    }
    std::string_view raw_name(reinterpret_cast<const char*>(data_.data() + pos), name_len);
    pos += name_len;
    const uint32_t size = ReadLe32(data_.data() + pos);
    const uint64_t filetime = ReadLe64(data_.data() + pos + 4);
    pos += 12;
    toc.push_back({NormalizeAssetPath(raw_name), size, filetime});
  }

  entries_.reserve(toc.size());
  for (auto& item : toc) {
    if (pos + 2 > data_.size()) return fail("Truncated PAK alignment padding");
    const uint16_t pad = ReadLe16(data_.data() + pos);
    pos += 2 + pad;
    if (pos + item.size > data_.size()) return fail("Truncated PAK payload");
    PakEntry e;
    e.normalized_name = std::move(item.normalized);
    e.key = LowerAscii(e.normalized_name);
    e.offset = pos;
    e.size = item.size;
    e.filetime = item.filetime;
    pos += item.size;
    index_[e.key] = entries_.size();
    entries_.push_back(std::move(e));
  }

  return true;
}

const PakEntry* PakArchive::Find(std::string_view normalized_or_raw_path) const {
  const std::string key = LowerAscii(NormalizeAssetPath(normalized_or_raw_path));
  const auto it = index_.find(key);
  if (it == index_.end()) return nullptr;
  return &entries_[it->second];
}

std::span<const uint8_t> PakArchive::Bytes(const PakEntry& entry) const {
  return std::span<const uint8_t>(data_.data() + entry.offset, entry.size);
}

bool PakMountSet::Mount(const std::filesystem::path& pak_path, std::string* error) {
  std::error_code ec;
  const auto canon = std::filesystem::weakly_canonical(pak_path, ec);
  const std::string source_key = LowerAscii((ec ? pak_path : canon).generic_string());
  for (const auto& existing : archives_) {
    if (existing.source_key == source_key) return true;
  }

  PakArchive archive;
  if (!archive.LoadFromFile(pak_path, error)) return false;
  archives_.push_back({source_key, std::move(archive)});
  return true;
}

void PakMountSet::Clear() {
  archives_.clear();
}

std::optional<PakMountSet::LookupResult> PakMountSet::Find(std::string_view path) const {
  const std::string key = LowerAscii(NormalizeAssetPath(path));
  // Later mounted archives override earlier ones (e.g., <lang>.pak overrides main.pak).
  for (size_t i = archives_.size(); i > 0; --i) {
    const size_t arch_idx = i - 1;
    const auto& entries = archives_[arch_idx].archive.Entries();
    if (const PakEntry* found = archives_[arch_idx].archive.Find(key)) {
      const size_t entry_idx = size_t(found - entries.data());
      return LookupResult{arch_idx, entry_idx, found, archives_[arch_idx].archive.Bytes(*found)};
    }
  }
  return std::nullopt;
}

std::vector<PakMountSet::FindEntry> PakMountSet::FindMatching(std::string_view pattern) const {
  const std::string norm = LowerAscii(NormalizeAssetPath(pattern));
  std::string_view dir_prefix;
  std::string_view file_pat = norm;
  if (const size_t slash = norm.rfind('/'); slash != std::string::npos) {
    dir_prefix = std::string_view(norm).substr(0, slash + 1);
    file_pat = std::string_view(norm).substr(slash + 1);
  }

  std::vector<FindEntry> out;
  std::set<std::string> seen;
  for (size_t i = archives_.size(); i > 0; --i) {
    const auto& entries = archives_[i - 1].archive.Entries();
    for (const auto& e : entries) {
      if (!dir_prefix.empty() && !e.key.starts_with(dir_prefix)) continue;
      const std::string_view rest = std::string_view(e.key).substr(dir_prefix.size());
      if (const size_t next_slash = rest.find('/'); next_slash != std::string_view::npos) {
        const std::string_view dir_lower = rest.substr(0, next_slash);
        if (WildcardMatchLower(file_pat, dir_lower) && seen.emplace(dir_lower).second) {
          const std::string_view orig_rest = std::string_view(e.normalized_name).substr(dir_prefix.size());
          out.push_back({std::string(orig_rest.substr(0, next_slash)), true, 0, e.filetime});
        }
      } else if (WildcardMatchLower(file_pat, rest) && seen.emplace(rest).second) {
        const std::string_view orig_rest = std::string_view(e.normalized_name).substr(dir_prefix.size());
        out.push_back({std::string(orig_rest), false, e.size, e.filetime});
      }
    }
  }
  return out;
}

}  // namespace pvz::io
