#include "batch_synthetic.h"
namespace {
void Fill(PPCContext& c, uint8_t* b, uint64_t& seed) {
  c.r3.u64 = 0x1000;
  for (uint32_t offset = 0; offset < 0x200; ++offset)
    b[0x1000 + offset] = uint8_t(Random(seed));
}
const SyntheticInputs<PPCContext> Field2CInputs{"self=1000; 256 values at +2C and random object", 256, 1024, 42,
                                                [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
                                                  Fill(c, b, seed);
                                                  if (i < 256)
                                                    b[0x102F] = uint8_t(i);
                                                }};
const SyntheticInputs<PPCContext> Field24Inputs{"self=1000; 256 values at +24 and random object", 256, 1024, 42,
                                                [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
                                                  Fill(c, b, seed);
                                                  if (i < 256)
                                                    b[0x1027] = uint8_t(i);
                                                }};
const SyntheticInputs<PPCContext> Field158Inputs{"self=1000; random object with the field set", 1, 1024, 42,
                                                 [](size_t, PPCContext& c, uint8_t* b, uint64_t& seed) { Fill(c, b, seed); }};
const SyntheticInputs<PPCContext> PlayerInfoInputs{"self=1000; random previous object bytes", 1, 1024, 42,
                                                   [](size_t, PPCContext& c, uint8_t* b, uint64_t& seed) { Fill(c, b, seed); }};
const SyntheticInputs<PPCContext> ProfileBaseInputs{"self=1000; random previous object bytes", 1, 1024, 42,
                                                    [](size_t, PPCContext& c, uint8_t* b, uint64_t& seed) { Fill(c, b, seed); }};
}
#include "../src/native/b006_profiles.cpp"
int main(int argc, char** argv) {
  return Run(argc, argv, 6);
}
