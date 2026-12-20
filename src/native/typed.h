// Source-shaped native replacement bridge: typed guest pointers, guest/virtual
// call declarations with explicit LR, and signature-driven PPC ABI wrappers.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <type_traits>
#include <utility>

#ifndef PVZ_NATIVE_REPLACEMENT_TEST
#include "pvz_pch.h"
#include "guest_memory.h"
#include <rex/types.h>
#endif

namespace pvz::native {

namespace detail {
inline uint32_t ReadBe32(const uint8_t* base, uint32_t addr) noexcept {
#ifndef PVZ_NATIVE_REPLACEMENT_TEST
  return pvz::guest::Read(const_cast<uint8_t*>(base), addr);
#else
  uint32_t v = 0;
  std::memcpy(&v, base + addr, 4);
  return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
         ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
#endif
}

inline void WriteBe32(uint8_t* base, uint32_t addr, uint32_t value) noexcept {
#ifndef PVZ_NATIVE_REPLACEMENT_TEST
  pvz::guest::Write(base, addr, value);
#else
  const uint32_t v = ((value & 0x000000FFu) << 24) | ((value & 0x0000FF00u) << 8) |
                     ((value & 0x00FF0000u) >> 8) | ((value & 0xFF000000u) >> 24);
  std::memcpy(base + addr, &v, 4);
#endif
}

template <class T>
struct MemberTraits;

template <class C, class R, class... Args>
struct MemberTraits<R (C::*)(Args...)> {
  using Class = C;
  using Return = R;
  using ArgsTuple = std::tuple<Args...>;
  static constexpr size_t Arity = sizeof...(Args);
};

template <class C, class R, class... Args>
struct MemberTraits<R (C::*)(Args...) const> {
  using Class = C;
  using Return = R;
  using ArgsTuple = std::tuple<Args...>;
  static constexpr size_t Arity = sizeof...(Args);
};
} // namespace detail

struct GuestEnv {
  PPCContext* ctx = nullptr;
  uint8_t* base = nullptr;
#ifdef PVZ_NATIVE_REPLACEMENT_TEST
  void (*call_indirect)(PPCContext&, uint8_t*) = nullptr;
  void (*trap_handler)(PPCContext&, uint8_t*, uint32_t) = nullptr;
#endif
};

inline thread_local GuestEnv g_guest_env{};

struct GuestScope {
  GuestEnv prev;
  GuestScope(PPCContext& ctx, uint8_t* base) noexcept : prev(g_guest_env) {
    g_guest_env.ctx = &ctx;
    g_guest_env.base = base;
  }
#ifdef PVZ_NATIVE_REPLACEMENT_TEST
  GuestScope(PPCContext& ctx, uint8_t* base,
             void (*call_indirect)(PPCContext&, uint8_t*),
             void (*trap_handler)(PPCContext&, uint8_t*, uint32_t) = nullptr) noexcept
      : prev(g_guest_env) {
    g_guest_env = {&ctx, base, call_indirect, trap_handler};
  }
#endif
  ~GuestScope() noexcept { g_guest_env = prev; }
  GuestScope(const GuestScope&) = delete;
  GuestScope& operator=(const GuestScope&) = delete;
};

struct TypedFrame {
  PPCContext& ctx;
  uint64_t sp;
  uint64_t lr;
  bool active;
  TypedFrame(PPCContext& c, uint8_t* base, uint32_t bytes) noexcept
      : ctx(c), sp(c.r1.u64), lr(c.lr), active(bytes != 0) {
    if (active) {
      c.r1.u32 -= bytes;
      detail::WriteBe32(base, c.r1.u32, static_cast<uint32_t>(sp));
    }
  }
  ~TypedFrame() noexcept {
    if (active) {
      ctx.r1.u64 = sp;
      ctx.lr = lr;
    }
  }
  TypedFrame(const TypedFrame&) = delete;
  TypedFrame& operator=(const TypedFrame&) = delete;
};

inline uint8_t* GuestBase() noexcept { return g_guest_env.base; }
inline PPCContext& GuestCtx() noexcept { return *g_guest_env.ctx; }
inline uint32_t CallerLr() noexcept { return static_cast<uint32_t>(GuestCtx().lr); }

inline uint32_t GuestAddress(const void* ptr) noexcept {
  if (!ptr) return 0;
  return static_cast<uint32_t>(static_cast<const uint8_t*>(ptr) - GuestBase());
}

template <class T>
inline T* GuestObject(uint32_t address) noexcept {
  return address ? reinterpret_cast<T*>(GuestBase() + address) : nullptr;
}

template <class T>
inline T* StackLocal(uint32_t offset) noexcept {
  return reinterpret_cast<T*>(GuestBase() + GuestCtx().r1.u32 + offset);
}

inline uint32_t StackAddr(uint32_t offset) noexcept {
  return GuestCtx().r1.u32 + offset;
}

inline uint32_t GlobalAddr(uint32_t addr) noexcept {
  return detail::ReadBe32(GuestBase(), addr);
}

template <class T>
inline T* GlobalObject(uint32_t addr) noexcept {
  return GuestObject<T>(detail::ReadBe32(GuestBase(), addr));
}

inline void GuestTrap(uint32_t code) {
#ifndef PVZ_NATIVE_REPLACEMENT_TEST
  ppc_trap(GuestCtx(), GuestBase(), code);
#else
  if (g_guest_env.trap_handler) g_guest_env.trap_handler(GuestCtx(), GuestBase(), code);
#endif
}

template <class T>
struct GuestPtr {
#ifndef PVZ_NATIVE_REPLACEMENT_TEST
  rex::be<uint32_t> raw;
  uint32_t address() const noexcept { return static_cast<uint32_t>(raw); }
  void set_address(uint32_t addr) noexcept { raw = addr; }
#else
  uint8_t raw[4];
  uint32_t address() const noexcept {
    return (uint32_t(raw[0]) << 24) | (uint32_t(raw[1]) << 16) |
           (uint32_t(raw[2]) << 8) | uint32_t(raw[3]);
  }
  void set_address(uint32_t addr) noexcept {
    raw[0] = uint8_t(addr >> 24);
    raw[1] = uint8_t(addr >> 16);
    raw[2] = uint8_t(addr >> 8);
    raw[3] = uint8_t(addr);
  }
#endif

  explicit operator bool() const noexcept { return address() != 0; }
  bool operator==(std::nullptr_t) const noexcept { return address() == 0; }
  bool operator!=(std::nullptr_t) const noexcept { return address() != 0; }

  T* get() const noexcept { return GuestObject<T>(address()); }
  T* operator->() const noexcept { return get(); }
  template <class U = T>
  requires(!std::is_void_v<U>)
  U& operator*() const noexcept { return *get(); }

  GuestPtr& operator=(std::nullptr_t) noexcept {
    set_address(0);
    return *this;
  }
  GuestPtr& operator=(T* ptr) noexcept {
    set_address(GuestAddress(ptr));
    return *this;
  }
  GuestPtr& operator=(uint32_t addr) noexcept {
    set_address(addr);
    return *this;
  }
};
static_assert(sizeof(GuestPtr<void>) == 4);
static_assert(std::is_standard_layout_v<GuestPtr<void>>);

struct CallSite {
  uint32_t lr;
};

namespace detail {
template <class T>
inline uint32_t MarshalArg(T value) noexcept {
  if constexpr (std::is_pointer_v<T>) {
    return GuestAddress(value);
  } else if constexpr (std::is_same_v<T, bool>) {
    return value ? 1u : 0u;
  } else if constexpr (std::is_enum_v<T>) {
    return static_cast<uint32_t>(static_cast<std::underlying_type_t<T>>(value));
  } else {
    return static_cast<uint32_t>(value);
  }
}

template <size_t I, class... Args>
inline void AssignGprArgs(PPCContext& ctx, Args... args) noexcept {
  const std::array<PPCRegister*, 8> regs{
      &ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  const std::array<uint32_t, sizeof...(Args)> values{MarshalArg(args)...};
  for (size_t idx = 0; idx < sizeof...(Args) && idx < 8; ++idx) {
    regs[idx]->u64 = values[idx];
  }
}

template <class... Args>
inline void SetCallArgs(PPCContext& ctx, Args... args) noexcept {
  if constexpr (sizeof...(Args) > 0) {
    static_assert(sizeof...(Args) <= 8, "Guest calls with >8 args not yet supported");
    AssignGprArgs<0>(ctx, args...);
  }
}

template <class Ret>
inline Ret ReadCallReturn(const PPCContext& ctx) noexcept {
  if constexpr (std::is_void_v<Ret>) {
    return;
  } else if constexpr (std::is_pointer_v<Ret>) {
    return GuestObject<std::remove_pointer_t<Ret>>(static_cast<uint32_t>(ctx.r3.u64));
  } else if constexpr (std::is_same_v<Ret, bool>) {
    return static_cast<uint8_t>(ctx.r3.u64) != 0;
  } else if constexpr (std::is_signed_v<Ret>) {
    return static_cast<Ret>(ctx.r3.s64);
  } else {
    return static_cast<Ret>(ctx.r3.u64);
  }
}

template <class T>
inline T UnmarshalArg(const PPCContext& ctx, const uint8_t* base, uint32_t entry_sp,
                      size_t index) noexcept {
  uint64_t raw = 0;
  if (index < 8) {
    const std::array<const PPCRegister*, 8> regs{
        &ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
    raw = regs[index]->u64;
  } else {
    // Low word of each big-endian 8-byte PPC argument slot.
    raw = ReadBe32(base, entry_sp + 0x54u + static_cast<uint32_t>(index - 8) * 8u);
  }
  if constexpr (std::is_pointer_v<T>) {
    return GuestObject<std::remove_pointer_t<T>>(static_cast<uint32_t>(raw));
  } else if constexpr (std::is_same_v<T, bool>) {
    return static_cast<uint8_t>(raw) != 0;
  } else if constexpr (std::is_signed_v<T>) {
    return static_cast<T>(static_cast<int32_t>(static_cast<uint32_t>(raw)));
  } else {
    return static_cast<T>(raw);
  }
}

template <class Ret>
inline void WriteMethodReturn(PPCContext& ctx, Ret value) noexcept {
  if constexpr (std::is_pointer_v<Ret>) {
    ctx.r3.u64 = GuestAddress(value);
  } else if constexpr (std::is_same_v<Ret, bool>) {
    ctx.r3.u64 = value ? 1u : 0u;
  } else if constexpr (std::is_signed_v<Ret>) {
    ctx.r3.s64 = static_cast<int64_t>(value);
  } else {
    ctx.r3.u64 = static_cast<uint64_t>(value);
  }
}

inline void InvokeIndirect(PPCContext& ctx, uint8_t* base) {
#ifndef PVZ_NATIVE_REPLACEMENT_TEST
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
#else
  g_guest_env.call_indirect(ctx, base);
#endif
}
} // namespace detail

template <auto Fn, uint32_t DefaultLr, class Sig>
struct GuestFn;

template <auto Fn, uint32_t DefaultLr, class Ret, class... Args>
struct GuestFn<Fn, DefaultLr, Ret(Args...)> {
  static Ret CallAt(uint32_t lr, Args... args) {
    auto& ctx = GuestCtx();
    detail::SetCallArgs(ctx, args...);
    ctx.lr = lr;
    Fn(ctx, GuestBase());
    return detail::ReadCallReturn<Ret>(ctx);
  }
  static Ret Call(Args... args) { return CallAt(DefaultLr, args...); }
  Ret operator()(Args... args) const { return CallAt(DefaultLr, args...); }
  Ret operator()(CallSite site, Args... args) const { return CallAt(site.lr, args...); }
};

template <uint32_t Slot, uint32_t DefaultLr, class Sig>
struct GuestVirtual;

template <uint32_t Slot, uint32_t DefaultLr, class Ret, class... Args>
struct GuestVirtual<Slot, DefaultLr, Ret(Args...)> {
  template <class Self>
  static Ret CallAt(uint32_t lr, Self* self, Args... args) {
    auto& ctx = GuestCtx();
    uint8_t* base = GuestBase();
    const uint32_t self_addr = GuestAddress(self);
    detail::SetCallArgs(ctx, self_addr, args...);
    const uint32_t vtable = detail::ReadBe32(base, self_addr);
    ctx.ctr.u64 = detail::ReadBe32(base, vtable + Slot);
    ctx.lr = lr;
    detail::InvokeIndirect(ctx, base);
    return detail::ReadCallReturn<Ret>(ctx);
  }
  template <class Self>
  static Ret Call(Self* self, Args... args) {
    return CallAt(DefaultLr, self, args...);
  }
};

template <uint32_t Slot, uint32_t DefaultLr, class Sig>
struct GuestVirtualHiddenRet;

template <uint32_t Slot, uint32_t DefaultLr, class Ret, class... Args>
struct GuestVirtualHiddenRet<Slot, DefaultLr, Ret(Args...)> {
  template <class Self, class Out>
  static Ret CallAt(uint32_t lr, Self* self, Out* out_ptr, Args... args) {
    auto& ctx = GuestCtx();
    uint8_t* base = GuestBase();
    const uint32_t self_addr = GuestAddress(self);
    detail::SetCallArgs(ctx, GuestAddress(out_ptr), self_addr, args...);
    const uint32_t vtable = detail::ReadBe32(base, self_addr);
    ctx.ctr.u64 = detail::ReadBe32(base, vtable + Slot);
    ctx.lr = lr;
    detail::InvokeIndirect(ctx, base);
    return detail::ReadCallReturn<Ret>(ctx);
  }
};

template <auto Method, uint32_t FrameBytes = 0, uint32_t ThisOffset = 0>
void WrapMethod(PPCContext& ctx, uint8_t* base) {
  using Traits = detail::MemberTraits<decltype(Method)>;
  using Class = typename Traits::Class;
  using Return = typename Traits::Return;
  using Tuple = typename Traits::ArgsTuple;

  const uint32_t entry_sp = ctx.r1.u32;
  const uint32_t self_addr = ctx.r3.u32 - ThisOffset;
  Class* self = reinterpret_cast<Class*>(base + self_addr);

  GuestScope scope(ctx, base);
  TypedFrame frame(ctx, base, FrameBytes);

  auto invoke = [&]<size_t... Is>(std::index_sequence<Is...>) -> Return {
    return (self->*Method)(
        detail::UnmarshalArg<std::tuple_element_t<Is, Tuple>>(ctx, base, entry_sp, Is + 1)...);
  };

  if constexpr (std::is_void_v<Return>) {
    invoke(std::make_index_sequence<Traits::Arity>{});
  } else {
    detail::WriteMethodReturn<Return>(ctx, invoke(std::make_index_sequence<Traits::Arity>{}));
  }
}

} // namespace pvz::native
