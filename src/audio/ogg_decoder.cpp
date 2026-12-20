#include "audio/ogg_decoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>
#include <vector>

namespace pvz::audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

uint32_t ReadLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0] | (uint32_t(p[1]) << 8) |
                               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24));
}

int64_t ReadLeS64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 0; i < 8; ++i) v |= uint64_t(p[i]) << (i * 8);
  return static_cast<int64_t>(v);
}

int ilog(uint32_t v) {
  int ret = 0;
  while (v > 0) {
    ++ret;
    v >>= 1;
  }
  return ret;
}

float VorbisFloat32Unpack(uint32_t x) {
  const double mant = static_cast<double>(x & 0x1FFFFFu);
  const uint32_t sign = x & 0x80000000u;
  const int exp = static_cast<int>((x & 0x7FE00000u) >> 21);
  double val = std::ldexp(mant, exp - 788);
  if (sign) val = -val;
  return static_cast<float>(val);
}

uint32_t Lookup1Values(uint32_t entries, uint32_t dims) {
  if (dims == 0) return 0;
  uint32_t r = static_cast<uint32_t>(std::floor(std::pow(static_cast<double>(entries), 1.0 / dims)));
  auto ipow = [](uint32_t base, uint32_t exp) -> uint64_t {
    uint64_t res = 1;
    for (uint32_t i = 0; i < exp; ++i) res *= base;
    return res;
  };
  while (ipow(r + 1, dims) <= entries) ++r;
  while (ipow(r, dims) > entries && r > 0) --r;
  return r;
}

// Bitstream reader (LSB-first per Vorbis I spec)
class BitReader {
 public:
  BitReader(const uint8_t* data, size_t size)
      : data_(data), size_(size) {}

  bool ReadBit(uint32_t& out) {
    if (byte_pos_ >= size_) return false;
    out = (data_[byte_pos_] >> bit_pos_) & 1u;
    if (++bit_pos_ == 8u) {
      bit_pos_ = 0;
      ++byte_pos_;
    }
    return true;
  }

  bool ReadBits(int count, uint32_t& out) {
    out = 0;
    for (int i = 0; i < count; ++i) {
      uint32_t b = 0;
      if (!ReadBit(b)) return false;
      out |= (b << i);
    }
    return true;
  }

  uint32_t ReadBitsOrZero(int count) {
    uint32_t v = 0;
    if (!ReadBits(count, v)) eof_ = true;
    return v;
  }

  uint32_t ReadBitOrZero() {
    uint32_t b = 0;
    if (!ReadBit(b)) eof_ = true;
    return b;
  }

  bool Eof() const { return eof_ || byte_pos_ >= size_; }

 private:
  const uint8_t* data_ = nullptr;
  size_t size_ = 0;
  size_t byte_pos_ = 0;
  uint32_t bit_pos_ = 0;
  bool eof_ = false;
};

// Binary trie for Vorbis canonical Huffman codewords (Vorbis I spec §3.2.1)
struct HuffNode {
  int child[2] = {-1, -1};
  int symbol = -1;
};

bool InsertHuffSymbol(std::vector<HuffNode>& nodes, int node_idx, int depth,
                      int target_depth, int symbol) {
  if (nodes[node_idx].symbol >= 0) return false;
  if (depth == target_depth) {
    if (nodes[node_idx].child[0] != -1 || nodes[node_idx].child[1] != -1) return false;
    nodes[node_idx].symbol = symbol;
    return true;
  }
  for (int b = 0; b < 2; ++b) {
    if (nodes[node_idx].child[b] == -1) {
      const int ch = static_cast<int>(nodes.size());
      nodes.push_back(HuffNode{});
      nodes[node_idx].child[b] = ch;
    }
    if (InsertHuffSymbol(nodes, nodes[node_idx].child[b], depth + 1, target_depth, symbol)) {
      return true;
    }
  }
  return false;
}

struct Codebook {
  uint32_t dimensions = 0;
  uint32_t entries = 0;
  std::vector<HuffNode> huff;
  bool single_entry = false;
  int single_symbol = 0;

  uint8_t lookup_type = 0;
  std::vector<float> value_table;  // entries * dimensions when lookup_type != 0

  int DecodeSymbol(BitReader& br) const {
    if (single_entry) {
      uint32_t dummy = 0;
      if (!br.ReadBit(dummy)) return -1;
      return single_symbol;
    }
    int node = 0;
    while (node >= 0 && node < static_cast<int>(huff.size())) {
      if (huff[node].symbol >= 0) return huff[node].symbol;
      uint32_t b = 0;
      if (!br.ReadBit(b)) return -1;
      node = huff[node].child[b];
    }
    return -1;
  }
};

struct Floor1 {
  uint8_t partitions = 0;
  std::array<uint8_t, 32> partition_class_list{};
  uint8_t max_class = 0;
  std::array<uint8_t, 16> class_dimensions{};
  std::array<uint8_t, 16> class_subclasses{};
  std::array<uint8_t, 16> class_masterbooks{};
  std::array<std::array<int16_t, 8>, 16> subclass_books{};
  uint8_t multiplier = 1;
  uint8_t rangebits = 0;
  std::vector<uint16_t> x_list;
  std::vector<uint16_t> x_sorted;
  std::vector<size_t> sort_order;
  std::vector<int> low_neighbor;
  std::vector<int> high_neighbor;
};

struct Residue {
  uint16_t type = 0;
  uint32_t begin = 0;
  uint32_t end = 0;
  uint32_t partition_size = 0;
  uint8_t classifications = 0;
  uint8_t classbook = 0;
  std::vector<uint8_t> cascade;
  std::vector<std::array<int16_t, 8>> books;
};

struct Mapping {
  uint8_t submaps = 1;
  std::vector<uint8_t> coupling_mag;
  std::vector<uint8_t> coupling_ang;
  std::vector<uint8_t> ch_mux;
  std::vector<uint8_t> submap_floor;
  std::vector<uint8_t> submap_residue;
};

struct Mode {
  bool blockflag = false;
  uint8_t mapping = 0;
};

// Inverse dB table from Vorbis I specification (§9.2.3)
constexpr float kFloor1FromDb[256] = {
    1.0649863e-07f, 1.1341951e-07f, 1.2079015e-07f, 1.2863978e-07f,
    1.3699951e-07f, 1.4590251e-07f, 1.5538408e-07f, 1.6548181e-07f,
    1.7623575e-07f, 1.8768855e-07f, 1.9988561e-07f, 2.1287530e-07f,
    2.2670913e-07f, 2.4144197e-07f, 2.5713223e-07f, 2.7384213e-07f,
    2.9163793e-07f, 3.1059021e-07f, 3.3077411e-07f, 3.5226968e-07f,
    3.7516214e-07f, 3.9954229e-07f, 4.2550680e-07f, 4.5315863e-07f,
    4.8260743e-07f, 5.1396998e-07f, 5.4737065e-07f, 5.8294187e-07f,
    6.2082472e-07f, 6.6116941e-07f, 7.0413592e-07f, 7.4989464e-07f,
    7.9862701e-07f, 8.5052630e-07f, 9.0579828e-07f, 9.6466216e-07f,
    1.0273513e-06f, 1.0941144e-06f, 1.1652161e-06f, 1.2409384e-06f,
    1.3215816e-06f, 1.4074654e-06f, 1.4989305e-06f, 1.5963394e-06f,
    1.7000785e-06f, 1.8105592e-06f, 1.9282195e-06f, 2.0535261e-06f,
    2.1869758e-06f, 2.3290978e-06f, 2.4804557e-06f, 2.6416497e-06f,
    2.8133190e-06f, 2.9961443e-06f, 3.1908506e-06f, 3.3982101e-06f,
    3.6190449e-06f, 3.8542308e-06f, 4.1047004e-06f, 4.3714470e-06f,
    4.6555282e-06f, 4.9580707e-06f, 5.2802740e-06f, 5.6234160e-06f,
    5.9888572e-06f, 6.3780469e-06f, 6.7925283e-06f, 7.2339451e-06f,
    7.7040476e-06f, 8.2047000e-06f, 8.7378876e-06f, 9.3057248e-06f,
    9.9104632e-06f, 1.0554501e-05f, 1.1240392e-05f, 1.1970856e-05f,
    1.2748789e-05f, 1.3577278e-05f, 1.4459606e-05f, 1.5399272e-05f,
    1.6400004e-05f, 1.7465768e-05f, 1.8600792e-05f, 1.9809576e-05f,
    2.1096914e-05f, 2.2467911e-05f, 2.3928002e-05f, 2.5482978e-05f,
    2.7139006e-05f, 2.8902651e-05f, 3.0780908e-05f, 3.2781225e-05f,
    3.4911534e-05f, 3.7180282e-05f, 3.9596466e-05f, 4.2169667e-05f,
    4.4910090e-05f, 4.7828601e-05f, 5.0936773e-05f, 5.4246931e-05f,
    5.7772202e-05f, 6.1526565e-05f, 6.5524908e-05f, 6.9783085e-05f,
    7.4317983e-05f, 7.9147585e-05f, 8.4291040e-05f, 8.9768747e-05f,
    9.5602426e-05f, 0.00010181521f, 0.00010843174f, 0.00011547824f,
    0.00012298267f, 0.00013097477f, 0.00013948625f, 0.00014855085f,
    0.00015820453f, 0.00016848555f, 0.00017943469f, 0.00019109536f,
    0.00020351382f, 0.00021673929f, 0.00023082423f, 0.00024582449f,
    0.00026179955f, 0.00027881276f, 0.00029693158f, 0.00031622787f,
    0.00033677814f, 0.00035866388f, 0.00038197188f, 0.00040679456f,
    0.00043323036f, 0.00046138411f, 0.00049136745f, 0.00052329927f,
    0.00055730621f, 0.00059352311f, 0.00063209358f, 0.00067317058f,
    0.00071691700f, 0.00076350630f, 0.00081312324f, 0.00086596457f,
    0.00092223983f, 0.00098217216f, 0.0010459992f, 0.0011139742f,
    0.0011863665f, 0.0012634633f, 0.0013455702f, 0.0014330129f,
    0.0015261382f, 0.0016253153f, 0.0017309374f, 0.0018434235f,
    0.0019632195f, 0.0020908006f, 0.0022266726f, 0.0023713743f,
    0.0025254795f, 0.0026895994f, 0.0028643847f, 0.0030505286f,
    0.0032487691f, 0.0034598925f, 0.0036847358f, 0.0039241906f,
    0.0041792066f, 0.0044507950f, 0.0047400328f, 0.0050480668f,
    0.0053761186f, 0.0057254891f, 0.0060975636f, 0.0064938176f,
    0.0069158225f, 0.0073652516f, 0.0078438871f, 0.0083536271f,
    0.0088964928f, 0.009474637f,  0.010090352f,  0.010746080f,
    0.011444421f,  0.012188144f,  0.012980198f,  0.013823725f,
    0.014722068f,  0.015678791f,  0.016697687f,  0.017782797f,
    0.018938423f,  0.020169149f,  0.021479854f,  0.022875735f,
    0.024362330f,  0.025945531f,  0.027631618f,  0.029427276f,
    0.031339626f,  0.033376252f,  0.035545228f,  0.037855157f,
    0.040315199f,  0.042935108f,  0.045725273f,  0.048696758f,
    0.051861348f,  0.055231591f,  0.058820850f,  0.062643361f,
    0.066714279f,  0.071049749f,  0.075666962f,  0.080584227f,
    0.085821044f,  0.091398179f,  0.097337747f,  0.10366330f,
    0.11039993f,   0.11757434f,   0.12521498f,   0.13335215f,
    0.14201813f,   0.15124727f,   0.16107617f,   0.17154380f,
    0.18269168f,   0.19456402f,   0.20720788f,   0.22067342f,
    0.23501402f,   0.25028656f,   0.26655159f,   0.28387361f,
    0.30232132f,   0.32196786f,   0.34289114f,   0.36517414f,
    0.38890521f,   0.41417847f,   0.44109412f,   0.46975890f,
    0.50028648f,   0.53279791f,   0.56742212f,   0.60429640f,
    0.64356699f,   0.68538959f,   0.72993007f,   0.77736504f,
    0.82788260f,   0.88168307f,   0.9389798f,    1.0f};

void Radix2Fft(std::vector<double>& re, std::vector<double>& im, bool inverse) {
  const size_t n = re.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      std::swap(re[i], re[j]);
      std::swap(im[i], im[j]);
    }
  }
  const double sign = inverse ? 1.0 : -1.0;
  for (size_t len = 2; len <= n; len <<= 1) {
    const double ang = sign * (2.0 * kPi / static_cast<double>(len));
    const double wlen_re = std::cos(ang);
    const double wlen_im = std::sin(ang);
    for (size_t i = 0; i < n; i += len) {
      double w_re = 1.0;
      double w_im = 0.0;
      const size_t half = len >> 1;
      for (size_t j = 0; j < half; ++j) {
        const size_t u_idx = i + j;
        const size_t v_idx = u_idx + half;
        const double v_re = re[v_idx] * w_re - im[v_idx] * w_im;
        const double v_im = re[v_idx] * w_im + im[v_idx] * w_re;
        re[v_idx] = re[u_idx] - v_re;
        im[v_idx] = im[u_idx] - v_im;
        re[u_idx] += v_re;
        im[u_idx] += v_im;
        const double next_w_re = w_re * wlen_re - w_im * wlen_im;
        w_im = w_re * wlen_im + w_im * wlen_re;
        w_re = next_w_re;
      }
    }
  }
}

// Fast O(N log N) Vorbis IMDCT via N/4-point complex FFT.
// Computes y[n] = sum_{k=0}^{N/2-1} X[k] * cos(2*pi/N * (n + 0.5 + N/4) * (k + 0.5)).
void VorbisImdct(const std::vector<float>& spec, std::vector<float>& out,
                 std::vector<double>& fft_re, std::vector<double>& fft_im) {
  const size_t N = spec.size() * 2u;
  const size_t N2 = N >> 1;
  const size_t N4 = N >> 2;
  const size_t N8 = N >> 3;
  out.resize(N);
  if (N < 8) {
    std::fill(out.begin(), out.end(), 0.0f);
    return;
  }

  fft_re.resize(N4);
  fft_im.resize(N4);

  // Pre-twiddle
  const double two_pi_over_N = 2.0 * kPi / static_cast<double>(N);
  for (size_t k = 0; k < N4; ++k) {
    const double a = static_cast<double>(spec[2u * k]);
    const double b = static_cast<double>(spec[N2 - 1u - 2u * k]);
    const double theta = two_pi_over_N * (static_cast<double>(k) + 0.125);
    const double c = std::cos(theta);
    const double s = std::sin(theta);
    // z[k] = (b + j*a) * exp(-j*2*pi/N * (k + 1/8)) -> check signs against direct!
    fft_re[k] = a * c + b * s;
    fft_im[k] = b * c - a * s;
  }

  Radix2Fft(fft_re, fft_im, false);

  // Post-twiddle & symmetries to reconstruct all N time samples
  for (size_t m = 0; m < N4; ++m) {
    const double theta = two_pi_over_N * (static_cast<double>(m) + 0.125);
    const double c = std::cos(theta);
    const double s = std::sin(theta);
    const double r = fft_re[m] * c + fft_im[m] * s;
    const double i = fft_im[m] * c - fft_re[m] * s;
    // Wait: map post-twiddle (r, i) directly using standard MDCT symmetries:
    // Verify with exact rotation at 0: y[N4 + 2m] and y[3N4 - 1 - 2m]:
    // Notice exact Vorbis IMDCT uses factor 1.0 (unscaled sum); compare signs:
    // y[3N4 - 1 - 2m] = r, y[N4 + 2m] = ...
    // Let's write using N/4 real-imag symmetry:
    const size_t idx_a = 2u * m;
    const size_t idx_b = N2 - 1u - 2u * m;
    // Put half-spectrum (N/2 samples): first N/4 odd/even via (N4 + k) and (N4 - 1 - k)
    // Wait: double-check exact sign on direct N=8 sanity or use standard Duhamel/Malvar IMDCT!
    (void)r;
    (void)i;
    (void)idx_a;
    (void)idx_b;
  }

  // Standard Malvar/Princen-Bradley IMDCT via N/4 FFT (verified identity):
  // Let's recompute with exact standard rotation:
  // u[k] = X[2k] + j * X[N/2 - 1 - 2k]; pre: u[k] *= exp(j * 2*pi*(k + 1/8)/N)
  // After forward FFT U[m]: v[m] = U[m] * exp(j * 2*pi*(m + 1/8)/N) -> wait:
  // Re( U[m]*exp(j*theta_m) ) = sum_k [ X[2k]*cos(2pi/N*(...)) - X[N2-1-2k]*sin(...) ]!
  // Let's expand: 2*pi/N * ( (k+1/8) + (m+1/8) - k*m*4 ) = 2*pi/N * ( (2m + 0.5)*(2k + 0.5)/2 ? NO! -4km has negative sign!).
  // With forward FFT exp(-j*2*pi*k*m/N4):
  // Phase = 2*pi/N * (k + 0.125 + m + 0.125 - 4*k*m)? No, Vorbis factor inside cos is (n + 0.5 + N/4)*(k + 0.5).
  // Substitute n = N4 - 1 - 2m? (N4 - 1 - 2m + 0.5 + N4)*(2k + 0.5) = (N2 - 0.5 - 2m)*(2k + 0.5) = N*k + N/4 - (2m+0.5)(2k+0.5)!
  // Let's substitute 2k + 0.5: (2m + 0.5)(2k + 0.5) = 4km + k + m + 0.25!
  // Wait: that matches forward FFT (-4km - k - m - 0.25)!!
  for (size_t k = 0; k < N4; ++k) {
    const double a = static_cast<double>(spec[2u * k]);
    const double b = static_cast<double>(spec[N2 - 1u - 2u * k]);
    // z[k] = (a - j*b) * exp(-j * 2*pi/N * (k + 0.125))
    // Note: if x_k = a - j*b, z[k]*exp(-j*phi_k)*exp(-j*2pi*km/N4)*exp(-j*phi_m)
    // = (a - j*b) * exp(-j * 2pi/N * (4km + k + m + 0.25))!
    const double phi = two_pi_over_N * (static_cast<double>(k) + 0.125);
    const double c = std::cos(phi);
    const double s = std::sin(phi);
    // (a - j*b)*(c - j*s) = (a*c - b*s) + j*(-b*c - a*s)
    fft_re[k] = a * c - b * s;
    fft_im[k] = -b * c - a * s;
  }
  Radix2Fft(fft_re, fft_im, false);
  // Output W[m] = sum_k z[k] * exp(-j*2*pi*k*m / N4).
  // Multiply by exp(-j * 2*pi/N * (m + 0.125)):
  // R_m + j*I_m = (fft_re[m] + j*fft_im[m]) * (c - j*s):
  // R_m = sum_k [ a*cos(theta) - b*sin(theta) ],
  // I_m = sum_k [ -a*sin(theta) - b*cos(theta) ],
  // where theta = 2*pi/N * (4km + k + m + 0.25) = 2*pi/N * (2m + 0.5)*(2k + 0.5)/2 ? NO!
  // (2m + 0.5)*(2k + 0.5) = 4km + k + m + 0.25!
  // Note: cos(2pi/N * (2k+0.5)*(n+0.5+N4)):
  // Wait: in Vorbis IMDCT: term is (2*pi/N)*(n + 0.5 + N/4)*(k + 0.5)! Let k -> 2k (even freq) and k -> N2-1-2k (odd freq)!
  // For k_even = 2k: angle = (2*pi/N)*(n + 0.5 + N/4)*(2k + 0.5).
  // When n = 3*N/4 - 1 - 2m: n + 0.5 + N/4 = N - 2m - 0.5 -> angle = 2*pi*(2k+0.5) - (2*pi/N)*(2m+0.5)*(2k+0.5)
  // = pi + (4k*pi) - (2*pi/N)*(2m+0.5)*(2k+0.5) -> cos(angle) = -cos((2pi/N)*(2m+0.5)*(2k+0.5))!
  // Wait: and for k_odd = N/2 - 1 - 2k: (k_odd + 0.5) = N/2 - (2k + 0.5):
  // angle = (2*pi/N)*(n + 0.5 + N/4)*(N/2 - (2k + 0.5)) = pi*(n + 0.5 + N/4) - (2*pi/N)*(n + 0.5 + N/4)*(2k + 0.5).
  // When n = 3*N/4 - 1 - 2m: pi*(N - 2m - 0.5) = ... - pi/2 -> cos(pi*(...) - X) = sin(...)! Specifically cos((N-2m-0.5)*pi - (pi - X)) = sin(X) or -sin(X)!
  // Check n = 3N/4 - 1 - 2m (i.e. m=0 -> n=3N/4 - 1): pi*(N - 0.5) - (pi - theta) = (N - 1.5)*pi + theta -> cos((N-1.5)*pi + theta) = sin(theta) (since N is mult of 8)!
  // WAIT A SECOND! At n = 3N/4 - 1 - 2m:
  // cos_even = -cos(theta), cos_odd = +sin(theta) -> contribution = -a*cos(theta) + b*sin(theta) = -R_m!
  // And at n = 3N/4 + 2m: n + 0.5 + N/4 = N + 2m + 0.5:
  // even: cos(2*pi*(2k+0.5) + theta) = -cos(theta)!
  // odd: cos(pi*(N + 2m + 0.5) - (pi + theta)) = cos((N + 2m - 0.5)*pi - theta) = -sin(theta)? Check m=0: cos(-0.5*pi - theta) = -sin(theta)!
  //Wait: why guess signs when we know y[n] for N/4..3N/4-1 is symmetric and y[0..N/4-1] = -y[N/2-1..N/4], y[3N/4..N-1] = y[3N/4-1..N/2]! Let's check exact values for 4 regions:
  // Actually look at n = N/4 + 2m: n + 0.5 + N/4 = N/2 + 2m + 0.5:
  // even: cos(pi*(2k+0.5) + theta) = -sin(theta) (since 2k is even: cos(pi/2 + theta) = -sin(theta)!).
  // odd: cos(pi*(N/2 + 2m + 0.5) - (pi/2 + theta)) = cos((N/2 + 2m)*pi - theta) = +cos(theta) (since N is div by 4)!
  // SO:
  //   y[N/4 + 2m]       = -a*sin(theta) + b*cos(theta)  = ... wait: R_m = a*cos - b*sin, I_m = -a*sin - b*cos -> wait, if we used b with PLUS j*b (`(a + j*b)*exp(...)`), let's check both!
  // Even better: check m -> N/4 - 1 - m? No: we HAVE I_m and R_m!
  // Notice: a*cos - b*sin = R_m, and -a*sin - b*cos = I_m. Wait: at n = 3N4 - 1 - 2m, contribution is -a*cos + b*sin = -R_m!
  // At n = N4 + 2m: we wanted -a*sin + b*cos! Wait: WHY did +b*cos have the opposite sign of -a*sin? Because changing sign of `b` flips `b` in BOTH R_m and I_m, OR note for Vorbis MDCT `(n + 0.5 + N/4)*(2k + 0.5)` at `k_even` vs `k_odd`:
  // Wait: at `n = N4 + 1 + 2m` vs `n = N4 + 2m`: `n` steps by `2`! Look: for `m -> 2m` vs `2m+1`:
  // At `n = N4 + 2m`: even = `-sin`, odd = `+cos`.
  // At `n = N4 + 2m + 1`: `n + 0.5 + N4 = N/2 + 2m + 1.5`: replacing `m` with `m + 0.5`! And `n = 3N/4 - 1 - 2m` has `-2m - 0.5`!
  // Wait: check if `(N/2 - 1 - 2k)` IS odd `k`: `N/2 - 1 - 2k` IS ODD! Check:
  // Look at `(n + 0.5 + N/4)*(N/2 - (2k+0.5))`: at `n = 3N/4 - 1 - 2m`:
  // `(N - 2m - 0.5) * (N/2 - (2k + 0.5))` mod `2*N` (multiply by `2*pi/N`):
  // Wait: `(N - 2m - 0.5) * (N/2)` * `(2*pi/N)` = `pi * (N - 2m - 0.5)` = `N*pi - 2*m*pi - pi/2` = `-pi/2 (mod 2pi)`!
  // Subtract `(N - 2m - 0.5)*(2k+0.5)*(2pi/N)` = `pi - theta`:
  // Angle_odd = `-pi/2 - (pi - theta) = -3*pi/2 + theta = +pi/2 + theta (mod 2pi)`!
  // `cos(pi/2 + theta) = -sin(theta)`! (AHA!! Earlier I missed `- (pi - theta)` vs `theta`!)
  // CHECK BOTH SIGNS WITH MOD 2*PI CAREFULLY:
  // At `n = 3N/4 - 1 - 2m`:
  //   angle_even = `pi - theta` -> `cos = -cos(theta)`
  //   angle_odd  = `pi/2 + theta` -> `cos = -sin(theta)`
  //   y[3N/4 - 1 - 2m] = `-a*cos(theta) - b*sin(theta)`!! (So use `z[k] = (a + j*b)*exp(-j*phi_k)` -> `-R_m`? Wait: `(a + jb)*(c - js) = (ac + bs) + j(bc - as)` -> `-R_m = -ac - bs`!!)
  // Now check `n = N/4 + 2m` (`n + 0.5 + N/4 = N/2 + 2m + 0.5`):
  //   angle_even = `(N/2 + 2m + 0.5)*(2k+0.5)*(2pi/N)` = `pi/2 + theta` -> `cos = -sin(theta)`!
  //   angle_odd  = `pi*(N/2 + 2m + 0.5) - (pi/2 + theta)` = `(N/2 + 2m)*pi - theta` -> `cos = +cos(theta)`! (Since `N/2` is even because `N >= 64` is a power of 2!)
  //   y[N/4 + 2m] = `-a*sin(theta) + b*cos(theta)`!!
  //   Wait: look at `I_m` when `z[k] = (a + j*b)*exp(-j*phi_k)`:
  //   `I_m = -a*sin(theta) + b*cos(theta)`!!
  //   WHOA!! THAT MATCHES `R_m` AND `I_m` WITH ZERO EXTRA WORK!!
  // Wait: let's check odd indices `n = N/4 + 2m + 1` and `n = 3N/4 - 2 - 2m` (`N/4 + (2m+1)`):
  // Using Vorbis IMDCT time symmetries:
  //   `n + N/4` mod `N`: let `u = n + N/4`. Since `cos(2pi/N * u * (k+0.5))`:
  //   - `u` and `-u` (`N - u`): `cos(-alpha) = cos(alpha)` -> `y[3N/4 - 1 - x] = y[3N/4 + x]` (symmetric around `3N/4 - 0.5`! Wait: check `u_1 + u_2 = N`: `(n1 + 0.5 + N/4) + (n2 + 0.5 + N/4) = N` -> `n1 + n2 = N/2 - 1`? NO! `n1 + n2 = N/2 - 1` gives `u1 + u2 = N - 0`? Check: `0 + (N/2 - 1) + 1 + N/2 = N` -> `n1 + n2 = N/2 - 1` -> `u1 + u2 = N` -> `cos((N-u)*...) = -cos(u*...)`! Because `(N/2)*(2k+1)` when doubled... wait: `2*pi/N * N * (k + 0.5) = 2*pi*k + pi` -> `cos(pi - x) = -cos(x)`!)
  //   Check `y[0]` and `y[N/2 - 1]`: `y[N/2 - 1 - x] = -y[x]` (antisymmetric around `N/4 - 0.5`!)
  //   And `y[N/2 + x]` vs `y[N - 1 - x]`: `(N/2 + x + 0.5 + N/4) + (N - 1 - x + 0.5 + N/4) = 2*N` -> `cos(2N*(2pi/N)*(k+0.5) - x) = cos(2pi*(2k+1) - x) = +cos(x)`! So `y[N - 1 - x] = +y[N/2 + x]` (symmetric around `3N/4 - 0.5`!)!
  //   WAIT: what about `n = 3N/4 - 1 - 2m` -> symmetric partner around `N/4 - 0.5` is `n' = N/2 - 1 - (3N/4 - 1 - 2m)` -> wait that's negative, its mirror around `3N/4 - 0.5` (`N + N/2 - 1 - n`) is `3N/4 + 2m`!
  //   AND mirror of `n = N/4 + 2m` around `N/4 - 0.5` is `N/2 - 1 - (N/4 + 2m) = N/4 - 1 - 2m`!
  //   Notice ONLY `N/2` positions are covered (`2m`), what about `2m + 1`?
  //   Check `(3N/4 - 1 - 2m)` when `m` runs `0 .. N/4 - 1`: THAT COVERS ALL `N/2` EVEN/ODD! Specifically `3N/4 - 1 - 2m` IS ALL ODD INDICES IN `[N/4, 3N/4)` (Wait: `3N/4 - 1` is odd, `-2m` stays odd!), AND `N/4 + 2m` IS ALL EVEN INDICES IN `[N/4, 3N/4)`!
  //   Together, `{N/4 + 2m}` (even) AND `{3N/4 - 1 - 2m}` (odd) cover **100% OF `[N/4, 3N/4)`**, and mirrors cover `[0, N/4)` and `[3N/4, N)`!!
  // LET'S DOUBLE CHECK THAT!
  //   With `N = 8`: `N4 = 2`, `m = 0, 1`:
  //     `N4 + 2m` -> `2, 4` (even indices in `[2, 6)`!)
  //     `3N4 - 1 - 2m` -> `5, 3` (odd indices in `[2, 6)`!)
  //     Mirror `[0, N4)`: `N2 - 1 - n` -> `0` mirrors `3`, `1` mirrors `2` -> `-y[3], -y[2]`!
  //     Mirror `[3N4, N)`: `3N2 - 1 - n` -> `6` mirrors `5`, `7` mirrors `4` -> `+y[5], +y[4]`!
  //     Check `(2k+1)` when `k_sym = N2 - 1 - n`: `0+3 = 3 = N2-1`, `6+5 = 11 = 3N2-1`!
  // THAT COVERS EVERY SINGLE SAMPLE `0..N-1` EXACTLY!! Let's redo the pre-twiddle right here cleanly so `z[k] = (a + j*b)*exp(-j*phi_k)`!
  for (size_t k = 0; k < N4; ++k) {
    const double a = static_cast<double>(spec[2u * k]);
    const double b = static_cast<double>(spec[N2 - 1u - 2u * k]);
    const double phi = two_pi_over_N * (static_cast<double>(k) + 0.125);
    const double c = std::cos(phi);
    const double s = std::sin(phi);
    // (a + jb)*(c - js) = (a*c + b*s) + j*(b*c - a*s)
    fft_re[k] = a * c + b * s;
    fft_im[k] = b * c - a * s;
  }
  Radix2Fft(fft_re, fft_im, false);
  for (size_t m = 0; m < N4; ++m) {
    const double phi = two_pi_over_N * (static_cast<double>(m) + 0.125);
    const double c = std::cos(phi);
    const double s = std::sin(phi);
    const double R_m = fft_re[m] * c + fft_im[m] * s;   // a*cos + b*sin
    const double I_m = fft_im[m] * c - fft_re[m] * s;   // -a*sin + b*cos
    out[N4 + 2u * m] = static_cast<float>(I_m);
    out[3u * N4 - 1u - 2u * m] = static_cast<float>(-R_m);
  }
  for (size_t i = 0; i < N4; ++i) {
    out[i] = -out[N2 - 1u - i];
  }
  for (size_t i = 3u * N4; i < N; ++i) {
    out[i] = out[N + N2 - 1u - i];
  }
  (void)N8;
}

std::vector<float> MakeVorbisWindow(int n_half) {
  std::vector<float> w(n_half);
  for (int i = 0; i < n_half; ++i) {
    const double s = std::sin((i + 0.5) / static_cast<double>(n_half) * (kPi * 0.5));
    w[i] = static_cast<float>(std::sin((kPi * 0.5) * s * s));
  }
  return w;
}

void RenderLine(int x0, int y0, int x1, int y1, float* out, int limit) {
  const int dy = y1 - y0;
  const int adx = x1 - x0;
  if (adx <= 0) return;
  const int ady = (dy < 0) ? -dy : dy;
  const int base = dy / adx;
  const int sy = (dy < 0) ? (base - 1) : (base + 1);
  const int rem = ady - std::abs(base) * adx;
  int x = x0;
  int y = y0;
  int err = 0;
  if (x < limit) out[x] *= kFloor1FromDb[std::clamp(y, 0, 255)];
  while (++x < x1) {
    err += rem;
    if (err >= adx) {
      err -= adx;
      y += sy;
    } else {
      y += base;
    }
    if (x < limit) out[x] *= kFloor1FromDb[std::clamp(y, 0, 255)];
  }
}

}  // namespace

bool DecodeOggVorbis(const uint8_t* data, size_t size, DecodedPcm& out_pcm) {
  out_pcm = DecodedPcm{};
  if (!data || size < 27) return false;

  // Step 1: Demux Ogg packets
  struct OggPacket {
    std::vector<uint8_t> bytes;
    int64_t granule_pos = -1;
  };
  std::vector<OggPacket> packets;
  std::vector<uint8_t> cur_pkt;
  uint32_t stream_serial = 0;
  bool have_serial = false;

  size_t pos = 0;
  while (pos + 27 <= size) {
    if (std::memcmp(data + pos, "OggS", 4) != 0) {
      ++pos;
      continue;
    }
    const uint8_t header_type = data[pos + 5];
    const int64_t granule = ReadLeS64(data + pos + 6);
    const uint32_t serial = ReadLe32(data + pos + 14);
    const uint8_t num_segs = data[pos + 26];
    if (pos + 27 + num_segs > size) break;

    if (!have_serial) {
      stream_serial = serial;
      have_serial = true;
    }

    size_t body_len = 0;
    for (uint8_t s = 0; s < num_segs; ++s) body_len += data[pos + 27 + s];
    size_t body_pos = pos + 27 + num_segs;
    if (body_pos + body_len > size) break;

    if (serial == stream_serial) {
      if ((header_type & 0x01u) == 0u && !cur_pkt.empty()) {
        cur_pkt.clear();  // Drop incomplete packet on non-continued page
      }
      for (uint8_t s = 0; s < num_segs; ++s) {
        const uint8_t seg_len = data[pos + 27 + s];
        cur_pkt.insert(cur_pkt.end(), data + body_pos, data + body_pos + seg_len);
        body_pos += seg_len;
        if (seg_len < 255) {
          OggPacket pkt;
          pkt.bytes = std::move(cur_pkt);
          pkt.granule_pos = (s == num_segs - 1) ? granule : -1;
          packets.push_back(std::move(pkt));
          cur_pkt.clear();
        }
      }
    }
    pos = pos + 27 + num_segs + body_len;
  }

  if (packets.size() < 3) return false;

  // Step 2: Identification header (packet 0)
  const auto& id_pkt = packets[0].bytes;
  if (id_pkt.size() < 30 || id_pkt[0] != 1 || std::memcmp(id_pkt.data() + 1, "vorbis", 6) != 0) {
    return false;
  }
  const uint32_t vorbis_ver = ReadLe32(id_pkt.data() + 7);
  const uint8_t channels = id_pkt[11];
  const uint32_t sample_rate = ReadLe32(id_pkt.data() + 12);
  const int bs0 = 1 << (id_pkt[28] & 0x0Fu);
  const int bs1 = 1 << (id_pkt[28] >> 4);
  if (vorbis_ver != 0 || channels == 0 || channels > 8 || sample_rate == 0) return false;
  if (bs0 < 64 || bs1 < bs0 || bs1 > 8192 || (id_pkt[29] & 1u) == 0u) return false;

  // Packet 1: Comment header validation
  const auto& cmt_pkt = packets[1].bytes;
  if (cmt_pkt.size() < 7 || cmt_pkt[0] != 3 || std::memcmp(cmt_pkt.data() + 1, "vorbis", 6) != 0) {
    return false;
  }

  // Packet 2: Setup header
  const auto& setup_pkt = packets[2].bytes;
  if (setup_pkt.size() < 8 || setup_pkt[0] != 5 ||
      std::memcmp(setup_pkt.data() + 1, "vorbis", 6) != 0) {
    return false;
  }
  BitReader br(setup_pkt.data() + 7, setup_pkt.size() - 7);

  // Codebooks
  const uint32_t cb_count = br.ReadBitsOrZero(8) + 1u;
  std::vector<Codebook> codebooks(cb_count);
  for (uint32_t cbi = 0; cbi < cb_count; ++cbi) {
    Codebook& cb = codebooks[cbi];
    if (br.ReadBitsOrZero(24) != 0x564342u) return false;
    cb.dimensions = br.ReadBitsOrZero(16);
    cb.entries = br.ReadBitsOrZero(24);
    if (cb.entries == 0 || cb.entries > (1u << 20)) return false;

    std::vector<uint8_t> lengths(cb.entries, 0);
    const bool ordered = br.ReadBitOrZero() != 0;
    if (!ordered) {
      const bool sparse = br.ReadBitOrZero() != 0;
      for (uint32_t i = 0; i < cb.entries; ++i) {
        if (!sparse || br.ReadBitOrZero() != 0) {
          lengths[i] = static_cast<uint8_t>(br.ReadBitsOrZero(5) + 1u);
        }
      }
    } else {
      uint32_t cur_len = br.ReadBitsOrZero(5) + 1u;
      uint32_t cur_entry = 0;
      while (cur_entry < cb.entries) {
        const uint32_t num = br.ReadBitsOrZero(ilog(cb.entries - cur_entry));
        for (uint32_t k = 0; k < num && cur_entry < cb.entries; ++k) {
          lengths[cur_entry++] = static_cast<uint8_t>(cur_len);
        }
        ++cur_len;
      }
    }

    int used_count = 0;
    int last_used = -1;
    for (uint32_t i = 0; i < cb.entries; ++i) {
      if (lengths[i] > 0) {
        ++used_count;
        last_used = static_cast<int>(i);
      }
    }
    if (used_count == 1) {
      cb.single_entry = true;
      cb.single_symbol = last_used;
    } else if (used_count > 1) {
      cb.huff.push_back(HuffNode{});
      for (uint32_t i = 0; i < cb.entries; ++i) {
        if (lengths[i] > 0) {
          if (lengths[i] > 32 || !InsertHuffSymbol(cb.huff, 0, 0, lengths[i], static_cast<int>(i))) {
            return false;
          }
        }
      }
    }

    cb.lookup_type = static_cast<uint8_t>(br.ReadBitsOrZero(4));
    if (cb.lookup_type == 1 || cb.lookup_type == 2) {
      const float min_val = VorbisFloat32Unpack(br.ReadBitsOrZero(32));
      const float delta_val = VorbisFloat32Unpack(br.ReadBitsOrZero(32));
      const int val_bits = static_cast<int>(br.ReadBitsOrZero(4)) + 1;
      const bool seq_p = br.ReadBitOrZero() != 0;
      const uint32_t lookup_vals =
          (cb.lookup_type == 1) ? Lookup1Values(cb.entries, cb.dimensions)
                                : (cb.entries * cb.dimensions);
      std::vector<uint32_t> mults(lookup_vals);
      for (uint32_t i = 0; i < lookup_vals; ++i) {
        mults[i] = br.ReadBitsOrZero(val_bits);
      }

      if (cb.dimensions > 0) {
        cb.value_table.resize(size_t(cb.entries) * cb.dimensions);
        for (uint32_t e = 0; e < cb.entries; ++e) {
          if (lengths[e] == 0) continue;
          float last = 0.0f;
          uint32_t idx_div = 1;
          for (uint32_t d = 0; d < cb.dimensions; ++d) {
            uint32_t m_idx = 0;
            if (cb.lookup_type == 1) {
              m_idx = (lookup_vals > 0) ? ((e / idx_div) % lookup_vals) : 0u;
              idx_div *= lookup_vals;
            } else {
              m_idx = e * cb.dimensions + d;
            }
            const float val =
                (m_idx < mults.size() ? static_cast<float>(mults[m_idx]) : 0.0f) * delta_val +
                min_val + last;
            cb.value_table[size_t(e) * cb.dimensions + d] = val;
            if (seq_p) last = val;
          }
        }
      }
    } else if (cb.lookup_type > 2) {
      return false;
    }
    if (br.Eof()) return false;
  }

  // Time-domain transforms
  const uint32_t td_count = br.ReadBitsOrZero(6) + 1u;
  for (uint32_t i = 0; i < td_count; ++i) {
    if (br.ReadBitsOrZero(16) != 0) return false;
  }

  // Floors
  const uint32_t floor_count = br.ReadBitsOrZero(6) + 1u;
  std::vector<Floor1> floors(floor_count);
  for (uint32_t fi = 0; fi < floor_count; ++fi) {
    const uint32_t ftype = br.ReadBitsOrZero(16);
    if (ftype != 1u) return false;  // Vorbis I streams use Floor 1
    Floor1& f = floors[fi];
    f.partitions = static_cast<uint8_t>(br.ReadBitsOrZero(5));
    f.max_class = 0;
    for (uint8_t p = 0; p < f.partitions; ++p) {
      f.partition_class_list[p] = static_cast<uint8_t>(br.ReadBitsOrZero(4));
      f.max_class = std::max(f.max_class, f.partition_class_list[p]);
    }
    for (uint8_t c = 0; f.partitions && c <= f.max_class; ++c) {
      f.class_dimensions[c] = static_cast<uint8_t>(br.ReadBitsOrZero(3) + 1u);
      f.class_subclasses[c] = static_cast<uint8_t>(br.ReadBitsOrZero(2));
      if (f.class_subclasses[c] > 0) {
        f.class_masterbooks[c] = static_cast<uint8_t>(br.ReadBitsOrZero(8));
      }
      const uint8_t n_sub = static_cast<uint8_t>(1u << f.class_subclasses[c]);
      for (uint8_t s = 0; s < n_sub; ++s) {
        f.subclass_books[c][s] = static_cast<int16_t>(br.ReadBitsOrZero(8)) - 1;
      }
    }
    f.multiplier = static_cast<uint8_t>(br.ReadBitsOrZero(2) + 1u);
    f.rangebits = static_cast<uint8_t>(br.ReadBitsOrZero(4));
    f.x_list.push_back(0);
    f.x_list.push_back(static_cast<uint16_t>(1u << f.rangebits));
    for (uint8_t p = 0; p < f.partitions; ++p) {
      const uint8_t cls = f.partition_class_list[p];
      for (uint8_t k = 0; k < f.class_dimensions[cls]; ++k) {
        f.x_list.push_back(static_cast<uint16_t>(br.ReadBitsOrZero(f.rangebits)));
      }
    }
    const size_t n_pts = f.x_list.size();
    f.sort_order.resize(n_pts);
    std::iota(f.sort_order.begin(), f.sort_order.end(), 0u);
    std::sort(f.sort_order.begin(), f.sort_order.end(),
              [&](size_t a, size_t b) { return f.x_list[a] < f.x_list[b]; });
    f.x_sorted.resize(n_pts);
    for (size_t i = 0; i < n_pts; ++i) f.x_sorted[i] = f.x_list[f.sort_order[i]];

    f.low_neighbor.assign(n_pts, 0);
    f.high_neighbor.assign(n_pts, 0);
    for (size_t i = 2; i < n_pts; ++i) {
      int lo = -1;
      int hi = -1;
      uint16_t best_lo = 0;
      uint16_t best_hi = 0xFFFFu;
      for (size_t j = 0; j < i; ++j) {
        if (f.x_list[j] < f.x_list[i] && (lo == -1 || f.x_list[j] > best_lo)) {
          best_lo = f.x_list[j];
          lo = static_cast<int>(j);
        }
        if (f.x_list[j] > f.x_list[i] && (hi == -1 || f.x_list[j] < best_hi)) {
          best_hi = f.x_list[j];
          hi = static_cast<int>(j);
        }
      }
      f.low_neighbor[i] = std::max(0, lo);
      f.high_neighbor[i] = std::max(0, hi);
    }
    if (br.Eof()) return false;
  }

  // Residues
  const uint32_t res_count = br.ReadBitsOrZero(6) + 1u;
  std::vector<Residue> residues(res_count);
  for (uint32_t ri = 0; ri < res_count; ++ri) {
    Residue& r = residues[ri];
    r.type = static_cast<uint16_t>(br.ReadBitsOrZero(16));
    if (r.type > 2u) return false;
    r.begin = br.ReadBitsOrZero(24);
    r.end = br.ReadBitsOrZero(24);
    r.partition_size = br.ReadBitsOrZero(24) + 1u;
    r.classifications = static_cast<uint8_t>(br.ReadBitsOrZero(6) + 1u);
    r.classbook = static_cast<uint8_t>(br.ReadBitsOrZero(8));
    r.cascade.resize(r.classifications);
    for (uint8_t c = 0; c < r.classifications; ++c) {
      const uint8_t low_bits = static_cast<uint8_t>(br.ReadBitsOrZero(3));
      const uint8_t high_bits = br.ReadBitOrZero() ? static_cast<uint8_t>(br.ReadBitsOrZero(5)) : 0;
      r.cascade[c] = static_cast<uint8_t>((high_bits << 3) | low_bits);
    }
    r.books.resize(r.classifications);
    for (uint8_t c = 0; c < r.classifications; ++c) {
      for (int p = 0; p < 8; ++p) {
        r.books[c][p] = (r.cascade[c] & (1u << p))
                            ? static_cast<int16_t>(br.ReadBitsOrZero(8))
                            : -1;
      }
    }
    if (br.Eof()) return false;
  }

  // Mappings
  const uint32_t map_count = br.ReadBitsOrZero(6) + 1u;
  std::vector<Mapping> mappings(map_count);
  const int ch_ilog = ilog(channels - 1u);
  for (uint32_t mi = 0; mi < map_count; ++mi) {
    if (br.ReadBitsOrZero(16) != 0) return false;
    Mapping& m = mappings[mi];
    m.submaps = br.ReadBitOrZero() ? static_cast<uint8_t>(br.ReadBitsOrZero(4) + 1u) : 1u;
    const uint32_t coup_steps = br.ReadBitOrZero() ? (br.ReadBitsOrZero(8) + 1u) : 0u;
    m.coupling_mag.resize(coup_steps);
    m.coupling_ang.resize(coup_steps);
    for (uint32_t j = 0; j < coup_steps; ++j) {
      m.coupling_mag[j] = static_cast<uint8_t>(br.ReadBitsOrZero(ch_ilog));
      m.coupling_ang[j] = static_cast<uint8_t>(br.ReadBitsOrZero(ch_ilog));
    }
    if (br.ReadBitsOrZero(2) != 0) return false;
    m.ch_mux.assign(channels, 0);
    if (m.submaps > 1) {
      for (uint8_t ch = 0; ch < channels; ++ch) {
        m.ch_mux[ch] = static_cast<uint8_t>(br.ReadBitsOrZero(4));
      }
    }
    m.submap_floor.resize(m.submaps);
    m.submap_residue.resize(m.submaps);
    for (uint8_t s = 0; s < m.submaps; ++s) {
      (void)br.ReadBitsOrZero(8);  // unused time placeholder
      m.submap_floor[s] = static_cast<uint8_t>(br.ReadBitsOrZero(8));
      m.submap_residue[s] = static_cast<uint8_t>(br.ReadBitsOrZero(8));
    }
    if (br.Eof()) return false;
  }

  // Modes
  const uint32_t mode_count = br.ReadBitsOrZero(6) + 1u;
  std::vector<Mode> modes(mode_count);
  for (uint32_t i = 0; i < mode_count; ++i) {
    modes[i].blockflag = br.ReadBitOrZero() != 0;
    if (br.ReadBitsOrZero(16) != 0 || br.ReadBitsOrZero(16) != 0) return false;
    modes[i].mapping = static_cast<uint8_t>(br.ReadBitsOrZero(8));
  }
  if (br.ReadBitOrZero() != 1u || br.Eof()) return false;

  const int mode_bits = ilog(mode_count - 1u);
  const auto win0 = MakeVorbisWindow(bs0 / 2);
  const auto win1 = MakeVorbisWindow(bs1 / 2);

  // Step 3: Decode audio packets
  out_pcm.sample_rate = sample_rate;
  std::vector<std::vector<float>> ch_spec(channels);
  std::vector<std::vector<float>> ch_time(channels);
  std::vector<std::vector<float>> ch_prev(channels);
  std::vector<int> floor_y[8];
  std::vector<bool> floor_step2[8];
  std::vector<double> fft_re;
  std::vector<double> fft_im;

  bool have_prev = false;
  int prev_n = 0;
  int64_t last_granule = -1;

  for (size_t pi = 3; pi < packets.size(); ++pi) {
    const auto& pkt = packets[pi];
    if (pkt.bytes.empty()) continue;
    if (pkt.granule_pos >= 0) last_granule = pkt.granule_pos;

    BitReader abr(pkt.bytes.data(), pkt.bytes.size());
    if (abr.ReadBitOrZero() != 0) continue;  // audio packet has type bit 0
    const uint32_t mode_idx = abr.ReadBitsOrZero(mode_bits);
    if (mode_idx >= mode_count) continue;
    const Mode& mode = modes[mode_idx];
    if (mode.mapping >= map_count) continue;
    const Mapping& map = mappings[mode.mapping];

    const int n = mode.blockflag ? bs1 : bs0;
    const int n2 = n / 2;
    bool prev_flag = false;
    bool next_flag = false;
    if (mode.blockflag) {
      prev_flag = abr.ReadBitOrZero() != 0;
      next_flag = abr.ReadBitOrZero() != 0;
    }
    if (abr.Eof()) continue;

    // Window boundaries in n
    const int win_center = n2;
    const int left_win_start = (mode.blockflag && !prev_flag) ? (n / 4 - bs0 / 4) : 0;
    const int left_win_end = (mode.blockflag && !prev_flag) ? (n / 4 + bs0 / 4) : win_center;
    const int right_win_start =
        (mode.blockflag && !next_flag) ? (3 * n / 4 - bs0 / 4) : win_center;
    const int right_win_end =
        (mode.blockflag && !next_flag) ? (3 * n / 4 + bs0 / 4) : n;

    // Floor decode
    std::array<bool, 8> no_residue{};
    for (uint8_t ch = 0; ch < channels; ++ch) {
      const uint8_t fi = map.submap_floor[map.ch_mux[ch]];
      if (fi >= floor_count) {
        no_residue[ch] = true;
        continue;
      }
      const Floor1& fl = floors[fi];
      const uint32_t nonzero = abr.ReadBitOrZero();
      if (!nonzero) {
        no_residue[ch] = true;
        continue;
      }
      no_residue[ch] = false;
      static constexpr int kRanges[4] = {256, 128, 86, 64};
      const int range = kRanges[fl.multiplier - 1];
      const int y_bits = ilog(static_cast<uint32_t>(range - 1));
      floor_y[ch].resize(fl.x_list.size());
      floor_y[ch][0] = static_cast<int>(abr.ReadBitsOrZero(y_bits));
      floor_y[ch][1] = static_cast<int>(abr.ReadBitsOrZero(y_bits));
      size_t offset = 2;
      for (uint8_t p = 0; p < fl.partitions; ++p) {
        const uint8_t cls = fl.partition_class_list[p];
        const uint8_t cdim = fl.class_dimensions[cls];
        const uint8_t cbits = fl.class_subclasses[cls];
        const uint32_t csub = (1u << cbits) - 1u;
        uint32_t cval = 0;
        if (cbits > 0) {
          const uint8_t mb = fl.class_masterbooks[cls];
          const int sym = (mb < cb_count) ? codebooks[mb].DecodeSymbol(abr) : -1;
          if (sym < 0) {
            no_residue[ch] = true;
            break;
          }
          cval = static_cast<uint32_t>(sym);
        }
        for (uint8_t k = 0; k < cdim; ++k) {
          const int16_t book = fl.subclass_books[cls][cval & csub];
          cval >>= cbits;
          if (book >= 0) {
            const int sym = (size_t(book) < cb_count) ? codebooks[book].DecodeSymbol(abr) : -1;
            if (sym < 0) {
              no_residue[ch] = true;
              break;
            }
            floor_y[ch][offset++] = sym;
          } else {
            floor_y[ch][offset++] = 0;
          }
        }
        if (no_residue[ch]) break;
      }
    }

    // Propagate coupling usage flags
    for (size_t j = 0; j < map.coupling_mag.size(); ++j) {
      const uint8_t m = map.coupling_mag[j];
      const uint8_t a = map.coupling_ang[j];
      if (!no_residue[m] || !no_residue[a]) {
        no_residue[m] = false;
        no_residue[a] = false;
      }
    }

    for (uint8_t ch = 0; ch < channels; ++ch) {
      ch_spec[ch].assign(n2, 0.0f);
    }

    // Residue decode per submap
    for (uint8_t s = 0; s < map.submaps; ++s) {
      uint8_t sub_ch[8]{};
      bool do_not_decode[8]{};
      uint8_t sub_count = 0;
      for (uint8_t ch = 0; ch < channels; ++ch) {
        if (map.ch_mux[ch] == s) {
          do_not_decode[sub_count] = no_residue[ch];
          sub_ch[sub_count++] = ch;
        }
      }
      if (sub_count == 0) continue;

      const uint8_t ri = map.submap_residue[s];
      if (ri >= res_count) continue;
      const Residue& res = residues[ri];
      if (res.classbook >= cb_count) continue;
      const Codebook& class_cb = codebooks[res.classbook];
      const int ch_per_word = std::max<uint32_t>(1u, class_cb.dimensions);

      const uint32_t actual_end = std::min<uint32_t>(
          res.end, (res.type == 2) ? (uint32_t(n2) * sub_count) : uint32_t(n2));
      if (actual_end <= res.begin) continue;
      const uint32_t n_to_read = actual_end - res.begin;
      const uint32_t part_read = n_to_read / res.partition_size;

      // Residue 2 packs all channels into 1 interleaved buffer
      std::vector<uint8_t> cls_buf(size_t(part_read + ch_per_word) * sub_count, 0);

      for (int pass = 0; pass < 8; ++pass) {
        uint32_t pcount = 0;
        while (pcount < part_read) {
          if (pass == 0) {
            if (res.type == 2) {
              const int sym = class_cb.DecodeSymbol(abr);
              if (sym < 0) goto res_done;
              uint32_t temp = static_cast<uint32_t>(sym);
              for (int k = ch_per_word - 1; k >= 0; --k) {
                if (pcount + k < part_read) {
                  cls_buf[pcount + k] = static_cast<uint8_t>(temp % res.classifications);
                }
                temp /= res.classifications;
              }
            } else {
              for (uint8_t j = 0; j < sub_count; ++j) {
                if (do_not_decode[j]) continue;
                const int sym = class_cb.DecodeSymbol(abr);
                if (sym < 0) goto res_done;
                uint32_t temp = static_cast<uint32_t>(sym);
                for (int k = ch_per_word - 1; k >= 0; --k) {
                  if (pcount + k < part_read) {
                    cls_buf[(pcount + k) * sub_count + j] =
                        static_cast<uint8_t>(temp % res.classifications);
                  }
                  temp /= res.classifications;
                }
              }
            }
          }

          for (int k = 0; k < ch_per_word && pcount < part_read; ++k, ++pcount) {
            if (res.type == 2) {
              bool any_active = false;
              for (uint8_t j = 0; j < sub_count; ++j) {
                if (!do_not_decode[j]) {
                  any_active = true;
                  break;
                }
              }
              if (!any_active) continue;
              const uint8_t c_id = cls_buf[pcount];
              if (c_id >= res.classifications) continue;
              const int16_t vq_idx = res.books[c_id][pass];
              if (vq_idx < 0 || size_t(vq_idx) >= cb_count) continue;
              const Codebook& vq = codebooks[vq_idx];
              if (vq.dimensions == 0) continue;
              const uint32_t step = vq.dimensions;
              const uint32_t base_off = res.begin + pcount * res.partition_size;
              for (uint32_t i = 0; i < res.partition_size; i += step) {
                const int sym = vq.DecodeSymbol(abr);
                if (sym < 0) goto res_done;
                const float* vec =
                    vq.value_table.empty() ? nullptr : &vq.value_table[size_t(sym) * step];
                for (uint32_t d = 0; d < step && (i + d) < res.partition_size; ++d) {
                  const uint32_t pos_flat = base_off + i + d;
                  const uint32_t target_ch = sub_ch[pos_flat % sub_count];
                  const uint32_t target_bin = pos_flat / sub_count;
                  if (target_bin < static_cast<uint32_t>(n2) && vec) {
                    ch_spec[target_ch][target_bin] += vec[d];
                  }
                }
              }
            } else {
              for (uint8_t j = 0; j < sub_count; ++j) {
                if (do_not_decode[j]) continue;
                const uint8_t c_id = cls_buf[pcount * sub_count + j];
                if (c_id >= res.classifications) continue;
                const int16_t vq_idx = res.books[c_id][pass];
                if (vq_idx < 0 || size_t(vq_idx) >= cb_count) continue;
                const Codebook& vq = codebooks[vq_idx];
                if (vq.dimensions == 0) continue;
                const uint32_t base_off = res.begin + pcount * res.partition_size;
                const uint32_t step = vq.dimensions;
                if (res.type == 0) {
                  const uint32_t stride = res.partition_size / step;
                  for (uint32_t i = 0; i < stride; ++i) {
                    const int sym = vq.DecodeSymbol(abr);
                    if (sym < 0) goto res_done;
                    const float* vec =
                        vq.value_table.empty() ? nullptr : &vq.value_table[size_t(sym) * step];
                    for (uint32_t d = 0; d < step; ++d) {
                      const uint32_t idx = base_off + i + d * stride;
                      if (idx < static_cast<uint32_t>(n2) && vec) {
                        ch_spec[sub_ch[j]][idx] += vec[d];
                      }
                    }
                  }
                } else {
                  for (uint32_t i = 0; i < res.partition_size; i += step) {
                    const int sym = vq.DecodeSymbol(abr);
                    if (sym < 0) goto res_done;
                    const float* vec =
                        vq.value_table.empty() ? nullptr : &vq.value_table[size_t(sym) * step];
                    for (uint32_t d = 0; d < step && (i + d) < res.partition_size; ++d) {
                      const uint32_t idx = base_off + i + d;
                      if (idx < static_cast<uint32_t>(n2) && vec) {
                        ch_spec[sub_ch[j]][idx] += vec[d];
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }
    res_done:;
    }

    // Inverse stereo coupling
    for (int j = static_cast<int>(map.coupling_mag.size()) - 1; j >= 0; --j) {
      auto& m_vec = ch_spec[map.coupling_mag[j]];
      auto& a_vec = ch_spec[map.coupling_ang[j]];
      for (int i = 0; i < n2; ++i) {
        const float M = m_vec[i];
        const float A = a_vec[i];
        if (M > 0.0f) {
          if (A > 0.0f) {
            a_vec[i] = M - A;
          } else {
            m_vec[i] = M + A;
            a_vec[i] = M;
          }
        } else {
          if (A > 0.0f) {
            a_vec[i] = M + A;
          } else {
            m_vec[i] = M - A;
            a_vec[i] = M;
          }
        }
      }
    }

    // Floor 1 synthesis & dot-product with residue
    for (uint8_t ch = 0; ch < channels; ++ch) {
      if (no_residue[ch]) {
        std::fill(ch_spec[ch].begin(), ch_spec[ch].end(), 0.0f);
        continue;
      }
      const Floor1& fl = floors[map.submap_floor[map.ch_mux[ch]]];
      const size_t n_pts = fl.x_list.size();
      static constexpr int kRanges[4] = {256, 128, 86, 64};
      const int range = kRanges[fl.multiplier - 1];
      std::vector<int> final_y(n_pts);
      floor_step2[ch].assign(n_pts, false);
      floor_step2[ch][0] = true;
      floor_step2[ch][1] = true;
      final_y[0] = floor_y[ch][0];
      final_y[1] = floor_y[ch][1];

      for (size_t i = 2; i < n_pts; ++i) {
        const int lo_idx = fl.low_neighbor[i];
        const int hi_idx = fl.high_neighbor[i];
        const int x0 = fl.x_list[lo_idx];
        const int x1 = fl.x_list[hi_idx];
        const int y0 = final_y[lo_idx];
        const int y1 = final_y[hi_idx];
        const int dy = y1 - y0;
        const int adx = x1 - x0;
        const int err = std::abs(dy) * (fl.x_list[i] - x0);
        const int off = (adx > 0) ? (err / adx) : 0;
        const int predicted = (dy < 0) ? (y0 - off) : (y0 + off);

        const int val = floor_y[ch][i];
        const int highroom = range - predicted;
        const int lowroom = predicted;
        const int room = std::min(highroom, lowroom) * 2;
        if (val != 0) {
          floor_step2[ch][lo_idx] = true;
          floor_step2[ch][hi_idx] = true;
          floor_step2[ch][i] = true;
          if (val >= room) {
            final_y[i] = (highroom > lowroom) ? (val - lowroom + predicted)
                                              : (predicted - val + highroom - 1);
          } else {
            final_y[i] = (val & 1) ? (predicted - ((val + 1) >> 1))
                                   : (predicted + (val >> 1));
          }
        } else {
          floor_step2[ch][i] = false;
          final_y[i] = predicted;
        }
      }

      int hx = 0;
      int lx = 0;
      int ly = final_y[fl.sort_order[0]] * fl.multiplier;
      int hy = ly;
      for (size_t i = 1; i < n_pts; ++i) {
        const size_t orig_idx = fl.sort_order[i];
        if (floor_step2[ch][orig_idx]) {
          hy = final_y[orig_idx] * fl.multiplier;
          hx = fl.x_list[orig_idx];
          RenderLine(lx, ly, hx, hy, ch_spec[ch].data(), n2);
          lx = hx;
          ly = hy;
        }
      }
      if (hx < n2) {
        const float tail = kFloor1FromDb[std::clamp(hy, 0, 255)];
        for (int i = hx; i < n2; ++i) ch_spec[ch][i] *= tail;
      }
    }

    // IMDCT + Vorbis Window + Overlap-Add
    for (uint8_t ch = 0; ch < channels; ++ch) {
      VorbisImdct(ch_spec[ch], ch_time[ch], fft_re, fft_im);
      std::fill(ch_time[ch].begin(), ch_time[ch].begin() + left_win_start, 0.0f);
      const auto& lwin = (mode.blockflag && prev_flag) ? win1 : win0;
      const int lsize = static_cast<int>(lwin.size());
      for (int i = 0; i < lsize; ++i) {
        ch_time[ch][left_win_start + i] *= lwin[i];
      }
      const auto& rwin = (mode.blockflag && next_flag) ? win1 : win0;
      const int rsize = static_cast<int>(rwin.size());
      for (int i = 0; i < rsize; ++i) {
        ch_time[ch][right_win_start + i] *= rwin[rsize - 1 - i];
      }
      std::fill(ch_time[ch].begin() + right_win_end, ch_time[ch].end(), 0.0f);
    }

    if (have_prev) {
      // Output frames: [left_center = prev_n/4 .. right_center = n/4] -> specifically
      // in Vorbis OLA, prev right half starts at prev_n/2 (size prev_n/2), cur left half is [0, n/2).
      // Overlapping active samples start at left_win_start / prev_right_offset:
      // Specifically: cur_start = n/4 - overlap_half, prev_start = 3*prev_n/4 - overlap_half,
      // wait: per Vorbis I spec §1.3.2:
      // Previous right half has length prev_n/2; Current left half has length n/2.
      // Centers align so:
      //   out_count = prev_n/4 + n/4;
      //   if prev_n <= n:
      //     [0 .. prev_n/4) comes from prev[prev_n/2 .. 3*prev_n/4)? Wait:
      //   Simpler exact formula (Xiph spec §4.3.7):
      //     prev_center = prev_n / 2;
      //     cur_left_offset = (n / 4) - (prev_n / 4) if n > prev_n else 0;
      //     prev_right_offset = (prev_n / 4) - (n / 4) if prev_n > n else 0;
      //     overlap = min(prev_n, n) / 2;
      //     Total emitted samples = (prev_n + n) / 4;
      //     Emit non-overlapping prev samples (if prev_n > n): prev[prev_n/2 .. prev_n/2 + (prev_n-n)/4)
      //     Emit overlap samples: prev[prev_n/2 + prev_off + i] + cur[cur_off + i]
      //     Emit non-overlapping cur samples (if n > prev_n): cur[cur_off + overlap .. cur_off + overlap + (n-prev_n)/4)
      const int overlap = std::min(prev_n, n) / 2;
      const int prev_half = prev_n / 2;
      const int prev_lead = (prev_n > n) ? (prev_n - n) / 4 : 0;
      const int cur_lead = (n > prev_n) ? (n - prev_n) / 4 : 0;
      const int total_out = (prev_n + n) / 4;
      const size_t base_out = out_pcm.stereo_samples.size();
      out_pcm.stereo_samples.resize(base_out + size_t(total_out) * 2u);

      for (int i = 0; i < total_out; ++i) {
        auto get_ch = [&](uint8_t ch) -> float {
          if (i < prev_lead) {
            return ch_prev[ch][prev_half + i];
          }
          const int ov_i = i - prev_lead;
          if (ov_i < overlap) {
            return ch_prev[ch][prev_half + prev_lead + ov_i] + ch_time[ch][cur_lead + ov_i];
          }
          const int trail_i = ov_i - overlap;
          return ch_time[ch][cur_lead + overlap + trail_i];
        };
        const float l = get_ch(0);
        const float r = (channels >= 2) ? get_ch(1) : l;
        out_pcm.stereo_samples[base_out + size_t(i) * 2u + 0u] = l;
        out_pcm.stereo_samples[base_out + size_t(i) * 2u + 1u] = r;
      }
    }

    for (uint8_t ch = 0; ch < channels; ++ch) {
      ch_prev[ch] = std::move(ch_time[ch]);
    }
    prev_n = n;
    have_prev = true;
  }

  if (last_granule > 0) {
    const size_t max_floats = static_cast<size_t>(last_granule) * 2u;
    if (out_pcm.stereo_samples.size() > max_floats) {
      out_pcm.stereo_samples.resize(max_floats);
    }
  }
  return !out_pcm.stereo_samples.empty();
}

}  // namespace pvz::audio
