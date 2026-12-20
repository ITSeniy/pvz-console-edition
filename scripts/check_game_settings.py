"""Check the PC settings replay, persistence and unchanged unrelated options."""
import argparse
import json
import re
import tomllib
from datetime import date
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('log', type=Path)
parser.add_argument('profile', type=Path)
parser.add_argument('--output', type=Path, default=Path('runtime-data/game-settings-latest.json'))
args = parser.parse_args()
text = args.log.read_text(encoding='utf-8')
config_text = (args.profile / 'user' / 'pvz.toml').read_text(encoding='utf-8-sig')
config = tomllib.loads(config_text)
defaults = tomllib.loads(Path('config/pc_defaults.toml').read_text(encoding='utf-8-sig'))
expected = {'pvz_cursor_mode':'pc', 'pvz_vsync':False,
            'pvz_pause_on_focus_loss':False, 'pvz_display_mode':'windowed', 'pvz_language':'de',
            'pvz_render_scale':'2', 'pvz_fps_cap_60':True}
transitions = re.findall(r'PvZ in-game setting (\w+) = (\w+) \(saved true\)', text)
checks = {
    'native_full_license':'PvZ native full-game license check: true' in text,
    'english_at_launch':'PvZ language: en (user_language 1)' in text,
    'render_scale_at_launch':'PvZ render scale: auto (' in text,
    'saved_changes_in_order':transitions == [
        ('pvz_display_mode','fullscreen'),('pvz_display_mode','borderless'),('pvz_display_mode','windowed'),
        ('pvz_render_scale','1'),('pvz_render_scale','2'),('pvz_vsync','false'),('pvz_fps_cap_60','true'),
        ('pvz_cursor_mode','console'),('pvz_cursor_mode','pc'),
        ('pvz_pause_on_focus_loss','false'),('pvz_language','de')],
    'saved_values':all(config.get(k)==v for k,v in expected.items()),
    'no_duplicate_preferences':all(len(re.findall(r'^'+k+r'\s*=', config_text,re.M))==1 for k in expected),
    'unrelated_preferences_preserved':all(config.get(k)==v for k,v in defaults.items() if k not in expected),
    'native_settings_storage_hidden':'PvZ Change Storage hidden in PC settings' in text,
    'page_back_and_reopen':[int(x) for x in re.findall(r'PvZ dialog activate button (\d+)',text)][:21] == [
        1002,1012,1005,1005,1005,1009,1009,1003,1011,4,1013,1002,1002,4,1014,1004,1008,4,4,1002,4],
    'no_crash_or_timeout':not re.search(r'\[FATAL\]|\[critical\]|Unhandled guest|timed out|could not save',text),
}
result = {'date':str(date.today()), 'log':str(args.log.resolve()), 'profile':str(args.profile.resolve()),
          'checks':checks, 'replay':'tests/replays/game_settings.csv',
          'limitations':['Physical gamepad and monitor refresh synchronisation require hardware testing.']}
args.output.parent.mkdir(exist_ok=True,parents=True)
args.output.write_text(json.dumps(result,indent=2),encoding='utf-8')
print(json.dumps(checks,indent=2))
if not all(checks.values()): raise SystemExit(1)
