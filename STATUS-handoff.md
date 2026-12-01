# ReRiff status handoff

Read this at the start of a session. It is the live state, not a changelog:
`MODLOG.md` records completed work and `RELEASE-NOTES.md` is the user-facing
record. Update this file when the objective, a decision, the QA state or the next
move changes.

## Identity

- Branch: `codex/stabilization`, based on `origin/reriff/experimental-client` at `b34cd8f`. The security/stability pass lives here; the client worktree remains `codex/experimental-livery-merge`.
- Client code head: latest commit on this branch. `1.5.0-beta.10` is published,
  carrying the exact-OBB occluder, update window, launcher hardening and the
  Wave 1/2 optimization pass; the stable 1.4.10 backport remains deferred.
- Game: Riff Racer 1.2.8, Steam app `351990`.
- `Game.exe` SHA-256: `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`.
- Installed native `ReRiff.Notify.dll`: `1001e737a6dad81a2ef946f190c4a848e40f42ec389462fce4fdd1fca85cdd92` (dev whole-arch culling; earlier dev builds and beta.9 official `0b75f45e...` backed up in `.bak/versions`).
- Installed managed `ReRiff.ClientConfig.dll`: `6d1effbed761cc0de1c66e1659d235aa4e128bcd84fb767b5787e5e2f4417323` (beta.9).
- Installed launcher: `ff3bcff6f4749feef8c261bc59f2d67aa6e1c3d56516329abee1dd1eb101b36d` (beta.9).
- Installed XInput proxy: `a56522e7f4ad9ab9cad395760e57773a130f26a60ab41cd9c625d0a8232d64cc`.
- Local mod set: `1967-impala-5`, `police-kot`,
  `pulse-arctic-anime-girl-red-pixli`, `sb-patty-5`, `noto-cjk-font`,
  `noto-latin-font`, `reriff-assets`, plus `car-slots.ini`.

## Analysis-dump diagnostics

- Source of truth: branch `codex/analysis-dump` at `3d3d6e2`, with the handoff
  document `reports/ANALYSIS-DUMP-HANDOFF.md` at `dfb1b17`. It adds opt-in
  `SectionTrace.cs` / `TempoTrace.cs` capture for the track-generation pipeline.
- The installed diagnostic `ReRiff.ClientConfig.dll` is
  `2ef0e30c3bb8903c15f43772a8ec32fe65da1c0dda663dda009388fa4717cfe9`;
  `client.ini` currently enables `trace_sections=1` and `trace_tempo=true`.
- Keep `analysis-dump/` and its commercial-audio derivatives out of the
  repository. While diagnostics are installed, use
  `scripts/dev-install-client.py --component notify`; the script refuses to
  replace the diagnostic helper without `--force`.

## Objective

The 30 m corridor flicker was resolved, but the near-building band (up to 22 m
at the car) reintroduced it on "Gackt - Vanilla". That band is removed. Roadside
scenery is back to the narrow road-width rule.

The obstruction hides well, but the fixed 12% screen corridor was still too
wide: it hid 39-46 buildings per sample and made side objects pop back after the
2 s hold. The screen tolerance is now computed from the road half-width plus 8 m
at the road point's depth, so a distant side object gets a much narrower
horizontal tolerance. The 2 s hold remains for real hits. It needs a playtest;
the trace reports `screen_camera=1` when the camera pose was available.

## Stable release gate

Before promoting any prerelease to stable, run the optimization pass in
`docs/agents/stable-release-optimization.md`: launcher cold/warm start, game
launch and load, track generation, mod/font initialization, music search/index
latency, caches and release payload size. Record medians in `MODLOG.md` and this
file. Resolve or explicitly accept any regression over 10%.

Wave 1 of the pre-stable native pass is implemented and unit-tested: the
launcher polls INI metadata before re-hashing content, song sync reuses one
CSP provider and an O(1) hash index, `readable()` uses a per-frame MRU cache
on the frame thread, and the road-chunk splitter buckets triangles in two
linear passes. Cold/warm timings still need to be measured and recorded.

Wave 2 of the pre-stable pass targets the managed `ClientConfig/` helpers: the
mod archive cache reuses a stat-gated sidecar instead of re-hashing the output
`.dat`/`.zip` on every launch, the picker search snapshot no longer re-walks
the whole library on every open just because the SFTP-mounted `AftonRemote`
folder has ~40 permanently-unreadable subfolders, and singleplayer class
queries reuse a per-class cache instead of re-parsing every object per request.
Cold/warm timings on a large library still need to be measured and recorded.

## Progression defaults

The client default balance now matches the packaged server: interval discounts,
20% at level 10, plus five points every five levels, capped at 50%; legacy mode
remains selectable. The local `singleplayer.ini` already had these values, so no
save or profile changed. `README.md` and the progression wiki page now document
the interval policy as the default rather than a custom example.

## Decisions

- Keep the composed Common string count and order stock. Resolve add-on car names
  and per-car paint text through native synthetic string aliases.
- Give every custom car a unique paint token, `<source>_<car>`. Do not overwrite a
  stock token such as `alfpack10`.
- Use Strawberry's shuffle-all rule: Fisher-Yates bag, no replacement, refill
  after every other track, exclude the current track.
- Express retention windows in world units after the track capture is known.
  Scale the tier across props, nodes, ramps, buildings and road capture.
- Keep occluders on by default (`[graphics] hide_occluders=true`) and always
  protect the current and nearest road chunk. Hide only geometry that crosses
  the current road: road chunks contribute centre-line samples and a point is
  culled only within half the road width plus its radius. This is a spatial
  crossing test, not a broad forward corridor or screen-space line of sight.
- Keep LB/RB identity-mapped and expose Previous tab / Next tab in the launcher.
  Migrate old `none` bindings.
- Make `readable()` walk multiple committed regions so a valid range crossing a
  page boundary is accepted.
- Cache those verified `readable()` ranges only within a culling frame and only
  on the thread that reset the cache; reset at the start of every
  `race_culling_frame()` so an unmapped page is never trusted across frames.
- Bucket road-chunk triangles with two linear passes over the triangle list.
  The chunk extension is narrower than two strides, so a triangle belongs to at
  most two adjacent chunks; do not reintroduce the per-chunk full scan.
- Treat `mods/` and mod packages as read-only. Send export or collision changes
  to RiffRacer-Customs.

## QA state

| Area | Level | Evidence | Open |
| --- | --- | --- | --- |
| Windows package safety | 2 | Streaming extraction cap, explicit self-test errors and process-record handling; shared `command_line.h` argv quoting with truncation checks; worker-thread UI updates moved to the UI thread (`post_status`, `launcher_prompt`, setup consent snapshot); `staging_temp.h` closes the temp-dir/temp-file TOCTOU races (`rr_staging_root`, `rr_create_unique_dir`, reparse-point rejection) and `updater.c` re-verifies the handoff files — 8 Wine tests pass | None |
| Launcher stack safety | 2 | Launcher/setup/updater build with 8 MiB stack; bounded heap stage removal; unique random staging directories via `rr_create_unique_dir`; `test_python_runtime` passes under Wine | None |
| Launcher download security | 2 | HTTPS-only with `https_url.h` host allowlists for GitHub and python.org; `INTERNET_FLAG_NO_AUTO_REDIRECT` plus bounded re-validated redirect handling; update download and Python download tests pass | Live update not run |
| Launcher update dialog | 2 | Popout check/install window (`update_dialog.h`) with a two-phase `auto_update.h` split, channel/auto-update sync and `PostMessageW`-only worker updates; startup auto-update gated to unattended skipped launches via `should_auto_check_on_startup`; 15 native tests plus `test_controls` pass under Wine | Live install and visual smoke not run |
| Server security | 1 | 21 unit tests pass for path traversal, file headers, local status, admin gating, credential redaction/logout and request bounds | Container smoke and the remaining native/CI packages pending |
| Native and managed builds | 2 | Native client `4399a18...` builds; `test_prop_retention`, `test_retention_trim` and `test_track_pool` pass under Wine; managed helper unchanged | Re-run the full client checks before a beta |
| CI supply-chain hardening | 1 | All external actions pinned to verified commit SHAs; Node 20 actions upgraded to Node 24 majors; container publish split so PRs never get `packages: write`; Docker base images digest-pinned; dependabot weekly updates for actions/pip/docker; CI test discovery expanded with 7 native regressions and 5 Python suites (`test_sign_strips` excluded as stale) | None |
| Custom car names | 4 | PATTY visible in the garage on the installed client | Confirm 1967 "Baby" after the next garage check |
| Per-car paint names | 3 | `CarComposerSmoke` proves unique tokens; stock Common bank byte-identical | Garage text not yet confirmed in a playtest |
| Visual retention 0-10 | 4 | Tiers logged at 10/1/5; road, props, nodes, ramps and buildings retained | Destructible coverage still track-dependent |
| Occluder pass | 4 | Hanataba No Kimi, 22,713 m, 4,930 blocks, tier 10; no roadside flicker; `track_points=24`, `occluders` mostly `0/0/0` with two `0/0/1` samples | One small intersection near the finish is outside the band; monitor for larger obstructions |
| Occluder at track finish | 2 | Latest log drops `track_points` 24 -> 8 -> 4 at the end; nearest-chunk fallback and `occluder_block` trace installed `88ef463...` | Fixed; keep checking `track_points` at the finish |
| Close building overhang | 4 | Gackt - Vanilla middle; exact 3D model OBB test (`b5c137f`, installed `1001e737...`) replaces the origin-only screen corridor — a wide off-centre building hides only when its mesh crosses the road | Verified live on Gackt - Vanilla and across multiple other tracks; no side pop-in or road surface culling |
| LB/RB tab switching | 4 | Chart and Recent Tracks switch with the controller | None |
| Shuffle bag | 4 | No-repeat bag consumed and refilled; current track excluded | None |
| Boost pickups with tall cars | 2 | Trigger uses the fitted hull; PATTY's 5.26 m hull misses the gate | Waiting on the Customs collision-height change |
| Cross-region `readable()` | 2 | Windows-only progression test passes under Wine | None |
| Pre-stable native optimization (wave 1) | 2 | Launcher/setup/updater and client DLL build with Zig 0.14.1 `-Wall -Wextra -Werror`; 6 launcher and 7 client native regressions pass under Wine 11.0; INI polling is metadata-gated, song hashes share one CSP provider with an O(1) index, `readable()` caches committed ranges per frame, and road chunks bucket triangles in two linear passes | Cold/warm timing on a large library and a driving replay not yet run |
| Pre-stable managed optimization (wave 2) | 2 | `ClientConfig.csproj`, `ModArchiveCacheSmoke`, `PickerSearchSmoke` and `PickerSearchBridgeSmoke` build; `ModArchiveCacheSmoke` (stat fast path), `PickerSearchSmoke` (239 assertions) and a raw-HTTP singleplayer cache check pass; picker snapshot treats stable unreadable folders as fresh, shuffle roll caches its signature, singleplayer caches classes | Cold/warm timing on a large library not yet measured |
| Progression defaults | 2 | Client default interval 20/5/0.05/50; server `balance.json` already matched; `ProgressionLevelsSmoke`, `ProgressionRewardsSmoke` and 15 `test_balance.py` cases pass; installed `ff2e73d...` | Existing local INI already matches; no playtest needed for the default |
| Steam virtual keyboard | 4 | Bazzite 45 live playtest: Steam's keyboard opens and types into the music search field in Steam Gaming Mode | Does not appear in KDE desktop mode; desktop players still need a physical keyboard |

QA levels are defined in `AGENTS.md`. A level-1 or level-2 pass does not close a
visual or gameplay bug.

## Adopted workflow

- `STATUS-handoff.md` (this file) and `MODLOG.md` hold project memory.
- QA levels and the behavior gate are in `AGENTS.md`; the compatibility matrix
  is in `docs/agents/compatibility.md`.
- Parallel work uses file-ownership lanes and one merge gate; the procedure is in
  `AGENTS.md` and the developer wiki.
- Dev inspect bridge: phase 0 is the read-only log inspector,
  `scripts/inspect_game_state.py`. `--json` reports the latest track, retention
  tier, occluder counts, strips and string aliases; `--check` fails on skipped
  road chunks or a refusal after the latest prewarm. Phase 1 adds an in-game
  state dump, phase 2 scripted XInput events and phase 3 automated assertions.
  Keep the bridge development-only and off by default.

## Next move

1. Retest "Gackt - Vanilla" with the installed `4399a18...` client. The
   obstruction should still hide, and `occluders` should be far below the
   39-46-per-sample burst. Confirm `screen_camera=1`; if roadside pop-in remains,
   compare with `hide_occluders=false` to separate the occluder from retention.
2. If the medium obstruction remains with `screen_camera=1`, capture the log
   line at that moment. The next step is a bounding-volume test or a candidate
   trace for that visual, not another blanket radius increase; do not restore
   the 30 m corridor.
3. If small intersections start appearing on more tracks, add a near-miss trace
   (objects inside a diagnostic band but outside the hide band) before changing
   the thresholds.

## Risks and limits

- The occluder pass hides on-road crossings and buildings whose origin projects
  into the road's screen corridor, not every screen-space blocker. Distant
  roadside scenery stays visible; the world-distance band that caused the
  flicker is gone.
- A small intersection near the finish on Hanataba No Kimi (22,713 m) is outside
  the road-width band and remains visible. A medium obstruction was reported on
  Gackt - Vanilla; the finish fallback is fixed, but the object may still be
  outside the band or a type the pass does not classify.
- The finish distance estimate can run past the last road chunk. The
  nearest-chunk fallback keeps road samples there; check `track_points` and
  `occluder_block` at the finish after every occluder change.
- The screen test needs the final race camera. When `screen_camera=0`, only the
  narrow on-road rule runs, so a wide overhang can remain. The screen tolerance
  is the road half-width plus 8 m at the road point's depth; a facade whose
  origin projects outside that can remain visible.
- A held visual stays hidden for about two seconds after its last fresh hit.
  This removes edge flicker but can briefly hide a building that has just left
  the view.
- The road half-width is assumed to be 6 m. A wide overhang based outside that
  band is not hidden; adjust the radius per class only after a playtest.
- The road-chunk splitter assumes the captured mesh covers the whole track. A
  short preview track must not leave its chunks in place for a full race.
- Paint aliases live in the native string manager; the managed composer only
  supplies text and tokens.
- Tall custom collision hulls change pickup trigger dimensions. Do not hide that
  by widening the pickup gate.
- Steam virtual-keyboard input works in Steam Gaming Mode on Bazzite 45 but not
  in KDE desktop mode. Keep the physical-keyboard guidance for desktop players
  until the desktop path is retested.

## Relevant files

- `ExperimentalMenu/race_culling.h`: retention tiers, road chunks, occluders.
- `ExperimentalMenu/string_alias.h`: car and paint-token aliases.
- `ClientConfig/CarModComposer.cs`: paint token rewrite and car composition.
- `ClientConfig/CarModStrings.cs`: paint aliases and localization banks.
- `ClientConfig/NativePickerSearch.cs`: shuffle bag.
- `NativeLauncher/xinput_proxy.c`: LB/RB mapping and controller remap.
- `NativeLauncher/controls.h`: Previous/Next tab rows.
- `NativeLauncher/auto_update.h`: two-phase update check/install.
- `NativeLauncher/update_dialog.h`: popout update window.
- `ClientConfig/Tests/CarComposerSmoke.cs`: paint-token regression.
- `ExperimentalMenu/test_prop_retention.c`: retention and occluder helpers.
- `RELEASE-NOTES.md`: beta.8 notes and post-beta.8 fixes.
