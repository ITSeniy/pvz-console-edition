#include "controller_assets.h"
#include "guest_memory.h"
#include "input_backend.h"
#include "mouse_bridge.h"
#include "native_dialog.h"
#include "pc_text_runtime.h"
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <atomic>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

REXCVAR_DEFINE_STRING(pvz_controller_glyphs, "auto", "PvZ", "Controller labels: auto, xbox or playstation")
    .allowed({"auto", "xbox", "playstation"});
REXCVAR_DEFINE_BOOL(pvz_asset_audit, false, "Diagnostics", "Dump native strings and seed textures for inspection");
REX_EXTERN(__imp__sub_824B2D20); // pvz_io_readfile_next via CMake
REX_EXTERN(__imp__sub_82199C98);
REX_EXTERN(sub_8227B568); // TodDrawString
namespace {
using pvz::guest::Read;
using pvz::guest::Write;
std::atomic_bool sony_controller{false};
constexpr uint32_t kButtons = 0x82D0AA18, kSmallButtons = 0x82D0A6D0;
constexpr uint32_t kPlayerIcons[] = {0x82D0A808, 0x82D0A7C4};
constexpr uint32_t kControls = 0x82D09E1C, kVsControls = 0x82D0A598;
}

REX_HOOK_RAW(sub_82199C98) {
  // HelpTextImageWidget holds an ImageRef (shared or direct). The book
  // also contains paper and illustrations which must remain visible.
  const auto widget = ctx.r3.u32;
  const auto ref = Read(base, widget + 0xD4), direct = Read(base, widget + 0xD8);
  const auto image = direct ? direct : ref ? Read(base, ref) : 0;
  // A directly loaded copy need not share the global image pointer.
  // Match that widget by its full rectangle on the second sheet only.
  const bool controller = Read(base, widget + 0x40) == 1400 && Read(base, widget + 0x44) == 105 &&
                          Read(base, widget + 0x48) == 384 && Read(base, widget + 0x4C) == 293;
  if ((controller || (image && (image == Read(base, kControls) || image == Read(base, kVsControls)))) &&
      (pvz::MouseOwnsMenus() || pvz::PlayStationLabels())) return;
  __imp__sub_82199C98(ctx, base);
}

void pvz::PublishSonyController(bool sony) { sony_controller.store(sony); }

bool pvz::PlayStationLabels(int user) {
  const auto mode = REXCVAR_GET(pvz_controller_glyphs);
  if (mode != "auto") return mode == "playstation";
  const auto pad = LocalPlayerPad(user);
  if (pad == PadKind::PlayStation) return true;
  return pad == PadKind::None && sony_controller.load();
}

REX_HOOK_RAW(sub_824B2D20) {
  // All reads use the same packed-file path. Only the optional diagnostic
  // needs to keep a copy of the arguments across the call.
  if (!REXCVAR_GET(pvz_asset_audit)) { __imp__sub_824B2D20(ctx, base); return; }
  std::string path;
  for (uint32_t i = 0; i < 256 && base[ctx.r4.u32 + i]; ++i) path += char(base[ctx.r4.u32 + i]);
  std::replace(path.begin(), path.end(), '\\', '/');
  const auto out = ctx.r5.u32, length = ctx.r6.u32;
  __imp__sub_824B2D20(ctx, base);
  if (!ctx.r3.u32 || !out || !length ||
      (path != "images/seeds.ptx" && path != "images/SeedPacket_Larger.ptx")) return;
  const auto data = Read(base, out), size = Read(base, length);
  if (!data || !size) return;
  std::error_code ec;
  const std::filesystem::path dir("runtime-data/diagnostics");
  std::filesystem::create_directories(dir, ec);
  std::ofstream file(dir / std::filesystem::path(path).filename(), std::ios::binary);
  const auto* pixels = rex::system::kernel_memory()->TranslateVirtual<const char*>(data);
  if (pixels && file.write(pixels, size))
    REXLOG_INFO("PvZ texture audit {} bytes {} data {:08X}", path, size, data);
}

// The two original player widgets move with their side and keep the native
// hit bounds. Use their Graphics transform, font and player colour for text.
bool pvz::DrawPlayerDevice(PPCContext& ctx, uint8_t* base) {
  const auto image = ctx.r4.u32;
  if (!image) return false;
  const int player = image == Read(base, kPlayerIcons[0]) ? 0 :
                     image == Read(base, kPlayerIcons[1]) ? 1 : -1;
  if (player < 0 || !LocalPlayersActive()) return false;
  const bool mouse = LocalPlayerPad(player) == PadKind::Mouse;
  if (!mouse && (LocalPlayerPad(player) == PadKind::None || !PlayStationLabels(player))) return false;
  const auto font = Read(base, 0x82D09FD0);
  if (!font) return false;
  const auto label = std::u16string(player ? u"P2  " : u"P1  ") +
      (mouse ? PortText({u"Mouse", u"Maus", u"Ratón", u"Souris", u"Mouse", u"マウス"}) : u"PS");
  const auto temp = ctx.r1.u32 - 0x60;
  dialog::Init(ctx, base, temp, label);
  auto work = GuestFrame(ctx, ctx.r3.u32, temp, ctx.r5.s32 + int(Read(base, image + 36)) / 2,
      ctx.r6.s32 + int(Read(base, image + 40)) / 2 + 8, font);
  work.r8.u64 = player ? 0x00000050000000FFull : 0x000000FF000000E0ull;
  work.r9.u64 = player ? 0x000000FF000000FFull : 0x00000040000000FFull;
  work.r10.u64 = 2;  // centered
  sub_8227B568(work, base);
  GuestCall(ctx, base, sub_821256C0, temp);
  static thread_local unsigned shown = 0;
  if (!(shown & (1u << player))) {
    REXLOG_INFO("PvZ native device label P{} {}", player + 1, mouse ? "mouse" : "PlayStation");
    shown |= 1u << player;
  }
  return true;
}

uint32_t pvz::ResolveControllerImage(uint32_t image, uint8_t* base) {
  if (!image) return 0;
  if (image == Read(base, kButtons) || image == Read(base, kSmallButtons)) {
    if (!MouseOwnsMenus() || SecondPlayerPromptOpen()) return image;
    if (LocalPlayersActive()) {
      for (int user = 0; user < 2; ++user) {
        const auto pad = LocalPlayerPad(user);
        if (pad == PadKind::Xbox || pad == PadKind::PlayStation) return image;
      }
    }
    return 0;
  }
  // These reanimation tracks contain baked-in Xbox button artwork.
  if (!MouseOwnsInput()) return image;
  const auto size = Read(base, image + 0x1C);
  if (!size || size >= 128) return image;
  const auto data = Read(base, image + 0x20) < 16 ? image + 0xC : Read(base, image + 0xC);
  if (!data) return image;
  if (size != 15 && size != 19 && size != 22 && size != 26) return image;
  std::string name(reinterpret_cast<const char*>(base + data), size);
  std::replace(name.begin(), name.end(), '\\', '/');
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  if (name.ends_with(".ptx")) name.resize(name.size() - 4);
  return name == "reanim/a_button" || name == "reanim/x_button" || name == "images/survival_button" ? 0 : image;
}

// The atlas renderer bypasses Graphics image hooks. Adapt only the temporary
// transform used by DrawTrack; animation definitions and hit testing are intact.
REX_EXTERN(__imp__sub_821E0068);
REX_HOOK_RAW(sub_821E0068) {
  const auto reanimation = ctx.r3.u32, transform = ctx.r5.u32;
  const bool drawing = ctx.lr == 0x821E08B0 && pvz::MouseOwnsMenus();
  __imp__sub_821E0068(ctx, base);
  if (!drawing) return;
  auto image = Read(base, transform + 0x20);
  const auto definition = Read(base, reanimation + 0x28);
  const auto atlas = definition ? Read(base, definition + 0xC) : 0;
  if (image && image <= 1000 && atlas) image = Read(base, atlas + (image - 1) * 20 + 0x10);
  if (image > 1000 && !pvz::ResolveControllerImage(image, base))
    Write(base, transform + 0x18, 0xBF800000); // invisible frame, render-only
}
