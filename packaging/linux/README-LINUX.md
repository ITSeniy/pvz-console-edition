# Linux test build (x86_64)

This is an experimental native build. It has not been run on Linux by the
developer yet, so reports of what works and what fails are very useful.
It contains no game data: you need your own Xbox 360 copy of the game.

## Requirements

- x86_64 Linux with glibc 2.35 or newer and libstdc++ from GCC 13 or newer
- A Vulkan driver (check with `vulkaninfo --summary`)
- GTK 3
- `zenity` or `kdialog`, for the file picker on first launch

## Running

```bash
chmod +x start.sh pvz-console-edition
./start.sh
```

If no file picker is available, pass your package or disc image directly:

```bash
./start.sh "/path/to/your/package-or-disc.iso"
```

## Reporting a problem

Please attach the log from this folder and say which of these you used:
keyboard, mouse or controller; X11 or Wayland; and your distribution.
For missing libraries, include the output of:

```bash
ldd ./pvz-console-edition ./librexruntime.so ./librexgpu-xenos.so | grep "not found"
```
