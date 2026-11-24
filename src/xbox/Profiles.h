// Xbox 360 584109FF / 0.0.1.4. Evidence: docs/native-port/data/xbox-layouts.csv.
// Declarative guest bytes only: no host pointers, methods, ownership or vptr.
#pragma once
#include "Types.h"

namespace pvz::xbox {
struct ProfileString {
  GuestPtr proxy;             // +0x0
  uint8_t inline_text[0x10];  // +0x4
  rex::be<uint32_t> size;     // +0x14
  rex::be<uint32_t> capacity; // +0x18
};
static_assert(sizeof(ProfileString) == 0x1C);

struct DefaultPlayerInfo {
  GuestPtr vtable;              // +0x0
  rex::be<int32_t> field_4;     // +0x4
  GuestPtr profile_mgr;         // +0x8
  ProfileString name;           // +0xC
  rex::be<uint32_t> serial;     // +0x28
  rex::be<uint32_t> profile_id; // +0x2C
};
static_assert(sizeof(DefaultPlayerInfo) == 0x30);

struct LawnPlayerInfo {
  DefaultPlayerInfo base; // +0x0
  uint8_t pad_030[0x128];
  rex::be<int32_t> field_158; // +0x158
  uint8_t pad_15C[0xBC];
  rex::be<uint32_t> flags;          // +0x218
  rex::be<uint32_t> field_21c;      // +0x21C
  rex::be<uint32_t> field_220;      // +0x220
  rex::be<int32_t> levels[100];     // +0x224
  rex::be<uint32_t> values_3b4[80]; // +0x3B4
  rex::be<uint32_t> field_4f4;      // +0x4F4
  rex::be<uint32_t> field_4f8;      // +0x4F8
  rex::be<uint32_t> field_4fc;      // +0x4FC
  rex::be<uint32_t> field_500;      // +0x500
  rex::be<uint32_t> field_504;      // +0x504
  rex::be<uint32_t> field_508;      // +0x508
  rex::be<uint32_t> field_50c;      // +0x50C
  uint8_t records[50][20];          // +0x510
  uint8_t pad_8F8_marker[0];        // +0x8F8
  rex::be<double> time_8f8;         // +0x8F8
  rex::be<double> time_900;         // +0x900
  uint8_t flag_908;                 // +0x908
  uint8_t flag_909;                 // +0x909
  uint8_t flag_90a;                 // +0x90A
  uint8_t pad_90B[0x5];
  rex::be<uint64_t> field_910; // +0x910
  uint8_t flag_918;            // +0x918
  uint8_t flag_919;            // +0x919
  uint8_t flag_91a;            // +0x91A
  uint8_t flag_91b;            // +0x91B
  uint8_t bytes_91c[6];        // +0x91C
  uint8_t flag_922;            // +0x922
  uint8_t pad_923;
  rex::be<int32_t> field_924;     // +0x924
  uint8_t flag_928;               // +0x928
  uint8_t flag_929;               // +0x929
  uint8_t bytes_92a[0x20];        // +0x92A
  uint8_t bytes_94a[0x20];        // +0x94A
  rex::be<uint32_t> field_96c;    // +0x96C
  rex::be<uint32_t> field_970;    // +0x970
  rex::be<uint32_t> words_974[3]; // +0x974
  rex::be<uint32_t> field_980;    // +0x980
  rex::be<uint32_t> words_984[4]; // +0x984
  rex::be<uint32_t> award_flags;  // +0x994
  uint8_t bytes_998[0x31];        // +0x998
  uint8_t bytes_9c9[0x22];        // +0x9C9
  uint8_t pad_9EB[0xD];
  rex::be<float> value_9f8; // +0x9F8
  rex::be<float> value_9fc; // +0x9FC
  rex::be<float> value_a00; // +0xA00
};
static_assert(offsetof(LawnPlayerInfo, field_158) == 0x158);
static_assert(offsetof(LawnPlayerInfo, flags) == 0x218);
static_assert(offsetof(LawnPlayerInfo, levels) == 0x224);
static_assert(offsetof(LawnPlayerInfo, values_3b4) == 0x3B4);
static_assert(offsetof(LawnPlayerInfo, field_4f4) == 0x4F4);
static_assert(offsetof(LawnPlayerInfo, records) == 0x510);
static_assert(offsetof(LawnPlayerInfo, time_8f8) == 0x8F8);
static_assert(offsetof(LawnPlayerInfo, flag_908) == 0x908);
static_assert(offsetof(LawnPlayerInfo, field_910) == 0x910);
static_assert(offsetof(LawnPlayerInfo, flag_918) == 0x918);
static_assert(offsetof(LawnPlayerInfo, field_924) == 0x924);
static_assert(offsetof(LawnPlayerInfo, bytes_92a) == 0x92A);
static_assert(offsetof(LawnPlayerInfo, field_96c) == 0x96C);
static_assert(offsetof(LawnPlayerInfo, field_980) == 0x980);
static_assert(offsetof(LawnPlayerInfo, award_flags) == 0x994);
static_assert(offsetof(LawnPlayerInfo, bytes_998) == 0x998);
static_assert(offsetof(LawnPlayerInfo, bytes_9c9) == 0x9C9);
static_assert(offsetof(LawnPlayerInfo, value_9f8) == 0x9F8);

// DefaultProfileMgr keeps its profiles in a checked MSVC std::map<name, PlayerInfo*>.
struct ProfileMap {
  GuestPtr proxy; // +0x0 of the map, +0x8 of the manager
  uint8_t pad_004[0x14];
  GuestPtr head;          // +0x18 of the map, +0x20 of the manager
  rex::be<uint32_t> size; // +0x1C of the map, +0x24 of the manager
};
static_assert(sizeof(ProfileMap) == 0x20);

struct DefaultProfileMgr {
  GuestPtr vtable;                   // +0x0
  GuestPtr context;                  // +0x4
  ProfileMap profiles;               // +0x8
  rex::be<uint32_t> next_profile_id; // +0x28
  rex::be<uint32_t> next_serial;     // +0x2C
};
static_assert(sizeof(DefaultProfileMgr) == 0x30);
static_assert(offsetof(DefaultProfileMgr, profiles) == 0x8);
static_assert(offsetof(DefaultProfileMgr, next_serial) == 0x2C);
} // namespace pvz::xbox
