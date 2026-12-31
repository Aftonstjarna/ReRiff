#!/usr/bin/env python3
"""Unit tests for mechanical repository rule checks in check_repo_rules.py."""
from __future__ import annotations

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_repo_rules as rules


def _write(base: Path, rel: str, content: str) -> Path:
    path = base / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")
    return path


class RepoRulesTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_launcher_standalone(self) -> None:
        _write(self.root, "NativeLauncher/launcher.c", '#include "config.h"\n')
        self.assertEqual(rules.check_launcher_standalone(self.root), [])
        _write(self.root, "NativeLauncher/bad.c", '#include "../ExperimentalMenu/vsync.h"\n')
        self.assertTrue(rules.check_launcher_standalone(self.root))

    def test_client_config_no_game_exe_and_compile_sync(self) -> None:
        _write(
            self.root,
            "ClientConfig/ClientConfig.csproj",
            '<Project><ItemGroup><Compile Include="A.cs" /></ItemGroup></Project>',
        )
        _write(
            self.root,
            "scripts/build-client-config.py",
            "files = [str(root/'ClientConfig/A.cs')]\n",
        )
        self.assertEqual(rules.check_client_config_no_game_exe(self.root), [])
        self.assertEqual(rules.check_client_config_compile_sync(self.root), [])

        _write(
            self.root,
            "ClientConfig/ClientConfig.csproj",
            '<Project><ItemGroup><Compile Include="A.cs" /><Compile Include="B.cs" />'
            '<Reference Include="Game.exe" /></ItemGroup></Project>',
        )
        self.assertTrue(rules.check_client_config_no_game_exe(self.root))
        self.assertTrue(rules.check_client_config_compile_sync(self.root))

    def test_version_and_release_notes_summary(self) -> None:
        repo_root = Path(__file__).resolve().parents[1]
        (self.root / "packaging").mkdir(parents=True, exist_ok=True)
        (self.root / "packaging" / "release_notes.py").write_text(
            (repo_root / "packaging" / "release_notes.py").read_text(encoding="utf-8"),
            encoding="utf-8",
        )
        _write(self.root, "VERSION", "1.5.0-beta.11\n")
        _write(
            self.root,
            "RELEASE-NOTES.md",
            "# ReRiff 1.5.0-beta.11 - Title\n\n"
            "## In-game summary\n\n"
            "- Bullet one.\n"
            "- Bullet two.\n\n"
            "## Full release notes\n\n"
            "- Detailed item.\n",
        )
        self.assertEqual(rules.check_version_format(self.root), [])
        self.assertEqual(rules.check_release_notes_summary(self.root), [])

        _write(self.root, "VERSION", "1.5.0-1\n")
        self.assertTrue(rules.check_version_format(self.root))

        _write(self.root, "VERSION", "1.5.0-beta.11\n")
        _write(
            self.root,
            "RELEASE-NOTES.md",
            "# ReRiff 1.5.0-beta.11 - Title\n\n"
            "## In-game summary\n\n"
            "- 1.\n- 2.\n- 3.\n- 4.\n",
        )
        errs = rules.check_release_notes_summary(self.root)
        self.assertTrue(any("1..3" in e for e in errs))
        self.assertTrue(any("Full release notes" in e for e in errs))

        _write(
            self.root,
            "RELEASE-NOTES.md",
            "# ReRiff 1.5.0-beta.11 - Title\n\n"
            "## In-game summary\n\n"
            f"- {'x' * 73}\n\n"
            "## Full release notes\n",
        )
        self.assertTrue(rules.check_release_notes_summary(self.root))

    def test_vanilla_reference(self) -> None:
        valid = {
            "source": {"app_id": 351990},
            "files": {
                name: {"size": 100, "sha256": "a" * 64}
                for name in ("Game.exe", "Parse.NetFx45.dll", "Parse.dll", "ParseOctane.dll")
            },
        }
        _write(self.root, "packaging/vanilla-reference.json", json.dumps(valid))
        self.assertEqual(rules.check_vanilla_reference(self.root), [])
        _write(self.root, "ExperimentalMenu/engine_menu.c", f'const char *h = "{"a" * 64}";\n')
        _write(
            self.root,
            "Patcher/LanguageComponent.cs",
            f'var ok = new[]{{ "{ "a" * 64 }" }};\n',
        )
        self.assertEqual(rules.check_vanilla_reference(self.root), [])
        _write(self.root, "ExperimentalMenu/engine_menu.c", f'const char *h = "{"b" * 64}";\n')
        self.assertTrue(any("engine_menu.c" in e for e in rules.check_vanilla_reference(self.root)))
        _write(self.root, "ExperimentalMenu/engine_menu.c", f'const char *h = "{"a" * 64}";\n')
        valid["source"]["app_id"] = 1
        _write(self.root, "packaging/vanilla-reference.json", json.dumps(valid))
        self.assertTrue(rules.check_vanilla_reference(self.root))

    def test_native_patch_guards_and_tests_registered(self) -> None:
        _write(self.root, "ExperimentalMenu/good.h", "int validate_good(){ VirtualProtect(0,1,4,0); return 1; }\n")
        self.assertEqual(rules.check_native_patch_guards(self.root), [])
        _write(self.root, "ExperimentalMenu/bad.h", "int patch_it(){ VirtualProtect(0,1,4,0); return 1; }\n")
        self.assertTrue(rules.check_native_patch_guards(self.root))

        _write(self.root, ".github/workflows/client-checks.yml", "ExperimentalMenu/test_ok.c\n")
        _write(self.root, ".github/workflows/launcher-checks.yml", "NativeLauncher/test_ok.c\n")
        _write(self.root, "ExperimentalMenu/test_ok.c", "int main(void){return 0;}\n")
        _write(self.root, "NativeLauncher/test_ok.c", "int main(void){return 0;}\n")
        self.assertEqual(rules.check_native_tests_registered(self.root), [])
        _write(self.root, "ExperimentalMenu/test_unregistered.c", "int main(void){return 0;}\n")
        self.assertTrue(rules.check_native_tests_registered(self.root))

    def test_personal_paths_and_markdown_links(self) -> None:
        _write(self.root, "scripts/ok.py", "print('clean')\n")
        self.assertEqual(rules.check_no_personal_paths(self.root), [])
        _write(self.root, "scripts/leak.py", "p = '" + "/" + "home/alice/secret'\n")
        self.assertTrue(rules.check_no_personal_paths(self.root))

        _write(self.root, "README.md", "[License](LICENSE)\n")
        _write(self.root, "LICENSE", "MIT\n")
        self.assertEqual(rules.check_markdown_links(self.root), [])
        _write(self.root, "RELEASE-NOTES.md", "See `" + "/" + "home/alice/work`\n")
        self.assertTrue(rules.check_no_personal_paths(self.root))
        _write(self.root, "README.md", "[Missing](NOPE.md)\n")
        self.assertTrue(rules.check_markdown_links(self.root))
        _write(
            self.root,
            "README.md",
            "Inline `[Ignored](NOPE.md)` and `#anchor` [ok](#section).\n"
            "```md\n[AlsoIgnored](NOPE2.md)\n```\n",
        )
        self.assertEqual(rules.check_markdown_links(self.root), [])

    def test_no_forbidden_assets(self) -> None:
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
        subprocess.run(["git", "init", str(self.root)], check=True, capture_output=True, env=env)
        _write(self.root, "README.md", "# Clean\n")
        _write(self.root, "bad.exe", "MZ")
        _write(self.root, "track.ogg", "OggS")
        _write(self.root, "dist/out.txt", "artifact")
        subprocess.run(["git", "-C", str(self.root), "add", "-f", "README.md"], check=True, capture_output=True, env=env)
        self.assertEqual(rules.check_no_forbidden_assets(self.root), [])
        subprocess.run(
            ["git", "-C", str(self.root), "add", "-f", "bad.exe", "track.ogg", "dist/out.txt"],
            check=True,
            capture_output=True,
            env=env,
        )
        errs = rules.check_no_forbidden_assets(self.root)
        self.assertTrue(any("bad.exe" in e for e in errs))
        self.assertTrue(any("track.ogg" in e for e in errs))
        self.assertTrue(any("dist/out.txt" in e for e in errs))

    def test_python_syntax_and_readme_disclosure(self) -> None:
        _write(self.root, "scripts/good.py", "def ok():\n    return 1\n")
        self.assertEqual(rules.check_python_syntax(self.root), [])
        _write(self.root, "scripts/bad.py", "def broken(:\n")
        self.assertTrue(any("bad.py" in e for e in rules.check_python_syntax(self.root)))

        _write(self.root, "README.md", "# ReRiff\n\nNo note here.\n")
        self.assertTrue(rules.check_readme_disclosure(self.root))
        _write(self.root, "README.md", "# ReRiff\n\n> **AI Disclosure:** Built with AI coding assistance.\n")
        self.assertEqual(rules.check_readme_disclosure(self.root), [])

    def test_no_stray_markdown(self) -> None:
        _write(self.root, "README.md", "# ReRiff\n")
        self.assertEqual(rules.check_no_stray_markdown(self.root), [])
        _write(self.root, "STATUS-handoff.md", "# Handoff\n")
        _write(self.root, "AGENTS.md", "# Guide\n")
        errs = rules.check_no_stray_markdown(self.root)
        self.assertEqual(len(errs), 2)
        self.assertTrue(any("STATUS-handoff.md" in e for e in errs))
        self.assertTrue(any("AGENTS.md" in e for e in errs))


if __name__ == "__main__":
    unittest.main()
