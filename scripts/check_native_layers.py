"""Check a run of tests/replays/native_layers.csv on a profile with every layer on."""
import re
import sys
import tomllib
from pathlib import Path

if len(sys.argv) != 3:
    sys.exit('usage: check_native_layers.py LOG PVZ_TOML')
text = Path(sys.argv[1]).read_text(encoding='utf-8')
config = tomllib.loads(Path(sys.argv[2]).read_text(encoding='utf-8-sig'))
layers = ['pvz_native_render', 'pvz_native_audio', 'pvz_native_io', 'pvz_native_input']
toggles = re.findall(r'in-game setting (pvz_native_\w+) = (\w+) \(saved true\)', text)
off = [(name, 'false') for name in layers]
checks = {
    'startup_state': all(re.search(rf'PvZ layer {name}: on,', text) for name in ('render', 'audio', 'io', 'input')),
    'toggles': toggles == off + [('pvz_native_log', 'true'), (layers[1], 'true'), (layers[1], 'false')],
    'running_layers_kept': len(re.findall(r'now true, applies on the next launch', text)) == 6,
    'saved': all(config.get(name) is False for name in layers) and config.get('pvz_native_log') is True,
    'no_failures': not re.search(r'\[(error|critical)\]|FAILED', text),
}
for name, passed in checks.items():
    print(f'{"ok  " if passed else "FAIL"} {name}')
sys.exit(not all(checks.values()))
