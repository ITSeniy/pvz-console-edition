// Compare b008's non-leaf wrappers against the extracted Xbox bodies. Each
// side starts with fresh guest memory. External calls stop at the ABI boundary.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#include "pvz_pch.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr uint32_t dialog = 0x1000, yes = 0x2000, no = 0x2400, manager = 0x2800,
                   app = 0x3000, font1 = 0x4000, font2 = 0x4200, listener = 0x4400,
                   image = 0x4600, colors = 0x4800, sp = 0xe000;
constexpr uint32_t widgets = 0x9000, fonts = 0x9200, listeners = 0x9400, apps = 0x9600;
using Trace = std::vector<uint32_t>;
Trace calls;
uint32_t scenario, allocations, polls;
bool inject_draw_error = false;

void Record(PPCContext& c, uint8_t* base, uint32_t target, size_t count) {
  const uint32_t args[]{c.r3.u32, c.r4.u32, c.r5.u32, c.r6.u32,
                        c.r7.u32, c.r8.u32, c.r9.u32, c.r10.u32};
  calls.insert(calls.end(), {target, uint32_t(c.lr), c.r1.u32});
  calls.insert(calls.end(), args, args + count);
  if (target == 0x8249E3C0 || target == widgets + 0x104) {
    // DrawImageBox and DrawWordWrapped pass a stack Rect by address.
    uint32_t rect = target == 0x8249E3C0 ? args[1] : args[2];
    for (unsigned i = 0; i < 16; i += 4) calls.push_back(REX_LOAD_U32(rect + i));
  }
  switch (target) {
    case 0x824729F8: case widgets + 0x7c:
      for (unsigned i = 0; i < 4; ++i) REX_STORE_U32(args[0] + 64 + 4*i, args[1+i]);
      // The second button must use the actual first button position.
      if (args[0] == yes && (scenario & 4)) REX_STORE_U32(yes + 68, args[2] + 3);
      break;
    case 0x8254C4B8:
      for (unsigned i = 0; i < 4; ++i) REX_STORE_U32(args[0] + 4*i, args[1+i]);
      break;
    case 0x825DDB78:
      c.r3.u64 = allocations++ ? no : yes;
      break;
    case fonts + 0x1c:
      c.r3.u64 = args[0] == font1 ? (scenario * 13) % 211 : (scenario * 19) % 257;
      break;
    case fonts + 0x2c: c.r3.u64 = font2; break;
    case fonts + 4: case fonts + 8: case fonts + 16: case fonts + 24:
      c.r3.u64 = target - fonts + 3;
      break;
    case widgets + 0x104: case widgets + 0x108: c.r3.u64 = 37; break;
    case apps + 0x184: c.r3.u64 = polls++ < (scenario % 3); break;
    case 0x82491A90: c.r3.u64 = 0x11223344; break;
  }
}

void Indirect(PPCContext& c, uint8_t* base) {
  const uint32_t target = c.ctr.u32;
  unsigned count;
  switch (target) {
    case fonts + 4: case fonts + 8: case fonts + 16: case fonts + 24:
    case fonts + 0x2c: count = 1; break;
    case fonts: case fonts + 0x1c: case widgets: case widgets + 0x124:
    case widgets + 0xb4: case listeners + 8: case apps + 0x140:
    case apps + 0x184: count = 2; break;
    case widgets + 0x64: case listeners: case listeners + 4: count = 3; break;
    case widgets + 0x68: count = 4; break;
    case widgets + 0x7c: case widgets + 0xb0: case widgets + 0xfc:
    case widgets + 0x108: count = 5; break;
    case widgets + 0x104: count = 6; break;
    default:
      std::fprintf(stderr, "Unexpected target %08x LR %08x\n", target, uint32_t(c.lr));
      std::abort();
  }
  Record(c, base, target, count);
}
} // namespace

#undef REX_CALL_INDIRECT_FUNC
#define REX_CALL_INDIRECT_FUNC(target) Indirect(ctx, base)
#include "native/replacement.h"
#include "../src/game/Dialog.cpp"

// Keep the actual WrapMethod instantiations and CallSites, without installing hooks.
#undef PVZ_NATIVE_BATCH
#undef PVZ_NATIVE_BATCH_REPLACEMENT
#undef REXCVAR_GET
#define PVZ_NATIVE_BATCH(...)
#define PVZ_NATIVE_BATCH_REPLACEMENT(...)
#define REXCVAR_GET(name) inject_draw_error
#include "../src/native/b008_dialog.cpp"

#define STUB(addr, n) REX_EXTERN(sub_##addr) { Record(ctx, base, 0x##addr, n); }
STUB(82125760, 3) STUB(821257D8, 4) STUB(821264E0, 2) STUB(821269C0, 3)
STUB(82472958, 1) STUB(824729F8, 5) STUB(82472BD8, 1) STUB(82473040, 5)
STUB(824730D0, 5) STUB(82473C60, 1) STUB(82473D68, 3) STUB(82473E88, 1)
STUB(82473FF8, 3) STUB(82475EB8, 2) STUB(824918B8, 3) STUB(82491928, 5)
STUB(824919C8, 2) STUB(82491A90, 1) STUB(824922F0, 2) STUB(824923C8, 2)
STUB(824930D0, 2) STUB(82493C50, 3) STUB(82493E10, 2) STUB(8249A0B8, 2)
STUB(8249A0C0, 2) STUB(8249A100, 2) STUB(8249B650, 5) STUB(8249B730, 5)
STUB(8249DBE0, 2) STUB(8249DD50, 1) STUB(8249E3C0, 3) STUB(824A5F48, 2)
STUB(824A8960, 1) STUB(824A92D8, 1) STUB(824DCF20, 4) STUB(824DD5E0, 8)
STUB(8254C4A0, 1) STUB(8254C4B8, 5) STUB(82581B18, 2) STUB(825DDB78, 1)
STUB(825F8F50, 1)
#undef STUB
#include "b008_calls.inc"

namespace {
struct Method {
  uint32_t address;
  PPCFunc *original, *native;
};
#define DIALOG_CASE(a) {0x##a, original_sub_##a, Wrap_##a},
const Method methods[]{DIALOG_CASES};
#undef DIALOG_CASE
static_assert(std::size(methods) == 21);

Trace Run(uint8_t* base, uint32_t addr, PPCFunc* fn, uint32_t i) {
  using namespace pvz::game;
  scenario = i;
  polls = allocations = 0;
  calls.clear();
  PPCContext c{};
  pvz::native::GuestScope scope(c, base);
  std::memset(base, 0, 0x10000);
  std::memset(base + 0x827d2e90, 0x57, 0x40);
  REX_STORE_U32(0x828923e8, app);
  REX_STORE_U32(app, apps);
  base[app + 0x800] = (i >> 2) & 1;
  for (uint32_t slot = widgets; slot < apps + 0x200; slot += 4) REX_STORE_U32(slot, slot);
  for (auto object : {dialog, yes, no}) REX_STORE_U32(object, widgets);
  REX_STORE_U32(font1, fonts);
  REX_STORE_U32(font2, fonts);
  REX_STORE_U32(listener, listeners);
  REX_STORE_U32(manager + 0x70, app);
  auto& d = *pvz::native::GuestObject<Dialog>(dialog);
  d.widget.manager = manager;
  d.widget.id = 31;
  d.widget.width = 357;
  d.widget.height = 191;
  d.widget.colors_begin = colors;
  d.widget.colors_end = colors + 112;
  d.button_listener_vtable = listeners;
  d.listener = listener;
  d.header_font = font1;
  d.body_font = font2;
  if (addr == 0x824A92D8 || addr == 0x824A8960 || addr == 0x824A8060 || addr == 0x824A80D0) {
    if (i & 4) d.header_font = nullptr;
    if (i & 8) d.body_font = nullptr;
  }
  if (i & 1) d.yes_button = yes;
  if (i & 2) d.no_button = no;
  for (auto button : {yes, no}) {
    auto* b = pvz::native::GuestObject<DialogButton>(button);
    b->font = button == yes ? font1 : font2;
    b->widget.visible = (i >> (button == yes ? 2 : 3)) & 1;
  }
  d.header.length = (i >> 4) & 1;
  d.body.length = (i >> 5) & 1;
  d.footer.length = (i >> 6) & 1;
  d.button_mode = (i >> 7) & 3;
  d.button_height = 18 + i % 21;
  d.button_spacing = i % 13;
  d.field_194 = 8;
  d.field_154 = 2;
  d.header_spacing = 11;
  d.alpha = i & 255;
  if (i & 8) d.background = image;
  d.dragging = (i >> 1) & 1;
  d.result = i & 8 ? 1001u : 0x7fffffffu;
  for (unsigned j = 0; j < 4; ++j) {
    d.content_insets.values[j] = (i + 11*j) % 29;
    d.background_insets.values[j] = (3*i + j) % 17;
  }

  c.r1.u64 = sp;
  c.lr = 0x82101234;
  c.r3.u64 = dialog;
  c.r4.u64 = manager;
  bool returns_value = false;
  switch (addr) {
    case 0x824A7F28: c.r4.u64 = (i >> 2) % 7; c.r5.u64 = colors; break;
    case 0x824A7FE8: case 0x824A87A8: case 0x824A9B50:
      c.r4.u64 = i & 1;
      returns_value = addr != 0x824A7FE8;
      break;
    case 0x824A8060: case 0x824A80D0: c.r4.u64 = font1; break;
    case 0x824A8260: case 0x824A8588: case 0x824A8730:
      c.r4.s64 = int(i % 151) - 48;
      c.r5.s64 = int(i % 199) - 65;
      c.r6.u64 = (i * 41) % 507;
      c.r7.u64 = addr == 0x824A8260 ? 180 + i % 124 : i % 3;
      break;
    case 0x824A8850: case 0x824A8888:
      c.r3.u64 += offsetof(Dialog, button_listener_vtable);
      c.r4.u64 = 999 + i % 4;
      break;
    case 0x824A88D0: c.r4.u64 = 6 + i % 3; c.r6.u64 = i & 3; break;
    case 0x824A8B28:
      std::memset(&d, 0x57, sizeof(d));
      c.r4.u64 = image;
      c.r5.u64 = i & 8 ? image : 0;
      c.r6.u64 = 77;
      c.r7.u64 = (i >> 2) & 1;
      c.r8.u64 = 0x5100;
      c.r9.u64 = 0x5200;
      c.r10.u64 = 0x5300;
      REX_STORE_U32(sp + 0x54, i & 3);
      returns_value = true;
      break;
    case 0x824A94E0: c.r4.u64 = i; returns_value = true; break;
    case 0x824A96D8: c.r4.u64 = 0x5400; break;
  }
  fn(c, base);
  calls.insert(calls.end(), {c.r1.u32, uint32_t(c.lr)});
  if (returns_value) calls.push_back(c.r3.u32);
  for (uint32_t p = dialog; p < dialog + sizeof(Dialog); p += 4) calls.push_back(REX_LOAD_U32(p));
  for (uint32_t p = 0x827d2e90; p < 0x827d2ed0; p += 4) calls.push_back(REX_LOAD_U32(p));
  return calls;
}
} // namespace

int main() {
#ifdef _WIN32
  auto* base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x83000000, MEM_RESERVE, PAGE_NOACCESS));
  if (!base || !VirtualAlloc(base, 0x10000, MEM_COMMIT, PAGE_READWRITE) ||
      !VirtualAlloc(base + 0x827d0000, 0x10000, MEM_COMMIT, PAGE_READWRITE) ||
      !VirtualAlloc(base + 0x82890000, 0x10000, MEM_COMMIT, PAGE_READWRITE)) return 2;
#else
  // Keep the original guest addresses and allow access only to the same
  // three regions as in the Windows test.
  constexpr size_t size = 0x83000000;
  void* mapping = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (mapping == MAP_FAILED) return 2;
  auto* base = static_cast<uint8_t*>(mapping);
  for (size_t offset : {0u, 0x827d0000u, 0x82890000u}) {
    if (mprotect(base + offset, 0x10000, PROT_READ | PROT_WRITE)) {
      munmap(mapping, size);
      return 2;
    }
  }
#endif
  int failures = 0;
  for (auto m : methods) {
    for (unsigned i = 0; i < 512; ++i) {
      auto a = Run(base, m.address, m.original, i);
      auto b = Run(base, m.address, m.native, i);
      if (a == b) continue;
      auto pos = std::mismatch(a.begin(), a.end(), b.begin(), b.end());
      std::fprintf(stderr, "%08x case %u word %td PPC %08x native %08x\n", m.address, i,
                   pos.first - a.begin(), pos.first == a.end() ? 0 : *pos.first,
                   pos.second == b.end() ? 0 : *pos.second);
      ++failures;
      break;
    }
  }
  // The production Draw fault moves a stack Rect without changing the Dialog.
  // This must be caught even if every object field and returned register agrees.
  inject_draw_error = true;
  if (Run(base, 0x824A96D8, original_sub_824A96D8, 8) ==
      Run(base, 0x824A96D8, Wrap_824A96D8, 8)) {
    std::fprintf(stderr, "Missed injected Draw error\n");
    ++failures;
  }
#ifdef _WIN32
  VirtualFree(base, 0, MEM_RELEASE);
#else
  munmap(mapping, size);
#endif
  return failures != 0;
}
