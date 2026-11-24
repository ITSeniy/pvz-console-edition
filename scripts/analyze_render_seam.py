"""T21 Xbox render boundary audit, trace validation and isolated replay runners.

Inputs: frozen Xbox image, generated function starts, T11 regions, seam CSV.
Outputs: runtime-data/t21/static.json (SHA-256 inputs, all direct b/bl edges,
XDK candidates and uncovered callers). --check validates the checked-in list.
--dump HEX [...] prints Xbox instructions; no Android/PC implementation is used.
Branch scanning is conservative over each T11 function extent (including tails).
Indirect calls and inline device writes are separate proof obligations. Optional
runner modes create only new runtime-data directories/profile copies. Frozen
build mode edits only build/build.ninja, never shared generated game inputs.
"""
from pathlib import Path
import argparse
import csv
import hashlib
import json
import re
import struct
import sys
import shutil
import subprocess
import time
import tempfile
from concurrent.futures import ThreadPoolExecutor, as_completed
from types import SimpleNamespace
from collections import defaultdict

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x82000000


def branch_target(pc, word):
    opcode = word >> 26
    if opcode not in (16, 18):
        return None
    mask, sign, modulus = (0x3fffffc, 0x2000000, 0x4000000) if opcode == 18 else (0xfffc, 0x8000, 0x10000)
    displacement = word & mask
    if displacement & sign:
        displacement -= modulus
    return displacement & 0xffffffff if word & 2 else (pc + displacement) & 0xffffffff


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def compare_traces(left, right):
    """Byte comparison with the first differing operation; never normalize data."""
    hashes = {str(p): sha(p) for p in (left, right)}
    result = dict(inputs=hashes, byte_equal=hashes[str(left)] == hashes[str(right)])
    if result['byte_equal']:
        return result
    with left.open('rb') as a, right.open('rb') as b:
        line = 0
        while True:
            x, y = a.readline(), b.readline()
            line += 1
            if x == y:
                if not x:
                    raise ValueError('different hashes but identical bytes')
                continue
            result['first_line'] = line
            if not x or not y:
                result['reason'] = 'stream lengths differ'
                return result
            x, y = json.loads(x), json.loads(y)
            result['steps'] = [x.get('step'), y.get('step')]
            if x.get('record') != 'frame' or y.get('record') != 'frame':
                result['records'] = [x, y]
                return result
            ca, cb = x['commands'], y['commands']
            result['command_counts'] = [len(ca), len(cb)]
            for n, (c, d) in enumerate(zip(ca, cb)):
                if c == d:
                    continue
                result['command_index'] = n
                result['changed_fields'] = {k: [c.get(k), d.get(k)] for k in sorted(c.keys() | d.keys()) if c.get(k) != d.get(k)}
                result['operations'] = [c, d]
                return result
            result['reason'] = 'frame metadata or command count differs'
            return result


def check_audit(path):
    audit = json.loads(path.read_text())
    if audit.get('record') != 'audit' or audit.get('frames', 0) <= 0 or not audit.get('xdk') or not audit.get('seam'):
        raise ValueError('missing/incomplete independent counters')
    for table in ('xdk', 'seam'):
        addresses = set()
        for entry in audit[table]:
            if entry['address'] in addresses or not re.fullmatch('[0-9A-F]{8}', entry['address']):
                raise ValueError('invalid/duplicate counter address')
            addresses.add(entry['address'])
            if not 0 <= entry['outside'] <= entry['calls'] or entry['outside'] != sum(r['calls'] for r in entry['outside_lr']):
                raise ValueError('inconsistent outside-call counters')
    result = dict(sha256=sha(path), frames=audit['frames'], outside=[r for r in audit['xdk'] if r['outside']],
                  xdk_calls=sum(r['calls'] for r in audit['xdk']), seam_calls=sum(r['calls'] for r in audit['seam']))
    for key in ('poison', 'poisoned_mallocs', 'poisoned_physical', 'texture_base_matches', 'texture_base_mismatches'):
        if key in audit:
            result[key] = audit[key]
    return result


KNOWN_SHADERS = frozenset(
    ['vs0', 'vs1', 'bink_vs'] + [f'ps{i}' for i in range(13)] + ['bink_ps0', 'bink_ps1']
)
RT_RE = re.compile(r'rt/[1-9][0-9]*')


def _check_blob(digest, checked, packed, trace_path):
    if not re.fullmatch('[0-9a-f]{64}', digest):
        raise ValueError('invalid content hash')
    if digest not in checked:
        if packed:
            raise ValueError('missing packed blob ' + digest)
        blob = Path(str(trace_path) + '.blobs') / (digest + '.bin')
        if sha(blob) != digest:
            raise ValueError('corrupt blob ' + digest)
        checked[digest] = blob.stat().st_size


def _validate_texture_obj(texture, checked, packed, trace_path, live_rts, written_rts):
    if texture is None:
        return 0
    if not isinstance(texture, dict):
        raise ValueError('invalid texture record')
    if 'unsupported_format' in texture:
        return 1
    if 'rt' in texture:
        rt = texture['rt']
        if not isinstance(rt, str) or not RT_RE.fullmatch(rt) or rt not in live_rts or rt not in written_rts:
            raise ValueError('invalid or unwritten render_target texture reference: ' + str(rt))
        return 0
    if 'pixels_sha256' in texture:
        _check_blob(texture['pixels_sha256'], checked, packed, trace_path)
    for mip in texture.get('mips', []):
        _check_blob(mip['pixels_sha256'], checked, packed, trace_path)
    return 0


def check_trace(path, require_replayable=False):
    """Validate complete frames, ordered scopes, RT lifecycle and referenced content bytes."""
    checked = {}
    frames = draws = unsupported = 0
    totals = prelude_seen = teardown_seen = False
    created_rts, live_rts, written_rts = set(), set(), set()
    with path.open(encoding='utf-8') as f:
        header = json.loads(next(f))
        schema = header.get('schema')
        if header.get('record') != 'header' or schema not in (1, 2, 3, 4):
            raise ValueError('invalid header')
        if require_replayable and (not header.get('replayable') or schema < 4):
            raise ValueError('trace explicitly declares unresolved replay semantics')
        first = header.get('first_step', 1)
        if not isinstance(first, int) or first < 1:
            raise ValueError('invalid first logical step')
        previous = first - 1
        packed = schema >= 2
        if packed:
            folder = Path(str(path) + '.blobs')
            end = 0
            with (folder / 'data.bin').open('rb') as data, (folder / 'index.jsonl').open() as index:
                for line in index:
                    entry = json.loads(line)
                    digest, offset, size = entry['sha256'], entry['offset'], entry['size']
                    if not re.fullmatch('[0-9a-f]{64}', digest) or digest in checked or offset != end or not 0 <= size <= 64 * 1024 * 1024:
                        raise ValueError('invalid/duplicate/non-contiguous blob index')
                    raw = data.read(size)
                    if len(raw) != size or hashlib.sha256(raw).hexdigest() != digest:
                        raise ValueError('corrupt packed blob ' + digest)
                    checked[digest] = size
                    end += size
                if data.read(1):
                    raise ValueError('unindexed blob data')

        def check_commands(commands, allow_lifecycle):
            nonlocal draws, unsupported
            stack = []
            for command in commands:
                op = command['op']
                if op == 'enter':
                    stack.append(command['address'])
                elif op == 'leave':
                    if not stack or stack.pop() != command['address']:
                        raise ValueError('unbalanced seam scopes')
                elif op == 'rt_create':
                    if schema < 4 or not allow_lifecycle:
                        raise ValueError('unexpected rt_create')
                    required = {'target', 'role', 'width', 'height', 'format', 'tiled', 'pitch_pixels', 'msaa', 'edram_base'}
                    if not required <= command.keys():
                        raise ValueError('incomplete rt_create')
                    rt = command['target']
                    if not RT_RE.fullmatch(rt) or rt in created_rts or command['role'] not in ('color_surface', 'depth_surface', 'resolve_texture'):
                        raise ValueError('invalid/duplicate rt_create')
                    created_rts.add(rt)
                    live_rts.add(rt)
                elif op == 'rt_destroy':
                    if schema < 4 or not allow_lifecycle:
                        raise ValueError('unexpected rt_destroy')
                    rt = command.get('target')
                    if not isinstance(rt, str) or rt not in live_rts:
                        raise ValueError('rt_destroy on unknown/non-live target')
                    live_rts.remove(rt)
                elif op == 'present':
                    if schema < 4:
                        raise ValueError('unexpected present')
                    src = command.get('source')
                    if not isinstance(src, str) or src not in live_rts or src not in written_rts:
                        raise ValueError('present from non-live or unwritten source')
                elif op == 'draw':
                    draws += 1
                    texture = command['texture']
                    unsupported += _validate_texture_obj(texture, checked, packed, path, live_rts, written_rts)
                    for extra in command.get('textures', []):
                        unsupported += _validate_texture_obj(extra, checked, packed, path, live_rts, written_rts)
                    _check_blob(command['vertices_sha256'], checked, packed, path)
                    _check_blob(command['state_sha256'], checked, packed, path)
                    if checked[command['vertices_sha256']] != command['count'] * command['stride']:
                        raise ValueError('vertex byte count differs')
                    if schema >= 4:
                        vs, ps = command.get('vs'), command.get('ps')
                        if require_replayable and (vs not in KNOWN_SHADERS or ps not in KNOWN_SHADERS):
                            raise ValueError(f'uncatalogued shader pair {vs}/{ps}')
                        rt = command.get('target')
                        if not isinstance(rt, str) or not RT_RE.fullmatch(rt) or rt not in live_rts:
                            raise ValueError('draw without live target')
                        written_rts.add(rt)
                        depth = command.get('depth')
                        if depth is not None:
                            if not isinstance(depth, str) or depth not in live_rts:
                                raise ValueError('draw with non-live depth')
                        rt_tex = command.get('render_target_texture')
                        if rt_tex is not None:
                            if not isinstance(rt_tex, str) or rt_tex not in live_rts or rt_tex not in written_rts:
                                raise ValueError('draw sampling non-live/unwritten rt texture')
                            if not isinstance(texture, dict) or texture.get('rt') != rt_tex:
                                raise ValueError('mismatched render_target_texture descriptor')
                        if not re.fullmatch('[0-9a-f]{48}', command.get('viewport_be', '')):
                            raise ValueError('invalid viewport_be')
                elif op == 'clear':
                    if schema < 3 and len(command['args']) != 7:
                        raise ValueError('invalid clear arguments')
                    elif schema == 3:
                        required = {'flags', 'color_argb', 'depth_bits', 'stencil', 'rects_be'}
                        if not required <= command.keys() or not re.fullmatch('(?:[0-9a-f]{32})*', command['rects_be']):
                            raise ValueError('invalid typed clear')
                    elif schema >= 4:
                        required = {'target', 'depth', 'flags', 'color_f32_be', 'depth_bits', 'stencil', 'rects_be'}
                        if (not required <= command.keys()
                                or not re.fullmatch('[0-9a-f]{32}', command['color_f32_be'])
                                or not re.fullmatch('(?:[0-9a-f]{32})*', command['rects_be'])):
                            raise ValueError('invalid schema 4 clear')
                        if command['target'] is not None:
                            if command['target'] not in live_rts:
                                raise ValueError('clear target not live')
                            written_rts.add(command['target'])
                        if command['depth'] is not None:
                            if command['depth'] not in live_rts:
                                raise ValueError('clear depth not live')
                            written_rts.add(command['depth'])
                elif op == 'resolve':
                    if schema == 3:
                        required = {'flags', 'destination', 'descriptor', 'source_rect_be', 'destination_point_be',
                                    'level', 'slice', 'default_surface', 'f1_bits', 'stack_5c', 'stack_64'}
                        if not required <= command.keys():
                            raise ValueError('incomplete typed resolve')
                        if not RT_RE.fullmatch(command['destination']) or len(command['descriptor']) != 6:
                            raise ValueError('invalid resolve destination')
                        if not re.fullmatch('(?:[0-9a-f]{32})?', command['source_rect_be']) or not re.fullmatch('(?:[0-9a-f]{16})?', command['destination_point_be']):
                            raise ValueError('invalid resolve rectangles')
                    elif schema >= 4:
                        required = {'seam', 'flags', 'source', 'destination', 'descriptor', 'source_rect_be',
                                    'destination_point_be', 'dest_slice', 'dest_mip', 'clear_color_f32_be',
                                    'clear_depth_bits', 'clear_stencil', 'clear_surface'}
                        if not required <= command.keys():
                            raise ValueError('incomplete schema 4 resolve')
                        src, dst = command['source'], command['destination']
                        if src not in live_rts or dst not in live_rts or len(command['descriptor']) != 6:
                            raise ValueError('invalid schema 4 resolve source/destination')
                        if (not re.fullmatch('(?:[0-9a-f]{32})?', command['source_rect_be'])
                                or not re.fullmatch('(?:[0-9a-f]{16})?', command['destination_point_be'])
                                or not re.fullmatch('(?:[0-9a-f]{32})?', command['clear_color_f32_be'])):
                            raise ValueError('invalid schema 4 resolve payloads')
                        written_rts.add(dst)
                        cs = command['clear_surface']
                        if cs is not None:
                            if cs not in live_rts:
                                raise ValueError('resolve clear_surface not live')
                            written_rts.add(cs)
                    else:
                        raise ValueError('unexpected resolve in old schema')
                else:
                    raise ValueError('unknown command')
            if stack:
                raise ValueError('unclosed scope')

        for line in f:
            record = json.loads(line)
            if totals:
                raise ValueError('records after totals')
            rtype = record.get('record')
            if rtype == 'totals':
                totals = True
                if record['frames'] != frames:
                    raise ValueError('wrong frame count')
                continue
            if schema >= 4 and rtype == 'prelude':
                if prelude_seen or frames or teardown_seen:
                    raise ValueError('prelude out of order')
                prelude_seen = True
                check_commands(record['commands'], True)
                continue
            if schema >= 4 and rtype == 'teardown':
                if teardown_seen:
                    raise ValueError('duplicate teardown')
                teardown_seen = True
                check_commands(record['commands'], True)
                continue
            if rtype != 'frame' or teardown_seen or record['step'] != previous + 1:
                raise ValueError('missing/duplicate/out-of-order logical step')
            previous = record['step']
            frames += 1
            check_commands(record['commands'], schema >= 4)
    if not totals or not frames:
        raise ValueError('incomplete stream')
    if schema >= 4:
        if live_rts:
            raise ValueError('undestroyed render targets: ' + ', '.join(sorted(live_rts)))
        if created_rts - written_rts:
            raise ValueError('unwritten render targets: ' + ', '.join(sorted(created_rts - written_rts)))
    if require_replayable and unsupported:
        raise ValueError(f'unsupported_format draws remain: {unsupported}')
    return dict(frames=frames, draws=draws, blobs=len(checked), unsupported_textures=unsupported,
                rts=len(created_rts), replayable=bool(header.get('replayable')), sha256=sha(path))


def self_test():
    assert branch_target(BASE, 0x48000004) == BASE + 4
    assert branch_target(BASE, 0x4bfffffc) == BASE - 4
    assert branch_target(BASE, 0x48000006) == 4
    assert branch_target(BASE, 0x4182fffc) == BASE - 4
    assert branch_target(BASE, 0x41820006) == 4
    assert branch_target(BASE, 0x4e800020) is None
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'trace.jsonl'
        path.write_text('{"record":"header","schema":1,"replayable":false}\n'
                        '{"record":"frame","step":1,"commands":[]}\n'
                        '{"record":"totals","frames":1}\n')
        assert check_trace(path)['frames'] == 1
        other = Path(tmp) / 'other.jsonl'
        other.write_bytes(path.read_bytes())
        assert compare_traces(path, other)['byte_equal']
        other.write_text(path.read_text().replace('"step":1', '"step":2'))
        assert compare_traces(path, other)['steps'] == [1, 2]
        rebased = path.read_text().replace('"schema":1', '"schema":1,"first_step":338').replace('"step":1', '"step":338')
        other.write_text(rebased)
        assert check_trace(other)['frames'] == 1
        for contents in [path.read_text().replace('"step":1', '"step":2'),
                         path.read_text().replace('"frames":1', '"frames":2'),
                         path.read_text().splitlines()[0] + '\n',
                         path.read_text().replace('"commands":[]', '"commands":[{"op":"leave","address":"12345678"}]')]:
            bad = Path(tmp) / 'bad.jsonl'; bad.write_text(contents)
            try:
                check_trace(bad)
            except ValueError:
                pass
            else:
                raise AssertionError('negative stream accepted')
        try:
            check_trace(path, require_replayable=True)
        except ValueError:
            pass
        else:
            raise AssertionError('unresolved trace accepted for replay')
        audit_path = Path(tmp) / 'audit.json'
        counter = dict(address='826156D0', calls=1, outside=0, outside_lr=[])
        audit = dict(record='audit', frames=1, xdk=[counter], seam=[dict(counter, address='824A21C8')])
        audit_path.write_text(json.dumps(audit))
        assert check_audit(audit_path)['outside'] == []
        counter['outside'] = 1
        audit_path.write_text(json.dumps(audit))
        try:
            check_audit(audit_path)
        except ValueError:
            pass
        else:
            raise AssertionError('inconsistent audit accepted')
        blobs = Path(str(path) + '.blobs'); blobs.mkdir()
        vertex = bytes(96)
        state = bytes(988)
        vh, sh = hashlib.sha256(vertex).hexdigest(), hashlib.sha256(state).hexdigest()
        (blobs / (vh + '.bin')).write_bytes(vertex)
        (blobs / (sh + '.bin')).write_bytes(state)
        command = dict(op='draw', primitive=4, count=3, stride=32, texture=None, vertices_sha256=vh, state_sha256=sh)
        records = [dict(record='header', schema=1, replayable=False), dict(record='frame', step=1, commands=[command]), dict(record='totals', frames=1)]
        path.write_text(''.join(json.dumps(r) + '\n' for r in records))
        assert check_trace(path)['draws'] == 1
        (blobs / (vh + '.bin')).write_bytes(b'corrupt')
        try:
            check_trace(path)
        except ValueError:
            pass
        else:
            raise AssertionError('corrupted vertex blob accepted')
        (blobs / (vh + '.bin')).unlink()
        try:
            check_trace(path)
        except FileNotFoundError:
            pass
        else:
            raise AssertionError('missing vertex blob accepted')
        records[0]['schema'] = 2
        path.write_text(''.join(json.dumps(r) + '\n' for r in records))
        (blobs / 'data.bin').write_bytes(vertex + state)
        index_entries = [dict(sha256=vh, offset=0, size=len(vertex)), dict(sha256=sh, offset=len(vertex), size=len(state))]
        (blobs / 'index.jsonl').write_text(''.join(json.dumps(e) + '\n' for e in index_entries))
        assert check_trace(path)['blobs'] == 2
        records[0].update(schema=3, first_step=338)
        records[1].update(step=338, commands=[command, dict(op='clear', flags=1, color_argb=0, depth_bits=0,
            stencil=0, rects_be='00'*16), dict(op='resolve', flags=0, destination='rt/1', descriptor=[0]*6,
            source_rect_be='', destination_point_be='', level=0, slice=0, default_surface=True, f1_bits=0, stack_5c=0, stack_64=0)])
        path.write_text(''.join(json.dumps(r) + '\n' for r in records))
        assert check_trace(path)['draws'] == 1
        del records[1]['commands'][-1]['flags']
        path.write_text(''.join(json.dumps(r) + '\n' for r in records))
        try:
            check_trace(path)
        except ValueError:
            pass
        else:
            raise AssertionError('incomplete resolve accepted')
        records[1]['commands'][-1]['flags'] = 0
        path.write_text(''.join(json.dumps(r) + '\n' for r in records))
        index_entries[1]['offset'] += 1
        (blobs / 'index.jsonl').write_text(''.join(json.dumps(e) + '\n' for e in index_entries))
        try:
            check_trace(path)
        except ValueError:
            pass
        else:
            raise AssertionError('non-contiguous pack accepted')
        # Schema 4 replayable checks: full RT lifecycle, valid shaders, zero unsupported_format.
        index_entries[1]['offset'] -= 1
        (blobs / 'index.jsonl').write_text(''.join(json.dumps(e) + '\n' for e in index_entries))
        s4_cmd = dict(op='draw', seam='824A0D50', vs='vs0', ps='ps1', target='rt/1', depth=None,
                      primitive=6, count=3, stride=32, vertices_sha256=vh, texture=None, sampler=[0]*6,
                      state_sha256=sh, viewport_be='00'*24, render_target_texture=None)
        s4_records = [
            dict(record='header', schema=4, first_step=338, replayable=True),
            dict(record='prelude', commands=[]),
            dict(record='frame', step=338, commands=[
                dict(op='rt_create', target='rt/1', role='color_surface', width=1280, height=720,
                     format=6, tiled=0, pitch_pixels=1280, msaa=0, edram_base=0),
                dict(op='rt_create', target='rt/2', role='resolve_texture', width=1280, height=720,
                     format=6, tiled=1, pitch_pixels=1280, msaa=0, edram_base=0),
                dict(op='clear', target='rt/1', depth=None, flags=1, color_f32_be='00'*16,
                     depth_bits=0, stencil=0, rects_be=''),
                s4_cmd,
                dict(op='resolve', seam='824A2990', flags=0, source='rt/1', destination='rt/2',
                     descriptor=[0]*6, source_rect_be='', destination_point_be='', dest_slice=0,
                     dest_mip=0, clear_color_f32_be='', clear_depth_bits=0, clear_stencil=0, clear_surface=None),
                dict(op='present', source='rt/2'),
            ]),
            dict(record='teardown', commands=[
                dict(op='rt_destroy', target='rt/1'),
                dict(op='rt_destroy', target='rt/2'),
            ]),
            dict(record='totals', frames=1),
        ]
        path.write_text(''.join(json.dumps(r) + '\n' for r in s4_records))
        assert check_trace(path, require_replayable=True)['rts'] == 2
        bad_s4 = [dict(r) for r in s4_records]
        bad_s4[3] = dict(record='teardown', commands=[dict(op='rt_destroy', target='rt/1')])
        path.write_text(''.join(json.dumps(r) + '\n' for r in bad_s4))
        try:
            check_trace(path, require_replayable=True)
        except ValueError:
            pass
        else:
            raise AssertionError('undestroyed rt/2 accepted')
        bad_unsup = [dict(r) for r in s4_records]
        bad_unsup[2] = dict(record='frame', step=338, commands=list(s4_records[2]['commands']))
        bad_unsup[2]['commands'][3] = dict(s4_cmd, ps='ps0', texture=dict(unsupported_format=99, tiled=0, dim=1, width=8, height=8))
        path.write_text(''.join(json.dumps(r) + '\n' for r in bad_unsup))
        try:
            check_trace(path, require_replayable=True)
        except ValueError:
            pass
        else:
            raise AssertionError('unsupported_format accepted under --require-replayable')
    print('T21 parser: complete stream, bad steps/counts/scopes/truncation, strict replay gate passed')


class Image:
    def __init__(self):
        self.raw = (ROOT / '.cache/pvz-image.bin').read_bytes()
        self.rows = list(csv.DictReader((ROOT / 'docs/native-port/data/xbox-function-classes.csv').open(encoding='utf-8-sig')))
        self.regions = {int(r['address'], 16): r for r in self.rows}
        self.starts = sorted(self.regions)
        self.edges = defaultdict(list)
        self.callers = defaultdict(list)
        for row in self.rows:
            start, size = int(row['address'], 16), int(row['bytes'])
            for pc in range(start, start + size, 4):
                off = pc - BASE
                if not 0 <= off <= len(self.raw) - 4:
                    continue
                w = struct.unpack_from('>I', self.raw, off)[0]
                dest = branch_target(pc, w)
                if dest is None:
                    continue
                if dest in self.regions and dest != start:
                    edge = dict(caller=f'{start:08X}', pc=f'{pc:08X}', target=f'{dest:08X}', tail=not bool(w & 1))
                    self.edges[start].append(edge)
                    self.callers[dest].append(edge)

    def dump(self, address):
        sys.path.insert(0, str(ROOT / 'tools/python'))
        from capstone import Cs, CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN
        size = int(self.regions[address]['bytes'])
        print('inputs_sha256=' + json.dumps({'.cache/pvz-image.bin': hashlib.sha256(self.raw).hexdigest(),
              'docs/native-port/data/xbox-function-classes.csv': sha(ROOT / 'docs/native-port/data/xbox-function-classes.csv')}))
        print(f'\n{address:08X}: {size} bytes, {self.regions[address]["region"]}')
        cs = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        cs.skipdata = True  # VMX128 is not understood by Capstone; never truncate a function.
        for i in cs.disasm(self.raw[address-BASE:address-BASE+size], address):
            print(f'{i.address:08X}: {i.mnemonic:12} {i.op_str}')


def poison_plan(args):
    """Per-repeat heap fill byte; None keeps the allocator's own contents."""
    text = getattr(args, 'poison_plan', None)
    if not text:
        return [None, None]
    plan = [None if v.strip() in ('', 'off', '-1') else int(v, 0) for v in text.split(',')]
    if len(plan) < 2 or any(v is not None and not 0 <= v <= 255 for v in plan):
        raise SystemExit('--poison-plan needs at least two entries of off or 0..255')
    return plan


def start_load(exe, dest, replay, name):
    """Independent second game instance (no T21 trace) as concurrent load."""
    dest.mkdir()
    user = dest / 'user'
    user.mkdir()
    shutil.copy2(ROOT / 'build/pc_defaults.toml', user / 'pvz.toml')
    cmd = [str(exe), '--game_data_root=' + str(ROOT / 'assets'), '--user_data_root=' + str(user),
           '--cache_root=' + str(dest / 'cache'), '--log_file=' + str(dest / 'game.log'), '--fullscreen=false',
           '--pvz_skip_intro=true', '--pvz_render_scale=1', '--pvz_mouse_cursor=true', '--pvz_test_unlock=true',
           '--pvz_replay_controller=true', '--pvz_vsync=false', '--pvz_pause_on_focus_loss=false',
           '--pvz_cursor_mode=' + ('console' if name == 'minigame' else 'pc'), '--pvz_input_replay=' + str(replay)]
    (dest / 'command.json').write_text(json.dumps(cmd, indent=2))
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    return subprocess.Popen(cmd, cwd=ROOT, startupinfo=startup, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def run_case(args):
    """Run existing fixed-step input on immutable profile copies (two or more repeats)."""
    name = args.run_case
    replay = args.replay or ROOT / f'tests/replays/native-proof/{name}.csv'
    if not replay.read_text(encoding='utf-8-sig').startswith('# pvz-frame-locked-v1'):
        raise SystemExit('Only pre-existing fixed-step replays are accepted (no recording/conversion).')
    baseline = args.baseline
    directory = args.output
    resume = getattr(args, 'resume', False)
    if directory.exists() and not resume:
        raise SystemExit('Output must be new, preserving previous evidence')
    directory.mkdir(parents=True, exist_ok=resume)
    exe = ROOT / 'build/pvz-console-edition.exe'
    manifest = dict(schema=1, case=name, inputs={str(exe): sha(exe), str(replay): sha(replay)}, runs=[])
    if baseline:
        manifest['profile'] = {v.relative_to(baseline).as_posix(): sha(v) for v in sorted(baseline.rglob('*')) if v.is_file()}
    manifest_path = directory / 'runs.json'
    if resume and manifest_path.exists():
        old = json.loads(manifest_path.read_text())
        if old['inputs'] != manifest['inputs'] or old.get('profile') != manifest.get('profile'):
            raise SystemExit('Resume inputs changed')
        manifest = old
    rows = [line for line in replay.read_text().splitlines() if line and not line.startswith('#')]
    start_step = max(1, next(int(line.split(',')[0]) for line in rows if line.endswith(',wait_title')))
    steps = args.steps or int(rows[-1].split(',')[0]) - start_step + 101
    manifest['first_step'] = start_step
    extras = getattr(args, 'extra_game_arg', None) or []
    plan = poison_plan(args)
    load_repeat = getattr(args, 'load_repeat', None)
    configuration = dict(first_step=start_step, frames=steps, extra_game_args=extras)
    if getattr(args, 'poison_plan', None) or load_repeat is not None:
        configuration.update(poison_plan=plan, load_repeat=load_repeat)
    if resume and manifest.get('runs') and manifest.get('configuration') != configuration:
        raise SystemExit('Resume configuration changed')
    manifest['configuration'] = configuration
    for repeat in range(len(plan)):
        dest = directory / str(repeat)
        if repeat < len(manifest['runs']) and manifest['runs'][repeat]['complete']:
            entry = manifest['runs'][repeat]
            trace = dest / 'seam.jsonl'
            if sha(trace) != entry['trace_sha256']:
                raise SystemExit('Resume trace changed')
            entry['validation'] = check_trace(trace, getattr(args, 'require_replayable', False))
            entry['audit'] = check_audit(Path(str(trace) + '.audit.json'))
            if entry['audit']['outside']:
                raise SystemExit('XDK calls outside measured seam')
            print('Verified existing capture ' + name + '/' + str(repeat), flush=True)
            continue
        dest.mkdir()
        user = dest / 'user'
        if baseline:
            shutil.copytree(baseline, user)
        else:
            user.mkdir()
            shutil.copy2(ROOT / 'build/pc_defaults.toml', user / 'pvz.toml')
        trace = dest / 'seam.jsonl'
        log = dest / 'game.log'
        cmd = [str(exe), '--game_data_root=' + str(ROOT / 'assets'), '--user_data_root=' + str(user),
               '--cache_root=' + str(dest / 'cache'), '--log_file=' + str(log), '--log_flush_interval=1',
               '--log_max_size_mb=0', '--fullscreen=false', '--pvz_skip_intro=true', '--pvz_render_scale=1',
               '--pvz_mouse_cursor=true', '--pvz_input_trace=true', '--pvz_test_unlock=true', '--pvz_replay_controller=true',
               '--pvz_vsync=false', '--pvz_pause_on_focus_loss=false', '--pvz_cursor_mode=' + ('console' if name == 'minigame' else 'pc'),
               '--pvz_controller_glyphs=xbox',
               '--pvz_deterministic_seed=42', '--pvz_deterministic_clock=1792195200', '--pvz_replay_frame_locked=true',
               '--pvz_input_replay=' + str(replay), '--pvz_render_seam_trace=' + str(trace),
               '--pvz_render_seam_steps=' + str(steps)]
        cmd += [value.replace('{run}', str(dest)) for value in extras]
        if plan[repeat] is not None:
            cmd.append('--pvz_render_seam_poison=' + str(plan[repeat]))
        (dest / 'command.json').write_text(json.dumps(cmd, indent=2))
        load = start_load(exe, dest / 'load', replay, name) if repeat == load_repeat else None
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        process = subprocess.Popen(cmd, cwd=ROOT, startupinfo=startup, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        start = time.monotonic()
        complete = False
        try:
            while time.monotonic() - start < args.timeout:
                if trace.exists():
                    with trace.open('rb') as stream:
                        stream.seek(max(0, trace.stat().st_size - 256))
                        complete = b'"record":"totals"' in stream.read()
                    if complete:
                        break
                if process.poll() is not None:
                    break
                time.sleep(1)
        finally:
            if process.poll() is None:
                process.terminate()
            process.wait()
            load_alive = None
            if load is not None:
                load_alive = load.poll() is None
                if load_alive:
                    load.terminate()
                load.wait()
        entry = dict(repeat=repeat, complete=complete, seconds=time.monotonic()-start,
                     poison=plan[repeat], parallel_load=load is not None, load_alive_at_end=load_alive,
                     log_sha256=sha(log) if log.exists() else None,
                     trace_sha256=sha(trace) if trace.exists() else None)
        manifest['runs'].append(entry)
        (directory / 'runs.json').write_text(json.dumps(manifest, indent=2) + '\n')
        print(json.dumps(entry), flush=True)
        if not complete:
            raise SystemExit('Incomplete T21 capture: inspect ' + str(log))
        entry['validation'] = check_trace(trace, getattr(args, 'require_replayable', False))
        entry['audit'] = check_audit(Path(str(trace) + '.audit.json'))
        if entry['audit']['outside']:
            raise SystemExit('XDK calls outside measured seam')
        if sha(exe) != manifest['inputs'][str(exe)]:
            raise SystemExit('EXE changed while capturing')
    manifest['byte_equal'] = len({run['trace_sha256'] for run in manifest['runs']}) == 1 and len(manifest['runs']) == len(plan)
    (directory / 'runs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(json.dumps(dict(byte_equal=manifest['byte_equal'], directory=str(directory))))
    if not manifest['byte_equal']:
        raise SystemExit('T21 command streams differ; no normalization permitted')


def record_supplemental(args):
    """User-authorized projection of the unchanged seven existing T18 CSVs."""
    definitions = [('adventure_entry', 20, True), ('services_almanac_regression', 46, False),
                   ('minis_chooser_ui', 85, False), ('game_settings', 58, True),
                   ('services_settings_pad', 43, True), ('menu_panels', 32, True), ('level_5_mouse', 70, False)]
    if args.output.exists():
        raise SystemExit('Output must be new')
    args.output.mkdir(parents=True)
    for name, seconds, fresh in definitions:
        dest = args.output / name
        dest.mkdir()
        user = dest / 'user'
        if fresh:
            user.mkdir()
            shutil.copy2(ROOT / 'build/pc_defaults.toml', user / 'pvz.toml')
        else:
            shutil.copytree(args.baseline, user)
        replay = ROOT / f'tests/replays/{name}.csv'
        cmd = ['pwsh', '-NoProfile', '-File', str(ROOT / 'smoke.ps1'), '-Seconds', str(seconds),
               '-ReplayWindow', '-UserDataRoot', str(user), '--pvz_mouse_cursor=true', '--pvz_input_trace=true',
               '--pvz_test_unlock=true', '--pvz_replay_controller=true', '--pvz_vsync=false',
               '--pvz_pause_on_focus_loss=false', '--pvz_cursor_mode=pc', '--pvz_controller_glyphs=xbox',
               '--pvz_deterministic_seed=42', '--pvz_deterministic_clock=1792195200', '--pvz_replay_record_steps=true',
               '--pvz_input_replay=' + str(replay), '--pvz_capture_frame=' + str(dest / 'coverage.ppm'), '--pvz_capture_delay=1']
        quote = lambda value: "'" + str(value).replace("'", "''") + "'"
        # -File reparses a colon inside remaining arguments on Windows. Pass
        # the game arguments as an explicit PowerShell array, as T18 does.
        command = '& ' + quote(ROOT / 'smoke.ps1') + ' -Seconds ' + str(seconds) + ' -ReplayWindow -UserDataRoot ' + quote(user)
        command += ' @(' + ','.join(quote(v) for v in cmd[9:]) + ')'
        with (dest / 'runner.log').open('w') as log:
            subprocess.run(['pwsh', '-NoProfile', '-Command', command], cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
        receipt = ROOT / 'runtime-data/smoke-latest.json'
        shutil.copy2(receipt, dest / 'smoke.json')
        result = json.loads(receipt.read_text(encoding='utf-8-sig'))
        subprocess.run([sys.executable, '-I', str(ROOT / 'scripts/replay_seconds_to_steps.py'), str(replay),
                        *result['log_files'], '--output', str(dest / 'steps.csv')], cwd=ROOT, check=True)
        print('Recorded existing scenario ' + name, flush=True)


def regression_worker(args):
    """Run unchanged T12 scripts in an isolated, local output directory."""
    suite = args.regression_worker
    dest = args.output
    if dest.exists():
        raise SystemExit('Worker must be new')
    dest.mkdir(parents=True)
    for name in ('scripts', 'tests'):
        shutil.copytree(ROOT / name, dest / name)
    shutil.copytree(ROOT / 'src', dest / 'src')
    shutil.copy2(ROOT / 'CMakeLists.txt', dest / 'CMakeLists.txt')
    shutil.copy2(ROOT / 'smoke.ps1', dest / 'smoke.ps1')
    for name in ('assets', '.cache', 'tools'):
        q = lambda value: "'" + str(value).replace("'", "''") + "'"
        subprocess.run(['pwsh', '-NoProfile', '-Command',
                        'New-Item -ItemType Junction -Path ' + q(dest / name) + ' -Target ' + q(ROOT / name) + ' | Out-Null'], check=True)
    (dest / 'build').mkdir()
    for file in (ROOT / 'build').iterdir():
        if file.is_file() and (file.suffix.lower() in ('.dll', '.exe', '.toml')):
            shutil.copy2(file, dest / 'build' / file.name)
    shutil.copytree(ROOT / 'build/mouse', dest / 'build/mouse')
    shutil.copytree(args.baseline, dest / 'runtime-data/zen-shop-probe-user')
    command = ['pwsh', '-NoProfile', '-File', str(dest / f'scripts/run_{suite}_regression.ps1')]
    if suite != 'multiplayer':
        command += ['-Baseline', str(dest / 'runtime-data/zen-shop-probe-user')]
    subprocess.run(command, cwd=dest, check=True)
    check_regression(suite, dest)


def check_regression(suite, dest):
    # Older local worker preparation omitted source fingerprints. Fill only
    # missing copies from the unchanged source tree; never rewrite a snapshot.
    if not (dest / 'src').exists():
        shutil.copytree(ROOT / 'src', dest / 'src')
    if not (dest / 'CMakeLists.txt').exists():
        shutil.copy2(ROOT / 'CMakeLists.txt', dest / 'CMakeLists.txt')
    code = "import runpy,sys;from pathlib import Path;sys.path.insert(0,str(Path(sys.argv[1]).resolve().parent));runpy.run_path(sys.argv[1],run_name='__main__')"
    subprocess.run([sys.executable, '-I', '-c', code, str(dest / f'scripts/check_{suite}_regression.py')], cwd=dest, check=True)


def run_suite(args):
    """Two independent processes per scenario; strict byte and blob checks."""
    cases = [(name, ROOT / f'tests/replays/native-proof/{name}.csv', name != 'adventure')
             for name in ['adventure', 'versus', 'minigame', 'zen', 'menu']]
    for name in ['adventure_entry', 'services_almanac_regression', 'minis_chooser_ui', 'game_settings',
                 'services_settings_pad', 'menu_panels', 'level_5_mouse']:
        cases.append((name, args.supplemental_steps / name / 'steps.csv',
                      name in ['services_almanac_regression', 'minis_chooser_ui', 'level_5_mouse']))
    if args.output.exists() and not args.resume:
        raise SystemExit('Suite output must be new')
    args.output.mkdir(parents=True, exist_ok=args.resume)
    result = dict(schema=1, executable_sha256=sha(ROOT / 'build/pvz-console-edition.exe'), cases={})
    def run(item):
        name, replay, saved = item
        case_args = SimpleNamespace(run_case=name, replay=replay, baseline=args.baseline if saved else None,
                                    output=args.output / name, steps=args.steps, timeout=args.timeout, resume=args.resume,
                                    extra_game_arg=args.extra_game_arg, poison_plan=args.poison_plan,
                                    load_repeat=args.load_repeat,
                                    require_replayable=getattr(args, 'require_replayable', False))
        try:
            run_case(case_args)
            status = dict(passed=True)
        except (Exception, SystemExit) as error:
            status = dict(passed=False, error=str(error))
        manifest_path = case_args.output / 'runs.json'
        if manifest_path.exists():
            status['runs'] = json.loads(manifest_path.read_text())
            status['manifest_sha256'] = sha(manifest_path)
            status['outside'] = []
            for repeat in range(len(poison_plan(args))):
                audit = case_args.output / str(repeat) / 'seam.jsonl.audit.json'
                if audit.exists():
                    record = json.loads(audit.read_text())
                    status['outside'].extend(dict(repeat=repeat, **entry) for entry in record['xdk'] if entry['outside'])
        return name, status
    with ThreadPoolExecutor(max_workers=2) as pool:
        for future in as_completed([pool.submit(run, item) for item in cases]):
            name, status = future.result()
            result['cases'][name] = status
            (args.output / 'suite.json').write_text(json.dumps(result, indent=2) + '\n')
            print('Suite scenario ' + name + ': ' + str(status['passed']), flush=True)
    result['passed'] = len(result['cases']) == 12 and all(r['passed'] and not r.get('outside') for r in result['cases'].values())
    (args.output / 'suite.json').write_text(json.dumps(result, indent=2) + '\n')
    if not result['passed']:
        raise SystemExit('T21 suite has failures; see suite.json')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--dump', nargs='+')
    p.add_argument('--check', action='store_true')
    p.add_argument('--freeze-build', action='store_true', help='replace local Ninja codegen with frozen-input verification')
    p.add_argument('--verify-frozen', action='store_true')
    p.add_argument('--self-test', action='store_true')
    p.add_argument('--check-trace', type=Path)
    p.add_argument('--compare-traces', type=Path, nargs=2, metavar=('LEFT', 'RIGHT'))
    p.add_argument('--check-audit', type=Path)
    p.add_argument('--require-replayable', action='store_true')
    p.add_argument('--run-case')
    p.add_argument('--run-suite', action='store_true')
    p.add_argument('--resume', action='store_true', help='reuse only complete captures with unchanged inputs and exact SHA')
    p.add_argument('--supplemental-steps', type=Path)
    p.add_argument('--record-supplemental', action='store_true')
    p.add_argument('--regression-worker', choices=['feedback', 'multiplayer', 'services', 'shop'])
    p.add_argument('--check-regression', choices=['feedback', 'multiplayer', 'services', 'shop'])
    p.add_argument('--replay', type=Path)
    p.add_argument('--baseline', type=Path)
    p.add_argument('--steps', type=int)
    p.add_argument('--timeout', type=int, default=1800)
    p.add_argument('--extra-game-arg', action='append', default=[], help='literal game argument; {run} expands to isolated repeat directory')
    p.add_argument('--poison-plan', help='comma list, one per repeat: off or heap fill byte 0..255 (T21 diagnostic)')
    p.add_argument('--load-repeat', type=int, help='repeat index that runs with a second, untraced game instance')
    p.add_argument('--output', type=Path, default=ROOT / 'runtime-data/t21/static.json')
    a = p.parse_args()
    if a.compare_traces:
        result = compare_traces(*a.compare_traces)
        print(json.dumps(result, indent=2))
        if not result['byte_equal']:
            raise SystemExit(1)
        return
    if a.check_regression:
        check_regression(a.check_regression, a.output)
        return
    if a.run_suite:
        run_suite(a)
        return
    if a.self_test:
        self_test()
        return
    if a.check_trace:
        print(json.dumps(check_trace(a.check_trace, a.require_replayable)))
        return
    if a.check_audit:
        result = check_audit(a.check_audit)
        print(json.dumps(result))
        if result['outside']:
            raise SystemExit('XDK calls outside measured seam; inspect return addresses above')
        return
    if a.regression_worker:
        regression_worker(a)
        return
    if a.record_supplemental:
        record_supplemental(a)
        return
    if a.run_case:
        run_case(a)
        return
    frozen = ROOT / 'build/t21-frozen-inputs.json'
    if a.verify_frozen:
        entries = json.loads(frozen.read_text())
        changed = [name for name, digest in entries.items() if sha(ROOT / name) != digest]
        if changed:
            raise SystemExit('Frozen Xbox inputs changed: ' + ', '.join(changed))
        print(f'verified {len(entries)} frozen inputs')
        return
    if a.freeze_build:
        paths = sorted((ROOT / 'generated/default').glob('*')) + [ROOT / '.cache/pvz-image.bin', ROOT / 'assets/default.xex']
        frozen.write_text(json.dumps({v.relative_to(ROOT).as_posix(): sha(v) for v in paths if v.is_file()}, indent=2) + '\n')
        ninja = ROOT / 'build/build.ninja'
        text = ninja.read_text()
        lines = text.splitlines()
        found = 0
        for i, line in enumerate(lines):
            if line.startswith('  COMMAND = ') and 'codegen ' in line and 'pvz_manifest.toml' in line:
                lines[i] = f'  COMMAND = "{sys.executable}" -I "{Path(__file__)}" --verify-frozen'
                found += 1
        if found != 1:
            raise SystemExit(f'Expected one local Ninja codegen rule, got {found}')
        ninja.write_text('\n'.join(lines) + '\n')
        print(f'Froze {len(paths)} inputs; only build/build.ninja changed')
        return
    x = Image()
    if a.dump:
        for address in a.dump:
            x.dump(int(address, 16))
        return
    # The XDK D3D interval is established by disassembly of the callees, not
    # inferred from the crt-xdk region name alone. Preserve the full candidate
    # interval so helpers without current game callers cannot disappear.
    xdk = {v for v in x.starts if 0x822AD2B0 <= v < 0x822C9CA0 or 0x82617A38 <= v <= 0x82617CB8 or v == 0x826156D0}
    app_calls = [e for v, edges in x.edges.items() if x.regions[v]['region'] in ('game', 'sexy') and v not in xdk for e in edges if int(e['target'], 16) in xdk]
    external_calls = [e for v, edges in x.edges.items() if v not in xdk and (0x82120000 <= v < 0x822AD2B0 or 0x82470000 <= v < 0x82588000) for e in edges if int(e['target'], 16) in xdk]
    csv_path = ROOT / 'docs/native-port/data/render-seam.csv'
    rows = list(csv.DictReader(csv_path.open(encoding='utf-8-sig'))) if csv_path.exists() else []
    seam = {int(r['address'], 16) for r in rows if r['kind'] == 'seam'}
    uncovered = [e for e in external_calls if int(e['caller'], 16) not in seam]
    paths = [Path(__file__), ROOT / '.cache/pvz-image.bin', ROOT / 'generated/default/pvz_funcs.h',
             ROOT / 'docs/native-port/data/xbox-function-classes.csv', ROOT / 'src/native/render_seam_trace.cpp',
             ROOT / 'src/native/render_seam_trace.h', ROOT / 'CMakeLists.txt']
    if csv_path.exists():
        paths.append(csv_path)
    result = dict(schema=1, inputs={v.relative_to(ROOT).as_posix(): sha(v) for v in paths},
                  xdk_intervals=[['822AD2B0', '822C9CA0'], ['82617A38', '82617CB8']], xdk_draw_wrappers=['826156D0'],
                  operations_count=len(rows), seam_operations=len(seam), adapters=len(rows)-len(seam),
                  xdk_targets={f'{v:08X}': x.callers[v] for v in sorted(xdk) if x.callers[v]},
                  direct_game_sexy_calls=app_calls, external_calls=external_calls, uncovered=uncovered,
                  operations={r['address'][2:]: dict(callers=x.callers[int(r['address'],16)], calls=x.edges[int(r['address'],16)]) for r in rows})
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(output=str(a.output), inputs=result['inputs'], seam_operations=len(rows), direct_calls=len(app_calls), uncovered=len(uncovered))))
    if not rows:
        for v in sorted({int(e['caller'], 16) for e in app_calls}):
            print(f'{v:08X}', ', '.join(sorted({e['target'] for e in x.edges[v] if int(e['target'],16) in xdk})))
    if a.check:
        source = (ROOT / 'src/native/render_seam_trace.cpp').read_text()
        hooks = {int(v, 16) for v in re.findall(r'^SEAM\(([0-9A-F]{8})\)', source, re.M)}
        hooks.update([0x8249C4E0, 0x824BEE48, 0x824BF168])
        xdk_hooks = {v for v in re.findall(r'^XDK\(([0-9A-F]{8})\)', source, re.M)} | {'822B2138'}
        targets = {e['target'] for e in external_calls}
        errors = []
        if not rows or uncovered:
            errors.append('uncovered direct XDK callers')
        if len({r['address'] for r in rows}) != len(rows):
            errors.append('duplicate addresses')
        if hooks != seam:
            errors.append('CSV/runtime seam hooks differ')
        if not targets <= xdk_hooks:
            errors.append('XDK endpoints lack runtime counters')
        if any(r['confidence'] != 'verified' and not r['unknown'].strip() for r in rows):
            errors.append('unverified ABI without explicit unknowns')
        if any(int(r['address'],16) not in x.regions for r in rows):
            errors.append('address is not a T11 function start')
        if hashlib.sha256(x.raw).hexdigest() != '27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea':
            errors.append('unsupported Xbox image')
        if errors:
            raise SystemExit('; '.join(errors))


if __name__ == '__main__':
    main()
