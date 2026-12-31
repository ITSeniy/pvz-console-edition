<p align="center">
  <img src="docs/images/logo.png" alt="Plants vs. Zombies: Console Edition" width="460">
</p>

<p align="center">
  <b>The Xbox 360 version of Plants vs. Zombies, running natively on Windows, with a mouse.</b><br>
  <a href="README.ru.md">Читать на русском</a>
</p>

<p align="center">
  <a href="https://recomplauncher.com/game/pvz-console-edition"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

---

The Xbox Live Arcade release of Plants vs. Zombies was the "deluxe" console edition:
local Versus, two-player Co-op, extra mini-games and a few things the PC version never
got. Its only drawback was that it lived on a console.

This project is a static recompilation of that release. The original PowerPC code was
translated to x86-64 with [ReXGlue](https://github.com/rexglue/rexglue-sdk) and runs as
a regular Windows program, without an emulator underneath. On top of it, the game learned
to work with a mouse: menus, the lawn, every mini-game and the multiplayer modes.

**No game files are included.** You need your own copy of the Xbox 360 game: the XBLA
package or a disc image. The program reads them on first launch.

> Version **0.8.1.1** is a beta. It is playable from start to finish, but rough edges remain.
> See [Known issues](#known-issues).

## Screenshots

<table>
  <tr>
    <td><img src="docs/images/screenshots/main-menu.jpg" alt="Main menu"></td>
    <td><img src="docs/images/screenshots/survival-pool.jpg" alt="Survival: Pool"></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/raining-seeds.jpg" alt="It's Raining Seeds"></td>
    <td><img src="docs/images/screenshots/heavy-weapon.jpg" alt="Heavy Weapon"></td>
  </tr>
</table>

## What you get

- **The whole console game.** Adventure, every mini-game, puzzle and survival mode, Zen
  Garden, Crazy Dave's shop, the Almanac, the Tree of Wisdom and Heavy Weapon. Nothing is cut.
- **Real mouse controls in two flavours:**
  - **PC mode** works the way the PC game does: click a seed packet, then a tile; click
    the sun to collect it.
  - **Console mode** keeps the Xbox logic: the cursor snaps to tiles and the wheel cycles
    seed packets.

  You can switch modes at any time in *Options → PC Settings*.
- **Two players in Adventure.** Press `START` on player 2's gamepad while choosing
  plants or on the lawn. Both players can pick cards for the shared bank. Even
  with a full bank, the first press only joins the game. On the lawn, pressing
  `START` again pauses the game. To switch from mouse to gamepad for solo play,
  move the stick first.
- **Local Versus and Co-op with a mouse and a gamepad.** One player takes the mouse, the
  other a controller. Menus belong to player 1's device, so nobody steals the pause menu.
- **Assign local players** in *PC Settings → Controls → P1/P2*. Leave it on *Auto*
  for the usual first-input behavior, or choose the devices in P1/P2 order.
  Pad 1 and Pad 2 follow the order detected by the game. Your choice takes effect
  next match in Adventure, Co-op and Versus. Missing devices trigger automatic
  assignment for that match. In Adventure, a P2 mouse joins by clicking a plant
  card or the lawn. The first click on a card leaves the selection unchanged.
- **Versus and Co-op over the network (new, experimental).** Press `F9` in the main menu
  to host or join over a local network or by IP address. Each player uses their own mouse
  or gamepad, and the guest plays with the host's unlocks while their own save stays untouched.
  See [Playing over the network](#playing-over-the-network).
- **Gamepads work as on the console,** and switching between the mouse and the gamepad
  happens on the fly. The Controls page follows the active device.
- **Bonus mini-games.** Finish every regular mini-game and a *Bonus Games* page opens with
  the hidden modes left in the game's data.
- **Smooth frame pacing.** With VSync the game targets one frame per refresh
  up to 100 Hz. Faster displays use a whole number of refreshes per frame
  to stay within 100 FPS. At 165 Hz the target is 82.5 FPS.
- **Easy setup.** On first launch, point it at your game package or a disc `.iso` and it
  imports and checks the files itself. A disc copy unlocks the full game right away.
- **Six languages.** English, German, Spanish, French, Italian and Japanese, from the
  game's own language packs. Pick one in *Options → PC Settings → Game → Language*; it applies
  on the next launch. The port's own buttons, mouse hints and menus follow it too.
- **Sharper picture.** With *Auto* the game renders at the size of its window; 1x to 4x of
  the original 1280x720 can also be fixed. Change it in *Options → PC Settings → Video →
  Resolution*; it applies on the next launch.
- **Keyboard shortcuts.** `1`–`9` and `0` take seed packets, `X` the shovel. Every key,
  including pause and screenshot, can be changed in *Options → PC Settings → Controls →
  Keyboard*.
- **Small PC touches.** A quit confirmation, achievements and cheat codes in a PC menu,
  `Escape` for pause, and a "Skip" button on the credits.

## Getting started

**RecompLauncher (0.8.1.1 and later)**

Choose your Xbox 360 package or ISO in *Easy Setup*. For a purchased XBLA copy, tick
*I own the full XBLA game*. Leave it off for Trial. A supported retail disc enables Full
automatically. Press *Play* to start the game directly. Remove the old manual launch
options if you used them.

Windows and Linux share the same `assets/` and `runtime-data/user/` with the start
scripts in this installation. Backups include your saves, achievements and `pvz.toml`.
Launcher logs are in `recompdata/logs/`. On macOS, the launcher keeps its own profile in
the installation folder, separate from a standalone app.

Big Picture opens in borderless fullscreen with controller input. Your desktop setting
is kept for the next launch. Recomp Achievements uses the 12 Xbox 360 achievements
when the launcher supplies a session. Existing unlocks are marked as earlier.

**Standalone**

1. Download your build from [Releases](../../releases). Unpack the ZIP or, on Linux,
   make the AppImage executable and run it directly.
2. Run `Start.bat`. On Linux and macOS, follow the `README` file in the archive instead.
3. In the system file picker, choose either of the following files.
   - the XBLA package from your Xbox storage (folder `584109FF\000D0000`), or
   - an Xbox 360 disc image (`.iso`) that contains the game.
4. After checking the package, the game asks whether you purchased the full version.
   Choose Yes for Full, No for Trial or Cancel to exit without installing.
   A disc image installs the full game automatically.

Supported game build: TitleID `584109FF`, version `0.0.1.4`. Other builds are rejected,
because the recompiled code is tied to this exact executable.

### Controls

| | PC mode | Console mode |
|---|---|---|
| Left button | pick a seed / plant / collect | plant / collect |
| Right button | cancel what you hold | dig up (hold) |
| Wheel | — | cycle seed packets |
| Middle button | — | butter a zombie (Co-op) |
| `1`–`9`, `0` | pick up (or put back) seed packet 1–10 | select seed packet 1–10 |
| `X` | pick up (or put back) the shovel | dig up (hold) |
| `Escape` | pause | pause |
| `F9` | network game (main menu) | network game (main menu) |
| `F12` | screenshot (PNG in `screenshots`) | screenshot |

Keys can be changed in *Options → PC Settings → Controls → Keyboard*. Saves and settings live in
`runtime-data\user`.

### Playing over the network

Both players need the same version of the port.

1. Both open the main menu and press `F9`.
2. One chooses *Host*. The other chooses *LAN* on the same network, or *Join* and enters the
   host's address.
3. Once connected, start Versus or Co-op as usual.

Over the internet the host's router has to let the UDP port through (27015 unless changed),
or both players can use a relay server (`pvz-udp-relay`, built from this repository). There
is no public relay or matchmaking.

## Known issues

These are the problems we know about in 0.8.1.1:

- **Linux and macOS versions are test builds.** The Linux and Intel Mac versions have been
  launched but far from played through. The Apple Silicon version has never been run by the
  developer. Reports are very welcome, including "it does not start".
- **Native graphics, sound, files and input are new** and not fully tested on any system. If
  something is wrong, [switch that part off](#if-graphics-sound-saves-or-controllers-misbehave)
  and create an issue with a log.
- **Network play is new.** So far it has been verified between two copies on one computer,
  including lost packets, not between separate computers. An interrupted match cannot be resumed.
  The Steam entry in the network window needs a Steam library that is not included.
- **No Xbox LIVE features.** Leaderboards, mail and friends' houses need LIVE; the
  game explains this instead of failing. Survival Endless has no local leaderboard yet.
- **Physical controllers** were tested less than the mouse. In particular, DualShock and
  DualSense detection and two real gamepads in one match need more testing.
- **PlayStation controls** use text labels in the game's own font. If an adapter
  reports an Xbox controller, set `pvz_controller_glyphs = "playstation"` in `pvz.toml`.
  The default is `"auto"`. The Xbox layout keeps its original artwork.
- **F4** opens PC Settings from the main menu. Use Help & Options during play.
- **PS3 dumps cannot be used to play.** The port needs the Xbox executable; see
  [docs/distribution.md](docs/distribution.md).
- **Game speed.** The I, Zombie replay ran at 100 simulation steps per second
  with both 60 and 100 FPS limits and VSync off. With VSync on a 165 Hz display
  the replay ran at about 82 FPS with the same simulation speed in both
  windowed and borderless modes on Windows.
  Gamepad menu repeat runs at 100 Hz. If buttons skip
  a menu item, try `--pvz_gamepad_repeat_fix=false` for comparison.

### If graphics, sound, saves or controllers misbehave

The port replaces four parts of the console code with its own: graphics, sound, files and
input. *Options → PC Settings → Compatibility* switches each one back to the original
Xbox 360 code separately; the choice applies on the next launch, and saves work either way.
If the game does not get as far as the menu, add the matching line to the top of
`runtime-data\user\pvz.toml`: `pvz_native_render`, `pvz_native_audio`, `pvz_native_io` or
`pvz_native_input`, followed by ` = false`.

Version 0.8.1 fixes delayed XM notes and the timing of the night drum track.
The [replay report](docs/native-port/reports/0.8.1-replays.md) compares native audio with the game's original FMOD backend.

*Detailed log* on the same page records what these parts do, from that moment on. Turn it
on, repeat the problem, and say in the issue which switch helped.

Found something else? Open an issue and attach the newest file from the `logs` folder.

## Roadmap

The long-term goal is the ultimate console edition of Plants vs. Zombies: everything
the console releases offered, in one place, on the platforms you play on.

**Done**
- [x] Mouse controls for every screen and mode
- [x] Local Versus and Co-op with a mouse + gamepad
- [x] First-run import from an XBLA package or a disc image
- [x] Choose the game language (English, German, Spanish, French, Italian, Japanese)
- [x] PC additions (buttons, mouse hints, PC menus) in every game language
- [x] Higher rendering resolutions, up to the size of the window
- [x] Rebindable keyboard shortcuts, with seed packets on the digits and the shovel on `X`
- [x] Native graphics (Direct3D 12), sound, files and input in place of the console's own
- [x] Versus and Co-op over a local network or a direct connection
- [x] First test builds for Linux and macOS

**Next**
- [ ] Widescreen-friendly UI
- [ ] PC-style mouse art (cursor, tool icons) instead of console leftovers
- [ ] Local leaderboard for Survival Endless
- [ ] Wider controller testing (DualSense, Switch Pro, two pads at once)
- [ ] Linux and macOS versions tested by more players, above all on Apple Silicon
- [ ] Network play tested between more computers, with easier internet connections

**Later**
- [ ] Online leaderboards and mail
- [ ] Features from other console releases, such as Zombatar from the PS Vita version
- [ ] Mobile (Android, iOS) and Nintendo Switch — under consideration, no promises
- [ ] Release 1.0

## Building from source

### macOS (experimental)

Use Xcode Command Line Tools with a C++23 compiler, CMake 3.25+, Ninja and a
Metal-capable GPU. Importing an Xbox package also requires Python 3.9+.
The build script selects the Intel or Apple Silicon SDK, checks the downloaded
archive against `sdk.lock.json` and keeps the SDK under `tools/rexglue-sdk/`.

```sh
./build-macos.sh check
./build-macos.sh build "/path/to/your/XBLA-package-or-disc.iso"
./build-macos.sh run
```

`check` works without game files. It compiles the Vulkan backend, replay and import
code and runs the host tests, including a MoltenVK graphics queue check.
After the first import, use `./build-macos.sh build` to rebuild from `assets/`.
The script builds and launches Release by default. You can also use Finder to open
`Plants vs. Zombies - Console Edition.app` from `out/build/mac-<arch>-release/`.
Keep the app there so it can find `assets/`, saves in `runtime-data/user/` and logs in `logs/`.
For Debug, use `PVZ_BUILD_TYPE=debug ./build-macos.sh build` and
`PVZ_BUILD_TYPE=debug ./build-macos.sh run`.
Pass `--pvz_present_trace=true` to log guest FPS and median, 95th percentile and
maximum frame intervals every two seconds. The script makes no ownership
declaration for an XBLA import. Mouse controls are enabled by default.
If the intro stutters, use `./build-macos.sh run --pvz_skip_intro=true`.

An Intel Mac can also build the Apple Silicon version, but cannot run it:

```sh
PVZ_ARCH=arm64 ./build-macos.sh build
PVZ_ARCH=arm64 ./build-macos.sh package
```

`package` puts a signed-to-run-locally app without game data into `dist/`. Leave out
`PVZ_ARCH` to package the version for the Mac you are on. Generated code contains parts
of the game, so build the app on your own computer. The GitHub workflow runs only `check`.

For fullscreen, use **Help & Options → PC Settings → Video → Display**. The game stays in
the current macOS Space to keep the picture visible during transitions. The
green button zooms the window. To test native fullscreen Spaces, use
`SDL_VIDEO_MAC_FULLSCREEN_SPACES=1 ./build-macos.sh run`.

The [macos_display.csv](tests/replays/macos_display.csv) replay compares VSync
in windowed and fullscreen modes on level 1-1. Set `--user_data_root` to a
fresh directory and pass `--pvz_skip_intro=true`, `--pvz_vsync=false`,
`--pvz_present_trace=true` and
`--pvz_input_replay="$PWD/tests/replays/macos_display.csv"` to the game.
Close the game after `PvZ replay completed` appears in the log.

### Windows

You need Windows x64, Visual Studio 2022+ with the C++ workload, Clang/LLVM, CMake,
Ninja and Python 3.10+. The game's code is generated from your own copy of the game, so
building the game requires that copy.

```powershell
.\setup.ps1 -Build -Package 'C:\path\to\584109FF\000D0000\<package>'
.\build.bat test
```

Technical notes, hook addresses and test reports are in [docs/](docs/). Start with
[docs/technical-notes.md](docs/technical-notes.md).

## AI assistance

This project was built with the help of AI tools, mainly [Claude Code](https://claude.com/claude-code).
They were used for reverse engineering, writing code and documentation, and testing.

## Legal

This is an unofficial fan project. It is not affiliated with or endorsed by PopCap Games,
Electronic Arts or Microsoft. *Plants vs. Zombies* and its logo are trademarks of their
owners. The repository and the release archives contain no game data. To play, you need a
copy of the game you own.

The recompiler and runtime are [ReXGlue](https://github.com/rexglue/rexglue-sdk), which
builds on the [Xenia](https://xenia.jp) project. Their licenses are in
[third_party/](third_party/) and in the release archive.
