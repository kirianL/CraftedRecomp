<p align="center">
  <img src="installer/assets/logo.png" alt="CraftedRecomp" width="520">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4" alt="Platform: Windows x64">
  <img src="https://img.shields.io/badge/renderer-Vulkan%201.3%2B-AC162C" alt="Backend: Vulkan 1.3+">
  <img src="https://img.shields.io/badge/status-Playable%20Alpha%20v0.2.3-E69F00" alt="Status: Playable Alpha v0.2.3">
  <img src="https://img.shields.io/badge/license-MIT-3DA639" alt="License: MIT">
  <a href="https://github.com/sponsors/kirianL"><img src="https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-EA4AAA" alt="Sponsor CraftedRecomp on GitHub Sponsors"></a>
</p>

Native Windows x86-64 static recompilation of *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3,
NintendoSDK 4.4.1, Title ID `01006000040C2000`, Update `1.0.1` / `01006000040C2800` v65536) with a Vulkan 1.3 renderer,
AMD FSR 1 / FSR 3.1 upscaling, persistent saves, continuous 48 kHz audio, true 1.0x variable-rate 60 / 120+ / unlocked
fps pacing, mapped RomFS archives, runtime ThinLTO and automatic shader-cache identity cleanup.

> **Legal Disclaimer:** CraftedRecomp is an **independent, fan-made software project**. It is **not** affiliated with,
> authorized, sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd. This repository and its release
> archives contain **no** game files, ROMs, dumps, Nintendo/Good-Feel assets, firmware, cryptographic keys, or
> generated game code. You must supply your own legally dumped copy of *Yoshi's Crafted World* (base NSP/XCI +
> Update 1.0.1 NSP) and `prod.keys` extracted from your own console. `tools/check_content.py` enforces this rule in
> CI and `.githooks/pre-commit`.

## Presentation Video

<p align="center">
  <img src="docs/images/presentation.gif" alt="CraftedRecomp presentation video: Yoshi's Crafted World running natively on PC, locked 60 FPS, unlocked 152 FPS at 1080p and 84 FPS at 1440p on a GTX 1650 Laptop, speed and size comparisons, and the 14-language launcher" width="880">
</p>

24-second overview and comparison of the port: locked 60 FPS and unlocked framerate runs (on a GTX 1650 Laptop),
speed and size comparisons, FSR 1 / FSR 3.1 / optional DLSS upscaling, 48 kHz audio and the 14-language launcher.
Embedded as a silent looping GIF of the 1920x1080 60 fps recording so it plays directly in the README.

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
| **3D Rendering & Shaders (Vulkan)** | **90%** | NVN 4.4.1 sparse 64 KiB tile layouts (`343/343` exact match), per-mip `gpu_mips` ownership, combined-handle `TextureBuffer` skinning, 100% GPU deswizzle (`CRAFTED_DESWIZZLE=check`: `17,408` regions, `0 differ`), `CRAFTED_BIND_INC=check`: `0 mismatches`, `0` shader failures or skipped draws. Dynamic `SetDepthBounds` is applied through Vulkan 1.3 dynamic state when the `depthBounds` feature is present (`depthBounds 1`; `SetDepthBounds [0.02, 1] applied dynamically` on the tested GTX 1650). |
| **Audio** | **95%** | `audout` / `audren` continuous 48 kHz WASAPI playback with `0` underruns and `0` stalls verified. |
| **Save Data** | **95%** | Persistent `Slot00` (`9,860 B`) save/reload in `profile/` with automatic backups. |
| **PC Enhancements** | **90%** | Native 3D scaling (`1080p` / `1440p` / `4K`), AMD FSR 1 & FSR 3.1, optional NVIDIA DLSS, aspect ratios 16:9 / 16:10 / 21:9 / 32:9 plus Auto with Hor+ camera and optional Camera width, SMAA 1x (upstream `iryoku/smaa`) and FXAA anti-aliasing, clean-room controller glyph sets with SDL auto-detection (`CRAFTED_GLYPHS`), live Shadows/Bloom switches and dynamic resolution off, native 60 Hz pacing by default, fixed-step pacing with clock correction at 120/144/165/240/`display` (experimental) and variable `DeltaTime` at `unlimited`, F1 host overlay, all 14 NACP `0x7bff` languages, standalone SDL3 launcher. Open: in-game UMG PC Settings hook pending; optional 16:9 pillarbox for cinematics pending. |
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

### Version 0.2.0 (`5-lite`) Comparison

Deterministic 2,404-frame *Rail-Yard Run* runs (FSR 1, sharpness 80, warm cache, no `--shot`). `>25/50/100` are
frame counts above 25, 50 and 100 ms; replay and GPU figures are milliseconds per frame. `1080p 60 FIFO` uses the
same gameplay exit summary as the Phase 4 gate (the full 2,408-present run still includes startup stalls).

| Benchmark (2,404 f, no `--shot`) | v0.1.3 (Phase 0) | 4C (`2a785e5`) | v0.2.0 |
| :--- | :--- | :--- | :--- |
| `1080p 60 FIFO` | `60.0 fps`, 1% low `42.1`, `0/0/0`; f1800 `60.0` (GPU `6.92`), f2400 `60.1` (GPU `7.52`) | `60.0 fps`, 1% low `44.9`, `1/0/0`; f1800 `60.2` (replay `4.73`, GPU `5.36`), f2400 `60.0` (`4.68` / `5.19`) | `60.0 fps`, 1% low `49.4`, `0/0/0`; f1800 `60.3` (`3.66` / `4.95`), f2400 `60.0` (`3.96` / `5.37`) |
| `1080p unlimited` | `64.3-64.8 fps` (two runs), 1% low `13.4-13.6`, `90-94/38-40/19`; f1800 `120.4-120.7` (GPU `7.02-7.03`), f2400 `111.7-112.1` (GPU `7.37-7.47`) | `71.3 fps`, 1% low `15.1`, `76/31/16`; f1800 `149.9` (replay `2.90`, GPU `5.36`), f2400 `122.1` (`5.13` / `6.25`) | `74.7-77.4 fps` (three runs, median `75.0`), 1% low `15.3-16.5`, `68-75/28-33/15-16`; f1800 `147.5-152.9` in the two clean runs (one run hit a hitch in the frame-1800 window at `105.0`), f2400 `129.2-134.7` (replay `4.22-4.38`, GPU `5.88-6.24`) |
| `1440p unlimited` | `50.0 fps`, 1% low `12.4`, `182/43/18`; f1800 `74.7` (GPU `11.88`), f2400 `68.0` (GPU `13.20`) | `53.9 fps`, 1% low `15.2`, `171/40/16`; f1800 `79.3` (replay `4.68`, GPU `11.06`), f2400 `75.5` (`5.48` / `11.80`) | `55.6-57.0 fps` (two runs), 1% low `14.0-14.4`, `98-116/33-36/17`; f1800 `84.1-84.8` (replay `4.59-4.70`, GPU `10.28-10.42`), f2400 `78.2-79.4` (`4.41-4.76` / `11.10-11.27`) |
| Build / link | native link, no ThinLTO | `2.244 s` native link; `yoshi_game.exe` `202,752,512 B` (`193.36 MiB`) | runtime-only ThinLTO link `7.555-7.703 s` (`+5.3-5.5 s` over 4C, under the `20 s` budget); `yoshi_game.exe` `194,967,040 B` (`185.94 MiB`, `-7,785,472 B` / `-3.84%`) |

The v0.2.0 build enables `--fpnative` and `--v-trust` by default in `recomp/gen.py`, compiles runtime C/C++ with
ThinLTO (`--lto thin`, 4 ThinLTO jobs) while leaving generated code native, and removes `-g` from release flags
(`--debug-info` opts back in). `--arch` selects `RT_CPU_LEVEL` for `x86-64-v3` (default), `x86-64-v2`, baseline
`x86-64`, or detects host macros with clang for `native`; the default GPU rendering path also uses
`CRAFTED_PUSH_STAGE=vs` and `CRAFTED_REPLAY_ASYNC=0`.

### Resolution & Upscaler Scaling (Stage 1: *Rail-Yard Run*, 16:9, pre-0.1.0 measurements)

These historical measurements come from the pre-0.1.0 Phase 6C/7 port builds and the Phase A optimization pass
(`5c173e5`, including the `118.6-124.1 fps` unlimited row); they are not v0.2.x results. Current v0.2.0
benchmark results are in the comparison table above and in [`docs/yoshi-port.md`](docs/yoshi-port.md).

| Output | Upscaler | FPS Cap | 3D View -> Output | Mean FPS | GPU / Frame Time | VRAM Used |
| :--- | :--- | :--- | :--- | :---: | :---: | :---: |
| `1920x1080` | FSR 1 | `60` | `1913x1080 -> 1920x1080` | `60.0 fps` | GPU `6.05-7.15 ms` | ~`1.5 GiB` |
| `1920x1080` | FSR 1 | `120` | `1913x1080 -> 1920x1080` | `~110 fps` | GPU `7.36-7.46 ms` | ~`1.5 GiB` |
| `1920x1080` | FSR 1 | `unlimited` (steady-state, Phase A) | `1913x1080 -> 1920x1080` | `118.6-124.1 fps` | Replay `4.45-4.91 ms`, GPU `6.44-6.66 ms` | `1,489 / 3,515 MiB` |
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
  - x86-64 CPU; the launcher builds for `x86-64-v3` (AVX2 / FMA / BMI2) when the CPU supports it, otherwise
    `x86-64-v2` or baseline `x86-64` automatically. Manual builds default to `--arch x86-64-v3`; pass
    `--arch x86-64-v2` or `--arch x86-64` on older CPUs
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

1. Download `CraftedRecomp-0.2.3-windows-x64.zip` from
   [Releases](https://github.com/kirianL/CraftedRecomp/releases) and extract it to a short path (for example
   `C:\CraftedRecomp`).
2. Launch `CraftedRecomp.exe`.
3. Open **Game files**, select your base NSP/XCI, **Update 1.0.1** NSP (optional if merged), and `prod.keys`.
4. Click **Install**. The launcher fetches the pinned `CraftedRecomp-toolchain-<id>-windows-x64.zip` archive from
   GitHub Releases, verifies its SHA-256, extracts your dump, lifts code to C, and builds `game/yoshi_game.exe`.
5. Click **Play**.

The launcher checks GitHub Releases quietly when it opens: when a newer SemVer tag exists it shows **Update Available**
/ **Install Update**, blocks **Play** until the update is installed (updates an installed game in place, or swaps the
launcher and version bundle before the first install), and offline/API errors only go to `logs/launcher.log`.

See [`installer/README.md`](installer/README.md) for launcher details.

## Controls & F1 Overlay

- **Gamepad:** Mapped by Switch position (left stick/D-pad, A/B/X/Y, L/R/ZL/ZR, Plus/Minus).
- **Keyboard:** `WASD` move, `Enter` A, `Backspace` B, `F1` open host overlay, `F11` toggle fullscreen.
- **F1 Overlay:** Five tabs (`Display`, `Graphics`, `Audio`, `Controls`, `General`) with live input remapping,
  English/Spanish UI, and all 14 NACP `0x7bff` game languages.

## Configuration (`CRAFTED_*`)

Set via environment variables or `profile/settings.ini` (keys without the `CRAFTED_` prefix):

- `CRAFTED_WINDOW_SIZE` (default `1280x720`, which fits above the taskbar on 1080p laptops; also accepts
  `1920x1080`, `2560x1440`, `3840x2160`, ...)
- `CRAFTED_WINDOW_MODE` (`windowed`, `borderless`, `fullscreen`)
- `CRAFTED_FPS_LIMIT` (default `60`; presets up to `240`, `display`, `unlimited`)
- `CRAFTED_UPSCALER` (`fsr`, `fsr3`, `dlss`, `game`) and `CRAFTED_FSR_SHARPNESS` (`0..100`, default `80`)
- `CRAFTED_SCENE_SCALE` (`50..200`, default `100`) and `CRAFTED_DYNAMIC_RES` (`0` / `1`)
- Graphics presets in F1 (`Graphics`) and the launcher (`Low`, `Balanced`, `High`, `Ultra`, `Custom`) stage
  coherent combinations of `CRAFTED_SCENE_SCALE`, `CRAFTED_UPSCALER`, `CRAFTED_AA`, `CRAFTED_DOF`,
  `CRAFTED_SHADOWS`, `CRAFTED_BLOOM` and `CRAFTED_DYNAMIC_RES` without overwriting manual settings on startup.
- `CRAFTED_DOF` (`off` default / alias `0`, `native` / alias `half`, `full` / aliases `on`/`1`)
- `CRAFTED_LANG` (`auto` or any of the 14 NACP `0x7bff` game language codes) and `CRAFTED_UI_LANG` (`auto`,
  `en`, `es`; selects F1 overlay and launcher UI language, defaulting to OS locale when `auto`)

## Building from Source

See [`docs/building.md`](docs/building.md) for full prerequisites (MSYS2 CLANG64, Python 3.12+, .NET 10 SDK + MSVC x64).

```powershell
# 1. Extract your own dump (paths configured in config.local.toml)
.venv\Scripts\python tools\extract.py --dest ..\game_files

# 2. Build the Maxwell-to-SPIR-V shader translator
.venv\Scripts\python tools\build_xlate.py

# 3. Lift ARM64 modules (main, sdk) to C (--fpnative and --v-trust are on by default;
#    use --no-fpnative or --no-v-trust to opt out)
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs

# 4. Compile yoshi_game.exe
#    Default: --arch x86-64-v3 (AVX2/FMA/BMI2); --arch x86-64-v2/x86-64/native are also supported.
#    Default: runtime-only ThinLTO (--lto thin, 4 jobs); --lto off disables it, --debug-info adds -g.
#    Optional flags: --pgo-gen / --pgo-use <profile>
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
  recomp/       ARM64-to-C static lifter and generator (--fpnative and --v-trust default on)
  runtime/      Horizon/SVC host runtime, NVN front end, Vulkan 1.3 renderer, FSR 1/3.1, F1 overlay
  installer/    Standalone C11 + SDL3 launcher, release packager and original UI assets
  tools/        User-dump extractor (tools/nx/), shader translator (tools/xlate/), content guard
  blood/        Optional companion tools written in Blood 0.0.22
  tests/        Python/C/differential verification suites
  docs/         Architecture, build guide, port log and clean launcher screenshots
```

## Known Issues

- Full-campaign 120 fps completion testing beyond World 1 / Stage 1 is still pending.
- Aspect ratios 16:9, 16:10, 21:9 and 32:9 (and Auto) are supported with a Hor+ camera up to 32:9; full-campaign QA of later worlds and an optional 16:9 pillarbox for cinematics remain pending.
- Anti-aliasing defaults to FXAA; SMAA 1x is selectable and measured about 0.8 ms extra GPU at 1080p 60 FIFO. Motion blur (`r.MotionBlurQuality`) is not exposed because it had no observable render effect in 1.0.1.
- Controller glyphs default to Auto (follows the connected Xbox, DualSense, Switch, Steam Deck or generic pad; Switch icons with no pad; `CRAFTED_GLYPHS` overrides). Only the native prompt cells observed in tested screens (A/B, Plus, X/Y prompts) are replaced; other button glyphs fall back to the original Switch icons.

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

Release `0.2.3` is a launcher-only patch: on GitHub.com the toolchain is fetched through the release's direct
download URL instead of an anonymous API lookup, and downloads are retried up to three times on transient network or
server errors. Retries only add a short log line; if all attempts fail, the window shows one concise message with the
details in `logs/task.log`. The pinned toolchain, game runtime, saves, settings and extracted files are unchanged from
`0.2.2`. Release `0.2.2` adds the Windows FIFO swapchain seed fix (`33eb493`, verified live in 1080p/1440p 180 Hz
Fullscreen, Borderless and Windowed mode switches) and the `CRAFTED_DOF` setting (`7e95587`, default `off`, with
`native` and resolution-scaled `full` modes, verified with `--selftest`, `--probe-loader`, `prefs_test.py`,
`nvn_tex_test.py`, Blood `25/25`, live F1 switching, `CRAFTED_DESWIZZLE=check` `0 differ`,
`CRAFTED_BIND_INC=check` `0 mismatches`, and default-off boot `0` DoF passes / `0` errors). Release `0.2.0` full QA
baseline: `--selftest` and `--probe-loader` passed `0 failures`; the 600-frame
`CRAFTED_VK_VALIDATION=1` run reported `0` runtime validation errors (the local toolchain does not ship
`VK_LAYER_KHRONOS_validation`, so explicit layer checks were unavailable, as in 4C); `CRAFTED_DESWIZZLE=check`
compared `17,408` regions with `0 differ`; `CRAFTED_BIND_INC=check` reported `0 mismatches`; the 1920x1080 frame-2100
capture matched 4C visually; Python tests passed (`runtime_profile_smoke.py` is not present in this repository);
Blood `0.0.22` passed `25/25`; `load_save.txt` loaded `Slot00` and entered *Villa Locomotora*; the cache-identity
test removed obsolete `.spv`, `.res.json`, `.use`, `shader-cache.pack` and `pipeline-cache.bin` while preserving
`shader-cache/in/*.in` and `pipeline-keys.bin`; `tools/check_content.py` passed both full and `--staged`.

## Sponsor

CraftedRecomp is an independent, fan-made project maintained in spare time. If you find it useful, you can support its
development through [GitHub Sponsors](https://github.com/sponsors/kirianL). Sponsoring is completely optional and helps
with hardware testing, build tooling, and future optimization work.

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
TotK Recomp, LAS Recomp, MacNativeGames, Ryujinx, AMD FidelityFX, SMAA 1x (`iryoku/smaa`, MIT), SDL3, libvpx,
Opus, Baloo 2, and stb_truetype.
