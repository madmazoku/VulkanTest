"""Verify actual Git ancestry checks in an isolated repository, not in VulkanTest."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CurrentMaster(unittest.TestCase):
    def test_stale_pr_is_rejected_until_master_is_merged(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)
            remote = path / 'remote.git'
            work = path / 'work'
            environment = os.environ.copy()
            environment.update(GIT_AUTHOR_NAME='Test', GIT_AUTHOR_EMAIL='test@example.invalid',
                               GIT_COMMITTER_NAME='Test', GIT_COMMITTER_EMAIL='test@example.invalid',
                               GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM='1')
            def git(*args, cwd=work):
                return subprocess.run(['git', *args], cwd=cwd, env=environment, check=True,
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True).stdout.strip()
            git('init', '--bare', '-b', 'master', str(remote), cwd=path)
            git('clone', str(remote), str(work), cwd=path)
            (work / 'base').write_text('base')
            git('add', 'base'); git('commit', '-m', 'base'); git('push', 'origin', 'master')
            git('switch', '-c', 'feature')
            (work / 'feature').write_text('feature')
            git('add', 'feature'); git('commit', '-m', 'feature')
            script = [sys.executable, str(ROOT / 'tools/check_master.py'), '--head', 'HEAD']
            def check():
                return subprocess.run(script, cwd=work, env=environment, capture_output=True).returncode
            self.assertEqual(check(), 0)
            git('switch', 'master')
            (work / 'new-master').write_text('new master')
            git('add', 'new-master'); git('commit', '-m', 'advance master'); git('push', 'origin', 'master')
            git('switch', 'feature')
            self.assertNotEqual(check(), 0)
            git('merge', 'origin/master', '--no-edit')
            self.assertEqual(check(), 0)
