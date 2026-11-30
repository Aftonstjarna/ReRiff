# Stable release optimization gate

Run this pass **before promoting any prerelease to stable**. It is a gate, not a
suggestion: record the numbers, compare them with the previous stable release,
and do not ship a stable build with an unexplained regression.

## Scope

Measure the release build on the same machine, game install, mod set and track
used for the previous baseline. Take three runs and record the median.

### Launcher

- Cold start to the first usable window.
- Warm start to the first usable window.
- Update check and release-metadata fetch.
- Local server start to `/reriff-local/status` ready, and clean stop.
- Settings and server.ini save/reload.

### Game startup and loading

- Launch to the main menu.
- Load a save and open the garage.
- Menu track preview.
- Race start on a long track, including track generation and capture.
- Mod and asset scan with the current mod set.
- Language/font initialization with CJK and Latin components.
- Exit/restart path, including log flush.

### Search and indexes

- Picker search index build for a large library (at least 10,000 files).
- First query, repeated query and Unicode query latency.
- Recent Tracks restore and shuffle-bag refill.
- Song cache, mod cache, ghost cache and native picker cache hit/miss behavior.

### Release payload

- Windows ZIP and Linux installer size.
- First-run extraction/install time.
- Optional Windows server package extraction time.
- No debug-only logging, traces, symbols or caches in the shipped payload.

## Method

1. Start from a clean game state and the same mod set as the baseline.
2. Use a release build (`--release`), not a development build.
3. Capture timestamps from the existing logs; do not add permanent timing code.
4. Record median values in the `MODLOG.md` entry for the release.
5. Add a short row to `STATUS-handoff.md` with the measured paths and open risks.
6. If a path regresses by more than 10%, fix it or document why the trade is
   intentional before the stable promotion.

## Checklist

- [ ] Launcher cold and warm start measured
- [ ] Launcher update check and local server start/stop measured
- [ ] Game launch, save load and garage measured
- [ ] Long-track race load and track generation measured
- [ ] Mod/asset scan and language/font init measured
- [ ] Picker index build and query latency measured
- [ ] Recent Tracks, shuffle and cache hit/miss checked
- [ ] Release payload sizes and first-run extraction measured
- [ ] No debug-only logging or symbols in the release payload
- [ ] Results recorded in `MODLOG.md` and `STATUS-handoff.md`
- [ ] Any regression over 10% resolved or explicitly accepted

## Related

- Release process: [Building and releasing](https://github.com/Aftonstjarna/ReRiff/wiki/Building-and-releasing)
- QA levels: [`AGENTS.md`](../../AGENTS.md)
- Live state and next move: [`STATUS-handoff.md`](../../STATUS-handoff.md)
