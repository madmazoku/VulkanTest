"""The desktop packager accepts the same authorised release suffix as version.py."""
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import package_desktop as package


class DesktopPackage(unittest.TestCase):
    def test_explicit_code_override_is_respected(self):
        version = (ROOT / 'VERSION').read_text().strip() + '-experiment'
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            output = root / 'releases'

            def install(command, *, check):
                self.assertTrue(check)
                stage = Path(command[command.index('--prefix') + 1])
                stage.mkdir(parents=True)
                (stage / 'VulkanTest.exe').write_bytes(b'desktop fixture')
                (stage / 'vulkantest-build.json').write_text(json.dumps({'version': version}), encoding='utf-8')

            argv = ['package_desktop', '--build', str(root / 'build'), '--platform',
                    'windows-x64', '--version', version, '--output', str(output)]
            with mock.patch.object(package, 'ROOT', root), \
                 mock.patch.dict(os.environ, {'VULKANTEST_VERSION_CODE': '12345'}), \
                 mock.patch.object(sys, 'argv', argv), \
                 mock.patch.object(package.shutil, 'which', return_value='cmake'), \
                 mock.patch.object(package.subprocess, 'run', side_effect=install), \
                 contextlib.redirect_stdout(io.StringIO()):
                package.main()
            label = f'VulkanTest-{version}-windows-x64'
            archive = output / (label + '.zip')
            with zipfile.ZipFile(archive) as bundle:
                self.assertEqual(bundle.read(label + '/VulkanTest.exe'), b'desktop fixture')
            self.assertTrue(archive.with_suffix('.zip.sha256').is_file())

    def test_stale_desktop_build_is_rejected(self):
        version = (ROOT / 'VERSION').read_text().strip()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            output = root / 'releases'

            def install(command, *, check):
                stage = Path(command[command.index('--prefix') + 1])
                stage.mkdir(parents=True)
                (stage / 'VulkanTest.exe').write_bytes(b'stale desktop fixture')
                (stage / 'vulkantest-build.json').write_text(json.dumps({'version': '0.0.1'}), encoding='utf-8')

            argv = ['package_desktop', '--build', str(root / 'build'), '--platform',
                    'windows-x64', '--version', version, '--output', str(output)]
            with mock.patch.object(package, 'ROOT', root), \
                 mock.patch.object(sys, 'argv', argv), \
                 mock.patch.object(package.shutil, 'which', return_value='cmake'), \
                 mock.patch.object(package.subprocess, 'run', side_effect=install):
                with self.assertRaisesRegex(SystemExit, 'version differs'):
                    package.main()
            self.assertFalse(output.exists())
