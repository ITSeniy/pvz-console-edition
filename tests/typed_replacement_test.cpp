#define PVZ_NATIVE_REPLACEMENT_TEST
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

union PPCRegister {
  uint64_t u64;
  int64_t s64;
  uint32_t u32;
  int32_t s32;
  double f64;
};

struct PPCContext {
  PPCRegister r1{}, r3{}, r4{}, r5{}, r6{}, r7{}, r8{}, r9{}, r10{}, ctr{};
  uint64_t lr = 0;
};

#include "native/typed.h"

namespace {
void Require(bool ok, const char* msg) {
  if (!ok) {
    std::cerr << "FAILED: " << msg << "\n";
    std::abort();
  }
}

using pvz::native::CallSite;
using pvz::native::GuestFn;
using pvz::native::GuestPtr;
using pvz::native::GuestScope;
using pvz::native::GuestVirtual;
using pvz::native::StackLocal;
using pvz::native::WrapMethod;

void MockDirectFn(PPCContext& ctx, uint8_t*) {
  // Expects lr == 0x82001234, r3 == 0x1000, r4 == 77
  Require(ctx.lr == 0x82001234u, "direct call LR mismatch");
  Require(ctx.r3.u32 == 0x1000u && ctx.r4.u32 == 77u, "direct call args mismatch");
  ctx.r3.u64 = 123;
}

void MockVirtualTarget(PPCContext& ctx, uint8_t*) {
  // Expects lr == 0x82005678, r3 == 0x2000, r4 == 1
  Require(ctx.lr == 0x82005678u, "virtual call LR mismatch");
  Require(ctx.r3.u32 == 0x2000u && ctx.r4.u32 == 1u, "virtual call args mismatch");
}

void MockIndirectDispatcher(PPCContext& ctx, uint8_t* base) {
  if (ctx.ctr.u32 == 0x82112233u) {
    MockVirtualTarget(ctx, base);
  } else {
    Require(false, "unexpected indirect target");
  }
}

struct ChildWidget {
  uint8_t vtable[4];
  uint8_t flag;
  void SetDisabled(bool disabled) {
    GuestVirtual<0x10, 0x82005678u, void(bool)>::Call(this, disabled);
  }
};

struct TestDialog {
  uint8_t vtable[4];
  GuestPtr<ChildWidget> yes_button;
  GuestPtr<ChildWidget> no_button;
  uint8_t subobject_vtable[4];
  uint8_t modal;
  uint8_t pad[3];
  uint32_t last_sum;

  uint8_t IsModal() { return modal; }
  void Stub() {}
  void SetButtonDisabled(bool disabled) {
    if (auto* yes = yes_button.get()) yes->SetDisabled(disabled);
    if (auto* no = no_button.get()) no->SetDisabled(disabled);
  }
  int32_t SumNine(int32_t a, uint32_t b, int32_t c, uint32_t d,
                  int32_t e, uint32_t f, int32_t g, int32_t h) {
    auto* local = StackLocal<uint32_t>(0x50);
    *local = 10;
    uint32_t direct = GuestFn<MockDirectFn, 0x82001234u, uint32_t(TestDialog*, uint32_t)>::Call(this, 77);
    last_sum = static_cast<uint32_t>(a + int32_t(b) + c + int32_t(d) + e + int32_t(f) + g + h) + direct;
    return static_cast<int32_t>(last_sum);
  }
  uint32_t SubobjectCall(uint32_t val) {
    return val + modal;
  }
};
} // namespace

int main() {
    std::array<uint8_t, 0x10000> mem{};
    mem.fill(0);
    // Write ChildWidget vtable at 0x3000, slot +0x10 -> 0x82112233
    auto write_be32 = [&](uint32_t addr, uint32_t val) {
      mem[addr + 0] = uint8_t(val >> 24);
      mem[addr + 1] = uint8_t(val >> 16);
      mem[addr + 2] = uint8_t(val >> 8);
      mem[addr + 3] = uint8_t(val);
    };
    write_be32(0x2000, 0x3000);       // ChildWidget::vtable
    write_be32(0x3010, 0x82112233u);  // slot 0x10

    {
      PPCContext ctx{};
      for (uint32_t i = 0; i < 3; ++i) {
        write_be32(0x8000 + 0x50 + i * 8, 0xDEADBEEF);
        write_be32(0x8000 + 0x54 + i * 8, i + 1);
      }
      for (uint32_t i = 0; i < 3; ++i)
        Require(pvz::native::detail::UnmarshalArg<uint32_t>(ctx, mem.data(), 0x8000, 8 + i) == i + 1,
                "PPC stack argument stride");
    }

    // Set up TestDialog at 0x1000
    write_be32(0x1004, 0x2000); // yes_button = 0x2000
    write_be32(0x1008, 0x0000); // no_button = nullptr
    mem[0x1010] = 0xAB;         // modal

    // 1. Leaf uint8_t return (zero-extended to u64)
    {
      PPCContext ctx{};
      ctx.r3.u64 = 0x1000;
      WrapMethod<&TestDialog::IsModal>(ctx, mem.data());
      Require(ctx.r3.u64 == 0xABu, "IsModal return mismatch");
    }

    // 2. Void stub preserves r3
    {
      PPCContext ctx{};
      ctx.r3.u64 = 0x1000;
      WrapMethod<&TestDialog::Stub>(ctx, mem.data());
      Require(ctx.r3.u64 == 0x1000u, "Stub must preserve r3");
    }

    // 3. GuestPtr::get() + GuestVirtual + TypedFrame SP/LR restoration
    {
      PPCContext ctx{};
      ctx.r1.u64 = 0x8000;
      ctx.r3.u64 = 0x1000;
      ctx.r4.u64 = 1;
      ctx.lr = 0xDEADBEEFull;
      GuestScope scope(ctx, mem.data(), MockIndirectDispatcher);
      WrapMethod<&TestDialog::SetButtonDisabled, 0x70>(ctx, mem.data());
      Require(ctx.r1.u64 == 0x8000u, "SP not restored");
      Require(ctx.lr == 0xDEADBEEFull, "LR not restored");
    }

    // 4. 9 arguments (8th stack arg) + StackLocal + GuestFn + signed return
    {
      PPCContext ctx{};
      ctx.r1.u64 = 0x8000;
      ctx.r3.u64 = 0x1000;
      ctx.r4.s64 = -5;
      ctx.r5.u64 = 10;
      ctx.r6.s64 = 1;
      ctx.r7.u64 = 2;
      ctx.r8.s64 = 3;
      ctx.r9.u64 = 4;
      ctx.r10.s64 = 5;
      write_be32(0x8000 + 0x54, 6); // 9th arg (8th method param)
      ctx.lr = 0xCAFEBABEull;
      WrapMethod<&TestDialog::SumNine, 0x90>(ctx, mem.data());
      Require(ctx.r3.s64 == (26 + 123), "SumNine return mismatch");
      Require(mem[0x8000 - 0x90 + 0x50] == 10, "StackLocal write mismatch");
      Require(ctx.r1.u64 == 0x8000u && ctx.lr == 0xCAFEBABEull, "Frame restore mismatch");
    }

    // 5. Subobject ThisOffset
    {
      PPCContext ctx{};
      ctx.r3.u64 = 0x1000 + offsetof(TestDialog, subobject_vtable);
      ctx.r4.u64 = 5;
      WrapMethod<&TestDialog::SubobjectCall, 0, offsetof(TestDialog, subobject_vtable)>(ctx, mem.data());
      Require(ctx.r3.u64 == (5u + 0xABu), "SubobjectCall mismatch");
    }

    std::cout << "typed_replacement_test passed\n";
    return 0;
}
