"""Verify tests/replays/adventure_two_pads_dave.csv (issue #7).

Run it with a fresh user, pvz_input_trace, pvz_replay_controller,
pvz_mouse_cursor, pvz_skip_intro and pvz_test_unlock enabled. The replay keeps
two local players active, enters Adventure 2-1 and lets the pads take turns
pressing A. The dialog must end and the seed chooser must get input afterwards.
"""
import argparse
import re
from pathlib import Path


def check(path):
    log = path.read_text(encoding="utf-8", errors="replace")
    if "PvZ replay completed" not in log or re.search(
            r"\[critical\]|Unhandled guest|timed out", log, re.I):
        raise ValueError(f"{path}: replay did not finish cleanly")
    if "PvZ local players started" not in log:
        raise ValueError(f"{path}: two-player input was not active")
    steps = list(re.finditer(r"PvZ Dave pad user (\d) message (-?\d+) -> (-?\d+)", log))
    moved = [m for m in steps if m[2] != m[3]]
    if not moved or moved[-1][3] != "-1":
        raise ValueError(f"{path}: Dave dialog did not finish")
    if not re.search(r"PvZ native co-op chooser button \d user \d", log[moved[-1].end():]):
        raise ValueError(f"{path}: seed chooser received no input after the dialog")
    users = sorted({m[1] for m in moved})
    print(f"{path}: {len(moved)} messages advanced by users {','.join(users)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    for path in parser.parse_args().logs:
        check(path)
