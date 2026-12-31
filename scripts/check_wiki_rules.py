#!/usr/bin/env python3
"""Mechanical UESP layout, link, anchor, and hygiene checks for the ReRiff wiki."""
from __future__ import annotations

import argparse
from collections import Counter
import os
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

PERSONAL_PATH_RE = re.compile(
    "(/" + "home/[a-zA-Z0-9._-]+|/var/" + "home/[a-zA-Z0-9._-]+|/tmp/" + "opencode|C:\\\\\\\\Users\\\\\\\\|C:\\\\Users\\\\)"
)
LINK_RE = re.compile(r"(!?)\[[^\]]*\]\(([^)\s]+)\)")
HEADING_RE = re.compile(r"^(#{1,6})\s+(.+?)\s*$", re.MULTILINE)
FENCED_CODE_RE = re.compile(r"```.*?```", re.DOTALL)
INLINE_CODE_RE = re.compile(r"`[^`\n]+`")

STALE_REFS = ("STATUS-handoff.md", "docs/agents/README.md", "publish-research.sh")
REQUIRED_INBOUND_ANCHORS = {
    ("Building-and-releasing", "repository-history"),
    ("Mod-loader", "development-loose-assets-and-overflow-merge"),
    ("Progression-and-balance", "multiplayer-prestige"),
}


def github_slug(heading: str, counts: Counter[str]) -> str:
    text = heading.strip().lower()
    text = re.sub(r"`([^`]*)`", r"\1", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", text)
    cleaned = []
    for ch in text:
        if ch.isalnum() or ch in (" ", "-", "_"):
            cleaned.append(ch)
    slug = "".join(cleaned).replace(" ", "-")
    idx = counts[slug]
    counts[slug] += 1
    return slug if idx == 0 else f"{slug}-{idx}"


def collect_headings(text: str) -> set[str]:
    stripped = FENCED_CODE_RE.sub("", text)
    counts: Counter[str] = Counter()
    anchors: set[str] = set()
    for match in HEADING_RE.finditer(stripped):
        anchors.add(github_slug(match.group(2), counts))
    return anchors


def strip_code(text: str) -> str:
    no_fence = FENCED_CODE_RE.sub("", text)
    return INLINE_CODE_RE.sub("", no_fence)


def check_wiki(wiki_dir: Path) -> list[str]:
    if not wiki_dir.is_dir():
        return [f"Wiki directory does not exist: {wiki_dir}"]

    pages = {p.stem: p for p in sorted(wiki_dir.glob("*.md"))}
    if "Home" not in pages or "_Sidebar" not in pages or "Research" not in pages:
        return ["Wiki missing required Home.md, _Sidebar.md, or Research.md"]

    headings_by_page = {
        stem: collect_headings(path.read_text(encoding="utf-8", errors="ignore"))
        for stem, path in pages.items()
    }

    errors: list[str] = []
    hub_linked: set[str] = set()

    for stem, path in pages.items():
        text = path.read_text(encoding="utf-8", errors="ignore")
        prose = strip_code(text)

        # 1. Zero ALL-CAPS slug fragments on non-exempt pages
        if re.search(r"[A-Z]{5,}", stem):
            errors.append(f"{path.name}: filename contains ALL-CAPS segment")

        # 2. Personal paths and stale references
        for lineno, line in enumerate(text.splitlines(), 1):
            if PERSONAL_PATH_RE.search(line):
                errors.append(f"{path.name}:{lineno}: personal local path detected")
            for stale in STALE_REFS:
                if stale in line:
                    errors.append(f"{path.name}:{lineno}: stale reference '{stale}'")

        # 3. Disallowed hardcoded wiki URLs and broken internal links/anchors
        for match in LINK_RE.finditer(FENCED_CODE_RE.sub("", text)):
            is_image = match.group(1) == "!"
            target = match.group(2)
            if is_image:
                if "://" not in target and not (wiki_dir / target).is_file():
                    errors.append(f"{path.name}: missing local image asset '{target}'")
                continue
            if "github.com/Aftonstjarna/ReRiff/wiki" in target:
                errors.append(f"{path.name}: hardcoded wiki URL '{target}' (use relative slug)")
                continue
            if "://" in target or target.startswith("mailto:"):
                continue
            if target.startswith("#"):
                anchor = target[1:]
                if anchor not in headings_by_page[stem]:
                    errors.append(f"{path.name}: broken same-page anchor '#{anchor}'")
                continue

            slug_part, _, anchor = target.partition("#")
            slug_part = slug_part.removesuffix(".md")
            if slug_part not in pages:
                errors.append(f"{path.name}: broken wiki link '{target}'")
                continue
            if stem in ("Home", "_Sidebar", "Research"):
                hub_linked.add(slug_part)
            if anchor and anchor not in headings_by_page[slug_part]:
                errors.append(f"{path.name}: broken anchor '{target}' (missing #{anchor} in {slug_part}.md)")

        # 4. UESP structural requirements
        first_line = next((ln.strip() for ln in text.splitlines() if ln.strip()), "")
        if stem not in ("Home", "_Sidebar"):
            if not first_line.startswith("> [Home](Home)"):
                errors.append(f"{path.name}: missing UESP breadcrumb (> [Home](Home) ...) on first line")

        if stem not in ("_Sidebar", "Research") and "| At a Glance |" not in text and "| Quick Reference |" not in text:
            errors.append(f"{path.name}: missing 'At a Glance' or 'Quick Reference' table")

        h2_count = sum(1 for m in HEADING_RE.finditer(FENCED_CODE_RE.sub("", text)) if len(m.group(1)) == 2)
        if stem not in ("Home", "_Sidebar", "Research") and h2_count >= 2 and "**Contents:**" not in text:
            errors.append(f"{path.name}: missing '**Contents:**' jump bar")

        if stem not in ("Home", "_Sidebar", "Research", "Decomp-progress-log") and "## See also" not in text:
            errors.append(f"{path.name}: missing '## See also' cross-link section")

        # 5. Prose hygiene checks outside code spans
        if re.search(r"\blives(?:\s+in)?\b", prose, re.IGNORECASE):
            errors.append(f"{path.name}: prose contains discouraged 'lives' / 'lives in'")
        if re.search(r"\bsilently\b", prose, re.IGNORECASE):
            errors.append(f"{path.name}: prose contains discouraged 'silently'")
        for banned in ("delve", "it's worth noting", "bottom line"):
            if re.search(rf"\b{re.escape(banned)}\b", prose, re.IGNORECASE):
                errors.append(f"{path.name}: prose contains banned phrase '{banned}'")

    # 6. No orphan pages
    for stem in sorted(pages):
        if stem in ("Home", "_Sidebar"):
            continue
        if stem not in hub_linked:
            errors.append(f"{stem}.md: orphan page not linked from Home, _Sidebar, or Research")

    # 7. Required inbound anchors from code/README/RELEASE-NOTES
    for slug, anchor in sorted(REQUIRED_INBOUND_ANCHORS):
        if slug not in headings_by_page or anchor not in headings_by_page[slug]:
            errors.append(f"{slug}.md: missing required inbound anchor '#{anchor}'")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--wiki-dir",
        type=Path,
        default=None,
        help="Path to wiki checkout (or set RERIFF_WIKI_DIR)",
    )
    args = parser.parse_args()

    wiki_dir = args.wiki_dir
    if wiki_dir is None:
        env = os.environ.get("RERIFF_WIKI_DIR", "").strip()
        if env:
            wiki_dir = Path(env)
        else:
            candidate = ROOT.parent / ".reriff-wiki"
            if candidate.is_dir():
                wiki_dir = candidate

    if wiki_dir is None or not wiki_dir.is_dir():
        print("No ReRiff wiki checkout specified; skipping wiki checks.")
        return 0

    errors = check_wiki(wiki_dir.resolve())
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    print(f"All wiki rule checks passed ({len(list(wiki_dir.glob('*.md')))} files).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
