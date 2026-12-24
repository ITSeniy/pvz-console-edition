"""Exercise the Windows stress-report checks without a game or Windows APIs."""
import csv
from datetime import datetime, timedelta
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from analyze_net_resources import COUNTERS, analyze, read_log, session_windows, steady_window, summarize

BASE = datetime(2026, 1, 1)


def sample(second, udp, private=100):
    return dict.fromkeys(COUNTERS, 10) | {
        "time": BASE + timedelta(seconds=second), "pid": 42, "udp": udp,
        "private_bytes": private * 1048576,
    }


def event(second, text):
    return f"[{BASE + timedelta(seconds=second)}.000] [info] PvZ {text}\n"


class ResourceTests(unittest.TestCase):
    def test_idle_only(self):
        rows, log = [], ""
        for i in range(8):
            second = 10 * i
            log += event(second, "lobby visible true")
            log += event(second + 2, "net lockstep active: role=host")
            log += event(second + 5, "net summary: role=host")
            rows += [sample(second + 1, 2, 500), sample(second + 3, 1, 200),
                     sample(second + 6, 0, 100 + i), sample(second + 7, 0, 100 + i)]
        idle = session_windows(rows, log, 8)
        counters = summarize(rows, idle)["counters"]
        self.assertEqual(counters["private_mib"]["delta"], 6)
        self.assertEqual(counters["private_mib"]["peak_process"], 500)
        self.assertEqual(counters["udp"]["max"], 0)
        with self.assertRaisesRegex(ValueError, "complete sessions"):
            session_windows(rows, log, 9)
        with self.assertRaisesRegex(ValueError, "no idle samples"):
            session_windows(rows[:-2], log, 8)
        rows[-1]["udp"] = rows[-2]["udp"] = 1
        with self.assertRaisesRegex(ValueError, "still bound"):
            session_windows(rows, log, 8)

    def test_ignore_loading_and_shutdown(self):
        rows = [sample(s, 1, 500 if s < 3 or s > 9 else 100) for s in range(12)]
        log = event(2, "frame replay delivered row 23 step 4600") + event(10, "frame replay completed")
        report = summarize(rows, steady_window(rows, log))
        self.assertEqual(report["points"], 7)
        self.assertEqual(report["counters"]["private_mib"]["max"], 100)
        with self.assertRaisesRegex(ValueError, "markers"):
            steady_window(rows, "")

    def test_rotated_log(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            # Numeric order: 10 is older than 2. Other logs must not be mixed in.
            for name, text in (("host.10.log", "a"), ("host.2.log", "b"), ("host.1.log", "c"), ("host.log", "d"),
                               ("client.1.log", "x"), ("host.old.log", "y"), ("myhost.1.log", "z")):
                (root / name).write_text(text, encoding="utf-8")
            self.assertEqual(read_log(root / "host.log"), "abcd")

    def test_continuous_processes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for role in ("host", "client"):
                (root / f"{role}.log").write_text(
                    event(0, "frame replay delivered row 23 step 4600") +
                    event(6, "frame replay completed"), encoding="utf-8")
            path = root / "resources.csv"
            with path.open("w", newline="", encoding="utf-8") as f:
                writer = csv.DictWriter(f, fieldnames=["timestamp", "role", "pid", *COUNTERS])
                writer.writeheader()
                for second in range(1, 6):
                    for role in ("host", "client"):
                        row = sample(second, 1)
                        row["timestamp"] = row.pop("time").isoformat()
                        row["pid"] = 42 if role == "host" else 43
                        row["role"] = role
                        writer.writerow(row)
            self.assertEqual(analyze(root, 0)["client"]["samples"], 5)
            with path.open("a", newline="", encoding="utf-8") as f:
                row.update(pid=44, timestamp=(BASE + timedelta(seconds=6)).isoformat())
                csv.DictWriter(f, fieldnames=writer.fieldnames).writerow(row)
            with self.assertRaisesRegex(ValueError, "PID changed"):
                analyze(root, 0)


if __name__ == "__main__":
    unittest.main()
