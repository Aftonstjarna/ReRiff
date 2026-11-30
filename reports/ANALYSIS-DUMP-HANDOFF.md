# Analysis-dump client handoff

2026-11-30. Opt-in runtime capture for the complete Riff Racer track-generation
pipeline. This is instrumentation for behavioral recovery; it is not a
matching-byte claim and it does not change analysis values.

## Where the work lives

- Branch: `codex/analysis-dump` (commit `3d3d6e2`), based on
  `codex/stabilization` at `88cdce3`.
- Worktree: `/var/home/afton/.dev/ReRiff-worktrees/stabilization`.
- Files added:
  - `ClientConfig/SectionTrace.cs` — SBic input/output capture.
  - `ClientConfig/TempoTrace.cs` — stage traces plus the final analysis dump.
- Files wired:
  - `ClientConfig/NativeReelBridge.cs` — calls both `Configure` methods.
  - `ClientConfig/ClientConfig.csproj` — compiles both files.
  - `scripts/build-client-config.py` — includes both files in the csc list.

The installed client is the diagnostic build:

```
ReRiff.ClientConfig.dll  sha256 2ef0e30c3bb8903c15f43772a8ec32fe65da1c0dda663dda009388fa4717cfe9
```

## Why delay-signed

Fedora's OpenSSL 3.5 refuses SHA-1 signatures, so Roslyn strong-name signing
fails with `digital envelope routines::invalid digest`. The diagnostic build uses
`/delaysign+`: the assembly keeps the same public key, identity and version as
the signed stabilization build, and .NET Framework 4 does not verify strong-name
signatures for full-trust assemblies.

Build:

```sh
cd /var/home/afton/.dev/ReRiff-worktrees/stabilization
dotnet build ClientConfig/ClientConfig.csproj -c Release -o /tmp/stab-build \
  -p:DelaySign=true -p:SignAssembly=true
```

On a host with working SHA-1 signing, `scripts/build-client-config.py` produces
the same source signed normally.

## Install and enable

1. Back up the game's current helper (never overwrite without a backup):

   ```sh
   G="$HOME/.local/share/Steam/steamapps/common/Riff Racer"
   cp -p "$G/ReRiff.ClientConfig.dll" "$G/.bak/analysis-dump-$(date -u +%Y%m%dT%H%M%SZ)/ReRiff.ClientConfig.dll"
   cp /tmp/stab-build/ReRiff.ClientConfig.dll "$G/ReRiff.ClientConfig.dll"
   ```

2. In `$G/client.ini` under `[diagnostics]`:

   ```ini
   trace_sections=1
   trace_tempo=true
   ```

3. Restart the game. On startup `ReRiff-game.log` must show:

   ```
   TEMPO trace enabled: before-rhythm / tracker-output / after-adjustBpm / final-analysis
   SECTION trace enabled: SBic feature matrix, raw segmentation and retry parameters will be dumped to analysis-dump.
   ```

   If it shows `... unavailable: ...`, the original EXE or IL differs; do not
   continue.

## What is captured

Dumps go to `$G/analysis-dump/`:

- `section-<utc>-<call>.txt` — SBic parameters (`size1=300`, `size2=160`,
  `inc1=60`, `inc2=16`, `minLength=258`, `cpw`, `cp`), matrix dimensions, vtable
  and pointers.
- `section-<utc>-<call>.f32` — exact 8xN float32 SBic input matrix (row-major).
- `segments-<utc>-<call>.txt` — the raw segmentation vector for that compute.
- `final-<utc>.txt` — end-of-`analyse` state: raw duration, trim end, tempo,
  time signature, `first_bar`, `first_beat`, every beat (time + volume), every
  section (start, loudness, beat index), and a 224-byte object hex.

The hooks replace only discarded work:

- `analyse_sections` reset/compute calls are re-issued through explicit x86
  thunks (`mov ecx,[esp+4]` before calling the vtable target). Do not replace
  this with `Marshal.GetDelegateForFunctionPointer` + `CallingConvention.ThisCall`:
  the object pointer did not reach ECX and crashed inside `SBic::compute`.
- `analyse` has two discarded timer queries at the end replaced by the final
  dump callback.

## Validation

Three real generations were captured and checked against their cached DATs:

- beats, bars and section counts match;
- section-start error is 0–4e-06 s;
- the captured feature matrix matches a fresh channel-0 FLAC MFCC calculation
  to ~4e-05 over the analysed frames;
- reference Essentia SBic on the captured matrix reproduces the game's raw
  segments exactly for every retry.

Local oracle data (not for the repository):
`/tmp/opencode/redat-sbic-vectors/` and
`/tmp/opencode/redat-consistency/report.txt`.

## Restore the non-diagnostic client

```sh
G="$HOME/.local/share/Steam/steamapps/common/Riff Racer"
cp -p "$G/.bak/analysis-dump-20261130T224327Z/ReRiff.ClientConfig.dll" \
      "$G/ReRiff.ClientConfig.dll"
```

The saved `client.ini` in the same backup directory restores the previous
diagnostics block. The pre-diagnostic helper hash is `6d1effbed761cc0de1c66e1659d235aa4e128bcd84fb767b5787e5e2f4417323`.

## Caveats

- The hooks require the supported original x86 `Game.exe`; they validate the
  method IL, body header and memory before patching.
- Dump files and feature matrices are derived from commercial audio. Keep them
  outside the repository and do not commit them.
- The `prestige-rank-work` worktree has an older copy of `TempoTrace.cs`; the
  `codex/analysis-dump` branch is the source of truth for the installed build.
