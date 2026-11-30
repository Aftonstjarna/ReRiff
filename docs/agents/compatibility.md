# Feature compatibility and QA

One row per behavior, not per commit. Update the row when the feature's evidence
changes; keep the test command in `MODLOG.md`. QA levels are defined in
[`AGENTS.md`](../../AGENTS.md). Level 4 requires a named track, retention tier,
mod set and date.

| Feature | Game | Mod set | Track / screen | QA | Evidence and open item |
| --- | --- | --- | --- | --- | --- |
| Server storage and access | 1.2.8 | All local mods | Local and LAN server | 1 | Identity and LAN tests cover paths, credentials, request limits and controls; image build passed; container smoke blocked by read-only Podman runtime lock |
| Add-on car name alias | 1.2.8 | `sb-patty-5`, `1967-impala-5` | Garage | 4 | PATTY shows its package name; 1967 "Baby" needs a garage check |
| Per-car paint names | 1.2.8 | `sb-patty-5`, `1967-impala-5` | Garage | 3 | `CarComposerSmoke` proves a unique `<source>_<car>` token; playtest text pending |
| Stock string bank and menu order | 1.2.8 | All local mods | Garage, menus | 2 | Composed Common bank is byte-identical in `CarComposerSmoke`; no live diff |
| Visual retention 0-10 | 1.2.8 | All local mods | Custom tracks, tiers 10/1/5 | 4 | Road, props, nodes, ramps and buildings retained; destructible coverage varies by track |
| Road chunks and occluders | 1.2.8 | All local mods | This Game (21,814 m); Hanataba No Kimi (22,713 m, 4,930 blocks), tier 10 | 4 | Track-crossing pass removes roadside flicker; `track_points=24`, `occluders` mostly `0/0/0` with two `0/0/1` samples; one small finish intersection remains outside the band |
| Occluder at track finish | 1.2.8 | All local mods | Gackt - Vanilla (reported) | 2 | `track_points` fell from 24 to 8 to 4 at the finish; nearest-chunk fallback and `occluder_block` trace are in `9260ff9...` |
| Close building overhang | 1.2.8 | All local mods | Gackt - Vanilla (middle) | 2 | Fixed 12% corridor hid 39-46 buildings; perspective corridor (road width + 8 m at depth), 2 s hold; installed `4399a18...`; obstruction hides well, side pop-in retest pending |
| LB/RB tab switching | 1.2.8 | All local mods | Chart, Recent Tracks | 4 | Previous/Next tab works through the XInput proxy |
| Shuffle bag | 1.2.8 | All local mods | Song picker | 4 | Consumes a shuffled bag without replacement and excludes the current track |
| Boost pickups with tall cars | 1.2.8 | `sb-patty-5` | Pickup gate | 2 | PATTY's 5.26 m fitted hull misses the trigger; waiting on the Customs collision-height change |
| Cross-region `readable()` | 1.2.8 | All local mods | Progression view test | 2 | Windows-only test passes under Wine after walking committed regions |
| Progression default balance | 1.2.8 | All local mods | Singleplayer and server | 2 | Client default interval 20/5/0.05/50 matches packaged server; legacy selectable; managed and server balance tests pass |

## Adding a row

- Describe the behavior a player or another component depends on.
- Use the exact game build and the smallest mod set that reproduces it.
- Name the track or screen. For a custom track, include its length and block
  count if the log reports them.
- Use the highest level actually reached. A test pass with no playtest is level 2
  or 3, not 4.
- Put the failing symptom and the next check in the last column. Link the
  `MODLOG.md` entry when the evidence is a specific change.
