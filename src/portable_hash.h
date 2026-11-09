#pragma once
// SHA-1 and SHA-256 for platforms without the Windows CNG hash API.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pvz {
enum class HashAlgorithm { kSha1, kSha256 };

class PortableHasher {
 public:
  explicit PortableHasher(HashAlgorithm algorithm) : algorithm_(algorithm) {
    if (algorithm == HashAlgorithm::kSha1)
      state_ = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    else
      state_ = {0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
                0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19};
  }
  void Update(const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    total_ += size;
    while (size) {
      if (!used_ && size >= block_.size()) {
        Compress(bytes);
        bytes += block_.size();
        size -= block_.size();
        continue;
      }
      block_[used_++] = *bytes++;
      --size;
      if (used_ == block_.size()) {
        Compress(block_.data());
        used_ = 0;
      }
    }
  }
  std::vector<unsigned char> Digest() {
    const uint64_t bits = total_ * 8;
    const unsigned char one = 0x80, zero = 0;
    Update(&one, 1);
    while (used_ != 56) Update(&zero, 1);
    unsigned char length[8];
    for (int i = 0; i < 8; ++i) length[i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
    Update(length, sizeof(length));
    const size_t words = algorithm_ == HashAlgorithm::kSha1 ? 5 : 8;
    std::vector<unsigned char> digest;
    for (size_t i = 0; i < words; ++i)
      for (int shift = 24; shift >= 0; shift -= 8)
        digest.push_back(static_cast<unsigned char>(state_[i] >> shift));
    return digest;
  }
  std::string Hex() {
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    for (auto byte : Digest()) { result += hex[byte >> 4]; result += hex[byte & 15]; }
    return result;
  }

 private:
  static uint32_t Left(uint32_t value, int bits) { return (value << bits) | (value >> (32 - bits)); }
  static uint32_t Right(uint32_t value, int bits) { return (value >> bits) | (value << (32 - bits)); }
  static uint32_t Word(const unsigned char* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  }
  void Compress(const unsigned char* block) {
    if (algorithm_ == HashAlgorithm::kSha1) CompressSha1(block);
    else CompressSha256(block);
  }
  void CompressSha1(const unsigned char* block) {
    std::array<uint32_t, 80> w;
    for (int i = 0; i < 16; ++i) w[i] = Word(block + i * 4);
    for (int i = 16; i < 80; ++i) w[i] = Left(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4];
    for (int i = 0; i < 80; ++i) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      const uint32_t next = Left(a, 5) + f + e + k + w[i];
      e = d; d = c; c = Left(b, 30); b = a; a = next;
    }
    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d; state_[4] += e;
  }
  void CompressSha256(const unsigned char* block) {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::array<uint32_t, 64> w;
    for (int i = 0; i < 16; ++i) w[i] = Word(block + i * 4);
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Right(w[i - 15], 7) ^ Right(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Right(w[i - 2], 17) ^ Right(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    auto v = state_;
    for (int i = 0; i < 64; ++i) {
      const uint32_t s1 = Right(v[4], 6) ^ Right(v[4], 11) ^ Right(v[4], 25);
      const uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
      const uint32_t t1 = v[7] + s1 + ch + k[i] + w[i];
      const uint32_t s0 = Right(v[0], 2) ^ Right(v[0], 13) ^ Right(v[0], 22);
      const uint32_t maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
      const uint32_t t2 = s0 + maj;
      v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1;
      v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; ++i) state_[i] += v[i];
  }

  HashAlgorithm algorithm_;
  std::array<uint32_t, 8> state_{};
  std::array<unsigned char, 64> block_{};
  size_t used_ = 0;
  uint64_t total_ = 0;
};
}  // namespace pvz
