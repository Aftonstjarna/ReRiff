#!/usr/bin/env python3
"""Mechanical enforcement checks for ReRiff repository invariants."""
from __future__ import annotations

import argparse
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]

SKIP_DIRS = {
    ".git",
    "build",
    "dist",
    "vendor",
    "node_modules",
    "__pycache__",
    "Decomp",
    "obj",
    "bin",
}

HARDWARE_OR_MANUAL_TESTS = {
    "ExperimentalMenu/test_antialiasing.c",
    "ExperimentalMenu/test_cjk_hd_metrics.c",
    "ExperimentalMenu/test_engine.c",
    "ExperimentalMenu/test_flac_sample_rate.c",
    "ExperimentalMenu/test_font_components.c",
    "ExperimentalMenu/test_latin_fonts.c",
    "ExperimentalMenu/test_load.c",
    "ExperimentalMenu/test_mods_vfs.c",
    "ExperimentalMenu/test_native_archive.c",
    "ExperimentalMenu/test_restart_game.c",
    "ExperimentalMenu/test_sign_strips.c",  # race_culling_sign_tick disabled for now
    "ExperimentalMenu/test_text_entry_native.c",
    "ExperimentalMenu/test_unicode_trace.c",
    "NativeLauncher/test_controls.c",
    "NativeLauncher/test_linux_server.c",
    "NativeLauncher/test_notification.c",
    "NativeLauncher/test_skip_game.c",
    "NativeLauncher/test_song_sync.c",
    "NativeLauncher/test_stop_server.c",
    "NativeLauncher/test_update_download.c",
    "NativeLauncher/test_update_handoff.c",
}

PERSONAL_PATH_RE = re.compile(
    "(/" + "home/[a-zA-Z0-9._-]+|/var/" + "home/[a-zA-Z0-9._-]+|/tmp/" + "opencode|C:\\\\\\\\Users\\\\\\\\|C:\\\\Users\\\\)"
)
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+(?:-beta\.[1-9]\d*)?$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)#?\s]+)(?:#[^)\s]*)?\)")
FENCED_CODE_RE = re.compile(r"```.*?```", re.DOTALL)
INLINE_CODE_RE = re.compile(r"`[^`\n]+`")
AI_DISCLOSURE_RE = re.compile(r"\b(?:ai disclosure|ai coding assistance|ai assistance)\b", re.IGNORECASE)
FORBIDDEN_ASSET_EXTS = {
    ".exe",
    ".dll",
    ".so",
    ".win",
    ".dat",
    ".ogg",
    ".mp3",
    ".flac",
    ".wav",
    ".m4a",
    ".kpf",
    ".pak",
    ".wad",
    ".zip",
    ".7z",
    ".rar",
}
GAME_HASH_CONSUMERS = (
    "ExperimentalMenu/engine_menu.c",
    "ClientConfig/NativeReelBridge.cs",
    "Patcher/LanguageComponent.cs",
    "NativeLinux/native_common.hpp",
    "ExperimentalMenu/install_engine.py",
    "ExperimentalMenu/setup_client.py",
)

ALLOWED_MARKDOWN_FILES = {
    "README.md",
    "RELEASE-NOTES.md",
    "MODLOG.md",
    "images/README.md",
    "images/prompts/README.md",
    "NativeLinux/reference/vehicle-behavior/README.md",
    "NativeLinux/third_party/README.md",
}


def _iter_repo_files(root: Path, suffixes: set[str]) -> list[Path]:
    files: list[Path] = []
    for path in sorted(root.rglob("*")):
        rel = path.relative_to(root)
        if any(part in SKIP_DIRS for part in rel.parts):
            continue
        if path.is_file() and path.suffix in suffixes:
            files.append(path)
    return files


def check_launcher_standalone(root: Path) -> list[str]:
    errors: list[str] = []
    launcher_dir = root / "NativeLauncher"
    if not launcher_dir.is_dir():
        return ["NativeLauncher directory is missing"]
    include_re = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE)
    forbidden = ("ExperimentalMenu", "ServerSync", "ClientConfig", "docker")
    for path in sorted(list(launcher_dir.glob("*.c")) + list(launcher_dir.glob("*.h"))):
        text = path.read_text(encoding="utf-8", errors="ignore")
        for match in include_re.finditer(text):
            target = match.group(1)
            if any(part in target for part in forbidden):
                errors.append(f"{path.relative_to(root)}: forbidden cross-component include '{target}'")
    return errors


def check_client_config_no_game_exe(root: Path) -> list[str]:
    errors: list[str] = []
    csproj = root / "ClientConfig" / "ClientConfig.csproj"
    if csproj.is_file():
        xml_root = ET.fromstring(csproj.read_text(encoding="utf-8"))
        for el in xml_root.iter():
            for key, val in el.attrib.items():
                if "Game.exe" in val:
                    errors.append(f"ClientConfig/ClientConfig.csproj: attribute {key} references Game.exe")
            if el.text and "Game.exe" in el.text:
                errors.append("ClientConfig/ClientConfig.csproj: element text references Game.exe")
    else:
        errors.append("ClientConfig/ClientConfig.csproj is missing")

    build_py = root / "scripts" / "build-client-config.py"
    if build_py.is_file():
        for lineno, line in enumerate(build_py.read_text(encoding="utf-8").splitlines(), 1):
            if "Game.exe" in line:
                errors.append(f"scripts/build-client-config.py:{lineno}: references Game.exe")
    else:
        errors.append("scripts/build-client-config.py is missing")
    return errors


def check_client_config_compile_sync(root: Path) -> list[str]:
    errors: list[str] = []
    csproj = root / "ClientConfig" / "ClientConfig.csproj"
    build_py = root / "scripts" / "build-client-config.py"
    if not csproj.is_file() or not build_py.is_file():
        return errors

    xml_root = ET.fromstring(csproj.read_text(encoding="utf-8"))
    cs_files = {
        (csproj.parent / el.attrib["Include"].replace("\\", "/")).resolve().relative_to(root.resolve()).as_posix()
        for el in xml_root.iter()
        if el.tag.endswith("Compile") and "Include" in el.attrib
    }
    py_files = set(re.findall(r"root/'([^']+\.cs)'", build_py.read_text(encoding="utf-8")))
    for missing in sorted(cs_files - py_files):
        errors.append(f"Compile list drift: '{missing}' is in ClientConfig.csproj but missing from scripts/build-client-config.py")
    for extra in sorted(py_files - cs_files):
        errors.append(f"Compile list drift: '{extra}' is in scripts/build-client-config.py but missing from ClientConfig.csproj")
    return errors


def check_version_format(root: Path) -> list[str]:
    version_path = root / "VERSION"
    if not version_path.is_file():
        return ["VERSION file is missing"]
    version = version_path.read_text(encoding="utf-8").strip()
    if not VERSION_RE.match(version):
        return [f"VERSION '{version}' must match X.Y.Z or X.Y.Z-beta.N"]
    return []


def check_release_notes_summary(root: Path) -> list[str]:
    version_path = root / "VERSION"
    notes_path = root / "RELEASE-NOTES.md"
    if not version_path.is_file() or not notes_path.is_file():
        return ["VERSION or RELEASE-NOTES.md is missing"]
    version = version_path.read_text(encoding="utf-8").strip()
    source = notes_path.read_text(encoding="utf-8")

    sys.path.insert(0, str(root / "packaging"))
    try:
        from release_notes import release_notes
        section = release_notes(source, version)
    except Exception as exc:
        return [f"RELEASE-NOTES.md section for {version} invalid: {exc}"]
    finally:
        if sys.path and sys.path[0] == str(root / "packaging"):
            sys.path.pop(0)

    errors: list[str] = []
    if "## In-game summary" not in section:
        errors.append(f"RELEASE-NOTES.md ({version}): missing '## In-game summary' heading")
        return errors
    after_summary = section.split("## In-game summary", 1)[1]
    if "## Full release notes" not in after_summary:
        errors.append(f"RELEASE-NOTES.md ({version}): '## In-game summary' must be followed by '## Full release notes'")
    summary_body = after_summary.split("## ", 1)[0]
    bullets = [line[2:].strip() for line in summary_body.splitlines() if line.startswith("- ")]
    if not (1 <= len(bullets) <= 3):
        errors.append(f"RELEASE-NOTES.md ({version}): expected 1..3 summary bullets, got {len(bullets)}")
    for bullet in bullets:
        if any(ord(ch) > 127 for ch in bullet):
            errors.append(f"RELEASE-NOTES.md ({version}): non-ASCII character in summary bullet '{bullet}'")
        if len(bullet) > 72:
            errors.append(f"RELEASE-NOTES.md ({version}): summary bullet exceeds 72 chars ({len(bullet)}): '{bullet}'")
    return errors


def check_vanilla_reference(root: Path) -> list[str]:
    ref_path = root / "packaging" / "vanilla-reference.json"
    if not ref_path.is_file():
        return ["packaging/vanilla-reference.json is missing"]
    try:
        data = json.loads(ref_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        return [f"packaging/vanilla-reference.json invalid JSON: {exc}"]

    errors: list[str] = []
    if data.get("source", {}).get("app_id") != 351990:
        errors.append("packaging/vanilla-reference.json: source.app_id must be 351990")
    files = data.get("files", {})
    for required in ("Game.exe", "Parse.NetFx45.dll", "Parse.dll", "ParseOctane.dll"):
        entry = files.get(required)
        if not isinstance(entry, dict):
            errors.append(f"packaging/vanilla-reference.json: missing entry '{required}'")
            continue
        sha = entry.get("sha256", "")
        size = entry.get("size")
        if not isinstance(sha, str) or not SHA256_RE.match(sha):
            errors.append(f"packaging/vanilla-reference.json: invalid sha256 for '{required}'")
        if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
            errors.append(f"packaging/vanilla-reference.json: invalid size for '{required}'")
    if errors:
        return errors

    game_sha = files["Game.exe"]["sha256"]
    for rel in GAME_HASH_CONSUMERS:
        consumer = root / rel
        if consumer.is_file() and game_sha not in consumer.read_text(encoding="utf-8", errors="ignore"):
            errors.append(f"{rel}: missing Game.exe sha256 matching packaging/vanilla-reference.json")

    lang_cs = root / "Patcher" / "LanguageComponent.cs"
    if lang_cs.is_file():
        lang_text = lang_cs.read_text(encoding="utf-8", errors="ignore")
        for required in ("Game.exe", "Parse.NetFx45.dll", "Parse.dll", "ParseOctane.dll"):
            sha = files[required]["sha256"]
            if sha not in lang_text:
                errors.append(
                    f"Patcher/LanguageComponent.cs: missing {required} sha256 matching packaging/vanilla-reference.json"
                )
    return errors


def check_native_patch_guards(root: Path) -> list[str]:
    errors: list[str] = []
    em_dir = root / "ExperimentalMenu"
    if not em_dir.is_dir():
        return errors
    guard_re = re.compile(r"(memcmp|validate|match|expected|guard|orig)", re.IGNORECASE)
    for path in sorted(list(em_dir.glob("*.c")) + list(em_dir.glob("*.h"))):
        if path.name.startswith("test_"):
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        if "VirtualProtect" in text and not guard_re.search(text):
            errors.append(f"{path.relative_to(root)}: uses VirtualProtect without byte-guard validation")
    return errors


def check_native_tests_registered(root: Path) -> list[str]:
    errors: list[str] = []
    cc_path = root / ".github" / "workflows" / "client-checks.yml"
    lc_path = root / ".github" / "workflows" / "launcher-checks.yml"
    wf_text = ""
    if cc_path.is_file():
        wf_text += cc_path.read_text(encoding="utf-8", errors="ignore")
    if lc_path.is_file():
        wf_text += "\n" + lc_path.read_text(encoding="utf-8", errors="ignore")
    if not wf_text:
        return errors

    for directory in ("ExperimentalMenu", "NativeLauncher"):
        subdir = root / directory
        if not subdir.is_dir():
            continue
        for path in sorted(subdir.glob("test_*.c")):
            rel = path.relative_to(root).as_posix()
            if rel not in wf_text and rel not in HARDWARE_OR_MANUAL_TESTS:
                errors.append(f"{rel}: unregistered native test; add to CI workflow or HARDWARE_OR_MANUAL_TESTS")
    return errors


def check_no_personal_paths(root: Path, strict_docs: bool = True) -> list[str]:
    errors: list[str] = []
    exts = {".c", ".h", ".cpp", ".hpp", ".cs", ".py", ".sh", ".yml", ".yaml", ".json", ".csproj"}
    if strict_docs:
        exts.add(".md")
    for path in _iter_repo_files(root, exts):
        rel = path.relative_to(root).as_posix()
        if rel == "MODLOG.md":
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for lineno, line in enumerate(text.splitlines(), 1):
            if PERSONAL_PATH_RE.search(line):
                errors.append(f"{rel}:{lineno}: personal local path detected")
    return errors


def check_no_stray_markdown(root: Path) -> list[str]:
    errors: list[str] = []
    for path in _iter_repo_files(root, {".md"}):
        rel = path.relative_to(root).as_posix()
        if rel not in ALLOWED_MARKDOWN_FILES:
            errors.append(f"{rel}: stray Markdown file outside ALLOWED_MARKDOWN_FILES; document in wiki instead")
    return errors


def _clean_git_env() -> dict[str, str]:
    env = dict(os.environ)
    for key in (
        "GIT_DIR",
        "GIT_WORK_TREE",
        "GIT_INDEX_FILE",
        "GIT_OBJECT_DIRECTORY",
        "GIT_ALTERNATE_OBJECT_DIRECTORIES",
        "GIT_COMMON_DIR",
    ):
        env.pop(key, None)
    return env


def check_no_forbidden_assets(root: Path) -> list[str]:
    errors: list[str] = []
    paths: list[str]
    if (root / ".git").exists():
        res = subprocess.run(
            ["git", "-C", str(root), "ls-files"],
            capture_output=True,
            text=True,
            check=False,
            env=_clean_git_env(),
        )
        if res.returncode != 0:
            return [f"git ls-files failed: {res.stderr.strip()}"]
        paths = [line.strip() for line in res.stdout.splitlines() if line.strip()]
    else:
        paths = [path.relative_to(root).as_posix() for path in _iter_repo_files(root, set())]
        if not paths:
            for path in sorted(root.rglob("*")):
                rel = path.relative_to(root)
                if any(part in SKIP_DIRS for part in rel.parts):
                    continue
                if path.is_file():
                    paths.append(rel.as_posix())
    for rel in paths:
        if rel.startswith(("build/", "dist/")):
            errors.append(f"{rel}: tracked build/dist artifact is forbidden")
            continue
        if Path(rel).suffix.lower() in FORBIDDEN_ASSET_EXTS:
            errors.append(f"{rel}: forbidden binary, archive, or audio asset in repository")
    return errors


def check_python_syntax(root: Path) -> list[str]:
    errors: list[str] = []
    for path in _iter_repo_files(root, {".py"}):
        rel = path.relative_to(root).as_posix()
        try:
            ast.parse(path.read_text(encoding="utf-8"), filename=rel)
        except SyntaxError as exc:
            errors.append(f"{rel}:{exc.lineno}: Python syntax error: {exc.msg}")
    return errors


def check_readme_disclosure(root: Path) -> list[str]:
    readme = root / "README.md"
    if not readme.is_file():
        return []
    text = readme.read_text(encoding="utf-8", errors="ignore")
    if not AI_DISCLOSURE_RE.search(text):
        return ["README.md: missing AI-assistance disclosure"]
    return []


def check_markdown_links(root: Path) -> list[str]:
    errors: list[str] = []
    for path in _iter_repo_files(root, {".md"}):
        rel = path.relative_to(root).as_posix()
        raw = path.read_text(encoding="utf-8", errors="ignore")
        text = INLINE_CODE_RE.sub("", FENCED_CODE_RE.sub("", raw))
        for match in LINK_RE.finditer(text):
            target = match.group(1)
            if "://" in target or target.startswith("mailto:") or target.startswith("#"):
                continue
            resolved = (path.parent / target).resolve()
            if not resolved.exists():
                errors.append(f"{rel}: broken relative markdown link '{target}'")
    return errors


def run_all_checks(root: Path, strict_docs: bool = True) -> list[str]:
    errors: list[str] = []
    errors.extend(check_launcher_standalone(root))
    errors.extend(check_client_config_no_game_exe(root))
    errors.extend(check_client_config_compile_sync(root))
    errors.extend(check_version_format(root))
    errors.extend(check_release_notes_summary(root))
    errors.extend(check_vanilla_reference(root))
    errors.extend(check_native_patch_guards(root))
    errors.extend(check_native_tests_registered(root))
    errors.extend(check_no_forbidden_assets(root))
    errors.extend(check_python_syntax(root))
    errors.extend(check_no_personal_paths(root, strict_docs=True if strict_docs else False))
    errors.extend(check_no_stray_markdown(root))
    errors.extend(check_markdown_links(root))
    errors.extend(check_readme_disclosure(root))
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--strict-docs", action="store_true", help="Deprecated no-op; doc checks are always enabled")
    args = parser.parse_args()
    errors = run_all_checks(args.root.resolve(), strict_docs=True)
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    print("All repo rule checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
