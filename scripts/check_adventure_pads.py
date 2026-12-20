"""Verify tests/replays/adventure_two_pads.csv with pvz_input_trace enabled.

Use two diagnostic controllers, a fresh user and the same replay again with
controller and controller2 exchanged. Both orders must yield the same result.
"""
import argparse
import re
from pathlib import Path


def check(path):
    log = path.read_text(encoding="utf-8", errors="replace")
    if "PvZ replay completed" not in log or re.search(
            r"\[critical\]|Unhandled guest|timed out", log, re.I):
        raise ValueError(f"{path}: replay did not finish cleanly")
    starts = list(re.finditer(r"PvZ replay (controller2?) buttons 16 ", log))
    owner = re.search(r"PvZ replay (controller2?) buttons 4096 ", log)
    if (len(starts) != 2 or not owner or starts[0][1] == owner[1]
            or starts[1][1] != owner[1]):
        raise ValueError(f"{path}: expected P2 START followed by P1 START")
    join = log[starts[0].start():starts[1].start()]
    pause = "PvZ input screen NewOptionsDialog"
    if pause in join or "PvZ local board mode 0 scene 3 users 0,1 " not in join:
        raise ValueError(f"{path}: second pad failed to join Adventure")
    if pause not in log[starts[1].start():]:
        raise ValueError(f"{path}: first pad failed to pause")
    print(f"{path}: P2 joined, P1 paused")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    for path in parser.parse_args().logs:
        check(path)
