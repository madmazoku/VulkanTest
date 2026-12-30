"""Verify build-time SPIR-V validation and C++ header generation."""

import importlib.util
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/embed_shaders.py'
spec = importlib.util.spec_from_file_location('embed_shaders', SCRIPT)
embed_shaders = importlib.util.module_from_spec(spec)
spec.loader.exec_module(embed_shaders)


class EmbedShaders(unittest.TestCase):
    def test_valid_spirv_generates_constexpr_arrays(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            vert = folder / 'vert.spv'
            frag = folder / 'frag.spv'
            out = folder / 'shaders.h'
            vert.write_bytes(struct.pack('<II', 0x07230203, 0x00010000))
            frag.write_bytes(struct.pack('<III', 0x07230203, 0x00010000, 0x00000005))
            subprocess.check_call(
                [sys.executable, '-B', str(SCRIPT), str(out), f'boardVert={vert}', f'boardFrag={frag}']
            )
            header = out.read_text(encoding='utf-8')
            self.assertIn('inline constexpr std::uint32_t boardVert[]', header)
            self.assertIn('inline constexpr std::uint32_t boardFrag[]', header)
            self.assertIn('0x07230203', header)

    def test_fingerprint_follows_the_shaders(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            shader, out = folder / 'frag.spv', folder / 'shaders.h'
            lines = []
            for word in (1, 1, 2):
                shader.write_bytes(struct.pack('<II', 0x07230203, word))
                subprocess.check_call([sys.executable, '-B', str(SCRIPT), str(out), f'frag={shader}'])
                header = out.read_text(encoding='utf-8').splitlines()
                lines.append(next(line for line in header if 'fingerprint' in line))
            self.assertEqual(lines[0], lines[1])
            self.assertNotEqual(lines[1], lines[2])

    def test_rejects_empty_unaligned_and_wrong_magic_binaries(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            cases = [
                b'',
                b'\x03\x02\x23\x07\x00',
                struct.pack('<II', 0xDEADBEEF, 0),
            ]
            for index, data in enumerate(cases):
                path = folder / f'bad_{index}.spv'
                path.write_bytes(data)
                with self.subTest(index=index), self.assertRaises(ValueError):
                    embed_shaders.spirv_words(path)

    def test_rejects_invalid_shader_argument_format(self):
        for bad in ['missing_equals.spv', '123bad=foo.spv', 'name=']:
            with self.subTest(bad=bad), self.assertRaises(Exception):
                embed_shaders.parse_shader(bad)


if __name__ == '__main__':
    unittest.main()
