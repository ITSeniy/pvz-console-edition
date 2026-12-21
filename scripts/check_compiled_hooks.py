"""Audit strong hook definitions in the Ninja link inputs of a built Windows game."""
import argparse
from collections import Counter, defaultdict
import csv
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--ninja", default="ninja")
    parser.add_argument("--nm", default="llvm-nm")
    parser.add_argument("--output", type=Path, help="optional CSV of symbols and owning source files")
    args = parser.parse_args()
    # Ignore stale .obj files from removed sources and independent test targets.
    query = subprocess.check_output([args.ninja, "-t", "query", "pvz-console-edition.exe"],
                                    cwd=args.build, text=True)
    prefix = "CMakeFiles/pvz.dir/"
    objects = [line.strip().replace("\\", "/") for line in query.splitlines()]
    objects = [obj for obj in objects if obj.startswith(prefix + "src/") and obj.endswith(".obj")]
    if not objects:
        parser.error("no game objects in link inputs")
    with (ROOT / "docs/native-port/data/native-replacements.csv").open(encoding="utf-8-sig") as file:
        catalog = {"sub_" + row["address"][2:].upper(): row for row in csv.DictReader(file)}

    owners = defaultdict(list)
    for obj in objects:
        symbols = subprocess.check_output([args.nm, "-g", "--defined-only", obj], cwd=args.build,
                                          text=True, errors="replace")
        for name in re.findall(r"^[0-9a-fA-F]+ T (sub_[0-9A-F]{8}|__imp__\w+)$", symbols, re.M):
            owners[name].append(obj.removeprefix(prefix).removesuffix(".obj"))
    errors = [f"{name}: {paths}" for name, paths in owners.items() if len(paths) != 1]
    errors += [f"{name}: missing" for name in sorted(catalog.keys() - owners.keys())]

    # Repartitioning generated PPC bodies can move an audio hook's original
    # out of the translation unit to which CMake applies its private name.
    audio = (ROOT / "src/audio/audio_seam.cpp").read_text(encoding="utf-8")
    expected = Counter(re.findall(r"REX_EXTERN\(pvz_orig_([0-9A-F]{8})\)", audio))
    aliases = Counter()
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    for path, defs in re.findall(r'set_source_files_properties\((generated/default/pvz_recomp\.\d+\.cpp)'
                                 r'\s+PROPERTIES COMPILE_DEFINITIONS\s+"([^"]+)"', cmake):
        source = (ROOT / path).read_text(encoding="utf-8")
        for name, suffix in re.findall(r"(sub_[0-9A-F]{8})=pvz_orig_([0-9A-F]{8})", defs):
            aliases[suffix] += 1
            if (name != "sub_" + suffix or name not in owners or
                    f"DEFINE_REX_FUNC({name})" not in source):
                errors.append(f"{path}: check {name}=pvz_orig_{suffix}")
    if not expected or aliases != expected:
        errors.append(f"audio aliases: missing {expected - aliases}, extra {aliases - expected}")
    if args.output:
        with args.output.open("w", newline="", encoding="utf-8") as file:
            writer = csv.writer(file)
            writer.writerow(["symbol", "source", "batch", "status", "mode"])
            for name, paths in sorted(owners.items()):
                row = catalog.get(name, {})
                writer.writerow([name, "|".join(paths), *(row.get(k, "") for k in ("batch", "status", "mode"))])
    print(f"{len(objects)} objects, {len(owners)} symbols, {len(catalog)} registered, {len(aliases)} audio aliases")
    print(Counter("guest" if name.startswith("sub_") else "import" for name in owners))
    print(Counter(catalog.get(name, {}).get("status", "other") for name in owners))
    if errors:
        raise SystemExit("\n".join(errors))


if __name__ == "__main__":
    main()
