<p align="center">
  <img src="installer/assets/logo.png" alt="CraftedRecomp" width="520">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4" alt="Platform: Windows x64">
  <img src="https://img.shields.io/badge/renderer-Vulkan%201.3%2B-AC162C" alt="Backend: Vulkan 1.3+">
  <img src="https://img.shields.io/badge/release-v0.4.8-E69F00" alt="Release: v0.4.8">
  <img src="https://img.shields.io/badge/license-MIT-3DA639" alt="License: MIT">
  <a href="https://github.com/sponsors/kirianL"><img src="https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-EA4AAA" alt="Sponsor CraftedRecomp on GitHub Sponsors"></a>
</p>

<p align="center">
  <a href="https://recomplauncher.com/game/craftedrecomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

CraftedRecomp is a native Windows x86-64 static recompilation of *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3, NintendoSDK 4.4.1, Title ID `01006000040C2000`, Update `1.0.1` / `01006000040C2800` v65536) built on a Vulkan 1.3 renderer and released under the MIT License.

> **Legal Disclaimer:** CraftedRecomp is an independent, fan-made software project. It is not affiliated with, authorized, sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd. This repository and its release archives contain no game files, ROMs, dumps, Nintendo or Good-Feel assets, firmware, cryptographic keys, save files, or generated game code. You must supply your own legally dumped copy of *Yoshi's Crafted World* (base NSP/XCI plus Update `1.0.1` NSP) and `prod.keys` extracted from your own console. `tools/check_content.py` and `.githooks/pre-commit` enforce this rule locally.

## Launcher Preview

Screenshots captured from the standalone SDL3 launcher (`CraftedRecomp.exe`) with its bundled UI assets (`installer/assets/`):

| Home | Graphics Settings | Game Files |
| :---: | :---: | :---: |
| ![CraftedRecomp launcher home](docs/images/launcher-home.png) | ![CraftedRecomp launcher graphics settings](docs/images/launcher-settings.png) | ![CraftedRecomp launcher game files](docs/images/launcher-files.png) |

## Features

### Frame Rate, Pacing, and High-Refresh Displays
- Native 60 FPS default pacing plus fixed engine step modes at `120`, `144`, `165`, `240`, `Display` refresh rate, and `Unlimited` (variable delta).
- Bounded clock debt, a `1/30 s` frame-time cap, and direct fixed-step writes to `ENGINE_NEW_FRC_AVG_TIME` (`UEngine + 0xbe0`, `BLEND = 0.0f`) eliminate fast-forwarding and per-tick jitter in high frame rate modes.
- Opt-in fixed-step 60 FPS mode via `CRAFTED_FPS_60_NATIVE=0` (default `1` preserves native 60 pacing).
- NVN present-interval handling (`CRAFTED_FR_RESPECT_INTERVAL=0`, default): unlocks Title Screen, World Map, stage cards, and menus to match your configured FPS limit (`60` default, `120+`, display refresh, or unlimited) at 1x real-time speed while still honoring explicit caps such as `CRAFTED_FPS_LIMIT=30`; set `1` to restore the original `30 Hz` menu cap.
- High-refresh hysteresis (`CRAFTED_FR_HYSTERESIS=1`, default): smooths frame-step adaptation when the GPU cannot sustain targets above `60 Hz`, and avoids spurious `resets` storms across focus changes when `CRAFTED_ASSUME_FOCUS=1`.
- Launcher display detection derives refresh rates from SDL's rational numerator/denominator (falling back to float) up to `1000 Hz`, supporting `360 Hz` and faster monitors without clamping to `240 Hz`.
- Detailed `pacing:`, `frametime:` (active/wall split with worst-frame breakdown), and `shown:` telemetry (`p50`, `p99`, max interval, dropped/held present counts, and refresh phase jitter).
- Frame rates above 60 FPS remain labeled **Experimental** until all four timing gates (jump, flutter, cutscene wipe, and loading audio) are verified within `1.0%` at `60`, `144`, and `240 FPS`.

### Display, Windowing, and Camera
- `Windowed`, `Borderless`, and exclusive `Fullscreen` modes switchable live via `F1`, `F11`, or `Alt+Enter`, with a 15-second confirmation prompt on display mode/size changes and real-vs-configured client size logging (`real WxH (cfg WxH)`).
- Windows FIFO surface seeding (`CRAFTED_WIN_SEED_FIFO=1`, default): seeds new Windows Vulkan surfaces with FIFO before switching to `immediate` or `mailbox` to keep NVIDIA drivers on the composited DWM path and avoid display-mode hangs.
- Destroy-first swapchain hot-switching on Windows: drains the queue, flushes retired swapchains, destroys the old swapchain, and recreates with `.oldSwapchain = VK_NULL_HANDLE` whenever `VkPresentModeKHR` changes live (logging `gfx: swapchain gen=... mode=... (old=...)`).
- Safe swapchain retirement (`g_retired`) with bounded waits, explicit minimize/occlude guards, and 500 ms SDL focus reconciliation.
- Aspect ratios: `Auto`, `16:9`, `16:10`, `21:9`, and `32:9` with Hor+ perspective projection and a live `Camera width` slider (`75%` to `150%`, default `100%`).

### Graphics, Shaders, Upscaling, and VRAM Protection
- Vulkan 1.3 renderer with AMD FSR 1, AMD FSR 3.1 (automatically bypassed below `1.05x` scaling to avoid camera-only motion-vector smearing near native resolution), and optional NVIDIA DLSS.
- Anti-aliasing choices: `FXAA` (default), `SMAA 1x` (upstream MIT from `iryoku/smaa`, running after tonemapping and before upscaling and UI), and `Off`.
- Render scale (`CRAFTED_SCENE_SCALE`) from `50%` to `200%` with uniform `maxImageDimension2D` clamping and validated `1440p` and `2160p` outputs.
- Live render toggles for `Shadows`, `Bloom`, `Depth of field` (`Off`, `Native`, `Full`), `Dynamic resolution` (`Off` by default), `Anisotropic filtering` up to `16x` (`Game` default), `Sharpening`, and `Vignette`.
- GPU tier presets (`Low`, `Balanced`, `High`, `Ultra`, `Steam Deck`, `Custom`) in `F1` Graphics and the launcher that never overwrite manual `settings.ini` values.
- Live texture preservation (`CRAFTED_WB_LIVE_TAKEBACK=0`, default): `vk_texture_write_back()` and `vk_texture_write_back_small()` skip destructive takebacks on live GPU-owned textures without snapshots, log `released`/`snap`/`live-skipped` counters in `perf:`, and enforce explicit depth/stencil barriers in `rescale()`.
- Small-texture snapshot tracking and sampled-only host-visible memory fallback when device-local OOM retries fail.
- Automatic VRAM protection: sub-4 GB GPUs (`< 3840 MiB` heap) receive a safe Low VRAM profile when no manual graphics settings exist. On `<= 4 GiB` GPUs (`budget <= 4608 MiB`), `CRAFTED_VRAM_SCALE_CAP=auto` uses `85% / 72%` preventive scaling thresholds and caps borderless 3D render scale to the configured window height.
- `TKSPB002` v2 precompiled shader packs (supporting multiple host-capability variants per shader with full backward read compatibility for `TKSPB001`) plus Graphics Pipeline Library (`PR` / `FS`) prewarming and `dlink` draw telemetry.

### Audio, Watchdog, and Diagnostics
- Automatic SDL3/WASAPI audio device-loss recovery with a 2-second retry cooldown, stream rebind, volume restoration, and `CRAFTED_TEST_AUDIO_LOSS` fault-injection hook.
- Lock-free `audio: summary (close)` telemetry emitted on clean window close (`dev`, `cb`, `last_cb_ms`, `reopens`, `errs`).
- Present stall watchdog (`CRAFTED_STALL_WATCH=1`, default): logs stalls at `5`, `10`, `20`, and `40` seconds with focus, minimized state, audio callback progression, and HID summary; pauses while minimized and logs recovery when frames resume.
- Expanded non-truncating trylock thread dump at `20 s`: reports `focus_paused`, `owners=[...]`, `ideal`, `mask`, `pre`, `ap`, `dis`, and full separate `pc=` and `lr=` lines with backtraces for every guest thread.
- Safe bounded stall recovery (`CRAFTED_STALL_RECOVER=1`, default): re-evaluates virtual-core grants/kicks and interrupts at most one valid lifted-code owner when core waiters are stalled, without ever closing or reopening WASAPI.
- Graceful close with a bounded 2-second in-flight present drain, hidden `reports/.session` unclean-exit detection, Windows Event Log crash/hang summaries, grouped Vulkan validation summaries, and one-click diagnostic `.zip` export from `F1 -> General -> Report a problem`.

### Controls, Localization, Launcher, and Mods
- Local 2-player co-op (`CRAFTED_P2_INPUT`: `auto`, `gamepad`, `keyboard`, `off`) with clean Player 2 reconnect state resets, configurable `CRAFTED_HID_LOG` (`0`, `1`, `2`), independent per-player SDL rumble, and optional DualSense HD Rumble (`CRAFTED_HD_RUMBLE`: `auto`, `off`) powered by upstream **RenHDrum** (`trzz1214/RenHDrum`, MIT) over USB 4-channel haptics and Bluetooth HID `0x32` with automatic SDL fallback.
- Clean-room procedural controller button glyphs with automatic SDL detection (`Xbox`, `DualSense`, `Switch`, `Steam Deck`, `Legion Go`, `Generic`), manual override via `CRAFTED_GLYPHS`, and full mouse navigation inside the `F1` overlay. Native `Switch` mode adds zero GPU overhead.
- Unified 6-language UI string tables (`English`, `Spanish`, `French`, `German`, `Italian`, `Brazilian Portuguese`) across both the `F1` overlay (`234` keys with real Latin-1 diacritics) and the Windows launcher (`390` keys) with OS locale auto-detection, live `CRAFTED_UI_LANG` switching, and all 14 NACP `0x7bff` game languages (`CRAFTED_LANG`).
- Standalone Windows launcher (`CraftedRecomp.exe`) with direct GitHub Releases toolchain downloads, SHA-256 verification, automatic retries, `Safe Display` (`60 FPS` windowed) recovery, minimalist non-overlapping shader precompilation progress bar (`44 px` tall, `3 px` track) with a compact dynamic-width skip button, fixed-height scrollable settings rows with slim sliders and clear dot spacing, live SDL3 physical gamepad visualizer in `Settings -> Controls` (hot-plug, button glyphs, analog triggers, live deadzone rings, rumble test, and generic HID fallback), fitted `RecompLauncher` Home card subtitles across all 6 locales, top-bar **Star on GitHub** link, hand pointer cursor, and full RecompLauncher Easy Setup support (`recomplauncher.json` at repository root and release zip root, `--prepare` / `--play`, `.nup` and extracted `1.0.1` folder support without keys, and self-updates disabled under `RECOMPLAUNCHER=1`).
- Optional opt-in RomFS mod loader (`CRAFTED_MODS`, disabled by default) scanning `profile/mods/<name>/romfs/` in alphabetical order with strict path traversal and symlink protection.
- Build ID profile detection across the launcher, tooling, and runtime: Update `1.0.1` (`44ae9fd12897c7028bdc393bb0d833d3`) is active and verified; base `1.0.0` (`7253a3bbe715d0922d83a27f62b9e065`) is catalogued and blocked with a localized error until its offsets are mapped.
- Updated Linux and Proton packaging scripts (`installer/src/plat_linux.c`, `tools/package_linux.py`, `tools/setup_linux.sh`) and a dedicated `Steam Deck` (`800p 60`) preset.

## Runtime Environment Switches (`CRAFTED_*`)

All fixes introduced in `v0.4.2` through `v0.4.7` expose reversible environment switches (most users can leave defaults as-is):

| Switch | Default | Purpose |
| :--- | :---: | :--- |
| `CRAFTED_WB_LIVE_TAKEBACK` | `0` | `0` skips destructive write-back takebacks on live GPU-owned textures without snapshots; `1` restores legacy behavior for A/B testing. |
| `CRAFTED_VRAM_SCALE_CAP` | `auto` | On `<= 4 GiB` GPUs, applies `85% / 72%` preventive VRAM scaling thresholds and caps borderless 3D render scale to the configured height (`off`/`0` disables). |
| `CRAFTED_STALL_WATCH` | `1` | Enables the present stall watchdog (`5 / 10 / 20 / 40 s`) and `20 s` trylock thread dump. |
| `CRAFTED_STALL_RECOVER` | `1` | Enables bounded virtual-core stall recovery nudges at `10 s` / `20 s` without touching WASAPI (`0`/`off` disables). |
| `CRAFTED_FR_RESPECT_INTERVAL` | `0` | `0` unlocks NVN `interval >= 2` menus/world map to your configured FPS limit (`CRAFTED_FPS_LIMIT=30` still caps at 30); `1` restores the original `30 Hz` cap. |
| `CRAFTED_FR_HYSTERESIS` | `1` | Enables frame-step EMA hysteresis when the GPU cannot sustain targets above `60 Hz`. |
| `CRAFTED_WIN_SEED_FIFO` | `1` | Seeds new Windows Vulkan surfaces with FIFO before switching to `immediate` or `mailbox`. |
| `CRAFTED_ASSUME_FOCUS` | `0` | `1` prevents unfocused-window clock resets and keeps stall recovery active while unfocused. |
| `CRAFTED_FPS_60_NATIVE` | `1` | `0` routes a `60 FPS` limit through `FR_FIXED` instead of `FR_NATIVE`. |
| `CRAFTED_HID_LOG` | `1` | `0` periodic summaries only; `1` up to 64 button-change lines per slot; `2` rate-limited every `20 ms`. |

## Quick Start and Upgrading

### Fresh Install (`v0.4.8`)
1. Download `CraftedRecomp-0.4.8-windows-x64.zip` from [GitHub Releases](https://github.com/kirianL/CraftedRecomp/releases/latest) and extract it to a short path such as `C:\CraftedRecomp`.
2. Run `CraftedRecomp.exe`.
3. Open **Game files**, select your game (`.nup` package, extracted `1.0.1` folder with `exefs/main` and `romfs/`, or base NSP/XCI plus optional **Update 1.0.1** NSP and `prod.keys`).
4. Click **Install**. The launcher downloads the pinned toolchain archive directly from GitHub Releases, verifies its SHA-256, extracts your dump, lifts ARM64 code to C, and builds `game/yoshi_game.exe`.
5. Click **Play**.

You can also install and launch CraftedRecomp directly through [RecompLauncher](https://recomplauncher.com/game/craftedrecomp): Easy Setup runs `CraftedRecomp.exe --prepare`, Play launches straight into the game with `CraftedRecomp.exe --play`, game settings sync with `profile/settings.ini`, saves (`profile/save`, `profile/settings.ini`, `profile/account.uid`) are backed up automatically, and self-updates stay disabled when `RECOMPLAUNCHER=1` is set.

### Upgrading from `0.1.2` through `0.4.7`
- Open your existing `CraftedRecomp.exe`: it checks GitHub Releases quietly on startup and offers **Update Available** / **Install Update** in place.
- Existing installs keep their saves, extracted game files, `settings.ini`, pinned toolchain archive, and shader caches. `TKSPB001` shader packs remain readable.

See [`installer/README.md`](installer/README.md) for launcher details.

## Performance and Validation (GTX 1650 4 GB)

All numbers below were measured on real hardware (AMD Ryzen 5 4600H, 16 GB RAM, NVIDIA GeForce GTX 1650 4 GB, Windows 11 x64) across deterministic 2,404-frame *Rail-Yard Run* runs (window frames 1800 to 2404, FSR 1 sharpness 80, `CRAFTED_DYNAMIC_RES=0`, warm cache, no screenshot capture):

| Build and mode | Mean FPS | 1% low | p99 ms | Max ms | GPU f1800 / f2400 ms | Peak VRAM MiB |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| `0.2.3` 1080p 16:9 60 FIFO | 58.4 | 39.6 | 25.25 | 44.36 | n/a | n/a |
| `0.3.0` 1080p 16:9 60 FIFO (`fxaa`) | 60.0 | 45.5 | 22.00 | 23.39 | 5.27 / 5.98 | 1522 / 3547 (43%) |
| `0.3.0` 1080p 16:9 unlimited (`fxaa`) | 121.5 | 64.5 | 15.50 | 25.13 | 5.73 / 6.57 | 1501 / 3547 (42%) |
| `0.3.0` 1080p 16:9 unlimited (`smaa`) | 112.5 | 61.5 | 16.25 | 18.18 | 6.11 / 7.32 | 1402 / 3547 (40%) |
| `0.3.0` 1080p 21:9 60 FIFO (`fxaa`) | 60.0 | 44.0 | 22.75 | 25.16 | 8.49 / 8.78 | 1808 / 3547 (51%) |
| `0.3.0` 1440p 16:9 60 FIFO (`fxaa`) | 60.0 | 38.1 | 26.25 | 29.01 | 9.76 / 11.08 | 2078 / 3547 (59%) |
| `0.4.0` (`1bee262`) 1080p 16:9 60 FIFO (`fxaa`) | 60.0 | 47.1 | 21.25 | 23.76 | 4.96 avg | 1439 / 3545 (41%) |

**`v0.4.4` stability validation (`GTX 1650 4 GiB`, `2560x1440 @ 180 Hz`):**
- **Build and unit tests (`G0`):** `0` compiler warnings on runtime and launcher; `11/11` local test checks passed (including `wb_snap_selftest` live non-snap check, `stall_watch_test`, `prefs_test` `388/234` keys `0/0/0/0`, `build_id_consistency_test`, and `check_content.py --staged`).
- **5-minute stability and focus (`G1`):** `305 s`, `16,826` presents, `5` real focus-loss cycles, `60.0 fps` steady-state, `0` stalls, `0` `VK_ERROR`, `reopens=0 errs=0` (on `Realtek(R) Audio` speakers; Bluetooth headset re-check pending).
- ***Rail-Yard Run* A/B visuals (`G2`):** `aa=off` and `aa=fxaa` with `shadows=on`, `FSR 1`, and `F11` `windowed <-> borderless` transitions (`59.8` to `60.3 FPS`), `0` black bands, `live-skipped` `193` / `116`, `0` destructive live takebacks, `0` VRAM-pressure drops, peak VRAM `46%` to `47%`.
- **Live swapchain hot-switch (`G3`):** `F1` `mailbox -> immediate` (`gen=3`, `old=destroyed-first`) plus `5` complete `borderless 2560x1440 <-> fullscreen 1920x1080 @ 180 Hz` cycles and a `90 s` soak with `0` hangs and `0` `VK_ERROR`.
- **180 Hz focus and `interval=2` (`G4`):** `6` real focus-loss cycles with `CRAFTED_ASSUME_FOCUS=1`, `interval=2` enforced at `30 Hz`, no reset storm, game clock `98.86%` of real time.
- **Live `22 s` stall watchdog (`G5`):** full untruncated `23/23` thread dump (`focus_paused`, `owners`, `ideal`, `mask`, `pre`, `ap`, `dis`, separate `pc`/`lr`), continuous WASAPI callbacks (`1109 -> 1578 -> 2517`, `reopens=0 errs=0`), and clean recovery.

**`v0.4.5` validation (`GTX 1650 4 GiB`, `1920x1080 @ 180 Hz` fullscreen, `CRAFTED_ASYNC_PREEMPT=2`, `CRAFTED_CORE_STALL_MS=16`):**
- **Build and unit tests (`G0`):** `0` compiler warnings on runtime and launcher; `kernel_stall_test.py` `5/5 PASS` with `-Werror`; `recomplauncher_test.py` `7/7 PASS`; `extract_test.py` `16/16 PASS`; `prefs_test.py` `390/234` keys with `0/0/0/0` errors; `build_id_consistency_test.py`, `game_profile_test.py`, `check_content.py`, and `check_content_test.py` pass. `git diff --check` clean and `0` `U+00B7`.
- **Live P0 fix (`G5`):** `70 s` live run with `0` stalls, `0` `VK_ERROR`, `0` `FATAL`, game clock `100.00%`, `refused: 0 in a host call`, continuous WASAPI callbacks (`cb 5420`, `reopens=0 errs=0`), clean recovery. Live thread dump confirms `hd=0` on all `22` guest threads (`hd=1` only on `h=0x1012` inside `NVN_BLOCKING()`).
- **RecompLauncher Easy Setup (local):** `CraftedRecomp.exe --prepare` / `--play` / `--game` / `--base` / `--update` / `--keys` exercised through tests A-E; `wrong-input game` classification, `Already built` fast path, exit code `20`, and GUI `--shot` all pass. RecompLauncher Developer tab inspection, a live retail `.nup`/extracted folder prepare, and native Linux runtime validation remain pending.

**`v0.4.6` validation (`GTX 1650 4 GiB`, `1920x1080` Docked and Handheld, `RECOMPLAUNCHER=1`):**
- **Build and unit tests:** `0` compiler warnings on both `yoshi_game.exe` and `CraftedRecomp.exe`; `recomplauncher_test.py` `9/9 PASS` (including Draft-07 schema, zip-root manifest packaging, and `RECOMPLAUNCHER=1` suppression/version sync), `scene_res_test.py` `5/5`, `nvn_tex_test.py`, `kernel_stall_test.py` `5/5`, `diag_bundle_test.py`, `game_profile_c_test.py`, `prefs_test.py` (`390/234` keys `0/0/0/0`), and `check_content.py` all pass.
- **Live smoke (Docked and Handheld):** pause/unpause runs at `1920x1080` (`game resolution x1, 3D x1.50838`), `0` `VK_ERROR`, `0` `FATAL`, `0` stalls, `audio: summary (close)` `reopens=0 errs=0`, and clean window close; `RECOMPLAUNCHER=1` `--play` launch verification passes. Live Intel HD 620 / 8 GB UMA / i5-7200U confirmation remains tracked in [Issue #6](https://github.com/kirianL/CraftedRecomp/issues/6).

**`v0.4.7` validation (`GTX 1650 4 GiB`, `60/120/30 FPS` pacing, packaged zip `RECOMPLAUNCHER=1`):**
- **Build and unit tests:** `0` compiler warnings on both `CraftedRecomp.exe` and `yoshi_game.exe`; `--selftest`, `--probe-loader`, `prefs_test.py` (`403/234` keys `0/0/0/0`), `recomplauncher_test.py` (`9/9`, Draft-07 schema), `frame_pace_test.py` (`23/23`), `scene_res_test.py` (`5/5`), `nvn_tex_test.py`, `kernel_stall_test.py` (`5/5`), `diag_bundle_test.py`, `game_profile_c_test.py`, and `check_content.py` all pass.
- **Live smoke (frame pacing and launcher):** Title Screen, World Map, stage card, and gameplay verified at `60` (`59.8` to `59.9 FPS`, `appdt 16.67 ms`), `120` (`113.7` to `119.9 FPS`, game clock `100.28%`), and explicit `30 FPS` (`29.9` to `30.0 FPS`); packaged zip `RECOMPLAUNCHER=1 --play` syncs `current.txt` (`0.4.6 -> 0.4.7`), ignores `update.journal`, logs `interval=2 target=60 Hz`, and closes cleanly (`reopens=0 errs=0`, exit code `0`).

Install-time shader precompilation (`TKSPB001`) extracts all **23,497** unique Maxwell shader stages from `PJ033-Switch.pak` into a **196.5 MiB** per-entry zlib-compressed pack in **211.6 s** on Ryzen 5 4600H (8 workers), cutting cold-run shader prewarm from `17.9 s` to `1.6 s` on GTX 1650 while keeping exact `.use` mask equivalence.

### System Requirements
- **Minimum (1080p 60 FPS, FSR 1):** Windows 10 or 11 (64-bit), x86-64 CPU (`x86-64-v3` default with automatic fallback to `x86-64-v2` or baseline `x86-64`), Vulkan 1.3 GPU with 4 GiB VRAM (sub-4 GiB GPUs automatically use the Low VRAM profile), 8 GB RAM, ~20 GB free disk space, and your own legal `1.0.1` dump and `prod.keys`.
- **Recommended (1080p 120 FPS / 1440p FSR 3.1 / 4K):** 6+ core AVX2 CPU, 16 GB RAM, Vulkan 1.3+ GPU with 6 to 8 GiB VRAM.

## Troubleshooting and Reporting Bugs

If you encounter a crash, graphical issue, or performance problem:

1. Press `F1` in-game, open the **General** tab, and select **Report a problem** (localized in all 6 UI languages).
2. CraftedRecomp saves a timestamped archive in `profile/reports/craftedrecomp-report-YYYYMMDD-HHMMSS.zip` and shows its filename in a non-blocking banner.
3. Open a [GitHub Issue](https://github.com/kirianL/CraftedRecomp/issues) and attach that `.zip`.

The diagnostic archive uses a strict whitelist and contains only:
- `system_info.txt` (CraftedRecomp version, OS, CPU/RAM, GPU/driver, VRAM usage and budget, resolution, active preset, settings, and active mod names only when `CRAFTED_MODS=1`)
- `settings.ini` (sanitized copy with path and key lines omitted)
- `logs/` (up to 8 recent `.log`/`.txt` files, capped to the last 512 KiB each)
- `[previous_session]` details if a stale `reports/.session` marker indicates an unclean exit, plus up to 6 recent Windows Application Error / Hang events for the executable
- `README_ATTACH.txt` (short attachment notes)

Windows usernames in paths are automatically redacted to `%USERPROFILE%`. **No game files, ROMs, keys, saves (`Slot00`), or screenshots are ever included.**

If the game fails to start after a display change, use **Safe Display** in the launcher to boot at 60 FPS windowed.

## Known Issues

- **Experimental label above 60 FPS:** Fixed-step pacing above 60 FPS keeps the Experimental label until all four timing gates (jump, flutter, cutscene wipe, and loading audio) are tabulated within `1.0%` at `60`, `144`, and `240 FPS`.
- **Base `1.0.0` support:** Build ID `7253a3bbe715d0922d83a27f62b9e065` is recognized and safely blocked (`populated=0`). Only Update `1.0.1` (`44ae9fd12897c7028bdc393bb0d833d3`) is playable right now.
- **Player count:** Local co-op supports 2 players. Update `1.0.1` hard clamps player count to 2 and uses fixed 2-player UI, animations, ride sockets, and goal demos.
- **Linux and Proton scripts:** Validated statically on Windows (`py_compile`, `bash -n`, `sh -n`, JSON schema check). Native SteamOS / Bazzite hardware validation remains pending.
- **Japanese / CJK interface:** Deferred to avoid bundling multi-megabyte CJK fonts into the launcher archive.
- **Low VRAM hardware confirmation:** Automatic `< 4 GB` detection and preventive scaling were verified on a 4 GB GTX 1650 and simulated cap; physical 2 to 3 GB GPU confirmation is pending in [Issue #2](https://github.com/kirianL/CraftedRecomp/issues/2).
- **Focus-loss and ultrawide 240 Hz confirmation:** Verified across live `mailbox -> immediate` and `borderless <-> fullscreen` switches on GTX 1650 (`1920x1080 @ 180 Hz`); RTX 4070 Ti (`3440x1440 @ 240 Hz`) confirmation is pending in [Issue #4](https://github.com/kirianL/CraftedRecomp/issues/4).
- **Bluetooth audio endpoint check in `v0.4.5`:** The `G1` 5-minute soak passed on `Realtek(R) Audio` speakers (`reopens=0 errs=0`); confirmation with `Redmi Buds 5` connected is still pending.
- **DLSS on RTX hardware:** DLSS execution on RTX Tensor cores has not been tested on the local GTX 1650; fallback to FSR 1 and the game upscaler at 1440p and 2160p is verified with 0 errors.
- **Controller glyph coverage:** Observed prompt cells (A/B 56 and 32, Plus 42 and 36, X/Y 42) are replaced; shoulder, trigger, Minus, D-pad, and stick cells remain native Switch icons until additional atlas probes are captured.
- **Cutscene pillarboxing:** Cutscenes currently render at full width with Hor+ on ultrawide displays; no zero-false-positive cutscene-only flag was isolated in `1.0.1` within the research time-box.
- **DualSense HD Rumble on physical hardware:** DualSense USB 4-channel and Bluetooth HID `0x32` synthesis and packet framing are verified against upstream RenHDrum golden waveforms and protocol tests (`54,875` checks, `0` failures); live physical DualSense hardware testing is pending while standard per-player SDL vibration is verified on Xbox 360 hardware.
- **Supersampling above 100%:** At `CRAFTED_SCENE_SCALE=150` or `200`, FSR 1, FSR 3.1, and DLSS are bypassed because the internal 3D buffer exceeds output dimensions; downscaling is handled by the game's bilinear pass or SMAA blit.

## Building from Source

See [`docs/building.md`](docs/building.md) for full prerequisites (MSYS2 CLANG64 or CraftedToolchain, Python 3.12+, .NET 10 SDK + MSVC x64).

```powershell
# 1. Extract your own dump (paths configured in config.local.toml)
.venv\Scripts\python tools\extract.py --dest ..\game_files

# 2. Build the Maxwell-to-SPIR-V shader translator
.venv\Scripts\python tools\build_xlate.py

# 3. Lift ARM64 modules (main, sdk) to C (--fpnative and --v-trust default on)
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs

# 4. Compile yoshi_game.exe (runtime ThinLTO default on)
.venv\Scripts\python tools\build_game.py --exefs ..\game_files\exefs --romfs ..\game_files\romfs

# 5. Build the standalone launcher
.venv\Scripts\python installer\build_launcher.py --out build\launcher\bin
```

## Documentation and Credits

- [`docs/releases/0.4.8.md`](docs/releases/0.4.8.md): `v0.4.8` release notes and asset checksums.
- [`docs/releases/0.4.7.md`](docs/releases/0.4.7.md): `v0.4.7` release notes and asset checksums.
- [`docs/releases/0.4.6.md`](docs/releases/0.4.6.md): `v0.4.6` release notes and asset checksums.
- [`docs/releases/0.4.5.md`](docs/releases/0.4.5.md): `v0.4.5` release notes and asset checksums.
- [`docs/releases/0.4.4.md`](docs/releases/0.4.4.md): `v0.4.4` release notes and asset checksums (preserved).
- [`docs/building.md`](docs/building.md): source build prerequisites and flags.
- [`docs/linux-handheld.md`](docs/linux-handheld.md): Steam Deck, Bazzite, Proton, and Linux packaging status.
- [`docs/yoshi-port.md`](docs/yoshi-port.md): architecture, independent 1.0.1 discovery notes, and phase benchmarks.
- [`installer/README.md`](installer/README.md): standalone launcher usage and packaging.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md): full upstream attributions and licenses.

Released under the MIT License ([`LICENSE`](LICENSE)). Upstream credits include the static recompilation runtime, AMD FidelityFX, **SMAA 1x (`iryoku/smaa`, MIT, Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez)**, **RenHDrum (`trzz1214/RenHDrum`, MIT, Three-Dola)**, SDL3, libvpx, Opus, Baloo 2, and stb_truetype.

## Community Contributors and Testers

CraftedRecomp would not be where it is without players who filed real issues and took the time to test builds, capture logs, and share hardware details. Thank you to everyone who helped track down crashes, stalls, and rendering bugs:

- **[@Jusabi](https://github.com/Jusabi)** - [#3](https://github.com/kirianL/CraftedRecomp/issues/3), [#4](https://github.com/kirianL/CraftedRecomp/issues/4)
- **[@Grownmanting](https://github.com/Grownmanting)** - [#2](https://github.com/kirianL/CraftedRecomp/issues/2)

Want to help? Bug reports with logs from `F1 -> General -> Report a problem`, hardware details, and repro steps are the most useful contributions. See [`CONTRIBUTING.md`](CONTRIBUTING.md) for guidelines.

If you find CraftedRecomp useful, optional support is available through [GitHub Sponsors](https://github.com/sponsors/kirianL).
