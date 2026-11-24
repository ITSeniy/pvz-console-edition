"""T24: structural Xbox <-> Android name propagation from frozen seeds.

Inputs: Namer's read-only Xbox/Android images, T01+T01b named map (150 seeds +
low vtable candidates), and docs/native-port/data/xbox-function-classes.csv
(1,643 game/sexy H/M class assignments).

Method:
1. Extract conservative reachable-code features once for all 20,999 Xbox PPC
   functions and all 13,002 defined Android ARM/Thumb functions: direct calls,
   nontrivial semantic integers/pairs, IEEE-754 float32/float64 constants/pairs,
   and reachable-code string literals (preserving lis registers across mr/ALU).
2. Iteratively pair unresolved Xbox <-> Android functions using six independent
   signal families:
   - vtable: unambiguous vtable alignment computed without string scoring
   - callers: identical ordinal or equal-length LCS gap in an already-named caller
     (or shared matched caller once pinned by another signal family)
   - callees: >= 3 distinct already-named callees, == 2 in identical order, or
     1 matching base/rare callee for vtable candidates
   - strings: shared unique (>= 8 chars) or rare/multiple (>= 2) strings
   - constants: globally unique nontrivial int/float or ordered pair
   - class: intrinsic Xbox class match (entry-r3-vtable-store / field-signature)
3. Enforce hard sanity filters (return-kind, deleting-dtor, disjoint strings,
   Xbox-only unmatched classes, RTTI class compatibility, 1-to-1 bijection).
4. Assign confidence:
   - high: >= 3 independent signal families, or unique >=8-char string + >=1 other
   - medium: >= 2 independent signal families
   - low: 1 signal family or ambiguity (exported only to xbox-name-hints.csv).
"""

from __future__ import annotations

from collections import Counter, defaultdict
import csv
import math
from pathlib import Path
import re
import struct

from capstone import Cs, CS_ARCH_ARM, CS_ARCH_PPC, CS_MODE_ARM, CS_MODE_BIG_ENDIAN, CS_MODE_THUMB, CS_MODE_32
from confirm_xbox_vtables import TRIVIAL

BASE = 0x82000000
RUNTIME_PREFIXES = ('__aeabi', '__gnu', '__cxa', '_Unwind')
TRIVIAL_FLOATS = {0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 2.0, -2.0}
INTRINSIC_CLASS_EVIDENCE = {'entry-r3-vtable-store', 'unique-field-signature'}

# PPC X-form XO codes that write RA rather than RD.
PPC_X_WRITES_RA = {
    24, 26, 28, 60, 124, 284, 316, 412, 444, 476, 536, 792, 824, 922, 954,
}
# PPC X-form XO codes that do not write a GPR (compares, stores).
PPC_X_NO_GPR_WRITE = {0, 32, 151, 215, 407, 535, 663, 727}
# PPC D-form opcodes that do not write RT/RD (compares, stores).
PPC_D_NO_GPR_WRITE = {10, 11, 36, 38, 44, 52, 54}
# PPC D-form update opcodes that write both RD and RA.
PPC_D_UPDATES_RA = {33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55}
# PPC D/I-form opcodes that write RA (ori, oris, xori, andi., etc.).
PPC_WRITES_RA = {24, 25, 26, 27, 28, 29}


def collapse(seq):
    """Drop immediate consecutive repeats."""
    return [c for i, c in enumerate(seq) if not i or seq[i - 1] != c]


def split_class(name: str) -> str:
    """Return class/namespace prefix of a demangled symbol, or '' if global."""
    clean = name.removeprefix('non-virtual thunk to ').strip()
    head = clean.split('(', 1)[0]
    depth, cut = 0, -1
    for i, ch in enumerate(head):
        depth += (ch == '<') - (ch == '>')
        if depth == 0 and head.startswith('::', i):
            cut = i
    return head[:cut] if cut >= 0 else ''


def _printable_ascii(raw: bytes) -> str | None:
    if len(raw) < 4 or not all(32 <= c < 127 or c in (9, 10, 13) for c in raw):
        return None
    text = raw.decode('ascii')
    return text if re.search('[A-Za-z]', text) else None


def _nontrivial_float(kind: str, bits: int, value: float) -> tuple[str, int] | None:
    if not math.isfinite(value) or value in TRIVIAL_FLOATS:
        return None
    # Normalize -0.0 already excluded; canonicalize float key by (kind, bits).
    return (kind, bits)


def _reachable_ppc(data: bytes, address: int, cs: Cs):
    pending, seen = [address], {}
    end = address + len(data)
    while pending:
        p = pending.pop()
        if p in seen or not address <= p <= end - 4 or (p - address) % 4:
            continue
        ins = next(cs.disasm(data[p - address:p - address + 4], p, count=1), None)
        if ins is None:
            continue
        seen[p] = ins
        w = int.from_bytes(ins.bytes, 'big')
        op = w >> 26
        if op == 18:
            d = w & 0x3FFFFFC
            if d & 0x2000000:
                d -= 0x4000000
            target = d if w & 2 else p + d
            pending.append(p + 4 if w & 1 else target)
        elif op == 16:
            d = w & 0xFFFC
            if d & 0x8000:
                d -= 0x10000
            pending.extend([p + 4, d if w & 2 else p + d])
        elif op == 19 and ((w >> 1) & 1023) in (16, 528):
            if w & 1 or ((w >> 21) & 31) != 20:
                pending.append(p + 4)
        else:
            pending.append(p + 4)
    return [seen[p] for p in sorted(seen)]


def _reachable_arm(data: bytes, address: int, cs: Cs):
    pending, seen = [address], {}
    end = address + len(data)
    while pending:
        p = pending.pop()
        if p in seen or not address <= p < end or (p - address) % 2:
            continue
        ins = next(cs.disasm(data[p - address:p - address + 4], p, count=1), None)
        if ins is None or p + ins.size > end:
            continue
        seen[p] = ins
        mn, operand = ins.mnemonic.removesuffix('.w'), ins.op_str
        nxt = p + ins.size
        if mn in ('tbb', 'tbh') or (mn in ('pop', 'ldm', 'ldmia') and 'pc' in operand):
            continue
        if mn == 'bx':
            continue
        if mn in ('bl', 'blx'):
            pending.append(nxt)
        elif mn == 'b':
            if operand.startswith('#'):
                pending.append(int(operand[1:], 0))
        elif mn in ('cbz', 'cbnz') or (mn.startswith('b') and operand.startswith('#')):
            pending.extend([nxt, int(operand.rsplit('#', 1)[-1], 0)])
        elif 'pc' in operand.split(',')[0] and mn.startswith(('mov', 'ldr', 'add')):
            continue
        else:
            pending.append(nxt)
    return [seen[p] for p in sorted(seen)]


def extract_xbox_features(namer, address: int, cs_ppc: Cs) -> dict:
    """Extract calls, integers, floats, and strings from reachable PPC code."""
    size = namer.x.size(address)
    code = namer.x.data[address - BASE:address - BASE + size]
    insns = _reachable_ppc(code, address, cs_ppc)
    constants = defaultdict(list)
    roles = defaultdict(lambda: defaultdict(list))
    floats = defaultdict(list)
    strings = set()
    calls = []
    hi: dict[int, int] = {}
    prev_addr = None
    data = namer.x.data
    data_len = len(data)

    for ins in insns:
        if prev_addr is not None and ins.address != prev_addr + 4:
            hi.clear()
        prev_addr = ins.address
        w = int.from_bytes(ins.bytes, 'big')
        op = w >> 26
        rd = (w >> 21) & 31
        ra = (w >> 16) & 31
        imm = w & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm

        # Direct call extraction.
        if op == 18 and w & 3 == 1:
            d = w & 0x3FFFFFC
            if d & 0x2000000:
                d -= 0x4000000
            target = (d if w & 2 else ins.address + d)
            if not 0x825FC800 <= target < 0x825FD000 and target in namer.x.fset and target != address:
                calls.append((ins.address, target))

        # Integer literals/compares (same rules as T01b).
        val, role = None, None
        if (op == 14 and ra == 0 and rd != 1) or op in (10, 11):
            val = simm if op != 10 else imm
            role = 'literal' if op == 14 else 'compare'
        if val is not None and val not in TRIVIAL and -0x8000 <= val <= 0xFFFF:
            constants[val].append(ins.address)
            roles[val][role].append(ins.address)

        # Register tracking for strings and float loads.
        prev = dict(hi)
        if op in (16, 18, 19):
            hi.clear()
            continue
        if op in PPC_D_NO_GPR_WRITE:
            pass
        elif op in PPC_D_UPDATES_RA:
            hi.pop(rd, None)
            hi.pop(ra, None)
        elif op in PPC_WRITES_RA:
            hi.pop(ra, None)
        elif op == 31:
            xo = (w >> 1) & 1023
            if xo in PPC_X_NO_GPR_WRITE:
                pass
            elif xo in PPC_X_WRITES_RA:
                hi.pop(ra, None)
            else:
                hi.pop(rd, None)
        else:
            hi.pop(rd, None)

        if op == 15 and ra == 0:
            hi[rd] = (imm << 16) & 0xFFFFFFFF
        elif op == 14 and ra != 0 and ra in prev:
            target_addr = (prev[ra] + simm) & 0xFFFFFFFF
            hi[rd] = target_addr
            s = namer.x.string_at(target_addr)
            if s:
                strings.add(s)
        elif op == 24 and rd in prev:
            target_addr = (prev[rd] | imm) & 0xFFFFFFFF
            hi[ra] = target_addr
            s = namer.x.string_at(target_addr)
            if s:
                strings.add(s)
        elif op == 48 and ra != 0 and ra in prev:
            target_addr = (prev[ra] + simm) & 0xFFFFFFFF
            off = target_addr - BASE
            if 0 <= off <= data_len - 4:
                bits = struct.unpack_from('>I', data, off)[0]
                fval = struct.unpack('>f', struct.pack('>I', bits))[0]
                fkey = _nontrivial_float('f32', bits, fval)
                if fkey:
                    floats[fkey].append(ins.address)
        elif op == 50 and ra != 0 and ra in prev:
            target_addr = (prev[ra] + simm) & 0xFFFFFFFF
            off = target_addr - BASE
            if 0 <= off <= data_len - 8:
                bits = struct.unpack_from('>Q', data, off)[0]
                fval = struct.unpack('>d', struct.pack('>Q', bits))[0]
                fkey = _nontrivial_float('f64', bits, fval)
                if fkey:
                    floats[fkey].append(ins.address)

    return {
        'calls': calls,
        'constants': dict(constants),
        'roles': {c: dict(r) for c, r in roles.items()},
        'floats': dict(floats),
        'strings': strings,
    }


def extract_android_features(namer, address: int, cs_arm: Cs, cs_thumb: Cs) -> dict:
    """Extract calls, integers, floats, and strings from reachable ARM/Thumb code."""
    off = namer.a.off(address)
    code = namer.a.data[off:off + namer.a.size[address]]
    cs = cs_thumb if address in namer.a.thumb_addresses else cs_arm
    insns = _reachable_arm(code, address, cs)
    constants = defaultdict(list)
    roles = defaultdict(lambda: defaultdict(list))
    floats = defaultdict(list)
    strings = set()
    calls = []
    lits: dict[str, int] = {}
    reg_lo: dict[str, int] = {}
    prev_end = None
    data = namer.a.data
    text_a, text_end = namer.a.text['address'], namer.a.text['address'] + namer.a.text['size']
    ro_a, ro_end = namer.a.rodata['address'], namer.a.rodata['address'] + namer.a.rodata['size']

    for ins in insns:
        if prev_end is not None and ins.address != prev_end:
            lits.clear()
            reg_lo.clear()
        prev_end = ins.address + ins.size
        mn = ins.mnemonic.removesuffix('.w')
        ops = ins.op_str

        # Direct call extraction.
        if mn in ('bl', 'blx') and ops.startswith('#'):
            target = int(ops[1:], 0) & ~1
            name = namer.a.name(target) or ''
            if target != address and not name.startswith(RUNTIME_PREFIXES):
                calls.append((ins.address, target))

        # Integer literals/compares (same rules as T01b).
        val, role = None, None
        if mn in ('mov', 'movs', 'cmp', 'cmn') and '#' in ops:
            dest = ops.split(',')[0].strip()
            if dest not in ('sp', 'pc'):
                try:
                    val = int(ops.rsplit('#', 1)[1], 0)
                    role = 'compare' if mn in ('cmp', 'cmn') else 'literal'
                except ValueError:
                    val = None
        if val is not None and val not in TRIVIAL and -0x8000 <= val <= 0xFFFF:
            constants[val].append(ins.address)
            roles[val][role].append(ins.address)

        # Float extraction: vldr sD/dD, [pc, #imm] and vmov.f32 sD, #val and mov+movt float bits.
        if mn == 'vldr' and '[pc, #' in ops:
            lit = ((ins.address + 4) & ~3) + int(ops.split('#')[1].rstrip(']'), 0)
            if text_a <= lit < text_end:
                reg = ops.split(',')[0].strip()
                lo = namer.a.off(lit)
                if reg.startswith('s'):
                    bits = struct.unpack_from('<I', data, lo)[0]
                    fval = struct.unpack('<f', struct.pack('<I', bits))[0]
                    fkey = _nontrivial_float('f32', bits, fval)
                    if fkey:
                        floats[fkey].append(ins.address)
                elif reg.startswith('d') and lo + 8 <= len(data):
                    bits = struct.unpack_from('<Q', data, lo)[0]
                    fval = struct.unpack('<d', struct.pack('<Q', bits))[0]
                    fkey = _nontrivial_float('f64', bits, fval)
                    if fkey:
                        floats[fkey].append(ins.address)
        elif mn == 'vmov.f32' and '#' in ops:
            try:
                fval = float(ops.rsplit('#', 1)[1])
                bits = struct.unpack('<I', struct.pack('<f', fval))[0]
                fkey = _nontrivial_float('f32', bits, fval)
                if fkey:
                    floats[fkey].append(ins.address)
            except ValueError:
                pass

        # String PIC tracking & mov+movt float pair tracking.
        prev_lits = dict(lits)
        prev_lo = dict(reg_lo)
        _, writes = ins.regs_access()
        for reg in writes:
            rname = ins.reg_name(reg)
            lits.pop(rname, None)
            reg_lo.pop(rname, None)
        if mn.startswith(('b', 'cb')) or mn in ('pop', 'tbb', 'tbh'):
            lits.clear()
            reg_lo.clear()
        if mn in ('ldr', 'ldr.w') and '[pc, #' in ops:
            lit = ((ins.address + 4) & ~3) + int(ops.split('#')[1].rstrip(']'), 0)
            if text_a <= lit < text_end:
                lits[ops.split(',')[0].strip()] = struct.unpack_from('<I', data, namer.a.off(lit))[0]
        elif mn == 'add' and ops.endswith(', pc'):
            reg = ops.split(',')[0].strip()
            if reg in prev_lits:
                t = (prev_lits[reg] + ins.address + 4) & 0xFFFFFFFF
                if ro_a < t < ro_end and data[namer.a.off(t) - 1] == 0:
                    s = _printable_ascii(data[namer.a.off(t):namer.a.off(t) + 256].split(b'\0')[0])
                    if s:
                        strings.add(s)
        elif mn in ('mov', 'movs', 'movw') and '#' in ops:
            dest = ops.split(',')[0].strip()
            if dest not in ('sp', 'pc'):
                try:
                    reg_lo[dest] = int(ops.rsplit('#', 1)[1], 0) & 0xFFFF
                except ValueError:
                    pass
        elif mn == 'movt' and '#' in ops:
            dest = ops.split(',')[0].strip()
            if dest in prev_lo:
                try:
                    hi16 = int(ops.rsplit('#', 1)[1], 0) & 0xFFFF
                    if 0x3800 <= hi16 <= 0x4F80 or 0xB800 <= hi16 <= 0xCF80:
                        bits = (hi16 << 16) | prev_lo[dest]
                        fval = struct.unpack('<f', struct.pack('<I', bits))[0]
                        fkey = _nontrivial_float('f32', bits, fval)
                        if fkey:
                            floats[fkey].append(ins.address)
                except ValueError:
                    pass

    return {
        'calls': calls,
        'constants': dict(constants),
        'roles': {c: dict(r) for c, r in roles.items()},
        'floats': dict(floats),
        'strings': strings,
    }


def compute_intrinsic_xbox_classes(named: dict) -> dict[int, tuple[str, str, str]]:
    """Compute Xbox function classes from binary/layout inputs + frozen T01/T01b seeds.

    Reuses classify_xbox_functions helpers directly on immutable inputs so T24
    propagation and T11b class extension form an acyclic DAG with zero feedback.
    """
    import json
    import classify_xbox_functions as cf

    inputs = cf.Inputs()
    image = cf.Image(inputs)
    seed_names = {
        x: {
            'xbox_address': hex(x),
            'name': r['name'],
            'confidence': r['confidence'],
            'evidence': json.dumps({'signals': r.get('evidence', [])}),
        }
        for x, r in named.items()
        if r.get('confidence') in ('high', 'medium')
    }
    seed_features = {a: cf.seed_analyze(image, a) for a in image.funcs}
    t11_seeds = cf.classify(image, seed_features, seed_names)
    helper_targets = {
        cf.branch(cf.BASE + 4 * i, w)
        for i, w in enumerate(image.words)
        if image.funcs[0] <= cf.BASE + 4 * i < image.end and w >> 26 == 18 and w & 1
    }
    helpers = {a for a in helper_targets if cf.save_helper(image, a)}
    features = {a: cf.analyze(image, a, helpers) for a in image.funcs}
    layouts = inputs.csv('docs/native-port/data/xbox-layouts.csv')
    anchors = cf.classify(image, features, seed_names)
    for a, seed in t11_seeds.items():
        if seed['class'] != 'unknown':
            anchors[a] = seed
    libraries, _ = cf.library_regions(image, features, anchors, seed_names)
    classified, _ = cf.extend_classes(image, features, anchors, layouts, t11_seeds, libraries)
    return {
        a: (item['class'], item['confidence'], item['source'])
        for a, item in classified.items()
        if item['class'] != 'unknown'
    }


def _lcs_pairs(xc: list[int], ac: list[int], known: dict[int, int]) -> list[tuple[int, int]]:
    """Longest common subsequence of already-matched calls between xc and ac."""
    n, m = len(xc), len(ac)
    if not n or not m:
        return []
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        kx = known.get(xc[i])
        for j in range(m - 1, -1, -1):
            if kx is not None and kx == ac[j]:
                dp[i][j] = dp[i + 1][j + 1] + 1
            else:
                v1, v2 = dp[i + 1][j], dp[i][j + 1]
                dp[i][j] = v1 if v1 >= v2 else v2
    out, i, j = [], 0, 0
    while i < n and j < m:
        kx = known.get(xc[i])
        if kx is not None and kx == ac[j]:
            out.append((i, j))
            i, j = i + 1, j + 1
        elif dp[i + 1][j] >= dp[i][j + 1]:
            i += 1
        else:
            j += 1
    return out


def _classes_compatible(x_cls: str, a_cls: str, x_bases: dict, android_obj) -> bool:
    """Check whether Xbox class x_cls and Android class a_cls are compatible."""
    if not x_cls or x_cls in ('unknown', '<global>') or not a_cls:
        return True
    if x_cls == a_cls:
        return True
    x_anc = {b for b, _, _ in x_bases.get(x_cls, [])}
    if a_cls in x_anc:
        return True
    a_anc = {b for b, _ in android_obj.all_bases(a_cls)} if a_cls in android_obj.vtables else set()
    if x_cls in a_anc:
        return True
    return False


def propagate(namer, named: dict, class_csv: Path | None = None, rounds: int = 12, max_gap: int = 6) -> dict:
    """Run iterative structural propagation on top of frozen T01+T01b seeds."""
    namer.a.thumb_addresses = {
        s['value'] & ~1 for s in namer.a.syms if s['type'] == 2 and s['value'] & 1
    }
    x_classes = compute_intrinsic_xbox_classes(named)
    unmatched_xbox_classes = {
        c for c, _ in namer.x.vtables
    } - set(namer.a.vtables)

    # Precompute reachable-code features once with shared Capstone handles.
    cs_ppc = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    cs_arm = Cs(CS_ARCH_ARM, CS_MODE_ARM)
    cs_arm.detail = True
    cs_thumb = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
    cs_thumb.detail = True
    xf = {x: extract_xbox_features(namer, x, cs_ppc) for x in namer.x.funcs}
    af = {a: extract_android_features(namer, a, cs_arm, cs_thumb) for a in sorted(namer.a.size)}

    # Global uniqueness indices across all 20,999 PPC and 13,002 ARM functions.
    xu_int, au_int = defaultdict(set), defaultdict(set)
    xu_flt, au_flt = defaultdict(set), defaultdict(set)
    xu_str, au_str = defaultdict(set), defaultdict(set)
    for x, feat in xf.items():
        for c in feat['constants']:
            xu_int[c].add(x)
        for flt in feat['floats']:
            xu_flt[flt].add(x)
        for s in feat['strings']:
            xu_str[s].add(x)
    for a, feat in af.items():
        for c in feat['constants']:
            au_int[c].add(a)
        for flt in feat['floats']:
            au_flt[flt].add(a)
        for s in feat['strings']:
            au_str[s].add(a)

    # Reverse index: Android callee -> Android callers (only defined named functions).
    a_callers_of = defaultdict(set)
    x_callers_of = defaultdict(set)
    x_collapsed = {x: collapse([t for _, t in xf[x]['calls']]) for x in xf}
    a_collapsed = {a: collapse([t for _, t in af[a]['calls']]) for a in af}
    for x, xc in x_collapsed.items():
        for t in xc:
            x_callers_of[t].add(x)
    for a, ac in a_collapsed.items():
        if namer.a.name(a):
            for t in ac:
                a_callers_of[t].add(a)

    # Frozen T01+T01b seeds (high/medium, unambiguous).
    known: dict[int, int] = {}
    used_a: dict[int, int] = {}
    for x, row in named.items():
        if row['confidence'] in ('high', 'medium') and 'aliases' not in row and row.get('android'):
            a = int(row['android'], 16)
            if a in af and a not in used_a:
                known[x] = a
                used_a[a] = x

    # Unambiguous low vtable candidates (excluding vtable-synth and aliases).
    low_vtable: dict[int, tuple[int, str, bool]] = {}
    for x, row in named.items():
        if x in known or row['confidence'] != 'low' or 'aliases' in row:
            continue
        if row['method'] != 'vtable' or not row.get('android'):
            continue
        a = int(row['android'], 16)
        if a not in af or not namer.a.name(a):
            continue
        ind = namer.independent_vtables.get(x)
        no_str_agrees = bool(
            ind and ind['method'] == 'vtable' and not ind.get('aliases') and ind['name'] == row['name']
        )
        low_vtable[x] = (a, row['name'], no_str_agrees)

    # Precompute Android deleting/base dtor lookup and Xbox deleting dtor flag.
    x_del_dtor = {x: namer.x.deleting_dtor(x) for x in namer.x.funcs}
    x_kind = {x: namer.x.kind(x) for x in namer.x.funcs}
    a_kind = {a: namer.a.kind(a) for a in af}

    # Helper: sanity filter for candidate (x, a).
    def passes_sanity(x: int, a: int, is_vtable: bool = False) -> bool:
        if x >= 0x825B0000 or a not in af:
            return False
        a_name = namer.a.name(a)
        if not a_name:
            return False
        # Return kind / empty-body check.
        kx, ka = x_kind[x], a_kind[a]
        xs, as_ = namer.x.size(x), namer.a.size.get(a, 0)
        if kx.startswith('ret') and ka.startswith('ret') and kx != ka:
            return False
        if (kx.startswith('ret') or xs <= 16) and as_ > 40:
            return False
        if (ka.startswith('ret') or as_ <= 6) and xs > 64:
            return False
        # Destructor consistency.
        if x_del_dtor[x] and '~' not in a_name:
            return False
        if '~' in a_name and xs <= 16 and not xf[x]['calls']:
            return False
        # String contradiction / FMOD-vs-DUMB block.
        x_strs, a_strs = xf[x]['strings'], af[a]['strings']
        if a_name.startswith('dumb_') and any('FMOD' in s for s in x_strs):
            return False
        x_strs5 = {s for s in x_strs if len(s) >= 5}
        a_strs5 = {s for s in a_strs if len(s) >= 5}
        if x_strs5 and a_strs5 and not (x_strs5 & a_strs5):
            return False
        # Class compatibility & Xbox-only class block.
        x_cls, x_cconf, _ = x_classes.get(x, ('unknown', 'unknown', 'none'))
        if x_cconf in ('high', 'medium') and x_cls in unmatched_xbox_classes:
            return False
        a_cls = split_class(a_name)
        if x_cconf in ('high', 'medium') and x_cls not in ('unknown', '<global>') and a_cls:
            if not _classes_compatible(x_cls, a_cls, namer.x.bases, namer.a):
                return False
        return True

    # Helper: compute independent signal families for (x, a) given current `known`.
    def evaluate_pair(
        x: int,
        a: int,
        caller_hits: list[dict],
        shared_callers: list[int],
        known_map: dict[int, int],
    ) -> dict:
        a_name = namer.a.name(a)
        signals = []
        families = set()

        # 1. vtable family (without string scoring, non-synth, no aliases).
        vt = low_vtable.get(x)
        has_vt = bool(vt and vt[0] == a and vt[2])
        if has_vt:
            families.add('vtable')
            signals.append({'kind': 'vtable-without-string-scoring', 'contexts': named[x]['contexts']})

        # 2. callers family:
        #    - aligned ordinal / equal-length inner LCS gap in a matched caller, OR
        #    - >= 1 matched caller calling both x and a when (x, a) is already pinned by vtable,
        #      unique constant/string, or >= 2 named callees (computed after those families).
        if caller_hits:
            families.add('callers')
            signals.append({
                'kind': 'aligned-caller-sequence',
                'distinct_callers': len({h['caller_xbox'] for h in caller_hits}),
                'callers': caller_hits[:6],
            })

        # 3. callees family:
        #    - >= 3 distinct already-named callees (branch-order tolerant), OR
        #    - == 2 distinct already-named callees in identical relative order, OR
        #    - for vtable candidates: 1 known callee whose method name matches (e.g. Base::Update)
        #      or that is globally rare (<= 4 callers on each binary).
        known_a_set = set(known_map.values())
        xc_known = list(dict.fromkeys(
            known_map[t] for t in x_collapsed[x] if t in known_map and t != x
        ))
        ac_known = list(dict.fromkeys(
            t for t in a_collapsed[a] if t in known_a_set and t != a
        ))
        common_callees = set(xc_known) & set(ac_known)
        a_method = a_name.split('(', 1)[0].rsplit('::', 1)[-1]
        if len(common_callees) >= 3:
            x_ord = [t for t in xc_known if t in common_callees]
            a_ord = [t for t in ac_known if t in common_callees]
            families.add('callees')
            signals.append({
                'kind': 'ordered-named-callees' if x_ord == a_ord else 'shared-named-callees',
                'count': len(common_callees),
                'exact': xc_known == ac_known,
                'android': [hex(t) for t in x_ord[:8]],
            })
        elif len(common_callees) == 2:
            x_ord = [t for t in xc_known if t in common_callees]
            a_ord = [t for t in ac_known if t in common_callees]
            if x_ord == a_ord:
                families.add('callees')
                signals.append({
                    'kind': 'ordered-named-callees',
                    'count': 2,
                    'exact': xc_known == ac_known,
                    'android': [hex(t) for t in x_ord],
                })
        elif has_vt and len(common_callees) == 1:
            t_a = next(iter(common_callees))
            t_name = namer.a.name(t_a) or ''
            t_method = t_name.split('(', 1)[0].rsplit('::', 1)[-1]
            t_x = next(k for k in x_collapsed[x] if known_map.get(k) == t_a)
            is_base_call = (t_method == a_method) and not a_method.startswith('~')
            is_rare = len(x_callers_of[t_x]) <= 4 and len(a_callers_of[t_a]) <= 4
            if is_base_call or is_rare:
                families.add('callees')
                signals.append({
                    'kind': 'vtable-base-or-rare-callee' if is_base_call else 'vtable-rare-callee',
                    'callee': t_name,
                    'android': hex(t_a),
                })

        # 4. strings family (unique >=8 or >=2 shared or rare >=6).
        shared_strs = sorted(xf[x]['strings'] & af[a]['strings'])
        unique_8 = [s for s in shared_strs if len(s.strip()) >= 8 and xu_str[s] == {x} and au_str[s] == {a}]
        rare_6 = [s for s in shared_strs if len(s.strip()) >= 6 and len(xu_str[s]) <= 4 and len(au_str[s]) <= 4]
        if unique_8:
            families.add('strings')
            signals.append({'kind': 'unique-reachable-strings', 'strings': unique_8})
        elif len(shared_strs) >= 2 or rare_6:
            families.add('strings')
            signals.append({'kind': 'shared-reachable-strings', 'strings': shared_strs[:8]})

        # 5. constants family (unique int / ordered int pair / unique float / ordered float pair).
        x_consts, a_consts = xf[x]['constants'], af[a]['constants']
        unique_ints = sorted(c for c in x_consts.keys() & a_consts.keys() if xu_int[c] == {x} and au_int[c] == {a})
        const_signal = None
        if unique_ints:
            const_signal = {
                'kind': 'unique-semantic-integers',
                'values': unique_ints,
            }
        else:
            common_ints = sorted(x_consts.keys() & a_consts.keys())
            for i, c in enumerate(common_ints):
                for d in common_ints[i + 1:]:
                    if xu_int[c] & xu_int[d] != {x} or au_int[c] & au_int[d] != {a}:
                        continue
                    for cr in sorted(xf[x]['roles'][c].keys() & af[a]['roles'][c].keys()):
                        for dr in sorted(xf[x]['roles'][d].keys() & af[a]['roles'][d].keys()):
                            xp = [min(xf[x]['roles'][c][cr]), min(xf[x]['roles'][d][dr])]
                            ap = [min(af[a]['roles'][c][cr]), min(af[a]['roles'][d][dr])]
                            if (xp[0] < xp[1]) == (ap[0] < ap[1]):
                                const_signal = {
                                    'kind': 'unique-semantic-integer-pair',
                                    'values': [c, d],
                                    'roles': [cr, dr],
                                }
                                break
                        if const_signal:
                            break
                    if const_signal:
                        break
                if const_signal:
                    break
        if const_signal is None:
            x_flts, a_flts = xf[x]['floats'], af[a]['floats']
            unique_flts = sorted(f for f in x_flts.keys() & a_flts.keys() if xu_flt[f] == {x} and au_flt[f] == {a})
            if unique_flts:
                const_signal = {
                    'kind': 'unique-semantic-floats',
                    'values': [f'{k}:{hex(b)}' for k, b in unique_flts],
                }
            else:
                common_flts = sorted(x_flts.keys() & a_flts.keys())
                for i, f1 in enumerate(common_flts):
                    for f2 in common_flts[i + 1:]:
                        if xu_flt[f1] & xu_flt[f2] != {x} or au_flt[f1] & au_flt[f2] != {a}:
                            continue
                        if (min(x_flts[f1]) < min(x_flts[f2])) == (min(a_flts[f1]) < min(a_flts[f2])):
                            const_signal = {
                                'kind': 'unique-semantic-float-pair',
                                'values': [f'{k}:{hex(b)}' for k, b in (f1, f2)],
                            }
                            break
                    if const_signal:
                        break
        if const_signal:
            families.add('constants')
            signals.append(const_signal)

        # 6. class family: intrinsic Xbox body evidence matching Android class exactly,
        # only when vtable is not already claimed for this pair (so no double counting).
        x_cls, x_cconf, x_cev = x_classes.get(x, ('unknown', 'unknown', 'none'))
        a_cls = split_class(a_name)
        if (
            not has_vt
            and x_cconf in ('high', 'medium')
            and x_cls not in ('unknown', '<global>')
            and x_cev in INTRINSIC_CLASS_EVIDENCE
            and a_cls == x_cls
        ):
            families.add('class')
            signals.append({
                'kind': 'intrinsic-xbox-class-match',
                'class': x_cls,
                'xbox_evidence_kind': x_cev,
            })

        # Deferred callers check for pinned pairs (vtable, constants, strings, callees).
        if 'callers' not in families and len(shared_callers) >= 1 and (
            has_vt or ('constants' in families) or ('strings' in families) or ('callees' in families)
        ):
            families.add('callers')
            signals.append({
                'kind': 'shared-matched-callers',
                'distinct_callers': len(shared_callers),
                'callers': [{'caller_xbox': hex(cx), 'caller_name': namer.a.name(known_map[cx])}
                            for cx in shared_callers[:6]],
            })

        return {
            'x': x,
            'a': a,
            'name': a_name,
            'families': sorted(families),
            'signals': signals,
            'unique_8': bool(unique_8),
        }

    # Iterative propagation loop.
    propagated = {}
    low_hints = {}

    for rnd in range(1, rounds + 1):
        # Gather candidate pairs for this round.
        caller_witnesses: dict[tuple[int, int], list[dict]] = defaultdict(list)
        candidates: set[tuple[int, int]] = set()

        # Source A: low vtable candidates.
        for x, (a, _, _) in low_vtable.items():
            if x not in known and a not in used_a:
                candidates.add((x, a))

        # Source B: caller call-sequence alignment & shared callers from all currently known pairs.
        known_a_set = set(known.values())
        for cx, ca in known.items():
            xc, ac = x_collapsed[cx], a_collapsed[ca]
            if not xc or not ac:
                continue
            anchors = _lcs_pairs(xc, ac, known)
            if not anchors:
                continue
            anchor_xs = {i for i, _ in anchors}
            anchor_as = {j for _, j in anchors}

            # Ordinal alignment when total collapsed lengths match and no conflicting known calls.
            if len(xc) == len(ac) and not (
                any(i not in anchor_xs and xc[i] in known for i in range(len(xc)))
                or any(j not in anchor_as and ac[j] in known_a_set for j in range(len(ac)))
            ):
                for idx, (xt, at) in enumerate(zip(xc, ac)):
                    if xt not in known and at not in used_a and namer.a.name(at) and xt != cx and at != ca:
                        pair = (xt, at)
                        candidates.add(pair)
                        caller_witnesses[pair].append({
                            'caller_xbox': hex(cx),
                            'caller_android': hex(ca),
                            'caller_name': namer.a.name(ca),
                            'mode': 'ordinal',
                            'ordinal': idx,
                            'call_count': len(xc),
                            'anchors': len(anchors),
                        })

            # Equal-length inner gaps (or boundary gaps with >=2 anchors) free of known calls.
            bounds = [(-1, -1)] + anchors + [(len(xc), len(ac))]
            for (i0, j0), (i1, j1) in zip(bounds, bounds[1:]):
                gap_len = i1 - i0 - 1
                if gap_len != j1 - j0 - 1 or not 1 <= gap_len <= max_gap:
                    continue
                inner = i0 >= 0 and i1 < len(xc)
                if not inner and len(anchors) < 2:
                    continue
                if len(xc) == len(ac) and i0 == j0:
                    continue
                if any(xc[i0 + k] in known or ac[j0 + k] in known_a_set for k in range(1, gap_len + 1)):
                    continue
                for k in range(1, gap_len + 1):
                    xt, at = xc[i0 + k], ac[j0 + k]
                    if xt not in known and at not in used_a and namer.a.name(at) and xt != cx and at != ca:
                        pair = (xt, at)
                        candidates.add(pair)
                        caller_witnesses[pair].append({
                            'caller_xbox': hex(cx),
                            'caller_android': hex(ca),
                            'caller_name': namer.a.name(ca),
                            'mode': 'gap',
                            'gap_len': gap_len,
                            'offset': k - 1,
                            'inner': inner,
                        })

        # Source B2: shared matched callers ONLY for low_vtable candidates (already slot-aligned).
        for x, (va, _, _) in low_vtable.items():
            if x in known or va in used_a:
                continue
            for cx in x_callers_of[x]:
                if cx in known and cx != x and va in a_callers_of[known[cx]]:
                    candidates.add((x, va))
                    break

        # Source C: callee-proposed candidates (>= 2 distinct known callees anywhere in order).
        for x in namer.x.funcs:
            if x in known:
                continue
            xc_known = list(dict.fromkeys(known[t] for t in x_collapsed[x] if t in known and t != x))
            if len(xc_known) < 2:
                continue
            counts_a = Counter()
            for at in xc_known:
                for ca in a_callers_of[at]:
                    if ca not in used_a and ca != at:
                        counts_a[ca] += 1
            for ca, cnt in counts_a.items():
                if cnt >= 2:
                    candidates.add((x, ca))

        # Source D: unique-string (>=8) or unique-float/unique-int proposals outside vtable.
        for s, xs_set in xu_str.items():
            if len(s.strip()) >= 8 and len(xs_set) == 1:
                as_set = au_str.get(s)
                if as_set and len(as_set) == 1:
                    x, a = next(iter(xs_set)), next(iter(as_set))
                    if x not in known and a not in used_a and namer.a.name(a):
                        candidates.add((x, a))
        for flt, xs_set in xu_flt.items():
            if len(xs_set) == 1:
                as_set = au_flt.get(flt)
                if as_set and len(as_set) == 1:
                    x, a = next(iter(xs_set)), next(iter(as_set))
                    if x not in known and a not in used_a and namer.a.name(a):
                        candidates.add((x, a))
        for iv, xs_set in xu_int.items():
            if len(xs_set) == 1:
                as_set = au_int.get(iv)
                if as_set and len(as_set) == 1:
                    x, a = next(iter(xs_set)), next(iter(as_set))
                    if x not in known and a not in used_a and namer.a.name(a):
                        candidates.add((x, a))

        # Score every candidate that passes hard sanity filters.
        by_x = defaultdict(list)
        by_a = defaultdict(list)
        for x, a in sorted(candidates):
            if x in known or a in used_a:
                continue
            is_vt = bool(x in low_vtable and low_vtable[x][0] == a)
            if not passes_sanity(x, a, is_vtable=is_vt):
                continue
            shared_callers = sorted(
                cx for cx in x_callers_of[x]
                if cx in known and cx != x and known[cx] in a_callers_of[a] and known[cx] != a
            )
            res = evaluate_pair(x, a, caller_witnesses.get((x, a), []), shared_callers, known)
            if not res['families']:
                continue
            by_x[x].append(res)
            by_a[a].append(res)

        # Accept unambiguous >=2-family pairs in this round.
        accepted_this_round = []
        for x, opts in sorted(by_x.items()):
            strong = [o for o in opts if len(o['families']) >= 2]
            if len(strong) != 1:
                continue
            winner = strong[0]
            a = winner['a']
            competing_x = [o for o in by_a[a] if len(o['families']) >= 2]
            if len(competing_x) != 1:
                continue
            accepted_this_round.append(winner)

        if not accepted_this_round:
            break

        for w in accepted_this_round:
            x, a = w['x'], w['a']
            fams = set(w['families'])
            # High confidence policy:
            # - >= 3 independent signal families, OR
            # - unique >=8-char string + another independent family (like T01/T01b).
            is_high = len(fams) >= 3 or (w['unique_8'] and len(fams) >= 2)
            conf = 'high' if is_high else 'medium'
            method = 'vtable' if (x in low_vtable and low_vtable[x][0] == a) else 'propagated'
            known[x] = a
            used_a[a] = x
            propagated[x] = {
                'name': w['name'],
                'method': method,
                'confidence': conf,
                'android': hex(a),
                'round': rnd,
                'families': w['families'],
                'evidence': w['signals'],
            }

    # Final refresh of newly propagated entries so earlier-round pairs inherit
    # any newly unlocked callee/caller families from later rounds.
    for x, prow in list(propagated.items()):
        a = int(prow['android'], 16)
        shared_callers = sorted(
            cx for cx in x_callers_of[x]
            if cx in known and cx != x and known[cx] in a_callers_of[a] and known[cx] != a
        )
        refreshed = evaluate_pair(x, a, [], shared_callers, known)
        merged_fams = sorted(set(prow['families']) | set(refreshed['families']))
        existing_kinds = {s.get('kind') for s in prow['evidence']}
        for sig in refreshed['signals']:
            if sig.get('kind') not in existing_kinds:
                prow['evidence'].append(sig)
                existing_kinds.add(sig.get('kind'))
        prow['families'] = merged_fams
        if len(merged_fams) >= 3 or (refreshed['unique_8'] and len(merged_fams) >= 2):
            prow['confidence'] = 'high'

    # Record remaining 1-family / ambiguous candidates from final by_x as low hints.
    for x, opts in sorted(by_x.items()):
        if x in known:
            continue
        best = max(opts, key=lambda o: (len(o['families']), len(o['signals'])))
        low_hints[x] = {
            'name': best['name'],
            'method': 'vtable' if x in low_vtable and low_vtable[x][0] == best['a'] else 'structural-hint',
            'confidence': 'low',
            'android': hex(best['a']),
            'families': best['families'],
            'evidence': best['signals'],
            'ambiguous': len(opts) > 1 or len(by_a[best['a']]) > 1,
        }

    return {
        'propagated': propagated,
        'low_hints': low_hints,
        'rounds_run': rnd,
        'total_known': len(known),
        'x_strings': {x: xf[x]['strings'] for x in xf},
        'a_strings': {a: af[a]['strings'] for a in af},
    }


def self_test() -> None:
    """Verify helper invariants without reading external binaries."""
    assert collapse([1, 1, 2, 3, 3, 2]) == [1, 2, 3, 2]
    assert _lcs_pairs([10, 20, 30, 40], [100, 999, 200, 400], {10: 100, 20: 200, 40: 400}) == [
        (0, 0), (1, 2), (3, 3),
    ]
    assert _nontrivial_float('f32', 0x3F800000, 1.0) is None
    assert _nontrivial_float('f32', 0x42340000, 45.0) == ('f32', 0x42340000)
    assert split_class('Board::Update()') == 'Board'
    assert split_class('TodAnimateCurve(int)') == ''
    mock_a = type('MockA', (), {'vtables': {}})()
    assert _classes_compatible('Board', 'Board', {}, mock_a)
    assert not _classes_compatible('Board', 'Zombie', {}, mock_a)
    print('propagate_xbox_names self-test passed (8/8 checks)')
