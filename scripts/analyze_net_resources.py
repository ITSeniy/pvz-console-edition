"""Compare like-for-like Windows process counters from the loopback runner."""
import argparse
import csv
from datetime import datetime, timedelta
import json
from pathlib import Path
import re
from statistics import median

COUNTERS = ("private_bytes", "working_set", "handles", "threads", "gdi", "user", "udp")
MIB = 1024 * 1024


def read_samples(path):
    groups = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for record in csv.DictReader(stream):
            rows = groups.setdefault(record["role"], [])
            row = {key: int(record[key]) for key in (*COUNTERS, "pid")}
            row["time"] = datetime.fromisoformat(record["timestamp"])
            if rows and (rows[-1]["pid"] != row["pid"] or rows[-1]["time"] >= row["time"]):
                raise ValueError(f"{path}: PID changed or samples out of order")
            rows.append(row)
    return groups


def read_log(path):
    """Join a rotated game log, oldest part first (name.2.log, name.1.log, name.log)."""
    rotated = re.compile(re.escape(path.stem) + r"\.(\d+)" + re.escape(path.suffix))
    parts = sorted(((int(match[1]), part) for part in path.parent.iterdir()
                    if (match := rotated.fullmatch(part.name))), reverse=True)
    return "".join(part.read_text(encoding="utf-8", errors="replace")
                   for part in [part for _, part in parts] + [path])


def markers(log, pattern):
    return [datetime.fromisoformat(match[1]) for match in
            re.finditer(r"^\[([0-9:. -]+)\].*?PvZ " + pattern, log, re.M)]


def session_windows(rows, log, count):
    """Match the post-disconnect idle interval to each completed F9 session."""
    starts = markers(log, "net lockstep active:")
    ends = markers(log, "net summary:")
    opened = markers(log, "lobby visible true")
    if len(starts) != count or len(ends) != count:
        raise ValueError(f"expected {count} complete sessions")
    idle = []
    for index, (start, end) in enumerate(zip(starts, ends), 1):
        next_dialog = next((t for t in opened if t > end), datetime.max)
        # Exclude samples racing with shutdown and the next lobby.
        if not any(start < r["time"] < end and r["udp"] == 1 for r in rows):
            raise ValueError(f"session {index}: no connected UDP sample")
        window = [r for r in rows if end + timedelta(milliseconds=400) < r["time"] < next_dialog]
        if not window:
            raise ValueError(f"session {index}: no idle samples")
        if not any(r["udp"] == 0 for r in window):
            raise ValueError(f"session {index}: UDP endpoint still bound")
        idle.append({key: median(r[key] for r in window) for key in COUNTERS})
    return idle


def steady_window(rows, log):
    # The long replay starts continuous input at step 4600, after side selection.
    start = markers(log, r"frame replay delivered row \d+ step 4600\b")
    stop = markers(log, "frame replay completed")
    if not start or not stop:
        raise ValueError("missing gameplay markers")
    window = [r for r in rows if start[0] < r["time"] < stop[-1]]
    if len(window) < 3 or not any(r["udp"] == 1 for r in window):
        raise ValueError("insufficient gameplay samples")
    return window


def summarize(rows, window):
    # Medians of disjoint windows avoid mistaking a single allocation for a trend.
    width = max(1, min(30, len(window) // 4))
    report = {"pid": rows[0]["pid"], "samples": len(rows),
              "seconds": round((rows[-1]["time"] - rows[0]["time"]).total_seconds(), 2),
              "points": len(window), "median_window": width, "counters": {}}
    for key in COUNTERS:
        values = [r[key] for r in window]
        start, end = median(values[:width]), median(values[-width:])
        scale = MIB if key in ("private_bytes", "working_set") else 1
        name = {"private_bytes": "private_mib", "working_set": "working_set_mib"}.get(key, key)
        report["counters"][name] = {
            label: round(v / scale, 3) for label, v in
            (("start", start), ("end", end), ("delta", end - start),
             ("min", min(values)), ("max", max(values)), ("peak_process", max(r[key] for r in rows)))
        }
    return report


def analyze(directory, cycles):
    groups = read_samples(directory / "resources.csv")
    if set(groups) != {"host", "client"} or groups["host"][0]["pid"] == groups["client"][0]["pid"]:
        raise ValueError("expected separate host and client processes")
    report = {}
    for role, rows in groups.items():
        path = (directory / ("join" if role == "client" else role) / "play.log"
                if cycles else directory / f"{role}.log")
        log = read_log(path)
        window = session_windows(rows, log, cycles) if cycles else steady_window(rows, log)
        report[role] = summarize(rows, window)
        if cycles:
            report[role]["idle_per_session"] = window
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--cycles", type=int, default=0, help="F9 sessions, or zero for a long match")
    args = parser.parse_args()
    result = analyze(args.directory, args.cycles)
    output = args.directory / "resources.json"
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Resource report: {output}")
    for role, profile in result.items():
        print(role, "median deltas:", {k: v["delta"] for k, v in profile["counters"].items()})
