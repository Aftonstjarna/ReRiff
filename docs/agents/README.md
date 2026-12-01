# Agent guide index

This file routes documentation and validation. The component `AGENTS.md` files
hold implementation-specific rules; the wiki holds user-facing and shared
project documentation.

## Wiki-first documentation

Check the [ReRiff wiki](https://github.com/Aftonstjarna/ReRiff/wiki) before
adding or expanding a repository Markdown file. Do not create a new `.md` for a
feature, a joint project or a user-facing change when an existing wiki page can
hold it. Repository Markdown is reserved for agent instructions, validation policy,
durable internal contracts and component READMEs. Internal architecture, port and
decomp notes live in the wiki [developer guides](https://github.com/Aftonstjarna/ReRiff/wiki/Developers).
Research notes live in the wiki [Research notes](https://github.com/Aftonstjarna/ReRiff/wiki/Research).

| Topic | Update |
| --- | --- |
| Internal architecture, port, decomp or implementation notes | [Developer guides](https://github.com/Aftonstjarna/ReRiff/wiki/Developers) |
| Research notes, original-byte evidence, investigation limits | [Research notes](https://github.com/Aftonstjarna/ReRiff/wiki/Research); publish with `scripts/publish-research.sh` |
| Install, update, uninstall, restore original files | [Installation](https://github.com/Aftonstjarna/ReRiff/wiki/Installation), [Updates](https://github.com/Aftonstjarna/ReRiff/wiki/Updates), [Restoring original files](https://github.com/Aftonstjarna/ReRiff/wiki/Restoring-original-files) |
| Launcher and in-game settings | [Launcher and in-game settings](https://github.com/Aftonstjarna/ReRiff/wiki/Launcher-and-in-game-settings) |
| Graphics, culling, free look, photo mode | [Graphics](https://github.com/Aftonstjarna/ReRiff/wiki/Graphics) |
| Mods, mod loader, asset overrides | [Mods](https://github.com/Aftonstjarna/ReRiff/wiki/Mods), [Mod loader](https://github.com/Aftonstjarna/ReRiff/wiki/Mod-loader) |
| Music search and beta features | [Music search and beta features](https://github.com/Aftonstjarna/ReRiff/wiki/Music-search-and-beta-features) |
| Last.fm, ListenBrainz, Libre.fm | [Last.fm](https://github.com/Aftonstjarna/ReRiff/wiki/Last.fm) |
| Servers, singleplayer, progression transport | [Servers and singleplayer](https://github.com/Aftonstjarna/ReRiff/wiki/Servers-and-singleplayer) |
| Server administration, Docker, LAN | [Server administration](https://github.com/Aftonstjarna/ReRiff/wiki/Server-administration) |
| Leaderboards and ghosts | [Leaderboards and ghosts](https://github.com/Aftonstjarna/ReRiff/wiki/Leaderboards-and-ghosts) |
| Progression and balance | [Progression and balance](https://github.com/Aftonstjarna/ReRiff/wiki/Progression-and-balance) |
| Build, release, repository history | [Building and releasing](https://github.com/Aftonstjarna/ReRiff/wiki/Building-and-releasing) |
| Original-game reconstruction, Linux port, research | [Original game research](https://github.com/Aftonstjarna/ReRiff/wiki/Original-game-research) |
| Proton and runtime tests | [Proton runtime tests](https://github.com/Aftonstjarna/ReRiff/wiki/Proton-runtime-tests) |
| Troubleshooting | [Troubleshooting](https://github.com/Aftonstjarna/ReRiff/wiki/Troubleshooting) |
| Audio analysis and M4A | [Audio analysis and M4A](https://github.com/Aftonstjarna/ReRiff/wiki/Audio-analysis-and-M4A) |
| Stable release optimization gate | [`stable-release-optimization.md`](stable-release-optimization.md) |
| Live objective, decisions and next move | [`STATUS-handoff.md`](../../STATUS-handoff.md) |
| Completed change, tests and QA level | [`MODLOG.md`](../../MODLOG.md) |
| Feature compatibility, track and mod set | [`compatibility.md`](compatibility.md) |

Link to authoritative code, scripts and configuration instead of duplicating
their details. A new page needs a durable purpose beyond recording the current
task. When a page does not exist, add it and update `_Sidebar.md`. Clone the wiki
outside the source tree:

```sh
git clone https://github.com/Aftonstjarna/ReRiff.wiki.git /tmp/reriff-wiki
```

When the task asks for user-facing or joint-project documentation, edit the
matching wiki page instead of adding a repository Markdown file. Push the wiki
change when the task authorizes publishing documentation; otherwise report the
proposed page change. A test run, a build result or a live gameplay caveat
belongs in the task report, not as a new wiki page.

## Stable release gate

Before promoting a prerelease to stable, run the optimization pass in
[`stable-release-optimization.md`](stable-release-optimization.md). It covers
launcher cold/warm start, game launch and load times, track generation, mod and
font initialization, music search/index latency, caches and release payload
sizes. Record the medians in `MODLOG.md` and `STATUS-handoff.md`; resolve or
explicitly accept any regression over 10%.

## Joint projects

A joint project affects more than one component. Read both component guides,
keep the change coordinated, and update the matching wiki page instead of adding
a repository Markdown file.

| Area | Components | Wiki page |
| --- | --- | --- |
| `Shared/` | Client and server | The page for the feature being shared |
| `Progression/` | Server balance policy plus `ClientConfig/` and `ExperimentalMenu/` UI | [Progression and balance](https://github.com/Aftonstjarna/ReRiff/wiki/Progression-and-balance) |
| Wire protocol, discovery, checkpoints | Client and server | [Servers and singleplayer](https://github.com/Aftonstjarna/ReRiff/wiki/Servers-and-singleplayer), [Server administration](https://github.com/Aftonstjarna/ReRiff/wiki/Server-administration) |
| Installer ownership, archive and receipt formats | `NativeLauncher/`, `packaging/`, `ClientConfig/` | [Installation](https://github.com/Aftonstjarna/ReRiff/wiki/Installation), [Updates](https://github.com/Aftonstjarna/ReRiff/wiki/Updates) |
| Release and channel changes | `packaging/`, `ServerSync/` | [Building and releasing](https://github.com/Aftonstjarna/ReRiff/wiki/Building-and-releasing) |

Shared-format changes must update every consumer in the same coordinated change.
Do not leave a client-only or server-only half behind.

## QA levels

A passing build is evidence, not proof. Name the level a change reached, and do
not describe a lower level as "works".

| Level | Evidence |
| --- | --- |
| 0 | Review only; no build or execution |
| 1 | Affected unit, native or managed test passes |
| 2 | Component build passes; affected native test also passes under Wine |
| 3 | Automated in-game check passes (state assertion or scripted input) |
| 4 | Live playtest on a named track, retention tier and mod set |
| 5 | Clean install, update and rollback check |

Visual, audio and "feel" behavior requires level 4. Record the level and the
command in `MODLOG.md`; record the track, tier and mod set in
[`compatibility.md`](compatibility.md). A level-1 or level-2 pass does not close
a visual or gameplay bug.

## Behavior gate

Before merging a client change, confirm the invariants it can affect:

- The composed Common string count and order stay stock; stock menu labels and
  paint names read the same.
- Every custom car has a unique paint token and its text resolves.
- The player's current road chunk and block progress are never hidden by
  retention or the occluder pass.
- Stock cars, vanilla culling, score-zone rails and type-10 special blocks keep
  vanilla behavior.
- Saves and ghosts load; mod packages stay read-only.
- Every visual experiment has an A/B switch and a trace line that reports what it
  did.
- Patch sites validate expected original bytes and fail closed with a named
  refusal.
- Startup reports the applied patches or the specific refusal.

## Research and evidence

- State the question and the primary source before searching. For ReRiff,
  primary evidence is original game bytes, a log line, decompiled code, an
  upstream commit or a reproducible test; a search snippet or an unverified
  summary is a lead, not proof.
- Do not spawn a research lane for a single file, log line or known-fact lookup;
  answer directly. Use at most two parallel lanes for a broad question, each
  with a distinct angle, file or source scope, and a tool budget; this is a
  research limit, not the recovery coordinator's worker pool. Stop at the
  budget with partial findings and gaps instead of looping.
- Quote exact bytes, log lines, paths or commands. If lanes conflict or evidence
  is missing, record an explicit Unresolved section.
- Run one targeted follow-up only for important gaps. Use a fresh verification
  lane for high-stakes claims.
- For original-game claims, hand the evidence to RiffRacerDecomp; do not turn an
  intentional ReRiff patch into a recovery claim. Write durable findings to
  `reports/` or the wiki Research note and publish with
  `scripts/publish-research.sh`; keep the chat reply to the answer and a link.

## UI review

For launcher and in-game menus, keep the checklist short:

- One primary action per view. Use tabs, radios or selects for mode choices,
  not clusters of buttons.
- Start sections with the heading. No decorative badges, kickers, numbered
  headings or fake telemetry.
- Use sentence case; labels name the function; tooltips state scope, values and
  restart requirements; no filler copy.
- Check contrast, text size and layout at supported resolutions and UI scales,
  and verify the rendered view. Respect reduced motion where the UI animates.

## Validation matrix

Run the checks that cover the change. CI is authoritative; use the matching
workflow for the full list. For local work, start with the subset below.

| Change | Required checks |
| --- | --- |
| Any client behavior change | Run the behavior gate above; record the QA level in `MODLOG.md` and the track/mod context in `compatibility.md` |
| `ExperimentalMenu/` native client | Build with `scripts/build-windows-launcher.py --component client`; compile the relevant `ExperimentalMenu/test_*.c`; run the affected native regression under Wine; run `NativeLauncher/test_lastfm.c` when the change touches shared launcher headers |
| Fast local client loop | `scripts/dev-install-client.py --component notify` builds the native DLL and installs it with content-addressed `.bak/versions` backups; use `--no-install` to build only |
| `ClientConfig/`, `Managed/`, `NewsHeaders/`, `Patcher/` | Build with `scripts/build-client-config.py`; build the affected `ClientConfig/Tests/*.csproj` smoke project; run it |
| `NativeLauncher/` UI, installer, updater, runtime | Build with `--component launcher`; build and run the affected `NativeLauncher/test_*.c`; run `scripts/test_client_update.py`, `scripts/test-linux-installer.py` or `scripts/test_native_client.py` when their paths change |
| `packaging/`, release metadata | `python -m unittest discover -s packaging -p test_release_metadata.py -v`; `scripts/test_client_update.py`; the release workflow for publication |
| `ServerSync/`, `docker/`, `vendor/` | The container workflow and the protocol/checkpoint tests; `scripts/test_multiplayer_transport.py` or `scripts/test_progression_discovery.py` when the wire format moves |
| Server paths, files or local control | `python -m unittest scripts.test_server_identity scripts.test_local_server_lan -v`; run `docker/smoke_test.py` against the rebuilt image |
| `Shared/` | The client and server checks for every consumer |
| Research notes (wiki) | `bash scripts/publish-research.sh NOTE.md`; the decomp coordinator receives the wiki snapshot for triage |
| Client trace inspection | `python scripts/inspect_game_state.py --json`; `--check` fails on skipped road chunks or a refusal after the latest prewarm |
| `.github/workflows/` | The affected workflow's manual dispatch or a pull request run; do not publish from a side branch |

If a required runtime or hardware is genuinely unavailable, say which check
could not run and why. Do not substitute a caveat for a check that could have
been run, and do not describe an inference as a measurement.

## Worktrees and artifacts

- Use one Git worktree per component when work can proceed in parallel. The
  workflow details are in the
  [developer workflow guide](https://github.com/Aftonstjarna/ReRiff/wiki/Developer-Component-workflows).
- A worktree isolates a branch, not two agents editing the same file. When one
  component is split between lanes, name the owning lane for every shared file
  (`race_culling.h`, `string_alias.h`, `CarModComposer.cs`, `RELEASE-NOTES.md`)
  before work starts. One lane owns a shared file at a time.
- Merge in dependency order: shared format, producer, consumer, then docs. Merge
  one lane at a time, rerun the affected checks after each merge, and let the
  integration owner run the behavior gate on the merged tree. A lane's green
  tests are not the merge gate.
- Keep `build/`, `dist/`, backups, game logs, downloaded tools, profiling dumps
  and local captures out of the tracked tree.
- Check free storage before large builds, captures or model/tool downloads.
- Preserve modified and unrelated files. Investigate unfamiliar files before
  deleting or overwriting them.
- Use a separate test game installation per worktree when testing in parallel;
  do not install two candidate DLL sets into the same game at once.
