# Yoshi's Crafted World PC launcher

This launcher installs *Yoshi's Crafted World* from your own dump, starts it and keeps it up to date. Everything it
creates stays in the folder it sits in.

## What you need

- Windows 10 or 11, 64-bit, or Linux (including Steam Deck) with glibc 2.38 or newer, and a Vulkan 1.3 graphics driver
- Your own dump of *Yoshi's Crafted World*: the base game (NSP or XCI, `01006000040C2000`) and the **1.0.1** update
  (NSP, `01006000040C2800`, v65536). A base game file with the 1.0.1 update merged in works too: leave *Update*
  empty. Other versions are not supported. NSZ / XCZ files must be decompressed first.
- The keys dumped from your own console (`prod.keys`)
- About 20 GB of free disk space in the folder you choose, and at least 4 GB of free memory while building (8 GB or
  more builds much faster)
- For prebuilt Windows builds: an x86-64 CPU with **AVX2, FMA and BMI2 (`x86-64-v3`)** (the launcher selects
  `x86-64-v2` or baseline x86-64 automatically when the CPU lacks them) and a Vulkan 1.3 GPU with at least 4 GiB VRAM

You do not need Python or a compiler installed when a matching toolchain archive is provided in the release.

## Install

1. Download `CraftedRecomp-0.2.3-windows-x64.zip` and unzip it into an empty folder (for example
   `C:\CraftedRecomp`).
2. Run `CraftedRecomp.exe`.
3. Open **Game files** in the sidebar, press **Choose** next to *Base game*, *Update 1.0.1* and *Keys* and select your
   files.
4. Press **Install**. The launcher fetches its build tools, unpacks your game data, converts the game code to C and
   compiles it. The first install takes 20 to 30 minutes on a 10-core machine, longer on smaller ones.
5. Press **Play**.

On startup the launcher quietly checks GitHub Releases for a newer version. Offline or API errors are only written to
`logs/launcher.log`; when a newer release exists the window shows **Update Available** / **Install Update**, blocks
**Play** until the update is installed, and applies it in place (or updates the launcher and version bundle before
the first install and relaunches). Updates reuse the extracted game files, the toolchain when its id is unchanged,
generated chunks whose inputs did not change and incremental Ninja builds; a new shader translator identity
automatically clears obsolete shader caches while keeping stored shader inputs and pipeline keys.

The window works with mouse, keyboard (arrows, Enter, Escape, Q and E for tabs) or a gamepad (d-pad or left stick,
A, B, shoulder buttons for tabs).

If a step fails, the window shows which step failed and why. Downloads are retried up to three times on transient
network or server errors (the retries only add a line to the log); if every attempt fails, the window shows one short
message with the details in `logs/task.log`. The full log is saved in `logs/task.log`.

## Play

**Play** starts `game/yoshi_game.exe` (`game/craftedrecomp` on Linux) with your saves in `profile/`. Closing the launcher
does not close the game. If the game exits with an error, the launcher shows the end of `game/logs/yoshi_game.log`.

Input works with a gamepad (buttons mapped by Switch position) or keyboard (WASD to move, Enter for A, Backspace for
B, F1 to open the in-game overlay, F11 for fullscreen).

## Upscaling

The game upscales its 3D scene with AMD FSR 1 (default) or FSR 3.1 (built in, nothing extra to download). On an
NVIDIA RTX GPU it can also use NVIDIA DLSS (experimental), which requires NVIDIA's `nvngx_dlss.dll`. The launcher does
not ship that file: open **Settings**, the **Launcher** tab, and press **Download** if you want to fetch it directly
from NVIDIA's GitHub repository (56 MB, checked against its SHA-256) into `game/`.

## Settings

**Settings** shows the same tabs as the in-game F1 overlay: **Display**, **Graphics**, **Audio**, **Controls** and
**General**. Changes are highlighted in yellow; **Apply** writes them to `profile/settings.ini`, preserving comments
and other entries, and the game reads them on the next launch. **Restore defaults** stages a tab's defaults.

- Default frame limit is **60 FPS** (the game's native gameplay rate). Limits above 60 FPS are experimental.
- Default window size is **1280x720**, which fits above the taskbar on 1080p laptop screens; pick a larger size or
  borderless in **Display**.
- All 14 languages declared by *Yoshi's Crafted World* (`0x7bff`, including Russian) are supported in **General**.
- Key and button remapping stays inside the in-game F1 overlay, which can capture inputs directly.

The **Launcher** tab also offers the optional DLSS download, **Safe display** (1280x720 windowed, 60 FPS and
conservative graphics), **Reset all settings** (keeps saves and comments) and a button to open `profile/`.

## The folder

| Path | What |
|---|---|
| `CraftedRecomp.exe` (Linux: `CraftedRecomp`) | the launcher |
| `launcher.toml` | your file choices, update source and DLSS preference |
| `game/` | the compiled game, its shader cache and logs |
| `profile/` | your saves and `settings.ini` |
| `work/` | unpacked game data (or links to `exefs`/`romfs`), generated C and compiled objects |
| `versions/`, `toolchain/` | the launcher's code and build tools |
| `logs/` | the launcher's logs |

To uninstall, delete the folder (back up `profile/` first if you want to keep your saves).

## Background and UI art

The launcher ships with `background.png`, the original origami UI logo (`logo.png`), and quick-card icons
(`icon_*.png`) beside `CraftedRecomp.exe`. You can replace `background.png` (1280 x 720 or the same 16:9 ratio) or
remove it to fall back to the procedural scene painted at startup (`installer/src/art.c`). The font is Baloo 2
(`installer/fonts/`, SIL Open Font License 1.1).

## Legal Disclaimer

CraftedRecomp is an independent, fan-made static recompilation project. It is **not** affiliated with, authorized,
sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd. This package contains **no** copyrighted game
files, assets, code, firmware, or cryptographic keys. You must legally supply your own dumped copy of *Yoshi's
Crafted World* (base + Update 1.0.1) and `prod.keys` extracted from your own console.
