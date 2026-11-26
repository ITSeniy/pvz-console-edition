#include "net/state_hash.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

#include "guest_layout.h"

namespace pvz::net {

namespace {

constexpr uint64_t kFnvBasis = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

struct Fnv64 {
  uint64_t value = kFnvBasis;

  void Byte(uint8_t b) {
    value ^= b;
    value *= kFnvPrime;
  }

  void Word(uint32_t word) {
    Byte(static_cast<uint8_t>((word >> 24) & 0xFF));
    Byte(static_cast<uint8_t>((word >> 16) & 0xFF));
    Byte(static_cast<uint8_t>((word >> 8) & 0xFF));
    Byte(static_cast<uint8_t>(word & 0xFF));
  }
};

bool InBounds(uint32_t addr, uint64_t size, size_t memory_size) {
  if (addr < 0x10000u) return false;
  const uint64_t limit = memory_size ? uint64_t(memory_size) : (uint64_t(1) << 32);
  if (size > limit || uint64_t(addr) > limit - size) return false;
  return true;
}

uint32_t ReadBe32(const uint8_t* base, uint32_t addr) {
  return (uint32_t(base[addr]) << 24) | (uint32_t(base[addr + 1]) << 16) |
         (uint32_t(base[addr + 2]) << 8) | uint32_t(base[addr + 3]);
}

struct PoolSpec {
  const char* name;
  uint32_t offset;
  uint32_t stride;
  uint32_t type;
  uint32_t x;
  uint32_t y;
  uint32_t health;
  uint32_t state;
  uint32_t dead;
};

constexpr uint32_t kNoHealth = std::numeric_limits<uint32_t>::max();
constexpr std::array<PoolSpec, 4> kPools{{
    {"plants", 0x114, 0x16C, 0x40, 0x24, 0x28, 0x5C, 0x58, 0x15D},
    {"zombies", 0xF8, 0x184, 0x40, 0x48, 0x4C, 0xE4, 0x44, 0x108},
    {"projectiles", 0x130, 0xB0, 0x78, 0x4C, 0x50, kNoHealth, 0x74, 0x6C},
    {"coins", 0x14C, 0xC8, 0x80, 0x40, 0x44, kNoHealth, 0x84, 0x5C},
}};

void HashPool(const uint8_t* base, size_t memory_size, uint32_t board, const PoolSpec& pool,
              Fnv64& digest) {
  const uint32_t array = board + pool.offset;
  if (!InBounds(array, 24, memory_size)) {
    digest.Byte(0);
    return;
  }
  const uint32_t block = ReadBe32(base, array);
  const uint32_t used = ReadBe32(base, array + 4);
  const uint32_t capacity = ReadBe32(base, array + 8);
  const uint32_t allocated = ReadBe32(base, array + 16);
  const uint32_t next_key = ReadBe32(base, array + 20);
  if (used > capacity || allocated > used || capacity > 65536u ||
      (used && !InBounds(block, uint64_t(used) * pool.stride, memory_size))) {
    digest.Byte(0);
    return;
  }
  digest.Byte(1);
  digest.Word(used);
  digest.Word(allocated);
  digest.Word(next_key);

  uint32_t live_count = 0;
  for (uint32_t i = 0; i < used; ++i) {
    const uint32_t item = block + i * pool.stride;
    const uint32_t id = ReadBe32(base, item + pool.stride - 4);
    if (!(id & 0xFFFF0000u)) continue;
    if (base[item + pool.dead]) continue;
    ++live_count;
    digest.Word(id);
    digest.Word(ReadBe32(base, item + pool.type));
    digest.Word(ReadBe32(base, item + pool.x));
    digest.Word(ReadBe32(base, item + pool.y));
    digest.Word(pool.health == kNoHealth ? 0u : ReadBe32(base, item + pool.health));
    digest.Word(ReadBe32(base, item + pool.state));
  }
  digest.Word(live_count);
}

void HashGamepadControls(const uint8_t* base, size_t memory_size, uint32_t controls,
                         Fnv64& digest) {
  if (!controls || !InBounds(controls, 0xF8, memory_size)) {
    digest.Byte(0);
    return;
  }
  digest.Byte(1);
  digest.Word(ReadBe32(base, controls + 0xA0));  // user_index
  digest.Word(ReadBe32(base, controls + 0x58));  // cursor_x
  digest.Word(ReadBe32(base, controls + 0x5C));  // cursor_y
  digest.Word(ReadBe32(base, controls + 0x68));  // state
  digest.Word(ReadBe32(base, controls + 0xBC));  // selected_packet
}

std::string Hex64(uint64_t v) {
  std::ostringstream oss;
  oss << std::hex << std::setfill('0') << std::setw(16) << v;
  return oss.str();
}

std::string PoolDumpJson(const uint8_t* base, size_t memory_size, uint32_t board,
                         const PoolSpec& pool) {
  const uint32_t array = board + pool.offset;
  if (!InBounds(array, 24, memory_size)) return R"({"valid":false})";
  const uint32_t block = ReadBe32(base, array);
  const uint32_t used = ReadBe32(base, array + 4);
  const uint32_t capacity = ReadBe32(base, array + 8);
  const uint32_t allocated = ReadBe32(base, array + 16);
  const uint32_t next_key = ReadBe32(base, array + 20);
  if (used > capacity || allocated > used || capacity > 65536u ||
      (used && !InBounds(block, uint64_t(used) * pool.stride, memory_size))) {
    return R"({"valid":false})";
  }
  std::array<Fnv64, 7> hashes{};
  uint32_t count = 0;
  uint32_t found = 0;
  for (uint32_t i = 0; i < used; ++i) {
    const uint32_t item = block + i * pool.stride;
    const uint32_t id = ReadBe32(base, item + pool.stride - 4);
    if (!(id & 0xFFFF0000u)) continue;
    ++found;
    if (base[item + pool.dead]) continue;
    ++count;
    const std::array<uint32_t, 6> words{
        id,
        ReadBe32(base, item + pool.type),
        ReadBe32(base, item + pool.x),
        ReadBe32(base, item + pool.y),
        pool.health == kNoHealth ? 0u : ReadBe32(base, item + pool.health),
        ReadBe32(base, item + pool.state),
    };
    for (size_t j = 0; j < words.size(); ++j) {
      hashes[j].Word(words[j]);
      hashes[6].Word(words[j]);
    }
  }
  std::ostringstream oss;
  oss << "{\"valid\":" << (found == allocated ? "true" : "false")
      << ",\"count\":" << count
      << ",\"allocated\":" << allocated
      << ",\"used\":" << used
      << ",\"next_key\":" << next_key
      << ",\"hash\":\"" << Hex64(hashes[6].value) << "\""
      << ",\"ids\":\"" << Hex64(hashes[0].value) << "\""
      << ",\"type\":\"" << Hex64(hashes[1].value) << "\""
      << ",\"x\":\"" << Hex64(hashes[2].value) << "\""
      << ",\"y\":\"" << Hex64(hashes[3].value) << "\""
      << ",\"health\":\"" << Hex64(hashes[4].value) << "\""
      << ",\"state\":\"" << Hex64(hashes[5].value) << "\"}";
  return oss.str();
}

}  // namespace

uint64_t ComputeNetStateHash(const uint8_t* base) {
  return ComputeNetStateHashBounded(base, 0, kDefaultAppGlobalAddr, kDefaultRngAddr);
}

uint64_t ComputeNetStateHashBounded(const uint8_t* base, size_t memory_size,
                                    uint32_t app_global_addr, uint32_t rng_addr) {
  if (!base) return 0;
  Fnv64 digest;

  // 1. MT19937 RNG state (625 words: 624 state + index at +0x9C0).
  if (InBounds(rng_addr, 0x9C4, memory_size)) {
    for (uint32_t off = 0; off < 0x9C4; off += 4) {
      digest.Word(ReadBe32(base, rng_addr + off));
    }
  }

  // 2. LawnApp (game_mode +0x9CC, game_scene +0x9D0).
  uint32_t app = 0;
  if (InBounds(app_global_addr, 4, memory_size)) {
    app = ReadBe32(base, app_global_addr);
  }
  if (!app || !InBounds(app, 0x9D4, memory_size)) {
    digest.Byte(0);
    return digest.value;
  }
  digest.Byte(1);
  digest.Word(ReadBe32(base, app + 0x9CC));  // game_mode
  digest.Word(ReadBe32(base, app + 0x9D0));  // game_scene

  // 3. Board (app + 0x900).
  const uint32_t candidate = ReadBe32(base, app + 0x900);
  const uint32_t board =
      (candidate && InBounds(candidate, 0x5884, memory_size) &&
       ReadBe32(base, candidate) == pvz::layout::kBoard)
          ? candidate
          : 0u;
  if (!board) {
    digest.Byte(0);
    return digest.value;
  }
  digest.Byte(1);
  digest.Byte(base[board + 0x1D9] ? 1 : 0);      // paused
  digest.Word(ReadBe32(base, board + 0x55F4));    // sun
  digest.Word(ReadBe32(base, board + 0x55F8));    // sun_p2

  for (const auto& pool : kPools) {
    HashPool(base, memory_size, board, pool, digest);
  }

  // 4. GamepadControls P1 (+0x1B0) and P2 (+0x1B4).
  HashGamepadControls(base, memory_size, ReadBe32(base, board + 0x1B0), digest);
  HashGamepadControls(base, memory_size, ReadBe32(base, board + 0x1B4), digest);

  return digest.value;
}

bool WriteNetDesyncDump(const uint8_t* base, uint32_t tick, uint64_t local_hash,
                        uint64_t remote_hash, const std::string& path,
                        size_t memory_size, uint32_t app_global_addr, uint32_t rng_addr) {
  if (path.empty()) return false;
  std::error_code ec;
  const std::filesystem::path target(path);
  if (target.has_parent_path()) {
    std::filesystem::create_directories(target.parent_path(), ec);
  }
  std::ofstream out(target, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) return false;

  Fnv64 rng;
  uint32_t rng_index = 0;
  if (base && InBounds(rng_addr, 0x9C4, memory_size)) {
    for (uint32_t off = 0; off < 0x9C4; off += 4) rng.Word(ReadBe32(base, rng_addr + off));
    rng_index = ReadBe32(base, rng_addr + 0x9C0);
  }

  uint32_t app = 0;
  if (base && InBounds(app_global_addr, 4, memory_size)) {
    app = ReadBe32(base, app_global_addr);
  }
  const bool has_app = app && InBounds(app, 0x9D4, memory_size);
  const uint32_t mode = has_app ? ReadBe32(base, app + 0x9CC) : 0;
  const uint32_t scene = has_app ? ReadBe32(base, app + 0x9D0) : 0;
  const uint32_t candidate = has_app ? ReadBe32(base, app + 0x900) : 0;
  const uint32_t board =
      (candidate && InBounds(candidate, 0x5884, memory_size) &&
       ReadBe32(base, candidate) == pvz::layout::kBoard)
          ? candidate
          : 0u;

  out << "{\"record\":\"net_desync\",\"tick\":" << tick
      << ",\"local_hash\":\"" << Hex64(local_hash) << "\""
      << ",\"remote_hash\":\"" << Hex64(remote_hash) << "\""
      << ",\"mode\":" << mode
      << ",\"scene\":" << scene
      << ",\"board\":" << (board ? "true" : "false")
      << ",\"paused\":" << ((board && base[board + 0x1D9]) ? "true" : "false")
      << ",\"sun\":" << (board ? int32_t(ReadBe32(base, board + 0x55F4)) : 0)
      << ",\"sun_p2\":" << (board ? int32_t(ReadBe32(base, board + 0x55F8)) : 0)
      << ",\"rng_index\":" << rng_index
      << ",\"rng_hash\":\"" << Hex64(rng.value) << "\"";

  for (const auto& pool : kPools) {
    out << ",\"" << pool.name << "\":"
        << (board ? PoolDumpJson(base, memory_size, board, pool) : "null");
  }
  out << "}\n";
  out.flush();
  return static_cast<bool>(out);
}

}  // namespace pvz::net
