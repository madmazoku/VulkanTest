"""Verify the comparison of frames saved by the renderer checks."""

import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('compare_frames', ROOT / 'tools/compare_frames.py')
compare_frames = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compare_frames)


def write_frame(path, pixels, width=3):
    """Write rows of BGR pixels. Three pixels per row also exercise the row padding."""
    height = len(pixels) // width
    padding = bytes(-3 * width % 4)
    rows = b''.join(bytes(sum(pixels[y * width:(y + 1) * width], ())) + padding for y in range(height))
    header = struct.pack('<2sIHHI', b'BM', 54 + len(rows), 0, 0, 54)
    header += struct.pack('<IiiHHIIiiII', 40, width, height, 1, 24, 0, len(rows), 0, 0, 0, 0)
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(header + rows)


class CompareFrames(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.before = Path(temporary.name) / 'before'
        self.after = Path(temporary.name) / 'after'
        self.pixels = [(10, 20, 30)] * 6
        write_frame(self.before / 'frame-0010.bmp', self.pixels)
        self.lines = []

    def compare(self, tolerance=0):
        return compare_frames.compare(self.before, self.after, tolerance, self.lines.append)

    def test_identical_frames_pass(self):
        write_frame(self.after / 'frame-0010.bmp', self.pixels)
        self.assertEqual(self.compare(), 0)

    def test_tolerance_applies_to_the_largest_channel_step(self):
        changed = list(self.pixels)
        changed[4] = (10, 22, 29)
        write_frame(self.after / 'frame-0010.bmp', changed)
        self.assertEqual(self.compare(tolerance=1), 1)
        self.assertEqual(self.compare(tolerance=2), 0)
        self.assertIn('1 pixels differ', self.lines[0])

    def test_missing_and_resized_frames_fail(self):
        self.assertEqual(self.compare(), 1)
        write_frame(self.after / 'frame-0010.bmp', self.pixels, width=2)
        self.assertEqual(self.compare(tolerance=255), 1)

    def test_manifest_rejects_incomplete_or_missing_frames(self):
        write_frame(self.after / 'frame-0010.bmp', self.pixels)
        manifest = self.before / 'frames.txt'
        manifest.write_text('incomplete\nframe-0010.bmp\n', encoding='utf-8')
        self.assertEqual(self.compare(), 1)
        manifest.write_text('complete\nframe-0010.bmp\nframe-0020.bmp\n', encoding='utf-8')
        self.assertEqual(self.compare(), 1)
        manifest.write_text('complete\nframe-0010.bmp\n', encoding='utf-8')
        self.assertEqual(self.compare(), 0)

    def test_empty_directories_fail(self):
        (self.before / 'frame-0010.bmp').unlink()
        self.assertEqual(self.compare(), 1)


if __name__ == '__main__':
    unittest.main()
