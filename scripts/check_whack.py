"""Verify a single hammer strike before any mower fires.

Run tests/replays/whack_{adventure,minigame}.steps.csv with a fresh user for
each PC/Console run, pvz_replay_frame_locked, pvz_test_unlock, pvz_input_trace,
pvz_replay_controller, pvz_mouse_cursor and pvz_skip_intro enabled. Use seed
42 and clock 1792195200. Pass the corresponding log and pvz_state_dump here.
"""
import argparse
import json
from pathlib import Path


def check(log_path, dump_path):
    log = log_path.read_text(encoding="utf-8", errors="replace")
    if "PvZ frame replay completed" not in log or "[critical]" in log:
        raise ValueError("Frame replay did not finish cleanly")
    if "PvZ replay fixture Adventure level 15" in log:
        mode, x, tick, count = 0, 470, 621, 3
    elif "PvZ replay fixture game mode 31" in log:
        mode, x, tick, count = 31, 528, 795, 5
    else:
        raise ValueError("Missing Whack fixture")
    if f"PvZ replay left_down ({x}, 296)" not in log:
        raise ValueError("Missing targeted click")
    # Dump recording can begin at the main menu or on the board. Align on
    # the first playing frame, then check the click and the next cleanup.
    frames = []
    with dump_path.open(encoding="utf-8") as stream:
        for line in stream:
            row = json.loads(line)
            if row.get("scene") == 3 and row.get("mode") == mode and row.get("board"):
                frames.append(row)
            if len(frames) == tick + 2:
                break
    if len(frames) != tick + 2 or frames[-1]["frame"] - frames[0]["frame"] != tick + 1:
        raise ValueError("Incomplete board trace")
    before, hit, after = [row["zombies"] for row in frames[-3:]]
    if not (before["count"] == before["allocated"] == hit["allocated"] == count
            and hit["count"] == after["count"] == after["allocated"] == count - 1
            and before["next_key"] == hit["next_key"] == after["next_key"]
            and before["ids"] != hit["ids"] == after["ids"]):
        raise ValueError(f"No confirmed kill on the target frame in mode {mode}")
    print(f"Whack mode {mode}, board tick {tick}: {count} -> {count - 1}, removal verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("dump", type=Path)
    args = parser.parse_args()
    check(args.log, args.dump)
