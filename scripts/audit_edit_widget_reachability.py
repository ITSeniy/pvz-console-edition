"""Inventory direct callers and image references of Xbox EditWidget, without running it.

Run from the project root: python -I scripts/audit_edit_widget_reachability.py
The result distinguishes .pdata records from callable pointers. Absence of static
references is not proof that a computed indirect call cannot construct the widget.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import struct


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sections(image):
    if image[:2] != b'MZ':
        raise ValueError('Expected the decoded Xbox PE image')
    pe = struct.unpack_from('<I', image, 0x3C)[0]
    if image[pe:pe + 4] != b'PE\0\0':
        raise ValueError('Missing PE signature')
    count = struct.unpack_from('<H', image, pe + 6)[0]
    optional_size = struct.unpack_from('<H', image, pe + 20)[0]
    optional = pe + 24
    if struct.unpack_from('<H', image, optional)[0] != 0x10B:
        raise ValueError('Expected PE32 optional header')
    base = struct.unpack_from('<I', image, optional + 28)[0]
    result = []
    table = optional + optional_size
    for index in range(count):
        offset = table + index * 40
        name = image[offset:offset + 8].split(b'\0', 1)[0].decode('ascii')
        size, address = struct.unpack_from('<II', image, offset + 8)
        result.append({'name': name, 'start': base + address, 'end': base + address + size})
    return base, result


def materialized_constants(body, targets):
    """Conservatively follow ordinary immediate address formation in one body."""
    registers = {}
    found = []
    for line in body.splitlines():
        if line.startswith('loc_'):
            registers.clear()
        text = line.strip()
        if not text.startswith('// '):
            continue
        instruction = text[3:]
        pieces = instruction.split(None, 1)
        op = pieces[0] if pieces else ''
        args = pieces[1].split(',') if len(pieces) == 2 else []
        value = None
        destination = None
        try:
            if op in ('li', 'lis') and len(args) == 2:
                destination = args[0]
                value = int(args[1], 0) << (16 if op == 'lis' else 0)
            elif op in ('addi', 'addis', 'ori', 'oris') and len(args) == 3:
                destination, source = args[:2]
                base = 0 if source == 'r0' and op.startswith('add') else registers.get(source)
                immediate = int(args[2], 0) << (16 if op in ('addis', 'oris') else 0)
                if base is not None:
                    value = base + immediate if op.startswith('add') else base | immediate
            elif op == 'mr' and len(args) == 2:
                destination = args[0]
                value = registers.get(args[1])
            elif op.startswith('b') or op in ('mtctr', 'mtlr', 'mtxer'):
                registers.clear()
                continue
            elif not op.startswith(('st', 'cmp')) and args and re.fullmatch(r'r\d+', args[0]):
                destination = args[0]
        except ValueError:
            value = None
        if destination is not None:
            if value is None:
                registers.pop(destination, None)
            else:
                value &= 0xFFFFFFFF
                registers[destination] = value
                if value in targets:
                    found.append({'value': f'0x{value:08X}', 'instruction': instruction})
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, default=Path('.cache/pvz-image.bin'))
    parser.add_argument('--output', type=Path,
                        default=Path('research/native-port/b018-reachability.json'))
    args = parser.parse_args()
    inventory = Path('docs/native-port/data/native-replacements.csv')
    with inventory.open(encoding='utf-8-sig', newline='') as stream:
        members = [row for row in csv.DictReader(stream) if row['batch'] == 'b018']
    if len(members) != 27:
        raise ValueError('Expected the accepted 27-function B018 inventory')
    addresses = {row['address'][2:] for row in members}
    constructor = '824AF900'  # Xbox stores EditWidget's vtable 820654B4 in this body.
    direct = {address: set() for address in addresses}
    definitions = {}
    hashes = {}
    materializations = []
    for path in sorted(Path('generated/default').glob('pvz_recomp.*.cpp')):
        text = path.read_text(encoding='utf-8')
        hashes[path.as_posix()] = digest(path)
        chunks = re.split(r'DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)\s*\{', text)
        for index in range(1, len(chunks), 2):
            caller, body = chunks[index:index + 2]
            if caller in addresses:
                definitions[caller] = path.as_posix()
            targets = set(re.findall(r'(?<!__imp__)sub_([0-9A-F]{8})\(ctx, base\)', body))
            for target in targets & addresses:
                direct[target].add(caller)
            for item in materialized_constants(body, {int(constructor, 16), 0x820654B4, 0x8206547C}):
                materializations.append({'function': '0x' + caller, 'file': path.as_posix(), **item})
    if set(definitions) != addresses:
        raise ValueError('The generated corpus does not define every B018 member')
    image = args.image.read_bytes()
    image_base, image_sections = sections(image)
    references = []
    pattern = int(constructor, 16).to_bytes(4, 'big')
    offset = 0
    while True:
        offset = image.find(pattern, offset)
        if offset < 0:
            break
        if offset % 4 == 0:
            address = image_base + offset
            section = next((row['name'] for row in image_sections
                            if row['start'] <= address < row['end']), 'unknown')
            references.append({'address': f'0x{address:08X}', 'section': section,
                               'kind': 'unwind metadata' if section == '.pdata' else 'unclassified word'})
        offset += 1
    external_edges = sum(len(callers - addresses) for callers in direct.values())
    callable_candidates = [row for row in references if row['section'] != '.pdata']
    constructor_literals = [row for row in materializations if row['value'] == '0x' + constructor]
    result = {
        'image_sha256': digest(args.image), 'image_base': f'0x{image_base:08X}',
        'inventory_sha256': digest(inventory), 'generated_sha256': hashes,
        'sections': image_sections, 'constructor': '0x' + constructor,
        'constructor_definition': definitions[constructor],
        'constructor_direct_callers': sorted(direct[constructor]),
        'constructor_aligned_image_references': references,
        'ordinary_address_materializations': materializations,
        'members': [{
            'address': '0x' + address, 'definition': definitions[address],
            'direct_callers': sorted(direct[address]),
            'outside_batch': sorted(direct[address] - addresses)
        } for address in sorted(addresses)],
        'interpretation': ('Potential construction references require manual inspection.'
                           if external_edges or callable_candidates or constructor_literals else
                           'No ordinary construction path is established by direct calls or callable image words.'),
        'limitations': [
            'Computed indirect calls and factories are not resolved.',
            'Constant tracking handles li/lis/addi/addis/ori/oris/mr only; it clears at branches and labels.',
            'Generated function registration is not evidence of runtime reachability.',
            '.pdata constructor records describe unwinding; they are not constructor invocations.',
            'This audit does not enable replacements or create a UI scenario.'
        ]
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    outside = sum(len(row['outside_batch']) for row in result['members'])
    print(json.dumps({'output': str(args.output), 'members': len(members),
                      'external_direct_edges': outside,
                      'constructor_references': references}, ensure_ascii=False))


if __name__ == '__main__':
    main()
