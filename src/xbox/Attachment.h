// Xbox effect attachment fields, verified from T18 instruction listings.
#pragma once
#include "DataObjects.h"
#include "DataArray.h"
namespace pvz::xbox {
struct AttachmentEntry {
  rex::be<uint32_t> id;
  rex::be<uint32_t> kind;
  uint8_t transform[0x28]; // Constructed by 824A9E18, opaque to these methods.
};
struct Attachment {
  GuestPtr vtable;
  DataVector storage;
  AttachmentEntry entries[16];
  rex::be<int32_t> count;
  uint8_t dead;
  uint8_t unknown_321[3];
  rex::be<uint32_t> id;
};
struct AttachmentHolder {
  GuestPtr particles;
  GuestPtr trails;
  GuestPtr reanimations;
  GuestPtr attachments;
};
struct AttachmentParticle {
  uint8_t unknown_0[0x38];
  uint8_t dead;
  uint8_t attached;
  uint8_t unknown_3A[0xA];
  rex::be<uint32_t> id;
};
struct AttachmentTrail {
  uint8_t unknown_0[0xC0];
  uint8_t dead;
  uint8_t unknown_C1[7];
  rex::be<int32_t> age;
  rex::be<int32_t> duration;
  GuestPtr definition;
  uint8_t unknown_D4[0x1C];
  uint8_t attached;
  uint8_t unknown_F1[0x13];
  rex::be<uint32_t> id;
};
struct AttachmentReanimation {
  uint8_t unknown_0[0x30];
  uint8_t dead;
  uint8_t unknown_31[0x4F];
  uint8_t attached;
  uint8_t unknown_81[0x47];
  rex::be<uint32_t> id;
};
struct AttachmentTrailDefinition {
  uint8_t unknown_0[0xC];
  rex::be<uint32_t> flags;
};
static_assert(offsetof(AttachmentEntry, id) == 0);
static_assert(offsetof(AttachmentEntry, kind) == 4);
static_assert(offsetof(AttachmentEntry, transform) == 8);
static_assert(sizeof(AttachmentEntry) == 0x30);
static_assert(offsetof(Attachment, vtable) == 0);
static_assert(offsetof(Attachment, storage) == 4);
static_assert(offsetof(Attachment, entries) == 0x1C);
static_assert(offsetof(Attachment, count) == 0x31C);
static_assert(offsetof(Attachment, dead) == 0x320);
static_assert(offsetof(Attachment, id) == 0x324);
static_assert(sizeof(Attachment) == 0x328);
static_assert(offsetof(AttachmentHolder, particles) == 0);
static_assert(offsetof(AttachmentHolder, trails) == 4);
static_assert(offsetof(AttachmentHolder, reanimations) == 8);
static_assert(offsetof(AttachmentHolder, attachments) == 0xC);
static_assert(sizeof(AttachmentHolder) == 0x10);
static_assert(offsetof(AttachmentParticle, dead) == 0x38);
static_assert(offsetof(AttachmentParticle, attached) == 0x39);
static_assert(offsetof(AttachmentParticle, id) == 0x44);
static_assert(sizeof(AttachmentParticle) == 0x48);
static_assert(offsetof(AttachmentTrail, dead) == 0xC0);
static_assert(offsetof(AttachmentTrail, age) == 0xC8);
static_assert(offsetof(AttachmentTrail, duration) == 0xCC);
static_assert(offsetof(AttachmentTrail, definition) == 0xD0);
static_assert(offsetof(AttachmentTrail, attached) == 0xF0);
static_assert(offsetof(AttachmentTrail, id) == 0x104);
static_assert(sizeof(AttachmentTrail) == 0x108);
static_assert(offsetof(AttachmentReanimation, dead) == 0x30);
static_assert(offsetof(AttachmentReanimation, attached) == 0x80);
static_assert(offsetof(AttachmentReanimation, id) == 0xC8);
static_assert(sizeof(AttachmentReanimation) == 0xCC);
static_assert(offsetof(AttachmentTrailDefinition, flags) == 0xC);
static_assert(sizeof(AttachmentTrailDefinition) == 0x10);
} // namespace pvz::xbox
