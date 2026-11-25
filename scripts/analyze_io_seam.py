"""T29 Xbox file, .pak, and save/profile I/O boundary static analyzer.

Inputs:
  - .cache/pvz-image.bin (frozen Xbox 360 image, base 0x82000000)
  - docs/native-port/data/xbox-function-classes.csv (T11 function ranges & regions)
  - docs/native-port/data/io-seam.csv (checked-in I/O seam table)

Outputs:
  - research/cross-platform/io-seam-static.json (with SHA-256 of all inputs,
    all direct b/bl/conditional edges from game/sexy to XDK/CRT IO candidates,
    and uncovered list)

Method:
  Decodes all 32-bit PowerPC direct branch instructions (opcodes 16 and 18) across
  every T11 function in regions `game` and `sexy`, collects edges targeting the
  XDK/Win32/XContent/XUserProfile/XeCryptSha/CRT-stdio I/O candidate set, and
  verifies with `--check` that every edge is covered in `io-seam.csv`
  (`uncovered == 0`) and that CSV metadata/hashes are valid.
"""
from __future__ import annotations

import argparse
import bisect
import csv
import hashlib
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x82000000
EXPECTED_IMAGE_SHA256 = "27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea"

# Complete set of XDK, XAM, Win32-wrapper, XeCryptSha, and CRT stdio/dir
# functions in `xbox-platform` and `crt-xdk` that perform file/storage/profile I/O.
XDK_IO_CANDIDATES: dict[int, str] = {
    0x822CA140: "XShowDeviceSelectorUI",
    0x822CA200: "CreateFileA",
    0x822CA3F8: "GetFileSize",
    0x822CA460: "ReadFile",
    0x822CA5E0: "CloseHandle",
    0x822CA9B8: "XContentCreateEx",
    0x822CAA40: "XContentDelete",
    0x822CAA48: "XContentClose",
    0x822CAA50: "XContentFlush",
    0x822CAA58: "XContentSetThumbnail",
    0x822CAA60: "XContentGetLicenseMask",
    0x822CAAE8: "XContentCreate",
    0x822CAB28: "XeCryptShaInit",
    0x822CAB30: "XeCryptShaUpdate",
    0x822CAB38: "XeCryptShaFinal",
    0x822CAB40: "WriteFile",
    0x822CAD08: "XEnumerate",
    0x822CAD20: "DeleteFileA",
    0x825FA680: "fopen",
    0x825FA740: "fclose",
    0x825FAC18: "fprintf",
    0x825FAEB0: "fwrite",
    0x82607318: "_mkdir",
    0x82607368: "_rmdir",
    0x82616108: "FindNextFileA",
    0x82616160: "FindFirstFileA",
    0x82616480: "CreateDirectoryA",
    0x82657790: "XUserReadProfileSettings",
    0x826577F8: "XUserWriteProfileSettings",
}

REQUIRED_COLUMNS = [
    "address",
    "role",
    "arguments",
    "confidence",
    "evidence",
    "unknown",
    "kind",
    "callers",
    "image_sha256",
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def branch_target(pc: int, word: int) -> int | None:
    opcode = word >> 26
    if opcode not in (16, 18):
        return None
    mask, sign, modulus = (
        (0x3FFFFFC, 0x2000000, 0x4000000) if opcode == 18 else (0xFFFC, 0x8000, 0x10000)
    )
    disp = word & mask
    if disp & sign:
        disp -= modulus
    return (disp & 0xFFFFFFFF) if (word & 2) else ((pc + disp) & 0xFFFFFFFF)


def load_functions(csv_path: Path) -> list[tuple[int, int, str, str]]:
    funcs: list[tuple[int, int, str, str]] = []
    with csv_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            addr = int(row["address"], 16)
            size = int(row["bytes"])
            funcs.append((addr, addr + size, row["region"], row["class"]))
    funcs.sort()
    return funcs


def scan_io_edges(
    img: bytes, funcs: list[tuple[int, int, str, str]]
) -> tuple[list[dict], dict[int, set[int]]]:
    edges: list[dict] = []
    targets_by_caller: dict[int, set[int]] = defaultdict(set)
    for start, end, region, cls in funcs:
        if region not in ("game", "sexy"):
            continue
        for pc in range(start, end, 4):
            off = pc - BASE
            if 0 <= off <= len(img) - 4:
                word = struct.unpack(">I", img[off : off + 4])[0]
                tgt = branch_target(pc, word)
                if tgt in XDK_IO_CANDIDATES:
                    edges.append(
                        {
                            "pc": f"0x{pc:08X}",
                            "caller": f"0x{start:08X}",
                            "region": region,
                            "class": cls,
                            "target": f"0x{tgt:08X}",
                            "target_name": XDK_IO_CANDIDATES[tgt],
                        }
                    )
                    targets_by_caller[start].add(tgt)
    return edges, targets_by_caller


def validate_seam_csv(
    seam_path: Path,
    func_map: dict[int, tuple[int, int, str, str]],
    image_sha: str,
    targets_by_caller: dict[int, set[int]],
) -> tuple[list[dict], list[dict], list[str]]:
    errors: list[str] = []
    rows: list[dict] = []
    seen_addrs: set[int] = set()

    with seam_path.open(newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames != REQUIRED_COLUMNS:
            errors.append(f"Unexpected CSV columns: {reader.fieldnames}")
            return rows, [], errors
        for idx, row in enumerate(reader, start=2):
            rows.append(row)
            if not re.fullmatch(r"0x[0-9A-Fa-f]{8}", row["address"]):
                errors.append(f"Row {idx}: invalid address {row['address']!r}")
                continue
            addr = int(row["address"], 16)
            if addr in seen_addrs:
                errors.append(f"Row {idx}: duplicate address {row['address']}")
            seen_addrs.add(addr)
            if addr not in func_map:
                errors.append(f"Row {idx}: address {row['address']} not in T11 functions")
            if row["confidence"] not in ("verified", "partial-xbox"):
                errors.append(f"Row {idx}: invalid confidence {row['confidence']!r}")
            if row["confidence"] == "partial-xbox" and not row["unknown"].strip():
                errors.append(f"Row {idx}: partial-xbox row {row['address']} has empty unknown")
            if row["image_sha256"] != image_sha:
                errors.append(f"Row {idx}: image_sha256 mismatch")

    uncovered: list[dict] = []
    for caller_addr, tgts in sorted(targets_by_caller.items()):
        if caller_addr not in seen_addrs:
            _, _, reg, cls = func_map[caller_addr]
            uncovered.append(
                {
                    "caller": f"0x{caller_addr:08X}",
                    "region": reg,
                    "class": cls,
                    "targets": [f"0x{t:08X}({XDK_IO_CANDIDATES[t]})" for t in sorted(tgts)],
                }
            )
    return rows, uncovered, errors


def check_case_sensitivity() -> dict:
    """Verify actual disk casing in assets/ and runtime-data/user/."""
    report: dict[str, list[str]] = {"assets_present": [], "assets_missing": [], "user_present": []}
    assets_dir = ROOT / "assets"
    expected_assets = [
        "main.pak",
        "en.pak",
        "de.pak",
        "es.pak",
        "fr.pak",
        "it.pak",
        "jp.pak",
        "na.pak",
        "PopCap_Logo_MedQual_720p.wmv",
        "ArcadeInfo.xml",
    ]
    if assets_dir.is_dir():
        actual = {p.name for p in assets_dir.iterdir()}
        for name in expected_assets:
            if name in actual:
                report["assets_present"].append(name)
            else:
                report["assets_missing"].append(name)
    user_dir = ROOT / "runtime-data" / "user"
    if user_dir.is_dir():
        for rel in [
            "584109FF/profile/User/63E83FFF",
            "584109FF/profile/User/63E83FFE",
            "584109FF/profile/User/63E83FFD",
            "B13EBABEBABEBABE/584109FF/00000001/pvz_savegame.dat/game_0.dat",
        ]:
            if (user_dir / rel).is_file():
                report["user_present"].append(rel)
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze T29 Xbox file/save I/O seam.")
    parser.add_argument("--check", action="store_true", help="Validate io-seam.csv and require uncovered == 0.")
    parser.add_argument(
        "--out",
        type=Path,
        default=ROOT / "research" / "cross-platform" / "io-seam-static.json",
        help="Output JSON report path.",
    )
    args = parser.parse_args()

    image_path = ROOT / ".cache" / "pvz-image.bin"
    t11_path = ROOT / "docs" / "native-port" / "data" / "xbox-function-classes.csv"
    seam_path = ROOT / "docs" / "native-port" / "data" / "io-seam.csv"

    image_sha = sha256_file(image_path)
    if image_sha != EXPECTED_IMAGE_SHA256:
        print(f"ERROR: image sha256 {image_sha} != expected {EXPECTED_IMAGE_SHA256}", file=sys.stderr)
        return 1

    img = image_path.read_bytes()
    funcs = load_functions(t11_path)
    func_map = {s: (s, e, r, c) for s, e, r, c in funcs}
    edges, targets_by_caller = scan_io_edges(img, funcs)
    rows, uncovered, errors = validate_seam_csv(seam_path, func_map, image_sha, targets_by_caller)
    case_report = check_case_sensitivity()

    summary = {
        "inputs": {
            "pvz_image_bin": {"path": str(image_path), "sha256": image_sha},
            "xbox_function_classes_csv": {"path": str(t11_path), "sha256": sha256_file(t11_path)},
            "io_seam_csv": {"path": str(seam_path), "sha256": sha256_file(seam_path)},
        },
        "counts": {
            "xdk_io_candidates": len(XDK_IO_CANDIDATES),
            "seam_csv_rows": len(rows),
            "game_sexy_callers": len(targets_by_caller),
            "direct_io_edges": len(edges),
            "uncovered": len(uncovered),
        },
        "uncovered": uncovered,
        "case_check": case_report,
        "edges": edges,
    }

    if not args.check:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(summary, indent=2), encoding="utf-8")

    print(
        f"io-seam: rows={len(rows)} callers={len(targets_by_caller)} "
        f"edges={len(edges)} uncovered={len(uncovered)} errors={len(errors)}"
    )
    if errors:
        for err in errors:
            print(f"  ERROR: {err}", file=sys.stderr)
        return 1
    if uncovered:
        for u in uncovered:
            print(f"  UNCOVERED: {u['caller']} [{u['region']}:{u['class']}] -> {u['targets']}", file=sys.stderr)
        if args.check:
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
