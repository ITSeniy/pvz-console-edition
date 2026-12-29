"""Verify the Adventure join and both owners of the Co-op Imitater dialog."""
import argparse
import re
from pathlib import Path


def ordered(log, *markers):
    offset = 0
    for marker in markers:
        index = log.find(marker, offset)
        if index < 0:
            raise ValueError(f"Missing or out of order: {marker}")
        offset = index + len(marker)


def check(name, log):
    if len(re.findall(r"PvZ (?:frame )?replay completed ", log)) != 1:
        raise ValueError("Expected one completed replay per run")
    if re.search(r"timed out|\[critical\]|\[fatal\]|Unhandled guest|access violation", log, re.I):
        raise ValueError("Replay did not finish cleanly")
    if name == "local_player_settings":
        ordered(log, "in-game setting pvz_local_players = mouse_pad1 (saved true)",
                "in-game setting pvz_local_players = pad1_mouse (saved true)", "PvZ replay completed")
        return
    if name == "adventure_pad_mouse":
        ordered(log, "local layout pad1_mouse P1", "local board mode 0 scene 3 users 0,-1",
                "PvZ replay left_down (400, 320)", "local board mode 0 scene 3 users 0,1",
                "PvZ mouse planted seed", "native board pad button 3 routed user 0 scene 3",
                "input screen NewOptionsDialog", "PvZ replay completed")
        return
    if name == "adventure_mouse_pad":
        _, join, pause = log.split("PvZ replay controller buttons 16 ")
        if "input screen NewOptionsDialog" in join:
            raise ValueError("First START paused the board")
        ordered(join, "Adventure mouse P1 joined by pad P2",
                "native board pad button 5 routed user 1 scene 3",
                "local board mode 0 scene 3 users 0,1 resources 50,50",
                "PvZ mouse planted seed", "users 0,1 resources 0,50",
                "native board pad button 3 routed user 1 scene 3")
        ordered(pause, "input screen NewOptionsDialog", "PvZ replay completed")
        return

    empty = "local chooser selected 0 banks 0,0 ready 0"
    if name == "coop_imitater_mouse_pad":
        if "imitater copy seed" in log:
            raise ValueError("Mouse confirmed a pad-owned dialog")
        ordered(log, empty, "imitater pad user 1 button 6 seed 1",
                "chooser Imitater player 1 slot 0 copy 1", empty,
                "imitater pad user 1 button 7", "banks 4,0 ready 0",
                "imitater pad user 1 button 6 seed 1", "banks 4,1 ready 0")
        player, copy, mode = 1, 1, 86
    elif name == "coop_imitater_pad_mouse":
        ordered(log, "local mouse joined player 2", "imitater copy seed 1",
                "chooser Imitater player 1 slot 0 copy 1", empty, "imitater copy seed 2")
        player, copy, mode = 1, 2, 79
    elif name == "coop_imitater_mouse_first":
        ordered(log, "banks 0,4 ready 0", "imitater copy seed 1",
                "chooser Imitater player 0 slot 0 copy 1", "banks 0,4 ready 0",
                "imitater copy seed 2", "banks 1,4 ready 0")
        player, copy, mode = 0, 2, 86
    else:
        raise ValueError(f"Unknown replay: {name}")
    ordered(log, "local chooser selected 8 banks 4,4 ready 1",
            f"chooser Imitater player {player} slot 0 copy {copy}",
            f"local board mode {mode} scene 3 users 0,1 ", "PvZ frame replay completed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name")
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    logs = sorted(args.logs, key=lambda p: p.stat().st_mtime_ns)
    check(args.name, "".join(p.read_text(encoding="utf-8", errors="replace") for p in logs))
    print(f"PASS {args.name} ({logs[-1]})")
