# CraftedRecomp RecompLauncher draft

Status: **DRAFT, NOT SUBMITTED**. This folder is local staging only. No listing, request, pull request, or release
asset has been published from it.

Base commit: `05cb6dd`. `VERSION` at this commit: `0.3.2`. Next target in development: `0.4.0`.

## Staged files

| File | Purpose |
|---|---|
| `manifest.json` | Staging metadata: project identity, supported platforms, legal dump requirements, release asset layout, validation state. |
| `recomplauncher.json` | Minimal RecompLauncher `format: 1` manifest that passes the published JSON Schema. Not yet copied into any release zip. |
| `DRAFT_SUBMISSION.md` | This checklist and submission draft. |

`recomplauncher.json` follows `https://recomplauncher.com/schema/recomplauncher.json` and was validated locally with
Python `jsonschema` on 2026-12-28. It is deliberately minimal because the full integration items below are not built
yet.

## Project metadata

| Field | Value |
|---|---|
| Name | CraftedRecomp |
| Repository | `kirianL/CraftedRecomp` |
| URL | `https://github.com/kirianL/CraftedRecomp` |
| Game | Yoshi's Crafted World (Nintendo Switch) |
| Required version | Base `01006000040C2000` plus Update 1.0.1 `01006000040C2800` v65536 |
| License | MIT (`LICENSE`) |
| Languages | English and Spanish |
| Third party notices | `THIRD_PARTY_NOTICES.md` |
| Summary | Static recompilation of Yoshi's Crafted World into a native x86-64 executable with a Vulkan 1.3 renderer. |

## Supported platforms

| Platform | Release status | Hardware validation |
|---|---|---|
| Windows x64 | Published assets `CraftedRecomp-<version>-windows-x64.zip` and `CraftedRecomp-toolchain-<id16>-windows-x64.zip`. | Validated on the Windows test machine documented in the repository release notes. |
| Linux x64 | Packaging scripts exist (`installer/build_launcher.py`, `installer/toolchain_linux.py`, `installer/make_release.py --platform linux`, `tools/package_linux.py`). No Linux release asset is published. | Not validated on Steam Deck, SteamOS, Bazzite, Legion Go, or any other Linux machine. Static checks only. |

The draft `recomplauncher.json` lists only `CraftedRecomp.exe` in `start.program` because only the Windows asset is
published at this commit. A Linux program entry is intentionally omitted until a tested native Linux release exists.

## Legal dump requirement

CraftedRecomp ships and downloads **no game files, keys, saves, firmware, or commercial assets**. The user must supply
their own legally dumped copy of the game and their own keys:

* Base game: NSP or XCI, title ID `01006000040C2000`.
* Update: NSP, title ID `01006000040C2800`, version 65536 (display version 1.0.1).
* Keys: `prod.keys` dumped from the user's own console.
* A base file with Update 1.0.1 merged in is accepted when the update field is left empty.
* NSZ and XCZ files must be decompressed first. Other versions are refused by the launcher.

The launcher copies no keys, prints no key contents, and uses the keys path only to read the user's own dump during
local extraction. Generated C, compiled binaries, shader caches, and precompiled shader packs are built locally from
the user's own game and are never part of a release.

CraftedRecomp is an independent, fan made static recompilation project. It is not affiliated with, authorized,
sponsored, or endorsed by Nintendo Co., Ltd. or Good-Feel Co., Ltd.

## Release download structure

Current Windows release layout (from `installer/make_release.py`):

| Asset | Notes |
|---|---|
| `CraftedRecomp-<version>-windows-x64.zip` | Launcher (`CraftedRecomp.exe`), `SDL3.dll`, `libiconv-2.dll`, launcher images, `README.txt`, and `versions/<version>/` with source, runtime, tools, prebuilt translator, `game.json`, `toolchain.json`, and licences. |
| `CraftedRecomp-toolchain-<toolchain_id_16>-windows-x64.zip` | Pinned MSYS2 CLANG64 toolchain, identified by `toolchain.id`. |
| `release.json` | `version`, optional `toolchain` id, and `assets` mapping each asset name to `sha256` and `size`. |
| `SHA256SUMS` | One line per asset: digest, two spaces, file name. |

Planned Linux layout when a Linux release is approved and validated:

| Asset | Notes |
|---|---|
| `CraftedRecomp-<version>-linux-x64.zip` | Native Linux launcher `CraftedRecomp`, `libSDL3.so.0`, launcher images, `README.txt`, and `versions/<version>/` with the Linux translator `CraftedRecomp_xlate`, `game.json`, `toolchain.json`, and licences. |
| `CraftedRecomp-toolchain-<toolchain_id_16>-linux-x64.zip` | Pinned Ubuntu 24.04 sysroot with SDL3 3.4.20, Vulkan headers, VMA, Python packages, clang 20, lld, and Ninja. |
| `release.json`, `SHA256SUMS` | Same format as Windows. |

Direct asset URL used by the launcher:

`https://github.com/kirianL/CraftedRecomp/releases/download/v<version>/<asset>`

The launcher checks `https://api.github.com/repos/kirianL/CraftedRecomp/releases/latest` at startup and downloads the
toolchain asset by its direct release URL, checked against the SHA-256 in `release.json`.

Portable Linux folder made by `tools/package_linux.py` (personal package, not a published release asset):

* `yoshi_game`, `libSDL3.so.0`, `libvpx.so.9`, `libopus.so.0`, `CraftedRecomp_xlate`, `CraftedRecomp_xlate.id`.
* `yoshi_game.sh`, `README.txt`, `licenses/`.
* Optional `shader-cache/`, `pipeline-keys.bin`, and, with `--prebuilt`, `profile/shader-cache/shader-prebuilt.pack`.
* No `exefs/`, `romfs/`, keys, saves, or precompiled shaders from another machine.

## Gaps before a real submission

These items are not done at this commit. Do not submit until the maintainer decides on each one.

1. **Linux release asset and hardware validation.** Build the Linux launcher, game, and toolchain on Linux; test on
   SteamOS 3, Bazzite, and a Legion Go; then decide whether to publish a Linux asset. See `docs/linux-handheld.md`.
2. **Easy Setup command line inputs.** The launcher reads base, update, and keys paths only from `launcher.toml` or its
   own file picker. It has no documented `--base`, `--update`, `--keys`, or `--game` flags for a launcher driven
   setup step, and it has no input placeholder support.
3. **Headless prepare flow.** `CraftedRecomp --headless --do install` exists, but it expects a complete
   `launcher.toml`, downloads its own toolchain from GitHub, and builds the game in place. It is not wired to
   RecompLauncher's `prepare` contract, progress lines, `wrong-input` reporting, or `done` files.
4. **Self updater and data location.** The launcher checks GitHub for updates and can replace itself and its version
   bundle. RecompLauncher expects the game not to self update when it manages the install, and expects game data under
   `{install}` and `{data}` (`RECOMPLAUNCHER_DATA`). CraftedRecomp keeps its own layout under its folder and does not
   read `RECOMPLAUNCHER` or `RECOMPLAUNCHER_DATA` yet.
5. **Manifest in every release zip.** Done locally on `main` (for the next release after `v0.4.0`): `installer/make_release.py` now validates and bundles `recomplauncher.json` at the root of Windows release zips.
6. **RecompLauncher Developer tab check.** The draft manifest has only been validated against the JSON Schema. It has
   not been loaded in RecompLauncher itself.
7. **Linux manifest fields.** `system.linux`, `start.program` Linux entries, and Linux inputs must be added when a
   validated Linux asset exists.
8. **Save path declaration.** Saves live in `profile/` next to the launcher and are not yet mapped to `{data}` or listed
   in a `saves` field. Adding `saves` needs a tested path contract.
9. **Known game limitations from release notes.** Frame rates above 60 FPS remain labeled experimental. SMAA costs
   about 0.8 ms on a 4 GB GTX 1650 and stays optional with FXAA as default. Glyph coverage is limited to observed
   font atlas cells. Cutscene pillarboxing is not implemented. DLSS is not offered by the launcher on Linux.

## Suggested submission steps later

1. Finish the Linux validation or publish the Windows build with an honest Linux note.
2. Implement the command line setup path and `RECOMPLAUNCHER` handling in a separate approved task.
3. Copy `recomplauncher.json` into every release zip from `installer/make_release.py`.
4. Check the draft in the RecompLauncher Developer tab with a real release folder and test setup and play.
5. Only then submit the repository from the maintainer's account and record the decision in project memory.

## Checks run for this staging folder

* `python -m json.tool docs/recomp-launcher/manifest.json`
* `python -m json.tool docs/recomp-launcher/recomplauncher.json`
* `python -c "import json, jsonschema; ..."` validating `recomplauncher.json` against the published `format: 1` schema
* `python tools/check_content.py`
* `git diff --check`

No external service was contacted for submission, and no pull request was opened.
