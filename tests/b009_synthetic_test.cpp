#include "batch_synthetic.h"
namespace {
const SyntheticInputs<PPCContext> AppFlagInputs{
    "self=1000; +3C8 all 256 byte values and 1024 xorshift64 seed42 values", 256, 1024, 42,
    [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
      c.r3.u64 = 0x1000;
      b[0x13C8] = uint8_t(i < 256 ? i : Random(seed));
    }};
}
#include "../src/native/b009_sexy_app.cpp"
int main(int argc, char** argv) {
  return Run(argc, argv, 3);
}
