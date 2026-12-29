# Linux, Steam Deck, and handheld status

Status date: 2026-12-28. Base commit: `05cb6dd`. Version file: `0.3.2`.

CraftedRecomp has a native Linux target in its source tree and packaging scripts, and the v0.3.x and v0.4.0 runtime
features are written to build for it, but **no Linux release asset has been published yet**. Every Linux result in
this guide was checked statically on Windows. Real Steam Deck, SteamOS, Bazzite, and Legion Go hardware validation is
still pending. This document states exactly what was checked and what was not.

## Status at a glance

| Area | Windows x64 | Linux x64 in this tree | Real Linux hardware |
|---|---|---|---|
| Runtime build (`tools/build_game.py`) | Released and validated | Linux branch and bundled libraries audited | Not run here |
| Launcher (`installer/build_launcher.py`) | Released (`CraftedRecomp.exe`) | Linux branch uses SDL3, zlib, libcurl at run time | Not compiled or run here |
| Release assets | Published per release | `installer/make_release.py --platform linux` exists | No Linux asset published |
| Portable folder (`tools/package_linux.py`) | n/a | Fixed and statically checked | Not run here (it refuses Windows) |
| Toolchain zip (`installer/toolchain_linux.py`) | n/a | Locked Ubuntu 24.04 packages, smoke test in repo | Not built or run here |
| Install-time shader precompile | Validated (Phase A) | Standard library Python, Linux translator protocol shared | Not timed on Deck or Bazzite |
| SMAA, glyphs, diagnostic bundle, HD Rumble | Validated to the extent in release notes | Audited for Linux dependencies | Not run on Linux |

## Native Linux build and packaging

### What exists in the repository

* `tools/setup_linux.sh`: developer and CI setup for Ubuntu 24.04 and Linux Mint 22. It installs clang 20, lld, Ninja,
  .NET 10 with NativeAOT, runtime libraries, shader tools, SDL3 3.4.20, Vulkan headers 1.4.363, and VMA 3.5.0.
* `tools/build_game.py`: builds `yoshi_game` on Linux, bundles `libSDL3.so.0`, `libvpx.so.9`, and `libopus.so.0` beside
  it with `DT_RPATH` of `$ORIGIN`, and links the Vulkan loader, zlib, and libc from the system.
* `installer/build_launcher.py`: builds the native `CraftedRecomp` launcher and copies `libSDL3.so.0` and its licence.
* `installer/toolchain_linux.py` and `installer/toolchain-linux.lock`: build a player toolchain zip from pinned Ubuntu
  24.04 packages, SDL3 3.4.20, Vulkan headers, and VMA, with relative `DT_RPATH` entries set by `patchelf`.
* `installer/make_release.py --platform linux`: packages the launcher zip and toolchain zip for Linux.
* `tools/package_linux.py`: turns a Linux build folder and its translator into a portable folder for a Steam Deck or
  another Linux machine.
* `tests/linux_toolchain_smoke.py`: checks the unpacked toolchain's Python packages and compiles `runtime/` with it.
  It requires a Linux toolchain and was not run for this audit.

Neither `tools/setup_linux.sh` nor `tools/package_linux.py` is a SteamOS or Bazzite system script. SteamOS and Bazzite
use immutable, read-only root filesystems and are not apt systems. Run `setup_linux.sh` on Ubuntu 24.04 or Mint 22, or
inside an Ubuntu 24.04 container on the handheld, and copy the resulting portable folder to the handheld. Players do not
need a compiler when they use a package built elsewhere or a release toolchain zip.

### Commands for a Linux builder

```sh
bash tools/setup_linux.sh
python3 tools/build_xlate.py
python3 tools/build_game.py --exefs /path/to/exefs --romfs /path/to/romfs
python3 installer/build_launcher.py --out build/launcher/bin
python3 tools/package_linux.py \
  --build build/<title>-v<version> \
  --xlate build/xlate \
  --out ~/craftedrecomp-linux/deck/CraftedRecomp
```

Optional arguments for `tools/package_linux.py`:

* `--prebuilt /path/to/shader-prebuilt.pack`: copies a pack made by `tools/precompile_shaders.py` to
  `profile/shader-cache/shader-prebuilt.pack` in the package. The pack must start with the `TKSPB001` magic.
* `--no-caches`: leaves out `shader-cache/` and `pipeline-keys.bin`.

Linux toolchain zip:

```sh
python3 installer/toolchain_linux.py --zip ~/craftedrecomp-linux/CraftedRecomp-toolchain-linux-x64.zip --sdl3 /usr/local
```

Linux release assets (when a Linux release is approved):

```sh
python3 installer/make_release.py --platform linux \
  --launcher build/launcher/bin --xlate build/xlate --toolchain <toolchain.zip> --out <release_dir>
```

### What `tools/package_linux.py` produces

* `yoshi_game`, `libSDL3.so.0`, `libvpx.so.9`, `libopus.so.0`, `CraftedRecomp_xlate`, and `CraftedRecomp_xlate.id`.
* `licenses/` with `SDL3.txt`, `libvpx.txt`, `opus.txt`, `CraftedRecomp.txt`, `THIRD_PARTY_NOTICES.md`, `SMAA.txt`, and
  `RenHDrum-MIT.txt`.
* `yoshi_game.sh`, which passes `--exefs`, `--romfs`, and `--profile` to `yoshi_game`. Game folders are read from the
  first argument, `game-dir.txt`, or `./game`.
* `shader-cache/` and `pipeline-keys.bin` from the build folder unless `--no-caches` is passed. `pipeline-cache.bin` is
  never copied because a Vulkan driver cache is specific to one GPU and driver.
* `README.txt` with the run steps, requirements, and licence location.

The package contains no game files and no keys. The user copies their own extracted `exefs/` and `romfs/` folders.

### Audit for v0.3.x and v0.4.0 changes

| Change | Linux impact | Action taken in this lane |
|---|---|---|
| `runtime/locale.h` renamed to `runtime/ui_locale.h` | The old header shadowed the C `<locale.h>` used by FidelityFX C++ files when `-I runtime` is set. Linux clang has the same search order. | No path change needed. The rename fixes Linux builds too. |
| `runtime/vk_smaa.c` and `runtime/shaders/smaa_*.comp` | SPIR-V headers are committed; `tools/build_shaders.py --check` gates them. Regeneration needs `glslc` and `spirv-val`. | `tools/setup_linux.sh` already installs them; comment updated. Runtime on RADV is untested. |
| `runtime/vk_glyphs.c`, `runtime/vk_glyphs_data.h`, `runtime/assets/glyphs/` | Masks are compiled into the binary. Regenerating masks needs Pillow. | `python3-pil` added to `tools/setup_linux.sh`. No runtime change needed. |
| `runtime/diag_bundle.c` | Uses zlib and platform file APIs. Redaction still matches Windows paths and `USERPROFILE`, not `/home/<name>`. | zlib was already installed. Runtime redaction gap documented as pending, not changed here. |
| `runtime/hd_rumble.c` and `THIRD_PARTY/renhdrum/` | Pure C port plus SDL3 audio and HID, no Rust or Cargo dependency. | Licence texts copied into the package `licenses/`. USB and Bluetooth DualSense untested on Linux. |
| `tools/precompile_shaders.py` | Standard library Python 3.12 tools in the Linux toolchain; uses `CraftedRecomp_xlate --serve` and `TKSPB001`. | `--prebuilt` option added to `tools/package_linux.py`. Timing and cancel behavior untested on Deck. |
| `installer/src/plat_linux.c` | Launcher platform layer. libcurl initialization raced if the startup update check and a player task ran together. Linux DLSS still disabled on purpose. | libcurl loading now runs once under `pthread_once`. NGX comment updated to match `runtime/vk_dlss.c`. |
| `tools/setup_linux.sh` | Missing tools for current generators and launcher runtime. | Added `glslang-tools`, `python3-pil`, `zstd`, and `libcurl4t64`. |
| `tools/package_linux.py` | Binary name was stale (`craftedrecomp`), but `tools/build_game.py` writes `yoshi_game`. | Launcher script, checks, and README now use `yoshi_game`. Added licence copies and `--prebuilt`. |

## SteamOS and Steam Deck

SteamOS 3 is Arch based and glibc is newer than 2.38, so it can run a packaged native Linux build. The launcher
pre-flight also checks for glibc 2.38 or newer, matching SteamOS 3 and Steam Linux Runtime 4. The bundled libraries are
found through `DT_RPATH` of `$ORIGIN` ahead of `LD_LIBRARY_PATH`, so the older Steam Runtime scout environment cannot
replace SDL3, libvpx, or Opus. The Vulkan loader, zlib, and glibc always come from SteamOS.

Steps with a portable folder built by `tools/package_linux.py`:

1. Copy the `CraftedRecomp` folder to the Deck, for example to the internal drive or a microSD card.
2. Put your own `exefs/` and `romfs/` folders in `CraftedRecomp/game/`, or write their folder path into
   `game-dir.txt`, or pass the folder as the first argument to `yoshi_game.sh`.
3. In Desktop Mode, add `yoshi_game.sh` in Steam with **Games > Add a Non-Steam Game to My Library**.
4. In the game's properties, Compatibility, leave **Force the use of a specific Steam Play compatibility tool** off.
   This is a native Linux binary and does not use Proton.
5. Start from Steam or run `./yoshi_game.sh` in a terminal. Setting and save data go to `profile/`, the game log to
   `logs/yoshi_game.log`.

Steam Deck defaults are built into `runtime/cfg_defaults.h` on Linux. When `SteamDeck=1` is set by Steam or the DMI
board is `Jupiter` (LCD) or `Galileo` (OLED), the game defaults to a `1280x800` borderless window, handheld operation
mode, scene scale `80`, FSR 1, FXAA, depth of field off, shadows and bloom on, and dynamic resolution off. These are
defaults for a fresh profile; an existing `settings.ini` keeps its values. The game offers FSR 1, FSR 3.1, FXAA, SMAA,
aspect ratios, frame limits, 2 player co-op, and controller glyph sets on Linux as it does on Windows.

Controller glyphs use SDL3 auto detection. A Steam Deck controller selects the `steamdeck` style, a DualSense selects
`dualsense`, an Xbox style pad selects `xbox`, a Switch pad selects `switch`, a Legion Go controller selects
`legiongo`, and an unclassified pad selects `generic`. `CRAFTED_GLYPHS` overrides detection. The Steam Deck preset and
Deck detection are statically reviewed only; they have not yet been observed on a physical Deck.

DS4 and DualSense haptics through `CRAFTED_HD_RUMBLE=auto` use the pure C RenHDrum port with SDL3 audio and HID output.
The Deck's built in controller uses standard SDL rumble. A DualSense connected over USB or Bluetooth to a Deck or a
Bazzite handheld has not been validated on Linux hardware.

## Bazzite and Legion Go

Bazzite is Fedora based and image based. It is not an apt system, so do not run `tools/setup_linux.sh` on the host.
Use the same portable folder prepared on Ubuntu 24.04 or Mint 22, or run the Ubuntu setup inside a Distrobox container
for native development. Bazzite ships newer glibc than 2.38, and the same `$ORIGIN` RPATH rule protects the bundled
SDL3, libvpx, and Opus from other library paths.

The game runs as a native Linux executable, so leave Steam Play (Proton) off for `yoshi_game.sh` under Bazzite's
Steam Gaming Mode as well. `yoshi_game.sh` works from the desktop or as a non-Steam game with no installer and writes
only inside its own folder.

Legion Go and Legion Go 2 controllers are recognized from Lenovo's USB vendor ID `0x17ef`, Legion Go product IDs, or
controller names such as `Legion Go` and `Legion Controller` over Bluetooth. The controller selects the `legiongo`
glyph style automatically; a Legion Go in a generic XInput mode that exposes neither ID nor name falls back to the
Xbox style. The Legion Go panel is 16:10, and the game has a `16:10` aspect choice with the same Hor+ camera handling
as the other aspects. This detection was tested on Windows with unit harnesses and an override, not on Bazzite or a
physical Legion Go.

## Proton and Wine

The native Linux build does not use Proton or Wine. It links the system Vulkan loader and bundles only the libraries
listed above.

Running the Windows release zip (`CraftedRecomp-...-windows-x64.zip`) through Proton or Wine is **not a supported or
validated path**. The Windows launcher downloads a Windows MSYS2 toolchain, extracts game files, lifts ARM64 to C,
runs Windows Python, clang, and Ninja under the compatibility layer, and then starts a Windows executable. Nothing in
this lane tested that chain under Proton. On Steam Deck and Bazzite, prefer the native Linux package once it is built
and validated.

The Linux runtime has an NGX code path in `runtime/vk_dlss.c` that can load an NVIDIA Linux NGX core, but the launcher
does not fetch a Linux DLSS model library (`libnvidia-ngx-dlss.so.<version>`), has no pinned URL or SHA-256 for one,
and has not tested it on Linux NVIDIA hardware. The Launcher tab reports DLSS as not offered on Linux, and the game
uses FSR 1 or FSR 3.1 instead.

## Install-time shader precompilation on Linux

`tools/precompile_shaders.py` reads `PJ033-Switch.pak`, finds Maxwell shader stages, translates them with
`CraftedRecomp_xlate --serve` workers, and writes `profile/shader-cache/shader-prebuilt.pack` (`TKSPB001`) with a
resumable checkpoint. It imports only the Python standard library and is started by the launcher with the toolchain's
Python 3.12. The launcher's process group and process tree cleanup handle its translator children when the player
skips or the launcher exits.

The 23,497 stage count, 211.6 second time, and 196.5 MiB pack size recorded for Phase A were measured on Windows with
the Windows translator. Linux timings, memory use, cancel/resume, and RADV pipeline prewarm behavior are pending real
hardware validation. A precompiled pack contains shader cache data derived from the user's own game; do not share it.
`tools/package_linux.py --prebuilt` copies a local pack into a personal package, where the runtime validates it per
GPU and driver and translates any shader whose answers differ.

## Known gaps and pending work

* Build and link the launcher and `yoshi_game` on Linux with clang 20, and run `tools/build_game.py --runtime-only`,
  `tests/launcher/prefs_test.py`, and `tests/linux_toolchain_smoke.py` there. None of these ran in this lane.
* Build the Linux toolchain zip with `installer/toolchain_linux.py`, test it on SteamOS 3 and Bazzite, and verify
  `CraftedRecomp_xlate --serve` and install-time precompilation under the toolchain's Python and OpenSSL providers.
* Publish no Linux release asset until it has been built, installed, and played on real hardware. The Windows release
  remains the only published asset at this base commit.
* Test Steam Deck handheld defaults, FSR 1, FSR 3.1, SMAA, 16:10 on Legion Go, sleep/resume, and controller glyph
  auto detection on physical Steam Deck, Legion Go, DualSense, and Switch controllers.
* Test `CRAFTED_HD_RUMBLE=auto` on a DualSense wired over USB and over Bluetooth on Linux.
* The diagnostic bundle redacts Windows user folders and `USERPROFILE`. On Linux it does not yet redact `/home/<name>`
  paths. Fixing that requires a change in `runtime/diag_bundle.c`, which was outside this lane.
* The Linux launcher does not offer DLSS. It keeps returning no NGX core until a verified Linux model library download
  and a Linux NVIDIA test exist.
* `installer/src/locale.h` and `runtime/ui_locale.h` string tables are platform neutral; Linux uses the same English
  and Spanish strings. The launcher README in `installer/README.md` still has a legacy `game/craftedrecomp` mention on
  one line; the actual Linux game binary is `yoshi_game`, as `launcher.h`, `tasks.c`, `build_game.py`, and the updated
  `tools/package_linux.py` use. That README line was outside the files assigned to this lane.

## Validation performed for this audit

Checked statically on Windows on 2026-12-28:

* `python -m py_compile tools/package_linux.py tools/precompile_shaders.py`
* `bash -n tools/setup_linux.sh`
* `sh -n` on the `yoshi_game.sh` script emitted by `tools/package_linux.py`
* `python tools/check_content.py` with no findings on the edited and new files
* `python -m json.tool docs/recomp-launcher/manifest.json` and
  `python -m json.tool docs/recomp-launcher/recomplauncher.json`
* JSON Schema validation of `docs/recomp-launcher/recomplauncher.json` against the RecompLauncher `format: 1` schema
  with Python `jsonschema`
* `git diff --check` on the edited files

Not run, and required before calling Linux or handheld support validated:

* Any clang compile, link, or executable run on Linux
* `installer/build_launcher.py` Linux branch
* `installer/toolchain_linux.py` download, pack, or extract on Linux
* `tools/package_linux.py` end to end (it exits on Windows by design)
* `tests/linux_toolchain_smoke.py`
* Any Steam Deck, SteamOS, Bazzite, or Legion Go gaming session
