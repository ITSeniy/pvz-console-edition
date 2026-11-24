#include "batch_synthetic.h"
namespace {
void Put(uint8_t* b, uint32_t address, uint32_t value) {
  b[address] = uint8_t(value >> 24);
  b[address + 1] = uint8_t(value >> 16);
  b[address + 2] = uint8_t(value >> 8);
  b[address + 3] = uint8_t(value);
}
const SyntheticInputs<PPCContext> RestartInputs{"self=1000; modes 0..255 and random mode", 256, 1024, 42,
                                                [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
                                                  c.r3.u64 = 0x1000;
                                                  c.r4.u64 = i < 256 ? i : Random(seed);
                                                  Put(b, 0x1010, uint32_t(Random(seed)));
                                                  b[0x1014] = uint8_t(Random(seed));
                                                }};
const uint32_t TickEdges[] = {0u, 1u, 49u, 50u, 51u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu};
const SyntheticInputs<PPCContext> SlideTicksInputs{"self=1000; boundary and random +10 ticks", 8, 1024, 42,
                                                   [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
                                                     c.r3.u64 = 0x1000;
                                                     Put(b, 0x1010, i < 8 ? TickEdges[i] : uint32_t(Random(seed)));
                                                   }};
const SyntheticInputs<PPCContext> CurveTicksInputs{
    "self=1000; boundary/random +1C duration and +10 ticks", 64, 2048, 42,
    [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
      c.r3.u64 = 0x1000;
      Put(b, 0x101C, i < 64 ? TickEdges[i / 8] : uint32_t(Random(seed)));
      Put(b, 0x1010, i < 64 ? TickEdges[i % 8] : uint32_t(Random(seed)));
    }};
const SyntheticInputs<PPCContext> ChildrenInputs{
    "self=1000; checked list of 0..5 children with random running flags", 6, 1024, 42,
    [](size_t i, PPCContext& c, uint8_t* b, uint64_t& seed) {
      c.r3.u64 = 0x1000;
      const uint32_t count = i < 6 ? uint32_t(i) : uint32_t(Random(seed) % 6);
      const uint32_t head = 0x4000;
      Put(b, 0x1004, 0x2000);
      Put(b, 0x2000, 0x3000);
      Put(b, 0x3014, head);
      Put(b, 0x1018, head);
      uint32_t previous = head;
      for (uint32_t n = 0; n < count; ++n) {
        const uint32_t node = 0x4100 + n * 0x10, child = 0x5000 + n * 0x200;
        Put(b, previous, node);
        Put(b, node + 8, child);
        Put(b, child + 0xC4, i < 6 ? 0 : (Random(seed) % 4 == 0 ? 1 : 0));
        previous = node;
      }
      Put(b, previous, head);
    }};
}
#include "../src/native/b012_menu.cpp"
int main(int argc, char** argv) {
  return Run(argc, argv, 4);
}
