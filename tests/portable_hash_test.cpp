#include "portable_hash.h"
#include <algorithm>
#include <cstdio>
#include <string>

using pvz::HashAlgorithm;
using pvz::PortableHasher;

static bool Check(HashAlgorithm algorithm, const std::string& input, size_t step, const char* expected) {
  PortableHasher hasher(algorithm);
  for (size_t at = 0; at < input.size(); at += step)
    hasher.Update(input.data() + at, std::min(step, input.size() - at));
  const auto actual = hasher.Hex();
  if (actual == expected) return true;
  std::fprintf(stderr, "expected %s, got %s\n", expected, actual.c_str());
  return false;
}

int main() {
  const std::string two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  const std::string million(1000000, 'a');
  bool ok = true;
  ok &= Check(HashAlgorithm::kSha1, "", 1, "da39a3ee5e6b4b0d3255bfef95601890afd80709");
  ok &= Check(HashAlgorithm::kSha1, "abc", 1, "a9993e364706816aba3e25717850c26c9cd0d89d");
  ok &= Check(HashAlgorithm::kSha1, two_blocks, 7, "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
  ok &= Check(HashAlgorithm::kSha1, million, 4096, "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
  ok &= Check(HashAlgorithm::kSha256, "", 1, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  ok &= Check(HashAlgorithm::kSha256, "abc", 1, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  ok &= Check(HashAlgorithm::kSha256, two_blocks, 7, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  ok &= Check(HashAlgorithm::kSha256, million, 4096, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  return ok ? 0 : 1;
}
