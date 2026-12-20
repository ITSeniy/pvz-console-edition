"""Generate the F7/F9/F4 stress replay or validate a pvz_input_trace log."""
import argparse
from pathlib import Path
import re


def generate(path, count):
    rows = ["0,400,300,wait_title", "1,400,500,left_down", "1.15,400,500,left_up", "2,400,300,wait_menu"]
    time = 5.0
    for _ in range(count):
        # Page achievements, enter Host, open PC Settings and go back twice.
        for key in (118, 39, 118, 120, 13, 120, 115):
            rows.extend([f"{time:.2f},{key},0,key_down", f"{time + .07:.2f},{key},0,key_up"])
            time += .32
        for _ in range(2):
            rows.extend([f"{time:.2f},8192,0,controller", f"{time + .08:.2f},0,0,controller"])
            time += .35
    rows.append(f"{time + 1:.2f},400,300,move")
    path.write_text("\n".join(rows) + "\n", encoding="ascii")
    print(f"{count} cycles, last event at {time + 1:.2f} seconds after replay start")


def verify(path, count):
    log = path.read_text(encoding="utf-8", errors="replace")
    if re.search(r"Unhandled guest|access violation|\[critical\]|timed out", log, re.I):
        raise SystemExit("Game error or timeout")
    checks = {
        "PvZ replay completed": 1, "PvZ achievement dialog closed": count,
        "PvZ achievement page ": 2 * count, "PvZ lobby buttons released": count,
        "PvZ lobby action 0 row 0": count, "PvZ lobby closed": count,
        "PvZ settings destroyed remaining 0": count, "button 1002 found true": count,
        "PvZ input screen MainMenu ": 3 * count + 1,
    }
    for marker, expected in checks.items():
        actual = log.count(marker)
        if actual != expected:
            raise SystemExit(f"{marker!r} expected {expected}, found {actual}")
    rows = re.findall(r"PvZ UI rows (F\d) count (\d+) unique (\w+)", log)
    expected_rows = [("F7", "2", "true"), ("F9", "6", "true"), ("F4", "13", "true")] * count
    if rows != expected_rows:
        raise SystemExit("Unexpected button count, parent, manager or duplicate row")
    returns = re.findall(r"PvZ UI return (F\d) widgets (\d+) -> (\d+) focus (\w+) valid (\w+)", log)
    if [r[0] for r in returns] != [r[0] for r in expected_rows]:
        raise SystemExit("Missing or out-of-order modal return")
    baseline = returns[0][1]
    for i, (name, before, after, focus, valid) in enumerate(returns):
        if not (0 < int(baseline) < 256 and baseline == before == after and valid == "true"):
            raise SystemExit(f"Unstable widget tree or stale focus on return {i + 1}: {returns[i]}")
        # First F4 switches to gamepad input. Subsequent modals must restore Options.
        if i >= 2 and (int(focus, 16) == 0 or focus != returns[2][3]):
            raise SystemExit(f"Lost controller focus after {name} on return {i + 1}")
    print(f"PASS {count} cycles, {len(returns)} returns, {baseline} widgets, stable focus")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--generate", type=Path, metavar="REPLAY")
    mode.add_argument("--verify", type=Path, metavar="LOG")
    parser.add_argument("--count", type=int, default=30)
    args = parser.parse_args()
    if args.count < 1:
        parser.error("--count must be positive")
    if args.generate:
        generate(args.generate, args.count)
    else:
        verify(args.verify, args.count)
