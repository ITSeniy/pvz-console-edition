"""T28 Xbox audio boundary static analyzer and completeness checker.

Inputs:
  - .cache/pvz-image.bin (frozen Xbox 360 image, base 0x82000000)
  - docs/native-port/data/xbox-function-classes.csv (T11 function regions & classes)
  - docs/native-port/data/audio-seam.csv (checked-in audio seam table)

Outputs:
  - stdout JSON summary (with SHA-256 of all inputs and uncovered edge count)
  - optional --write-json <path> for saving machine-readable audit output

Method:
  Conservatively scans every instruction in every T11 function in `game` and
  `sexy` regions, decodes direct `b`/`bl` and conditional branches (including
  tail calls), and verifies that every direct call into Xbox audio boundaries
  (XDK XAudio2/XMA, XMedia2/WMV, and FMOD Ex middleware) is covered by
  `docs/native-port/data/audio-seam.csv`.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import struct
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x82000000
EXPECTED_IMAGE_SHA256 = "27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea"

# XDK / middleware audio target ranges identified in Xbox image
XAUDIO_XMA_RANGES = (
    (0x82618000, 0x8261D000),  # XAudio2 core + XMA context wrappers
    (0x82634000, 0x82635000),  # XAudio render driver client
    (0x82655D00, 0x82656A00),  # FMOD XMA hardware context wrappers
)
XMEDIA_WMV_TARGETS = frozenset({0x822DAC48, 0x822DAC58, 0x822DAC68, 0x822DB228, 0x822DABE0})
FMOD_RANGE = (0x823B7500, 0x82430000)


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
    if opcode == 18:
        mask, sign, modulus = 0x3FFFFFC, 0x2000000, 0x4000000
    else:
        mask, sign, modulus = 0xFFFC, 0x8000, 0x10000
    disp = word & mask
    if disp & sign:
        disp -= modulus
    return (disp & 0xFFFFFFFF) if (word & 2) else ((pc + disp) & 0xFFFFFFFF)


def is_audio_boundary_target(addr: int) -> str | None:
    if addr in XMEDIA_WMV_TARGETS:
        return "xmedia-wmv"
    for lo, hi in XAUDIO_XMA_RANGES:
        if lo <= addr < hi:
            return "xdk-xaudio-xma"
    if FMOD_RANGE[0] <= addr < FMOD_RANGE[1]:
        return "fmod-ex"
    return None


def load_functions(classes_csv: Path):
    funcs = {}
    with classes_csv.open(encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            addr = int(row["address"], 16)
            funcs[addr] = {
                "address": addr,
                "size": int(row["bytes"]),
                "region": row["region"],
                "class": row["class"],
            }
    return funcs


def scan_direct_audio_edges(img: bytes, funcs: dict[int, dict]):
    edges = []
    for addr, meta in sorted(funcs.items()):
        if meta["region"] not in ("game", "sexy"):
            continue
        size = meta["size"]
        off = addr - BASE
        for i in range(0, size, 4):
            word = struct.unpack_from(">I", img, off + i)[0]
            target = branch_target(addr + i, word)
            if target is None or (addr <= target < addr + size):
                continue
            kind = is_audio_boundary_target(target)
            if kind is not None:
                edges.append({
                    "pc": f"0x{addr + i:08X}",
                    "caller": f"0x{addr:08X}",
                    "caller_region": meta["region"],
                    "caller_class": meta["class"],
                    "target": f"0x{target:08X}",
                    "boundary_kind": kind,
                })
    return edges


def check_seam(image_path: Path, classes_path: Path, seam_path: Path):
    inputs_sha = {
        "pvz_image": sha256_file(image_path),
        "xbox_function_classes": sha256_file(classes_path),
        "audio_seam_csv": sha256_file(seam_path),
    }
    if inputs_sha["pvz_image"] != EXPECTED_IMAGE_SHA256:
        raise ValueError(f"Unexpected image SHA-256: {inputs_sha['pvz_image']}")

    img = image_path.read_bytes()
    funcs = load_functions(classes_path)

    seam_rows = {}
    errors = []
    with seam_path.open(encoding="utf-8", newline="") as f:
        for idx, row in enumerate(csv.DictReader(f), start=2):
            addr_str = row["address"].strip()
            addr = int(addr_str, 16)
            if addr in seam_rows:
                errors.append(f"line {idx}: duplicate address {addr_str}")
            if not row["role"].strip():
                errors.append(f"line {idx}: empty role for {addr_str}")
            if row["confidence"] not in ("verified", "partial-xbox"):
                errors.append(f"line {idx}: invalid confidence {row['confidence']!r} for {addr_str}")
            if row["confidence"] != "verified" and not row["unknown"].strip():
                errors.append(f"line {idx}: partial-xbox row {addr_str} must list unknown")
            if row["image_sha256"].strip() != EXPECTED_IMAGE_SHA256:
                errors.append(f"line {idx}: image_sha256 mismatch for {addr_str}")
            seam_rows[addr] = row

    edges = scan_direct_audio_edges(img, funcs)
    uncovered = []
    by_kind = defaultdict(int)
    for e in edges:
        by_kind[e["boundary_kind"]] += 1
        caller_addr = int(e["caller"], 16)
        target_addr = int(e["target"], 16)
        if caller_addr not in seam_rows and target_addr not in seam_rows:
            uncovered.append(e)

    return {
        "inputs_sha256": inputs_sha,
        "seam_rows": len(seam_rows),
        "direct_edges_from_game_sexy": len(edges),
        "edges_by_kind": dict(sorted(by_kind.items())),
        "uncovered_count": len(uncovered),
        "uncovered": uncovered,
        "csv_errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="T28 Xbox audio seam static analyzer")
    parser.add_argument("--check", action="store_true", help="Verify audio-seam.csv completeness")
    parser.add_argument("--write-json", type=Path, help="Optional path to write JSON report")
    args = parser.parse_args()

    image_path = ROOT / ".cache" / "pvz-image.bin"
    classes_path = ROOT / "docs" / "native-port" / "data" / "xbox-function-classes.csv"
    seam_path = ROOT / "docs" / "native-port" / "data" / "audio-seam.csv"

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
