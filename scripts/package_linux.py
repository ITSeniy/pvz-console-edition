#!/usr/bin/env python3
"""Zip the cross-built Linux program from an explicit list; no game data."""
import datetime
import hashlib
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


def main():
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
    archive = dist / (name + ".zip")
    with tempfile.TemporaryDirectory() as temporary, zipfile.ZipFile(
            archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as output:
        for binary in BINARIES:
            stripped = Path(temporary) / binary
            subprocess.run(["llvm-strip", "--strip-unneeded", "-o", stripped, BUILD / binary], check=True)
            entries.append((stripped, binary, 0o755))
        for source, filename, mode in entries:
            if Path(filename).suffix.lower() in FORBIDDEN:
                raise SystemExit(f"refusing to package {filename}")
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
