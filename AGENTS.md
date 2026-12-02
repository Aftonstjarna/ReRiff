# ReRiff agent guide

ReRiff extends Riff Racer with a Windows launcher, an injected native client, a
managed client helper, a compatible server and release packaging.

## Project memory

Read [`STATUS-handoff.md`](STATUS-handoff.md) at the start of a session. Update it
when the objective, a decision, the QA state or the next move changes. Record
each completed change in [`MODLOG.md`](MODLOG.md) with the tests that ran and the
QA level reached. `RELEASE-NOTES.md` is the user-facing record, not the work log.

## Read only what the task needs

Load the guides covering the files you change, plus any nested `AGENTS.md` in
those directories. Do not load every guide by default.

- [`docs/agents/README.md`](docs/agents/README.md) — wiki routing, joint-project
  rules, validation matrix and worktree/artifact policy.
- [`docs/agents/compatibility.md`](docs/agents/compatibility.md) — feature
  compatibility and QA-level matrix. Update the affected row.
- [`ExperimentalMenu/AGENTS.md`](ExperimentalMenu/AGENTS.md) — injected client,
  camera/culling, in-game UI and native game patches.
- [`ClientConfig/AGENTS.md`](ClientConfig/AGENTS.md) — managed helper, saves,
  progression, transports and search.
- [`NativeLauncher/AGENTS.md`](NativeLauncher/AGENTS.md) — launcher, installer,
  updater and Linux runtime.
- [`ServerSync/AGENTS.md`](ServerSync/AGENTS.md) — server compatibility, channel
  promotion and upstream restoration.
- [`packaging/AGENTS.md`](packaging/AGENTS.md) — release metadata, changelog,
  packaging and publication.
- [Research notes](https://github.com/Aftonstjarna/ReRiff/wiki/Research) —
  original evidence, investigation limits and decomp research; publish them
  with `scripts/publish-research.sh`.
- [Developer guides](https://github.com/Aftonstjarna/ReRiff/wiki/Developers) —
  architecture, port, decomp and internal implementation notes.

User-facing guides, setup and shared/cross-component guides belong in the
[ReRiff wiki](https://github.com/Aftonstjarna/ReRiff/wiki), not in new repository
Markdown; component `AGENTS.md` files, `docs/agents/`, durable internal contracts
and component READMEs stay in the repository. Before creating a Markdown file,
read the routing table and wiki-clone instructions in `docs/agents/README.md`
(offline or sandboxed agents can clone `ReRiff.wiki.git` locally).

## Game identity

Riff Racer 1.2.8, Steam app `351990`. The supported `Game.exe` SHA-256 is
`2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`. RVAs, IL
sites, string tokens and offsets are build-specific: record the game hash before
applying, replacing or debugging a patch. The installed client runs under Proton;
native regressions run under Wine. The current local mod set is in
[`STATUS-handoff.md`](STATUS-handoff.md).

## Working rules

- Prefer the game's existing native solution. Inspect original functions,
  controls and behavior before adding a replacement.
- Trace the affected execution path before editing. Reuse existing utilities and
  conventions.
- Address demonstrated failures rather than speculative ones. Make the smallest
  complete change; keep unrelated refactors and formatting out.
- New abstractions or dependencies need a concrete consumer.
- Preserve user changes and unrelated files; never revert or discard uncommitted
  changes. Keep experiments, backups, logs, downloaded tools and build output
  outside the tracked tree. Check free space before large builds or captures.
- Treat the game's `mods` directory and mod packages as read-only inputs. Never
  edit, rename or delete a mod file to make ReRiff accept it; fix the composer
  or send the required export change to the RiffRacer-Customs project.
- Use the repository's pinned toolchain and scripts. Do not modify global
  installs.
- Update affected callers when an interface changes. Preserve `client.ini`, wire
  protocol, save/ghost/archive, installer-receipt and
  `packaging/vanilla-reference.json` contracts unless the task coordinates the
  change.
- Comments explain constraints or non-obvious decisions, not task history.
- Name UI elements by their function. Labels, buttons and menu entries use the
  action or setting name, not a sentence explaining it. Tooltips state the
  setting's scope and effect; rationale and history belong in the wiki.
- Documentation stays concise and factual. Update the existing relevant section
  instead of adding a new feature page. New documents need a durable purpose
  beyond recording the current task; link to authoritative code and
  configuration instead of duplicating them.
- Run the checks that validate the change (see the validation matrix in
  `docs/agents/README.md`) and report what actually ran. Do not skip a check and
  add a caveat, and do not present inferred correctness or performance as
  measured.

## Contracts and publication

- Do not commit, push, tag, publish packages, move release channels or post
  GitHub comments unless asked.
- Use ReRiff's imperative commit style (`Add …`, `Fix …`, `Move …`) without an
  extended body.
- Preserve licensing and author attribution. Do not invent co-author credits.
- Do not write or submit a PR description on your own; write one when the user
  asks. Do not reply to reviewers yourself.
- Keep this file short. Put task-specific detail in the component guides or the
  wiki and update the relevant guide when the implementation changes.
