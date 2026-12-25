<p align="center">
  <img src="installer/assets/logo.png" alt="CraftedRecomp" width="520">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4" alt="Platform: Windows x64">
  <img src="https://img.shields.io/badge/renderer-Vulkan%201.3%2B-AC162C" alt="Backend: Vulkan 1.3+">
  <img src="https://img.shields.io/badge/status-Playable%20Alpha%20v0.1.2-E69F00" alt="Status: Playable Alpha v0.1.2">
  <img src="https://img.shields.io/badge/license-MIT-3DA639" alt="License: MIT">
</p>

Native Windows x86-64 static recompilation of *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3,
NintendoSDK 4.4.1, Title ID `01006000040C2000`, Update `1.0.1` / `01006000040C2800` v65536) with a Vulkan renderer,
AMD FSR 1 / FSR 3.1 upscaling, persistent saves, continuous 48 kHz audio, and real-time 60 / 120+ fps pacing.

> **Legal Disclaimer:** CraftedRecomp is an **independent, fan-made software project**. It is **not** affiliated with,
> authorized, sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd. This repository and its release
> archives contain **no** game files, ROMs, dumps, Nintendo/Good-Feel assets, firmware, cryptographic keys, or
> generated game code. You must supply your own legally dumped copy of *Yoshi's Crafted World* (base NSP/XCI +
> Update 1.0.1 NSP) and `prod.keys` extracted from your own console. `tools/check_content.py` enforces this rule in
> CI and `.githooks/pre-commit`.

## Launcher Preview

Screenshots captured directly from the standalone SDL3 launcher (`CraftedRecomp.exe`) with its bundled UI background,
origami logo, and icons (`installer/assets/`):

| Home | Graphics Settings | Game Files |
| :---: | :---: | :---: |
| ![CraftedRecomp launcher home](docs/images/launcher-home.png) | ![CraftedRecomp launcher graphics settings](docs/images/launcher-settings.png) | ![CraftedRecomp launcher game files](docs/images/launcher-files.png) |

## Port Progress

Honest subsystem status based on verified runs (not inflated where full-campaign QA is still pending):

| Subsystem | Progress | Verified Status & Open Items |
| :--- | :---: | :--- |
| **Boot, Loader & Dynamic Linker** | **95%** | 4-arg `nn::init::Start` (SDK 4.4.1), 128 KiB stack, `STB_WEAK` preemption, `TLR+0x1F0` TLS, `nn::account` / `ssl` / `friends` overrides. `0` unresolved strong imports; `--selftest` and `--probe-loader` pass with `0` failures. |
| **3D Rendering & Shaders (Vulkan)** | **90%** | NVN 4.4.1 sparse 64 KiB tile layouts (`343/343` exact match), per-mip `gpu_mips` ownership, combined-handle `TextureBuffer` skinning, 100% GPU deswizzle (`CRAFTED_DESWIZZLE=check`: `11,264` regions, `0 differ`), `0` validation or shader errors. Open: Kamek solid-white shader bug in Stage 1 cutscene; optional `SetDepthBounds` (`VK_EXT_depth_bounds_test`). |
| **Audio** | **95%** | `audout` / `audren` continuous 48 kHz WASAPI playback with `0` underruns and `0` stalls verified. |
| **Save Data** | **95%** | Persistent `Slot00` (`9,860 B`) save/reload in `profile/` with automatic backups. |
| **PC Enhancements** | **90%** | Native 3D scaling (`1080p` / `1440p` / `4K`), AMD FSR 1 & FSR 3.1, optional NVIDIA DLSS, 60 / 120 / `display` / `unlimited` real-time pacing, F1 host overlay, all 14 NACP `0x7bff` languages, standalone SDL3 launcher. Open: 16:9 only (21:9 ultrawide pending); in-game UMG PC Settings hook pending. |
| **Full-Game QA & Polish** | **45%** | Opening cutscenes, World 1 (*Sunshine Station*), Stage 1 (*Rail-Yard Run*), pause/submenus, map return and re-entry verified at 60 and 120 fps. Full campaign completion and >60 fps timer audits across later worlds remain pending. |
| **Companion Tools (`blood/`)** | **90%** | Optional Blood `0.0.22` tools: `save-editor` (CLI + 40 KiB zero-import WASM web UI), `cli` (`bsqlite`), `verify` formal model (`25/25` tests passing). |

## Performance & Benchmarks

Every number below was measured on real hardware with **zero invented or extrapolated figures**.

### Test Hardware

| Component | Specification |
| :--- | :--- |
| **CPU** | AMD Ryzen 5 4600H (6 cores / 12 threads, Zen 2, AVX2 / FMA / BMI2, `x86-64-v3`) |
| **RAM** | 16 GB (`15.42 GiB` usable) |
| **GPU** | NVIDIA GeForce GTX 1650 (4 GiB VRAM / `3,935 MiB` `DEVICE_LOCAL`) |
| **Driver / API** | NVIDIA `610.74` (`610.74.0.0`), Vulkan API `1.4.341`, SDL `3.4.22` |
| **OS** | Windows 11 Home Single Language 26H2 (Build `26300.10253`, x64) |

### Resolution & Upscaler Scaling (Stage 1: *Rail-Yard Run*, 16:9)

| Output | Upscaler | FPS Cap | 3D View -> Output | Mean FPS | GPU / Frame Time | VRAM Used |
| :--- | :--- | :--- | :--- | :---: | :---: | :---: |
| `1920x1080` | FSR 1 | `60` | `1913x1080 -> 1920x1080` | `60.0 fps` | GPU `6.05-7.15 ms` | ~`1.5 GiB` |
| `1920x1080` | FSR 1 | `120` | `1913x1080 -> 1920x1080` | `~110 fps` | GPU `7.36-7.46 ms` | ~`1.5 GiB` |
| `1920x1080` | FSR 1 | `unlimited` (steady-state) | `1913x1080 -> 1920x1080` | `118.6-124.1 fps` | Replay `4.45-4.91 ms`, GPU `6.44-6.66 ms` | `1,489 / 3,515 MiB` |
| `2560x1440` | FSR 1 | `60` | `2550x1440 -> 2560x1440` | `59.8 fps` | `16.73 ms` avg | ~`1.8 GiB` |
| `2560x1440` | FSR 3.1 | `60` | `2550x1440 -> 2560x1440` | `51.6 fps` | `19.40 ms` avg (GPU-bound) | `2,167 / 3,515 MiB` |
| `3840x2160` | FSR 1 | `60` | `3825x2160 -> 3840x2160` | `31.5 fps` | `31.70 ms` avg (GPU-bound) | `2,812 / 3,300 MiB` |
| `3840x2160` | FSR 3.1 | `60` | `3825x2160 -> 3840x2160` | `13.5 fps` | `74.16 ms` avg (GPU/VRAM-bound) | `2,885 / 3,097 MiB` |

### Runtime & Recompiler Optimization Impact

Measured across deterministic 2,404-frame *Rail-Yard Run* runs (1080p FSR 1, warm `pipeline-cache.bin`, no `--shot`
so async pipeline compilation stays active as in real gameplay):

| Pass | Key Changes | `unlimited` Mean / 1% Low | Frames `>50 / >100 ms` | `tracking cpu` (f1800) | `yoshi_game.exe` Size |
| :--- | :--- | :---: | :---: | :---: | :---: |
| **`631a567`** *(prior `--shot` run)* | `mirror_gap=0` + contiguous page coalescing in `mirror_sync()` | `39.0 -> 60.8 fps` / `9.4 -> 12.3 fps` | `71 / 29 -> 46 / 21` | `0.888 -> 0.842 ms/f` | `218.27 MiB` |
| **A0 baseline** *(no `--shot`)* | Clean baseline before Phase A/B | `70.5 fps` / `14.9 fps` | `36 / 17` | `0.881 ms/f` (`pre-snap 0.641`) | `218.27 MiB` (`228,868,608 B`) |
| **Phase A (`5c173e5`)** | Double-buffered `vk_guest_written`, draw-loop cuts, `CRAFTED_BIND_INC=1` (`0 mismatches`), async `rumble_thread` | `71.2 fps` (`a13_unlim`; steady-state f2280 `118.6 -> 124.1 fps`, replay `4.91 -> 4.45 ms`) | `38 / 18` (`a13_unlim`) | `0.835 ms/f` (`fa_unlim`) | `218.27 MiB` (`228,876,288 B`) |
| **Phase B (`3d443e4`)** | `--fpnative` (native IEEE-754 x86-64 + `FPCR.RMode -> MXCSR.RC`) + `-march=x86-64-v3` | `68.6 fps` / **`15.0 fps`** | **`34 / 16`** | **`0.805 ms/f`** (`pre-snap 0.548`, `22.5` queries) | **`193.17 MiB` (-11.5% / -25.10 MiB)** |
| **Deep pass baseline (`b61b6c0`, no `--shot`)** | Clean baseline before the deep optimization pass (two runs) | `67.5-68.8 fps` / `13.7-14.8 fps` | `38-42 / 17-18` | `0.67 ms/f` (`pre-snap 0.44`) | `193.17 MiB` (`202,552,320 B`) |
| **PGO (`--pgo-gen` + `--pgo-use`)** | Profile-guided build of recompiled code and runtime; `--pgo-gen` exit flush fixed in `172db79` (two runs) | **`70.4-70.9 fps`** / `13.7-14.7 fps` (steady f1800 `115-122 -> 134-136 fps`, replay `3.03 -> 2.72-2.93 ms`, GPU `6.9-7.2 -> 6.2 ms`) | **`42 / 18-19`** | `0.63-0.76 ms/f` (`pre-snap 0.41-0.57`) | **`192.41 MiB`** (`201,755,648 B`) |

Full benchmark methodology, Phase 1 profiling findings and rejected experiments (e.g. `CRAFTED_GPL_DRAW_BUILD=0`,
`CRAFTED_REPLAY_WORKERS=2`, `TEX_ASYNC`, runtime micro-candidates, ThinLTO) are documented in
[`docs/yoshi-port.md`](docs/yoshi-port.md).

### System Requirements

- **Minimum (1080p / 60 fps FSR 1):**
  - Windows 10 or 11 (64-bit)
  - x86-64 CPU with **AVX2 / FMA / BMI2 (`x86-64-v3`)** for default builds (pre-AVX2 CPUs can compile from source with
    `python tools/build_game.py --arch x86-64`)
  - Vulkan 1.3 GPU with **>= 4 GiB VRAM**
  - 8 GB RAM (>= 4 GB free during compilation) and ~20 GB free disk space
  - Your own dumped base game (`01006000040C2000`), Update 1.0.1 (`01006000040C2800`, v65536), and `prod.keys`
- **Recommended (1080p 120 fps / 1440p FSR 3.1 / 4K):**
  - 6+ core AVX2 CPU, 16 GB RAM, Vulkan 1.3+ GPU with **>= 6-8 GiB VRAM**

### Community Hardware Reports

Tested CraftedRecomp on another PC? Open a Pull Request or Issue with your full log and specs to add a row:

| GPU | CPU | RAM / OS | Resolution & Upscaler | FPS Limit | Mean FPS / 1% Low | Notes |
| :--- | :--- | :--- | :--- | :---: | :---: | :--- |
| *Pending community report* | — | — | — | — | — | Submit via GitHub Issue / PR (no game files or keys) |

## Quick Start (Windows Release)

1. Download `CraftedRecomp-0.1.2-windows-x64.zip` from
   [Releases](https://github.com/kirianL/CraftedRecomp/releases) and extract it to a short path (for example
   `C:\CraftedRecomp`).
2. Launch `CraftedRecomp.exe`.
3. Open **Game files**, select your base NSP/XCI, **Update 1.0.1** NSP (optional if merged), and `prod.keys`.
4. Click **Install**. The launcher fetches the pinned `CraftedRecomp-toolchain-<id>-windows-x64.zip` archive from
   GitHub Releases, verifies its SHA-256, extracts your dump, lifts code to C, and builds `game/yoshi_game.exe`.
5. Click **Play**.

The launcher checks GitHub Releases quietly when it opens: when a newer SemVer tag exists it shows **Update Available**
/ **Install Update** (updates an installed game in place, or swaps the launcher and version bundle before the first
install), and offline/API errors only go to `logs/launcher.log`.

See [`installer/README.md`](installer/README.md) for launcher details.

## Controls & F1 Overlay

- **Gamepad:** Mapped by Switch position (left stick/D-pad, A/B/X/Y, L/R/ZL/ZR, Plus/Minus).
- **Keyboard:** `WASD` move, `Enter` A, `Backspace` B, `F1` open host overlay, `F11` toggle fullscreen.
- **F1 Overlay:** Five tabs (`Display`, `Graphics`, `Audio`, `Controls`, `General`) with live input remapping,
  English/Spanish UI, and all 14 NACP `0x7bff` game languages.

## Configuration (`CRAFTED_*`)

Set via environment variables or `profile/settings.ini` (keys without the `CRAFTED_` prefix):

- `CRAFTED_WINDOW_SIZE` (`1920x1080`, `2560x1440`, `3840x2160`, ...)
- `CRAFTED_WINDOW_MODE` (`windowed`, `borderless`, `fullscreen`)
- `CRAFTED_FPS_LIMIT` (default `60`; presets up to `240`, `display`, `unlimited`)
- `CRAFTED_UPSCALER` (`fsr`, `fsr3`, `dlss`, `game`) and `CRAFTED_FSR_SHARPNESS` (`0..100`, default `80`)
- `CRAFTED_SCENE_SCALE` (`50..120`, default `100`) and `CRAFTED_DYNAMIC_RES` (`0` / `1`)
- `CRAFTED_LANG` (`auto` or any of the 14 NACP `0x7bff` language codes)

## Building from Source

See [`docs/building.md`](docs/building.md) for full prerequisites (MSYS2 CLANG64, Python 3.12+, .NET 10 SDK + MSVC x64).

```powershell
# 1. Extract your own dump (paths configured in config.local.toml)
.venv\Scripts\python tools\extract.py --dest ..\game_files

# 2. Build the Maxwell-to-SPIR-V shader translator
.venv\Scripts\python tools\build_xlate.py

# 3. Lift ARM64 modules (main, sdk) to C (--fpnative enables native IEEE-754 x86-64 fast path)
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs --fpnative

# 4. Compile yoshi_game.exe
#    Default: --arch x86-64-v3 (AVX2/FMA/BMI2). Use --arch x86-64 for older CPUs.
#    Optional flags: --lto thin, --pgo-gen / --pgo-use <profile>
.venv\Scripts\python tools\build_game.py --exefs ..\game_files\exefs --romfs ..\game_files\romfs

# 5. Build the standalone launcher
.venv\Scripts\python installer\build_launcher.py --out build\launcher\bin
```

## Optional Blood Tools (`blood/`)

The core runtime, recompiler, and C launcher do **not** require [Blood](https://github.com/anomalyco/blood). Optional
companion tools written in Blood `0.0.22` live in [`blood/`](blood/README.md):

- `blood/save-editor/`: `Slot00` save inspector/editor (CLI + **40 KiB** zero-import WebAssembly web UI)
- `blood/cli/`: Fast CLI (`bsqlite`) for ExeFS SHA-256 verification, `.pak` footer inspection, and perf log history
- `blood/verify/`: Formal `pkg/verify` model (`gpu_mips`) and sparse-layout property tests
- `blood/launcher/`: Alternative D3D12 + DirectWrite launcher prototype (`pkg/ui`, `680x520`)
- `blood/c-abi/`: Reference C/Blood ABI benchmark (runtime stays in C)

## Repository Structure

```text
CraftedRecomp/
  recomp/       ARM64-to-C static lifter and generator (--fpnative)
  runtime/      Horizon/SVC host runtime, NVN front end, Vulkan 1.3 renderer, FSR 1/3.1, F1 overlay
  installer/    Standalone C11 + SDL3 launcher, release packager and original UI assets
  tools/        User-dump extractor (tools/nx/), shader translator (tools/xlate/), content guard
  blood/        Optional companion tools written in Blood 0.0.22
  tests/        Python/C/differential verification suites
  docs/         Architecture, build guide, port log and clean launcher screenshots
```

## Known Issues

- During the Stage 1 (*Rail-Yard Run*) train cutscene, Kamek's model renders solid white while other characters
  render normally (under investigation).
- Full-campaign 120 fps completion testing beyond World 1 / Stage 1 is still pending.
- Output aspect ratio is 16:9 only (21:9 ultrawide patches are not implemented yet).
- `nvnCommandBufferSetDepthBounds` is logged once and skipped (no visual artifact observed).

## Verification

```powershell
.venv\Scripts\python tools\check_content.py
.venv\Scripts\python tests\check_content_test.py
.venv\Scripts\python tests\nvn_tex_test.py
.venv\Scripts\python tests\game_profile_test.py
.venv\Scripts\python tests\game_profile_c_test.py
.venv\Scripts\python tests\xlate_smoke.py
.venv\Scripts\python tests\launcher\prefs_test.py
.venv\Scripts\python tests\extract_test.py
.venv\Scripts\python tests\hostenv_test.py
build\01006000040C2800-v65536\yoshi_game.exe --selftest --exefs ..\game_files\exefs --romfs ..\game_files\romfs
build\01006000040C2800-v65536\yoshi_game.exe --probe-loader --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

## Legal Notice

*Yoshi's Crafted World* and related marks are trademarks of Nintendo Co., Ltd. and Good-Feel Co., Ltd. CraftedRecomp
is an independent, non-commercial static recompilation research and preservation project with no affiliation with,
sponsorship by, or endorsement from Nintendo or Good-Feel.

No copyrighted game files, ROMs, NSP/XCI/NCA/NSO/PAK data, textures, models, audio, fonts, firmware, cryptographic
keys (`prod.keys` / `title.keys`), save files (`Slot00`), or recompiled game executables (`yoshi_game.exe`) are
included in or distributed by this repository or its releases. Users are solely responsible for providing files
legally dumped from hardware and software they own.

## License and Attribution

Released under the MIT License ([`LICENSE`](LICENSE)). All upstream attributions and third-party notices are
preserved in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md), including the original static recompilation runtime,
TotK Recomp, LAS Recomp, MacNativeGames, Ryujinx, AMD FidelityFX, SDL3, libvpx, Opus, Baloo 2, and stb_truetype.
