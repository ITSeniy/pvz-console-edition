"""T22 negative controls for exact frame/step comparison (synthetic pixels only)."""
from pathlib import Path
import importlib.util
import json
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('compare_frames', ROOT / 'scripts/compare_frames.py')
frames = importlib.util.module_from_spec(spec)
spec.loader.exec_module(frames)


class CompareFramesTest(unittest.TestCase):
    def run_pair(self, left, right, left_size=(3, 2), right_size=(3, 2), missing=False):
        with tempfile.TemporaryDirectory(prefix='t22-synthetic-') as temp:
            root = Path(temp); a, b = root / 'a', root / 'b'; a.mkdir(); b.mkdir()
            def save(folder, data, size):
                (folder / 'step-00000042.ppm').write_bytes(f'P6\n{size[0]} {size[1]}\n255\n'.encode() + data)
            save(a, left, left_size)
            if not missing:
                save(b, right, right_size)
            result = frames.compare_directories(a, b, root / 'diff')
            self.assertEqual(result, json.loads((root / 'diff/report.json').read_text()))
            return result, sorted(p.name for p in (root / 'diff').glob('*.png'))

    def test_identical(self):
        result, images = self.run_pair(bytes(18), bytes(18))
        self.assertTrue(result['equal']); self.assertIsNone(result['first_differing_step']); self.assertEqual(images, [])

    def test_one_pixel(self):
        changed = bytearray(18); changed[3 * 4 + 1] = 7
        result, images = self.run_pair(bytes(18), bytes(changed))
        pair = result['pairs'][0]
        self.assertFalse(result['equal']); self.assertEqual(result['first_differing_step'], 42)
        self.assertEqual(pair['different_pixels'], 1); self.assertEqual(pair['max_channel_difference'], 7)
        self.assertEqual(pair['rectangles'], [dict(rect=[1, 1, 2, 2], pixels=1)])
        self.assertEqual(len(images), 2)

    def test_size(self):
        result, _ = self.run_pair(bytes(18), bytes(24), right_size=(4, 2))
        pair = result['pairs'][0]
        self.assertEqual(pair['reason'], 'size'); self.assertEqual(pair['unpaired_pixels'], 2)
        self.assertEqual(pair['different_pixels'], 2); self.assertEqual(pair['bounding_box'], [3, 0, 4, 2])

    def test_missing_step(self):
        result, _ = self.run_pair(bytes(18), b'', missing=True)
        self.assertFalse(result['equal']); self.assertEqual(result['pairs'][0]['reason'], 'missing_right')

    def test_crossed_sizes(self):
        result, _ = self.run_pair(bytes(18), bytes(18), left_size=(2, 3), right_size=(3, 2))
        pair = result['pairs'][0]
        self.assertEqual(pair['unpaired_pixels'], 4); self.assertEqual(pair['different_pixels'], 4)

    def test_alpha_only(self):
        with tempfile.TemporaryDirectory(prefix='t22-synthetic-') as temp:
            root=Path(temp);a=root/'a';b=root/'b';a.mkdir();b.mkdir()
            frames.Image.new('RGBA',(1,1),(4,5,6,255)).save(a/'step-1.png')
            frames.Image.new('RGBA',(1,1),(4,5,6,253)).save(b/'step-1.png')
            pair=frames.compare_directories(a,b,root/'diff')['pairs'][0]
            self.assertEqual(pair['different_pixels'],1);self.assertEqual(pair['max_channel_difference'],2)

    def test_connected_rectangles(self):
        image = frames.Image.new('L', (5, 3))
        for point in [(0, 0), (1, 1), (4, 0), (4, 2)]: image.putpixel(point, 255)
        self.assertEqual(frames.rectangles(image), [dict(rect=[0, 0, 2, 2], pixels=2),
            dict(rect=[4, 0, 5, 1], pixels=1), dict(rect=[4, 2, 5, 3], pixels=1)])

    def test_capture_rejects_stale_present(self):
        with tempfile.TemporaryDirectory(prefix='t22-synthetic-') as temp:
            folder = Path(temp)
            image = frames.Image.new('RGB', (1280, 720))
            file = folder / 'step-00000042.ppm'
            image.save(file)
            records = [
                dict(record='header', schema=1, width=1280, height=720,
                     selection='first-present-after-logical-step', steps=[42]),
                dict(record='frame', step=42, file=file.name, queue_before=6,
                     queue_read=12, queue_write=12, rgb_sha256=frames.sha_bytes(image.tobytes())),
                dict(record='complete', frames=1),
            ]
            manifest = folder / 'manifest.jsonl'
            manifest.write_text('\n'.join(map(json.dumps, records)), encoding='utf-8')
            frames.capture_manifest(folder, {42: file})
            records[1]['queue_before'] = 12
            manifest.write_text('\n'.join(map(json.dumps, records)), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'invalid frame/present checkpoint'):
                frames.capture_manifest(folder, {42: file})

    def test_empty_and_duplicate(self):
        with tempfile.TemporaryDirectory(prefix='t22-synthetic-') as temp:
            root = Path(temp); a=root/'a';b=root/'b';a.mkdir();b.mkdir()
            with self.assertRaises(ValueError): frames.compare_directories(a,b,root/'diff')
            for name in ['step-1.ppm','step-01.ppm']: (a/name).write_bytes(b'P6\n1 1\n255\n\0\0\0')
            with self.assertRaises(ValueError): frames.index_frames(a)


if __name__ == '__main__': unittest.main()
