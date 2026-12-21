"""Verify modal_shortcuts.csv with pvz_input_trace enabled."""
import argparse
from pathlib import Path
import re


def verify(path):
    text = path.read_text(encoding="utf-8", errors="replace")
    if "PvZ replay completed" not in text or re.search(r"Unhandled guest|access violation|\[critical\]|timed out", text, re.I):
        raise SystemExit(f"{path}: replay incomplete or runtime error")
    # F7/F9 during F4 must not enqueue another modal. Next open the port
    # editor twice, first with arrows and Enter, then with the D-pad and A.
    dialogs = re.findall(r"PvZ UI return (F\d) widgets (\d+) -> (\d+) focus (\w+) valid (\w+)", text)
    if [m[0] for m in dialogs] != ["F4", "F9", "F9"] or "PvZ achievement page" in text:
        raise SystemExit(f"{path}: unexpected dialog sequence {dialogs}")
    for name, before, after, focus, valid in dialogs:
        if before != after or valid != "true" or int(focus, 16) == 0:
            raise SystemExit(f"{path}: invalid tree or focus after {name}")
    actions = re.findall(r"PvZ lobby action (\d+) row (\d+)", text)
    if actions != [("0", "0"), ("1", "2"), ("8", "0"), ("8", "1"), ("0", "0"), ("1", "2"), ("8", "1")]:
        raise SystemExit(f"{path}: unexpected lobby selection {actions}")
    if text.count("PvZ lobby rejected field 2") != 1 or text.count("PvZ input screen MainMenu ") != 4:
        raise SystemExit(f"{path}: expected one invalid port and three returns to the main menu")
    print(f"PASS {path}: modal isolation, keyboard and D-pad selection, return to menu")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    for path in parser.parse_args().logs:
        verify(path)
