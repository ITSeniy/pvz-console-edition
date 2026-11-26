"""T36 Xbox network / Live boundary (NetDll / XNet / XamUser / XamSession / XamVoice) static analyzer.

Inputs:
  - .cache/pvz-image.bin (frozen Xbox 360 image, base 0x82000000)
  - docs/native-port/data/xbox-function-classes.csv (T11 function regions & classes)
  - docs/native-port/data/network-seam.csv (checked-in network/Live seam table)

Outputs:
  - stdout JSON summary (with SHA-256 of all inputs, edges by subsystem, and uncovered count)
  - optional --write-json <path> for saving machine-readable audit output

Method:
  Decodes all 32-bit PowerPC direct branch instructions (opcodes 16 and 18) across
  the entire `.cache/pvz-image.bin` to build the static call graph, identifies all
  48 Xbox network/Live/User/Session/Voice imports (`__imp__NetDll_*`, `__imp__XNet*`,
  `__imp__XamUser*`, `__imp__XamSession*`, `__imp__XamVoice*`) and every non-(game/sexy)
  wrapper/middleware function that can reach them, and verifies with `--check` that:
    1. Every `game`/`sexy` caller with a direct edge to any network/Live target is
       covered in `docs/native-port/data/network-seam.csv` (`uncovered_count == 0`).
    2. Every one of the 48 imports is documented in `network-seam.csv` with its
       verified subsystem role (`fmod-debug`, `leaderboards`, `profile`, `xonline-init`,
       `fmod-audio`, `xdk-crt-only`).
    3. All CSV metadata and image SHA-256 hashes are valid (`csv_errors == []`).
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

NET_IMPORTS: dict[int, str] = {
    0x82759B4C: "__imp__XamUserGetSigninState",
    0x82759B5C: "__imp__XamUserAreUsersFriends",
    0x82759B6C: "__imp__XamUserCheckPrivilege",
    0x82759B8C: "__imp__XamUserCreateStatsEnumerator",
    0x82759BAC: "__imp__XamUserGetXUID",
    0x8275A4BC: "__imp__XNetLogonGetTitleID",
    0x8275A4CC: "__imp__NetDll_WSAStartup",
    0x8275A4DC: "__imp__NetDll_WSACleanup",
    0x8275A4EC: "__imp__NetDll_socket",
    0x8275A4FC: "__imp__NetDll_closesocket",
    0x8275A50C: "__imp__NetDll_ioctlsocket",
    0x8275A51C: "__imp__NetDll_setsockopt",
    0x8275A52C: "__imp__NetDll_bind",
    0x8275A53C: "__imp__NetDll_listen",
    0x8275A54C: "__imp__NetDll_accept",
    0x8275A55C: "__imp__NetDll_select",
    0x8275A56C: "__imp__NetDll_WSAGetOverlappedResult",
    0x8275A57C: "__imp__NetDll_recv",
    0x8275A58C: "__imp__NetDll_recvfrom",
    0x8275A59C: "__imp__NetDll_WSARecvFrom",
    0x8275A5AC: "__imp__NetDll_send",
    0x8275A5BC: "__imp__NetDll_WSASendTo",
    0x8275A5CC: "__imp__NetDll_WSAGetLastError",
    0x8275A5DC: "__imp__XamUserGetDeviceContext",
    0x8275A60C: "__imp__XamUserGetSigninInfo",
    0x8275A76C: "__imp__NetDll_XNetStartup",
    0x8275A77C: "__imp__NetDll_XNetCleanup",
    0x8275A78C: "__imp__NetDll_XNetRandom",
    0x8275A79C: "__imp__NetDll_XNetRegisterKey",
    0x8275A7AC: "__imp__NetDll_XNetXnAddrToInAddr",
    0x8275A7BC: "__imp__NetDll_XNetInAddrToXnAddr",
    0x8275A7CC: "__imp__NetDll_XNetUnregisterInAddr",
    0x8275A7DC: "__imp__NetDll_XNetConnect",
    0x8275A7EC: "__imp__NetDll_XNetGetConnectStatus",
    0x8275A7FC: "__imp__NetDll_XNetQosListen",
    0x8275A80C: "__imp__NetDll_XNetQosLookup",
    0x8275A81C: "__imp__NetDll_XNetQosRelease",
    0x8275A82C: "__imp__NetDll_XNetGetTitleXnAddr",
    0x8275A83C: "__imp__NetDll_XNetGetOpt",
    0x8275A84C: "__imp__XamSessionRefObjByHandle",
    0x8275A85C: "__imp__XamSessionCreateHandle",
    0x8275A86C: "__imp__XamUserReadProfileSettings",
    0x8275A87C: "__imp__XamUserWriteProfileSettings",
    0x8275A93C: "__imp__XamVoiceHeadsetPresent",
    0x8275A94C: "__imp__XamVoiceClose",
    0x8275A95C: "__imp__XamVoiceSubmitPacket",
    0x8275A96C: "__imp__XamVoiceCreate",
    0x8275A97C: "__imp__NetDll_XNetReplaceKey",
}

VALID_SUBSYSTEMS = {
    "fmod-debug",
    "fmod-audio",
    "leaderboards",
    "profile",
    "xonline-init",
    "xdk-crt-only",
}

REQUIRED_COLUMNS = [
    "address",
    "role",
    "subsystem",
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


def scan_network_edges(
    img: bytes, funcs: dict[int, tuple[int, int, str, str]]
) -> tuple[list[dict], dict[int, set[int]], set[int]]:
    callees_of: dict[int, set[int]] = defaultdict(set)
    for start, (_, end, _, _) in funcs.items():
        for pc in range(start, end, 4):
            off = pc - BASE
            if 0 <= off <= len(img) - 4:
                word = struct.unpack_from(">I", img, off)[0]
                tgt = branch_target(pc, word)
                if tgt is not None:
                    callees_of[start].add(tgt)

    can_reach_net: set[int] = set(NET_IMPORTS.keys())
    changed = True
    while changed:
        changed = False
        for f, (_, _, reg, _) in funcs.items():
            if f in can_reach_net or reg in ("game", "sexy"):
                continue
            if any(c in can_reach_net for c in callees_of[f]):
                can_reach_net.add(f)
                changed = True

    edges: list[dict] = []
    targets_by_caller: dict[int, set[int]] = defaultdict(set)
    for start, (_, end, region, cls) in sorted(funcs.items()):
        if region not in ("game", "sexy"):
            continue
        for pc in range(start, end, 4):
            off = pc - BASE
            if 0 <= off <= len(img) - 4:
                word = struct.unpack_from(">I", img, off)[0]
                tgt = branch_target(pc, word)
                if tgt in can_reach_net:
                    tname = NET_IMPORTS.get(tgt, f"sub_{tgt:08X}")
                    edges.append(
                        {
                            "pc": f"0x{pc:08X}",
                            "caller": f"0x{start:08X}",
                            "region": region,
                            "class": cls,
                            "target": f"0x{tgt:08X}",
                            "target_name": tname,
                        }
                    )
                    targets_by_caller[start].add(tgt)
    return edges, targets_by_caller, can_reach_net


def check_seam(image_path: Path, classes_path: Path, seam_path: Path) -> dict:
    inputs_sha = {
        "pvz_image": sha256_file(image_path),
        "xbox_function_classes": sha256_file(classes_path),
        "network_seam_csv": sha256_file(seam_path),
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
                "total_net_imports": len(NET_IMPORTS),
                "direct_edges_from_game_sexy": 0,
                "edges_by_subsystem": {},
                "uncovered_count": 0,
                "uncovered": [],
                "missing_imports": [],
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
            if row["subsystem"] not in VALID_SUBSYSTEMS:
                errors.append(f"line {idx}: invalid subsystem {row['subsystem']!r} for {addr_str}")
            if row["confidence"] not in ("verified", "partial-xbox"):
                errors.append(f"line {idx}: invalid confidence {row['confidence']!r} for {addr_str}")
            if row["confidence"] != "verified" and not row["unknown"].strip():
                errors.append(f"line {idx}: partial-xbox row {addr_str} must list unknown")
            if row["kind"] not in ("xdk", "wrapper", "seam"):
                errors.append(f"line {idx}: invalid kind {row['kind']!r} for {addr_str}")
            if addr not in funcs and addr not in NET_IMPORTS:
                errors.append(f"line {idx}: address {addr_str} not in T11 functions or NET_IMPORTS")
            if row["image_sha256"].strip() != EXPECTED_IMAGE_SHA256:
                errors.append(f"line {idx}: image_sha256 mismatch for {addr_str}")
            seam_rows[addr] = row

    edges, targets_by_caller, _ = scan_network_edges(img, funcs)
    uncovered: list[dict] = []
    by_subsystem: dict[str, int] = defaultdict(int)
    for e in edges:
        caller_addr = int(e["caller"], 16)
        sub = seam_rows[caller_addr]["subsystem"] if caller_addr in seam_rows else "uncovered"
        by_subsystem[sub] += 1

    for caller_addr, tgts in sorted(targets_by_caller.items()):
        if caller_addr not in seam_rows:
            _, _, reg, cls = funcs[caller_addr]
            uncovered.append(
                {
                    "caller": f"0x{caller_addr:08X}",
                    "region": reg,
                    "class": cls,
                    "targets": [f"0x{t:08X}({NET_IMPORTS.get(t, f'sub_{t:08X}')})" for t in sorted(tgts)],
                }
            )

    missing_imports = [
        f"0x{addr:08X}({name})"
        for addr, name in sorted(NET_IMPORTS.items())
        if addr not in seam_rows
    ]
    if missing_imports:
        errors.append(f"Missing {len(missing_imports)} NET_IMPORTS from CSV")

    return {
        "inputs_sha256": inputs_sha,
        "seam_rows": len(seam_rows),
        "total_net_imports": len(NET_IMPORTS),
        "direct_edges_from_game_sexy": len(edges),
        "edges_by_subsystem": dict(sorted(by_subsystem.items())),
        "uncovered_count": len(uncovered),
        "uncovered": uncovered,
        "missing_imports": missing_imports,
        "csv_errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="T36 Xbox network/Live seam static analyzer")
    parser.add_argument("--check", action="store_true", help="Verify network-seam.csv completeness")
    parser.add_argument("--write-json", type=Path, help="Optional path to write JSON report")
    args = parser.parse_args()

    image_path = ROOT / ".cache" / "pvz-image.bin"
    classes_path = ROOT / "docs" / "native-port" / "data" / "xbox-function-classes.csv"
    seam_path = ROOT / "docs" / "native-port" / "data" / "network-seam.csv"

    report = check_seam(image_path, classes_path, seam_path)
    text = json.dumps(report, indent=2)
    print(text)
    if args.write_json:
        args.write_json.parent.mkdir(parents=True, exist_ok=True)
        args.write_json.write_text(text + "\n", encoding="utf-8")

    if args.check:
        if report["csv_errors"] or report["uncovered_count"] != 0 or report["missing_imports"]:
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
