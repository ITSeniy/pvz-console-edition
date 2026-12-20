#pragma once
struct PPCContext;
namespace pvz {
void PublishSonyController(bool sony);
bool PlayStationLabels(int user = 0);
bool DrawPlayerDevice(PPCContext& ctx, unsigned char* base);
unsigned int ResolveControllerImage(unsigned int image, unsigned char* base);
}
