#!/bin/sh
# Starts the game from its own folder with the same layout as Start.bat on
# Windows: game files in assets/, settings in runtime-data/, logs in logs/.
# Optional first argument: your Xbox package or disc image, used on first launch.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
mkdir -p runtime-data logs
package="$1"
log="logs/run-$(date +%Y%m%d-%H%M%S).log"
./pvz-console-edition --game_data_root assets --user_data_root runtime-data/user \
    --cache_root runtime-data/cache --log_file "$log" --log_flush_interval 1 \
    --pvz_mouse_cursor=true ${package:+"--pvz_unlock_package=$package"}
status=$?
if [ "$status" -ne 0 ]; then
    echo "Game exited with code $status. Please send $log"
fi
exit "$status"
