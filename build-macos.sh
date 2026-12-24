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
    package) package=; if [ "$#" -gt 0 ]; then echo "Usage: $0 package" >&2; exit 2; fi ;;
    run) ;;
    *) echo "Usage: $0 check | build [package-or-iso] | run [arguments...] | package" >&2; exit 2 ;;
esac
cd "$(dirname "$0")"

case "$(uname -s)-$(uname -m)" in
    Darwin-x86_64) host_arch=amd64 ;;
    Darwin-arm64)  host_arch=arm64 ;;
    *) echo "Run this script on an Intel or Apple Silicon Mac." >&2; exit 1 ;;
esac
# An Intel Mac can also build for Apple Silicon, but cannot run the result.
arch=${PVZ_ARCH:-$host_arch}
case "$host_arch-$arch" in
    amd64-amd64|arm64-arm64|amd64-arm64) ;;
    *) echo "Use PVZ_ARCH=amd64 or arm64. Intel builds need an Intel Mac." >&2; exit 2 ;;
esac
platform="mac-$arch"
variant=${PVZ_BUILD_TYPE:-release}
if [ "$action" = check ]; then variant=debug; fi
case "$variant" in
    debug|release) ;;
    *) echo "Use PVZ_BUILD_TYPE=debug or release" >&2; exit 2 ;;
esac
if [ "$action" = package ] && [ "$variant" != release ]; then
    echo "Only release builds are packaged." >&2
    exit 2
fi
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
    if [ "$arch" != "$host_arch" ]; then
        echo "This Mac cannot run the $arch build. Copy it to an Apple Silicon Mac." >&2
        exit 1
    fi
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
sdk_root="$PWD/tools/rexglue-sdk/$version"
stage=
trap 'if [ -n "$stage" ]; then rm -rf "$stage"; fi' EXIT

# Download, check and unpack one SDK architecture unless it is already there.
install_sdk() {
    sdk_platform="mac-$1"
    if [ -x "$sdk_root/$sdk_platform/bin/rexglue" ]; then return; fi
    sha=$(plutil -extract "macos_sha256.$1" raw sdk.lock.json)
    name="rexglue-sdk-$version-$sdk_platform.zip"
    archive=".cache/$name"
    mkdir -p .cache "$sdk_root"
    stage=$(mktemp -d "$sdk_root/.unpack.XXXXXXXX")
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
    test -x "$stage/$sdk_platform/bin/rexglue"
    if [ -e "$sdk_root/$sdk_platform" ]; then
        echo "Incomplete SDK at $sdk_root/$sdk_platform. Move it aside before retrying." >&2
        exit 1
    fi
    mv "$stage/$sdk_platform" "$sdk_root/$sdk_platform"
    rm -rf "$stage"
    stage=
}

install_sdk "$arch"
sdk="$sdk_root/$platform"
codegen="$sdk/bin/rexglue"
if [ "$arch" != "$host_arch" ]; then
    # Codegen runs here, so it comes from this Mac's own SDK.
    install_sdk "$host_arch"
    codegen="$sdk_root/mac-$host_arch/bin/rexglue"
    set -- -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/macos-arm64-cross.cmake" \
        -DREXGLUE_CODEGEN_EXECUTABLE="$codegen"
else
    set --
fi

if [ "$action" = check ]; then
    # Keep the host-only cache separate from the full Debug build.
    build="out/build/$platform-check"
    target=macos-check
    if [ "$arch" != "$host_arch" ]; then
        echo "Compiling the $arch checks. They can only run on an Apple Silicon Mac."
        target=macos-check-build
    fi
else
    if [ -n "$package" ]; then
        python3 scripts/import_game.py "$package" assets
    fi
    verify_game
    # CMake reads the generated list of translation units at configure time.
    if [ ! -f generated/default/sources.cmake ]; then
        "$codegen" codegen pvz_manifest.toml
    fi
    target=pvz
fi

cmake --preset "$preset" -B "$build" -DBUILD_TESTING=ON -DREXSDK_VERSION="$version" \
    -Drexglue_DIR="$sdk/lib/cmake/rexglue" -DCMAKE_CXX_COMPILER="$(command -v "${CXX:-clang++}")" \
    -DREXGLUE_RECOMP_DEBUG_INFO=none -DCMAKE_OSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.3}" "$@"
cmake --build "$build" --target "$target" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
if [ "$action" = package ]; then ./scripts/package_macos.sh "$arch"; fi
