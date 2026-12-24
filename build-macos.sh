#!/bin/sh
# Build and run from the project root, even when called from another directory.
set -eu
# Resolve a relative package path before changing the working directory.
action=${1:-check}
if [ "$#" -gt 0 ]; then shift; fi
case "$action" in
    check) if [ "$#" -gt 0 ]; then echo "Usage: $0 check" >&2; exit 2; fi ;;
    build)
        if [ "$#" -gt 1 ]; then echo "Usage: $0 build [package-or-iso]" >&2; exit 2; fi
        case "${1:-}" in
            ""|/*) package=${1:-} ;;
            *) package="$PWD/$1" ;;
        esac ;;
    run) ;;
    *) echo "Usage: $0 check | build [package-or-iso] | run [arguments...]" >&2; exit 2 ;;
esac
cd "$(dirname "$0")"

case "$(uname -s)-$(uname -m)" in
    Darwin-x86_64) arch=amd64 ;;
    Darwin-arm64)  arch=arm64 ;;
    *) echo "Run this script on an Intel or Apple Silicon Mac." >&2; exit 1 ;;
esac
platform="mac-$arch"
variant=${PVZ_BUILD_TYPE:-release}
if [ "$action" = check ]; then variant=debug; fi
case "$variant" in
    debug|release) ;;
    *) echo "Use PVZ_BUILD_TYPE=debug or release" >&2; exit 2 ;;
esac
preset="$platform-$variant"
build="out/build/$preset"

verify_game() {
    if [ ! -f assets/default.xex ]; then
        echo "Game files missing. Run $0 build /path/to/your/package first." >&2
        exit 1
    fi
    for entry in default.xex:xex main.pak:main_pak en.pak:en_pak; do
        digest=$(plutil -extract "${entry#*:}_sha256" raw config/game.lock.json)
        printf '%s  assets/%s\n' "$digest" "${entry%:*}" | shasum -a 256 -c -
    done
}

if [ "$action" = run ]; then
    name="Plants vs. Zombies - Console Edition"
    exe="$build/$name.app/Contents/MacOS/$name"
    if [ ! -x "$exe" ]; then echo "Run $0 build first." >&2; exit 1; fi
    verify_game
    mkdir -p runtime-data/user runtime-data/cache logs
    exec "$exe" --game_data_root "$PWD/assets" --user_data_root "$PWD/runtime-data/user" \
        --cache_root "$PWD/runtime-data/cache" --log_file "$PWD/logs/run-$(date +%Y%m%d-%H%M%S).log" \
        --log_flush_interval 1 --pvz_mouse_cursor=true "$@"
fi

# Allow a local CMake/Ninja installation without replacing tools on PATH.
export PATH="$PATH:$PWD/.cache/bin"
for tool in cmake ninja "${CXX:-clang++}"; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
"${CXX:-clang++}" --version

version=$(plutil -extract version raw sdk.lock.json)
sha=$(plutil -extract "macos_sha256.$arch" raw sdk.lock.json)
name="rexglue-sdk-$version-$platform.zip"
archive=".cache/$name"
sdk_root="$PWD/tools/rexglue-sdk/$version"
sdk="$sdk_root/$platform"

if [ ! -x "$sdk/bin/rexglue" ]; then
    mkdir -p .cache "$sdk_root"
    stage=$(mktemp -d "$sdk_root/.unpack.XXXXXXXX")
    trap 'rm -rf "$stage"' EXIT
    if [ ! -f "$archive" ]; then
        curl -fL --retry 2 -o "$stage/$name" \
            "https://github.com/rexglue/rexglue-sdk/releases/download/v$version/$name"
        mv "$stage/$name" "$archive"
    fi
    if ! printf '%s  %s\n' "$sha" "$archive" | shasum -a 256 -c -; then
        echo "Check failed. Remove $archive before retrying." >&2
        exit 1
    fi
    unzip -q "$archive" -d "$stage"
    test -x "$stage/$platform/bin/rexglue"
    if [ -e "$sdk" ]; then
        echo "Incomplete SDK at $sdk. Move it aside before retrying." >&2
        exit 1
    fi
    mv "$stage/$platform" "$sdk"
fi

if [ "$action" = check ]; then
    # Keep the host-only cache separate from the full Debug build.
    build="out/build/$platform-check"
    target=macos-check
else
    if [ -n "$package" ]; then
        python3 scripts/import_game.py "$package" assets
    fi
    verify_game
    # CMake reads the generated list of translation units at configure time.
    if [ ! -f generated/default/sources.cmake ]; then
        "$sdk/bin/rexglue" codegen pvz_manifest.toml
    fi
    target=pvz
fi

cmake --preset "$preset" -B "$build" -DBUILD_TESTING=ON -DREXSDK_VERSION="$version" \
    -Drexglue_DIR="$sdk/lib/cmake/rexglue" -DCMAKE_CXX_COMPILER="$(command -v "${CXX:-clang++}")" \
    -DREXGLUE_RECOMP_DEBUG_INFO=none
cmake --build "$build" --target "$target" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
