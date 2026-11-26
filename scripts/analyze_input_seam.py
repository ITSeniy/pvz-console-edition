"""T34 Xbox input boundary (XInput / XAM / keyboard UI) static analyzer.

Inputs:
  - .cache/pvz-image.bin (frozen Xbox 360 image, base 0x82000000)
  - docs/native-port/data/xbox-function-classes.csv (T11 function regions & classes)
  - docs/native-port/data/input-seam.csv (checked-in input seam table)

Outputs:
  - stdout JSON summary (with SHA-256 of all inputs and uncovered edge count)
  - optional --write-json <path> for saving machine-readable audit output

Method:
  Decodes all 32-bit PowerPC direct branch instructions (opcodes 16 and 18) across
  every T11 function in regions `game` and `sexy`, collects edges targeting Xbox
  input/XAM functions (`XInputGetState`, `XInputSetState`, `XShowKeyboardUI`, and
  raw `__imp__XamInput*` / `__imp__XamShowKeyboardUI` thunks), and verifies with
  `--check` that every edge is covered in `docs/native-port/data/input-seam.csv`
  (`uncovered_count == 0`) and that CSV metadata/hashes are valid.
"""
from __future__ import annotations

import argparse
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

XDK_INPUT_TARGETS: dict[int, str] = {
    0x822CA118: "XShowKeyboardUI",
    0x822CB588: "XInputGetState",
    0x822CB598: "XInputSetState",
    0x82759BCC: "__imp__XamShowKeyboardUI",
    0x82759CAC: "__imp__XamInputGetCapabilities",
    0x82759CBC: "__imp__XamInputGetState",
    0x82759CCC: "__imp__XamInputSetState",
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


def load_functions(csv_path: Path) -> dict[int, tuple[int, int, str, str]]:
    funcs: dict[int, tuple[int, int, str, str]] = {}
    with csv_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            addr = int(row["address"], 16)
            size = int(row["bytes"])
            funcs[addr] = (addr, addr + size, row["region"], row["class"])
    return funcs


def scan_input_edges(
    img: bytes, funcs: dict[int, tuple[int, int, str, str]]
) -> tuple[list[dict], dict[int, set[int]]]:
    edges: list[dict] = []
    targets_by_caller: dict[int, set[int]] = defaultdict(set)
    for start, ( _, end, region, cls) in sorted(funcs.items()):
        if region not in ("game", "sexy"):
            continue
        for pc in range(start, end, 4):
            off = pc - BASE
            if 0 <= off <= len(img) - 4:
                word = struct.unpack_from(">I", img, off)[0]
                tgt = branch_target(pc, word)
                if tgt in XDK_INPUT_TARGETS:
                    edges.append(
                        {
                            "pc": f"0x{pc:08X}",
                            "caller": f"0x{start:08X}",
                            "region": region,
                            "class": cls,
                            "target": f"0x{tgt:08X}",
                            "target_name": XDK_INPUT_TARGETS[tgt],
                        }
                    )
                    targets_by_caller[start].add(tgt)
    return edges, targets_by_caller


def check_seam(image_path: Path, classes_path: Path, seam_path: Path) -> dict:
    inputs_sha = {
        "pvz_image": sha256_file(image_path),
        "xbox_function_classes": sha256_file(classes_path),
        "input_seam_csv": sha256_file(seam_path),
    }
    if inputs_sha["pvz_image"] != EXPECTED_IMAGE_SHA256:
        raise ValueError(f"Unexpected image SHA-256: {inputs_sha['pvz_image']}")

    img = image_path.read_bytes()
    funcs = load_functions(classes_path)

    seam_rows: dict[int, dict] = {}
    errors: list[str] = []
    with seam_path.open(newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames != REQUIRED_COLUMNS:
            errors.append(f"Unexpected CSV columns: {reader.fieldnames}")
            return {
                "inputs_sha256": inputs_sha,
                "seam_rows": 0,
                "direct_edges_from_game_sexy": 0,
                "edges_by_target": {},
                "uncovered_count": 0,
                "uncovered": [],
                "csv_errors": errors,
            }
        for idx, row in enumerate(reader, start=2):
            addr_str = row["address"].strip()
            if not re.fullmatch(r"0x[0-9A-Fa-f]{8}", addr_str):
                errors.append(f"line {idx}: invalid address {addr_str!r}")
                continue
            addr = int(addr_str, 16)
            if addr in seam_rows:
                errors.append(f"line {idx}: duplicate address {addr_str}")
            if not row["role"].strip():
                errors.append(f"line {idx}: empty role for {addr_str}")
            if row["confidence"] not in ("verified", "partial-xbox"):
                errors.append(f"line {idx}: invalid confidence {row['confidence']!r} for {addr_str}")
            if row["confidence"] != "verified" and not row["unknown"].strip():
                errors.append(f"line {idx}: partial-xbox row {addr_str} must list unknown")
            if row["kind"] not in ("xdk", "seam"):
                errors.append(f"line {idx}: invalid kind {row['kind']!r} for {addr_str}")
            if addr not in funcs and addr not in XDK_INPUT_TARGETS:
                errors.append(f"line {idx}: address {addr_str} not in T11 functions or XDK targets")
            if row["image_sha256"].strip() != EXPECTED_IMAGE_SHA256:
                errors.append(f"line {idx}: image_sha256 mismatch for {addr_str}")
            seam_rows[addr] = row

    edges, targets_by_caller = scan_input_edges(img, funcs)
    uncovered: list[dict] = []
    by_target: dict[str, int] = defaultdict(int)
    for e in edges:
        by_target[e["target_name"]] += 1
    for caller_addr, tgts in sorted(targets_by_caller.items()):
        if caller_addr not in seam_rows:
            _, _, reg, cls = funcs[caller_addr]
            uncovered.append(
                {
                    "caller": f"0x{caller_addr:08X}",
                    "region": reg,
                    "class": cls,
                    "targets": [f"0x{t:08X}({XDK_INPUT_TARGETS[t]})" for t in sorted(tgts)],
                }
            )

    return {
        "inputs_sha256": inputs_sha,
        "seam_rows": len(seam_rows),
        "direct_edges_from_game_sexy": len(edges),
        "edges_by_target": dict(sorted(by_target.items())),
        "uncovered_count": len(uncovered),
        "uncovered": uncovered,
        "csv_errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="T34 Xbox input seam static analyzer")
    parser.add_argument("--check", action="store_true", help="Verify input-seam.csv completeness")
    parser.add_argument("--write-json", type=Path, help="Optional path to write JSON report")
    args = parser.parse_args()

    image_path = ROOT / ".cache" / "pvz-image.bin"
    classes_path = ROOT / "docs" / "native-port" / "data" / "xbox-function-classes.csv"
    seam_path = ROOT / "docs" / "native-port" / "data" / "input-seam.csv"

    report = check_seam(image_path, classes_path, seam_path)
    text = json.dumps(report, indent=2)
    print(text)
    if args.write_json:
        args.write_json.parent.mkdir(parents=True, exist_ok=True)
        args.write_json.write_text(text + "\n", encoding="utf-8")

    if args.check:
        if report["csv_errors"] or report["uncovered_count"] != 0:
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
