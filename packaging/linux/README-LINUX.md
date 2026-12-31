# Linux test build (x86_64)

This is an experimental native build. The developer has launched
it but is far from having played it through, so reports of what works and what fails
are very useful.
It contains no game data: you need your own Xbox 360 copy of the game.

**RecompLauncher (0.8.1.1 and later)**

Choose your Xbox 360 package or ISO in *Easy Setup*. For a purchased XBLA copy, tick
*I own the full XBLA game*. Leave it off for Trial. A supported retail disc enables Full
automatically. Press *Play* to start the game directly. Remove the old manual launch
options if you used them.

## Requirements

- x86_64 Linux with glibc 2.35 or newer and libstdc++ from GCC 13 or newer
- A Vulkan driver (check with `vulkaninfo --summary`)
- GTK 3
- `zenity` or `kdialog`, for the file picker on first launch

## AppImage

Make the file executable and run it. RecompLauncher unpacks the image and runs
`AppRun` automatically. Outside the launcher, the AppImage keeps imports, saves and
logs under `$XDG_DATA_HOME/pvz-console-edition` (normally
`~/.local/share/pvz-console-edition`). Caches go under `$XDG_CACHE_HOME` or `~/.cache`.
You can pass the path to your package or ISO as the only argument.

## Running the ZIP

```bash
chmod +x start.sh pvz-console-edition
./start.sh
```

If no file picker is available, pass your package or disc image directly:

```bash
./start.sh "/path/to/your/package-or-disc.iso"
```

On Wayland sessions the game uses native Wayland by default and falls back to X11 if needed.
To force a specific backend, set `SDL_VIDEO_DRIVER` (or pass `--video_driver=x11` / `wayland`):

```bash
SDL_VIDEO_DRIVER=x11 ./start.sh
```

The window icon is set automatically on X11 and on Wayland compositors that support
`xdg-toplevel-icon-v1`. If you create a `.desktop` launcher for another compositor, use
`io.github.itseniy.pvz-console-edition` as the desktop ID / `StartupWMClass` with the
bundled `io.github.itseniy.pvz-console-edition.png` icon.

## Reporting a problem

The graphics, sound, file and input code is new. *Options → PC Settings → Compatibility*
switches each part back to the original code separately, from the next launch. If one
of them helps, please say which. *Detailed log* on the same page helps to find the cause.

Please attach the log from this folder and say which of these you used:
keyboard, mouse or controller; X11 or Wayland; and your distribution.
For missing libraries, include the output of:

```bash
ldd ./pvz-console-edition ./librexruntime.so ./librexgpu-xenos.so | grep "not found"
```
