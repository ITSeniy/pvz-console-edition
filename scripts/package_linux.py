#!/usr/bin/env python3
"""Package a native Linux ZIP or Type 2 AppImage from the same public files."""
import argparse
import datetime
import hashlib
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "out/linux-x86_64"
# The Linux SDK zip ships no licenses folder; the same release's Windows zip does.
SDK = ROOT / "tools/rexglue-sdk/win-amd64"
BINARIES = ["pvz-console-edition", "librexruntime.so", "librexgpu-xenos.so"]
FORBIDDEN = {".xex", ".pak", ".iso", ".sav", ".dat"}
ICON = "io.github.itseniy.pvz-console-edition"


def appimage(staging, archive, runtime, entries):
    # AppImage/type2-runtime release asset 657374641, x86_64.
    stub = runtime.read_bytes()
    if hashlib.sha256(stub).hexdigest() != "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46":
        raise SystemExit("Unexpected AppImage runtime, check the pinned x86_64 asset")
    entries += [(ROOT / "packaging/linux/AppRun", "AppRun", 0o755),
                (ROOT / f"packaging/linux/{ICON}.desktop", ICON + ".desktop", 0o644),
                (ROOT / "third_party/appimage-runtime-LICENSE.txt", "licenses/appimage-runtime.txt", 0o644)]
    lines = ["dir /usr 0755 0 0", "dir /usr/bin 0755 0 0", "dir /licenses 0755 0 0",
             f"slink /.DirIcon 0777 0 0 {ICON}.png"]
    for source, filename, mode in entries:
        if filename == "start.sh":
            continue
        if filename in BINARIES or filename == "pc_defaults.toml":
            filename = "usr/bin/" + filename
        # A description file preserves ELF and AppRun permissions even on NTFS.
        local = f"input-{len(lines)}"
        shutil.copyfile(source, staging / local)
        lines.append(f'file "/{filename}" {mode:04o} 0 0 {local}')
    (staging / "files").write_bytes(("\n".join(lines) + "\n").encode())
    subprocess.run(["gensquashfs", "-q", "-c", "gzip", "-F", "files", "game.sqfs"],
                   cwd=staging, check=True)
    with archive.open("wb") as out, (staging / "game.sqfs").open("rb") as payload:
        out.write(stub)
        shutil.copyfileobj(payload, out)
    archive.chmod(0o755)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--appimage", type=Path, metavar="RUNTIME", help="Type 2 x86_64 runtime")
    args = parser.parse_args()
    version = next(line.split("=", 1)[1] for line in (BUILD / "CMakeCache.txt").read_text().splitlines()
                   if line.startswith("CMAKE_PROJECT_VERSION:STATIC="))
    name = f"pvz-console-edition-{version}-linux-x64-" + datetime.date.today().strftime("%Y%m%d")
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    entries = [(BUILD / "pc_defaults.toml", "pc_defaults.toml", 0o644),
               (ROOT / "recomplauncher.json", "recomplauncher.json", 0o644),
               (ROOT / "packaging/linux/start.sh", "start.sh", 0o755),
               (ROOT / "packaging/linux/README-LINUX.md", "README-LINUX.md", 0o644),
               (ROOT / "metadata/icons/game.png", "io.github.itseniy.pvz-console-edition.png", 0o644),
               (ROOT / "third_party/rexglue-LICENSE.txt", "licenses/RexGlue-LICENSE.txt", 0o644)]
    entries += [(p, "licenses/" + p.relative_to(SDK / "licenses").as_posix(), 0o644)
                for p in sorted((SDK / "licenses").rglob("*")) if p.is_file()]
    ach = ROOT / "third_party/recomp-achievements"
    entries.append((ach / "LICENSE", "licenses/RecompAchievements-LICENSE.txt", 0o644))
    entries += [(ach / "sdk/third_party" / lib / "LICENSE", f"licenses/{lib}-LICENSE.txt", 0o644)
                for lib in ("cjson", "rcheevos")]
    archive = dist / (name + (".AppImage" if args.appimage else ".zip"))
    with tempfile.TemporaryDirectory() as temporary:
        for binary in BINARIES:
            stripped = Path(temporary) / binary
            subprocess.run(["llvm-strip", "--strip-unneeded", "-o", stripped, BUILD / binary], check=True)
            entries.append((stripped, binary, 0o755))
        for _, filename, _ in entries:
            if Path(filename).suffix.lower() in FORBIDDEN:
                raise SystemExit(f"refusing to package {filename}")
        if args.appimage:
            appimage(Path(temporary), archive, args.appimage, entries)
        else:
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as output:
                for source, filename, mode in entries:
                    info = zipfile.ZipInfo.from_file(source, f"{name}/{filename}")
                    info.compress_type = zipfile.ZIP_DEFLATED
                    info.create_system = 3
                    info.external_attr = (0o100000 | mode) << 16
                    output.writestr(info, source.read_bytes())
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (dist / (archive.name + ".sha256")).write_text(f"{digest}  {archive.name}\n")
    print(archive, archive.stat().st_size, digest)


if __name__ == "__main__":
    main()
