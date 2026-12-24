# macOS test build

This is an experimental native build for macOS @MINIMUM@ or newer. It contains no
game data: you need your own Xbox 360 copy of the game, either the XBLA package
or a disc image (`.iso`).

The `apple-silicon` archive is for M-series Macs, the `intel` archive for older ones.
The Apple Silicon version was built on an Intel Mac and has not been played by
the developer, so reports of what works and what fails are very useful.

## First launch

1. Move `Plants vs. Zombies - Console Edition.app` to Applications or any other folder.
2. Open it. macOS will say that it cannot check the developer, because the app has no
   paid Apple certificate.
3. Open *System Settings → Privacy & Security*, scroll down and choose *Open Anyway*.
4. Choose your game package or disc image.

Game files, saves, settings and logs are kept in `~/.local/share/pvz-console-edition`. To open this
folder, choose *Go → Go to Folder* in Finder.

## Reporting a problem

Please attach the newest file from `~/.local/share/pvz-console-edition/logs` and say which Mac and
which macOS version you use. If the game does not start at all, run it from Terminal
and copy the output:

```sh
"/Applications/Plants vs. Zombies - Console Edition.app/Contents/MacOS/Plants vs. Zombies - Console Edition"
```
