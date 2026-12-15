# ReRiff

Play Riff Racer on Windows or Linux/Proton with singleplayer, shared
leaderboards, ghosts and asset mods.

[Download stable](https://github.com/Aftonstjarna/ReRiff/releases/latest)
· [Wiki and guides](https://github.com/Aftonstjarna/ReRiff/wiki)
· [Get help](https://github.com/Aftonstjarna/ReRiff/issues)

> **Stable `1.4.9`** is the default download. The latest **Beta
> `1.5.0-beta.13`** is opt-in from the launcher's **Updates…** window.

> **AI Disclosure:** Parts of ReRiff's code, tooling, and documentation were developed with AI coding assistance and reviewed by the maintainer.

## Features

### Servers, leaderboards & singleplayer

- Play offline in singleplayer or connect to a custom server for shared
  leaderboards and ghosts, with automatic singleplayer fallback when no server
  is available.
- Start a built-in LAN server from the launcher to share with other PCs.
- Opt-in multiplayer progression: accounts, checkpoints and an optional server
  password.
- Singleplayer Friend or Foe, including ghost wins.

### Music picker & library

- Instant whole-library search (**Ctrl+F** or **Xbox Y**) with Unicode, kana and
  romaji matching.
- Alphabet jumps with **LT** / **RT**.
- Recent Tracks upgrades: entry limit, difficulty stars and accelerated
  scrolling.
- No-repeat shuffle with **R3** or **Ctrl+R** *(Beta)*.

### Graphics, camera & photo mode

- Resolution, fullscreen, antialiasing, **Framerate** limiter (`Refresh rate`,
  `60`–`240 FPS`, `Unlocked`, or custom cap *(Beta)*), and UI scale (25–100%)
  in the launcher and the in-game Graphics menu.
- Free-look chase camera (**R3**), photo mode (**L3+R3** / **F9**), quick
  full-HUD/DOF/Bloom toggles (**Select/View**, **L3+A** / **F10**, **L3+X** /
  **F11**) and a visual retention slider (**0–10**) *(Beta)*.

![Photo mode with the HUD hidden and a free camera](docs/images/reriff-photo-mode.png)

![Visual retention keeps more road, wall and scenery loaded](docs/images/reriff-retention.png)

### Controls & launcher

- Skip-launcher launches, unattended updates and a clean uninstall that keeps
  your save.
- Controls tab for controller, keyboard and hotkey remapping, an auto-close
  launcher option, and a popout **Updates…** window with Stable/Beta switching
  and a release-notes preview *(Beta)*.

### Mods, custom cars & liveries

- Folder-based mod loader (`mods/<name>/`, loose `assets/`, and `mods/.disabled`
  to turn mods off). See [how the mod loader works](https://github.com/Aftonstjarna/ReRiff/wiki/Mod-loader).
- Launcher **Mods** tab to enable, disable, delete, and pre-compose mods before
  launching the game *(Beta)*.
- Automatic add-on custom car slots with missing-car fallbacks and unlock rules.
- Multi-livery merging per car with per-car paint names *(Beta)*.

### Progression & prestige

- Opt-in isolated singleplayer save that keeps your original save untouched.
- Prestige past level 40 (**Settings → Credits**) with coin multipliers and the
  **Re:Start** achievement.
- Configurable paint discounts: the Stable `1.4.9` default (`legacy`) gives
  10/20/25% up to a 30% cap; the Beta default (`interval`) gives 20% at level 10
  up to 50% at level 40.

### Scrobbling & languages

- Built-in Last.fm, ListenBrainz and experimental Libre.fm scrobbling.
- Independent one-click CJK and Latin/European Noto font packs.

![ReRiff launcher — server settings](docs/images/Launcher-main.png)

Launcher screenshots from a beta build; the current stable release is **1.4.9**.
Hover over checkboxes for explanations.

| Graphics | Controls |
| --- | --- |
| ![Launcher graphics settings](docs/images/Launcher-graphics.png) | ![Launcher controller bindings](docs/images/Launcher-controls.png) |

| Mods | Scrobbling |
| --- | --- |
| ![Launcher mod management](docs/images/Launcher-mods.png) | ![Launcher scrobbling settings](docs/images/Launcher-scrobbling.png) |

## Install

You need an installed copy of **Riff Racer**. Close the game and launcher first.
Your settings and saved data are kept. Keep the game's `.bak` folder for restoring
original files.

**Windows:** download and extract `ReRiff-<version>-windows.zip`, run
**ReRiff-Setup.exe**, and choose the game's **Game.exe**. Keep the extracted files
together until setup finishes. You do not need to install Python manually.

**Linux/Proton:** download `ReRiff-<version>-linux.run`.

1. Right-click the downloaded file and open **Properties**.
2. Under **Permissions**, enable **Allow executing file as program** (the wording
   varies by desktop), then close Properties.
3. Double-click the file and choose **Run** if prompted.
4. Choose the folder containing **Game.exe**, then click **Install**. Leave
   **Link music folder** enabled to make your Linux music folder available in-game.

In Steam, right-click **Riff Racer → Properties → General → Launch Options** and enter:

```text
"/path/to/Riff Racer/ReRiff-Launcher.sh" -- %command%
```

Replace `/path/to/Riff Racer` with your actual game folder, keeping the quotes
and `-- %command%`.

Keep your working Proton configuration. Stock Proton Experimental passed our
song-generation test without a manual .NET install; see the
[Proton test findings](https://github.com/Aftonstjarna/ReRiff/wiki/Proton-runtime-tests).

[Detailed installation guide](https://github.com/Aftonstjarna/ReRiff/wiki/Installation)
· [Launch through Steam](https://github.com/Aftonstjarna/ReRiff/wiki/Steam-launch-options)

## Play and update

Open **ReRiff-Launcher.exe** beside the game, or use the Steam launch instructions
above. Set your preferred server in the launcher and click **Play**.

**Force singleplayer** skips servers. With it unchecked, ReRiff still uses
singleplayer automatically if no configured server is available.

To update, close the game and check for updates from the launcher. Stable is the
default; betas are opt-in. See the
[updates guide](https://github.com/Aftonstjarna/ReRiff/wiki/Updates) for the
Stable/Beta switch and the release-notes preview.

[Server and singleplayer guide](https://github.com/Aftonstjarna/ReRiff/wiki/Servers-and-singleplayer)
· [Graphics settings](https://github.com/Aftonstjarna/ReRiff/wiki/Graphics)
· [Language fonts](https://github.com/Aftonstjarna/ReRiff/wiki/Language-fonts)

## Music search and shuffle

In the music picker, press **Ctrl+F** or **Xbox Y** to search, including music you
haven't imported. **Esc/B** clears search before leaving the picker. Press **R3**
or **Ctrl+R** to shuffle without repeats *(Beta)*.

![Music search in the picker](docs/images/reriff-music-search.png)

Steam virtual-keyboard input was tested on Bazzite 45: it works in Steam Gaming
Mode / Gamescope, but does not work in KDE desktop mode — use a physical keyboard
in desktop mode. M4A playback is not supported.

[Music search guide](https://github.com/Aftonstjarna/ReRiff/wiki/Music-search-and-beta-features)
· [Set up Last.fm](https://github.com/Aftonstjarna/ReRiff/wiki/Last.fm)
· [Full release notes](https://github.com/Aftonstjarna/ReRiff/releases)

## Optional progression and prestige

ReRiff's modified **Singleplayer progression is off by default**. When enabled
with the default balance settings:

- Permanent levels continue beyond 40, costing 250,000,000 XP per extra level.
- Race and creator coin rewards start at ×1, then become ×2 after one prestige,
  ×3 after two, and so on.
- Coin-priced paint packs receive permanent-level discounts. The Beta default
  (`interval`) gives 20% at level 10, then another five percentage points every
  five levels, reaching 50% at level 40; the Stable `1.4.9` default (`legacy`)
  gives 10/20/25% up to a 30% cap.
- After earning all 38 original in-game achievements, open **Settings → Credits**
  to confirm a prestige. This resets coins, cycle XP, progression unlocks and
  in-game achievements while retaining permanent XP/level, equipped car/paint,
  race records and generated tracks. Steam achievements stay earned.

**Enable it:** close the game, back up your save, and select **Force singleplayer**
in the launcher. In `singleplayer.ini` beside `Game.exe`, set
`isolate_singleplayer = 1` under `[progression]`, then restart. ReRiff imports
existing progress into a separate profile and preserves the original save.
Set it back to `0` to return to the original save; progress is not merged back.

**Change the balance:** edit `[balance]` in that same file, then restart.

The Beta (`1.5.0-beta`) default is interval mode:

```ini
[balance]
discount_mode = interval
discount_start_level = 10
discount_start = 0.20
discount_interval = 5
discount_increase = 0.05
discount_maximum = 0.50
```

Stable `1.4.9` defaults to `discount_mode = legacy` (the original 10/20/25%
curve, capped at 30%). Edit the existing section rather than adding a duplicate.
Updates preserve custom values. See the
[progression and balance guide](https://github.com/Aftonstjarna/ReRiff/wiki/Progression-and-balance)
for reward rates, prices, level settings and save precautions.

Multiplayer progression is enabled by the **server operator**, with its own
balance settings; your `singleplayer.ini` does not change server rules. The
packaged server defaults to the Beta `interval` policy.

## Uninstall

Close the game, then choose **Diagnostics → Uninstall ReRiff** in the launcher.
It restores original game DLLs and keeps saves, settings, localserver data and
unrelated mods. Afterwards, clear ReRiff’s Steam launch options. Keep `.bak`
for recovery. See the [uninstall guide](https://github.com/Aftonstjarna/ReRiff/wiki/Restoring-original-files)
if your installation predates 1.4.0 or the ownership checks stop removal.

## Help

For update failures, open **Diagnostics → View update details**. For other issues,
enable diagnostic logging, reproduce the issue, and review the logs before sharing.
Never share your `client.ini`, which can contain account credentials.

[Troubleshooting](https://github.com/Aftonstjarna/ReRiff/wiki/Troubleshooting)
· [Restore original files](https://github.com/Aftonstjarna/ReRiff/wiki/Restoring-original-files)
· [Report an issue](https://github.com/Aftonstjarna/ReRiff/issues)

Hosting a server or contributing code? See the wiki's
[server administration](https://github.com/Aftonstjarna/ReRiff/wiki/Server-administration),
[build and release](https://github.com/Aftonstjarna/ReRiff/wiki/Building-and-releasing),
and [original-game reconstruction](https://github.com/Aftonstjarna/ReRiff/wiki/Developer-Decomp)
guides.

ReRiff is MIT licensed. Bundled dependencies retain their own licenses; see
[LICENSE](LICENSE) and the [build guide](https://github.com/Aftonstjarna/ReRiff/wiki/Building-and-releasing#repository-history)
for backend attribution.
