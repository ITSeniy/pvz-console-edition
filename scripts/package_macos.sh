#!/bin/sh
# Pack the built macOS app into a ZIP without game data.
# Called by "build-macos.sh package", which first brings the build up to date.
set -eu
case "${1:-}" in
    amd64) machine=x86_64; label=intel ;;
    arm64) machine=arm64;  label=apple-silicon ;;
    *) echo "Usage: $0 amd64|arm64" >&2; exit 2 ;;
esac
arch=$1
cd "$(dirname "$0")/.."
root=$PWD
app="Plants vs. Zombies - Console Edition.app"
built="out/build/mac-$arch-release/$app"
if [ ! -d "$built" ]; then echo "Run PVZ_ARCH=$arch ./build-macos.sh build first." >&2; exit 1; fi

version=$(plutil -extract CFBundleShortVersionString raw "$built/Contents/Info.plist")
name="pvz-console-edition-$version-macos-$label-$(date +%Y%m%d)"
archive="$root/dist/$name.zip"
if [ -e "$archive" ]; then echo "$archive already exists. Move it aside first." >&2; exit 1; fi
stage=$(mktemp -d "${TMPDIR:-/tmp}/pvz-package.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
out="$stage/$name"
mkdir -p "$out/licenses" dist
ditto "$built" "$out/$app"
contents="$out/$app/Contents"

# codesign treats every file under MacOS as code. Keep only programs and
# libraries there. The SDK also looks for Vulkan in Resources/vulkan.
mkdir -p "$contents/Resources"
mv "$contents/MacOS/vulkan" "$contents/Resources/vulkan"
mv "$contents/MacOS/pc_defaults.toml" "$contents/Resources/pc_defaults.toml"
ln -s ../Resources/pc_defaults.toml "$contents/MacOS/pc_defaults.toml"

find "$contents" -type f > "$stage/files"
: > "$stage/code"
while IFS= read -r file; do
    case "$file" in
        *.xex|*.pak|*.iso|*.ptx|*.sav|*.dat|*.log) echo "Refusing to package $file" >&2; exit 1 ;;
    esac
    if file -b "$file" | grep -q '^Mach-O'; then printf '%s\n' "$file" >> "$stage/code"; fi
done < "$stage/files"

newest=0
while IFS= read -r file; do
    # Some prebuilt libraries hold both architectures. Ship the one that is used.
    archs=$(lipo -archs "$file")
    case " $archs " in
        " $machine ") ;;
        *" $machine "*) lipo "$file" -thin "$machine" -output "$file.thin"; mv "$file.thin" "$file" ;;
        *) echo "$file holds $archs, not $machine" >&2; exit 1 ;;
    esac
    # The first path of a library is its own name.
    if otool -L "$file" | tail -n +2 | grep -vF "/$(basename "$file") " | grep -E '/opt/homebrew|/usr/local|/Users/'; then
        echo "$file needs a library that exists only on this Mac" >&2; exit 1
    fi
    chmod u+w "$file"
    strip -S -x "$file"
    minimum=$(vtool -show-build "$file" | awk '$1 == "minos" || $1 == "version" { print $2; exit }')
    newest=$(printf '%s\n%s\n' "$newest" "$minimum" | sort -t. -k1,1n -k2,2n | tail -1)
done < "$stage/code"
plutil -replace LSMinimumSystemVersion -string "$newest" "$contents/Info.plist"

# Apple Silicon runs only signed code. An ad-hoc signature is enough for that,
# but Gatekeeper still asks the player to allow an unidentified developer.
while IFS= read -r file; do codesign --force --sign - "$file"; done < "$stage/code"
codesign --force --sign - "$out/$app"
codesign --verify --deep --strict "$out/$app"

sed "s/@MINIMUM@/$newest/" packaging/macos/README-MACOS.md > "$out/README-MACOS.md"
cp recomplauncher.json "$out/"
cp third_party/rexglue-LICENSE.txt "$out/licenses/RexGlue-LICENSE.txt"
cp third_party/SDL3-LICENSE.txt "$out/licenses/SDL3-LICENSE.txt"
cp third_party/Apache-2.0.txt "$out/licenses/MoltenVK-Vulkan-Loader-LICENSE.txt"
cp third_party/recomp-achievements/LICENSE "$out/licenses/RecompAchievements-LICENSE.txt"
for lib in cjson rcheevos; do
    cp "third_party/recomp-achievements/sdk/third_party/$lib/LICENSE" "$out/licenses/$lib-LICENSE.txt"
done

ditto -c -k --norsrc --keepParent "$out" "$archive"

# Check what a player gets, not what was staged.
mkdir "$stage/check"
ditto -x -k "$archive" "$stage/check"
codesign --verify --deep --strict "$stage/check/$name/$app"
test -f "$stage/check/$name/$app/Contents/MacOS/pc_defaults.toml"
cmp recomplauncher.json "$stage/check/$name/recomplauncher.json"
(cd dist && shasum -a 256 "$name.zip" > "$name.zip.sha256")
echo "Packed $archive ($machine, macOS $newest or newer)"
