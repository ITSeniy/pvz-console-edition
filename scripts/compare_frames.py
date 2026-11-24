"""T22 lossless frame comparison, without tolerances or perceptual metrics.

Inputs: two directories of step-N.ppm/png files, optional capture manifests.
Outputs: report.json (SHA-256 inputs, first differing step, exact pixel/channel
counts and 8-connected rectangles), absolute RGB differences and binary masks.
Nonzero exit means any encoded/pixel/size/missing-step difference or invalid input.
Pillow is loaded from the existing tools/python; no package is downloaded.
"""
from pathlib import Path
import argparse
import hashlib
import io
import json
import re
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/python'))
from PIL import Image, ImageChops, ImageDraw


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def index_frames(folder):
    if not folder.is_dir():
        raise ValueError('frame directory is missing: ' + str(folder))
    result = {}
    for path in sorted(folder.iterdir()):
        if not path.is_file() or path.suffix.lower() not in ('.ppm', '.png'):
            continue
        match = re.fullmatch(r'step-([0-9]+)\.(?:ppm|png)', path.name, re.I)
        if not match:
            raise ValueError('frame filename has no logical step: ' + str(path))
        step = int(match[1])
        if not step or step in result:
            raise ValueError('zero or duplicate logical step: ' + str(path))
        result[step] = path
    return result


def capture_manifest(folder, frames):
    path = folder / 'manifest.jsonl'
    rows = [json.loads(line) for line in path.read_text(encoding='utf-8').splitlines()]
    if not rows or rows[0].get('record') != 'header' or rows[0].get('schema') != 1 or (
            rows[0].get('width'), rows[0].get('height'), rows[0].get('selection')) != (
                1280, 720, 'first-present-after-logical-step'):
        raise ValueError('invalid capture header: ' + str(path))
    expected = rows[0]['steps']
    if expected != sorted(set(expected)) or not expected or expected[0] <= 0:
        raise ValueError('invalid planned capture steps')
    if rows[-1] != dict(record='complete', frames=len(expected)):
        raise ValueError('incomplete capture: ' + str(path))
    entries = rows[1:-1]
    if [r.get('step') for r in entries] != expected or sorted(frames) != expected:
        raise ValueError('capture steps differ from plan: ' + str(path))
    for row in entries:
        file = frames[row['step']]
        if (row.get('record') != 'frame' or row['file'] != file.name or
                row['queue_read'] != row['queue_write'] or row['queue_before'] == row['queue_write']):
            raise ValueError('invalid frame/present checkpoint')
        with Image.open(file) as image:
            if image.size != (1280, 720) or sha_bytes(image.convert('RGB').tobytes()) != row['rgb_sha256']:
                raise ValueError('capture pixels do not match receipt: ' + str(file))
    return dict(sha256=sha(path), header=rows[0])


def sha_bytes(data):
    return hashlib.sha256(data).hexdigest()


def rectangles(mask):
    """Exact bounding boxes of 8-connected nonzero pixels, via row-run union."""
    width, height = mask.size
    data = mask.tobytes()
    parents, boxes, counts = [], [], []
    previous = []

    def find(n):
        while parents[n] != n:
            parents[n] = parents[parents[n]]
            n = parents[n]
        return n

    def union(a, b):
        a, b = find(a), find(b)
        if a == b:
            return
        parents[b] = a
        boxes[a] = [min(boxes[a][0], boxes[b][0]), min(boxes[a][1], boxes[b][1]),
                    max(boxes[a][2], boxes[b][2]), max(boxes[a][3], boxes[b][3])]
        counts[a] += counts[b]

    for y in range(height):
        current = []
        p = 0
        for match in re.finditer(rb'[^\x00]+', data[y * width:(y + 1) * width]):
            left, right = match.span()
            n = len(parents)
            parents.append(n); boxes.append([left, y, right, y + 1]); counts.append(right - left)
            while p < len(previous) and previous[p][1] < left:
                p += 1
            q = p
            while q < len(previous) and previous[q][0] <= right:
                union(n, previous[q][2])
                q += 1
            current.append((left, right, n))
        previous = current
    return sorted((dict(rect=box, pixels=counts[n]) for n, box in enumerate(boxes) if find(n) == n),
                  key=lambda item: (item['rect'][1], item['rect'][0], item['rect'][3], item['rect'][2]))


def compare_pair(left, right, output, step):
    encoded_left, encoded_right = left.read_bytes(), right.read_bytes()
    hashes = [sha_bytes(encoded_left), sha_bytes(encoded_right)]
    with Image.open(io.BytesIO(encoded_left)) as a, Image.open(io.BytesIO(encoded_right)) as b:
        a.load(); b.load()
        sizes = [list(a.size), list(b.size)]
        width, height = max(a.width, b.width), max(a.height, b.height)
        ca, cb = Image.new('RGBA', (width, height)), Image.new('RGBA', (width, height))
        ca.paste(a.convert('RGBA'), (0, 0)); cb.paste(b.convert('RGBA'), (0, 0))
        diff = ImageChops.difference(ca, cb)
        channels = diff.split()
        mask = ImageChops.lighter(ImageChops.lighter(channels[0], channels[1]),
                                 ImageChops.lighter(channels[2], channels[3]))
        unpaired = a.width * a.height + b.width * b.height - 2 * min(a.width, b.width) * min(a.height, b.height)
        if unpaired:
            # Missing image area is a structural difference, including fully
            # transparent pixels. The 255 sentinel makes it visible in masks.
            footprints = []
            for image in (a, b):
                footprint = Image.new('L', (width, height))
                ImageDraw.Draw(footprint).rectangle((0, 0, image.width - 1, image.height - 1), fill=255)
                footprints.append(footprint)
            mask = ImageChops.lighter(mask, ImageChops.difference(*footprints))
        histogram = mask.histogram()
        different = width * height - histogram[0]
        max_channel = max((n for n, count in enumerate(histogram) if count), default=0)
        regions = rectangles(mask) if different else []
        assert sum(r['pixels'] for r in regions) == different
        result = dict(step=step, left_sha256=hashes[0], right_sha256=hashes[1],
                      byte_equal=encoded_left == encoded_right, sizes=sizes, different_pixels=different,
                      max_channel_difference=max_channel, unpaired_pixels=unpaired,
                      bounding_box=list(mask.getbbox()) if different else None, rectangles=regions)
        result['equal'] = result['byte_equal'] and not different and sizes[0] == sizes[1]
        if not result['equal']:
            result['reason'] = 'size' if sizes[0] != sizes[1] else 'pixels' if different else 'encoded_bytes'
            if different:
                diff_name, mask_name = f'step-{step:08}-diff.png', f'step-{step:08}-mask.png'
                diff.convert('RGB').save(output / diff_name)
                mask.point(lambda value: 255 if value else 0).save(output / mask_name)
                result.update(difference_image=diff_name, mask_image=mask_name)
        return result


def compare_directories(left, right, output, require_manifest=False):
    left, right, output = Path(left).resolve(), Path(right).resolve(), Path(output).resolve()
    if output == left or output == right or output.is_relative_to(left) or output.is_relative_to(right):
        raise ValueError('output must be separate from input directories')
    if output.exists() and any(output.iterdir()):
        raise ValueError('output must be new or empty')
    a, b = index_frames(left), index_frames(right)
    if not a and not b:
        raise ValueError('no step frames in either directory')
    inputs = dict(script_sha256=sha(Path(__file__)), left=str(left), right=str(right))
    if require_manifest:
        inputs['left_manifest'] = capture_manifest(left, a)
        inputs['right_manifest'] = capture_manifest(right, b)
    output.mkdir(parents=True, exist_ok=True)
    pairs = []
    for step in sorted(a.keys() | b.keys()):
        if step not in a or step not in b:
            path = a.get(step) or b[step]
            pairs.append(dict(step=step, equal=False, reason='missing_left' if step not in a else 'missing_right',
                              present_sha256=sha(path), different_pixels=None, max_channel_difference=None, rectangles=[]))
        else:
            pairs.append(compare_pair(a[step], b[step], output, step))
    different = [p for p in pairs if not p['equal']]
    result = dict(schema=1, inputs=inputs, coordinate_convention='xyxy-right-bottom-exclusive; 8-connected',
                  pairs=pairs, equal=not different, frames=len(pairs), differing_frames=len(different),
                  first_differing_step=different[0]['step'] if different else None)
    (output / 'report.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('left', type=Path)
    parser.add_argument('right', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / f'runtime-data/t22/diff-{time.time_ns()}')
    parser.add_argument('--require-manifest', action='store_true')
    args = parser.parse_args()
    try:
        result = compare_directories(args.left, args.right, args.output, args.require_manifest)
    except (ValueError, OSError, KeyError) as error:
        print('Invalid comparison: ' + str(error), file=sys.stderr)
        return 2
    print(json.dumps(dict(equal=result['equal'], frames=result['frames'], differing_frames=result['differing_frames'],
                          first_differing_step=result['first_differing_step'], report=str(args.output / 'report.json'))))
    return 0 if result['equal'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
