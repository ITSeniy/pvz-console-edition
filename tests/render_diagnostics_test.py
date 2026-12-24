"""Invalid render diagnostics must fail before guest startup or trace publication."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe, assets = (Path(value).resolve() for value in sys.argv[1:])
locked = '--pvz_replay_frame_locked=true'
seed = '--pvz_deterministic_seed=42'
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    trace = root / 'trace.jsonl'
    occupied = root / 'occupied'
    occupied.mkdir()
    seconds = occupied / 'seconds.csv'
    seconds.write_text('0,400,300,wait_title\n')
    cases = [
        ('frame_locked', f'--pvz_native_render_trace={trace}'),
        ('frame_locked', f'--pvz_render_seam_trace={trace}'),
        ('converter header', locked, f'--pvz_input_replay={seconds}', f'--pvz_native_render_trace={trace}'),
        ('cannot open render trace', locked, f'--pvz_native_render_trace={occupied}'),
        ('positive step count', locked, f'--pvz_native_render_trace={trace}', '--pvz_native_render_steps=0'),
        ('pvz_render_seam_poison', locked, seed, f'--pvz_render_seam_trace={trace}', '--pvz_render_seam_poison=256'),
        ('pvz_deterministic_seed', locked, '--pvz_deterministic_seed=abc', '--pvz_capture_steps=1'),
        ('unique positive integers', locked, seed, '--pvz_capture_steps=1,1'),
        ('new or empty', locked, seed, '--pvz_capture_steps=1', f'--pvz_capture_step_directory={occupied}'),
    ]
    for index, (expected, *args) in enumerate(cases):
        log = root / f'{index}.log'
        result = subprocess.run([exe, f'--game_data_root={assets}', f'--user_data_root={root / "user"}',
                                 f'--cache_root={root / "cache"}', f'--log_file={log}', *args],
                                env={k: v for k, v in os.environ.items() if k != 'PVZ_TEST_IMPORT_DIALOG'},
                                timeout=10,
                                **({'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}))
        text = log.read_text(encoding='utf-8', errors='replace')
        if (result.returncode != 2 or 'PvZ render diagnostic failed' not in text or expected not in text
                or 'PvZ edition:' in text or trace.exists()):
            raise RuntimeError(f'{args} returned {result.returncode}\n{text[-700:]}')
    print(f'{len(cases)} invalid configurations rejected before guest launch')
