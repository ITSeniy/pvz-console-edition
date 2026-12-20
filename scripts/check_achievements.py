"""Verify achievements.csv on two profiles, achievements_pause.csv and achievement_notifications.csv."""
import argparse
import json
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
names = ("empty", "full", "pause", "notices")
for name in names:
    parser.add_argument(name, type=Path)
parser.add_argument("--audio", type=Path, help="pvz_audio_seam_trace from the notices run")
args = parser.parse_args()
logs = {name: getattr(args, name).read_text(encoding="utf-8") for name in names}


def screens(log):
    return re.findall(r"PvZ input screen (\w+)", log)


def catalog(log, full):
    progress = "true 12/12 200/200G" if full else "false 0/12 0/200G"
    ids = [0, 1, 0, *range(1, 12), 0, 11, 11]
    pages = re.findall(r"PvZ achievement page (.+)", log)
    return (pages == [f"{i+1}/12 id {i} unlocked {progress}" for i in ids]
            and log.count("PvZ achievement dialog closed") == 2
            and screens(log)[-5:] == ["MainMenu", "LawnDialog", "MainMenu", "LawnDialog", "MainMenu"])


pause = logs["pause"]
notices = logs["notices"]
waiting = r"PvZ achievement pending scene 3 tutorial 0 paused false remaining [1-9]\d* queued 0"
segments = notices.split("PvZ achievement notice id ")
checks = {
    "completed": all("PvZ replay completed" in log and "PvZ achievements: 12 entries, 200G" in log
                     and not re.search(r"\[critical\]|Unhandled guest|timed out|host menu opened", log)
                     for log in logs.values()),
    "locked": catalog(logs["empty"], False),
    "earned": catalog(logs["full"], True),
    "pause_return": screens(pause)[-5:] == [
        "Board", "NewOptionsDialog", "LawnDialog", "NewOptionsDialog", "Board"]
        and re.findall(r"PvZ achievement page (\d+)/12", pause) == ["1", "2"],
    "preview_only": "PvZ achievement preview: ID 0, 25G, unlocked=false" in notices
                    and "Achievement unlocked:" not in notices,
    "ordered": len(segments) == 3 and all(
        re.match(fr"{i} time 0 type 9 ticks 500 chime \d+\b", segments[i+1]) and
        re.search(waiting, segments[i]) for i in range(2)),
}
if args.audio:
    chime = None
    sounds = {}
    plays = []
    with args.audio.open(encoding="utf-8") as trace:
        for line in trace:
            event = json.loads(line)
            cmd = event["cmd"]
            if cmd == "LoadSound" and event["file"] == "sounds/chime.xma" and event["ok"]:
                chime = event["sound_id"]
            elif cmd == "CreateSoundInstance":
                sounds[event["inst_id"]] = event["sound_id"]
            elif cmd == "InstancePlay" and chime is not None and sounds.get(event["inst_id"]) == chime:
                plays.append(event["looping"])
    checks["chime"] = plays == [False, False] and notices.count(f"ticks 500 chime {chime}") == 2

for name, passed in checks.items():
    print(name, "PASS" if passed else "FAIL")
raise SystemExit(0 if all(checks.values()) else 1)
