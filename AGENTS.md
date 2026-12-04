# ReRiff agent guide

ReRiff extends Riff Racer (Steam app `351990`, build `1.2.8`) with a Windows
launcher, injected native client, managed helper, server and packaging.

## Judgment calls

- Prefer the game's existing native solutions, controls and navigation before
  adding replacements.
- Keep work minimal and strictly within task scope; avoid unrelated refactors.
- Treat game `mods/` packages as read-only; never edit mods to work around a
  composer or loader bug.
- Preserve `client.ini`, wire protocol, save/ghost, installer-receipt and
  frozen-fixture contracts unless the task coordinates all consumers.
- Name UI controls concisely by function (not sentences); tooltips explain
  scope, values and restart requirements.
- Wiki-first: keep user guides and architecture notes in the ReRiff wiki
  rather than creating new Markdown files in the repository.
- Do not commit, push, tag, publish packages, post on GitHub or modify live
  game installs unless asked. Preserve uncommitted changes and unrelated files.
- Run `python scripts/check_repo_rules.py` plus the checks validating your
  change; report only checks that actually ran.
