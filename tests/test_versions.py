import importlib.util
from pathlib import Path
import unittest
from unittest.mock import patch
import json
import subprocess
import sys
import os
import tempfile
import venv

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('version', ROOT / 'tools/version.py')
version = importlib.util.module_from_spec(spec)
spec.loader.exec_module(version)


class ReleaseVersions(unittest.TestCase):
    def test_optional_v_and_suffix(self):
        for tag in ['0.1.0', 'v0.1.0', 'v0.1.0-dev1', '0.1.0-rc.2']:
            info = version.metadata(tag, base='0.1.0')
            self.assertEqual(info['base'], '0.1.0')
            self.assertEqual(info['version'], tag.removeprefix('v'))
        self.assertFalse(version.metadata('v0.1.0', base='0.1.0')['prerelease'])
        self.assertTrue(version.metadata('v0.1.0-dev1', base='0.1.0')['prerelease'])

    def test_json_identifies_the_actual_interpreter(self):
        output = subprocess.check_output([sys.executable, '-B', str(ROOT / 'tools/version.py'), '--json'], text=True)
        executable = Path(json.loads(output)['python_executable'])
        self.assertTrue(executable.is_absolute())
        self.assertEqual(str(executable), os.path.abspath(sys.executable))

    def test_json_preserves_virtualenv_interpreter(self):
        with tempfile.TemporaryDirectory() as tmp:
            venv.EnvBuilder(with_pip=False, symlinks=os.name != 'nt').create(tmp)
            executable = Path(tmp) / ('Scripts/python.exe' if os.name == 'nt' else 'bin/python')
            output = subprocess.check_output([str(executable), '-B', str(ROOT / 'tools/version.py'), '--json'], text=True)
            self.assertEqual(json.loads(output)['python_executable'], str(executable.absolute()))

    def test_numeric_base_not_prefix(self):
        for tag in ['v0.1.01', 'v0.1.1-dev1', 'v0.10.0', 'v1.1.0', 'v0.1.0/evil', 'v0.1.0-']:
            with self.subTest(tag=tag), self.assertRaises(ValueError):
                version.metadata(tag, base='0.1.0')

    def test_android_update_order(self):
        labels = ['dev1', 'dev2', 'alpha1', 'beta1', 'rc1', None]
        codes = [version.metadata('0.1.0' + ('-' + label if label else ''), base='0.1.0')['android_version_code']
                 for label in labels]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertLess(codes[-1], version.metadata('0.1.1-dev1', base='0.1.1')['android_version_code'])

    def test_custom_suffix_requires_explicit_code(self):
        with self.assertRaises(ValueError):
            version.metadata('0.1.0-experiment', base='0.1.0')
        self.assertEqual(version.metadata('0.1.0-experiment', base='0.1.0', version_code='12345')['android_version_code'], 12345)

    def test_packaging_version_uses_the_environment(self):
        base = (ROOT / 'VERSION').read_text().strip()
        label = base + '-experiment'
        with patch.dict(os.environ, {'VULKANTEST_VERSION_CODE': '12345'}):
            self.assertEqual(version.metadata_from_environment(label)['android_version_code'], 12345)
        with patch.dict(os.environ, {'VULKANTEST_VERSION_CODE': ''}):
            with self.assertRaises(ValueError):
                version.metadata_from_environment(label)

    def test_android_bounds(self):
        for code in ['0', '-1', '2100000001']:
            with self.assertRaises(ValueError):
                version.metadata(base='0.1.0', version_code=code)
        with self.assertRaises(ValueError):
            version.metadata('0.1.0-dev200', base='0.1.0')


if __name__ == '__main__':
    unittest.main()
