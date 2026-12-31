# macOS test build

This is an experimental native build for macOS @MINIMUM@ or newer. It contains no
game data: you need your own Xbox 360 copy of the game, either the XBLA package
or a disc image (`.iso`).

The `apple-silicon` archive is for M-series Macs, the `intel` archive for older ones.
The developer has launched the Intel version but is far from having played it through.
The Apple Silicon version was built on an Intel Mac and has never been run by the
developer. Reports of what works and what fails are very useful, including "it does
not start".

**RecompLauncher (0.8.1.1 and later)**

Choose your Xbox 360 package or ISO in *Easy Setup*. For a purchased XBLA copy, tick
*I own the full XBLA game*. Leave it off for Trial. A supported retail disc enables Full
automatically. Press *Play* to start the game directly. Remove the old manual launch
options if you used them.

Keep the app inside the installation when using RecompLauncher. Its profile lives in
`runtime-data/user/` there and is separate from the standalone profile.

## First launch

1. Move `Plants vs. Zombies - Console Edition.app` to Applications or any other folder.
2. Open it. macOS will say that it cannot check the developer, because the app has no
   paid Apple certificate.
3. Open *System Settings → Privacy & Security*, scroll down and choose *Open Anyway*.
4. Choose your game package or disc image.

Game files, saves, settings and logs are kept in `~/.local/share/pvz-console-edition`. To open this
folder, choose *Go → Go to Folder* in Finder.

## Reporting a problem

The graphics, sound, file and input code is new. *Options → PC Settings → Compatibility*
switches each part back to the original code separately, from the next launch. If one
of them helps, please say which. *Detailed log* on the same page helps to find the cause.

Please attach the newest file from `~/.local/share/pvz-console-edition/logs` and say which Mac and
which macOS version you use. If the game does not start at all, run it from Terminal
and copy the output:

```sh
"/Applications/Plants vs. Zombies - Console Edition.app/Contents/MacOS/Plants vs. Zombies - Console Edition"
```
