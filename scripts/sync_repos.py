#!/usr/bin/env python3
"""Fleet status, check, sync, push, and git hygiene CLI for Riff Racer repos."""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

STANDARD_GIT_CONFIG = {
    "core.hooksPath": ".githooks",
    "fetch.prune": "true",
    "pull.rebase": "true",
    "rebase.autoStash": "true",
    "push.default": "simple",
}


@dataclass(frozen=True)
class RepoSpec:
    name: str
    path: Path
    remote: str
    branch: str
    upstream: str
    main_branch: str | None
    checks: tuple[tuple[str, ...], ...]


@dataclass(frozen=True)
class RepoStatus:
    name: str
    path: str
    exists: bool
    current_branch: str | None
    expected_branch: str
    upstream: str
    ahead: int | None
    behind: int | None
    dirty_count: int
    prunable_worktrees: int
    hooks_path: str | None
    fetch_error: str | None = None


def resolve_manifest_path(explicit: str | None) -> Path:
    """Resolve repos.json from --manifest, env var, cwd, or ancestor dirs."""
    if explicit:
        path = Path(explicit).expanduser().resolve()
        if not path.is_file():
            raise FileNotFoundError(f"Manifest not found: {path}")
        return path

    env_path = os.environ.get("RERIFF_REPOS_MANIFEST")
    if env_path:
        path = Path(env_path).expanduser().resolve()
        if not path.is_file():
            raise FileNotFoundError(f"Manifest from RERIFF_REPOS_MANIFEST not found: {path}")
        return path

    candidates: list[Path] = [Path.cwd() / "repos.json"]
    here = Path(__file__).resolve().parent
    for parent in list(here.parents)[:5]:
        candidates.append(parent / "repos.json")

    for candidate in candidates:
        if candidate.is_file():
            return candidate.resolve()

    raise FileNotFoundError(
        "Could not locate repos.json; pass --manifest PATH or set RERIFF_REPOS_MANIFEST."
    )


def load_manifest(manifest_path: Path, repo_filter: list[str] | None = None) -> list[RepoSpec]:
    """Load and validate repository entries from a JSON manifest."""
    raw = json.loads(manifest_path.read_text(encoding="utf-8"))
    entries = raw.get("repos")
    if not isinstance(entries, list) or not entries:
        raise ValueError(f"Manifest {manifest_path} must contain a non-empty 'repos' list.")

    specs: list[RepoSpec] = []
    for entry in entries:
        checks_raw = entry.get("checks", [])
        checks = tuple(tuple(str(part) for part in cmd) for cmd in checks_raw)
        remote = str(entry.get("remote", "origin"))
        upstream = str(entry["upstream"])
        if not upstream.startswith(f"{remote}/"):
            raise ValueError(
                f"Repo {entry['name']} upstream '{upstream}' must start with '{remote}/'."
            )
        specs.append(
            RepoSpec(
                name=str(entry["name"]),
                path=Path(str(entry["path"])).expanduser().resolve(),
                remote=remote,
                branch=str(entry["branch"]),
                upstream=upstream,
                main_branch=str(entry["main_branch"]) if entry.get("main_branch") else None,
                checks=checks,
            )
        )

    if repo_filter:
        wanted = {name.lower() for name in repo_filter}
        filtered = [spec for spec in specs if spec.name.lower() in wanted]
        missing = wanted - {spec.name.lower() for spec in filtered}
        if missing:
            raise ValueError(f"Unknown repo(s) in filter: {', '.join(sorted(missing))}")
        return filtered

    return specs


def run_git(repo_path: Path, args: list[str], check: bool = True) -> subprocess.CompletedProcess[str]:
    """Run git in repo_path and capture text output."""
    return subprocess.run(
        ["git", "-C", str(repo_path), *args],
        text=True,
        capture_output=True,
        check=check,
    )


def parse_ahead_behind(repo_path: Path, upstream: str) -> tuple[int | None, int | None]:
    """Return (ahead, behind) counts comparing HEAD to upstream."""
    probe = run_git(repo_path, ["rev-parse", "--verify", "--quiet", upstream], check=False)
    if probe.returncode != 0:
        return None, None
    res = run_git(repo_path, ["rev-list", "--left-right", "--count", f"{upstream}...HEAD"])
    parts = res.stdout.strip().split()
    if len(parts) != 2:
        return None, None
    behind, ahead = int(parts[0]), int(parts[1])
    return ahead, behind


def count_prunable_worktrees(repo_path: Path) -> int:
    """Count prunable entries reported by git worktree list --porcelain."""
    res = run_git(repo_path, ["worktree", "list", "--porcelain"], check=False)
    if res.returncode != 0:
        return 0
    return sum(1 for line in res.stdout.splitlines() if line == "prunable" or line.startswith("prunable "))


def inspect_repo(spec: RepoSpec, fetch: bool) -> RepoStatus:
    """Collect live git status metrics for a repository."""
    if not (spec.path / ".git").exists():
        return RepoStatus(
            name=spec.name,
            path=str(spec.path),
            exists=False,
            current_branch=None,
            expected_branch=spec.branch,
            upstream=spec.upstream,
            ahead=None,
            behind=None,
            dirty_count=0,
            prunable_worktrees=0,
            hooks_path=None,
        )

    fetch_error: str | None = None
    if fetch:
        fetch_res = run_git(spec.path, ["fetch", "--prune", spec.remote], check=False)
        if fetch_res.returncode != 0:
            fetch_error = fetch_res.stderr.strip() or f"git fetch failed ({fetch_res.returncode})"

    branch_res = run_git(spec.path, ["symbolic-ref", "--short", "-q", "HEAD"], check=False)
    current_branch = branch_res.stdout.strip() if branch_res.returncode == 0 else None

    porcelain = run_git(spec.path, ["status", "--porcelain"]).stdout.splitlines()
    ahead, behind = parse_ahead_behind(spec.path, spec.upstream)
    hooks_res = run_git(spec.path, ["config", "--local", "--get", "core.hooksPath"], check=False)
    hooks_path = hooks_res.stdout.strip() if hooks_res.returncode == 0 else None

    return RepoStatus(
        name=spec.name,
        path=str(spec.path),
        exists=True,
        current_branch=current_branch,
        expected_branch=spec.branch,
        upstream=spec.upstream,
        ahead=ahead,
        behind=behind,
        dirty_count=len(porcelain),
        prunable_worktrees=count_prunable_worktrees(spec.path),
        hooks_path=hooks_path,
        fetch_error=fetch_error,
    )


def run_repo_checks(spec: RepoSpec) -> tuple[bool, str]:
    """Execute configured check commands for a repository."""
    if not spec.path.is_dir():
        return False, f"Missing repository directory: {spec.path}"
    if not spec.checks:
        return True, "no checks configured"

    env = os.environ.copy()
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    for cmd in spec.checks:
        res = subprocess.run(cmd, cwd=spec.path, env=env, text=True, capture_output=True)
        if res.returncode != 0:
            detail = (res.stdout + "\n" + res.stderr).strip()
            return False, f"Command failed ({' '.join(cmd)}):\n{detail}"
    return True, f"{len(spec.checks)} check(s) passed"


def remote_branch_name(spec: RepoSpec) -> str:
    """Extract the remote branch portion from spec.upstream."""
    prefix = f"{spec.remote}/"
    return spec.upstream[len(prefix) :]


def cmd_status(specs: list[RepoSpec], args: argparse.Namespace) -> int:
    statuses = [inspect_repo(spec, fetch=not args.no_fetch) for spec in specs]
    if args.json:
        print(json.dumps([asdict(s) for s in statuses], indent=2))
        return 0 if all(s.exists and not s.fetch_error for s in statuses) else 1

    header = f"{'REPO':<18} {'BRANCH':<24} {'UPSTREAM':<30} {'A/B':<7} {'DIRTY':<6} {'HOOKS':<10} {'PRUNE':<5}"
    print(header)
    print("-" * len(header))
    rc = 0
    for st in statuses:
        if not st.exists:
            rc = 1
            print(f"{st.name:<18} {'MISSING':<24} {st.upstream:<30} {'-/-':<7} {'-':<6} {'-':<10} {'-':<5}")
            continue
        branch_disp = st.current_branch or "(detached)"
        if st.current_branch != st.expected_branch:
            branch_disp = f"{branch_disp}!"
        ab_disp = f"{st.ahead if st.ahead is not None else '?'}/{st.behind if st.behind is not None else '?'}"
        hooks_disp = st.hooks_path or "(unset)"
        print(
            f"{st.name:<18} {branch_disp:<24} {st.upstream:<30} "
            f"{ab_disp:<7} {st.dirty_count:<6} {hooks_disp:<10} {st.prunable_worktrees:<5}"
        )
        if st.fetch_error:
            rc = 1
            print(f"  fetch error: {st.fetch_error}")
    return rc


def cmd_check(specs: list[RepoSpec], _args: argparse.Namespace) -> int:
    rc = 0
    for spec in specs:
        ok, msg = run_repo_checks(spec)
        tag = "PASS" if ok else "FAIL"
        print(f"[{tag}] {spec.name}: {msg}")
        if not ok:
            rc = 1
    return rc


def cmd_sync(specs: list[RepoSpec], args: argparse.Namespace) -> int:
    rc = 0
    for spec in specs:
        st = inspect_repo(spec, fetch=not args.no_fetch)
        if not st.exists:
            print(f"[FAIL] {spec.name}: missing directory {spec.path}")
            rc = 1
            continue
        if st.fetch_error:
            print(f"[FAIL] {spec.name}: {st.fetch_error}")
            rc = 1
            continue
        if st.current_branch != spec.branch:
            print(
                f"[SKIP] {spec.name}: checked out on '{st.current_branch}', expected '{spec.branch}'"
            )
            rc = 1
            continue
        if st.behind is None:
            print(f"[FAIL] {spec.name}: upstream ref '{spec.upstream}' not found")
            rc = 1
            continue
        if st.behind == 0:
            note = f" (dirty: {st.dirty_count})" if st.dirty_count else ""
            print(f"[OK]   {spec.name}: up to date with {spec.upstream} (ahead={st.ahead}){note}")
            continue
        if st.dirty_count > 0 and not args.autostash:
            print(
                f"[FAIL] {spec.name}: behind {spec.upstream} by {st.behind} commit(s) "
                f"with {st.dirty_count} uncommitted change(s); re-run with --autostash or clean tree"
            )
            rc = 1
            continue

        rebase_args = ["rebase"]
        if args.autostash:
            rebase_args.append("--autostash")
        rebase_args.append(spec.upstream)
        res = run_git(spec.path, rebase_args, check=False)
        if res.returncode != 0:
            print(f"[FAIL] {spec.name}: rebase onto {spec.upstream} failed:\n{res.stderr.strip()}")
            rc = 1
            continue
        print(f"[SYNC] {spec.name}: rebased {st.behind} commit(s) from {spec.upstream}")
    return rc


def cmd_push(specs: list[RepoSpec], args: argparse.Namespace) -> int:
    rc = 0
    for spec in specs:
        st = inspect_repo(spec, fetch=False)
        if not st.exists:
            print(f"[FAIL] {spec.name}: missing directory {spec.path}")
            rc = 1
            continue
        if st.current_branch != spec.branch:
            print(
                f"[FAIL] {spec.name}: on '{st.current_branch}', expected '{spec.branch}' before push"
            )
            rc = 1
            continue
        if st.dirty_count > 0 and not args.allow_dirty:
            print(
                f"[FAIL] {spec.name}: working tree has {st.dirty_count} change(s); "
                "commit, clean, or pass --allow-dirty"
            )
            rc = 1
            continue
        if st.behind and st.behind > 0:
            print(
                f"[FAIL] {spec.name}: behind {spec.upstream} by {st.behind} commit(s); sync first"
            )
            rc = 1
            continue
        if st.ahead == 0:
            print(f"[OK]   {spec.name}: nothing to push (up to date with {spec.upstream})")
            continue

        if not args.skip_check:
            ok, msg = run_repo_checks(spec)
            if not ok:
                print(f"[FAIL] {spec.name}: pre-push checks failed:\n{msg}")
                rc = 1
                continue

        target_branch = remote_branch_name(spec)
        refspec = f"HEAD:refs/heads/{target_branch}"
        if args.dry_run:
            print(f"[DRY]  {spec.name}: git -C {spec.path} push {spec.remote} {refspec}")
            continue

        res = run_git(spec.path, ["push", spec.remote, refspec], check=False)
        if res.returncode != 0:
            detail = (res.stdout + "\n" + res.stderr).strip()
            print(f"[FAIL] {spec.name}: push failed:\n{detail}")
            rc = 1
            continue
        print(f"[PUSH] {spec.name}: pushed {st.ahead} commit(s) to {spec.upstream}")
    return rc


def cmd_bootstrap_git(specs: list[RepoSpec], args: argparse.Namespace) -> int:
    rc = 0
    for spec in specs:
        if not (spec.path / ".git").exists():
            print(f"[FAIL] {spec.name}: missing repository {spec.path}")
            rc = 1
            continue
        if args.dry_run:
            print(f"[DRY]  {spec.name}: set {len(STANDARD_GIT_CONFIG)} git configs + worktree prune")
            continue

        for key, value in STANDARD_GIT_CONFIG.items():
            run_git(spec.path, ["config", "--local", key, value])
        prune_res = run_git(spec.path, ["worktree", "prune", "-v"], check=False)
        pruned = [line for line in prune_res.stdout.splitlines() if line.strip()]
        extra = f" (pruned {len(pruned)} stale worktree(s))" if pruned else ""
        print(f"[OK]   {spec.name}: configured hooks/git hygiene{extra}")
    return rc


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Manage Riff Racer repository fleet.")
    parser.add_argument("--manifest", help="Path to repos.json manifest")
    parser.add_argument(
        "--repo",
        action="append",
        dest="repos",
        help="Filter to specific repo name (repeatable)",
    )

    sub = parser.add_subparsers(dest="command", required=True)

    p_status = sub.add_parser("status", help="Show branch, dirty, ahead/behind, and hook status")
    p_status.add_argument("--no-fetch", action="store_true", help="Skip git fetch before inspecting")
    p_status.add_argument("--json", action="store_true", help="Emit JSON output")
    p_status.set_defaults(func=cmd_status)

    p_check = sub.add_parser("check", help="Run configured repo rules/tests across repos")
    p_check.set_defaults(func=cmd_check)

    p_sync = sub.add_parser("sync", help="Fetch and rebase repos onto configured upstreams")
    p_sync.add_argument("--no-fetch", action="store_true", help="Skip git fetch before rebasing")
    p_sync.add_argument(
        "--autostash", action="store_true", help="Pass --autostash when rebasing dirty trees"
    )
    p_sync.set_defaults(func=cmd_sync)

    p_push = sub.add_parser("push", help="Validate checks and push ahead repos to upstreams")
    p_push.add_argument("--dry-run", action="store_true", help="Print push actions without pushing")
    p_push.add_argument("--allow-dirty", action="store_true", help="Allow pushing dirty worktrees")
    p_push.add_argument("--skip-check", action="store_true", help="Skip manifest checks before push")
    p_push.set_defaults(func=cmd_push)

    p_boot = sub.add_parser("bootstrap-git", help="Apply standard local git config and prune worktrees")
    p_boot.add_argument("--dry-run", action="store_true", help="Preview changes without modifying config")
    p_boot.set_defaults(func=cmd_bootstrap_git)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        manifest_path = resolve_manifest_path(args.manifest)
        specs = load_manifest(manifest_path, args.repos)
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return args.func(specs, args)


if __name__ == "__main__":
    raise SystemExit(main())
