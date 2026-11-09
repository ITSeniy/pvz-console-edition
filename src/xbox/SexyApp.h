// Partial Xbox SexyApp layout, T18 instruction witnesses in xbox-layouts.csv.
#pragma once
#include "DataObjects.h"
namespace pvz::xbox {
struct SexyApp {
  GuestPtr vtable;      // +0x0
  GuestPtr interface_4; // +0x4
  GuestPtr interface_8; // +0x8
  GuestPtr interface_C; // +0xC
  uint8_t unknown_10[0x3C];
  DataString company; // +0x4C
  DataString product; // +0x68
  DataString version; // +0x84
  DataString title;   // +0xA0
  uint8_t unknown_BC[0x7F];
  uint8_t skip_profile; // +0x13B
  uint8_t unknown_13C[0x2C];
  uint8_t flag_168; // +0x168
  uint8_t unknown_169[0x24A];
  uint8_t flag_3B3; // +0x3B3
  uint8_t unknown_3B4[0x14];
  uint8_t flag_3C8; // +0x3C8
  uint8_t unknown_3C9[0x4F];
  DataString filename; // +0x418
  DataString suffix;   // +0x434
  uint8_t unknown_450[0x39];
  uint8_t flag_489; // +0x489
  uint8_t unknown_48A[0xF2];
  GuestPtr sound_manager; // +0x57C
  uint8_t unknown_580[0x5A];
  uint8_t flag_5DA; // +0x5DA
  uint8_t unknown_5DB[0xD];
  DataString folder;        // +0x5E8
  DataString registry_path; // +0x604
  uint8_t unknown_620[0x1F0];
  GuestPtr backend;                // +0x810
  DataString build;                // +0x814
  DataString extra;                // +0x830
  rex::be<uint32_t> field_84C;     // +0x84C
  DataString platform;             // +0x850
  rex::be<uint32_t> activity_time; // +0x86C
  uint8_t quitting;                // +0x870
  uint8_t disabled;                // +0x871
  uint8_t unknown_872[0x2];
  rex::be<uint32_t> identifier; // +0x874
  DataString identifier_text;   // +0x878
  DataString extra_894;         // +0x894
  DataString extra_8B0;         // +0x8B0
  DataString extra_8CC;         // +0x8CC
  uint8_t flag_8E8;             // +0x8E8
  uint8_t flag_8E9;             // +0x8E9
  uint8_t unknown_8EA[0x2];
  rex::be<uint32_t> field_8EC; // +0x8EC
  rex::be<uint32_t> runs;      // +0x8F0
  uint8_t flag_8F4;            // +0x8F4
};
static_assert(offsetof(SexyApp, vtable) == 0x0);
static_assert(offsetof(SexyApp, interface_4) == 0x4);
static_assert(offsetof(SexyApp, interface_8) == 0x8);
static_assert(offsetof(SexyApp, interface_C) == 0xC);
static_assert(offsetof(SexyApp, company) == 0x4C);
static_assert(offsetof(SexyApp, product) == 0x68);
static_assert(offsetof(SexyApp, version) == 0x84);
static_assert(offsetof(SexyApp, title) == 0xA0);
static_assert(offsetof(SexyApp, skip_profile) == 0x13B);
static_assert(offsetof(SexyApp, flag_168) == 0x168);
static_assert(offsetof(SexyApp, flag_3B3) == 0x3B3);
static_assert(offsetof(SexyApp, flag_3C8) == 0x3C8);
static_assert(offsetof(SexyApp, filename) == 0x418);
static_assert(offsetof(SexyApp, suffix) == 0x434);
static_assert(offsetof(SexyApp, flag_489) == 0x489);
static_assert(offsetof(SexyApp, sound_manager) == 0x57C);
static_assert(offsetof(SexyApp, flag_5DA) == 0x5DA);
static_assert(offsetof(SexyApp, folder) == 0x5E8);
static_assert(offsetof(SexyApp, registry_path) == 0x604);
static_assert(offsetof(SexyApp, backend) == 0x810);
static_assert(offsetof(SexyApp, build) == 0x814);
static_assert(offsetof(SexyApp, extra) == 0x830);
static_assert(offsetof(SexyApp, field_84C) == 0x84C);
static_assert(offsetof(SexyApp, platform) == 0x850);
static_assert(offsetof(SexyApp, activity_time) == 0x86C);
static_assert(offsetof(SexyApp, quitting) == 0x870);
static_assert(offsetof(SexyApp, disabled) == 0x871);
static_assert(offsetof(SexyApp, identifier) == 0x874);
static_assert(offsetof(SexyApp, identifier_text) == 0x878);
static_assert(offsetof(SexyApp, extra_894) == 0x894);
static_assert(offsetof(SexyApp, extra_8B0) == 0x8B0);
static_assert(offsetof(SexyApp, extra_8CC) == 0x8CC);
static_assert(offsetof(SexyApp, flag_8E8) == 0x8E8);
static_assert(offsetof(SexyApp, flag_8E9) == 0x8E9);
static_assert(offsetof(SexyApp, field_8EC) == 0x8EC);
static_assert(offsetof(SexyApp, runs) == 0x8F0);
static_assert(offsetof(SexyApp, flag_8F4) == 0x8F4);
static_assert(sizeof(SexyApp) == 0x8F8);
} // namespace pvz::xbox
