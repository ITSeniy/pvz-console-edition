// Clang 20 emits the C23 roundevenf symbol, which Windows UCRT does not export.
#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>

extern "C" float roundevenf(float value) { return vrndns_f32(value); }
#else
#include <smmintrin.h>

extern "C" __attribute__((target("sse4.1"))) float roundevenf(float value) {
  const __m128 input = _mm_set_ss(value);
  return _mm_cvtss_f32(_mm_round_ss(input, input,
      _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC));
}
#endif
