"""Verify three I, Zombie bursts and measure real-time simulation speed."""
import argparse
from datetime import datetime
import json
from pathlib import Path
import re
from statistics import median


def check(log_path, dump_path, limit):
    log = log_path.read_text(encoding="utf-8", errors="replace")
    if "PvZ replay completed" not in log or re.search(
            r"timed out|Unhandled guest|\[critical\]|access violation", log, re.I):
        raise ValueError(f"{log_path}: incomplete replay")
    if log.count("replay batch published 20 events") != 3 or any(
            log.count(f"mouse used packet {i}") != 5 for i in range(3)):
        raise ValueError(f"{log_path}: expected five uses of each zombie card")

    # Verify actual purchases independently of the mouse trace. The fixture
    # starts with 5000 sun and no zombies. Each transaction costs 50/125/175.
    expected = [(5000, 0)]
    for cost in (50, 125, 175):
        for _ in range(5):
            expected.append((expected[-1][0] - cost, len(expected)))
    changes = []
    active_after_bursts = 0
    with dump_path.open(encoding="utf-8") as dump:
        for line in dump:
            row = json.loads(line)
            if not (row.get("board") and row["mode"] == 53 and row["scene"] == 3 and not row["paused"]):
                if changes:
                    raise ValueError("Left active I, Zombie gameplay")
                continue
            if changes == expected:
                # The last burst is two seconds before the timing window.
                # Zombies can die naturally while the clock is measured.
                active_after_bursts += 1
                continue
            state = row["sun"], row["zombies"]["count"]
            if not changes and state != expected[0]:
                continue
            if not changes or state != changes[-1]:
                changes.append(state)
    if changes != expected:
        raise ValueError(f"{dump_path}: unexpected sun and zombie counts {changes}")
    if active_after_bursts < 1180:
        raise ValueError("Not enough active board updates for the timing window")

    # The last two pointer moves bracket ten real seconds on the active board.
    marks = re.findall(r"^\[([^\]]+)\].*PvZ replay recorded row \d+ step (\d+)", log, re.M)
    (start, first), (end, last) = marks[-2:]
    elapsed = (datetime.fromisoformat(end) - datetime.fromisoformat(start)).total_seconds()
    ticks = int(last) - int(first)
    if not 9.9 <= elapsed <= 10.1 or abs(ticks / elapsed - 100) > 1:
        raise ValueError(f"Unexpected simulation rate {ticks} steps in {elapsed:.3f}s")
    samples = re.findall(r"PvZ frame pacing: .*? = ([\d.]+) FPS", log)
    if len(samples) < 3:
        raise ValueError("Missing presentation measurements")
    fps = median(map(float, samples[-3:]))
    wave = ""
    if limit in ("vsync", "vsync60"):
        rates = re.findall(r"PvZ frame pacing: (\d+) Hz display, a frame every (\d+) refresh", log)
        if "display synchronization: true" not in log or not rates:
            raise ValueError("VSync did not use the display clock")
        if len(set(rates)) != 1:
            raise ValueError(f"Display changed during timing check: {rates}")
        hz, refreshes = map(int, rates[0])
        if hz <= 1 or refreshes != (hz + 99) // 100:
            raise ValueError(f"Unexpected display cadence: {hz} Hz / {refreshes}")
        # Above 65 Hz the optional cap uses the timer with Present(1).
        target = 60 if limit == "vsync60" and hz > 65 else hz / refreshes
        if abs(fps - target) > target * .05:
            raise ValueError(f"Did not sustain {target:.2f} FPS with VSync at {hz} Hz: {samples}")
        # A fast frame clock can hide repeated frames. Also check full DXGI
        # samples inside the ten seconds of play, excluding menu and teardown.
        trace = re.findall(r"^\[([^\]]+)\].*PvZ present trace: ([\d.]+)s, .*? (\d+) new frames;", log, re.M)
        if "PvZ DXGI Present policy:" in log:
            if not trace or "PvZ DXGI Present policy: new frame interval 1" not in log:
                raise ValueError("Missing synchronized DXGI measurements")
        if trace:
            fresh = median(int(count) / float(seconds) for _, seconds, count in trace[-5:])
            if abs(fresh - target) > target * .05:
                raise ValueError(f"Expected {target:.2f} new frames/s, got {fresh:.2f}")
            active = []
            for timestamp, seconds, count in trace:
                offset = (datetime.fromisoformat(timestamp) - datetime.fromisoformat(start)).total_seconds()
                if float(seconds) <= offset <= elapsed:
                    active.append((float(seconds), int(count)))
            duration = sum(seconds for seconds, _ in active)
            if duration < 6:
                raise ValueError("Insufficient DXGI coverage during active play")
            rate = sum(count for _, count in active) / duration
            if abs(rate - target) > target * .05:
                raise ValueError(f"Active play at {rate:.2f} new frames/s, expected {target:.2f}")
            wave = f", {rate:.2f} new frames/s during active play"
    elif "display synchronization: false" not in log or abs(fps - int(limit)) > int(limit) * .05:
        raise ValueError(f"Did not sustain {limit} FPS without VSync: {samples}")
    print(f"PASS {limit} ({fps:.2f} FPS): 15 zombies, 3250 sun, {ticks} steps in {elapsed:.3f}s "
          f"({ticks / elapsed:.2f} Hz){wave}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("dump", type=Path)
    parser.add_argument("limit", choices=("60", "100", "vsync", "vsync60"))
    args = parser.parse_args()
    check(args.log, args.dump, args.limit)
