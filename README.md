<p align="center">
  <img src="installer/assets/logo.png" alt="CraftedRecomp" width="520">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4" alt="Platform: Windows x64">
  <img src="https://img.shields.io/badge/renderer-Vulkan%201.3%2B-AC162C" alt="Backend: Vulkan 1.3+">
  <img src="https://img.shields.io/badge/release-v0.3.2-E69F00" alt="Release: v0.3.2">
  <img src="https://img.shields.io/badge/license-MIT-3DA639" alt="License: MIT">
  <a href="https://github.com/sponsors/kirianL"><img src="https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-EA4AAA" alt="Sponsor CraftedRecomp on GitHub Sponsors"></a>
</p>

CraftedRecomp is a native Windows x86-64 static recompilation of *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3, NintendoSDK 4.4.1, Title ID `01006000040C2000`, Update `1.0.1` / `01006000040C2800` v65536) built on a Vulkan 1.3 renderer and released under the MIT License.

> **Legal Disclaimer:** CraftedRecomp is an independent, fan-made software project. It is not affiliated with, authorized, sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd. This repository and its release archives contain no game files, ROMs, dumps, Nintendo or Good-Feel assets, firmware, cryptographic keys, save files, or generated game code. You must supply your own legally dumped copy of *Yoshi's Crafted World* (base NSP/XCI plus Update `1.0.1` NSP) and `prod.keys` extracted from your own console. `tools/check_content.py` enforces this rule in CI and `.githooks/pre-commit`.

## Launcher Preview

Screenshots captured from the standalone SDL3 launcher (`CraftedRecomp.exe`) with its bundled UI assets (`installer/assets/`):

| Home | Graphics Settings | Game Files |
| :---: | :---: | :---: |
| ![CraftedRecomp launcher home](docs/images/launcher-home.png) | ![CraftedRecomp launcher graphics settings](docs/images/launcher-settings.png) | ![CraftedRecomp launcher game files](docs/images/launcher-files.png) |

## Features

### Frame Rate and Pacing
- Native 60 FPS default pacing plus fixed engine step modes at `120`, `144`, `165`, `240`, `Display` refresh rate, and `Unlimited` (variable delta).
- Bounded clock debt and a 1/30 s frame-time cap prevent fast-forwarding after heavy frames.
- Frame rates above 60 FPS remain labeled **Experimental** while full-campaign timing audits continue.

### Display and Camera
- Aspect ratios: `Auto`, `16:9`, `16:10`, `21:9`, and `32:9`.
- Hor+ perspective projection keeps the 16:9 vertical field of view fixed while expanding horizontal vision on ultrawide displays.
- Live `Camera width` slider (`75%` to `150%`, default `100%`) in F1 Display and the launcher.

### Graphics, Upscaling, and VRAM
- Vulkan 1.3 renderer with AMD FSR 1, AMD FSR 3.1, and optional NVIDIA DLSS.
- Anti-aliasing choices: `FXAA` (default), `SMAA 1x` (upstream MIT from `iryoku/smaa`, running after tonemapping and before upscaling and UI), and `Off`.
- Render scale (`CRAFTED_SCENE_SCALE`) from `50%` up to `200%` with uniform `maxImageDimension2D` clamping and validated `1440p` and `2160p` outputs.
- Live render toggles for `Shadows`, `Bloom`, `Depth of field` (`Off`, `Native`, `Full`), `Dynamic resolution` (`Off` by default), plus live `Anisotropic filtering` up to `16x` (`Game` default), `Sharpening`, and `Vignette`.
- GPU tier presets (`Low`, `Balanced`, `High`, `Ultra`, `Steam Deck`, `Custom`) in F1 Graphics and the launcher that never overwrite manual `settings.ini` values on startup.
- Automatic Low VRAM protection (`< 4 GB` GPUs): detects `< 3840 MiB` device-local heaps without affecting 4 GB GPUs, applies a safe Low VRAM profile when no manual graphics settings exist, scales down preventively with hysteresis near the VRAM budget, and shows a friendly localized dialog with structured diagnostics on `VK_ERROR_DEVICE_LOST`.

### Controls and Localization
- Local 2-player co-op (`CRAFTED_P2_INPUT`: `auto`, `gamepad`, `keyboard`, `off`) with independent per-player SDL rumble and optional DualSense HD Rumble (`CRAFTED_HD_RUMBLE`: `auto`, `off`) powered by upstream **RenHDrum** (`trzz1214/RenHDrum`, MIT) over USB 4-channel haptics and Bluetooth HID `0x32`, with automatic fallback to standard SDL vibration.
- Clean-room procedural controller button glyphs with automatic SDL detection (`Xbox`, `DualSense`, `Switch`, `Steam Deck`, `Legion Go`, `Generic`) and manual override via `CRAFTED_GLYPHS`, plus full mouse navigation inside the `F1` settings overlay. Native `Switch` mode adds zero GPU overhead.
- Unified 6-language string tables (`English`, `Español`, `Français`, `Deutsch`, `Italiano`, `Português (BR)`) for both the F1 overlay (234 keys, with real Latin-1 diacritics in the overlay font) and the Windows launcher (387 keys) with OS locale auto-detection, live language switching (`CRAFTED_UI_LANG`), and all 14 NACP `0x7bff` game languages (`CRAFTED_LANG`).

### Installer, Diagnostics, and Mods
- Standalone Windows launcher (`CraftedRecomp.exe`) with direct GitHub Releases toolchain downloads, SHA-256 verification, automatic retry, Safe Display (`60 FPS`) recovery, install-time shader precompilation (`TKSPB001`) with progress/ETA/skip/resume, and automatic shader-cache cleanup when the translator version changes.
- In-game **Report a problem** action in `F1 -> General` that packages a privacy-safe diagnostic `.zip` ready to attach to a GitHub issue.
- Optional opt-in RomFS mod loader (`CRAFTED_MODS`, disabled by default) scanning `profile/mods/<name>/romfs/` in alphabetical order with strict path traversal protection.

## Quick Start and Upgrading

### Fresh Install (Published `v0.3.2`)
1. Download `CraftedRecomp-0.3.2-windows-x64.zip` from [GitHub Releases](https://github.com/kirianL/CraftedRecomp/releases/latest) and extract it to a short path such as `C:\CraftedRecomp`.
2. Run `CraftedRecomp.exe`.
3. Open **Game files**, select your base NSP/XCI, **Update 1.0.1** NSP (optional if merged), and `prod.keys`.
4. Click **Install**. The launcher downloads the pinned toolchain archive directly from GitHub Releases, verifies its SHA-256, extracts your dump, lifts ARM64 code to C, and builds `game/yoshi_game.exe`.
5. Click **Play**.

### Upgrading from `0.2.x` or `0.3.0`
- Open your existing `CraftedRecomp.exe`: it checks GitHub Releases quietly on startup and offers **Update Available** / **Install Update** in place.
- Existing installs keep their saves, extracted game files, `settings.ini`, toolchain, and shader caches.

See [`installer/README.md`](installer/README.md) for launcher details.

## Performance (GTX 1650 4 GB)

All numbers below were measured on real hardware (AMD Ryzen 5 4600H, 16 GB RAM, NVIDIA GeForce GTX 1650 4 GB, Windows 11 x64) across deterministic 2,404-frame *Rail-Yard Run* runs (window frames 1800 to 2404, FSR 1 sharpness 80, `CRAFTED_DYNAMIC_RES=0`, warm cache, no screenshot capture):

| Build and mode | Mean FPS | 1% low | p99 ms | Max ms | GPU f1800 / f2400 ms | Peak VRAM MiB |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| `0.2.3` 1080p 16:9 60 FIFO | 58.4 | 39.6 | 25.25 | 44.36 | n/a | n/a |
| `0.3.0` 1080p 16:9 60 FIFO (`fxaa`) | 60.0 | 45.5 | 22.00 | 23.39 | 5.27 / 5.98 | 1522 / 3547 (43%) |
| `0.3.0` 1080p 16:9 unlimited (`fxaa`) | 121.5 | 64.5 | 15.50 | 25.13 | 5.73 / 6.57 | 1501 / 3547 (42%) |
| `0.3.0` 1080p 16:9 unlimited (`smaa`) | 112.5 | 61.5 | 16.25 | 18.18 | 6.11 / 7.32 | 1402 / 3547 (40%) |
| `0.3.0` 1080p 21:9 60 FIFO (`fxaa`) | 60.0 | 44.0 | 22.75 | 25.16 | 8.49 / 8.78 | 1808 / 3547 (51%) |
| `0.3.0` 1440p 16:9 60 FIFO (`fxaa`) | 60.0 | 38.1 | 26.25 | 29.01 | 9.76 / 11.08 | 2078 / 3547 (59%) |

### System Requirements
- **Minimum (1080p 60 FPS, FSR 1):** Windows 10 or 11 (64-bit), x86-64 CPU (`x86-64-v3` default with automatic fallback to `x86-64-v2` or baseline `x86-64`), Vulkan 1.3 GPU with 4 GiB VRAM (sub-4 GiB GPUs use the automatic Low VRAM profile on `main`), 8 GB RAM, ~20 GB free disk space, and your own legal `1.0.1` dump and `prod.keys`.
- **Recommended (1080p 120 FPS / 1440p FSR 3.1 / 4K):** 6+ core AVX2 CPU, 16 GB RAM, Vulkan 1.3+ GPU with 6 to 8 GiB VRAM.

## Troubleshooting and Reporting Bugs

If you encounter a crash, graphical issue, or performance problem:

1. Press `F1` in-game, open the **General** tab, and select **Report a problem** (or **Informar de un problema** in Spanish).
2. CraftedRecomp saves a timestamped archive in `profile/reports/craftedrecomp-report-YYYYMMDD-HHMMSS.zip` and shows its filename in a non-blocking banner.
3. Open a [GitHub Issue](https://github.com/kirianL/CraftedRecomp/issues) and attach that `.zip`.

The diagnostic archive uses a strict whitelist and contains only:
- `system_info.txt` (CraftedRecomp version, OS, CPU/RAM, GPU/driver, VRAM usage and budget, resolution, active preset and settings)
- `settings.ini` (sanitized copy with path and key lines omitted)
- `logs/` (up to 8 recent `.log`/`.txt` files, capped to the last 512 KiB each)
- `README_ATTACH.txt` (short EN/ES attachment notes)

Windows usernames in paths are automatically redacted to `%USERPROFILE%`. **No game files, ROMs, keys, saves (`Slot00`), or screenshots are ever included.**

If the game fails to start after a display change, use **Safe Display** in the launcher to boot at 60 FPS windowed.

## Known Issues

- **Experimental label above 60 FPS:** Fixed-step pacing at 240 FPS still exhibits a 1.3% to 2.9% variance on flutter and cutscene timing and a ~35 ms loading audio blip offset, so frame rates above 60 FPS keep the Experimental label.
- **DLSS on RTX hardware:** DLSS execution on RTX Tensor cores has not been tested on the local GTX 1650; fallback to FSR 1 and the game upscaler at 1440p and 2160p is verified with 0 errors.
- **Controller glyph coverage:** Observed prompt cells (A/B 56 and 32, Plus 42 and 36, X/Y 42) are replaced; shoulder, trigger, Minus, D-pad, and stick cells remain native Switch icons until additional atlas probes are captured.
- **Cutscene pillarboxing:** Cutscenes currently render at full width with Hor+ on ultrawide displays; an optional 16:9 cutscene pillarbox toggle is not yet implemented.
- **DualSense HD Rumble on physical hardware:** DualSense USB 4-channel and Bluetooth HID `0x32` synthesis and packet framing are verified against upstream RenHDrum golden waveforms and protocol tests; live physical DualSense hardware testing is pending while standard per-player SDL vibration is verified on Xbox 360 hardware.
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

- [`docs/building.md`](docs/building.md): source build prerequisites and flags.
- [`docs/yoshi-port.md`](docs/yoshi-port.md): architecture, independent 1.0.1 discovery notes, and phase benchmarks.
- [`installer/README.md`](installer/README.md): standalone launcher usage and packaging.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md): full upstream attributions and licenses.

Released under the MIT License ([`LICENSE`](LICENSE)). Upstream credits include the static recompilation runtime, AMD FidelityFX, **SMAA 1x (`iryoku/smaa`, MIT, Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez)**, **RenHDrum (`trzz1214/RenHDrum`, MIT, Three-Dola)**, SDL3, libvpx, Opus, Baloo 2, and stb_truetype.

If you find CraftedRecomp useful, optional support is available through [GitHub Sponsors](https://github.com/sponsors/kirianL).
