#!/usr/bin/env python3
"""Unit and integration tests for scripts/sync_repos.py using local git repos."""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT_PATH = Path(__file__).resolve().parent / "sync_repos.py"


def git(cwd: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", "-C", str(cwd), *args],
        text=True,
        capture_output=True,
        check=True,
    )


def init_bare_and_clone(
    root: Path,
    name: str,
    remote_branch: str,
    local_branch: str,
    check_exit_code: int = 0,
) -> tuple[Path, Path]:
    bare = root / f"{name}.git"
    bare.mkdir(parents=True)
    subprocess.run(["git", "init", "--bare", str(bare)], check=True, capture_output=True)

    seed = root / f"{name}_seed"
    subprocess.run(["git", "init", str(seed)], check=True, capture_output=True)
    git(seed, "config", "user.email", "test@example.com")
    git(seed, "config", "user.name", "Test User")
    (seed / "README.md").write_text(f"# {name}\n", encoding="utf-8")
    (seed / "check.py").write_text(
        f"import sys\nsys.exit({check_exit_code})\n", encoding="utf-8"
    )
    git(seed, "add", "README.md", "check.py")
    git(seed, "commit", "-m", "initial commit")
    git(seed, "branch", "-M", remote_branch)
    git(seed, "remote", "add", "origin", str(bare))
    git(seed, "push", "-u", "origin", remote_branch)

    work = root / name
    subprocess.run(
        ["git", "clone", "-b", remote_branch, str(bare), str(work)],
        check=True,
        capture_output=True,
    )
    git(work, "config", "user.email", "test@example.com")
    git(work, "config", "user.name", "Test User")
    if local_branch != remote_branch:
        git(work, "checkout", "-b", local_branch)
        git(work, "branch", "--set-upstream-to", f"origin/{remote_branch}")

    return bare, work


def run_cli(manifest: Path, *args: str) -> subprocess.CompletedProcess[str]:
    env = os.environ.copy()
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    return subprocess.run(
        [sys.executable, str(SCRIPT_PATH), "--manifest", str(manifest), *args],
        text=True,
        capture_output=True,
        env=env,
    )


class SyncReposTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def write_manifest(self, repos: list[dict[str, object]]) -> Path:
        manifest = self.root / "repos.json"
        manifest.write_text(json.dumps({"repos": repos}, indent=2), encoding="utf-8")
        return manifest

    def test_status_json_and_bootstrap_git(self) -> None:
        _bare, work = init_bare_and_clone(
            self.root, "reriff", "reriff/experimental-client", "codex/stabilization"
        )
        manifest = self.write_manifest(
            [
                {
                    "name": "ReRiff",
                    "path": str(work),
                    "remote": "origin",
                    "branch": "codex/stabilization",
                    "upstream": "origin/reriff/experimental-client",
                    "checks": [[sys.executable, "check.py"]],
                }
            ]
        )

        boot = run_cli(manifest, "bootstrap-git")
        self.assertEqual(boot.returncode, 0, boot.stdout + boot.stderr)

        hooks_cfg = git(work, "config", "--local", "--get", "core.hooksPath").stdout.strip()
        self.assertEqual(hooks_cfg, ".githooks")

        st = run_cli(manifest, "status", "--no-fetch", "--json")
        self.assertEqual(st.returncode, 0, st.stdout + st.stderr)
        payload = json.loads(st.stdout)
        self.assertEqual(len(payload), 1)
        self.assertEqual(payload[0]["current_branch"], "codex/stabilization")
        self.assertEqual(payload[0]["ahead"], 0)
        self.assertEqual(payload[0]["behind"], 0)
        self.assertEqual(payload[0]["hooks_path"], ".githooks")

    def test_check_reports_pass_and_failure(self) -> None:
        _b1, w1 = init_bare_and_clone(self.root, "okrepo", "main", "main", check_exit_code=0)
        _b2, w2 = init_bare_and_clone(self.root, "badrepo", "main", "main", check_exit_code=1)
        manifest = self.write_manifest(
            [
                {
                    "name": "OkRepo",
                    "path": str(w1),
                    "remote": "origin",
                    "branch": "main",
                    "upstream": "origin/main",
                    "checks": [[sys.executable, "check.py"]],
                },
                {
                    "name": "BadRepo",
                    "path": str(w2),
                    "remote": "origin",
                    "branch": "main",
                    "upstream": "origin/main",
                    "checks": [[sys.executable, "check.py"]],
                },
            ]
        )

        ok_only = run_cli(manifest, "--repo", "OkRepo", "check")
        self.assertEqual(ok_only.returncode, 0, ok_only.stdout + ok_only.stderr)

        all_res = run_cli(manifest, "check")
        self.assertNotEqual(all_res.returncode, 0)
        self.assertIn("[PASS] OkRepo", all_res.stdout)
        self.assertIn("[FAIL] BadRepo", all_res.stdout)

    def test_sync_rebases_remote_commit_and_protects_dirty_tree(self) -> None:
        bare, work = init_bare_and_clone(
            self.root, "customs", "rr-customs/experimental", "rr-customs/experimental"
        )
        other = self.root / "other_clone"
        subprocess.run(
            ["git", "clone", "-b", "rr-customs/experimental", str(bare), str(other)],
            check=True,
            capture_output=True,
        )
        git(other, "config", "user.email", "test@example.com")
        git(other, "config", "user.name", "Test User")
        (other / "remote.txt").write_text("from remote\n", encoding="utf-8")
        git(other, "add", "remote.txt")
        git(other, "commit", "-m", "remote change")
        git(other, "push", "origin", "rr-customs/experimental")

        manifest = self.write_manifest(
            [
                {
                    "name": "Customs",
                    "path": str(work),
                    "remote": "origin",
                    "branch": "rr-customs/experimental",
                    "upstream": "origin/rr-customs/experimental",
                    "checks": [[sys.executable, "check.py"]],
                }
            ]
        )

        # Modify a tracked file locally without --autostash -> refuse sync
        (work / "README.md").write_text("# dirty edit\n", encoding="utf-8")
        blocked = run_cli(manifest, "sync")
        self.assertNotEqual(blocked.returncode, 0)
        self.assertIn("--autostash", blocked.stdout)

        # With --autostash -> rebase cleanly and keep dirty edit
        synced = run_cli(manifest, "sync", "--autostash")
        self.assertEqual(synced.returncode, 0, synced.stdout + synced.stderr)
        self.assertTrue((work / "remote.txt").is_file())
        self.assertEqual((work / "README.md").read_text(encoding="utf-8"), "# dirty edit\n")

    def test_push_handles_mismatched_branch_name_and_blocks_dirty(self) -> None:
        bare, work = init_bare_and_clone(
            self.root, "reriff_push", "reriff/experimental-client", "codex/stabilization"
        )
        (work / "feature.txt").write_text("ready\n", encoding="utf-8")
        git(work, "add", "feature.txt")
        git(work, "commit", "-m", "local feature")

        manifest = self.write_manifest(
            [
                {
                    "name": "ReRiff",
                    "path": str(work),
                    "remote": "origin",
                    "branch": "codex/stabilization",
                    "upstream": "origin/reriff/experimental-client",
                    "checks": [[sys.executable, "check.py"]],
                }
            ]
        )

        # Dirty untracked file blocks push unless --allow-dirty
        (work / "scratch.tmp").write_text("noise\n", encoding="utf-8")
        blocked = run_cli(manifest, "push")
        self.assertNotEqual(blocked.returncode, 0)
        (work / "scratch.tmp").unlink()

        dry = run_cli(manifest, "push", "--dry-run")
        self.assertEqual(dry.returncode, 0, dry.stdout + dry.stderr)
        self.assertIn("HEAD:refs/heads/reriff/experimental-client", dry.stdout)

        pushed = run_cli(manifest, "push")
        self.assertEqual(pushed.returncode, 0, pushed.stdout + pushed.stderr)

        local_sha = git(work, "rev-parse", "HEAD").stdout.strip()
        remote_sha = git(bare, "rev-parse", "refs/heads/reriff/experimental-client").stdout.strip()
        self.assertEqual(local_sha, remote_sha)


if __name__ == "__main__":
    unittest.main()
