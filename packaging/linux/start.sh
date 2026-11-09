#!/bin/sh
# Starts the game from its own folder, so settings and game files stay beside it.
# Optional first argument: your Xbox package or disc image, used on first launch.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
if [ -n "$1" ]; then
    exec ./pvz-console-edition --pvz_unlock_package="$1"
fi
exec ./pvz-console-edition
