"""Check the release profile and exercise Easy Setup in a disposable install."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
PROFILE = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


def check_profile():
    defaults = dict(line.split(" = ", 1) for line in
                    (ROOT / "config/pc_defaults.toml").read_text().splitlines() if " = " in line)
    assert PROFILE["config"][0]["new"] == defaults
    for setting in PROFILE["settings"]:
        for key, value in setting["defaults"].items():
            assert value == defaults[key]
    lock = json.loads((ROOT / "config/game.lock.json").read_text())
    assert lock["title_id"] in PROFILE["inputs"][0]["check"]["ids"]
    assert PROFILE["start"]["program"] == PROFILE["prepare"]["program"]
    assert PROFILE["prepare"]["options"][0]["default"] is False
    assert PROFILE["saves"] == ["{install}/runtime-data/user"]
    assert PROFILE["start"]["opens"] == "game"
    assert not any("{input:" in arg for arg in PROFILE["start"]["args"])
    args = dict(arg.split("=", 1) for arg in PROFILE["start"]["args"])
    assert args["--game_data_root"] == "assets"
    assert args["--user_data_root"] == "runtime-data/user"
    assert args["--cache_root"] == "recompdata/cache"
    assert args["--pvz_mouse_cursor"] == "true"


def check_play(exe, install, env):
    # Opt-in: needs a display and a working graphics driver. Test both Play
    # and Skip Easy Setup (no arguments), with the program in its own cwd.
    log = install / "recompdata/logs/pvz.log"
    for mode, args in (("desktop", PROFILE["start"]["args"]), ("bigpicture", []), ("desktop", [])):
        log.unlink(missing_ok=True)
        game = subprocess.Popen([exe, *args], cwd=exe.parent, env=dict(env, RECOMPLAUNCHER_MODE=mode))
        display = "borderless" if mode == "bigpicture" else "windowed"
        try:
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline:
                assert game.poll() is None, f"Play exited with {game.returncode}"
                if log.is_file():
                    text = log.read_text(encoding="utf-8", errors="replace")
                    assert "[critical]" not in text and "--game_data_root was not provided" not in text
                    if ("PvZ edition: full" in text and "PvZ achievements: 12 entries" in text and
                            f"PvZ display mode: {display} (desktop mode retained: true)" in text):
                        break
                time.sleep(0.25)
            else:
                raise AssertionError(f"Play did not start with {args}")
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
        assert 'pvz_display_mode = "windowed"' in (install / "runtime-data/user/pvz.toml").read_text()


def check_setup(exe, install):
    data = install / "recompdata"
    scratch = install / ".recomplauncher-tmp"
    data.mkdir()
    scratch.mkdir()
    env = dict(os.environ, RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(data),
               TMP=str(scratch), TEMP=str(scratch), TMPDIR=str(scratch))
    step = PROFILE["prepare"]

    def run(copy=None, full=False, reject=False):
        args = [arg.replace("{input:game}", str(copy)) for arg in step["args"]
                if copy or "{input:game}" not in arg]
        if full:
            args += step["options"][0]["args"]
        result = subprocess.run([exe, *args], env=env, cwd=exe.parent, capture_output=True,
                                encoding="utf-8", timeout=45)
        assert (result.returncode != 0) == reject, result
        assert ("wrong-input game " if reject else "progress 1 ") in result.stdout, result
        return result.stdout

    bad = install / "wrong.iso"
    bad.write_bytes(b"not an Xbox package")
    run(reject=True)
    run(bad, reject=True)
    assert not (install / "assets").exists()
    package = ROOT / ("Plants vs. Zombies (World) (XBLA)/584109FF/000D0000/"
                      "281104A67F7C961E2736A5F6F524D43FC81EB79158")
    if not package.is_file():
        if "--play" in sys.argv:
            raise FileNotFoundError(package)
        return
    run(package)
    for path in step["done"]:
        assert Path(path.replace("{install}", str(install))).is_file(), path
    receipt = install / "assets/.pvz-import.toml"
    assert "owner_confirmed_full_copy = false" in receipt.read_text()
    assert "Already built" in run()
    run(package, full=True)
    original = receipt.read_bytes()
    assert b"owner_confirmed_full_copy = true" in original
    assert "Already built" in run(package)
    run(bad, reject=True)
    assert receipt.read_bytes() == original
    assert not list(install.rglob(".pvz-stage-*"))
    (install / "assets/en.pak").write_bytes(b"interrupted")
    run(reject=True)
    run(package, full=True)
    assert receipt.read_bytes() == original
    if "--play" in sys.argv:
        check_play(exe, install, dict(os.environ, RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(data)))


if __name__ == "__main__":
    check_profile()
    if len(sys.argv) > 1:
        with tempfile.TemporaryDirectory(prefix="PvZ игра ") as directory:
            check_setup(Path(sys.argv[1]).resolve(), Path(directory))
