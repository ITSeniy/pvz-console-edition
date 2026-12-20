"""Verify keyboard_bindings.csv and keyboard_restart.csv on one isolated profile."""
import argparse
from pathlib import Path
import re
import tomllib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("log", type=Path)
parser.add_argument("restart_log", type=Path)
parser.add_argument("config", type=Path)
args = parser.parse_args()
log = args.log.read_text(encoding="utf-8")
restart = args.restart_log.read_text(encoding="utf-8")
config = tomllib.loads(args.config.read_text(encoding="utf-8-sig"))

defaults = {"keybind_start": "Escape", "pvz_key_screenshot": "F12", "pvz_key_shovel": "X"}
defaults.update({f"pvz_key_seed{i}": str(i % 10) for i in range(1, 11)})
changes = [
    ("keybind_start", "Escape"), ("keybind_start", "Return"),
    ("pvz_key_shovel", ""), ("pvz_key_screenshot", "X"),
    ("pvz_key_screenshot", ""), ("pvz_key_shovel", "Z"),
]
changes += [(f"pvz_key_seed{i}", chr(64 + i)) for i in range(1, 11)]
changes += list(defaults.items()) + [("keybind_start", "Return")]
expected = {**defaults, "keybind_start": "Return"}

checks = {
    "native_pages": set(re.findall(r"PvZ keyboard page (\d+)", log)) == set("1234")
                     and "host menu opened: Keyboard" not in log + restart,
    "reserved_F9": log.count("PvZ keyboard rejected reserved key F9") == 1,
    "focus_cancel": "PvZ replay focus_lost" in log and " = Q (saved" not in log,
    "assign_conflict_clear_reset": re.findall(r"PvZ key (\w+) = (\w*) \(saved true\)", log) == changes,
    "capture_consumed": not re.search(r"PvZ replay key_(?:up|down) \d+ action \d+", log),
    "saved": all(config.get(key) == value for key, value in expected.items()),
    "restart_enter_only": re.findall(r"PvZ replay key_down (\d+) action (-?\d+)", restart)
                          == [("13", "0"), ("13", "-1"), ("27", "-1"), ("27", "-1")],
    "completed": all("PvZ replay completed" in text for text in (log, restart))
                 and not re.search(r"\[critical\]|Unhandled guest|timed out|saved false", log + restart),
}
for name, passed in checks.items():
    print(name, "PASS" if passed else "FAIL")
raise SystemExit(0 if all(checks.values()) else 1)
