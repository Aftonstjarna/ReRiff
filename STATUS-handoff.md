# ReRiff status handoff

Read this at the start of a session. It is the live state, not a changelog:
`MODLOG.md` records completed work and `RELEASE-NOTES.md` is the user-facing
record. Update this file when the objective, a decision, the QA state or the
next move changes. The ReRiff wiki is the durable "brain" for ReRiff and its
sister projects — see the [Project-memory](https://github.com/Aftonstjarna/ReRiff/wiki/Project-memory)
page for cross-repo context.

## Current state (headlines)

- **Stable:** `1.4.9`. **Beta:** `1.5.0-beta.11` (cut from
  `reriff/experimental-client`; the release workflow builds and publishes the
  client prerelease and the `ghcr.io/aftonstjarna/reriff:experimental` image).
- The exact-3D-model occluder pass is complete and **QA level 4** (verified live
  on Gackt - Vanilla and other tracks; no side pop-in, no road-surface culling).
- WP1–WP5 (workspace safety, server security, native-launcher security/stability,
  browser admin auth, CI/supply-chain hardening) are done and shipped in beta.10.
- The pre-stable optimization pass (launcher/game/search) is implemented in
  Wave 1 (native) and Wave 2 (managed); **release-build 3-run medians are still
  needed** before any stable promotion.
- Startup work is **committed to `reriff/experimental-client`** (see "Local
  installed game state"): song hashing is parallelized across cores
  (`song_sync.h`), the car/livery compose pass runs once per Apply in the
  launcher (compose cache + `.stat`-on-reuse), the launcher gained a **Mods**
  enable/disable tab (`mods.h`) with multi-select and Delete, and the composed
  car/paint name aliases persist across cache hits. PATTY confirmed live; Wine
  timing medians not measured.
- The beta.10 launcher tab screenshots are refreshed in the README
  (`docs/images/Launcher-*.png`, commit `3b2c7b5`) and the wiki (`e6b5ead`:
  Launcher, Graphics, Last.fm and Mods pages). The popout **Updates…** window
  shot is still missing.
- The analysis-dump diagnostics (`TempoTrace`/`SectionTrace`) live on
  `codex/analysis-dump` and are installed locally, opt-in and off by default.

## Repositories and memory model

| Repo | Visibility | Role |
| --- | --- | --- |
| Aftonstjarna/ReRiff | public | client + server (this wiki) |
| Aftonstjarna/RiffRacer-Customs | public | car/paint/livery editor |
| Aftonstjarna/ReRiff-Fonts | public | independent CJK/Latin font packs |
| Aftonstjarna/RiffRacerDecomp | public | decompilation |
| Aftonstjarna/ReRiff-DAT | private | audio analysis + DAT cache engine |
| Aftonstjarna/ReRiff-dev | private | developer paths/notes |

- **Wiki** = durable context, features, research, decisions.
- **`STATUS-handoff.md`** (this file) = live session state.
- **`MODLOG.md`** = completed-work log.
- **`docs/agents/README.md`** = in-repo agent routing.

## Branches and worktrees

- `reriff/main` — default branch, latest stable (`1.4.9`).
- `reriff/experimental-client` — beta client line (HEAD `3b2c7b5`; includes the
  compose cache, launcher Mods tab, parallelized song hashing and refreshed
  launcher screenshots).
- `reriff/experimental-server` — beta server/container line, tree-identical to
  `reriff/experimental-client` (HEAD `73a8179`).
- `codex/stabilization` — primary working branch (HEAD `3b2c7b5`); worktree
  `/var/home/afton/.dev/ReRiff-worktrees/stabilization` (checked out here).
- `codex/server-security` — server working branch; worktree
  `/var/home/afton/.dev/ReRiff-worktrees/server-security`.
- `codex/analysis-dump` — analysis-dump diagnostics (`3d3d6e2`/`dfb1b17`,
  merged into stabilization at `24b729f`); source of truth for the opt-in
  `TempoTrace.cs` / `SectionTrace.cs` hooks.
- Other `codex/*` and `origin/codex/*` branches are retired/superseded.

## Local installed game state (`/var/home/afton/.local/share/Steam/steamapps/common/Riff Racer`)

Installed client is **development builds**, version marker `1.5.0-beta.9`:

- `ReRiff.Notify.dll` = `1001e737…` (exact-OBB occluder dev build, QA 4)
- `ReRiff.ClientConfig.dll` = `b3ea1cb5…` (signed build with the compose cache,
  `.stat`-on-reuse and persisted car-name aliases; still contains the opt-in
  analysis hooks)
- `ReRiff-Launcher.exe` = `47e0f238…` (Mods tab with multi-select/Delete/progress
  + parallelized song hashing); `ReRiff-Updater.exe` = `fe1b432a…` (unchanged)
- `localserver/ReRiff-ClientHost` = `ad3689be…` (adds the `mod-compose` action)
- `client.ini` enables `trace_sections=1` and `trace_tempo=true`
  (analysis-dump active); dumps go to `analysis-dump/`.
- The game is Riff Racer `1.2.8`, Steam app `351990`.

The diagnostics are opt-in and off by default; they do not change analysis
values. The previous diagnostic `ClientConfig.dll` (`2ef0e30c…`) and previous
launcher (`ee675fa9…`) are backed up under `.bak/versions/`. Use
`scripts/dev-install-client.py --component notify` to iterate the native DLL
without replacing the `ClientConfig.dll` (the script refuses to replace a
diagnostic build unless `--force`).

## What shipped in `1.5.0-beta.10`

- Exact 3D model-bounds occluder (`getModelExtents`) + 3D chunk locator + far-loop
  chunk hiding + rail hiding + zero-sample filtering.
- Customs-style popout **Updates…** window; startup auto-update gated to
  unattended skipped launches (`should_auto_check_on_startup`).
- WP3 launcher hardening: shared Windows argv quoting, UI-thread marshaling,
  private crypto-random staging (`staging_temp.h`) + `updater.c` path checks,
  HTTPS redirect host allowlists (`https_url.h`).
- Container browser admin password + `RERIFF_ADMIN_LOCAL_BYPASS`.
- CI/supply-chain: SHA-pinned Node 24 actions, digest-pinned Docker bases, split
  container publish, Dependabot, expanded CI test discovery.
- Optimization Wave 1 & 2 (see "Stable release gate").

## Stable release gate

Before promoting any prerelease to stable, run the optimization pass in
`docs/agents/stable-release-optimization.md` (launcher cold/warm start, game
launch/load, track generation, mod/font init, music search/index, caches,
payload size) and record 3-run release medians in `MODLOG.md`. Resolve or
explicitly accept any regression over 10%.

- **Wave 1 (native, done, level 2):** launcher INI metadata polling, single
  `HCRYPTPROV` + O(1) song-hash index, per-frame `readable()` MRU cache, linear
  road-chunk triangle bucketing.
- **Wave 2 (managed, done, level 2):** `ModArchiveCache` `.stat` fast path,
  picker search `UnreadableFolders` vs `LimitReached` fix (removes the 1.8 s
  rebuild storm), cached shuffle signature, `Singleplayer` per-class cache.
- **Startup follow-ups (done, level 2, unmeasured):** parallelized song hashing
  (`song_sync.h`), car/livery compose cache (unchanged mods skip the
  decompress+compose+hash pass), `.stat` sidecar materialized on reuse, launcher
  **Mods** enable/disable tab (`mods.h`).
- **Still needed:** the actual timing measurements + a driving replay.

## Decisions

- Keep the composed Common string count/order stock; resolve add-on car names and
  per-car paint text through native synthetic string aliases.
- Give every custom car a unique paint token `<source>_<car>`; do not overwrite
  a stock token such as `alfpack10`.
- Use Strawberry's shuffle-all rule: Fisher-Yates bag, no replacement, refill
  after every other track, exclude the current track.
- Occluders: test exact 3D model bounds (the game's own `getModelExtents`), not
  the visual origin; protect the current/nearest road chunk and the ±160-block
  player window; hide far crossing loops only. Never hide the playable road
  surface under/ahead of the car.
- Keep LB/RB identity-mapped and expose Previous tab / Next tab in the launcher;
  migrate old `none` bindings.
- `readable()` walks multiple committed regions and caches verified ranges only
  within a culling frame, on the thread that reset the cache.
- Documentation is wiki-first; repository Markdown is reserved for agent
  instructions and validation policy.
- Multiplayer progression is trusted-client, not anticheat.
- Treat `mods/` and mod packages as read-only; send export/collision changes to
  RiffRacer-Customs.

## QA state

| Area | Level | Evidence | Open |
| --- | --- | --- | --- |
| Occluder (exact 3D model bounds) | 4 | `getModelExtents` OBB + 3D chunk locator; verified live on Gackt - Vanilla and multiple tracks; no side pop-in or road-surface culling | None (shipped in beta.10) |
| Visual retention 0–10 | 4 | Tiers logged at 10/1/5; road, props, nodes, ramps and buildings retained | Destructible coverage still track-dependent |
| Custom car names | 4 | PATTY visible in the garage; aliases persist across compose-cache hits | Confirm 1967 "Baby" in the garage |
| LB/RB tab switching | 4 | Chart and Recent Tracks switch with the controller | None |
| Shuffle bag | 4 | No-repeat bag consumed and refilled; current track excluded | None |
| Steam virtual keyboard | 4 | Bazzite 45: works in Steam Gaming Mode | Not in KDE desktop mode; desktop players need a physical keyboard |
| Launcher update dialog | 2 | Popout check/install window; startup auto-update gated; 15 native tests + `test_controls` pass | Live install/visual smoke not run |
| Windows package safety | 2 | Streaming extraction cap; argv quoting; UI-thread marshaling; `staging_temp.h` TOCTOU fixes; `updater.c` re-verifies handoff | None |
| Launcher download security | 2 | HTTPS + host allowlists; `INTERNET_FLAG_NO_AUTO_REDIRECT`; bounded redirects | Live update not run |
| Photo-mode HUD toggle | 2 | `test_photo_hud` verifies photo-mode Select drives `race_hud_set_visible` and L3+A/L3+X chord parsing | Live playtest in photo mode pending |
| Server security | 1 | 21 unit tests (paths, headers, local status, admin gating, redaction, request bounds) | Container smoke pending |
| CI supply-chain hardening | 1 | SHA-pinned Node 24 actions; split container publish; digest-pinned bases; Dependabot; 7 native + 5 Python suites added | None |
| Pre-stable optimization (wave 1 & 2) | 2 | Zig `-Wall -Wextra -Werror` builds; 6 launcher + 7 client native regressions; `ModArchiveCacheSmoke`, `PickerSearchSmoke`, singleplayer cache checks pass | Cold/warm timing medians not measured |
| Startup follow-ups (parallel hash, compose cache, Mods tab) | 2 | Zig `-Wall -Wextra -Werror` builds; `test_song_cache`/`test_song_sync`/`test_performance_cache`/`test_mods` + launcher regressions pass under Proton wine; `CarSlotsSmoke`/`LiveryMergeSmoke` pass; real-fixture compose harness writes alias sidecar `C pat PATTY` | Wine timing medians not measured |

QA levels are defined in `AGENTS.md`. A level-1 or level-2 pass does not close a
visual or gameplay bug.

## Next move

1. Measure the **release-build 3-run medians** required by the optimization gate
   (`docs/agents/stable-release-optimization.md`) — launcher cold/warm start,
   game launch/load, mod/font init, music search index, payload size. The
   startup follow-ups (parallel hashing, compose cache, Mods tab) are built and
   installed locally; measure warm launcher/game start against that install.
2. Capture the popout **Updates…** window screenshot — the launcher tab shots
   are already wired into the README and wiki.
3. Decide the **release.yml publish/draft gate** (currently auto-publishes on any
   `VERSION` push, and `launcher` maps to `stable`).

## Risks and limits

- The occluder hides on-road crossings and buildings whose exact model bounds
  intersect the road corridor, not every screen-space blocker; distant roadside
  scenery stays visible.
- The road half-width is assumed to be 6 m; a wider overhang based outside the
  band is not hidden.
- Photo-mode quick toggles (HUD/DOF/Bloom) are intended to work; DOF/Bloom require
  the L3 modifier (`L3+A` / `L3+X`) and the HUD toggle now uses the photo state.
- The road-chunk splitter assumes the captured mesh covers the whole track; a
  short preview track must not leave its chunks in place for a full race.
- Steam virtual-keyboard input works in Steam Gaming Mode on Bazzite 45 but not
  in KDE desktop mode.
- Tall custom collision hulls change pickup trigger dimensions; do not widen the
  pickup gate to hide that.

## Relevant files

- `ExperimentalMenu/race_culling.h` — retention tiers, road chunks, occluders.
- `ExperimentalMenu/race_camera.h` — free-look, photo mode, HUD/DOF/Bloom hotkeys.
- `ExperimentalMenu/postfx.h` — global DOF/Bloom toggles.
- `ExperimentalMenu/string_alias.h` — car and paint-token aliases.
- `ClientConfig/CarModComposer.cs` / `CarModStrings.cs` — paint tokens, aliases.
- `ClientConfig/NativePickerSearch.cs` — shuffle bag, picker snapshot.
- `ClientConfig/ModArchiveCache.cs` — mod archive cache (`.stat` fast path, compose receipts).
- `ClientConfig/ModCarCache.cs` / `LiveryModComposer.cs` — car/livery composition + compose cache.
- `ClientConfig/Singleplayer.cs` — singleplayer storage/class cache.
- `ClientConfig/HudToggle.cs` — managed HUD toggle/set-visible/query.
- `NativeLauncher/launcher.c` / `auto_update.h` / `update_dialog.h` — launcher,
  two-phase update, popout window.
- `NativeLauncher/mods.h` — launcher Mods enable/disable tab.
- `NativeLauncher/song_sync.h` — song identity sync, parallelized hashing.
- `NativeLauncher/command_line.h` / `staging_temp.h` / `https_url.h` — WP3 helpers.
- `NativeLauncher/xinput_proxy.c` / `controls.h` — controller remap, LB/RB.
- `RELEASE-NOTES.md` — beta.10 notes and history.
