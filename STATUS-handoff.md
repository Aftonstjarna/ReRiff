# ReRiff status handoff

Read this at the start of a session. It is the live state, not a changelog:
`MODLOG.md` records completed work and `RELEASE-NOTES.md` is the user-facing
record. Update this file when the objective, a decision, the QA state or the next
move changes.

## Identity

- Branch: `codex/experimental-livery-merge` (`reriff/experimental-client`).
- Client code head: latest commit on this branch, after `1.5.0-beta.8`. No new
  beta has been generated.
- Game: Riff Racer 1.2.8, Steam app `351990`.
- `Game.exe` SHA-256: `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`.
- Installed native `ReRiff.Notify.dll`: `88ef463108ec8b8b3de096482e9343682611301a3e3272e26a8de4003672b08b` (nearest-chunk finish fix; previous `7026827...`, and the pre-occluder `9b2c2277...` saved at `/tmp/opencode/ReRiff.Notify.dll.pre-occluder`).
- Installed managed `ReRiff.ClientConfig.dll`: `e3c3e4905730f9a569998f5117ca308e8333dffe3cffc84cd36cad17ca5f43ee`.
- Installed launcher: `337637870f0aa124076d75834fbc2440064c25c4329a4e1c260f08ed2bcbf2c6`.
- Installed XInput proxy: `a56522e7f4ad9ab9cad395760e57773a130f26a60ab41cd9c625d0a8232d64cc`.
- Local mod set: `1967-impala-5`, `police-kot`,
  `pulse-arctic-anime-girl-red-pixli`, `sb-patty-5`, `noto-cjk-font`,
  `noto-latin-font`, `reriff-assets`, plus `car-slots.ini`.

## Objective

The 30 m corridor flicker is resolved: the Hanataba No Kimi playtest had no
roadside toggling, with `track_points=24` and `occluders=0/0/0` apart from two
samples with one chunk (`0/0/1`).

A medium obstruction was then reported on "Gackt - Vanilla". The latest log also
shows a finish weakness: `track_points` fell from 24 to 8 to 4 near the end
because the block estimate overshoots the last road chunk, so the pass fell back
to a four-point straight line and stopped testing the final curve. The installed
build now falls back to the nearest chunks by block distance instead. It needs a
playtest on the reported track; the earlier small finish intersection remains
noted but is outside the crossing band.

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
- Treat `mods/` and mod packages as read-only. Send export or collision changes
  to RiffRacer-Customs.

## QA state

| Area | Level | Evidence | Open |
| --- | --- | --- | --- |
| Native and managed builds | 2 | Native client `88ef463...` builds; `test_prop_retention`, `test_retention_trim` and `test_track_pool` pass under Wine; managed helper unchanged | Re-run the full client checks before a beta |
| Custom car names | 4 | PATTY visible in the garage on the installed client | Confirm 1967 "Baby" after the next garage check |
| Per-car paint names | 3 | `CarComposerSmoke` proves unique tokens; stock Common bank byte-identical | Garage text not yet confirmed in a playtest |
| Visual retention 0-10 | 4 | Tiers logged at 10/1/5; road, props, nodes, ramps and buildings retained | Destructible coverage still track-dependent |
| Occluder pass | 4 | Hanataba No Kimi, 22,713 m, 4,930 blocks, tier 10; no roadside flicker; `track_points=24`, `occluders` mostly `0/0/0` with two `0/0/1` samples | One small intersection near the finish is outside the band; monitor for larger obstructions |
| Occluder at track finish | 2 | Latest log drops `track_points` 24 -> 8 -> 4 at the end; nearest-chunk fallback and `occluder_block` trace installed `88ef463...` | Medium obstruction reported on Gackt - Vanilla; retest pending |
| LB/RB tab switching | 4 | Chart and Recent Tracks switch with the controller | None |
| Shuffle bag | 4 | No-repeat bag consumed and refilled; current track excluded | None |
| Boost pickups with tall cars | 2 | Trigger uses the fitted hull; PATTY's 5.26 m hull misses the gate | Waiting on the Customs collision-height change |
| Cross-region `readable()` | 2 | Windows-only progression test passes under Wine | None |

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

1. Retest "Gackt - Vanilla" with the installed `88ef463...` client. At the
   finish, `track_points` should stay above 4 and `occluder_block` should be near
   the track's last block, not past it. Compare `occluders` and the finish.
2. If the medium obstruction remains, log its strip type and world position.
   Extend the crossing band or add a sightline test for that class; do not
   restore the 30 m corridor.
3. If small intersections start appearing on more tracks, add a near-miss trace
   (objects inside a diagnostic band but outside the hide band) before changing
   the thresholds.

## Risks and limits

- The occluder pass hides on-road crossings, not every screen-space blocker. A
  building beside the road that hides part of the view is left visible by
  design, because treating proximity as occlusion caused the flicker.
- A small intersection near the finish on Hanataba No Kimi (22,713 m) is outside
  the road-width band and remains visible. A medium obstruction was reported on
  Gackt - Vanilla; the finish fallback is fixed, but the object may still be
  outside the band or a type the pass does not classify.
- The finish distance estimate can run past the last road chunk. The
  nearest-chunk fallback keeps road samples there; check `track_points` and
  `occluder_block` at the finish after every occluder change.
- The road half-width is assumed to be 6 m. A wide overhang based outside that
  band is not hidden; adjust the radius per class only after a playtest.
- The road-chunk splitter assumes the captured mesh covers the whole track. A
  short preview track must not leave its chunks in place for a full race.
- Paint aliases live in the native string manager; the managed composer only
  supplies text and tokens.
- Tall custom collision hulls change pickup trigger dimensions. Do not hide that
  by widening the pickup gate.

## Relevant files

- `ExperimentalMenu/race_culling.h`: retention tiers, road chunks, occluders.
- `ExperimentalMenu/string_alias.h`: car and paint-token aliases.
- `ClientConfig/CarModComposer.cs`: paint token rewrite and car composition.
- `ClientConfig/CarModStrings.cs`: paint aliases and localization banks.
- `ClientConfig/NativePickerSearch.cs`: shuffle bag.
- `NativeLauncher/xinput_proxy.c`: LB/RB mapping and controller remap.
- `NativeLauncher/controls.h`: Previous/Next tab rows.
- `ClientConfig/Tests/CarComposerSmoke.cs`: paint-token regression.
- `ExperimentalMenu/test_prop_retention.c`: retention and occluder helpers.
- `RELEASE-NOTES.md`: beta.8 notes and post-beta.8 fixes.
