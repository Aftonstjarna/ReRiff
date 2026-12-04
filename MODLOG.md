## 2026-12-03 - Refactor Graphics menu into declarative row table + add UI tick simulator

- `ExperimentalMenu/ui_item_helpers.h`: add typed `static inline` accessors wrapping native `elUIItem` / `gaMenu` offsets (`ui_item_id`, `ui_item_x`/`y`, `ui_item_set_size`, `ui_item_shortcut`, `ui_item_confirm_mask`, `ui_item_set_nav`/`ui_item_set_vertical_nav`, `ui_item_add_to_screen`/`remove_from_screen`, `ui_menu_focus_id`, `ui_menu_keep_focus`) included before UI headers in `ExperimentalMenu/engine_menu.c`.
- `ExperimentalMenu/graphics_aa_menu.h`, `ExperimentalMenu/graphics_scroll.h`, `ExperimentalMenu/recent_limit_menu.h`:
  - Replace hardcoded 6-row switch blocks, manual arrays, and Y-offset math with a single declarative `graphics_rows[]` table (`GraphicsRowSpec` / `GraphicsRowState`, `GFX_ROW_RESOLUTION`/`SELECTOR`/`TOGGLE`/`SLIDER`) that derives Y layout, closed Up/Down navigation with Apply, input/shortcut masks, focus colours, selector `ui_menu_keep_focus`, toggle release focus restoration (`graphics_restore_focus_id`), dynamic scrolling (`GRAPHICS_MAX_DIRECTIONS`), dirty/discard checks, and cleanup automatically.
  - Deduplicate Recent Tracks selector creation into shared `make_graphics_selector` (using optional `subtitle`), leaving state/persistence callbacks in `recent_limit_menu.h`.
- `ExperimentalMenu/vsync.h`: call `vsync_ensure_timer_period()` inside `vsync_set_framerate_limit()` when configuring a capped framerate instead of lazily loading `winmm.dll` inside `vsync_pace_unlocked()`.
- `ExperimentalMenu/test_engine.c`: add an `elUIScreen::tick` / `FUN_00447cd0` / `FUN_004459b0` / `FUN_004441e0` press-hold-release state-machine simulator (`sim_screen_tick`) and verify focus retention across Framerate, Fullscreen, Recent Tracks, Resolution, and Antialiasing.
- Checks: formatted all touched files with `clang-format`; built `ReRiff.Notify.dll` and all 6 test executables cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`); Proton 11 Wine runs passed (`PASS`, exit 0) for `test_vsync.exe`, `test_save_prompt.exe`, `xvfb-run -a` `test_ui_scale.exe`, `test_main_scale.exe`, `test_display_modes.exe`, and `test_engine.exe` against `Game.exe` (`2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`).
- QA level: 2 (native DLL/test builds and Proton 11 Wine/`xvfb-run` regression runs; local Steam binary left untouched until requested).

## 2026-12-03 - Fix keyboard & D-Pad Left/Right focus loss on Graphics arrow selectors

- Root cause (`elUIItem::vtable[+0x68]` `FUN_00447cd0` & `elUIItem::vtable[+0x5c]` `FUN_004441e0`): Left/Right shortcut activation pressed the arrow sprite (bit 2 focusable at `+0x174`), unfocusing the row's center label via `FUN_00448ed0`; on key/D-Pad release, `FUN_004441e0` reset the arrow back to state `0`, dropping screen focus to `-1` and clearing the row's `256`/`512` shortcut masks.
- `ExperimentalMenu/graphics_aa_menu.h`:
  - Add `graphics_keep_focus()` and invoke it after Left/Right arrow handling for `FRAMERATE`, `FULLSCREEN`, `RECENT TRACKS`, and `RESOLUTION` (delegated `1`/`2` -> `RESOLUTION_FOCUS_ID`), re-asserting center-label focus before release resets the arrow.
  - Clear the default Confirm/A mask (`[item + 72] = 0`) in `make_graphics_selector` and on `resolution_hover`, and fix `resolution_hover`'s stale Up-link (`[39]`) to point to `Apply` (`3`) with `Left/Right` links set to `-1`.
- `ExperimentalMenu/recent_limit_menu.h`: clear `[item + 72] = 0` on `recent_limit_label`, `recent_limit_left`, and `recent_limit_right`.
- `ExperimentalMenu/test_engine.c`: verify `[18] == 0` and focus retention after Left/Right activations on `RESOLUTION`, `FULLSCREEN`, `FRAMERATE`, and `RECENT TRACKS`.
- Checks: formatted touched files with `clang-format`; built `ReRiff.Notify.dll`, `test_vsync.exe`, `test_save_prompt.exe`, and `test_engine.exe` cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`); Proton 11 Wine runs passed (`PASS`, exit 0) for `test_vsync.exe`, `test_save_prompt.exe`, and `xvfb-run -a` `test_engine.exe` against `Game.exe` (`2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`); installed updated `ReRiff.Notify.dll` to local Steam directory.
- QA level: 2 (native DLL/test builds, binary-guard verification, Proton 11 Wine/`xvfb-run` regression runs, and Steam install; live keyboard/D-Pad check left to local user testing).

## 2026-12-03 - Replace VSync toggle with resolution-style Framerate selector and frame limiter

- `NativeLauncher/graphics_settings.h`: replace `rr_vsync_enabled`/`rr_save_vsync_enabled` with `rr_framerate_limit`/`rr_save_framerate_limit` (`[graphics] framerate_limit` = `vsync` / `unlocked` / integer `30..1000`, migrating legacy `[graphics] vsync` when `framerate_limit` is unset and clearing it on save).
- `ExperimentalMenu/engine_menu.c`, `ExperimentalMenu/vsync.h`: add `vsync_fps_cap`, `vsync_get_framerate_limit`, `vsync_set_framerate_limit`, lazy `winmm.dll` `timeBeginPeriod(1)` resolution helper `vsync_ensure_timer_period()`, and QPC+`Sleep(1)`/spin frame-cap pacing in `vsync_pace_unlocked` (preserving `0.25 ms` floor when Unlocked, shader time alignment at `+0x4cc`, `device + 0x2c` animation sync, and 60Hz-equivalent UI hold-repeat).
- `ExperimentalMenu/graphics_aa_menu.h`, `ExperimentalMenu/graphics_scroll.h`: convert the `VSYNC` toggle row to the resolution-style `FRAMERATE` `< value >` arrow selector (`Refresh rate` / `60 FPS` / `120 FPS` / `144 FPS` / `240 FPS` / `Unlocked`, `FRAMERATE_CONTROL_ID = 1610`, `FRAMERATE_LEFT_ID = 1611`, `FRAMERATE_RIGHT_ID = 1612`), preserve custom INI FPS caps with monotonic stepping, update 6-row navigation/scrolling (`GRAPHICS_DIRECTION_COUNT = 15`), and only trigger a D3D9 device reset when switching between `Refresh rate` (VSync ON) and capped/unlocked (VSync OFF).
- `NativeLauncher/graphics.h`, `NativeLauncher/launcher.c`: replace the `VSync` checkbox with the `Framerate` dropdown (`Refresh rate (VSync)`, `60 FPS`, `120 FPS`, `144 FPS`, `240 FPS`, `Unlocked`, plus custom INI FPS values) and handle `CB_ERR == -1` cleanly on save via `CB_GETCURSEL`.
- Tests & checks: updated `ExperimentalMenu/test_vsync.c`, `ExperimentalMenu/test_engine.c`, `ExperimentalMenu/test_save_prompt.c`, and `NativeLauncher/test_lastfm.c`; formatted touched `ExperimentalMenu/` files with `clang-format`; built `ReRiff.Notify.dll`, `ReRiff-Launcher.exe`, `ReRiff-Updater.exe`, `ReRiff-Setup.exe`, and all 6 test binaries cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`); Proton 11 Wine runs exited 0 (`PASS`) for `test_vsync.exe`, `test_save_prompt.exe`, and `xvfb-run -a` runs of `test_display_modes.exe`, `test_ui_scale.exe`, `test_engine.exe` (verified against `Game.exe` SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`), and `NativeLauncher/test_lastfm.exe`.
- QA level: 2 (full native client/launcher builds, real-`Game.exe` binary-guard check, and Proton 11 Wine/`xvfb-run` regression runs; interactive in-game test left to local Steam install).

## 2026-12-03 - Fix unlocked-FPS animations and menu hold-repeat with VSync disabled

- `ExperimentalMenu/vsync.h`:
  - Sync `*(float *)(device + 0x2c)` (`wsGraphicsDevice::m_fDeviceFPS`) to `1.0f / period` inside `vsync_frame_period` (and restore `1.0f / orig` when VSync is re-enabled) so `wsVisual3dContext::updateAnimation` (`RVA 0x1153a0`) and `wsAnimationBlender::update` (`RVA 0x16e350`) step `.anim.bdae` and skeletal blend animations (`building_fans_1`, `sky_lights`, `trackside_3_scroll`, turbines) in real time instead of 60Hz-per-frame speed.
  - Detour `elUIScreen::tick` (`RVA 0x8ec40`) with `vsync_ui_screen_tick` to accumulate `clamped_dt * 60.0f` per `elUIScreen` instance (`VSYNC_UI_SLOTS = 16`) when VSync is off, pacing the integer repeat countdown (`[screen + 0x30]`, `RVA 0x8f10e` / `0x8f3e2`) at 60Hz real-time cadence.
  - Extend `validate_vsync()` to verify the five additional `Game.exe` instruction sequences (`0x91b44`, `0x1153a0`, `0x8ec40`, `0x8f10e`, `0x8f3e2`).
- `ExperimentalMenu/test_vsync.c`: add `wsGraphicsDevice + 0x2c` sync / 300-FPS vs 60-FPS animation integration checks, `vsync_ui_screen_tick` multi-framerate hold-repeat tests (VSync ON/OFF, 600 FPS, 30 FPS, release/re-press reset, `skip_input`, simultaneous direction+item, held item activation), and extended `validate_vsync()` synthetic PE checks.
- Checks: formatted `ExperimentalMenu/vsync.h` and `ExperimentalMenu/test_vsync.c` with `clang-format`; built `ReRiff.Notify.dll`, `test_vsync.exe`, and `test_engine.exe` cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`); Proton 11 Wine runs passed for `test_vsync.exe` and `xvfb-run -a` `test_engine.exe` against real `Game.exe` (SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`).
- QA level: 2 (native DLL/test builds, real-`Game.exe` binary-guard check, and Wine unit/repeat tests; in-game visual verification left to local user testing).

## 2026-12-03 - Add VSync toggle (in-game Graphics menu, launcher, native D3D9 + QPC pacing)

- `NativeLauncher/graphics_settings.h`: add `rr_vsync_enabled` (default `true`) and `rr_save_vsync_enabled` for `[graphics] vsync` in `client.ini`.
- `ExperimentalMenu/vsync.h`, `ExperimentalMenu/antialiasing.h`, `ExperimentalMenu/display_modes.h`, `ExperimentalMenu/engine_menu.c`:
  - Override `D3DPRESENT_PARAMETERS.PresentationInterval` (`D3DPRESENT_INTERVAL_DEFAULT` vs `D3DPRESENT_INTERVAL_IMMEDIATE`) in `aa_reset`/`aa_reset_ex`, attach `aa_attach()` on startup or mode reset when VSync is off, trigger startup reset via `display_restore_startup()` when current backend interval (`+0x1ec`) differs from configured setting, and bypass `FUN_004a1cd0` (`Display::requestCase2`) early-out when only VSync changed.
  - Detour render-thread software refresh pacer (`base + 0xa1528` -> `0xa17c5`) when VSync is off to pace via QPC with a `0.25 ms` floor, adjust shader time (`+0x4cc`), and feed per-slot measured delta time (`0.25..100 ms`) through `wsGraphicsDevice::vtable[5]` (`base + 0x5fbf58`).
- `ExperimentalMenu/graphics_aa_menu.h`, `ExperimentalMenu/graphics_scroll.h`: add 6th Graphics menu row (`VSYNC` toggle, `VSYNC_CONTROL_ID`), dirty tracking, save/apply reset, and 6-row reel layout (`GRAPHICS_ROW_COUNT = 6`, `GRAPHICS_DIRECTION_COUNT = 13`).
- `NativeLauncher/graphics.h`, `NativeLauncher/launcher.c`: add `VSync` checkbox (default checked) and tooltip to the launcher Graphics tab.
- Tests & checks: added `ExperimentalMenu/test_vsync.c` (and registered in `.github/workflows/client-checks.yml`), updated `test_engine.c`, `test_save_prompt.c`, and `NativeLauncher/test_lastfm.c`. Formatted touched `ExperimentalMenu/` files with `clang-format`. Built `ReRiff.Notify.dll`, `ReRiff-Launcher.exe`, and 8 native test binaries cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`); Proton 11 Wine runs passed for `test_vsync.exe`, `test_save_prompt.exe`, `test_display_modes.exe`, `test_ui_scale.exe`, `test_main_scale.exe`, `test_engine.exe` (verified against `Game.exe` SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`), and `NativeLauncher/test_lastfm.exe` (`test_antialiasing.exe` compiled cleanly and stopped at `LoadLibraryW(L"d3d9.dll")` in the headless sandbox).
- QA level: 2 (DLL/launcher builds, binary-guard verification against `Game.exe`, and Wine/xvfb unit/integration tests; live in-game FPS measurement left to local user testing).

## 2026-12-03 - Split race_culling.h into focused sub-headers

- Decompose the 2,961-line `ExperimentalMenu/race_culling.h` unity header into
  six focused modules included in order by a 342-line `race_culling.h` umbrella:
  `race_culling_state.h` (state, exports, `race_culling_force_custom`),
  `race_culling_occluder.h` (polyline locator, segment/OBB intersection,
  building occluders), `race_culling_chunks.h` (road mesh splitting, crossing
  culling, prewarm), `race_culling_patches.h` (`gaTrackStrip_ctor_blob.h`
  relocation, retention patches, `install_race_culling`), `race_culling_props.h`
  (prop/ramp snapshots and block trimming), and `race_culling_signs.h` (side
  type-6 sign strips).
- Formatted all 7 headers with `clang-format` 22.1.8 (`SortIncludes: Never`).
- Checks: `ReRiff.Notify.dll` (`scripts/build-windows-launcher.py --component
  client`) and 6 `ExperimentalMenu` regressions (`test_prop_retention`,
  `test_retention_trim`, `test_track_pool`, `test_sign_strips`, `test_menu`,
  `test_photo_hud`) compiled cleanly with Zig 0.14.1 (`-Wall -Wextra -Werror`);
  Proton 11 Wine runs passed for `test_prop_retention.exe`,
  `test_retention_trim.exe`, `test_track_pool.exe`, and `test_photo_hud.exe`
  (`test_sign_strips.exe` fails at line 102 because `race_culling_sign_tick`
  has an existing early return and is not in `client-checks.yml`).
- QA level: 2 (structural refactor verified by clean DLL build and Wine tests).

## 2026-12-03 - Deduplicate nlohmann/json.hpp across ServerSync and NativeLinux

- Remove the duplicate `NativeLinux/third_party/nlohmann/json.hpp` and
  `NativeLinux/third_party/nlohmann/LICENSE.MIT` copies; keep
  `ServerSync/third_party/json.hpp` and `ServerSync/third_party/LICENSE.MIT`
  as the single canonical vendored copy (preserving Docker/AppImage/Windows
  server license packaging paths unchanged).
- Point `NativeLinux/native_common.hpp`, `NativeLinux/Makefile`, and
  `NativeLinux/third_party/README.md` at `../ServerSync/third_party/json.hpp`.
- Checks: `g++ -std=c++17` builds of `ServerSync/catalog.cpp` and
  `ServerSync/news.cpp`, `make -C NativeLinux` targets (`reriff-reference`,
  `test-vehicle-behavior`), and `make -C Decomp test-matching` +
  `test-matching` execution (`Exact comparison and IL header/exception-section
  regressions passed`).
- QA level: 2 (C++ compilation and matching regression verified).

## 2026-12-03 - Hide close-range intersecting foreign road chunks

- `ExperimentalMenu/race_culling.h`:
  - Remove the pre-`59b42be` `distance > 180.0f` floor, the `±160`-block `race_chunk_near_player` guard, and the `i == nearest || distance < 2.0f` 3D-overlap protections that forced intersecting foreign track surface chunks (and their rails) visible whenever they crossed close to the car.
  - With 3D-matched `race_occluder_block` (`race_occluder_locate_block`), protect the player's drivable road via `[block - 24, block + 48)` (`RACE_CHUNK_PROTECT_BEHIND`/`RACE_CHUNK_PROTECT_AHEAD`) and require the containing chunk to stay within 100 m of `race_occluder_pos` before hiding any foreign chunk.
  - Replace the sparse 8-sample point check (`40 m` vertical window) with 3D segment-to-segment corridor intersection (`race_occluder_segment_hit` / `race_occluder_chunk_crosses`, `11 m` horizontal radius + `3 m` hysteresis, `8 m` vertical clearance + `3 m` hysteresis) against `race_occluder_track` while skipping segments within `RACE_CHUNK_SEAM_GAP` (`24` blocks) of the tested chunk so continuous road seams never self-intersect and overhead loops stay visible.
  - Update `race_culling_force_custom()` to re-invoke `race_culling_visual(rail, 1)` when a previously hidden chunk rail becomes visible again.
- `ExperimentalMenu/test_prop_retention.c`:
  - Update chunk protection/hiding checks for close-range crossings (`distance = 0..300 m`), add `race_occluder_chunk_crosses()` coverage (mid-segment perpendicular crossings, loop arms, high overpasses, parallel tracks, seam exclusion, hysteresis), and add end-to-end `race_culling_road_chunks_apply()` checks.
- Checks: `clang-format` 22.1.8, Zig 0.14.1 (`-Wall -Wextra -Werror`) builds of `ReRiff.Notify.dll` (`scripts/build-windows-launcher.py --component client`) and `test_prop_retention.c` / `test_menu.c` / `test_retention_trim.c` / `test_track_pool.c`, plus Proton 11 Wine execution of `test_prop_retention.exe`, `test_retention_trim.exe`, and `test_track_pool.exe` (`PASS`; `test_menu.exe` window creation skipped/failed in headless sandbox without display).
- QA level: 2 (native build and Wine unit/culling regressions pass; live in-game replay verification pending).

## 2026-12-02 - Close server _User/admin auth holes and fix rr_random_hex bounds

- `vendor/riffapi-local-extended/riffapi-local.py`:
  - `include_pointers()` now passes loaded pointer targets through `redact_object()`, and `is_user_class()` checks `safe_component(cls) == "_User"` so pointers to `_User` and sanitized class aliases (such as `@User`) cannot bypass secret redaction; `query_class()` also redacts `_User` records before `where`/`order` evaluation so queries cannot oracle `sessionToken` or password hashes.
  - Protect `/classes/_User` (and `/batch` operations targeting `_User` or sanitized aliases) from unauthenticated and cross-user writes: `POST /classes/_User` returns 403 (`code: 206`), `PUT`/`DELETE /classes/_User/<id>` require a matching `X-Parse-Session-Token` (constant-time comparison), direct writes to `passwordHash`/`passwordSalt`/`sessionToken` are rejected with 403, self-password updates are PBKDF2-SHA256 hashed, and username collisions are rejected. Added `DELETE /admin/api/classes/<cls>/<id>` and updated `admin.html` to delete through the admin API.
  - Guard Parse `$regex` queries with `is_safe_regex()` (rejecting nested quantifiers, quantified alternations, lookarounds, backreferences, large repeat bounds, and excessive unbounded quantifiers) plus a 4096-char value cap to prevent ReDoS stalls.
  - Redact sensitive query-string parameters (`password`, `token`, `secret`, `key`, plus `where` on `/login` and `_User` paths) in `_log_request()` so standalone `riffapi-local.py` never writes `/login` passwords into `data/requests.log`.
- `STATUS-handoff.md`: replace literal local home/Steam paths with placeholders (`<worktrees>/...`, `<Steam>/...`).
- `.clang-format`: add root `.clang-format` matching `NativeLinux/.clang-format` with `SortIncludes: Never` (also added to `riffracer-customs` and `RiffRacer-SaveEditor`); ran `clang-format` 22.1.8 across 107 files in `ExperimentalMenu/` (excluding generated `gaTrackStrip_ctor_blob.h`), 37 clean files in `riffracer-customs/LiveryMaker/` (preserving 2 files with uncommitted edits), and 10 files in `RiffRacer-SaveEditor/src/`; retired clean stale worktrees (`ReRiff-audit-fixes`, `beta4-car-package-fix`, `client-beta-124`, `riffracer-customs-audit-fixes`).
- `docker/server.py`, `LinuxRuntime/serve.py`, `compose.yaml`, `docker/server.env.example`:
  - Default `RERIFF_ADMIN_LOCAL_BYPASS` to `0` (opt-in only) so host-networked container deployments behind a reverse proxy or tunnel fail closed on loopback.
  - Even when `RERIFF_ADMIN_LOCAL_BYPASS=1` is enabled (or on the launcher-owned local server in `LinuxRuntime/serve.py`), loopback bypass is refused if any proxy forwarding header (`Forwarded`, `X-Forwarded-For`, `X-Forwarded-Host`, `X-Forwarded-Proto`, `X-Real-IP`, `CF-Connecting-IP`, `True-Client-IP`) is present or `Host` is not a loopback address.
- `NativeLauncher/staging_temp.h`:
  - Fix `rr_random_hex()` writing `2 * min(hex_chars, 16)` WCHARs instead of `min(hex_chars, 32)` WCHARs, which overflowed caller buffers whenever `hex_chars < 32`. Now handles even/odd lengths up to 32, rejects `NULL`, and requests only `(count + 1) / 2` random bytes.
- Checks: `scripts.test_server_identity` + `scripts.test_local_server_lan` (25 tests: 24 pass, 1 skipped without LAN interface in sandbox), `scripts/test_server_routing.py` (4/4 pass), `Progression` (33/33 pass), `docs/tests/test_auth.py` and `docs/tests/test_ops.py` against live Waitress (pass), `packaging/test_*.py` (46 pass, 7 release-build skips), `scripts/test_client_update.py` (19/19 pass), Zig 0.14.1 `-Wall -Wextra -Werror` builds of `NativeLauncher/test_python_runtime.c`, all launcher components (`scripts/build-windows-launcher.py --component all`), `ReRiff.Notify.dll` (`--component client`), and all 39 `ExperimentalMenu/test_*.c` regressions, a native Linux UBSan/exact-allocation harness for `rr_random_hex()` across lengths 0..64 (pass), `riffracer-customs/LiveryMaker` `make all test` in `customs-anylinux-builder` (all 15 test suites pass), and `RiffRacer-SaveEditor` Zig Windows + Linux builds and `test-save`/`test-checkpoint` (pass).
- QA level: 2 (unit/integration and native compilation verified; Windows/Wine execution of `test_python_runtime.exe` and live container smoke pending).

## 2026-12-02 - Keep the portable car-slot runtime inert on pre-ReRiff servers

- `CarSaveRuntime` disables portable identity migration for the session when the
  loaded save has no isolated checkpoint (`path==null`), instead of throwing.
  A legacy server predates ReRiff isolation, so there is no envelope to carry
  identities; the original car/origin fallback runs and the session continues,
  leaving the native save untouched.
- Add the missing `ConfigFiles` stub to `CarSaveRuntimeSmoke`; the legacy opt-in
  read was referenced but not compiled into the test.
- Checks: net45 x86 `CarSaveRuntimeSmoke` build and run under Proton wine
  (PASS, including the legacy-with-checkpoint refusal); net40
  `ClientConfig.csproj` build. In-game legacy-server confirmation pending.

## 2026-12-01 - Cache the mod compose pass, parallelize song hashing and add the launcher Mods tab

- `ModArchiveCache` now writes the `.stat` sidecar on receipt-digest reuse, so a
  warm launch stops re-hashing the ~469 MB of existing mod archives.
- `PlanCars`/`PlanLiveries` gain a stat-keyed composition receipt: an unchanged
  mod set reuses the composed fingerprint and cached archive instead of
  re-reading the stock VFS and recomposing.
- Add a standalone `--mod-compose` action (`Patcher/ModCompose.cs`, dispatched
  from `Program.cs` and `LinuxClientHost.cs`) and invoke it from the launcher
  Mods tab, so decompress+compose+hash runs once per Apply outside the game; the
  launcher polls the host's progress onto the progress bar. Caches written
  before the alias sidecar existed recompose once to regenerate it.
- Parallelize the launcher's song hashing (`song_sync.h`) across worker threads
  with a per-worker `HCRYPTPROV`, keeping the JSON order and the pre-launch
  identity handshake.
- Add a **Mods** tab to the launcher (`mods.h`): enable/disable via `.disabled/`,
  multi-select (Ctrl+A / Ctrl+click / Shift+click), Delete with confirmation,
  and a layout that no longer overlaps the status/progress footer.
- Persist composed car/paint name aliases next to the car cache and re-register
  them on a compose-cache hit, so custom names such as PATTY survive reuse.
- Link `ModCompose.cs` and the managed compose classes into the net45
  `InstallerPatcher.csproj`; the Windows launcher runs `--mod-compose` through
  `ReRiff-Patcher.exe`, and the project lists compile items explicitly.
- Checks: client and launcher `-Wall -Wextra -Werror` builds; `test_mods`,
  `test_song_cache`, `test_song_sync`, `test_performance_cache` under Proton
  wine; `CarSlotsSmoke`, `LiveryMergeSmoke`; net45 `InstallerPatcher` and
  `ModArchiveCacheSmoke` builds; real-fixture compose harness writes the alias
  sidecar (`C pat PATTY`); `git diff --check`.
- QA level: 2 for the compose/launcher changes; PATTY confirmed in the live
  garage (level 4).

## 2026-12-01 - Fix photo-mode HUD toggle and pin L3 effect chords

- Photo mode now drives the race HUD from its own `race_photo_hud_hidden`
  state through `race_hud_set_visible()`, instead of re-reading the native
  show flag while the toggle is in flight (the flag is intermittent at that
  moment and could immediately re-hide the HUD). The native flag is only
  queried for the optional `race_orbit_trace` log line, and the non-photo
  path still uses the original native toggle.
- Add `ExperimentalMenu/test_photo_hud.c`: checks the Select edge detection and
  both HUD directions in photo mode, the unchanged non-photo toggle, and that
  `left_thumb+a` / `left_thumb+x` parse as two-button chords while a bare `a`
  does not (DOF/bloom require L3).
- Wire the new test into the Windows regression loop in
  `.github/workflows/client-checks.yml`.
- Checks: client DLL builds with `zig cc -Wall -Wextra -Werror`; the photo HUD,
  prop retention, Last.fm scrobbler, customs unlocks and menu tests all PASS
  under Wine; `git diff --check` clean.
- QA level: 3 (automated regression plus Wine run; no live race playtest).

## 2026-12-01 - Refresh README feature list and stable/beta notes

- Replace the `README.md` feature summary with a grouped Features section under
  a Stable (`1.4.9`) / Beta (`1.5.0-beta.10`) banner, marking Beta-only items:
  servers/singleplayer, music picker, graphics/photo mode, controls/launcher,
  mods/custom cars, progression/prestige and scrobbling/languages.
- Fix the launcher-screenshot caption (`1.4.0` → `1.4.9`) and the Steam
  virtual-keyboard note (Bazzite 45: works in Steam Gaming Mode / Gamescope, not
  KDE desktop mode).
- Clarify the paint-discount default split: Stable `1.4.9` (`legacy`,
  10/20/25% max 30%) vs Beta `1.5.0-beta` (`interval`, 20% at level 10 → 50% at
  level 40); note the packaged server defaults to the Beta `interval` policy.
- Replace the outdated "ReRiff 1.4.0" release section with a short Music search
  and shuffle section and point the update flow at the Updates guide.
- Checks: `git diff --check` clean; a personal-path grep on `README.md` returns
  no matches.
- QA level: 0 (documentation only).

## 2026-12-01 - Record Steam virtual-keyboard split by session mode

- Steam's virtual keyboard was tested on Bazzite 45: it opens and types into the
  music search field in Steam Gaming Mode, but it does not appear in KDE desktop
  mode.
- Checks: manual live playtest in both session modes; no automated test covers
  the Steam overlay keyboard.
- QA level: 4 for Steam Gaming Mode; desktop mode remains a known failure.

## 2026-11-30 - Cut 1.5.0-beta.10 experimental client and server beta

- Bump `VERSION` to `1.5.0-beta.10` and add the release notes: exact 3D model
  OBB occluders plus the 3D chunk locator, rail hiding and zero-sample
  filtering; the popout update window and startup auto-update gating; WP3
  launcher hardening; Wave 1/2 optimizations; and container admin Basic auth
  with the loopback bypass toggle.
- Pre-release CI verified green: client checks `46577280801` (Wave 2, head
  `ed6cebf`), `46573652099` (Wave 1), launcher checks `46573651948` (Wave 1)
  and container `46570197153` (WP5) all completed successfully.
- Sync `codex/server-security` with `codex/stabilization` so the
  `:experimental` container image reports the same `VERSION`.
- Checks: release-metadata and client-update tests pass locally; `git diff
  --check` clean.
- QA level: 1 (release cut and metadata).

## 2026-11-30 - Stop picker search rebuild storm and cache singleplayer classes

- `ClientConfig/LibrarySearchScan.cs`: `LibrarySearchSnapshot` now separates a
  hit cap (`LimitReached`, still always retried) from inaccessible folders
  (`UnreadableFolders`, a stable condition). A snapshot with permanently
  unreadable folders no longer reports `reason=partial`, so an unchanged
  library reuses its built index instead of re-walking all 14,011 tracks on
  every picker open; catalogue changes and the 10-minute age window still
  refresh it. The live log showed 40 permanently-unreadable folders —
  L'Arc-en-Ciel album folders under the SFTP-mounted `AftonRemote` music root
  that Wine/Proton cannot enumerate — which is what forced every launch to
  re-scan the whole library.
- `ClientConfig/NativePickerSearch.cs`: the shuffle roll now caches each
  folder's filtered candidates and their `PickerShuffle.Signature` on the
  session instead of re-filtering every song and re-hashing every path on
  every roll (`RollMatches`/`RollSignatures`); the shuffle bag, refill and
  last-track exclusion semantics are unchanged.
- `ClientConfig/Singleplayer.cs`: `All(cls)` caches deserialized objects per
  class and returns deep copies so `RefreshFiles`, login and update mutations
  never corrupt the cache. Entries are invalidated on `Save`/`DELETE` and
  re-verified against the class directory's mtime and `.json` count, so files
  written directly into the storage folder are still discovered.
- `ClientConfig/Tests/PickerSearchSmoke.cs`: asserts stable unreadable folders
  no longer force a rescan while a hit cap still does.
- Checks: `ClientConfig.csproj`, `ModArchiveCacheSmoke`, `PickerSearchSmoke`
  and `PickerSearchBridgeSmoke` build against the .NET Framework references;
  `ModArchiveCacheSmoke` and `PickerSearchSmoke` pass (239 assertions), and a
  raw-HTTP singleplayer cache check (reuse, PUT/DELETE invalidation, external
  write discovery, mutation isolation) passes under Mono.
- QA level: 2.

## 2026-11-30 - Stat fast path for mod archive cache reuse

- `ClientConfig/ModArchiveCache.cs`: `Cache()` now reuses an existing
  `.reriff-*` archive pair through a sidecar `.stat` recording the produced
  `.dat`/`.zip` length and last-write ticks, instead of re-hashing both
  archives on every launch. Loose-file SHA-256 content hashing is retained: it
  is the cache's content address and the only way to catch a
  same-size/same-mtime in-place edit (asserted by `ModArchiveCacheSmoke`). Any
  missing/corrupt sidecar or stat mismatch falls back to the existing receipt
  content check, and the sidecar is written atomically after the receipt.
- `ClientConfig/Tests/ModArchiveCacheSmoke.cs`: asserts the second prepare
  reuses the cache through the stat fast path (`FastPathReuses`), a loose-file
  size/mtime change rebuilds, and a corrupted archive rebuilds then reuses
  through the fast path again.
- Checks: `ClientConfig.csproj` and `ModArchiveCacheSmoke.csproj` build against
  the .NET Framework 4.5 references; `ModArchiveCacheSmoke` passes (all
  existing assertions plus the new fast-path assertions).
- QA level: 2.

## 2026-11-30 - Cache readable() per frame and bucket road-chunk triangles

- `ExperimentalMenu/engine_menu.c`: `readable()` keeps a 16-entry MRU cache of
  verified committed `[base, end)` ranges. It is used only on the thread that
  called `readable_cache_reset()` (the culling frame thread) and
  `race_culling_frame()` resets it every frame, so pages unmapped by the game
  are re-verified. Spans crossing two adjacent regions still walk each region.
- `ExperimentalMenu/race_culling.h`: `race_culling_road_chunks_split` computes
  the chunk extents once, then counts and buckets triangles in two linear
  passes using `min`/`max` index arithmetic (a triangle fits at most two
  adjacent chunks) instead of scanning every triangle for every chunk. Vertex
  ranges, triangle order, reversed backfaces, samples and logs are unchanged.
- `ExperimentalMenu/test_prop_retention.c`: covers cross-region `readable()`,
  cache reset, main-thread-only cache use, exhaustive chunk-span equivalence
  and bucketed triangle lists against the old per-chunk scan.
- Checks: client DLL builds with Zig 0.14.1 (`-Wall -Wextra -Werror`);
  `test_prop_retention`, `test_track_pool`, `test_retention_trim`,
  `test_customs_unlocks`, `test_cjk_direct`, `test_menu` and
  `test_progression_probe` pass under Wine 11.0.
- QA level: 2.

## 2026-11-30 - Cut launcher INI polling and song-sync hashing overhead

- `NativeLauncher/launcher.c`: `read_settings_signature` now checks
  `GetFileAttributesExW` metadata (existence, size, last-write time) for
  `server.ini`, `client.ini` and `singleplayer.ini` on every 500 ms tick and
  only runs the FNV content pass when that tuple changes, on the first poll or
  after `save()` forces a re-read. Atomic replacements and live edits still
  reload exactly as `test_menu_persistence` expects.
- `NativeLauncher/song_hash_cache.h` + `song_sync.h`: one `HCRYPTPROV` is
  acquired per song-sync pass and reused by `song_path_key`/`song_hash`
  instead of acquire/release per file, and `song_hash_cached`/`song_hash_store`
  use a 32K-slot open-addressed index built on load (updated on insert/evict)
  instead of scanning up to 10,000 entries. The sidecar header, record layout,
  expiry and file-metadata checks are unchanged.
- Checks: launcher/setup/updater build with Zig 0.14.1
  (`-Wall -Wextra -Werror`); `test_song_cache`, `test_performance_cache`,
  `test_menu_persistence`, `test_auto_preferences`, `test_update_dialog` and
  `test_steam_arguments` pass under Wine 11.0.
- QA level: 2.

## 2026-11-30 - Expand CI test discovery with self-contained tests

- Verify every candidate test locally, then wire the passing ones into CI:
  - `launcher-checks.yml` gains the three native launcher regressions
    `test_update_details`, `test_update_download_errors` and `test_python_runtime`
    (compiled `-Wall -Wextra -Werror`, all pass under Wine 11.0).
  - `client-checks.yml` gains three native client regressions
    `test_customs_unlocks`, `test_cjk_direct` and `test_menu` plus four stdlib
    Python suites (`scripts/test_inspect_game_state.py`,
    `scripts/test_loose_mod_package.py`, `scripts/test_native_archive.py` and
    `packaging/test_logging_policy.py`), with path filters for the new suites
    and the modules they import.
  - `container.yml` runs `scripts/test_server_routing.py` and
    `packaging/test_logging_policy.py` inside the built image, with path
    filters for `scripts/server_routing.py` and `packaging/logging_policy.py`.
- `ExperimentalMenu/test_sign_strips.c` is intentionally left out: it exercises
  the ahead-sign side strips disabled in `8069617` ("Leave score-zone scrolling
  rails vanilla"), so its `ctor_calls==4` assertion fails and it no longer
  reflects shipped behavior.
- Checks: the 7 native regressions and 5 Python suites all pass locally
  (Zig 0.14.1 → Wine 11.0, Python 3.12); `yaml.safe_load` and actionlint pass
  with zero errors; `git diff --check` clean.
- QA level: 1 (CI test discovery).

## 2026-11-30 - Pin container base images and harden pip installs

- Pin the `Dockerfile` base images to verified manifest-list digests:
  `gcc:14-bookworm@sha256:5e927c284bf55a7dc796262e311a0703344f62f41f5621eb56843111b1d37e15`
  and `python:3.13-slim-bookworm@sha256:f0fa218d5b06f9b9235024fa061cde2cb141f726de52134471053d2d9b5324a3`
  (both confirmed with `skopeo inspect --raw` against docker.io).
- Add `--no-cache-dir` to every inline `python -m pip install` in the workflows
  (keeping the pinned `Pillow==13.0.0` and `-r .../requirements.txt` versions).
- Port the Windows package balance-file requirement: `Progression/balance.py`
  and `Progression/balance.json` are now required by `windows_package.install()`
  and asserted in `LinuxRuntime/test_windows_package.py`, matching the
  `codex/experimental-client` change.
- Checks: `python -m unittest discover -s LinuxRuntime -p 'test_*.py' -v` passes
  (13 tests, 1 Windows-only skip); `yaml.safe_load` + actionlint pass; `git diff
  --check` clean.
- QA level: 1 (build inputs and the Windows package contract).

## 2026-11-30 - Pin CI actions to commit SHAs and split container publishing

- Pin every external GitHub Action to its verified 40-char commit SHA across all
  `.github/workflows/*.yml`: checkout v6, setup-python v6, setup-dotnet v5,
  cache v6, upload-artifact v7, download-artifact v8, setup-buildx-action v4,
  build-push-action v7, metadata-action v6, login-action v4. Upgrade the three
  Node 20 actions to their Node 24 majors (cache v4→v6, upload-artifact v4→v7,
  download-artifact v4→v8); each SHA verified with
  `gh api repos/<owner>/<repo>/commits/<sha> --jq .sha` before writing.
- Add `persist-credentials: false` to every `actions/checkout` step that lacked
  it, add `concurrency` to `documentation.yml`, and split `container.yml`'s
  single job into `test` (permissions `contents: read`; builds
  `reriff-server:ci` and runs the Compose/unit/smoke/multiplayer/recreation
  suites; outputs `publish`/`name`) and `publish` (`needs: test`, runs only when
  `publish == 'true'`, holds `packages: write`, logs in to GHCR and pushes with
  the warm GHA buildx cache). Pull requests never receive `packages: write`.
- Add `.github/dependabot.yml` for weekly `github-actions`, `pip` (`/docker`,
  `/packaging`) and `docker` (`/`) updates.
- Checks: `python3` `yaml.safe_load` and `/tmp/opencode/actionlint
  .github/workflows/*.yml` both pass with zero errors; `git diff --check` clean.
- QA level: 0 (CI configuration only).

## 2026-11-30 - Add popout update window and gate startup auto-update

- Split `NativeLauncher/auto_update.h` into a two-phase API while preserving
  the combined `check_updates()` wrapper for the skipped-launcher unattended
  worker and `test_update_download.c`. `check_available_update()` fetches the
  GitHub release list, `release.json` and the optional `RELEASE-NOTES.md` asset
  (bounded to 64 KiB, UTF-8→UTF-16 with `\r\n` normalization, silent fallback
  when missing), checks `release_needs_install(...)` and fills an
  `UpdateCandidate` without downloading the package. `install_available_update()`
  downloads/verifies `SHA256SUMS` and the package, runs preflight, stops the
  server, writes `apply-command.txt`, copies `ReRiff-Updater.exe` and hands off.
- Add `NativeLauncher/update_dialog.h`: a modal/owned popout update window
  matching Riff Racer Customs' panel (484×454 client, `WS_CAPTION|WS_SYSMENU`,
  centered on the launcher, `COLOR_BTNFACE`, Segoe UI −16, 12 px padding, 8 px
  spacing). It shows the installed version, a Stable/Beta channel selector
  synced with the launcher's experimental checkbox, an "Auto-update when
  skipped" checkbox synced with `[launcher] auto_update_on_skip`, a status
  line, a marquee/determinate progress bar, a read-only release-notes box, and
  `Check now` / `Install <version>` / `Close` actions. The dialog checks on
  open without auto-installing; worker threads only ever update controls
  through `PostMessageW` (the shared status/progress sinks are redirected to
  the dialog while it is open).
- Relabel the launcher `UPDATE` button (ID 110) to "Updates…" and open the
  popout dialog instead of the old one-shot check; keep control IDs 101..119,
  `experimental_checkbox` (ID 111) and `update_details.h` intact.
- Add `should_auto_check_on_startup()` and use it in `wWinMain`, so an update
  check runs only for an unattended skipped launch with opt-in auto-update —
  opening the launcher GUI (even with `--show-launcher` or
  `auto_update_on_skip=true`) never checks. Extend `test_auto_preferences.c`
  with all six gating combinations and add `test_update_dialog.c` covering
  dialog creation, channel/auto-update sync, button state transitions, the
  release-notes box and Close cancellation.
- Add `test_auto_preferences.c`, `test_steam_arguments.c` and
  `test_update_dialog.c` to the native regression list in
  `.github/workflows/launcher-checks.yml`.
- Tests: `test_release_channel`, `test_channel`, `test_languages`,
  `test_logging`, `test_menu_persistence`, `test_update_progress`,
  `test_performance_cache`, `test_log_timestamps`, `test_song_cache`,
  `test_auto_preferences`, `test_steam_arguments`, `test_update_details`,
  `test_update_download_errors`, `test_python_runtime`, `test_update_dialog`
  and `test_controls` (against the built launcher) pass under Wine; launcher,
  setup and updater build with `-Wall -Wextra -Werror`. Live install not run.
- QA level: 2.

## 2026-11-30 - Validate HTTPS redirects against a host allowlist

- Add `NativeLauncher/https_url.h` with a shared HTTPS URL parser and host
  allowlist (`rr_url_check`): a case-insensitive `https://` scheme, host parsed
  up to the first `/`, `:`, `?` or `#`, with embedded userinfo (`@`) and control
  characters rejected. GitHub release downloads allow only `github.com`,
  `api.github.com`, `objects.githubusercontent.com`,
  `release-assets.githubusercontent.com`, `github-releases.githubusercontent.com`,
  `codeload.github.com` and `uploads.github.com`; the private Python runtime
  allows only `www.python.org` and `python.org`.
- In `update_download` and `python_download`, open with
  `INTERNET_FLAG_NO_AUTO_REDIRECT` and follow 301/302/303/307/308 in a bounded
  loop (max five hops), re-validating every `Location` against the allowlist and
  refusing downgrades, untrusted hosts or missing destinations without touching
  the destination file.
- Extend `test_update_download_errors` with a scripted redirect mock covering
  the non-HTTPS and untrusted-host initial URL, a downgrade to HTTP, a bounce to
  an untrusted host, an allowed redirect that completes, and a chain over five
  hops; the remaining error cases use an allowed GitHub URL, and
  `example.invalid` is asserted as an untrusted host.
- Tests: `test_update_download_errors`, `test_python_runtime`,
  `test_update_details`, `test_steam_arguments`, `test_auto_preferences`,
  `test_update_progress`, `test_stop_server` and `test_linux_server` pass under
  Wine; launcher, setup and updater build with `-Wall -Wextra -Werror`.
- QA level: 2.

## 2026-11-30 - Remove temp-file races and centralize private staging directories

- Add `NativeLauncher/staging_temp.h` with TOCTOU-safe helpers shared by the
  launcher, setup, updater and local-server paths: `rr_staging_root` (a private
  per-user `%LOCALAPPDATA%\ReRiff\staging` base with a `%TEMP%\ReRiff-staging`
  fallback), `rr_create_unique_dir` (direct `CreateDirectoryW` of a 128-bit
  random name — no `GetTempFileNameW` + `DeleteFileW` race), `rr_is_safe_directory`,
  `rr_is_safe_regular_file` and `rr_remove_tree`. Every helper rejects
  `FILE_ATTRIBUTE_REPARSE_POINT`; the random ID uses `CryptGenRandom` (with a
  mixed-entropy fallback for a Wine prefix that is still initializing).
- Route the update work directory (`check_updates`), the Windows and Linux local
  server helpers, the language and uninstall actions, `stop_server`'s Wine
  branch and the private Python stage (`ensure_private_python`) through unique
  staging directories, each writing its `result.ini`/`result.txt` inside a
  private directory instead of a deleted shared `%TEMP%` file and cleaning up
  with `rr_remove_tree` on every exit path.
- Harden `updater.c`: verify `work` is a real, non-reparse directory and that
  both `resume-command.txt` and `apply-command.txt` are regular non-reparse
  files before reading them, so a planted junction cannot redirect the handoff.
- Fix `test_update_details` cleanup for the routed `client.ini` the config shim
  writes; extend `test_python_runtime` to assert `rr_create_unique_dir` yields
  distinct 32-hex names and refuses a missing parent.
- Tests: `test_python_runtime`, `test_update_details`, `test_stop_server`,
  `test_linux_server`, `test_steam_arguments`, `test_auto_preferences`,
  `test_update_progress` and `test_update_download_errors` pass under Wine;
  launcher, setup and updater build with `-Wall -Wextra -Werror`.
- QA level: 2.

## 2026-11-30 - Move launcher UI updates off worker threads

- Add `WM_STATUS` and `post_status()` so the update worker posts status text to
  the UI thread instead of calling `SetWindowTextW` across threads;
  `procedure()` applies and frees the heap copy.
- Route `python_runtime_prompt` through a `launcher_prompt` dispatcher: workers
  with a live window send `WM_PROMPT` and block on the answer, so `MessageBoxW`
  runs only on the UI thread (or headless with no owner HWND).
- In setup, snapshot the Private-Python consent checkbox on the UI thread before
  spawning the install worker, and post the `setup_prompt` status text to the
  setup window instead of setting it from the worker.
- Tests: `test_update_progress`, `test_python_runtime`, `test_update_download_errors`,
  `test_steam_arguments` and `test_auto_preferences` pass under Wine; launcher,
  setup and updater build with `-Wall -Wextra -Werror`.
- QA level: 2.

## 2026-11-30 - Share Windows argv quoting and bound every launcher command line

- Add `NativeLauncher/command_line.h` with bounded, `CommandLineToArgvW`-
  compatible helpers: `rr_cmd_append_char`, `rr_cmd_append_arg`,
  `rr_cmd_append_args`, `rr_cmd_append_tail` and `rr_cmd_build`. Every argument
  is quoted and backslashes are doubled before embedded/closing quotes; a
  truncation returns `FALSE` instead of dropping the closing quote.
- Route all command-line builders through it with length checks: launcher
  (`append_game_argument`, `game_command`, `stop_server`), installer (setup
  `--game-dir` and the Python patcher invocation — a trailing backslash in the
  game path no longer breaks the quotes), auto-update (`update_command`, updater
  handoff, `save_auto_resume`), updater relaunch, local server, languages,
  uninstall and Linux server helpers. `python_ps_literal` is unchanged.
- Extend `test_steam_arguments` to round-trip trailing backslashes, spaces,
  embedded quotes, empty arguments, Unicode and buffer-too-small refusal through
  `CommandLineToArgvW`.
- Tests: `test_steam_arguments`, `test_auto_preferences`, `test_stop_server` and
  `test_linux_server` pass under Wine. `test_lastfm` fails on the unchanged
  Last.fm path under Wine (`advapi32.SystemFunction036` unimplemented), matching
  the pre-change behavior.
- QA level: 2.

## 2026-11-30 - Test building occluders against exact 3D model bounds

- Query `elGraphicsDevice::getModelExtents` (vtable +64, RVA `0x80d408`) — the
  exact model-bounds call `gaTrackStrip` uses at spawn time — and cache each
  model's `(size, center)` by token.
- Test each building visual (types 8, 9, 11, 12, 13) using an exact 3D oriented
  bounding box (visual world matrix at `+40` + model center/extents, expanded
  by the 6 m road half-width and vertical clearance) against the road polyline.
- Drop the origin-only screen corridor for buildings: wide buildings whose
  origin sits 25-35 m off-centre now hide when their mesh crosses the road,
  while roadside buildings that clear the track stay visible without side pop.
- Tests: `test_prop_retention` verifies wide-crossing vs roadside-clearing OBBs
  and tall-from-below vs short-city-below OBBs under Wine.
- QA level: 4. Verified live on Gackt - Vanilla and across multiple other tracks
  with no side pop-in or road surface culling. Installed
  `1001e737a6dad81a2ef946f190c4a848e40f42ec389462fce4fdd1fca85cdd92`.

## 2026-11-30 - Locate the occluder road block from 3D chunk positions

- Replace the drifted `distance / average_block_distance` occluder block lookup
  with `race_occluder_locate_block`, matching 3D distance to captured road
  samples plus forward tangent alignment (with a tiny distance-estimate
  tie-breaker).
- On Vanilla (Gackt), the average-distance estimate had drifted ~300+ blocks
  (~430 m) ahead of the car, placing the entire occluder polyline off the road
  the car was driving on and leaving the mid-track pink building unhidden.
- Narrow the behind-car polyline window back to `block - 24` (~96 m behind)
  now that `occluder_block` tracks the car accurately.
- Tests: `test_prop_retention` covers 3D chunk location under 300+ block
  estimate drift and passes under Wine.
- QA level: 2. Live replay of the mid-track pink building pending.

## 2026-11-30 - Hide chunk rails with the road mesh

- `race_culling_force_custom(strip,false)` hid the custom road mesh but returned
  before hiding the strip's rail/sign visuals. A "culled" crossing loop still
  appeared as a ring of neon rails and barriers, which matches the mid-race and
  photo-orbit videos.
- Hide the +268/+300 rail/sign visuals and notify their visibility callback
  whenever the custom mesh is hidden. Re-showing still restores them.
- Test: `test_prop_retention` checks the custom mesh and all nine rail visuals
  are hidden together.
- QA level: 2. Live replay of the ring/intersection pending.

## 2026-11-30 - Hide only far crossing loops, not the near road

- Re-enable foreign-road chunk hiding by default with a far-only rule: hide a
  crossing chunk only when it is more than 160 blocks and 180 m away, and never
  inside the +/-160-block player window. A loop close enough to drive on is the
  road surface and must stay visible.
- Added `race_chunk_should_hide` and native coverage for near/far, crossing and
  non-crossing chunks.
- The 1:19-1:22 object is the distant track loop/intersection; the same rule
  should hide it while leaving the immediate surface intact.
- QA level: 2. Driving replay of 1:19-1:22 pending.

## 2026-11-30 - Preserve the analysis-dump diagnostics on their own branch

- `codex/analysis-dump` at `3d3d6e2` carries `SectionTrace.cs`, `TempoTrace.cs`,
  the `NativeReelBridge` wiring and the build-script/csproj inclusion; `dfb1b17`
  adds `reports/ANALYSIS-DUMP-HANDOFF.md`.
- The installed diagnostic `ReRiff.ClientConfig.dll` is `2ef0e30c...` and both
  trace switches are enabled in `client.ini`. Dump files stay outside the
  repository.
- `scripts/dev-install-client.py` now refuses to replace the diagnostic helper
  unless `--component notify` or `--force` is used.
- QA level: 1 (documented and preserved; diagnostic capture already validated in
  the handoff).

## 2026-11-30 - Hide complete type 11/12 arch strips near the car

- Per-block tests hid only the arch blocks whose origin fell inside the band;
  the rest of the ring remained visible. Type 11/12 strips now hide as one
  structure when their local progress reaches the car (20-block lead-in/trail),
  with the per-visual test as a fallback.
- Added `race_structure_strip_near` and a native test for the local-progress
  window.
- The reported clip was paused/free-camera (`paused=1`); the occluder follows
  the car's road, not an arbitrary photo camera. Driving replay still needed.
- QA level: 2. Live driving replay of the 2:11 arch pending.

## 2026-11-30 - Cull track arches and narrow the ordinary building band

- The candidate trace identified the 2:11 obstruction as strip types 11/12:
  track arches / overhead structures, which the occluder did not treat as
  buildings at all.
- Hide types 11/12 with a wider lateral band (30 m world or a +24 m screen
  allowance) because their origin sits beside or above the road even though the
  structure spans it.
- Narrow ordinary building visuals (types 8/9/13) back to a 10 m screen band
  and remove the lateral/overhead probes, which were hiding side buildings and
  causing the reported pop-in/out.
- Keep the candidate trace so any remaining type 11/12 or sign miss is visible.
- Tests: `test_prop_retention` covers the narrow building band, the wide
  structure band and the overhead/below-road cases.
- QA level: 2. Live replay of 2:11 and the side-pop check pending.

## 2026-11-30 - Probe building extents and trace near-candidate occluders

- Test a small lateral footprint and, for objects near or above the car, an
  overhead column instead of only the visual origin. Wide slabs and towers
  whose origin sits outside the road band were staying visible.
- Log up to five visible near-candidates per trace frame with their strip type,
  position and progress so the remaining 2:07 obstruction can be identified as
  a building visual or a sign/track section.
- Tests: `test_prop_retention` covers a wide building whose centre is outside
  the band; native culling tests pass under Wine.
- QA level: 2. Live replay of the 2:07 obstruction pending.

## 2026-11-30 - Adopt a stable-release optimization gate

- Stable promotions now require the optimization pass in
  `docs/agents/stable-release-optimization.md`: launcher cold/warm start, game
  launch and load, long-track generation, mod/font initialization, music
  search/index latency, caches and release payload size.
- Record medians in `MODLOG.md` and `STATUS-handoff.md`; resolve or explicitly
  accept any regression over 10% before promoting a prerelease to stable.
- QA level: 0 (process policy).

## 2026-11-30 - Stop culling the playable road and allow overhead occluders

- Gate foreign-road chunk hiding behind `[graphics] hide_foreign_road`,
  default `false`. A chunk that is actually part of the road ahead was being
  hidden as a crossing, removing the surface immediately in front of the car.
- Reject screen occluders only when they are far **below** the road. Overhead
  bridges and towers were rejected by the symmetric height check and stayed in
  the track view.
- Tests: `test_prop_retention` covers overhead hits and below-road rejection;
  native culling tests pass under Wine.
- QA level: 2. Live replay of the 1:07 surface and 2:01 overhead cases pending.

## 2026-11-30 - Accelerate local builds and split the release pipeline

- Add `scripts/dev-install-client.py` for the fast local loop: build only
  `ReRiff.Notify.dll` / `ReRiff.ClientConfig.dll`, back up the installed copies
  content-addressed under `.bak/versions`, and install them without packaging.
- Start the Linux and server build jobs immediately in the release workflow and
  gate the packaging job on the existing checks. The previous pipeline waited
  for every check before doing any build.
- Build release-branded launcher/setup/updater and client DLLs in the reusable
  check workflows and reuse those artifacts in the release instead of building
  them twice.
- Cache the pinned Zig/Python tools, pip, NuGet, Zig object caches, font packs,
  Windows wheels and AppImage Docker layers between runs.
- Skip re-extracting an already cached Zig toolchain.
- Validation: `workflow_dispatch` with `publish=false` completed successfully
  in 7m32s wall time (package job 94s) versus 13m52s before. The first run used
  cold caches; client-checks still dominated at 5m49s including the release
  artifacts.
- QA level: 1.

## 2026-11-30 - Reject zero-padding road samples from the occluder polyline

- The new `Occluder xyz` trace exposed `road_last=(0,0,0)`: a captured chunk
  contained zero padding vertices, so the road polyline ran back to the world
  origin. That bogus segment broke the building hit test as the car approached
  and let the obstruction reappear.
- Skip non-finite and all-zero chunk samples in both the normal window and the
  finish fallback. A chunk with no valid samples no longer contributes.
- The same trace confirms the live axis convention: player and road Y change
  with elevation while X/Z stay horizontal (Y-up world space).
- Tests: `test_prop_retention` covers zero-sample rejection; native culling
  tests pass under Wine.
- QA level: 2. Live replay with the filtered polyline pending.

## 2026-11-30 - Keep occluders hidden while the car is inside them

- Build the occluder road polyline from 160 blocks behind the car to 80 ahead,
  instead of 4 behind. A building the car was driving through dropped out of
  the forward-only window as soon as its origin passed the player, so it
  reappeared while the car was still inside it.
- Remove the synthetic player point from the normal window; the behind/ahead
  samples now bracket the car. Keep it for the finish fallback, where the
  nearest chunks are ahead of the player.
- Extend the protected road-chunk window to 160 blocks behind and ahead, so
  the surface under and around the car is never treated as a foreign crossing.
- Log the player and first/last road sample XYZ with the culling trace to
  confirm the game's axis convention and scale during live tests.
- Tests: `test_prop_retention` covers the behind chunk window and fallback
  polyline; full native culling tests pass under Wine.
- QA level: 2. Live replay with the new `Occluder xyz` trace pending.

## 2026-11-30 - Fix occluder depth alignment, below-road hiding and road protection

- Compare a building with the road at the building's own camera depth instead
  of a road sample at a different depth. The old comparison used the wrong
  perspective and hid side blocks far too eagerly.
- Reject a screen hit when the building is more than 60 m above or below the
  road at that depth. City blocks below an overpass shared the road's screen X
  and disappeared, then popped back when the hold expired.
- Protect every road chunk inside the occluder sample window (block - 4 to
  block + 80), not only the chunk containing the block index, so the surface
  under and immediately ahead of the car cannot be culled.
- Shorten the occluder hold from 120 to 45 frames (about 0.75 s) so a false hit
  cannot hide a whole skyline for two seconds.
- Tests: `test_prop_retention` covers below-road rejection, depth-aligned
  screen hits, the shorter hold and the road-window protection.
- QA level: 2. Needs a live replay on the reported track.

## 2026-11-30 - Let operators require admin credentials on loopback

- Add `RERIFF_ADMIN_LOCAL_BYPASS` (default `1`). When set to `0`, requests from
  the container's own loopback also need the admin password or token, so a
  tunnel or a shared host cannot open `/admin` without credentials.
- Pass the setting through `compose.yaml` and document it in
  `docker/server.env.example`.
- Tests: 21 server identity/LAN tests pass, including loopback bypass on/off,
  the Basic challenge, wrong password and token success.
- QA level: 2. The experimental container image needs a republish.

## 2026-11-30 - Add browser password authentication for the container admin

- The container admin gate now accepts HTTP Basic credentials from
  `RERIFF_ADMIN_USER` (default `admin`) and `RERIFF_ADMIN_PASSWORD`, so a
  browser can open `/admin` off loopback without a custom header. Loopback
  stays exempt and `X-ReRiff-Admin-Token` still works for scripts/proxies.
- A missing or wrong password returns 401 with a Basic challenge when a
  password is configured; with no password or token, remote admin stays 403.
- Pass `RERIFF_ADMIN_USER`, `RERIFF_ADMIN_PASSWORD` and `RERIFF_ADMIN_TOKEN`
  through `compose.yaml`, and document them in `docker/server.env.example`.
- Tests: 20 server identity/LAN tests pass; the container smoke test checks
  the 401 challenge, wrong password, Basic success and token success.
- QA level: 2. Basic credentials travel with every request, so use HTTPS for
  public deployments; the live image needs a republish.

## 2026-11-30 - Prepare the 1.5.0-beta.9 experimental client beta

- Bump `VERSION` to `1.5.0-beta.9` and add the security/stability release
  notes, including the beta.8 fixes that were never published because its
  native regression run failed.
- Checks: release-metadata and client-update tests pass locally; the release
  workflow reruns launcher, client, Windows-loader and package checks.
- QA level: 1. The container `experimental` tag already carries the matching
  server fixes from `reriff/experimental-server`.

# ReRiff change log

Completed work, newest first. One entry per change: what moved, what ran, the QA
level reached and what is still unverified. QA levels are defined in `AGENTS.md`.
User-facing release text stays in `RELEASE-NOTES.md`; live state is in
`STATUS-handoff.md`.

## 2026-11-30 - Send the admin token in the container recreation test

- `docs/tests/test_container.py` now starts the container with
  `RERIFF_ADMIN_TOKEN` and sends the admin header, matching the new
  non-loopback admin gate.
- `docs/tests/test_auth.py` now expects a wrong password to be rejected with
  403 instead of silently reusing the account; the game derives credentials from
  its Steam ID, so a correct password still reaches the same user.
- Checks: syntax compile; covered by the container workflow.
- QA level: 1.

## 2026-11-30 - Keep trace logging from turning admin denials into 500s

- `trace-server.py` now leaves the response untouched when an earlier
  `before_request` aborts before the trace context exists. The admin gate's 403
  no longer becomes a 500 during response finalization.
- Tests: the traced non-loopback admin request returns 403; full server/LAN
  suite passes (20 tests).
- QA level: 1. Container smoke still needs a rebuilt image.

## 2026-11-30 - Require HTTPS for launcher downloads

- Reject non-HTTPS update URLs before opening WinINet and set
  `INTERNET_FLAG_SECURE` on update and private-Python downloads.
- Cover the rejected HTTP path in `test_update_download_errors`; use bounded
  stage removal for the fixture cleanup.
- Checks: launcher/setup/updater build; `test_update_download_errors` and
  `test_python_runtime` pass under Wine.
- QA level: 2. Redirect validation and temp-directory randomization remain open.

## 2026-11-30 - Raise launcher stack headroom and bound stage removal

- Build the launcher, setup and updater with an 8 MiB Windows stack reserve so
  the existing 64 KiB path buffers do not overflow the default 1 MiB main thread.
- Make private-Python stage removal use heap path buffers and a 64-level depth
  cap instead of two 128 KiB stack buffers per recursion.
- Checks: launcher/setup/updater build; `test_python_runtime` passes under Wine,
  including nested stage removal.
- QA level: 2. Argument quoting, temp-file TOCTOU and UI-thread safety remain
  open.

## 2026-11-30 - Stream Windows package extraction and tighten runtime errors

- Extract the Windows server archive in 64 KiB chunks and count actual
  decompressed bytes against the 256 MiB cap, instead of trusting ZIP headers.
- Replace `assert` in `entry.py --self-test` with explicit errors.
- Treat malformed or missing process records and already-stopped local servers
  as normal states instead of uncaught exceptions.
- Tests: 5 Windows package tests pass, 1 Windows-only test skipped.
- QA level: 1. The native launcher stack/quoting pass remains open.

## 2026-11-30 - Bound request bodies and make local writes durable

- Cap request bodies at 16 MiB in Flask and Waitress, cap batch operations at
  100, query `limit` at 10,000 and regex patterns at 256 characters.
- Skip tracing `GET /` healthchecks.
- Write stored objects and uploaded files through the fsynced atomic writer;
  read a single object by its path instead of scanning the class directory.
- Catch `KeyboardInterrupt` in the container entrypoint so `docker stop` can
  exit cleanly.
- Tests: 19 server identity and LAN tests pass, including the new size/batch
  bounds. Container smoke still needs a rebuilt image.
- QA level: 1. Remaining native launcher and CI packages are open.

## 2026-11-30 - Gate admin and protect user credentials

- Container `/admin` and `/admin/api/*` now require loopback or an explicit
  `RERIFF_ADMIN_TOKEN`; the local LAN app keeps its loopback-only control gate.
- `_User` records store PBKDF2-SHA256 password hashes, never plaintext; legacy
  plaintext records migrate on the next successful login and are rejected if the
  password is wrong.
- `/classes/_User`, `/batch` and `/admin/api/classes/_User` redact passwords,
  hashes, salts and session tokens.
- `/logout` revokes the presented session token.
- Request logging is disabled when tracing is off, redacts the session header,
  and omits login and `_User` bodies.
- Tests: 18 unit tests pass across server identity, path/file hardening, admin
  gating and credential lifecycle. Container smoke still needs a rebuilt image.
- QA level: 1. Container smoke and the remaining native/CI packages are open.

## 2026-11-30 - Reject path traversal and harden server file responses

- Add strict path components and real-path containment for classes and files.
  `.`/`..`, leading dots, separators and symlink escapes are rejected; `/batch`
  rejects traversal components instead of treating `..` as a class.
- Serve `/files/*` as `application/octet-stream` with `Content-Disposition:
  attachment`, `X-Content-Type-Options: nosniff` and
  `Content-Security-Policy: sandbox`.
- Split the local control status into a public `instance_id`; the 64-character
  stop token is no longer echoed by `/reriff-local/status`. `LocalServer.ready`
  compares the instance ID and keeps a read-only fallback for older servers.
- Use `secrets.choice` for object IDs and session tokens.
- Tests: `scripts.test_server_identity` and `scripts.test_local_server_lan`
  pass (16 tests); `docker/smoke_test.py` gained traversal and file-header
  checks but was not run without rebuilding the container.
- QA level: 1. Container smoke and admin/auth redaction are still open.

## 2026-11-30 - Make the screen corridor perspective-correct

- The fixed 12% screen corridor hid 39-46 buildings per trace sample and made
  side objects pop back after the 2 s hold, even though the obstruction was
  hidden correctly.
- Replace the fixed NDC width with a depth-aware limit: road half-width plus
  8 m at the road point's depth. A distant side object now gets a much narrower
  horizontal tolerance; near blockers keep a wider one. The hysteresis pad is
  reduced to 0.02 NDC.
- The 2 s hold remains for real hits.
- Checks: `test_prop_retention` covers screen-side, screen-edge with hysteresis,
  high-object and hold cases; native client builds. Installed
  `4399a186cf5a97f01e9fd7758344092c4f4d01a63e3adfe2911a1e9b1ae29edc`.
- QA level: 2. Retest on Gackt - Vanilla pending.
- Open: if side pop-in remains, compare with `hide_occluders=false` to separate
  the occluder from retention. If the obstruction stops hiding, widen the
  +8 m object margin, not the fixed NDC corridor.

## 2026-11-30 - Narrow the screen corridor and hold occluders

- The screen-space corridor was too wide horizontally: it hid many roadside
  buildings and toggled them at the edge. Narrow the x corridor from 0.16 to
  0.12 and reduce the on-road building radius from 4 m to 3 m.
- Increase the vertical band from 18 m to 60 m so tall structures above the road
  are still covered.
- Add a 120-frame (about 2 s) hold after a fresh hit. The same building no longer
  alternates visible/hidden while the camera crosses the corridor edge.
- The hold list is pruned once per frame and cleared when a new track is built.
- Checks: `test_prop_retention` covers narrow screen-side, high-object at 60 m,
  hold expiry/prune, and the existing track/finish cases; native client builds.
  Installed `8580b5a2c558354a06f57e40196c72a8c696169b96386679019c9092c1b0d158`.
- QA level: 2. Retest on Gackt - Vanilla pending.
- Open: if roadside flicker remains, narrow the x corridor to 0.10; if the
  obstruction still appears after the hold, increase the hold before widening.

## 2026-11-30 - Replace the near-building band with a screen-space road corridor

- The 22 m near-building band reintroduced roadside flicker on Gackt - Vanilla
  and still missed the medium mid-track obstruction. Remove it; the world-space
  building test is back to the road-width band.
- Add a camera-projected road corridor. The final race camera is read each
  frame; a building is hidden when its origin projects within 8% of half-width
  from the current road centreline and it is nearer than that road point. This
  follows the actual view instead of a world lateral radius.
- Trace `screen_camera=1` when the camera pose was available.
- Checks: `test_prop_retention` covers on-road, screen-over-road, screen-side,
  behind-camera, high-object, hysteresis and finish-overshoot cases; native
  client builds. Installed
  `9260ff9624e140dedb03b234ee991587b6e7d0af05785e046a7683197d5b2f67`.
- QA level: 2. Retest on Gackt - Vanilla pending.
- Open: if the obstruction remains with `screen_camera=1`, the object's origin
  projects outside the corridor or it is not a type 8/9/13 visual. Add a
  candidate trace for its type and position before widening anything.

## 2026-11-30 - Align the client default balance with the server

- Promote the interval discount policy from the local `singleplayer.ini` to the
  client default: 20% at level 10, then five percentage points every five levels,
  capped at 50%. The packaged server `balance.json` already used these values.
- Keep `discount_mode=legacy` selectable with the original 10/20/30 milestones.
  `ProgressionRewards.DefaultDiscount` now matches the interval default.
- Update `README.md` and the progression wiki page so the interval policy is the
  documented default rather than a custom example.
- Checks: `ProgressionLevelsSmoke` (3,643 checks) and `ProgressionRewardsSmoke`
  pass in a net8 harness; `Progression/test_balance.py` passes 15 tests and
  confirms the server defaults and fixture still match; managed client builds.
  Installed `ReRiff.ClientConfig.dll`
  `ff2e73deb5e53ba766740bea6122c907ab089bcc40ffc040b944f37ffe055573`.
- Build note: host .NET 8 with OpenSSL 4 rejects SHA-1 strong-name signing. The
  managed build was signed with the .NET 6 SDK container on OpenSSL 1.1.1; use
  the release CI or that container for future local managed builds.
- QA level: 2. Existing local `singleplayer.ini` already has the same values.

## 2026-11-30 - Widen the occluder band for close buildings

- A medium type 8/9 obstruction remained mid-track on Gackt - Vanilla with
  `occluders=0/0/0`: its mesh origin sat outside the 10 m road band even though
  the facade covered the track.
- Buildings within 100 m now use a band that widens toward the car (radius 4 m
  at 100 m, 16 m at the car, so the limit grows from 10 m to 22 m). The track
  polyline now starts at the car so a close side object is measured against the
  view line, not the next chunk sample.
- Checks: `test_prop_retention` covers the near scale, the car-start point and
  the finish overshoot; `test_retention_trim` and `test_track_pool` pass;
  `--component client` builds. Installed
  `c2d46e89a267127cfdf09986153a6a62e068bf86c130469221cf65fecdf1ad25`.
- QA level: 2. Retest on Gackt - Vanilla pending.

## 2026-11-30 - Keep road samples at the track finish

- The finish block estimate can overshoot the last road chunk, leaving the
  sample window with no chunks. `track_points` dropped from 24 to 8 to 4 and the
  pass fell back to a straight line, so a medium obstruction on Gackt - Vanilla
  was never tested.
- Fall back to the nearest chunks by block gap instead of the straight line, and
  trace `occluder_block` beside `track_points`.
- Checks: `test_prop_retention` adds the overshoot case and passes under Wine;
  `test_retention_trim` and `test_track_pool` pass; `--component client` builds.
  Installed `88ef463108ec8b8b3de096482e9343682611301a3e3272e26a8de4003672b08b`.
- QA level: 2. Retest on Gackt - Vanilla pending.

## 2026-11-30 - Cull only geometry that crosses the current road

- Replace the 30 m forward corridor with a track-crossing test. Each road chunk
  now keeps eight centre-line samples; an object is hidden only within half the
  road width plus its radius, with a hysteresis margin for already-hidden
  visuals.
- Track chunks hide only when one of their own samples crosses the current road,
  within 120 m. The current/nearest/close-chunk protection is unchanged.
- The trace adds `track_points=<n>` beside `occluders=...`.
- Checks: `test_prop_retention` (track crossing, side/elevated misses,
  hysteresis, foreign progress) and `test_retention_trim` pass under Wine;
  `--component client` builds. Installed `ReRiff.Notify.dll`
  `7026827447e332662cc2311aa34f3d02704a6499f91d641eece7e4a090ec4d17`; previous
  `9b2c2277...` saved at `/tmp/opencode/ReRiff.Notify.dll.pre-occluder`.
- QA level: 4. Playtest on Hanataba No Kimi (22,713 m, 4,930 blocks, tier 10):
  no roadside flicker; `track_points=24` and `occluders=0/0/0` apart from two
  samples with one chunk (`0/0/1`).
- Open: one small intersection near the finish remains visible; it is outside
  the road-width band. If a larger obstruction appears, extend the per-class
  band or add a sightline test; do not restore the corridor.

## 2026-11-30 - Add a read-only game-state log inspector

- Add `scripts/inspect_game_state.py`: parse the latest track prewarm, retention,
  release window, occluder counts, strip states and string aliases into JSON.
- `--check` fails on skipped road chunks or a refusal after the latest prewarm.
- Tests: `python3 -m unittest scripts/test_inspect_game_state.py -v` (5 pass).
- Current log: 21,814.1 m, 5,403 blocks, 97 chunks, tier 10,
  `occluders=0/0/3`, 18 aliases.
- QA level: 1 for the tool. It reports game state; it does not exercise gameplay.

## 2026-11-30 - Adopt project memory, QA levels, behavior gate and compatibility matrix

- Add `STATUS-handoff.md` for live state and this file for completed work.
- Define QA levels 0-5, the behavior gate and file-ownership lanes in `AGENTS.md`.
- Add `docs/agents/compatibility.md` and route it from the agent index.
- Add the component map, lane rules and merge gate to the developer wiki.
- Checks: `git diff --check`; documentation link review.
- QA level: 0 (process and documentation only).
- Playtest: not applicable.

## 2026-11-28 - Protect the current road chunk from the occluder pass (`6a82d0e`)

- Treat any chunk containing the player block as protected, in addition to the
  nearest chunk and chunks within 2 m.
- Disable chunk hiding when the average block mapping lands in no chunk, so the
  surface under the car cannot disappear.
- Checks: `client-checks` and native tests green at `6a82d0e`.
- QA level: 2. Playtest pending.
- Open: the previous run showed `occluders=0/0/3` with a missing road surface and
  visible buildings.

## 2026-11-28 - Hide occluders that cross the current road (`47b7b0c`)

- Split generated road into 512-vertex chunks and hide chunks whose block progress
  is far from the player and whose bounds enter the 35 m corridor.
- Hide type 8/9 blocks and type 13 buildings in the corridor; keep the pass behind
  `[graphics] hide_occluders`.
- Checks: `test_prop_retention` corridor, foreign-progress and near helpers.
- QA level: 2. Playtest showed remaining buildings and a hidden road surface.
- Open: type 11/12 and props are not covered.

## 2026-11-28 - Give each custom car a unique paint name token (`763a452`)

- Rewrite each custom car's `packName` to `<source>_<car>` and register its text
  through the native string alias.
- Keep the composed Common bank in stock order; stop overwriting the shared
  `alfpack10` token.
- Checks: `CarComposerSmoke` (unique token per car, stock Common bank unchanged),
  managed client build.
- QA level: 3. Garage text not yet confirmed in a playtest.

## 2026-11-28 - Use a Strawberry-style shuffle bag (`7cba8b2`)

- Replace the independent random roll with a Fisher-Yates bag consumed without
  replacement; refill only after every other track has played and exclude the
  current track.
- Reset the bag when the folder or library snapshot changes.
- Checks: picker search and shuffle native tests, `PickerSearchSmoke`.
- QA level: 4.

## 2026-11-27 - Restore LB/RB tab switching (`53fceed`)

- Keep LB/RB identity-mapped in the XInput proxy instead of removing them.
- Show Previous tab and Next tab in the launcher Controller rows and migrate an
  old `none` binding.
- Checks: launcher/native checks, controller save and remap tests.
- QA level: 4.

## 2026-11-26 - Allow readable ranges to cross memory regions (`958ed3b`)

- Walk multiple committed regions in `readable()` so a range across a page
  boundary is accepted.
- Checks: Windows-only `test_progression_view` passes under Wine.
- QA level: 2.

## 2026-11-26 - Convert the release window to world units (`bebbb4b`, `d53248e`, `7a088fa`)

- Scale retention across props, nodes, ramps, buildings and full-track road
  capture.
- Convert the block window to world units for barricade and ramp release; keep
  score-zone rails and type-10 special blocks vanilla.
- Checks: `test_retention_trim`, `test_prop_retention`, live tier logs at 10/1/5.
- QA level: 4. Destructible coverage remains track-dependent.
