"""Exercise APK packaging against mismatched and overridden version metadata."""
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import package_android as package
from version import metadata


class AndroidPackage(unittest.TestCase):
    def run_package(self, *, wrong_code=False, override=None, wrong_name=False):
        base = (ROOT / 'VERSION').read_text().strip()
        expected = metadata(base)['android_version_code']
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            folder = root / 'out/android/build/app/outputs/apk/release'
            folder.mkdir(parents=True)
            code = int(override) if override else expected + int(wrong_code)
            (folder / 'output-metadata.json').write_text(json.dumps({'elements': [{
                'versionName': base, 'versionCode': code, 'outputFile': 'app-release.apk'}]}))
            (folder / 'app-release.apk').write_bytes(b'APK packaging fixture')
            env = {'VULKANTEST_VERSION_CODE': override} if override else {}
            version = base + '-dev1' if wrong_name else base
            with mock.patch.object(package, 'ROOT', root), mock.patch.dict(os.environ, env, clear=True), \
                 mock.patch.object(sys, 'argv', ['package_android', '--version', version]), \
                 contextlib.redirect_stdout(io.StringIO()):
                package.main()
            outputs = list((root / 'out/releases').glob('*.apk'))
            self.assertEqual(len(outputs), 1)
            self.assertEqual(outputs[0].read_bytes(), b'APK packaging fixture')
            self.assertTrue(outputs[0].with_suffix('.apk.sha256').is_file())

    def test_matching_metadata_is_packaged(self):
        self.run_package()

    def test_wrong_version_code_is_rejected(self):
        with self.assertRaisesRegex(SystemExit, 'versionCode'):
            self.run_package(wrong_code=True)

    def test_explicit_code_override_is_respected(self):
        self.run_package(override='777')

    def test_wrong_version_name_is_rejected(self):
        with self.assertRaisesRegex(SystemExit, 'version differs'):
            self.run_package(wrong_name=True)
