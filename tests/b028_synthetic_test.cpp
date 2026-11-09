#include "batch_synthetic.h"
namespace {
const SyntheticInputs<PPCContext> ExceptionWhatInputs{
    "self low32=1000, high32 boundaries/noise; string capacity 0,1,15,16,17,7fffffff,80000000,ffffffff; heap pointer boundaries/noise; 1024 seed42",
    9*8,1024,42,[](size_t i,PPCContext& c,uint8_t* b,uint64_t& seed) {
      constexpr uint32_t capacities[]{0,1,15,16,17,0x7fffffff,0x80000000,0xffffffff};
      c.r3.u64=(i<72?Words[i/8]:Random(seed))&0xFFFFFFFF00000000ULL;
      c.r3.u32=0x1000;
      pvz::guest::Write(b,0x101C,i<72?capacities[i%8]:uint32_t(Random(seed)));
      pvz::guest::Write(b,0x1008,uint32_t(i<72?Words[i/8]:Random(seed)));
    }};
}
#include "../src/native/b028_parsers.cpp"
int main(int argc,char** argv) {return Run(argc,argv,1);}
