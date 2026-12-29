# Yoshi's Crafted World port (game profile `yoshi`)

Status: **Phases 1-7 complete**: the game boots, advances through mode selection, opening cutscenes, Yoshi select, the
world map (**Sunshine Station**) and **Rail-Yard Run** (pause, submenus, map return and re-entry validated at 60 and
120 fps), with native 3D resolution (1080p, 1440p, 4K), FSR 1/3.1, persistent saves (`Slot00`), continuous 48 kHz
WASAPI audio, F1 overlay and `--game yoshi` launcher without visible references to CraftedRecomp or the legacy target.
0 validation/shader/`draws skipped`/`unimplemented` errors.

- Target: **Yoshi's Crafted World** (Nintendo Switch, Unreal Engine 4), Title ID `01006000040C2000`.
- Base: **CraftedRecomp** v0.4.0 (static recompilation of *the legacy target*, MIT, `upstream base`, commit `e17b039`).
- Working branch: `yoshi-port`.

## Confirmed Yoshi's Crafted World data (Phase 2)

| Item | Value | Evidence |
|---|---|---|
| Extracted version | Base `01006000040C2000` v0 + Patch `01006000040C2800` v65536 | `game_files/manifest.json` |
| DisplayVersion (NACP) | `1.0.0` (base) -> `1.0.1` (update) | NACP+0x3060 |
| ExeFS modules | `main` 42,624,011 B, `sdk` 4,408,087 B, `rtld` 7,112 B, `main.npdm` 1,476 B (no `subsdk*`) | `tools/audit_exefs.py` |
| Compression | NSO0 flags `0x3f`: LZ4 in text/rodata/data; **no zbic** (bit 7 = 0) | NSO header |
| `main.npdm` | Title ID `01006000040C2000`, process `PJ033`, main priority **44**, core **0**, stack **`0x20000` (128 KiB)** | META+0x0E/0x0F/0x1C, ACI0+0x10 |
| NintendoSDK | **4.4.1** (`NintendoSDK-4_4_1`, `SDK MW+Nintendo+NintendoSDK_libz-4_4_1-Release`) | DT_NEEDED and `sdk` |
| Unreal Engine | **4.18.3** (`SDK MW+EpicGames+UnrealEngine-4_18_3`, `++UE4+Release-4.18`) | `main` |
| UE4 project | `PJ033`, codename `Omelet` (`Omelet-Switch-Shipping.nss`) | `main` |
| NACP | `SupportedLanguageFlag = 0x7bff`: all 16 Switch languages except `pt` and `pt-BR` (includes `ru`) | base and update `control.nacp` |
| Save data | `SaveDataOwnerId = 01006000040C2000`, `AddOnContentBaseId = 01006000040C3000` | NACP |
| RomFS | 4 files, 5,626,486,892 B: `PJ033/Content/Paks/PJ033-Switch.pak` (5,626,486,809 B), `UE4CommandLine.txt`, `Manifest_NonUFSFiles_Switch.txt`, `__rom` | `manifest.json` |
| `main` imports | 568 undefined: 436 from `sdk`, 127 `HOST_OVERRIDE`, 1 `HOST_OBSERVER`, 4 weak, **0 unresolved strong** | `audit.json` |
| `main` `nn::` imports | 337: 123 `HOST_OVERRIDE`, 1 `HOST_OBSERVER`, 213 exported by `sdk` | `audit.json` |
| Runtime overrides | 255 bound; `probe-loader` installs 142 + 6 observers | `yoshi_game.exe --probe-loader` |

## Game profiles

`tools/game_profile.py` defines the profiles and their C macro (`runtime/game_profile.h`):

| Profile | Macro | Title ID | Name | Default modules |
|---|---|---|---|---|
| `legacy` (previous) | `CRAFTED_GAME_LEGACY` | `0100B7C00933A000` | the legacy target | `main,subsdk0,sdk` |
| `yoshi` | `CRAFTED_GAME_YOSHI` | `01006000040C2000` | Yoshi's Crafted World | `main,sdk` |

It is selected with `--game NAME` in `recomp/gen.py` and `tools/build_game.py`, or with the `CRAFTED_GAME` environment
variable. `recomp/gen.py` writes it to `generated/<title>-v<version>/layout.json` (`"game"`) and `tools/build_game.py`
reads it from there if `--game` is not passed; a `--game` different from the one in `layout.json` is rejected.
`tools/build_game.py` translates the profile to `-DCRAFTED_GAME_<NAME>=1` to compile `runtime/`.

## What stays isolated per profile

| File | In `legacy` | In `yoshi` |
|---|---|---|
| `recomp/patches.py` | exact-offset patches for `main` v2.0.0 | empty table: nothing is patched |
| `runtime/fs_host.c`, `runtime/svc.c` | `CRAFTED_APPLICATION_ID` = `0x0100b7c00933a000` | `0x01006000040C2000` |
| `runtime/boot.c` `check_npdm`, `runtime/kernel.c` | checks priority 44, core 0, stack 64 KiB | checks priority 44, core 0, stack **128 KiB** (`0x20000`) |
| `runtime/boot.c` `nn::init::Start` | 5-argument signature `_ZN2nn4init5StartEmmPFvvES2_S2_` (with `module_finis`) | 4-argument signature `_ZN2nn4init5StartEmmPFvvES2_` (SDK 4.4.1, without `module_finis`) |
| `runtime/boot.c` `cb_module_inits` | walks loaded modules in layout order (`main`, `subsdk0`, `sdk`) | same, with whichever modules exist (`main`, `sdk`) |
| `runtime/loader.c` `--probe-loader` | validates against `rt_layout_count` | same |
| `runtime/game_state.c`, `game_settings.c`, `debug_warp.c` | boot sequence hooks, PC Settings button and Debug tab | not installed (offsets from the legacy UE4 build) |
| `runtime/frame_rate.c` | `GEngine`, `FApp` and `UpdateTimeAndHandleMaxTickRate` hooks by offset | not installed; the FPS limit only marks presents |
| `runtime/gfx_res.c` | `rt_game_width`, `rt_canvas_slot_widen`, `rt_view_aspect_bits`, `rt_view_fov_bits` | identity |
| `runtime/ov_system.c` | 14 languages from the legacy target's NACP (`pt-BR`, no `ru`) | 14 languages from Yoshi's NACP (`ru`, no `pt` or `pt-BR`) |
| `runtime/main.c` | log `version: CraftedRecomp <ver> (legacy)` | log `version: CraftedRecomp <ver> (yoshi)` |

Pending adaptation in the graphics/packaging phases: `runtime/vk_scene.c` (UE4 view uniform buffer offsets),
`installer/game.json` (launcher metadata).

## Build environment

`tools/hostenv.py` (`ensure()`) fills in any missing standard Windows environment variables before invoking
clang, Ninja, dotnet, NuGet or vswhere: `TEMP`, `TMP`, `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `HOMEDRIVE`,
`HOMEPATH`, `ProgramData`, `ALLUSERSPROFILE`, `PUBLIC`, `ProgramFiles`, `ProgramFiles(x86)`, `CommonProgramFiles`,
`SystemDrive`, `SystemRoot`, `windir`, `ComSpec` and `OS=Windows_NT`. It is used by `tools/build_game.py`,
`tools/build_xlate.py`, `tools/build_shaders.py`, `recomp/gen.py` and the smoke tests.

The MSYS2 UCRT64 compiler uses libstdc++ headers, while `tools/build_game.py` links `libc++` (what the CLANG64
toolchain shipped by CraftedRecomp expects). Compiling only (`--runtime-only`) works with either one; linking needs
the CLANG64 prefix, which provides clang + libc++ + ninja. `tools/hostenv.py` (`toolchain_prefix()`) uses
`CRAFTED_TOOLCHAIN` if it is defined and otherwise `C:\msys64\clang64` when that folder has `bin\clang.exe`: on this PC
the CLANG64 prefix is used automatically.

## Commands

### 1. Extract your copy (NSP/XCI + prod.keys) to `game_files/`

Create `CraftedRecomp\config.local.toml` (git-ignored) from `config.example.toml`:

```toml
[input]
base = 'C:\path\to\Yoshi_Crafted_World.nsp'   # or .xci
updates = []                                   # or ['C:\path\to\update.nsp']
keys = 'C:\path\to\prod.keys'

[work]
dir = 'build'
```

Then run:

```
cd CraftedRecomp
.venv\Scripts\python tools\extract.py --dest ..\game_files
```

Result: `..\game_files\exefs\` (`main`, `main.npdm`, `rtld`, `sdk`), `..\game_files\romfs\` and
`..\game_files\manifest.json`. If you already have `exefs/` and `romfs/` extracted, just copy them to
`..\game_files\exefs` and `..\game_files\romfs`.

### 2. Audit the binaries

```
.venv\Scripts\python tools\audit_exefs.py ..\game_files\exefs --json ..\game_files\audit.json
```

Lists NSO modules, build ids, flags/zbic, segments, `DT_NEEDED`, `main.npdm`, imports classified against the module
exports and the runtime's `HOST_OVERRIDE`/`HOST_OBSERVER` tables, demangled `nn::` imports and NintendoSDK, UE4 and
middleware markers.

### 3. Lift to C and build

```
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs --game yoshi
.venv\Scripts\python tools\build_game.py --game yoshi --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

`recomp/gen.py` uses the profile's modules by default (`main,sdk` in `yoshi`; `--modules` overrides it) and writes to
`generated/<title id>-v<version>/` (`01006000040C2800-v65536`), taking the name from the `manifest.json` that
`extract.py --dest` leaves next to `exefs/`.

The runtime verifies the SHA-256 of each ExeFS module against `tools/data/exefs_hashes.json` (via `modules.c`); the
Yoshi base and update entries are already in the table.

### 4. Smoke tests

```
.venv\Scripts\python tests\runtime_profile_smoke.py     # builds runtime/ for legacy and yoshi, 0 warnings
.venv\Scripts\python tools\build_game.py --runtime-only --game yoshi
build\01006000040C2800-v65536\yoshi_game.exe --selftest --exefs ..\game_files\exefs --romfs ..\game_files\romfs
build\01006000040C2800-v65536\yoshi_game.exe --probe-loader --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

## Phase 3 results (2026-12-23)

- Recompilation (`recomp/gen.py --exefs ..\game_files\exefs --modules main,sdk --game yoshi`): exit 0 in 716 s.
  - `main`: 279,887 functions, 337 chunks (+ table), 948 MB of C, 4916 jump tables (28,297 targets), 23 all-label
    fallbacks, 11,012 `br` via dispatch, 17 traps, **0 unsupported instructions**. Base `0x7000000000`.
  - `sdk`: 28,229 functions, 32 chunks (+ table), 74 MB of C, 429 jump tables (3,295 targets), 4 all-label
    fallbacks, 10,162 `br` via dispatch, 45 traps, **0 unsupported**. Base `0x7007200000`.
  - Output in `generated/01006000040C2800-v65536/` (993 MB).
- Build (`tools/build_game.py --game yoshi --exefs ..\game_files\exefs --romfs ..\game_files\romfs`): exit 0
  in 12 m 43 s, 456 targets, 0 warnings, with `C:\msys64\clang64\bin\clang.exe` and 8 generated-code jobs.
  - `build/01006000040C2800-v65536/yoshi_game.exe`: 229,014,016 bytes, alongside `SDL3.dll` and `libiconv-2.dll`.
- `--selftest`: `[host] version: CraftedRecomp 0.4.0 (yoshi)`, 2 modules, 308,116 functions in the dispatch table
  (279,887 from `main`, 28,229 from `sdk`), `selftest: passed (0 failures)`.
- `--probe-loader`: exit 0, `probe-loader: passed (0 failures)`. Loads `main` (918,704 relocations, 568 imports) and
  `sdk` (32,752 relocations, 13 imports), 0 strong unresolved, 142 overrides and 6 observers installed, `nnMain`
  identity ok, `.text`/`.rodata` identical to the NSO and read-only. The setjmp site at `main+0x8ca6f4` belongs to the
  legacy target and is skipped.

## Phase 4 results (2026-12-23)

First real boot. Milestones, in order:

1. `nn::init::Start` (4-argument signature from SDK 4.4.1) -> `nnosInitialize` -> `rtld` callback ->
   `nninitInitializeSdkModule` -> `nninitStartup` -> `main DT_INIT` (544 entries) -> `sdk DT_INIT` (105) -> `nnMain`.
2. `nn::os` / `nn::fs` initialized; RomFS mounted as `rom:`; `rom:/UE4CommandLine.txt` read
   (`../../../PJ033/PJ033.uproject`); UE4 opens `rom:/PJ033/Content/Paks/PJ033-Switch.pak` (3 reads, `fs` trace).
3. `nv: graphics work memory ...` and first NVN call `nvnBootstrapLoader("nvnDeviceInitialize")` from
   `main+0x27eb20c`.
4. `yoshi_game.exe --boot --null-gfx ...`: exit 0, `boot: passed (819 SVCs, 14 threads)`.
5. `yoshi_game.exe --frames 1 --null-gfx ...`: exit 0, `gfx: present 1: 1280x720 RGBA8`.
6. `yoshi_game.exe --frames 1 ...` (Vulkan, GTX 1650): exit 0 in 4.4 s, `boot: present 1 reached (nvn calls 3072,
   distinct procs 80, unimplemented 0, validation errors 0, shader failures 0, draws skipped 0)`.
7. `yoshi_game.exe --frames 30 ...` (Vulkan): exit 0 in 13.7 s, presents 1..30 (1280x720 and then 1920x1080),
   `oe: the game finished its startup logo`, `boot: present 30 reached (nvn calls 39936, distinct procs 159,
   unimplemented 0, validation errors 0, shader failures 0, draws skipped 0)`, `boot: passed (43957 SVCs, 27 threads)`.

Fixes in `runtime/` to get this far:

- `runtime/ov_ssl.c` + `runtime/ipc.c` + `runtime/ipc.h`: `ssl` service for `nn::ssl::Initialize()`, which Yoshi calls
  in `nnMain` and the legacy target does not. Answers `SetInterfaceVersion` (cmd 5, version 1) successfully.
- `runtime/ov_services.c`: `HOST_OVERRIDE("_ZN2nn7friends10InitializeEv", ov_ok)`; without it, the SDK connects to
  `friend:u` (`sm: service "friend:u" is not implemented`).
- `runtime/ov_services.c`: `HOST_OVERRIDE("_ZN2nn2vi19SetLayerScalingModeEPNS0_5LayerENS0_11ScalingModeE", ...)`;
  the SDK implementation calls `nn::vi::GetService()`, which only creates the `nn::vi::Initialize` the host replaces,
  and read a null pointer. Yoshi calls it after `CreateLayer` with mode 2.
- `runtime/audout.c`: data is read from `ab.buffer` and `ab.data_offset` (+0x20) is no longer added. That field is
  "unused/ignored?" per switchbrew and `nn::audio::SetAudioOutBufferInfo` from SDK 4.4.1 (`sdk+0x184ed4`) only writes
  +0x08, +0x10 and +0x18; UE4 4.18 leaves +0x00 and +0x20 uninitialized and adding that value produced
  `FATAL: ipc: client buffer 0xb63452e0ad3df977+0x1000`.

## Phase 5A results (2026-12-23)

Boot stabilization. State: the game boots, mounts the `.pak`, finishes the boot logo and reaches the UE4 loading
screen, but **it is not stable yet** under `--frames 300`.

Capture (`--frames 100 --shot ..\game_files\shot_100.png`, Vulkan): 1920x1080 RGBA8 PNG, 29,864 bytes, with real
content: black background and, at the bottom right, the loading text and the ball-of-yarn loading icon. The text
appears in Spanish because the host locale is `es-CR` -> `oe: game language es-419`.

`--null-gfx` also fails, so the cause is not Vulkan/NVN:

- `--frames 300 --null-gfx`, last batch of 3 runs: 2 UE4 assertions in `AsyncLoading.cpp` line 3481
  (`Serial size mismatch`) at present 3 and 1 that reached `present 300 reached` (941,056 NVN calls).
- `--frames 300 --null-gfx` in earlier batches: also assertions in `AsyncLoading.cpp` lines 1390, 3190 and 5263,
  null pointer crashes in `main` and one hang (`Waited for 10 seconds on IO....`).
- `--frames 300 --null-gfx` with `CRAFTED_ASYNC_PREEMPT=0`, 4 runs: 2 reached `present 300 reached`, 1
  `Serial size mismatch` assertion and 1 hang.
- `--frames 300` Vulkan, last batch of 3 runs: 3 crashes at different points (`main+0xcc432c` reading 0xb6,
  read of 0x8, and `main+0x241bedc` reading 0x90); previous batch: 5 out of 5 crashes, including `main+0x1263ea4`,
  `main+0x1267ae4`, `main+0x27973d8`, `main+0x2799328`, `main+0x2138388` and `__memcpy_device` writing outside
  mapped pages.
- `--frames 600` Vulkan: crash (`main+0x1263ea4`, reading 0x50).

Observed failures (all during asynchronous loading of the loading screen): UE4 assertions in
`AsyncLoading.cpp` lines 1390 (`PackagesWithNodes`), 3190 (`PadButton_C ... does not have all load flags`), 3481
(`Serial size mismatch: Got 69, Expected 1442126` in `TU_LoadingFlake06/07/08`), 5263 (`Invalid object in Async
Objects Referencer`); hang with `Waited for 10 seconds on IO....`; null pointer crashes or corrupt index in UE4
code (`main+0x1263ea4`, `main+0x1267ae4`, `main+0xaa072c`, `main+0x27973d8`, `main+0x2799328`,
`main+0x2138388`, `main+0xc80274`) and in `__memcpy_device`.

Site A (`main+0x1263ea4`, called from the loop `main+0x2162810` over the `TArray` at `[x19+8]`): the object
`x22 = [array]` is all zeros (in another run `[x22+0x40]` points to zeroed memory) and `[x22+0x90] = 0` is passed
as `x0`; the function accesses `[x0+0x50]`. The call chain goes through `AsyncLoading.cpp` (`main+0xc857e8`,
`main+0xc84f90`, `main+0xc8bca4`) and `UObjectGlobals.cpp` (`main+0xdc637c`).

Site B (`__memcpy_device`): e.g. `memcpy(dst=0x3d7350000, src=0x3d60d0000, size=0x4d0000)` with the last mapped page
of the alias region at `0x3d7800000` (trace `CRAFTED_TRACE=svc`: last `svc 0x2c` at
`0x3d7000000+0x800000`, no `svc 0x2d` freeing that area). The write crosses into an unmapped page.

SDK 4.4.1 ABI checks with real disassembly:

- `nn::audio::SetAudioOutBufferInfo` (`sdk+0x184ed4`): `stp x1, x2, [x0, #8]; str x3, [x0, #0x18]` -> writes
  +0x08 buffer, +0x10 buffer_size, +0x18 data_size; +0x00 and +0x20 are untouched (fixed in `audout.c`).
- `nn::time::ClockSnapshot::ClockSnapshot()` (`sdk+0x17eee8`): `memset(0xd0)` -> matches the 0xd0 `ClockSnapshot` in
  `ov_system.c`.
- `nn::fs::detail::DirectoryServiceObjectAdapter::DoRead` (`sdk+0x5fa94`): `mov w8, #0x310` -> 0x310
  `DirectoryEntry`, same as `fs_host.c`.
- `nn::time::ToCalendarTime` (`sdk+0x17ffd0`) and `GetDeviceLocationName` (`sdk+0x17fe20`): 0x18
  `CalendarAdditionalInfo`, 0x24 `LocationName`, same as `ov_system.c`.
- `TimeZoneRule`: the `timesrv` functions handle 0x4000 bytes (`sdk+0x181910`: `mov w2, #0x4000`), same as
  `ov_system.c`.
- `nn::account::OpenPreselectedUser` (`sdk+0xb3478`): asserts if its service was not initialized; the host replaces
  `nn::account::Initialize()`, so it is overridden.
- `nn::os::detail::ThreadImpl` (`sdk+0x9577c-0x95784`) reads the TLS from `[TLR+0x1F0]` and writes it to `TPIDR_EL0`;
  the runtime now stores `t->tls` there.
- Differential lifter tests with the real Yoshi NSOs: `tests/diff/lift.py --encodings 5000 --cases 3 --jobs 8` ->
  10,000 encodings, 29,991 cases, 0 failures; `tests/diff/atomic.py` -> 198 tests, 12,672 cases, 0 failures. No
  evidence of a bug in the generated C code (`recomp/gen.py` was not rerun).

`runtime/` fixes from this phase:

- `runtime/ov_system.c`: `nn::account::OpenPreselectedUser(UserHandle*)` and `nn::account::OpenUser(UserHandle*,
  Uid const&)` with the same local user as `TryOpenPreselectedUser` (`open_user_token`). Without this, UE4 calls the
  SDK's `OpenPreselectedUser`, which asserts (`sdk+0xb3478`, `[x21+0x10]`/`[x21+0x18]` at zero).
- `runtime/kernel.c`: `thr_new` writes `t->tls` to `TLR+0x1F0` (what the SDK thread start copies to `TPIDR_EL0`).
- `runtime/romfs.c`: with `CRAFTED_TRACE=fs`, logs every RomFS read (handle, offset, size, file size). Consecutive
  re-reads of the same range compared at runtime always matched (experiment `CRAFTED_VERIFY_READS`, not included).

Blocking issue resolved in Phase 5B (see below).

## Phase 5B results (2026-12-24)

### Root cause

UE4 4.18 marks Switch-cooked textures with `NVN_TEXTURE_FLAGS_SPARSE` (`0x20`). When creating each texture,
`FNVNTextureBase` calls `nvnTextureGetViewOffset` for each level `1..NumMips` and computes
`MipSizes[i-1] = MipOffsets[i] - MipOffsets[i-1]`; then `RHILockTexture2D` reserves `MipSizes[mip]` bytes and copies
`BulkData.ElementCount` bytes cooked with the real NVN 4.4.1 layout there.

`runtime/nvn_tex.c` did not implement NVN 4.4.1's 64 KiB sparse tile rules (confirmed in `sdk`:
`f_70074d40d0`, `f_70074d425c`, `f_70074d455c`, `f_7007512818`, `f_7007512b30`, `f_7007512f40` and `f_7007513038`). In
sparse textures with dimensions not aligned to the tile (e.g. `2688x288` DXT5: `0x150000` vs `0x160000`; `1920x912`
DXT5: `0x1e0000` vs `0x200000`; `384x384` DXT5: `0x30000` vs `0x40000`), `nvn_tex.c` underestimated the size by
64-128 KiB and `memcpy` overflowed the heap, corrupting `AsyncLoading` objects and triggering the Phase 5A
assertions/crashes. In others (`1920x1080` DXT1: `0x168000` vs `0x140000`; `2320x1080` DXT5: `0x366000` vs
`0x320000`), it used `tileH=4` instead of the sparse tile's `tileH=3`.

Validation against the 343 copies in `copies2.log`:

- Before the fix: 326 / 343 matches (17 discrepancies, all `flags=0x20` textures).
- With the NVN 4.4.1 sparse formula + mip tail: **343 / 343 exact matches (0 discrepancies)**.

### Fix applied

- `runtime/nvn_tex.h` / `runtime/nvn_tex.c`:
  - NVN 4.4.1 64 KiB sparse tile table (`sparse_tile_gobs`) for non-linear, non-packed, non-1D/buffer textures with
    `bpb` a power of 2 (excluding 12-byte formats).
  - Activation only when the base level covers at least one sparse tile (`sparse_base_active`); otherwise
    (`numTiles == 0`) or if the texture does not carry `NVN_TEXTURE_FLAGS_SPARSE`, the previous algorithm stays
    intact (preserves `legacy`).
  - Per-level `gobs_x` alignment to `w_align = 1 << tileWLog2` outside the mip tail (`level_gobs_x`) and `layer_size`
    alignment to 64 KiB in sparse textures with layers.
  - New function `nvn_tex_level_gobs_x(const nvn_texdesc *d, unsigned level)` without modifying
    `struct nvn_texlayout`.
- `runtime/tex.h` / `runtime/tex_deswizzle.c`:
  - `nvn_bl_offset_gobs` and `tex_bl_copy_gobs` (keeping `nvn_bl_offset` and `tex_bl_copy` as wrappers); `move` and
    `nvn_texels_box` use `nvn_tex_level_gobs_x`.
- `runtime/vk_texture.c`:
  - `upload_gpu` passes `nvn_tex_level_gobs_x(d, lv)` instead of `(row_bytes + 63) / 64` to the `bl_deswizzle.comp`
    shader (the shader already skips padding segments when `xseg >= pc.pitch16`).

### Verification and stability

- With temporary `DIAG5B` instrumentation still active (`--frames 300 --null-gfx`): overflow reports **36 -> 0**,
  `present 300 reached`, exit 0 (`503101 SVCs, 27 threads`). Instrumentation reverted before the final tests.
- Incremental Ninja build (0 warnings) and tests:
  - **5/5** `--frames 300 --null-gfx`: exit 0 in 13.8-14.0 s each (`present 300 reached`, `distinct procs 164`,
    `unimplemented 0`, `validation errors 0`, `shader failures 0`).
  - **3/3** `--frames 300` real Vulkan (GTX 1650): exit 0 in 18.9-26.6 s each (`present 300 reached`,
    `distinct procs 164`, `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`).
  - `CRAFTED_DESWIZZLE=check --frames 600` Vulkan: exit 0 in 33.1 s (`4097 regions, 61.4 MiB`, 0 rows with
    differences between GPU and CPU).
  - `--frames 600 --shot ..\game_files\shot_600.png` Vulkan: exit 0 in 38.2 s (`present 600 reached`, 4,956,160 NVN
    calls, 708,186 SVCs, 0 errors). The 1920x1080 capture shows the "Choose a play mode" screen ("Mellow Mode" /
    "Classic Mode") with clean textures and typography and no deswizzle artifacts.
- New unit tests: `tests/nvn_tex_test.c` + `tests/nvn_tex_test.py` (sparse textures from `copies2.log`, mip chains
  entering the mip tail, `numTiles == 0` fallback, 1/2 bpp, 3D sparse, layers/cubemap aligned to 64 KiB, non-eligible
  cases, non-sparse/MINIMAL_LAYOUT/LINEAR regressions for `legacy` and round-trips of
  `nvn_swizzle`/`nvn_deswizzle`/`nvn_texels_box` checking sentinels in padding columns).
- Full suite: `tests/nvn_tex_test.py` ok, `tools/check_content.py` exit 0, `tests/runtime_profile_smoke.py`
  (`legacy` and `yoshi`, 0 warnings), `tests/check_content_test.py`, `tests/audit_exefs_test.py`,
  `tests/game_profile_test.py`, `tests/hostenv_test.py`, `tests/extract_test.py` (12/12), `--selftest` (0 failures)
  and `--probe-loader` (0 failures).

## Phase 6A results (2026-12-24)

Goal met: advance in real Vulkan (GTX 1650, 1920x1080) from "Choose a play mode" to the world map (**Sunshine
Station**) and the first playable 3D level (**Rail-Yard Run**) with live controls, save persistence (`save:`) and
continuous audio (`audout` / `audren`).

### Fixes applied

- `runtime/loader.c` (`resolve()`): symbol precedence by load order for `STB_WEAK` definitions. The weak
  `operator new`/`delete` from `sdk` yield to the global (`STB_GLOBAL`) ones in `main` (UE4 `FMemory`), avoiding the
  `nnmem_nlib_debug_break` crash in `VibrationPlayer::D0` -> `CentralHeap::Free` when confirming "Classic Mode".
- `runtime/main.c` (`rt_udf()`): guest register and frame-pointer backtrace dump on `udf`.
- `runtime/vk.h`, `runtime/vk_texture.c`, `runtime/vk_exec_xfer.c`: per-mip GPU ownership (`gpu_mips`,
  `vk_texture_gpu_written_level`, `all_mips`, `cpu_mips_range` and per-mip filtering on upload/download/write-back).
  In UE4 4.18, `RHIAsyncReallocateTexture2D` -> `CopySharedMips` copies lower shared mips via `OP_COPY_T2T` and
  writes the upper ones by CPU in the mapped pool; tracking only a global flag discarded the CPU-loaded mips and
  corrupted 3D scene textures.
- `tools/xlate/Program.cs` + `runtime/vk_exec_draw.c`:
  - `Program.cs`: `SlotAt()` now maps combined handles from `c[2]` `[0x20, 0x120)` in addition to the separate ones
    `[0x168, 0x568)`, and `QueryTextureFormat()` queries `ImgSlot` before `TexSlot`. New translator identity:
    `073dbd82d2bf0f69`.
  - `vk_exec_draw.c` (`type_of_handle()`): returns `GFX_TEX_BUFFER` when the slot is `NVN_TEXTURE_TARGET_BUFFER`
    before calling `vk_texture_by_id_locked()` (which returns `NULL` for buffer textures).
  - This fixes the invisible skinned characters/meshes: before, 43 shaders had `has no type, taken as 2D` on
    handles `0x8`/`0xA`/`0xC`/`0xE` and 0 `type == 2` (`TextureBuffer`) bindings, collapsing bones to `(0,0,0)`.
    After the fix: 245 new `.res.json`, **38 `type == 2` (`TextureBuffer`) bindings**, **0 `has no type` notes** and
    0 `W_TEXEL` warnings.

### Verification in real Vulkan (GTX 1650, 1920x1080)

| Run | Frames | NVN calls | Distinct procs | SVCs | Errors | Result |
|---|---:|---:|---:|---:|---|---|
| `probe_skin` | 1800 | 22,318,080 | 165 | 1,784,028 | 0 | All 8 Yoshis and the Dream Stone visible and shaded |
| `probe_6a2` (clean profile) | 5800 | 86,967,296 | 165 | 4,839,020 | 0 | Mode -> Title -> cutscenes (Baby Bowser/Kamek) -> **Sunshine Station** -> **Rail-Yard Run** card; 3 `fs commit save` commits, `Slot00` 9,860 B |
| `reload_audio` (same profile) | 900 | 9,878,528 | 164 | 1,117,854 | 0 | `host save working copy: 1 files`, skips mode selection and opens the 3D title directly; WASAPI 48 kHz audio x2, **1,439,744 PCM samples**, 2 buffers (32 ms), 0 underruns, 0 stalls |
| `probe_stage1` (copy of the profile) | 2300 | 28,212,224 | 165 | 1,922,643 | 0 | 3D gameplay in **Rail-Yard Run**; inputs `LS=1,0`/`B`/`Y`/`A` move Yoshi, collect coins, lay an egg and climb platforms |

In every run: `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`, 27 threads,
0 IPC or `nn::fs` errors. The only non-blocking informational warning is: `nvn: SetDepthBounds ... depth-bounds test
not applied`.

### Regression suite and tests

- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` and `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: passed.
- `tests/xlate_smoke.py`: `spirv-val exit 0`.
- `yoshi_game.exe --selftest`: passed (0 failures).
- `yoshi_game.exe --probe-loader`: passed (0 failures, 146 overrides + 6 observers).

### Pending for Phase 6B

- Adapt Yoshi's own offsets inherited from the legacy target: `frame_rate.c`, `game_settings.c`, `game_state.c`,
  `debug_warp.c`, `gfx_res.c`, `vk_scene.c`, `recomp/patches.py`, `installer/game.json`.
- Measure real performance without captures/traces and evaluate `CRAFTED_BIND_INC`, GPL and long sessions.

## Phase 6B results (2026-12-24)

Objective: real performance, native PC resolution, `vk_scene.c` and frame pacing, only in `runtime/`. Everything stays
isolated under the `yoshi` profile (`CRAFTED_GAME_IS_YOSHI`) and `legacy` keeps its values.

### 1. Base measurement and current internal resolution

Session in **Rail-Yard Run** with a copy of the profile with `Slot00` (`profile_6a_s1`) and the input script
(`A` at presents 600, 800, 1000, 1200 and 1400; by present ~1700 Yoshi is controlled in the level), window and
swapchain **1920x1080**:

- Internal render target resolution (`CRAFTED_PASS_PROBE=1830-1831` + `CRAFTED_UB_DUMP`): the 3D scene (D32F depth and
  color) is **1584x892** (0.825 of 1920x1080), with chains at half (**792x446**) and quarter (**396x223**). The game's
  window images are 1920x1080 (`flags 0x9`, DISPLAY). The size is constant between the 3D title and Rail-Yard Run: it
  is the game's internal resolution, not an effect of `gfx_res.c` (`rs_out = 1`, `rs_scene = 1` in the base).
- Base performance (60 fps, `CRAFTED_TRACE=perf`): gameplay at **60.0 fps** (average interval 16.67 ms, max
  18.5-19.4 ms), **GPU 2.42-2.47 ms**, `bound: cpu`. The native rate in gameplay is 60 fps (window present interval
  1); on some screens the game sets interval 2 (30 fps, e.g. 3D title).
- With `CRAFTED_FPS_LIMIT=unlimited` (before touching `frame_rate.c`): **180-182 fps** (GPU 4.06 ms), but the game
  runs ~3 times faster: `UEngine` has `bUseFixedFrameRate = 0` and `bUseNewFrameRateCtrl = 1`
  (`FrameCtrlIdealFPS = 60`), which sets `FApp::DeltaTime = 1/60` every frame regardless of real time.
- `CRAFTED_BIND_INC=1` with `unlimited`: 178-184 fps (no significant change vs 180-182). GPL is already active by
  default on this GPU.

### 2. `runtime/vk_scene.c` for UE4 4.18.3

Real values measured by dumping the uniform buffers of game draws (`CRAFTED_PASS_PROBE=1830-1831` +
`CRAFTED_UB_DUMP`, and `CRAFTED_SCENE_PROBE=1` + `CRAFTED_TRACE=gfx`):

| Constant | the legacy UE4 build | Yoshi UE4 4.18.3 |
|---|---:|---:|
| `sizeof(FViewUniformShaderParameters)` (`CRAFTED_VIEW_UB_SIZE`) | 4704 | **2848** |
| `WorldToClip` (offset in floats) | 16 | **16** |
| `ViewToClip` (offset in floats) | 112 | **96** |

Evidence: the 2848-byte UB is identical (same SHA-256) across all passes and is bound in VS slot 0 and FS slot 0. In
the Rail-Yard Run dump, float 16 is `WorldToClip` (same 3x3 as float 0 = `TranslatedWorldToClip`, with translation
row `[14436, -1020, 10, 2131]`), float 96 is the `ViewToClip` projection (`[0][0]=1.99116`, `[1][1]=3.53985`,
`[2][3]=1`, `[3][2]=10` = near plane; its inverse `ClipToView` at 112). The probe finds real cameras in gameplay
(`ViewToClip[0][0]=1.9912 [1][1]=3.5398 near=10`) and in menus (e.g. `1.7321/3.0792` and `1.0000/1.7778`).

Changes:

- `runtime/game_profile.h`: new `CRAFTED_VIEW_UB_SIZE`, `CRAFTED_VIEW_WORLD_TO_CLIP` and
  `CRAFTED_VIEW_VIEW_TO_CLIP` per profile.
- `runtime/vk_scene.c`: uses those values; `vk_scene_view_ub_size()` exposes them; `_Static_assert` that the two
  matrices fit in the 128 floats read by `vk_scene_view` and in the UB; log with `CRAFTED_TRACE=gfx` when it finds
  the camera; `vk_scene_probe()` for `CRAFTED_SCENE_PROBE=1` mode.
- `runtime/vk_exec_draw.c`: `scene_draw` uses `vk_scene_view_ub_size()` instead of hardcoded `4704`, and
  `scene_find_view()` is factored out.

CraftedRecomp's `fsr`/`fsr3`/`dlss` still detect the legacy target's upscale draw by its shader hash (`UPSCALE_FS`);
Yoshi's is another one (`fs=78dfa451...`, 3-vertex pass 1584x892 -> 1920x1080), so the FSR 3.1/DLSS translator still
does not replace Yoshi's upscale. With the offsets fixed, the next step would be to add Yoshi's upscale shader hash.

### 3. `runtime/gfx_res.c`: native PC resolution

- `CRAFTED_SCENE_BASE` per profile: `1.0` in `legacy`, `1080 / 892 = 1.21076` in `yoshi`
  (`CRAFTED_SCENE_HEIGHT 892.0f`). `gfx_res_apply` multiplies `scene_scale()` (the `CRAFTED_SCENE_SCALE` percentage,
  50..120 %) by that factor.
- Effect in the same Rail-Yard Run session:
  - before: 3D at **1584x892** (scene targets), 792x446 at half, 396x223 at quarter;
  - after: 3D at **1918x1080** (and 959x540 at half) with `vk: render scale: game resolution x1, 3D x1.21076`;
  - at larger windows the proportion is kept: 3D follows the window height (1440p -> 2557x1440, 4K -> 3836x2160, by
    formula).
- Visual validation: capture at the same point in Rail-Yard Run (present 2000, same script) before and after, both
  1920x1080: mean luminance 148.24 -> 147.99; mean horizontal gradient (sharpness) 1.970 -> 2.083 (+5.7 %). Same
  scene, HUD, "1-1" sign, hearts and coins; no artifacts or validation errors.
- Cost: mean GPU 2.42-2.47 ms -> 3.45-3.59 ms at 60 fps; still 60.0 fps.
- `budget_ns()` (dynamic resolution) uses `game_native_hz()` (60 in Yoshi, 30 in the legacy target) instead of
  hardcoded 30.

### 4. `runtime/frame_rate.c` for UE4 4.18.3

Offsets in `main` (all verified at runtime in Rail-Yard Run, present 1860):

| Item | Value |
|---|---|
| GEngine | global `main+0x6036b38` -> slot `main+0x6916bc0` -> `UEngine*` |
| `UEngine::UpdateTimeAndHandleMaxTickRate` | `main+0x24b9d30` |
| `UEngine::bUseFixedFrameRate` | byte `+0x750`, bit `0x40` (native value: 0) |
| `UEngine::bSmoothFrameRate` | byte `+0x750`, bit `0x20` (native value: 1) |
| `UEngine::FixedFrameRate` | float `+0x754` = 60 |
| `UEngine::bUseNewFrameRateCtrl` | byte `+0x768`, bit `0x01` (native value: 1) |
| `UEngine::FrameCtrlIdealFPS` | float `+0x76c` = 60 |
| `UEngine::FrameCtrlAverageFrameTimeBlendRate` | float `+0x770` = 0.1 |
| `UEngine::FrameCtrlThresholdFPS60` / `FrameCtrlMinFPS60` | `+0x774` = 57 / `+0x778` = 30 |
| `UEngine::FrameCtrlThresholdFPS30` / `FrameCtrlMinFPS30` | `+0x77c` = 28.5 / `+0x780` = 20 |
| `FApp::FixedDeltaTime` | `main+0x5b6b228` (slot `main+0x6036bb8`) = 1/30 |
| `FApp::DeltaTime` | `main+0x5b6b230` (slot `main+0x6036c38`) = 1/60 (float) |
| `FApp::bIsBenchmarking` | `main+0x609e2a0` (slot `main+0x6036a38`) |
| `FApp::bUseFixedTimeStep` | `main+0x609e2a2` (slot `main+0x6036a40`) |

Implemented behavior:

- Limit <= 60 (including the default): nothing is touched; the game uses its native pacing (60 fps with interval 1,
  30 fps on screens with interval 2). The log prints no `frame rate:` line.
- Limit > 60 (or `display`/`unlimited`): on the first present it enables `bUseFixedFrameRate = 1`,
  `FixedFrameRate = limit` (`display` = monitor refresh, `unlimited` = 240) and turns off `bUseNewFrameRateCtrl`, so
  `UpdateTimeAndHandleMaxTickRate` sleeps until `1 / FixedFrameRate` and delivers `FApp::DeltaTime = 1 / FixedFrameRate`;
  `FApp::FixedDeltaTime` follows `DeltaTime`. It logs `frame rate: fixed rate at <N> fps at present <k>` and
  `frame rate: FApp::FixedDeltaTime was 0.0333333; it follows the frame time above 60 fps`.
- At 120 fps: the `perf` trace gives 118.5-120.1 fps in gameplay (GPU 3.87 ms), no errors. To verify it does not
  speed up the game, the same segment was run at 60 fps (input at presents 600..1400, capture at 2000) and at 120 fps
  (input doubled 1200..2800, capture at 4000): both captures show the same Rail-Yard Run state (same Yoshi position,
  "1-1" sign, heart row and coins).
- At `unlimited`: the engine asks for 240 fps and reaches ~180 fps (GPU 4.07 ms). In fixed-rate mode, if the machine
  cannot sustain the requested limit the game runs slower (DeltaTime = 1/limit), never faster. The default value
  remains the native 60 fps pacing.

### 5. `SetDepthBounds` notice

Yoshi calls `nvnCommandBufferSetDepthBounds` with `enable = 1`, `[0.02, 1]` (in UE4 reverse depth: culls the far-plane
area). The runtime logs it once and keeps drawing without the test:
`nvn: SetDepthBounds [0.02, 1]: depth-bounds test not applied (fragments outside the range are kept)`.

Supporting it is not trivial: it requires `VK_EXT_depth_bounds_test` and its feature in `vk_device.c`,
`VK_DYNAMIC_STATE_DEPTH_BOUNDS`, a new state in `VkPipeState` and in the pipeline key (`vk_pipeline.c`), a new
operation in the command stream (`nvn_obj.h`, `nvn_api_cmd.c`, `vk_exec.c`) and state flags in `VkExec`. It was
evaluated and **left as-is** in Phase 6B: no visual artifact from its absence was observed in the Rail-Yard Run
captures. Noted for later.

### 6. Validation battery for this phase

- **5/5** `--frames 300 --null-gfx`: exit 0 in 14 s each, `present 300 reached`, `unimplemented 0`, `validation
  errors 0`, `shader failures 0`, `draws skipped 0`, `boot: passed` (27 threads).
- **3/3** `--frames 300` real Vulkan (GTX 1650): exit 0 in 18-19 s, `present 300 reached`, 0 errors.
- **1x** `--frames 600` Vulkan with `--shot ..\game_files\shot_600.png`: exit 0 in 29 s, `present 600 reached`,
  `nvn calls 5273600`, 0 errors. The 1920x1080 capture shows the "Choose a play mode" screen ("Mellow Mode" /
  "Classic Mode") with crisp text and textures and no deswizzle artifacts.
- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` and `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: `nvn_tex_test: passed` (includes the sparse layout used by Yoshi).
- `tests/game_profile_c_test.py` (new): checks the C constants per profile (UB 2848/16/96 in Yoshi vs
  4704/16/112 in the legacy target, native 60/30 Hz, stack, scene factor 1080/892).
- `tests/xlate_smoke.py`: `spirv-val exit 0`.
- Other tests: `check_content_test.py`, `audit_exefs_test.py`, `game_profile_test.py`, `hostenv_test.py`,
  `extract_test.py` (12/12), `launcher/prefs_test.py`, all exit 0.
- `yoshi_game.exe --selftest`: `selftest: passed (0 failures)`; `--probe-loader`: `probe-loader: passed (0 failures)`.

### Pending for Phase 6C

- `recomp/patches.py`: Yoshi-specific patches if needed (the current one only has legacy target offsets and in
  `yoshi` the table is empty). Yoshi logic that counts frames instead of time will run faster above 60 fps.
- `runtime/game_settings.c`, `runtime/game_state.c`, `runtime/debug_warp.c`, `runtime/settings_page.c`: legacy target
  PC Settings button and Debug tab disabled in Yoshi.
- `installer/game.json` (launcher metadata still has the legacy target data).
- Real `SetDepthBounds` support (`VK_EXT_depth_bounds_test`).
- Yoshi upscale shader hash (`fs=78dfa451...` in the 3-vertex pass 1584x892 -> 1920x1080) so FSR 1, FSR 3.1 or DLSS
  replace its upscale draw.
- Review other UE4 4.18.3 performance parameters if stable >60 fps is wanted on all screens.

## Phase 6C results (2026-12-24)

### 1. FSR 1 / FSR 3.1 / upscaling in Yoshi

- **Yoshi upscale shader hash** (`gfx_shader_input_id`, 32 bytes):
  `78dfa451f1f5081b317234e27db262b03cd929d8b13d1c02552e6cc584365b96`.
  It is the fragment shader of the 3-vertex pass that samples the 3D image as a single texture (`nres=1`, `type=3` =
  2D, 64-byte FS UB) and writes it to the 1920x1080 window image. Registered in `runtime/vk_exec_draw.c`
  (`UPSCALE_FS_GAME` under `CRAFTED_GAME_IS_YOSHI`); the legacy target's stays the same.
- **Image rectangle inside the texture**: in Yoshi the 3D view (`1268x716` in game texels) is drawn in the top-left
  corner of a larger 3D buffer (`1584x892`). `scene_draw` notes the view size from `ViewSizeAndInvSize` (float offset
  472 of `FViewUniformShaderParameters`) with `vk_scene_note_view()`, and `upscale_draw` uses `vk_scene_view_rect()`
  instead of the legacy target's `c3` constants (which in Yoshi are `[1/1584, 1/892, 1, 0, 0.166, 1.5, 1.5, 0]`, not
  the image rectangle).
- **Native resolution**: `CRAFTED_SCENE_HEIGHT` goes from 892 (buffer size) to **716** (actual 3D view height):
  `CRAFTED_SCENE_BASE = 1080 / 716 = 1.50838`. At a 1920x1080 window the 3D buffer is 2389x1345 and the 3D view is
  **1913x1080**; at 1440p 2550x1440; at 4K 3825x2160.
- **Validation in Rail-Yard Run** (profile `profile_6a_s1`, input script `A` at 600/800/1000/1200/1400, capture at
  present 2000, 0 Vulkan validation errors in both):
  - `CRAFTED_UPSCALER=fsr` (default): `vk: FSR upscales the 3D picture 1912.63x1080 to 1920x1080 (sharpness 80)`,
    exit 0, `present 2000 reached (nvn calls 24409088, distinct procs 165, unimplemented 0, validation errors 0,
    shader failures 0, draws skipped 0)`. Full 1920x1080 capture (`shot_6c_villa_fsr1.png`, mean luma 147.86; mean
    horizontal gradient 2.535 vs 2.082 for the game's own upscale).
  - `CRAFTED_UPSCALER=fsr3`: `vk: FSR 3.1 upscales the 3D picture 1913x1080 to 1920x1080 (frame 10, near 10,
    fov 58.7 deg, jitter -0.250 0.167)`, then `fov 26.2` / `31.5` on other screens; exit 0, `present 2000 reached
    ... validation errors 0`. Full capture (`shot_6c_villa_fsr3.png`). This validates at runtime the `vk_scene.c`
    offsets from Phase 6B (`VIEW_UB_SIZE 2848`, `WorldToClip 16`, `ViewToClip 96`) with real FSR 3.1.
  - Previous capture (Phase 6B, game's own upscale, view 1535x867): `shot_6c_before_6b_villa.png`.

Benchmark in Rail-Yard Run (same profile and script, `PLUKOMP_TRACE=perf`):

| Configuration | 3D buffer / 3D view | Upscale | Gameplay fps | Mean GPU | Notes |
|---|---|---|---:|---:|---|
| Phase 6A (`15a993a`) | 1584x892 / 1268x716 | game | 60.0 | 2.42-2.47 ms | base |
| Phase 6B (`9e1b8aa`) | 1918x1080 / 1535x867 | game | 60.0 | 3.45-3.59 ms | 1% low 51.9 fps |
| Phase 6C | 2389x1345 / 1913x1080 | FSR 1 | 60.0 | 6.75-7.15 ms | 1% low 46.0 fps, `over 25 ms 6` |
| Phase 6C, `CRAFTED_FPS_LIMIT=120` | 2389x1345 / 1913x1080 | FSR 1 | ~110 | 7.36-7.46 ms | `fixed rate at 120 fps` |

At 60 fps the GPU is still well below 16.67 ms; at 120 fps the limit becomes the GPU (~7.4 ms).

### 2. Launcher metadata (`installer/game.json`)

- New `installer/game.yoshi.json`:
  `{"name": "Yoshi's Crafted World", "base_id": "01006000040C2000", "update_id": "01006000040C2800",
  "version": 65536, "display": "1.0.1", "romfs_bytes": 5626486892}`.
- `installer/make_release.py --game yoshi` packages that file as `versions/<version>/game.json`; with `legacy` (or
  without `--game`) it still uses `installer/game.json` unchanged. `installer/src/tasks.c` already reads `base_id`,
  `update_id`, `version`, `display` and `romfs_bytes` generically (the launcher's fixed text still says the legacy
  target).
- Tests added in `tests/game_profile_test.py` (per-profile metadata file selection and Yoshi/legacy target values).

### 3. PC Settings (`game_settings.c` / `game_state.c` / `settings_page.c`)

Not wired in Yoshi: the hooks are specific to the legacy target's UMG UI and there are no clean verifiable offsets in
Yoshi. Evidence on Yoshi's `main` (size `0x715b000`):

- `runtime/game_settings.c` checks `main+0x8218d6a` for `"MyPlayerController"` in UTF-16: that address falls outside
  Yoshi's image.
- Yoshi's `main` does not contain `"MyPlayerController"` in UTF-16 or the boot state string
  `"OnStart, OnFirstBoot, "` from `runtime/game_state.c`.
- `main+0x291a530` (`TITLE_OPEN`), `main+0x2d5f210` (`TEXT_SET`) and others fall in arbitrary code.
- Yoshi's UI uses UMG/Blueprint widgets (e.g. `PadButton_C`, `/Game/Blueprints/UI/Common/PadButton`), different from
  the `UOptionTitlePresenter` / `UPauseMenuPresenter` classes the legacy target's `game_settings.c` hooks.
- Wiring it would require: the objects/vtables of Yoshi's title and pause menus, the button list and its
  confirm/movement handlers, the widget/FText creation functions and the offsets of the boot sequence state object.
  Left for a dedicated phase.

At runtime the log stays:
`game: Yoshi's Crafted World: no game-specific hooks installed (the legacy boot sequence, Options and debug hooks
are off)`.

### 4. `SetDepthBounds`

Yoshi calls `nvnCommandBufferSetDepthBounds` once with `[0.02, 1]`; in Phase 6C the runtime logged it and did not
apply the test. It was implemented later in Phase 2B (`572e120`); see Release 0.2.0 below for the dynamic state and
validation results.

### 5. Phase 6C verification

- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` and `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: `nvn_tex_test: passed`.
- `tests/game_profile_c_test.py`: exit 0 (per-profile constants; updated `CRAFTED_SCENE_BASE = 1080/716`).
- `tests/game_profile_test.py`: exit 0 (includes `installer/game.yoshi.json` metadata).
- `tests/check_content_test.py`, `tests/audit_exefs_test.py`, `tests/hostenv_test.py`, `tests/extract_test.py`,
  `tests/launcher/prefs_test.py`, `tests/xlate_smoke.py`: exit 0.
- `yoshi_game.exe --selftest`: `selftest: passed (0 failures)`; `--probe-loader`: `probe-loader: passed (0 failures)`.
- Battery: **5/5** `--frames 300 --null-gfx` and **3/3** `--frames 300` real Vulkan, exit 0, `present 300 reached`,
  0 errors; **1x** `--frames 600` Vulkan with `--shot ..\game_files\shot_600.png`: exit 0, `present 600 reached`,
  0 errors, capture of "Choose a play mode" (bbox 1350x810 centered, same as without FSR).
- Captures: `shot_6c_before_6b_villa.png` (6B, view 1535x867), `shot_6c_villa_fsr1.png`,
  `shot_6c_villa_fsr3.png`.

## Phase 7 results (2026-12-24)

Objective: extended gameplay QA (pause, submenus, map return, re-entry, 60 vs 120 fps), validation of 1440p/4K with
FSR 1 and FSR 3.1, audit of the host overlay and the launcher for Yoshi (no visible CraftedRecomp branding or
legacy-target-only options) and release packaging with `installer/make_release.py --game yoshi`.

### 1. Extended gameplay QA (Vulkan GTX 1650, temporary profile with a copy of `Slot00`)

All runs ended with exit 0, `distinct procs 165`, `unimplemented 0`, `validation errors 0`, `shader failures 0` and
`draws skipped 0`:

| Run | Frames | NVN calls | Notes and evidence |
|---|---:|---:|---|
| `qa_60` (1080p FSR 1, 60 fps) | 4000 | 57,912,320 | Pause menu (`PLUS`), dialog `"Do you want to leave the level and return to the map?"`, pause background upscaled at half resolution (`959.33x543.017 -> 1920x1080`), **Controls settings** submenu (Buttons / Throw type / Rumble); GPU `6.05-6.09 ms`, `60.0 fps` in gameplay/pause, WASAPI 48 kHz audio without underruns or stalls |
| `qa_120` (1080p FSR 1, limit 120) | 4100 | 51,864,576 | `fixed rate at 120 fps at present 3`, `FApp::FixedDeltaTime` follows `DeltaTime`; real-time 1:1 timing (at frame 3400 = 1700x2 the level starts, at 3550 walks, at 4000 pauses with 6 coins and 10/20 hearts); GPU `6.59 ms` in pause/loading |
| `qa_map_reenter` (1080p FSR 1, 60 fps) | 3600 | 47,986,688 | Pause -> **Return to map -> Yes** -> **Sunshine Station** (`Rail-Yard Run 0/8`) -> cardboard curtain -> re-entry to *Rail-Yard Run* with moving train; GPU `6.06 ms`, `Slot00` updated and backed up (`9,860 B`) |

No new unimplemented `nn::` services, `fs commit save` errors or timers accelerated to double at 120 fps were
detected within the tested stretch of *Rail-Yard Run*. It remains pending to test full completion of long levels at
120 fps to rule out frame-dependent logic beyond the start.

### 2. High resolutions (1440p / 4K), FSR 1 / FSR 3.1 and 21:9 aspect

All with exit 0, `distinct procs 165`, `unimplemented 0`, `validation errors 0`, `shader failures 0` and
`draws skipped 0` (captures `shot_2000.png` inspected at actual size):

| Run | Resolution | Upscaler | Scale (`game` / `3D`) | 3D view -> output | FPS / frame avg (GTX 1650) | VRAM |
|---|---|---|---|---|---|---|
| `res_1440_fsr1` | 2560x1440 | FSR 1 | `x1.33333` / `x1.50838` | `2550.17x1440 -> 2560x1440` | `59.8 fps` (`16.73 ms`) | ~1.8 GiB |
| `res_1440_fsr3` | 2560x1440 | FSR 3.1 | `x1.33333` / `x1.50838` | `2550x1440 -> 2560x1440` | `51.6 fps` (`19.40 ms`, GPU bound) | `2167 / 3515 MiB` |
| `res_4k_fsr1` | 3840x2160 | FSR 1 | `x2` / `x1.50838` | `3825.25x2160 -> 3840x2160` | `31.5 fps` (`31.70 ms`, GPU bound) | `2812 / 3300 MiB` |
| `res_4k_fsr3_ok` | 3840x2160 | FSR 3.1 | `x2` / `x1.50838` | `3825x2160 -> 3840x2160` | `13.5 fps` (`74.16 ms`, GPU/VRAM bound) | `2885 / 3097 MiB` |

- **21:9 status**: disabled in Yoshi (16:9 only). `runtime/gfx_res.c` keeps `rt_game_width`, `rt_canvas_slot_widen`,
  `rt_view_aspect_bits` and `rt_view_fov_bits` as no-ops in the old profile (no Yoshi-specific `r.SetRes`/projection
  patches in `recomp/patches.py`), and `runtime/vk_scene.c:174` filters `shape < 1.70 || shape > 1.86`.
- Only minor visual detail observed at `1440p FSR 3.1`: slight temporal shimmer at the Yoshi/Shy Guy contact. In
  `4K FSR 3.1`, 4 textures were freed under VRAM pressure on the 4 GiB GTX 1650.

### 3. Host overlay and launcher for Yoshi (no visible CraftedRecomp branding)

Changes isolated in the `yoshi` profile (before removing the legacy profile in `CraftedRecomp`):

- `runtime/debug_warp.c`: `debug_menu_on()` returns `0` in Yoshi and hides `g_on`; the `Debug` tab and the `DEBUG`
  badge no longer appear even with `debug_menu = 1` in `settings.ini`.
- `runtime/settings_schema.c`:
  - `language_choices[]` with the **14 real languages from NACP `0x7bff`** (`ru` / `"Russian"`, no `pt-BR`).
  - Hides `CRAFTED_GAME_ASPECT` and `game_aspect_choices[]` in Yoshi.
  - Help text for `CRAFTED_FPS_LIMIT` corrected to `"Above 60 FPS is experimental..."` (and in Spanish in
    `runtime/menu_locale.h`, which also adds the Russian label).
  - `"CraftedRecomp"` tab renamed to `"General"` and `NEXT_START` changed to
    `" Applies the next time you start the game."`.
- `runtime/cfg_defaults.h`: `CRAFTED_FPS_LIMIT` defaults to `"60"` in Yoshi (`"30"` in the legacy target).
- `runtime/menu.c`: header `"Yoshi"` and note `"Yoshi's Crafted World"` instead of `"CraftedRecomp"` and
  `"Also in Options > PC Settings"`.
- `runtime/gfx_window_sdl.c`: window title `"Yoshi's Crafted World"` and `SDL_HINT_APP_ID = "yoshi"`.
- `installer/build_launcher.py`: new `--game` that defines `-DCRAFTED_GAME_<GAME>` (default `legacy`).
- `installer/src/main.c`, `installer/src/tasks.c`, `installer/src/util.c`, `installer/src/prefs.c`:
  - Launcher logo `"Yoshi"` / `"Crafted World, PC port"`; window title and dialogs `"Yoshi's Crafted World"`; no
    `"CraftedRecomp"` in visible texts, errors or path warnings (`C:\Yoshi`).
  - `Update 1.0.1` in `Game files` and `--preview-install`; `SAFE[]` uses `60` FPS in Yoshi; sidebar footer in 3
    lines and shortened home subtitle to avoid any clipping.
  - `prefs.c` removes the suffix `" Applies the next time you start the game."` in the launcher view.

Verified visually with `ov_test` (2200 f, `debug_menu = 1`, 0 errors) and with fresh captures of the packaged launcher
(`launcher_home.png`, `launcher_disp.png` showing `Frame limit: 60 FPS` and `General`, `launcher_files.png` showing
`Update 1.0.1`).

### 4. Release packaging (`installer/make_release.py --game yoshi`)

Generated in `%TEMP%\yoshi_7\release_out` with a mock toolchain (without dirtying the repo):

- `CraftedRecomp-0.4.0-windows-x64.zip` (`5.5 MiB`, SHA-256
  `3c5b9e8d5d6d0b8faae1e0ebe1fa3517167cc7d6d2525d47e200448989c8ff4f`), 290 entries: `CraftedRecomp.exe`, `SDL3.dll`,
  `libiconv-2.dll`, `README.txt`, `versions/0.4.0/game.json` (Yoshi metadata `01006000040C2000` /
  `01006000040C2800` v65536), `toolchain.json`, `xlate/CraftedRecomp_xlate.exe` + `.id`, `runtime/`, `recomp/` and
  `tools/`.
- The binary extracted from the zip boots and renders `Home`, `Settings` (`60 FPS`, `General`) and `Game files`
  (`Update 1.0.1`) without errors.
- Note: internal file/packaging names (`CraftedRecomp.exe`, `CraftedRecomp-0.4.0-windows-x64.zip`, `CRAFTED_*`
  variables) and `installer/README.md` (`README.txt` inside the zip, which still mentions *the legacy target* 2.0.0)
  are kept to avoid breaking the `legacy` profile.

### 5. Known pending items outside Phase 7

- `recomp/patches.py` for possible per-frame timers in long levels >60 fps and for 21:9 aspect ratio.
- Yoshi's own Blueprint UI offsets if integrating `PC Settings` into the game menu in the future.

## Optimization pass results in `runtime/` (2026-12-24)

Deterministic benchmark (temporary copy of `Slot00`, `2400` frames in *Rail-Yard Run* with `bench_input.txt`,
GTX 1650, `FSR 1`, `sharpness 100`, warm `pipeline-cache.bin`):

### Measured causes

1. **`mem: mirror` (`5.33-5.62 MiB/frame`, `30-32` ranges/frame, `tracking cpu 0.89-0.96 ms/frame`)**: most of the
   `MiB/frame` corresponds to pages written by CPU (`5.21-5.40 MiB/f`) and snapshots of shader merge
   (`4.77-4.88 MiB/f`). **`70-81%` of tracking CPU** went to `pre-snap` (`0.62-0.99 ms/f`) because
   `mirror_gap = 2` merged separate 2 MiB regions up to 4 MiB, querying empty virtual pages
   (`105-114 MiB/f` in `31-32` `GetWriteWatch` calls).
2. **`vk_deswizzle` (`~521-656 MiB` in 1800-2400 frames)**: real uploads by streaming at zone entry. Validated
   with `CRAFTED_DESWIZZLE=check`: **`9,216` regions compared, `0 differ`**.
3. **Spikes of `250-2612 ms` and `gpl: 0 fast links`**: occurred on new loading frames when `pipeline-cache.bin`
   did not yet have the pipeline (`pipeline build 843-847 ms` with `CRAFTED_PIPE_WAIT=draw`). In a separate run
   `CRAFTED_GPL_DRAW_BUILD=0` was ruled out because it regressed to `37.8 fps` / `7.6 fps` 1% low and `188` frames
   >50 ms.

### Changes applied (`runtime/vk_memory.c`)

- **`mirror_gap = 0` by default** (was `2`): queries only active regions with mirrors in `vk_mem_mirror_begin()`.
- **Coalescing of contiguous dirty pages (4 KiB)** in `mirror_sync()`: groups contiguous runs before calling
  `range_add()`.

### Before vs After comparison (`yoshi_game.exe` in `Yoshi-PC\game\`)

| Metric | Base `60 fps` | Opt `60 fps` | Base `unlimited` | Opt `unlimited` |
|---|---:|---:|---:|---:|
| Mean FPS (window) | 46.4 fps (exit) | **51.2 fps** (exit, +10.3%) | 39.0 fps (60s) | **60.8 fps** (40.8s, +55.9%) |
| 1% low | 8.9 fps (60s) | 8.3 fps (60s) / 33.9 (exit) | 9.4 fps | **12.3 fps** (+30.9%) |
| Frames >25 ms / >50 ms / >100 ms | 533 / 74 / 25 | 612 / **67** / **23** | 441 / 71 / 29 | **105** / **46** / **21** |
| `tracking cpu` (frame 1800) | 0.955 ms/f | **0.845 ms/f** (-11.5%) | 0.888 ms/f | **0.842 ms/f** (-5.2%) |
| `pre-snap` CPU (frame 1800) | 0.711 ms/f | **0.601 ms/f** (-15.5%) | 0.617 ms/f | **0.600 ms/f** (-2.8%) |
| `pre-snap` queries / MiB | 32.4 / 113.9 MiB | 33.0 / 110.9 MiB | 31.3 / 105.1 MiB | **23.2** / **91.6 MiB** (-25.9%) |
| `stay imported: budget` | 3 (4.5 MiB) | **0 (0.0 MiB)** | 4 (16.2 MiB) | **0 (0.0 MiB)** |
| `validation` / `shaders` / `skipped` | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |

### Verification

- `ninja` (`build/01006000040C2800-v65536`): `EXIT:0`, 0 warnings.
- `yoshi_game.exe --selftest`: `passed (0 failures)`.
- `yoshi_game.exe --probe-loader`: `passed (0 failures)`.
- `CRAFTED_DESWIZZLE=check`: `9,216` regions compared, `0 differ`.
- Visual capture verified with no frozen textures or artifacts.
- Deployed to `Yoshi-PC\game\yoshi_game.exe`.

## Comprehensive optimization pass results (Phases A, B and C, 2026-12-24)

Starting base: `631a567` (after `mirror_gap=0` and coalescing in `mirror_sync()`).

### Key finding about `--shot` and base metrics

- Confirmed in `runtime/boot.c:298`: `if (!cfg->shot) vk_pipeline_async_enable();`. Passing `--shot` disabled
  asynchronous pipeline compilation, causing the previous spikes of `687-847 ms` in `pipeline build` and
  `gpl: 0 fast links` (also `SHOT=bench_end` introduced a `~1.2 s` readback).
- Therefore, all benchmark runs in this pass use `bench_input_noshot.txt` **without `--shot`** and with warm
  `pipeline-cache.bin` (2400 frames in *Rail-Yard Run*, temporary copy of `Slot00`, GTX 1650, FSR 1).
- `yoshi_game.exe` records mean FPS, `1% low`, count of frames `>25 / >50 / >100 ms` and the 5 worst frames; it does
  not report `0.1% low`.
- With `CRAFTED_TRACE=perf` it was confirmed that **100% of texture uploads are deswizzled on the GPU** (0 CPU
  deswizzles in 2400 frames) and that `vk_staging()` already uses `HOST_ACCESS_RANDOM_BIT` (`HOST_CACHED`). There
  were also no `FPCR.RMode` changes in any run.

### Comparison table A0 -> Phase A (`5c173e5`) -> Phase B (`3d443e4`)

| Metric (2404 f, no `--shot`) | A0 `60 fps` | Phase A `60 fps` | Phase B `60 fps` | A0 `unlimited` | Phase A `unlimited` | Phase B `unlimited` |
|---|---:|---:|---:|---:|---:|---:|
| Total time (s) | 58.8 | 59.7 | 59.9 | 34.2 | 36.1 | 35.1 |
| Mean FPS | 41.0 | 40.3 | 40.2 | 70.5 | 66.7 | 68.6 |
| 1% low (fps) | 13.7 | 13.2 | 11.5 | 14.9 | 13.7 | **15.0** |
| 0.1% low | n/a | n/a | n/a | n/a | n/a | n/a |
| Frames >25 / >50 / >100 ms | 541 / 45 / 17 | **538** / 49 / 18 | 544 / 53 / 20 | 72 / 36 / 17 | 93 / 41 / 18 | 78 / **34** / **16** |
| `tracking cpu` f1800 (ms/f) | 0.680 | 0.801 | 0.886 | 0.881 | 0.835 | **0.805** |
| `pre-snap` f1800 (ms/f) | 0.471 | 0.595 | 0.653 | 0.641 | 0.605 | **0.548** |
| `pre-snap` queries (MiB) | 31.1 (98.0) | 35.9 (114.0) | 39.0 (113.6) | 29.7 (112.8) | 27.5 (**93.4**) | **22.5** (101.1) |
| `replay` max (ms) | 152.0 | 152.6 | 158.4 | 169.4 | 203.2 | 170.2 |
| `pipeline build` max (ms) | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| `gpl: fast links` | 0 | 0 | 0 | 0 | 0 | 0 |
| `yoshi_game.exe` (bytes / MiB) | 228,868,608 / 218.27 | 228,876,288 / 218.27 | **202,552,320 / 193.17** | same | same | same |

Note: in `a13_unlim.log` (Phase A before the frame 4 noise in `fa_unlim`: `4686.5 ms` vs `2764.0 ms`), `unlimited`
marked **71.2 fps** in `33.8 s` (`replay max 162.6 ms`, `>25/50/100 ms: 85/38/18`), and in `a13_perf_diag.log` the
steady state f2280 rose to **124.1 fps** (`replay avg 4.45 ms`) vs `118.6 fps` (`4.91 ms`) in A0. In Phase B the
binary shrank **-25.10 MiB (-11.5%)** and `unlimited` improved 1% low (`15.0 fps`), frames `>50/>100 ms` (`34/16`),
`tracking cpu` (`0.805 ms/f`) and `pre-snap` (`0.548 ms/f`, `22.5` queries).

### Changes kept vs discarded

- **Kept in Phase A (`5c173e5`)**:
  - `runtime/vk_memory.c`: double-buffered `vk_guest_written` queue (`gw_buf[2]`, `gw_lock`, `gw_drain_locked()`).
    Measured `a11_unlim`: `71.2 fps` (`33.8 s`), `tracking cpu 0.835 ms/f`, worst frame 4 `4429.1 -> 2742.7 ms`.
  - `runtime/vk_exec.h`, `vk_exec.c`, `vk_exec_draw.c`: early-out of `feedback_prepare()`, separate `ftex_serial`
    for `NVN_STAGE_FS`, `c0_info()` skips `ubo`/`dim` in graphics draws, `vk_exec_pass_begin()` only if `!ex->in_pass`
    and `__builtin_prefetch` in `walk()`. Measured `a12_unlim`: `70.9 fps` (`34.0 s`), `>100 ms: 17 -> 15`.
  - `runtime/vk_exec_draw.c`, `cfg_defaults.h`: `CRAFTED_BIND_INC=1` by default with `float scale` in `BiMeta` and up
    to 2 support buffers. Verified with `CRAFTED_BIND_INC=check`: **`0 mismatches`** in 2400 f (pipe state
    `48.5-58.9%`, vb `23.9-42.6%`); `a13_unlim`: `71.2 fps` (`33.8 s`), `>25 ms: 93 -> 85`.
  - `runtime/input.c`: non-blocking asynchronous `rumble_thread` (`rumble_io_lock`, `atexit`).
- **Kept in Phase B (`3d443e4`)**:
  - `runtime/cpu.h`, `runtime/simd_fp.h`, `recomp/layout.py`, `recomp/gen.py`: `--fpnative` flag (native IEEE-754
    x86-64 without software `FOKT`/`redo` checks on pure operations, mapping `FPCR.RMode` -> `MXCSR.RC` with `RP`/`RM`
    swapped). Unit test `fpnative_test.c`: `0 failures` in both modes (`-Wall -Werror`). Full regeneration
    (`369/369` chunks, `520 s`, `0 unsupported`) and build (`438/438`, `11m16s`, `0 warnings`, `-25.10 MiB` in exe).
  - `tools/build_game.py`: flags `--arch` (default `x86-64-v3`), `--lto` (`off`/`thin`, default `off`), `--pgo-gen`
    and `--pgo-use`.
- **Discarded / not applied**:
  - `CRAFTED_GPL_DRAW_BUILD=0` (previous pass): regressed to `37.8 fps` / `7.6 fps` 1% low / `188` frames >50 ms.
  - `CRAFTED_REPLAY_WORKERS=2`: regressed `71.2 -> 66.6 fps`, `33.8 -> 36.2 s`, `>25 ms: 85 -> 96`, `replay max: 162.6 -> 188.3 ms`.
  - `TEX_ASYNC` (CPU deswizzle on threads): unnecessary because 100% of deswizzle happens on GPU (`0` CPU
    deswizzles).
  - `--lto thin` by default: runtime-only smoke test passed in `17 s`, but it is left optional (`--lto off` by
    default) to keep local builds fast and with lower RAM usage.

### Phase C: pre-warmer, regression, deployment and release

- **Pre-warmer**: `runtime/vk_pipeline.c` already precompiles the `644-645` pipelines automatically in ~2.0-2.2 s on
  12 threads using `pipeline-keys.bin` + `pipeline-cache.bin`; no additional launcher changes required.
- **Final regression on `Yoshi-PC\game\yoshi_game.exe` (`193.17 MiB`, `--fpnative`)**:
  - `--selftest`: `passed (0 failures)`; `--probe-loader`: `passed (0 failures)`.
  - `CRAFTED_DESWIZZLE=check` (1600 f): **`11,264` regions compared, `0 differ`**, `0` Vulkan/shader/skipped errors.
  - Vulkan 600 f (`task-506`): `EXIT600:0`, `present 600 reached` (`nvn calls 6744064`, `distinct procs 165`,
    `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`).
  - Vulkan 2400 f (`fb_60`, `fb_unlim`): `0` errors, `0` `fpcr`/`rmode` warnings; visual capture `shots_fb\final.png`
    identical in physics/scene to `shots_fa\final.png`.
  - Blood suite (`blood.exe test`, `task-505` with MSVC `vcvars64.bat`): **`25/25 passed`**, `0 failed`, `0 skipped`,
    `0 refused`.
  - Python suite (`.venv\Scripts\python.exe`): `nvn_tex_test.py`, `game_profile_test.py`,
    `game_profile_c_test.py`, `xlate_smoke.py` (`spirv-val exit 0`) all `RC:0`. `tools/check_content.py` only failed
    because of the local untracked `installer\assets\logo.png` (`3047 KiB` > `1024 KiB`); 0 failures in versioned
    files.
- **Release `github-release\` updated** (toolchain zip reused unchanged):
  - `CraftedRecomp-0.1.0-windows-x64.zip`: `5,651,455 B` (`5.4 MiB`), SHA-256
    `cd38cc3f111dbed6155a37fd73714e81b7dfe4d06cd6605ea78846153fa370a0`.
  - `CraftedRecomp-toolchain-f22d119354ffc45c-windows-x64.zip`: `190,528,271 B` (`181.7 MiB`, unchanged), SHA-256
    `58cc23bcfe8590c9f485e796698d9ba6e58e924a582158fc83869090d04b07a`.
  - `release.json` and `SHA256SUMS` updated.

## Bokeh DoF fix in the shader translator (2026-12-25)

### Symptom and root cause

- In scenes with depth of field (UE4 4.18 Bokeh DoF), characters and focused edges showed a blurry colored halo
  toward the dark background while uniform out-of-focus areas (nearby clouds and distant background) stayed sharp
  inside.
- In the adaptive scatter Bokeh DoF vertex shader (`shader-cache/in/27c446e6319b76bc...in`, previously cached as
  `74106071...spv`), `Optimizer.cs` propagated and removed the `QuadSize = (0, 0)` copies from the `SubQuadIndex != 0`
  sub-quads directly into the blend block's `PhiNode`s, leaving a block containing only `Branch Merge`.
- `BranchElimination.cs` in `tools/vendor/ryujinx` removed the conditional branch to `Merge` without checking whether
  the target block had a `PhiNode`. When lowering the phis in `PhiFunctions.Remove()`, the taken branch fell on the
  `0.0` copy and zeroed `QuadSize` in sub-quad 0 of every uniform `2x2` block out of focus; only high-contrast
  silhouettes (`bAdaptiveSplit == true`) kept emitting bokeh quads without the background darkening weight.

### Fix and verification

- Patch `tools/xlate/patches/0020-keep-phi-branches.patch`: adds `HasPhi(BasicBlock target)` in
  `BranchElimination.cs` to prevent removing conditional branches whose target contains a `PhiNode` (skipping
  preceding `Instruction.Comment`).
- Translator rebuilt with new identity `1a4f2a1cdc496d06` (`CraftedRecomp_xlate.exe`, `SHA-256`
  `8A2929C927BD58C231573CA054D98A3420FBF7A42C82A5BDA79E9566BEDF82C2`).
- Audit over the 637 cached `.in`: `637/637` translated without failures, `TOTAL_REAL_DROPS=0` (`27c446e6319b76bc`
  goes from 29 to 30 `OpBranchConditional` with the `SubQuadIndex != 0` guard), and `spirv-val --target-env vulkan1.3`
  with `0` errors on the 17 shaders reviewed.
- Deployed in `Yoshi-PC\game\` (invalidating only `*.spv`, `*.res.json` and `pipeline-cache.bin`, preserving `in\`,
  `*.use`, `Slot00` and `settings.ini`).
- Vulkan verification (`4610` frames, `CRAFTED_SCENE_SCALE=80`, `CRAFTED_UPSCALER=fsr`): `0` validation errors,
  `0` shader failures, `0` `draws skipped`, `637` `.spv` regenerated. Visual comparison at frames `1700`, `3000`
  and `4600`: smooth, faithful Bokeh DoF in foreground and background, without artificial edge halos.

## Deep FPS and 1% low optimization pass (2026-12-25)

### Phase 1: diagnostic findings (temporary instrumentation, removed)

Measurements over 2,408 frames (2,404 presents) in Rail-Yard Run (1080p FSR 1, sharpness 80, warm `pipeline-cache.bin`,
no `--shot`) with temporary `F1-*` instrumentation; the instrumentation was removed before any commit.

- **Steady state (frames 1800..2400, unlimited)**: wall `9.360 ms/frame` (`106.8 fps`); process CPU `27.917 ms/frame`
  (user `22.031`, kernel `5.885`); guest `24.245 ms/frame` across 23 threads; host `3.672 ms/frame` across 43 threads.
  Per frame on the replay path: `exec` `3.877 ms` (`walk` `3.296`, mirror begin `0.402`, mirror sync `0.210` in 56.5
  calls, uniform snapshot `0.138`, queue submit `0.469` in 4.7 calls); `78,689` indirect dispatches and `9,199` host
  calls (9,180 NVN). `tracking cpu` was `0.605-0.647 ms/frame` (`pre-snap` `0.394-0.432`, syncs `0.211-0.215`).
- **Worst frames over 100 ms**: frame 4 startup `2.47 s`; frame 126 `1.49 s` (RomFS `226.5 ms`/208.2 MiB, 14,732 host
  calls `318 ms`); frame 766 `714 ms` (pool init `99.0 ms`/21 pools, texture image `11.0 ms`/852, deswizzle `32.7 ms`/
  839, replay walk `152.8 ms`, 522,623 host calls `340 ms`); frame 1608 `691 ms` (pool init `75.7 ms`/11 pools, replay
  walk `54.2 ms`, 132,094 host calls `191 ms`); frame 775 `421 ms` (pool init `130.4 ms`/25 pools). Pool init cost is
  external host-pointer import: `mem_thaw` `0.00 ms`, `vkGetMemoryHostPointerPropertiesEXT` occasionally 5-11 ms and
  `vkAllocateMemory` about 0.3-0.5 ms/MiB (16 MiB pool 6.8-7.4 ms, 32 MiB 10.6-11.0 ms).
- **Mirror merges**: `4.863 MiB/frame` in 4-5 dispatches from 10 storage-texel snapshots in the fragment stage (handles
  `0x48`, `0x4a`, `0x4c`; programs `40682`, `40683`, `2324`, `215`): `3840 KiB + 960 KiB + 120 KiB + 60 KiB + 114 KiB`.
  At frame 2100 the mirror vs snapshot diff was `0` changed 32-bit words in all 6 checked ranges (0.0%); CPU merge cost
  is only `0.027 ms/frame`, so no semantic shortcut was taken.
- **GPU passes**: at frame 2100 (unlimited) the two `2389x1345` passes (viewport `1913x1080`, full-buffer scissor) took
  `605.6 us` (57 draws) and `13.9 us` (11 draws), plus about `90 us` for the `1024x512`..`2x1` mip chain; total render
  passes `715.3 us` (`266 us` at 60 fps). The 35.7% buffer area outside the viewport is unused, but passes are only
  about `0.6 ms` of the `6.9-7.9 ms` measured GPU average; FSR 1 accounts for about `1.1-1.2 ms` (bilinear game upscale
  `gpu avg 5.72-6.07 ms` vs FSR 1 `6.88-7.26 ms`), RCAS about `0.5 ms` (sharpness 0: `6.37-6.70 ms`). Clamping render
  area was therefore not worth the risk.
- **Replay draw breakdown**: draws/dispatches 68-70% of `walk` (`~30k cycles/op`, 142-231 draws/frame), target/barrier/
  clear 16-18% (`~11-13k cycles/op`), binds 10-12%, transfers 1-3%. Inside draw preparation: `bind_resources` 35%
  (descriptor loop 53-57%, set commands 35-38%, support 4%), shader/pass/feedback 28%, pipeline bind + dynamic state
  14.5%, feedback/vertex/occlusion 7%, scene/fixed/stats 6%, `vkCmdDraw*` 3.7%, pipeline lookup 3.5%.

### Phases 2 and 3: runtime and recompiler codegen

- Runtime candidates from the Phase 1 hotspots (mirror snapshot merge, pre-snap queries, descriptor loop, barrier
  count, render-area clamp, `rt_dispatch` cache, SIMD helpers) were profiled or prototyped; none beat the existing
  tuned paths and run-to-run variance (about 1-2%) enough to keep, so no runtime source change was committed.
  `simd_fp.h` already takes the `RT_FPNATIVE` fast path skipping FOKT checks for plain arithmetic, and `--fpnative`
  was already enabled by default.
- Recompiled guest CPU averaged 24.2 ms/frame across 23 threads, but Phase 1 did not isolate a codegen bottleneck;
  `recomp/gen.py --fpnative` regeneration (369 chunks plus an 11+ minute full build) was not justified and was skipped.

### Phase 4: PGO (kept)

- `tools/build_game.py --pgo-gen` now adds `-DCRAFTED_PGO_GEN` to the runtime flags so `plat_exit` calls
  `__llvm_profile_dump()` before `ExitProcess` (commit `172db79`); without the define compiler-rt's atexit handler is
  never run and no `.profraw` is written.
- Profile collected over 2,404 frames covering title, menus, world map, Rail-Yard Run gameplay and pause
  (`LLVM_PROFILE_FILE`), merged with `llvm-profdata merge` (136.2 MiB), then full build with `--pgo-use` (16m35s).
  `--lto thin` stayed off (optional): a full ThinLTO link of about one million lines of generated C was not evaluated
  after the runtime-only smoke, to avoid an unverified long link.
- **Baseline vs PGO** (same 2,404-frame runs, 1080p FSR 1, warm `pipeline-cache.bin`, no `--shot`; two runs each):

| Metric (unlimited) | Baseline `b61b6c0` (run 1 / run 2) | PGO `--pgo-use` (run 1 / run 2) |
| :--- | :---: | :---: |
| Total time / mean FPS | `35.8 s` / `67.5 fps`; `35.1 s` / `68.8 fps` | `34.3 s` / `70.4 fps`; `34.1 s` / `70.9 fps` |
| 1% low | `13.7 fps`; `14.8 fps` | `13.7 fps`; `14.7 fps` |
| Frames `>25 / >50 / >100 ms` | `95/38/17`; `97/40/18` | `86/42/19`; `96/42/18` |
| Steady f1800 interval / replay | `8.68 ms (115.2 fps)` / `3.03 ms`; `8.20 ms (121.9 fps)` / `3.03 ms` | `7.45 ms (134.3 fps)` / `2.93 ms`; `7.37 ms (135.7 fps)` / `2.72 ms` |
| Steady f2400 interval / replay | `9.05 ms (110.5 fps)` / `4.55 ms`; `8.68 ms (115.3 fps)` / `4.80 ms` | `7.82 ms (127.9 fps)` / `3.82 ms`; `9.42 ms (106.2 fps)` / `5.70 ms` |
| GPU avg f1800 / f2400 | `7.23 / 7.53 ms`; `6.88 / 7.26 ms` | `6.16 / 6.57 ms`; `6.16 / 7.03 ms` |
| `tracking cpu` f1800 / f2400 | `0.687 / 0.618 ms`; `0.667 / 0.581 ms` | `0.759 / 0.591 ms`; `0.627 / 0.932 ms` |
| Worst-frame replay max | `154.0 ms` (f766); `154.2 ms` (f782) | `152.1 ms` (f796); `60.8 ms` (f1624) |
| `yoshi_game.exe` | `193.17 MiB` (`202,552,320 B`) | `192.41 MiB` (`201,755,648 B`) |

- At capped 60 fps with `CRAFTED_VK_PRESENT=fifo` both builds stay at `60.0 fps` in gameplay; PGO shows no material
  change there (CPU headroom), as expected. PGO's measured win is on the CPU/uncapped path.

### Phase 5: deployment, validation and release

- Deployed `build\pgo_use\yoshi_game.exe` to `Yoshi-PC\game\yoshi_game.exe` (`201,755,648 B`, SHA-256
  `d5985d1c5660b3ca38293b3d6b0bdf5ac2f5ec92ac2abeb4ebc7596258d30c15`); `Slot00`, `settings.ini`, profile and launcher
  were not touched.
- Verification on the deployed build: `--selftest` and `--probe-loader` passed `0 failures`; Vulkan 600 frames `0`
  validation/shader errors, `0` unimplemented, `0` draws skipped; `CRAFTED_DESWIZZLE=check` 1,600 frames `0 differ`;
  `CRAFTED_BIND_INC=check` 2,404 frames `0 mismatches`; visual capture at frame 1000 `1920x1080` clean; applicable
  Python tests (`check_content.py`, `audit_exefs_test.py`, `check_content_test.py`, `extract_test.py`,
  `game_profile_test.py`, `game_profile_c_test.py`, `hostenv_test.py`, `nvn_tex_test.py`, `xlate_smoke.py`) exit 0
  (the Linux-only `linux_toolchain_smoke.py` requires a Linux toolchain and `settings_test.py` cannot spawn ninja from a
  repo path with spaces); Blood `blood.exe test` `25/25 passed`, `0 failed`, `0 skipped`, `0 refused`.
- Release assets: `v0.1.0` already published is left untouched and immutable (`CraftedRecomp-0.1.0-windows-x64.zip`
  `7,258,324 B`, SHA-256 `27b0d39132924e983472d64a2bb75fbd981190acae088652245d30c920437c1f`; `docs/releases/0.1.0.md`
  restored to those published checksums). Patch release `v0.1.1` adds the PGO fix, rebuilt launcher `0.1.1` and
  updated docs: `CraftedRecomp-0.1.1-windows-x64.zip` (`7,258,369 B` / `6.9 MiB`, SHA-256
  `4afc3f15ad0190ce37272c3fd9eea7c2fdb6b1a480bc4f0c8de796df75bc7cf5`), `release.json` and `SHA256SUMS`; the unchanged
  toolchain zip (`190,528,271 B`, SHA-256 `58cc23bcfe8590c9f6485e796698d9ba6e58e924a582158fc83869090d04b07a`) is
  attached to `v0.1.1` as well because the launcher resolves `releases/tags/v<version>`.
- Launcher release `v0.1.2`: adds the quiet background update check at startup (errors offline/API only go to
  `logs/launcher.log`), `Update Available` / `Install Update` state, and in-place launcher updates before the first
  install as well as full in-place updates for installed games (`d889197`). Artifacts: `CraftedRecomp-0.1.2-windows-x64.zip`
  (`7,170,235 B` / `6.8 MiB`, SHA-256 `47ba52c7298b8d350fc5580f3257f5c1da416bf70099068cca016f7275a3ce6b`),
  `release.json`, `SHA256SUMS`, and the unchanged pinned toolchain zip attached under the `v0.1.2` tag. Previous
  `v0.1.0` and `v0.1.1` releases remain intact.
- Launcher release `v0.1.3`: fixes the missing application icon in `CraftedRecomp.exe` (v0.1.2 built without
  `llvm-windres` in the pinned player toolchain); `build_launcher.py` now uses `llvm-windres` or the Windows SDK
  `rc.exe` and fails if no resource compiler is found. `CraftedRecomp.exe` (`1,048,576 B`, 0 warnings) embeds
  `installer/assets/app.ico` in `.rsrc`. Artifacts: `CraftedRecomp-0.1.3-windows-x64.zip` (`7,257,539 B` / `6.9 MiB`,
  SHA-256 `7e497e33cfdcf1c19f50665fc8408896a68aa8910308b019a230413f2e29a8cf`), `release.json`, `SHA256SUMS`, and the
  unchanged pinned toolchain zip under `v0.1.3`. `v0.1.2` and earlier releases remain intact.

## Release 0.2.0 and verified stage table (2026-12-26)

Release 0.2.0 (`5-lite`) closes the optimization plan on top of 4C (`2a785e5`): the `recomp/` Phase 5 rewrite was
skipped after review, and the release ships build/runtime defaults, launcher/UI fixes, documentation and local release
packaging. Code commits: `5b2ba15` (`5-lite`) and `a573df1` (version 0.2.0), followed by the documentation commit.

### Verified comparison table (2,404-frame *Rail-Yard Run*)

All runs use FSR 1, sharpness 80, warm cache, no `--shot`. `>a/b/c` is the count of frames over 25, 50 and 100 ms.
`f1800` and `f2400` are 60-frame interval averages in fps; replay and GPU are milliseconds per frame. The 60 FIFO
column uses the gameplay exit summary used by the Phase 4 gate (full-run `shown` means are lower on every stage
because of startup shader/pipeline and loading stalls; e.g. v0.1.3 full-run `shown` was `37.3 fps` with 1% low `15.0`).

| Stage (commit) | `1080p 60 FIFO` | `1080p unlimited` | `1440p unlimited` |
| :--- | :--- | :--- | :--- |
| Phase 0 (`27303e9`, v0.1.3) | `60.0 fps`, 1% low `42.1`, `0/0/0`; f1800 `60.0` (GPU `6.92`), f2400 `60.1` (GPU `7.52`) | `64.3-64.8 fps` (two runs), 1% low `13.4-13.6`, `90-94/38-40/19`; f1800 `120.4-120.7` (GPU `7.02-7.03`), f2400 `111.7-112.1` (GPU `7.37-7.47`) | `50.0 fps`, 1% low `12.4`, `182/43/18`; f1800 `74.7` (GPU `11.88`), f2400 `68.0` (GPU `13.20`) |
| 1C (`a06a5a4`) | `bound: pace`; exit `58.0-58.9 fps`, 1% low `26.7-28.2` (full-run `shown` 1% low `16.1`) | `59.2 fps`, 1% low `12.5`, `117/48/16`; f1800 `127.0` (GPU `6.51`), f2400 `90.1` (GPU `7.54`) | `43.2 fps`, 1% low `8.9`, `291/69/29`; f1800 `68.5` (GPU `12.84`), f2400 `70.1` (GPU `12.57`) |
| 2E (`f12d253`) | not separately run | `65.1 fps`, 1% low `11.9`, `96/46/19`; f1800 `144.2` (GPU `5.59`), f2400 `108.2` (GPU `6.52`) | `52.2 fps`, 1% low `12.7`, `165/51/17`; f1800 `82.7` (GPU `10.36`), f2400 `75.7` (GPU `11.61`) |
| 3C (`e66a84d`) | `60.0 fps`, 1% low `51.9`, `0/0/0`; f1800 `60.5` (replay `4.05`, GPU `5.29`), f2400 `60.0` (`4.34` / `6.08`) | `70.4 fps`, 1% low `13.7`, `78/34/18`; f1800 `149.0` (replay `2.78`, GPU `5.46`), f2400 `127.3` (`4.88` / `6.25`) | `50.1 fps`, 1% low `10.6`, `163/59/22`; f1800 `80.7` (replay `5.55`, GPU `10.48`), f2400 `73.8` (`5.28` / `12.11`) |
| 4C (`2a785e5`) | `60.0 fps`, 1% low `44.9`, `1/0/0`; f1800 `60.2` (replay `4.73`, GPU `5.36`), f2400 `60.0` (`4.68` / `5.19`) | `71.3 fps`, 1% low `15.1`, `76/31/16`; f1800 `149.9` (replay `2.90`, GPU `5.36`), f2400 `122.1` (`5.13` / `6.25`) | `53.9 fps`, 1% low `15.2`, `171/40/16`; f1800 `79.3` (replay `4.68`, GPU `11.06`), f2400 `75.5` (`5.48` / `11.80`) |
| v0.2.0 (`5b2ba15` + `a573df1`) | `60.0 fps`, 1% low `49.4`, `0/0/0`; f1800 `60.3` (replay `3.66`, GPU `4.95`), f2400 `60.0` (`3.96` / `5.37`) | `74.7-77.4 fps` (three runs, median `75.0`), 1% low `15.3-16.5`, `68-75/28-33/15-16`; f1800 `147.5-152.9` in the two clean runs (one run hit a hitch in the frame-1800 window at `105.0`), f2400 `129.2-134.7` (replay `4.22-4.38`, GPU `5.88-6.24`) | `55.6-57.0 fps` (two runs), 1% low `14.0-14.4`, `98-116/33-36/17`; f1800 `84.1-84.8` (replay `4.59-4.70`, GPU `10.28-10.42`), f2400 `78.2-79.4` (`4.41-4.76` / `11.10-11.27`) |

- Additional baseline note: a separate Phase 1 baseline repeat (`p1_base_1080_unlim`) measured `62.1 fps`, 1% low
  `12.5`, `106/47/18`, f1800 `120.4`, f2400 `106.6`.
- ThinLTO link timing: the last 4C native link in `.ninja_log` took `2.244 s` (`16,580 -> 18,824 ms`). The 0.2.0
  runtime-only ThinLTO link took `7.703 s` in `.ninja_log` and `7.555 s` in a clean timed relink, `+5.3-5.5 s` over
  the native link (well below the `20 s` revert threshold). `yoshi_game.exe` is `194,967,040 B` (`185.94 MiB`)
  versus 4C's `202,752,512 B` (`193.36 MiB`), `-7,785,472 B` (`-3.84%`).

### Decisions kept in 0.2.0

- **`CRAFTED_PUSH_STAGE=vs` remains the default.** Phase 3 A/B showed `fs` looked faster in short comparisons but
  broke baseline rendering (`title missing sky, ground and textures at frame 300`), so the validated `vs` stage is
  pinned and was not changed by 5-lite.
- **`CRAFTED_REPLAY_ASYNC=0` remains the default.** Phase 1B measured `async=1` regressing 60 FIFO (`shown` 1% low
  `13.8 -> 10.7 fps`), so the synchronous replay path stayed the default.
- `CRAFTED_ASYNC_PREEMPT=2`, `CRAFTED_SPLIT_DRAWS=64`, `CRAFTED_SPLIT_US=1000`, `CRAFTED_UBO_SNAPSHOT=1` and
  `CRAFTED_SHADER_REDUCED=1` remain the Phase 1-2 defaults.
- **Phase 5 (`recomp/` rewrite) skipped** per user decision; 5-lite instead changes defaults and build plumbing:
  `recomp/gen.py` defaults `--fpnative` and `--v-trust` on (`--no-fpnative`, `--no-v-trust` opt out);
  `tools/build_game.py` propagates `-DRT_FPNATIVE=1` from `layout.json` to runtime flags only, omits `-g` from release
  flags (`--debug-info` opts in), defaults `--lto thin` for runtime C/C++ only (`-flto=thin` plus
  `-Wl,--thinlto-jobs=4`; generated code is never LTO), and maps `--arch x86-64-v3/v2/x86-64` to `RT_CPU_LEVEL`
  3/2/1 and arbitrary `-march`/`native` through clang macro detection. `runtime/main.c` checks the matching feature
  level. The launcher's `build_arch()` selects `x86-64-v3`, `x86-64-v2` or baseline x86-64 at build time from CPU
  builtins (MSVC falls back to baseline) and logs the choice.
- `runtime/cfg_defaults.h` defaults the window size to `1280x720` (still windowed, fits above a 1080p laptop taskbar);
  launcher Safe Display copy now says `60 FPS`.
- `runtime/gfx_shader.c` and `runtime/vk_pipeline.c` keep `<cache_dir>/.xlate-id` with the effective translator
  identity (including the reduced-precision tag); when it changes, obsolete top-level `.spv`, `.res.json`, `.use`,
  `shader-cache.pack` and `pipeline-cache.bin` are removed before `pack_open()`/`use_preload_start()`, while
  `shader-cache/in/*.in` and `pipeline-keys.bin` are preserved.
- **`SetDepthBounds` is implemented, not a pending notice:** commit `572e120` records
  `nvnCommandBufferSetDepthBounds` as `OP_DEPTH_BOUNDS`; `runtime/vk_exec.c` clamps the range and handles NaN and
  `lo > hi`; `runtime/vk_device.c` gates on the core Vulkan 1.3 `depthBounds` feature (`depthBounds 1` on the GTX
  1650); `runtime/vk_pipeline.c` adds `VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE` and
  `VK_DYNAMIC_STATE_DEPTH_BOUNDS`; `runtime/vk_exec_draw.c` emits `vkCmdSetDepthBoundsTestEnable` /
  `vkCmdSetDepthBounds`. The v0.2.0 logs show `SetDepthBounds [0.02, 1] applied dynamically` (and further ranges);
  on a device without the `depthBounds` feature the calls stay gated off. The earlier Phase 6B/6C notes above record
  the placeholder that existed before Phase 2B.

### 0.2.0 generation, gate and QA results

- Generation: `recomp/gen.py` from a cleaned output directory emitted `369/369` chunks (`337` main, `32` sdk; 0 reused,
  0 unsupported, `17`/`45` traps) in `7m36s` with 3 emit workers; `layout.json` has `"fpnative": true` and chunks
  define `RT_FPNATIVE 1`.
- Build: `453/453` Ninja steps in `10m04s`, `0` warnings; version bump rebuild `8.644s` (`modules.c` + ThinLTO
  relink); final exe `194,967,040 B`, logs `version: CraftedRecomp 0.2.0 (yoshi)`.
- `--selftest`: `passed (0 failures)`. `--probe-loader`: `passed (0 failures)` (146 overrides installed, 4 observers).
- Vulkan 600 f with `CRAFTED_VK_VALIDATION=1`: `0` validation errors, `0` unimplemented, `0` shader failures, `0`
  draws skipped. Caveat: the local toolchain does not ship `VK_LAYER_KHRONOS_validation`, so the runtime logged that
  explicit layer validation was unavailable and ran without it (same condition as the 4C gate log).
- `CRAFTED_DESWIZZLE=check` 1,600 f: `17,408 regions compared, 0 differ`. `CRAFTED_BIND_INC=check` 2,404 f:
  `0 mismatches` (`mismatches 0.00 a frame, 0 in all`). Capture at frame 2100 (`shot_5lite_1080.png`, 1920x1080)
  matches the 4C capture visually (mean absolute pixel difference `0.65-0.95 / 255`, changes localized to moving
  characters).
- Cache cleanup: the first gate run removed `2,736` old shader files (`912` each of `.spv`, `.res.json`, `.use`),
  `shader-cache.pack` and `pipeline-cache.bin`; the `456` `shader-cache/in/*.in` digest stayed
  `4ee1f13edf098a29f0a056fe3afc6a25913fa8e0dc8516c0a4ceb65abbe4eed5`, `pipeline-keys.bin` stayed
  `7e9a3ce9d4feda80baab0d15cbd9d02454d90810f2c68d5e71b0ce84001b05b0`, and `.xlate-id` became
  `9807392612a06203f159f48c52a49c0ad72038b384e2af1219b3db3412e2e96a`. Explicit identity-change test: setting
  `build/xlate/CraftedRecomp_xlate.id` to `1111...` removed `1,368` files (`456` each) plus pack/pipeline cache,
  preserved inputs and keys, and prewarm translated `456/456` shaders in `3.5 s` with `0` failed; restoring the
  original id `1a4f2a1cdc496d06` repeated the cleanup and restored the marker.
- Python QC: `prefs_test.py`, `nvn_tex_test.py`, `game_profile_test.py`, `game_profile_c_test.py`, `xlate_smoke.py`,
  `extract_test.py` (12 tests), `audit_exefs_test.py`, `hostenv_test.py` and `check_content_test.py` all exit `0`
  (`runtime_profile_smoke.py` is not present in the repository; `xlate_smoke.py` needs `C:\CraftedToolchain\bin` on
  `PATH` for `spirv-val`). Blood `0.0.22` `blood.exe test`: `25/25 passed`, `0 failed`, `0 skipped`, `0 refused`.
- Save/load: `tests/input/load_save.txt` on a `Slot00` profile logged `fs: read save:/Slot00` and entered *Villa
  Locomotora* with `0` errors (`p5_020_loadsave`, `shot_020_loadsave.png`); at 0.2.0 pacing the script's final
  `PLUS` opened the pause menu before frame 3660, so a temporary copy adding `3600-3604 A` resumed into in-level
  control (`shot_020_loadsave_resume.png`) with `0` errors and `60.0 fps` pacing.
- `tools/check_content.py` (full and `--staged`): exit `0`.

### Local 0.2.0 release assets (`github-release/`)

- `CraftedRecomp-0.2.0-windows-x64.zip`: `7,325,277 B` (`6.99 MiB`), SHA-256
  `e9f184ca755986456a41725dd4a91b65af31f5c12ea8f50f393d617ab0b4093f` (`297` entries: launcher, DLLs, updated
  `README.txt`, `versions/0.2.0/` source, `xlate/`, `game.json`, `toolchain.json`; no `yoshi_game.exe`).
- `CraftedRecomp-toolchain-f22d119354ffc45c-windows-x64.zip`: reused unchanged, `190,528,271 B`, SHA-256
  `58cc23bcfe8590c9f6485e796698d9ba6e58e924a582158fc83869090d04b07a`.
- `release.json`: `465 B`, SHA-256 `797302e32fb202a1f788f9c9e9c20d3041dbf0eb1d0c0338995f6be496e341a9`;
  `SHA256SUMS`: `225 B`, SHA-256 `c6d8d3914f695093e9095c825be967d98d0971f58bf47acc9d991727dc076798`.
- Launcher `CraftedRecomp.exe`: `1,054,208 B`, 0 warnings, SHA-256
  `ddac787f8b89978a309d5bea74e7e8084c5597202009ec1e1b7acbc4b32e3929`, version `0.2.0`; `tasks.c` resolves
  `releases/tags/v0.2.0`, so publication must attach the unchanged toolchain zip and `release.json`/`SHA256SUMS`
  alongside the new launcher zip. Old `v0.1.2` and `v0.1.3` zips remain byte-identical; nothing was pushed or
  published.

### Patch 0.2.2 (`33eb493`, `fec25e5`, `7e95587`)

- `33eb493` (`runtime/gfx_present.c`): Windows FIFO swapchain seed before recreating the configured present mode,
  fixing full system freezes when entering Fullscreen or changing resolution in Fullscreen under NVIDIA Vulkan
  `immediate` present. Verified live across Borderless 1440p, Fullscreen 1080p/1440p @ 180 Hz, and Windowed 1440p.
- `7e95587`: single-row `CRAFTED_DOF` setting in F1 PC Settings, launcher Settings, and `settings.ini` (`off` default
  / alias `0`, `native` / alias `half`, `full` / aliases `on`/`1`), live `r.DepthOfFieldQuality` toggle in
  `runtime/frame_rate.c`, UE4 4.18 `RGBA16F` intermediate DoF target scaling (`w/h ~= 0.5*g` Gaussian and
  `w/(h-40) ~= 0.5*g` Bokeh) with hot-rescaling (`rs_gen`) in `runtime/vk_texture.c`, Spanish locale entries and
  `T()`-translated Apply-error modal body in `runtime/menu.c`.
- Release `0.2.2` assets (`github-release/`):
  - `CraftedRecomp-0.2.2-windows-x64.zip`: `7,328,939 B` (`6.99 MiB`), SHA-256
    `f70c185252510e9e49e8f4b61729205c21c4932e6bf97f0aa9b749955d1f0d4b` (`297` entries, `0` content-guard issues).
  - `CraftedRecomp-toolchain-f22d119354ffc45c-windows-x64.zip`: reused unchanged, `190,528,271 B`, SHA-256
    `58cc23bcfe8590c9f6485e796698d9ba6e58e924a582158fc83869090d04b07a`.
  - `release.json`: `465 B`, SHA-256 `ecee142d73c6222e541b3f14b43e77c4b486e8b056e7743fa51749fb6b883b95`;
    `SHA256SUMS`: `225 B`, SHA-256 `8357880e8ec05a3c8a3096f71df3aadaf4e9c290ce07da16452b08e7ec16037b`.
  - Launcher `CraftedRecomp.exe`: `1,056,256 B`, 0 warnings, embedded `.rsrc` icon, SHA-256
    `89b12776203901a2058d211c3f59e412de60a8d6da78e8a9f7a3e4fac446d406`.

### Patch 0.2.3 (launcher-only download hardening)

- `installer/src/tasks.c`: on GitHub.com the toolchain is downloaded from the release's direct
  `releases/download/vX.Y.Z/<asset>` URL instead of looking it up through the anonymous `releases/tags/vX.Y.Z` API
  (60 requests per hour per IP); custom `[update] api` endpoints keep the JSON lookup. All launcher downloads retry
  up to three times with 1 s and 2 s pauses on network errors, HTTP errors or checksum mismatches; local disk errors
  fail immediately. Retries only log a short line; a final failure shows one concise message and writes full detail
  to `logs/launcher.log` and `logs/task.log`.
- Launcher rebuilt as `0.2.3` (`1,057,792 B`, 0 warnings, `.rsrc` icon). No runtime, recompiler, translator,
  toolchain or asset-format changes versus 0.2.2; existing installs keep game, saves, settings, extracted files,
  toolchain and caches.
- Verification: launcher build 0 warnings; `tests/launcher/prefs_test.py`, `tools/check_content.py` full/`--staged`
  and `tests/check_content_test.py` passed. Local mock server: two HTTP 500 then success retried and unpacked; HTTP
  500 always failed after exactly 3 attempts with the concise message. Clean-profile direct URL test against the
  real `v0.2.2` release skipped `releases/tags`, checked SHA-256 `58cc23bc...` and unpacked the toolchain. Real
  `0.2.2` launcher updated to `0.2.3` through a local Releases API serving the final zip (`current.txt` `0.2.3`,
  launcher binary replaced).
- Release `0.2.3` assets (`github-release/`):
  - `CraftedRecomp-0.2.3-windows-x64.zip`: `7,330,029 B` (`6.99 MiB`), SHA-256
    `1eed258148c14aeb402a462929282ee294d97a77f49ac786ef1edfb7ceec4aab` (`297` entries, `0` content-guard issues).
  - `CraftedRecomp-toolchain-f22d119354ffc45c-windows-x64.zip`: reused unchanged, `190,528,271 B`, SHA-256
    `58cc23bcfe8590c9f6485e796698d9ba6e58e924a582158fc83869090d04b07a`.
  - `release.json`: `465 B`, SHA-256 `95f6d9914377707b4410d541bab25718215e57225778bdc862e1d96d2264ac3b`;
    `SHA256SUMS`: `225 B`, SHA-256 `6ed307bb41e3ee73953c640f53bf1174d6c9b204bd559145819c7bc1a24ed105`.
  - Launcher `CraftedRecomp.exe`: `1,057,792 B`, 0 warnings, embedded `.rsrc` icon, SHA-256
    `dd0d0e6812cd03c9e87eb27f509808ef5a6e4e5934e5bb865bd30eb68fccb4c9`.

## Phase 1 results (2026-12-27, v0.3.0 work in progress)

Objective: high frame rates (fixed engine step at 60/120/144/165/240/Display, Unlimited kept as advanced
variable-delta), clock correction capped at 1/30 s, precise limiter verification, timer audit, and the Gate 1 timing
checks. Research notes from Phase 0 live outside the repo (`C:\research\notes\rival-notes.md`); no rival code was used.

### Symbols found in 1.0.1 (main+ offsets) and how

All in `main` (1.0.1, v65536). Addresses were located from the lifted C (`generated/<build>/main/main_0252.c`) and
verified at runtime by logging the engine fields at presents 1800+.

| Item | Offset / slot | Native value | Use |
|---|---|---|---|
| `GEngine` slot | `main+0x6036b38` -> `main+0x6916bc0` -> `UEngine*` | pointer | engine fields below |
| `UEngine::UpdateTimeAndHandleMaxTickRate` | `main+0x24b9d30` (`f_70024b9d30`) | - | read in lifted C: fixed/new-FRC branches, FApp stores |
| `bUseFixedFrameRate` / `bSmoothFrameRate` | byte `+0x750`, bits `0x40` / `0x20` | 0 / 1 | kept clear in fixed mode |
| `FixedFrameRate` | float `+0x754` | 60 | left at 60; game setter does not write it |
| `SmoothedFrameRateRange` | `+0x758`/`+0x75c` lower, `+0x760`/`+0x764` upper | 60..200 (type 2) | upper bound written to `max(hz, 200)` |
| `bUseNewFrameRateCtrl` | byte `+0x768`, bit `0x01` | 1 | set in fixed mode |
| `FrameCtrlIdealFPS` | float `+0x76c` | 60 | written every tick/present as `1 / step` |
| `FrameCtrlAverageFrameTimeBlendRate` | float `+0x770` | 0.1 | set to 1.0 in fixed mode (see clock below) |
| `FrameCtrlThresholdFPS60` / `MinFPS60` | `+0x774` / `+0x778` | 57 / 30 | untouched |
| `FrameCtrlThresholdFPS30` / `MinFPS30` | `+0x77c` / `+0x780` | 28.5 / 20 | untouched |
| `FApp::FixedDeltaTime` | slot `0x6036bb8` -> `main+0x5b6b228` | 1/30 | follows `FApp::DeltaTime` in fixed/unlimited |
| `FApp::DeltaTime` | slot `0x6036c38` -> `main+0x5b6b230` | 1/60 | read every fixed tick as the engine's real clock |
| `FApp::bIsBenchmarking` / `bUseFixedTimeStep` | slots `0x6036a38` / `0x6036a40` | 0 / 0 | gate writing `FixedDeltaTime` |
| 30/60 mode setter | `main+0x61c61c` (`f_700061c61c`, wrapper `main+0x61c510`) | - | not patched; documented as writing only the new-FRC fields |
| Per-frame poll | `nn::oe::TryPopNotificationMessage` | - | `runtime/ov_system.c` `ov_try_pop` calls `frame_rate_tick()` |

The lifted tick showed that with `bUseNewFrameRateCtrl=1` and `bUseFixedFrameRate=0` the engine computes the frame
delta from `FrameCtrlIdealFPS` via the frame-rate-control fields instead of the fixed-rate branch. The 30/60 mode
setter only writes the smoothing range, the new-FRC fields and its own time fields; it never touches
`bUseFixedFrameRate`/`FixedFrameRate`. Fixed mode re-asserts the flag bits, ideal FPS, blend rate and upper bound on
every `ov_try_pop` tick and every present, so title (30), map and levels (60) stay on the chosen step without
patching the setter.

### Implemented pacing and clock correction (`runtime/frame_rate.c`)

- Native 60 (default) and Unlimited behave as before (Unlimited is the old variable-delta path; no fixed step).
- Fixed modes (every finite limit other than 60, including 120/144/165/240/Display/custom):
  - Flags: `bUseFixedFrameRate=0`, `bSmoothFrameRate=0`, `bUseNewFrameRateCtrl=1`.
  - `FrameCtrlIdealFPS = 1/step`; `FrameCtrlAverageFrameTimeBlendRate = 1.0`; upper smoothing bound `max(hz, 200)`.
  - `FApp::FixedDeltaTime` follows `FApp::DeltaTime` clamped to 1/30 s.
  - Clock debt: base step `1/hz`; `avail = debt + real_dt`; up to 1.5 base steps the step stays at base (jitter
    absorbed); beyond that `step = avail - 0.5*base`, capped at 1/30 s. The debt is clamped to `0.5*base`, so time
    lost on a frame slower than 1/30 s is dropped and never paid back as fast-forward: the game runs at real speed
    up to the cap and never faster than real time. Reset to base on first tick, unfocused window, or real dt > 0.1 s.
  - Debug found two things that were fixed in this phase: (1) the default blend rate 0.1 made the engine deliver
    deltas above the requested step for several frames after a slow loading frame; with blend 1.0 the engine clock
    (sum of `FApp::DeltaTime`) tracks real time within ~0.1% in steady state; (2) paying back capped time made the
    opening cutscene play up to ~2% short at 144/240; clamping the debt removed the fast-forward.
- Per-600-frame log line: `frame rate: fixed <hz> fps, game clock X% (engine Y%) of real time ... resets, cap hits,
  step now`. `game clock` is the commanded step sum, `engine` is the sum of `FApp::DeltaTime` read each tick.
- Limiter audit: `plat_wait_ns` (`runtime/platform/win32.c`) already uses
  `CreateWaitableTimerExW(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)` + `WaitForSingleObject` with a 350 us spin
  (`nvn_api_obj.c sleep_until`); kept. `runtime/perf.c` now reports p99, stddev and max in addition to mean/1% low
  and accepts `CRAFTED_FT_RANGE=start-end` to summarise only a window of presents.

### Timer audit (what was checked)

- Engine time source: `UEngine::UpdateTimeAndHandleMaxTickRate` + `FApp::DeltaTime`/`FixedDeltaTime` (fixed above).
- Game 30/60 requests: `main+0x61c61c` (title/map 30, levels 60); bypassed in fixed mode via the re-asserted fields.
- Per-frame heartbeat: `nn::oe::TryPopNotificationMessage` (called once per game frame before the engine tick;
  `CRAFTED_FR_DEBUG=1` logs every poll's real dt, commanded step and actual engine delta to verify the call rate).
- Loading/cutscene pre-roll: C compares show the level-loading frame gate/cutscene pre-roll still advances with
  present count (the tube-wipe phase of the opening cutscene is ~3.5% shorter at 144/240 than at 60; see Gate 1).
  This is the known class of frame-counted game logic noted in Phase 6C and is not patched in Phase 1.
- Audio: `audout.c` releases buffers on the host clock and SDL device pulls on real time; no frame-rate scaling
  found. `CRAFTED_AUDIO_DUMP` writes the postmix WAV; this phase adds `audio: dump wav t0_ns <ns>` so audio events can
  be placed on the same `plat_now_ns()` timeline as shots.
- Test instrumentation added (all env-gated): `CRAFTED_FR_DEBUG` (per-tick dt/step/engine delta), `CRAFTED_FT_RANGE`,
  `CRAFTED_SHOT_RAW` (raw BGRA capture, adds `t_ns` to the `input: script shot ...` log line), audio dump `t0_ns`.

### Gate 1: timing at 60 / 144 / 240 (GTX 1650, 640x360 raw captures, warm profiles)

Boundaries were read from raw frames: jump takeoff/landing by Yoshi's green silhouette bottom row; cutscene start =
first tube-wipe frame after the loading card, end = camera settled in gameplay; audio events from WAV dumps.
Present granularity: 60 fps = 16.7 ms, 144 step-2 = 13.9 ms, 240 step-2 = 8.3 ms (some runs used 1-present shots).

| Check | 60 | 144 | 240 | Verdict |
|---|---|---|---|---|
| Jump takeoff -> landing (tap A) | 0.583 s (35 frames) | 0.583 s (+0.15%) | 0.575 s (-1.2%, sampling +-14 ms) | pass within sampling |
| Full flutter (hold A, takeoff -> landing) | 1.906-1.933 s | 1.929 s (+0.2% vs 1.933) | 1.877 s (-1.5 to -2.9%) | fail at 240 (~-3%) |
| Opening cutscene start -> end | 2.269 s | 2.247-2.251 s (-0.8 to -1.0%) | 2.239 s (-1.3%) | borderline, outside at 240 |
| Audio vs cutscene visuals | blip -0.520 s, cutscene audio +0.603 s vs visual start | -0.485 s (+35 ms vs 60), +0.616 s (+13 ms) | -0.482 s (+38 ms), +0.599 s (-4 ms) | cutscene audio within 13 ms; blip offset ~35 ms unexplained |

Detailed phase split of the cutscene (start -> outdoor wipe, outdoor wipe -> settle): 60 1.566 s + 0.702 s;
144 1.542 s + 0.705 s; 240 1.526 s + 0.713 s. The difference is concentrated in the loading-to-cutscene tube phase;
144 and 240 agree with each other. Run-to-run loading timing shifts the cutscene start by +-10-15 presents, so the
total figures carry ~+-0.7% boundary quantization.

Result: Gate 1 is **not fully within 1%** (flutter at 240 and cutscene at 240; blip audio offset at 60 vs >60).
Therefore the **"experimental" label above 60 fps is kept** in `runtime/settings_schema.c`,
`runtime/menu_locale.h` (Spanish) and `installer/README.md`; Gate 4 (label removal) is not applied.

### Gate 2: slow-PC test (240 target, 3840x2160 window, mailbox, FSR 1 80)

`CRAFTED_WINDOW_SIZE=3840x2160 CRAFTED_FPS_LIMIT=240`, GTX 1650, 4500 presents (log: `gfx: window 3840x2160`).
- Loading/cutscene windows: 600 frames in 13.5 s / 23.5 s real, 278 / 599 frames hit the 1/30 s cap, step 33.3 ms,
  game clock 91.5% / 85.1% (slow motion only once the frame exceeds the 1/30 s cap).
- Gameplay at ~50 fps (18-20 ms frames, below the cap): 600-frame windows report game clock 99.98-100.00% and engine
  100.00-100.20%, step 17.9-20.0 ms, cap hits 0-1. Later windows: 100.00% (engine 100.00%), 0 cap hits.
- Result: PASS (game speed correct and never slower than real time until 1/30 s).

### Gate 3: benchmarks (1080p, FSR 1 sharpness 80, GTX 1650, 2404-frame Rail-Yard Run window)

| Config | Build | Mean | 1% low | p99 | stddev | max | >25 / 50 / 100 ms |
|---|---|---|---|---|---|---|---|
| 1080p 60 FIFO | Phase 1 | 60.0 fps | 54.1 fps | 18.50 ms | 0.73 ms | 19.42 ms | 0 / 0 / 0 |
| 1080p 60 FIFO | v0.2.3 baseline | 58.4 fps | 39.6 fps | 25.25 ms | 2.55 ms | 44.36 ms | 26 / - / - |
| 1080p 144 mailbox | Phase 1 | 144.0 fps | 108.1 fps | 9.25 ms | 0.88 ms | 9.78 ms | 0 / 0 / 0 |
| 1080p 240 immediate | Phase 1 | 151.7 fps | 114.3 fps | 8.75 ms | 0.70 ms | 9.59 ms | 0 / 0 / 0 |
| 1080p 144 mailbox | v0.2.3 baseline | not comparable | - | - | - | - | - |

Notes: the v0.2.3 baseline at 144 with scaled input ran 69.6 fps in the window because the old mode could not hold
144 and the scripted input desynchronised (3m22 s run, `range mean 69.6 fps`); it is not a valid gameplay comparison,
so 144/240 baseline numbers are left open. On this 144 Hz laptop display, mailbox presents cap around 144-160 fps
(the 240 mailbox run measured 144.0 fps max), so the 240 cap was measured with `CRAFTED_VK_PRESENT=immediate`.
Engine clock during the 144 and 240 benchmark windows: 99.95-100.02% (engine 99.99-100.01%), 0 cap hits.
Per-frame f1800/f2400 marks were not collected in this pass (the range summary reports aggregate stats only).

### Known issues

- Flutter at 240 is ~1.5-3% shorter than at 60; opening cutscene is ~1.0-1.3% shorter at 144/240, concentrated in
  the first loading-to-cutscene phase (frame-counted loading gate/pre-roll suspected). Both are Gate 1 failures.
- Audio loading blip lands ~35-38 ms earlier relative to the visual cutscene start at 144/240 than at 60; the
  cutscene audio onset itself aligns within 13 ms. Postmix buffer chunking or a frame-timed sound trigger needs a
  closer look.
- 240 mailbox on a 144 Hz display is release-limited; use `immediate` for true >144 measurements (and check for
  tearing).
- Large loading hitches during menu transitions produce cap hits (expected) and briefly keep engine clock slightly
  above commanded step (e.g. 103% over a 600-frame window that spans loading) even with blend 1.0.
- Baseline v0.2.3 144/240 comparison is invalid with present-scaled input scripts; a time-based input script or
  save-state comparison is needed later.
- `README.md` still describes >60 pacing as variable DeltaTime in the PC Enhancements row; updated there to mention
  fixed-step + experimental, wording otherwise unchanged.

## Phase 2 results: ultrawide and aspect ratios

Phase 2 adds `CRAFTED_GAME_ASPECT` (`auto` default, `16:9`, `16:10`, `21:9`, `32:9`) and
`CRAFTED_CAMERA_WIDTH` (75% to 150%, default 100%). Both rows are in the F1 PC Settings Display tab and in the
launcher, persist in `settings.ini`, and have Spanish labels and help. The game aspect is read at start and marked as
a restart option; Camera width is read live when the projection is built. On a 16:9 window with default settings
the game resolution, view rect and projection are the same as before (verified with the 245c709 baseline).

### Symbols, offsets and how they were found

All offsets are from the local 1.0.1 extraction (`main` NSO0, base `0x7000000000`) and its lifted C. The method
was: index every lifted `main` function, scan the mapped image for the console resolution pair `(1920, 1080)`,
follow data and code cross-references from those candidates, and confirm each candidate by reading the lifted
code and by runtime probes. No offsets, names or code were taken from another recompilation project.

| Item | Offset / layout | Use |
|---|---|---|
| `GSystemResolution` | `main+0x6917198` (`ResX +0`, `ResY +4`, `WindowMode +8`, `bForceRefresh +12`, cached mode byte `+0x6917250`) | Confirms the engine resolution after the update |
| Resolution update | `main+0x24b4bf4` (parser call `main+0x24b3ca8`, compares with `GSystemResolution`, resizes the viewport through GEngine) | Entry of the per-resolution-string update |
| Patched width load | `main+0x24b4c98` (`0xb9400fe1`, `ldr w1, [sp, #12]`) | Calls `rt_game_width(parsed_w, parsed_h)` from `runtime/gfx_res.c` |
| `FMinimalViewInfo::CalculateProjectionMatrixGivenView` | `main+0x1e419a0`; ViewInfo in x0: `FOV +0x18`, `AspectRatio +0x28`, byte `+0x2c` bit 0 `bConstrainAspectRatio`, `ProjectionMode +0x2d`; `FSceneViewProjectionData` in x3: `ViewRect +0x90`, `ConstrainedViewRectangle +0xa0`, `ProjectionMatrix +0x50` (`M[0][0] +0x50`, `M[1][1] +0x64`) | Camera projection and view constraint |
| Constrained branch | `main+0x1e419c4` (`0x370006e8`, `tbnz w8, #0, +0x1e41aa0`) calling `main+0x24b2734` (`FViewport::CalculateViewExtents`) | Skipped so the view fills the canvas instead of a 16:9 pillarbox/letterbox |
| Perspective multipliers | `main+0x1e41a0c` computes `s9 = SizeX / SizeY`; `main+0x1e41af0` (`0x1e2e100b`, `fmov s11, #1.0`) sets the x multiplier | Patched to x = `rt_camera_proj_x(aspect)` and y = `16/9` for Hor+ |

The constrain bit is set by the game's cameras with a 16:9 aspect ratio. Bypassing it makes the engine lay out the
3D view and its upscale draw over the whole widened canvas. `rt_game_width` widens the parsed 16:9 resolution at
the same height, rounded to a multiple of 8: 16:10 becomes 1728x1080 (1152x720 at 720p), 21:9 becomes 2560x1080
(1704x720), 32:9 becomes 3840x1080 (2560x720). `Auto` follows the window aspect clamped to [16:10, 32:9]; named
choices pin the shape and persist across window resizes because `CRAFTED_GAME_ASPECT` is in the startup snapshot
(`runtime/cfg.c`).

Hor+ is done in the projection: the y multiplier is fixed at 16/9, so the vertical field of view equals the 16:9
view's, while the x multiplier is `(16/9) / aspect * 100 / CRAFTED_CAMERA_WIDTH`. At 16:9 both multipliers are 1 and
16/9, identical to the old constrained path. With `CRAFTED_SCENE_PROBE=1 CRAFTED_TRACE=gfx` the 21:9 *Rail-Yard Run*
camera logged `ViewToClip[0][0]=1.4934 [1][1]=3.5398`; 16:9 gives `1.9912` and `1.9912 * 16/9 = 3.5398`, so the
vertical framing stayed fixed and the horizontal field grew by 16/9 / (2560/1080) = 0.750. 16:10 trims the sides
(the x multiplier is 1.111) and 21:9/32:9 add width. Camera width 80% narrowed the horizontal field and 120%
widened it in level captures, with 100% neutral.

Renderer handling: `render_scale_of` (`runtime/vk_texture.c`) and `vk_scene_note_view` (`runtime/vk_scene.c`) accept
render targets and views of the game's own shape (plus fixed 16:9 targets). `vk_scene_note_view` ignores views
smaller than 400x200: without that, a 256x73 preview view was picked as the scene rect at 32:9 and broke the title
screen's FSR upscale. FSR 1 then upscales the 3D view into the widened window image at every aspect.

### Screens and captures

Verified with 0 validation/shader/`draws skipped`/`unimplemented` errors at 1080p height with FSR 1 sharpness 80:
16:9 1920x1080, 16:10 1728x1080, 21:9 2560x1080 and 32:9 3840x1080, each on title, world map, stage details over
the map, loading card, level intro, *Rail-Yard Run* gameplay at frames 1500/1850/2150, and the pause menu. UMG
widgets anchor correctly to the canvas edges and center without per-widget rules: title logo and Start prompt stay
centered with their existing offsets, copyright stays bottom right, map banner stays top center, map prompts top
right, pause panel and stats stay left, flower and coin counters top right, heart counter bottom center. The loading
card stays a centered 1920x1080 panel over the live level on wider screens. Level intro and gameplay render full
width with the Hor+ view. Side culling check: 21:9 and 32:9 level captures show the additional side scenery and
objects (fences, flowers, coins, train area) with no holes or missing chunks compared with 16:9, and 16:10 shows
the expected trimmed sides.

### Gate 2: 21:9 vs 16:9 benchmark (GTX 1650, 1080p height, FSR 1 sharpness 80, Rail-Yard Run, 2404 frames)

Warm profile, `CRAFTED_TRACE=perf`, `CRAFTED_FT_RANGE=1800-2404` (gameplay window, 605 frames). `245c709` is the
Phase 1 commit measured with the same script and profile; 16:9 Phase 2 used default `auto` on a 1920x1080 window.

| Build | Aspect / cap | Mean | 1% low | p99 | max | f1800 fps | f2400 fps | GPU avg f1800 / f2400 |
|---|---|---|---|---|---|---|---|---|
| 245c709 | 16:9 60 FIFO | 60.0 fps | 40.8 fps | 24.50 ms | 33.09 ms | 60.4 | 60.0 | 4.65 / 5.27 ms |
| Phase 2 | 16:9 60 FIFO | 60.0 fps | 48.2 fps | 20.75 ms | 22.50 ms | 60.3 | 60.0 | 4.35 / 5.16 ms |
| Phase 2 | 21:9 60 FIFO | 60.0 fps | 44.4 fps | 22.50 ms | 24.13 ms | 60.0 | 60.0 | 7.06 / 7.76 ms |
| 245c709 | 16:9 unlimited | 126.8 fps | 66.7 fps | 15.00 ms | 16.25 ms | 148.9 | 130.4 | 5.44 / 6.20 ms |
| Phase 2 | 16:9 unlimited | 124.5 fps | 69.0 fps | 14.50 ms | 18.65 ms | 138.9 | 129.1 | 5.52 / 6.19 ms |
| Phase 2 | 21:9 unlimited | 97.9 fps | 51.3 fps | 19.50 ms | 21.83 ms | 109.6 | 100.2 | 7.47 / 8.35 ms |

16:9 matches the 245c709 baseline within run noise (60 FIFO mean 60.0 fps on both, unlimited mean 124.5 vs
126.8 fps, GPU time 5.5-6.2 ms on both). 21:9 costs about +2.7 ms GPU at 60 FIFO and +2.0 to +2.2 ms unlimited
(about 33% more rendered pixels on the same height), and lowers unlimited mean FPS by about 21% (97.9 vs 124.5 fps),
still well above 60. Both 60 FIFO runs hold 60.0 fps mean.

### Gate 2 integrity

- `yoshi_game.exe` and `CraftedRecomp.exe` built with 0 warnings; `--selftest` and `--probe-loader` passed with 0
  failures; `prefs_test.py` passed; `CRAFTED_DESWIZZLE=check` 0 differ; `CRAFTED_BIND_INC=check` 0 mismatches;
  `tools/check_content.py` RC=0.
- F1 Display page captured in English and Spanish showing `Game aspect` / `Formato del juego` and
  `Camera width` / `Ancho de camara`; Camera width 80/100/120 captures at 21:9 show the expected horizontal field.

### Phase 2 known issues and pending edges

- No 16:9 pillarbox toggle for cinematics was added. Cutscenes and the level intro run full width with the Hor+
  camera; a reliable cutscene state or per-camera cinematic list was not identified in this phase.
- Per-widget rules were not needed on the tested screens; other maps, results screens and later worlds were not
  audited. A widget with hard-coded 16:9 coordinates could still need a rule later.
- Camera width only scales the horizontal field, so values other than 100% change horizontal versus vertical
  proportions slightly (anamorphic); 100% is neutral and matches the Hor+ aspect view.
- The Linux/Steam Deck fitted `out_scale_of` path now follows `game_shape`, but was not validated on Deck hardware
  in this phase.
- 32:9 renders a 3840x1080 game image (about 2x the pixels of 16:9 at 1080p); on the GTX 1650 it stays above
  100 fps unlimited in the tested window but costs about 2 ms more GPU time than 21:9.
- Full-campaign side culling and extreme aspect checks beyond the tested *Rail-Yard Run* stretch remain pending.

## Phase 4 results: SMAA 1x, UE4 render CVars and dynamic resolution off

Phase 4 adds `CRAFTED_AA` (default `fxaa`; `fxaa`, `smaa`, `off` with aliases smaa/on/1, off/0), `CRAFTED_SHADOWS`
(default `on`), `CRAFTED_BLOOM` (default `on`) and uses `CRAFTED_DYNAMIC_RES` (default `0`, off) to turn UE4's own
dynamic resolution off as well as the host's scene-scale adaptation. `CRAFTED_MOTION_BLUR` was investigated and not
exposed: `r.MotionBlurQuality` exists and the game's scalability lowers it, but setting it to 0 produced no change in
the render passes or shader ids and no visual difference in moving captures (see below). All options are in the F1
Graphics tab and the launcher, persist in `settings.ini`, and have Spanish labels/help. The Graphics tab now has 12
rows; the host page shows 10 and scrolls (`ROWS_FIT`), and the launcher lists all of them.

### UE4 1.0.1 CVars: method and offsets

CVar name strings live in `main` rodata as UTF-32LE. The renderer CVar registration block is `main+0xab4a58` (writes
its `IConsoleVariable*`/`TConsoleVariableData<int32>*` pairs from base `main+0x6098510`), and the dynamic resolution
and DefaultFeature block is `main+0x2320d28` (base `main+0x6906ab0`). Each slot below holds a
`TConsoleVariableData<int32>*` (`v[0]` GameThread, `v[1]` RenderThread, 8 readable bytes) except
`r.ScreenPercentage`, which is float and read only for logging. Values were confirmed in the lifted C, by static
cross-references, and with a runtime read/write probe on the base executable.

| CVar in 1.0.1 | Slot in `main` | Registered / game value | Control |
|---|---|---|---|
| `r.BloomQuality` | `+0x6098c48` | default 5, scalability 3 | `CRAFTED_BLOOM`: off -> 0, on -> tracked native value |
| `r.ShadowQuality` | `+0x6098ca8` | default 5, scalability 3 | `CRAFTED_SHADOWS`: off -> 0, on -> tracked native value |
| `r.MotionBlurQuality` | `+0x6098cc0` | default 4, scalability 1 | not exposed: no observable render effect |
| `r.PostProcessAAQuality` | `+0x6098cd8` | registered/used 4 | `CRAFTED_AA`: off/smaa -> 0, fxaa -> native value |
| `r.ScreenPercentage` (float) | `+0x6098d68` | 100 -> 66 fixed by the game | read only for logs |
| `r.DefaultFeature.AntiAliasing` | `+0x69073f0` | default 2 (TAA), game 1 (FXAA) | `CRAFTED_AA`: off/smaa -> 0, fxaa -> 1 |
| `r.DynamicResolution.Quality` | `+0x6907510` | registered 0, gameplay 1 | `CRAFTED_DYNAMIC_RES`: off/0 -> held 0, on/1 -> game value (Switch) |
| `r.DepthOfFieldQuality` (existing) | `+0x6098d50` | 2 | unchanged `CRAFTED_DOF` |

`r.DynamicRes.OperationMode` does not exist in 1.0.1 (no `r.DynamicRes.` strings). The real master switch is
`r.DynamicResolution.Quality` (`main+0x6907510`); the family also has `MaxLevel` at `main+0x6907528` and `MinLevel`
at `main+0x6907540` (confirmed by the getter functions `f_70022fafcc`/`f_70022fafe0`), plus Level0/1/2 and time
budgets. Runtime probing showed the engine's dynamic-resolution state objects built with flags `01 01` on the base
run and `00 00` when Quality was held at 0, confirming the switch disables dynamic resolution.

The implementation in `runtime/frame_rate.c` follows the safe `CRAFTED_DOF` pattern: exact `main` signature checks
(`ENGINE_TICK` and both registration blocks), slot bounds, pointer alignment/range and `mem_guest_readable`, atomic
writes to both `v[0]` and `v[1]`, latching only after the game's scalability values have moved (10 s fallback), live
application and restoration when a switch returns to on/its native value, and one log line per change. For
`CRAFTED_AA=off/smaa` both native AA CVars are cleared so TAA/FXAA cannot interfere; `fxaa` sets native FXAA.
`CRAFTED_MOTION_BLUR` was tested with the same slot and showed identical pass/shader/state structure at frame 1850
(74 probe passes, same fragment shader ids on/off) and no visible smear in moving screenshots, so the option and its
plumbing were removed from the shipped build.

### SMAA 1x integration

SMAA 1x comes from the official upstream repository [iryoku/smaa](https://github.com/iryoku/smaa) at commit
`71c806a838bdd7d517df19192a20f0c61b3ca29d` (MIT, Copyright (C) 2013 Jorge Jimenez, Jose I. Echevarria, Belen Masia,
Fernando Navarro, Diego Gutierrez). `LICENSE.txt` and `SMAA.hlsl` are kept under `THIRD_PARTY/smaa/`, with the
upstream `AreaTex` (160x560 R8G8) and `SearchTex` (64x16 R8) bytes embedded as hex in `runtime/vk_smaa.c` (SHA-256
of the decoded bytes matches the upstream headers). Three Vulkan compute shaders (`smaa_edge.comp`,
`smaa_weights.comp`, `smaa_neighborhood.comp`, HIGH preset, color edge detection) are built by
`tools/build_shaders.py --check` with `glslc` + `spirv-val` (`vulkan1.1`).

`runtime/vk_exec_draw.c` (`upscale_draw`) runs the three passes over the tonemapped 3D picture (the top-left picture
rect of the 3D buffer), writes an RGBA8 image of the buffer extent, and hands that image to FSR 1, FSR 3.1 / DLSS or
the game's own upscale/blit fallback. It runs before the upscaler and before the HUD/UI, never writes the source
texture (B8G8R8A8_UNORM in Yoshi), and supports all Phase 2 aspect ratios and live `CRAFTED_SCENE_SCALE` changes
(old-size images are retired through the fence completion queue). `CRAFTED_AA` is read each frame; `off`/`fxaa` bypass
SMAA entirely. Visual checks at 16:9 (1920x1080 and 2560x1440) and 21:9 (2560x1080) with `off`/`fxaa`/`smaa` show
jagged edges with `off`, softer edges with `fxaa`, and cleaner diagonals with `smaa`; the pause-menu text region is
pixel-identical between `off` and `smaa` (max difference 0), confirming the UI is not blurred. `FSR 3.1 + SMAA`
(1200 frames upscaled) and `CRAFTED_UPSCALER=game + SMAA` also ran with 0 validation/shader errors.

### Dynamic resolution off, effects and live F1 switching

- `CRAFTED_DYNAMIC_RES=off` (default): with `CRAFTED_TRACE=perf,gfx` at 1080p 60 FIFO, the 3D FSR source is
  `1912.63x1080` from frame 660 through 2404 (gameplay window 1800-2404 shows no size changes or jumps). Pre-660
  sizes belong to startup/menus. With `CRAFTED_DYNAMIC_RES=on` at unlimited, the render scale moves
  `151% -> 115% -> 95% -> 85% -> 80% -> 90% -> 100% -> 110% -> 120%`, showing both dynamic layers active.
- `CRAFTED_SHADOWS=off` removes cast shadows on the map, stage popup and level (static map frame: 16.87% of pixels
  differ by >12 vs 0.42% run-to-run noise); `CRAFTED_BLOOM=off` removes the glow around bright areas (static map:
  16.62% >12 vs 0.42% noise) without artifacts. Pause-menu background blur remains intact in all effect captures, and
  `CRAFTED_DOF=full` still runs with 0 errors.
- Live F1 switching at 1080p (`live_prof_final/settings.ini` persisted `aa=smaa`, `shadows=off`, `bloom=off`,
  `dynamic_res=0`): Graphics page scrolls through all 12 rows; log transitions: native AA off at present 1594
  (setting off), native FXAA at 1688, native AA off + SMAA at 1782, `r.ShadowQuality` 3 -> 0 at 1868,
  `r.BloomQuality` 3 -> 0 at 1946, `r.DynamicResolution.Quality` restored to 1 at 2080 and set to 0 at 2214;
  0 validation/shader errors through present 2588.

### Gate 4 benchmark (GTX 1650, 1080p 16:9, FSR 1 sharpness 80, Rail-Yard Run, 2404 frames, window 1800-2404)

Same warm-profile harness and `CRAFTED_FT_RANGE=1800-2404` as Phase 2 (605 frames). Baseline `dab9f61` rows are the
Phase 2 values (native FXAA, UE4 dynamic resolution active). GPU mean is the mean of the 11 per-60-frame `gpu avg`
samples in the window; `f1800`/`f2400` are the per-point GPU ms.

| Build / config | Mean | 1% low | p99 | max | f1800 fps | f2400 fps | GPU mean | GPU f1800/f2400 |
|---|---|---|---|---|---|---|---|---|
| `dab9f61` 16:9 default | 60.0 | 48.2 | 20.75 | 22.50 | 60.3 | 60.0 | - | 4.35 / 5.16 |
| Phase 4 60 FIFO `AA=off` | 60.0 | 49.4 | 20.25 | 22.44 | 60.4 | 59.9 | 4.45 | 4.11 / 4.74 |
| Phase 4 60 FIFO `AA=fxaa` (default) | 60.0 | 47.6 | 21.00 | 22.78 | 60.3 | 60.0 | 4.73 | 4.41 / 5.17 |
| Phase 4 60 FIFO `AA=smaa` | 60.0 | 47.1 | 21.25 | 23.89 | 60.3 | 59.8 | 5.23 | 4.90 / 5.82 |
| `dab9f61` 16:9 unlimited | 124.5 | 69.0 | 14.50 | 18.65 | 138.9 | 129.1 | - | 5.52 / 6.19 |
| Phase 4 unlimited `AA=off` | 140.0 | 85.1 | 11.75 | 18.24 | 153.8 | 131.6 | 5.44 | 5.20 / 5.75 |
| Phase 4 unlimited `AA=fxaa` (default) | 131.6 | 74.1 | 13.50 | 18.08 | 147.8 | 129.4 | 5.75 | 5.42 / 6.01 |
| Phase 4 unlimited `AA=smaa` | 126.5 | 66.7 | 15.00 | 21.51 | 141.0 | 126.0 | 6.22 | 5.61 / 6.57 |
| Phase 4 60 FIFO `DynamicRes=on` `AA=off` | 60.0 | 47.6 | 21.00 | 29.74 | 60.4 | 60.0 | 4.53 | 4.25 / 4.78 |
| Phase 4 unlimited `DynamicRes=on` `AA=off` | 164.8 | 93.0 | 10.75 | 30.49 | (613 ms hitch at 1800) | 144.1 | 4.19 | 4.19 / 4.03 |

Repeated runs: `AA=off` 60 FIFO GPU mean 4.49 ms, `AA=smaa` 60 FIFO 5.29 ms (+0.80 ms); `AA=off` unlimited GPU
mean 5.36 ms / mean 141.2 fps, `AA=smaa` unlimited GPU mean 6.22 ms / 126.5 fps (+0.86 ms). SMAA cost is therefore
~0.78-0.80 ms GPU at 60 FIFO and 0.47-0.86 ms at unlimited; the first unlimited SMAA run had one 93 ms hitch
(max 93.22, mean 116.6) not reproduced in the repeat. Because the 1080p cost is above the 0.6 ms target in the
60 FIFO case, `CRAFTED_AA` keeps `fxaa` as default (also the previous native behavior); SMAA is selectable and
visually cleaner than FXAA. The Phase 4 16:9 default (FXAA) matches `dab9f61` within noise (60 FIFO 60.0 fps both;
unlimited 131.6 vs 124.5 fps mean, GPU 5.75 vs 5.52/6.19 ms). Disabling dynamic resolution gives a stable internal
resolution; enabling it at unlimited drops the render scale under load and raises mean FPS from 140.0 to 164.8
(GPU 5.44 -> 4.19 ms), with a one-off 613 ms hitch logged at frame 1800 in that run; at 60 FIFO it changes little
(GPU mean 4.53 vs 4.45 ms).

### Gate 4 integrity

- `yoshi_game.exe` and `CraftedRecomp.exe`: 0 warnings (build logs saved outside the repo). `--selftest` and
  `--probe-loader`: 0 failures. `tools/build_shaders.py --check`: RC 0 (including the 3 SMAA shaders).
- `prefs_test.py`: passed (expanded coverage for the new and updated rows and aliases); `nvn_tex_test.py`: passed;
  Blood `0.0.22` (`blood.exe test`): 25/25 passed, 0 failed, 0 skipped, 0 refused.
- `CRAFTED_DESWIZZLE=check`: 16,384 regions compared, 0 differ; `CRAFTED_BIND_INC=check`: 0 mismatches in all;
  `tools/check_content.py`: RC 0. Visual captures and logs live in `C:\\research\\p4\\` outside the repo.

### Phase 4 known issues and pending edges

- Motion blur is not exposed because `r.MotionBlurQuality` showed no observable render effect in 1.0.1; this can be
  revisited if a scene/mode with active motion blur is identified.
- SMAA default stayed `fxaa` because the measured 60 FIFO cost (~0.78-0.80 ms) is above the 0.6 ms target despite
  the visual improvement; SMAA remains one keypress away in F1/launcher.
- SMAA with DLSS could not be exercised on the GTX 1650 (DLSS unavailable, falls back to FSR 1); SMAA with FSR 1,
  FSR 3.1 and the game upscaler was verified.
- Local Vulkan validation layers are not installed; validation was confirmed by runtime error counters (0) and
  the standalone SMAA harness.
- `CRAFTED_DYNAMIC_RES=on` at unlimited shows a transient large frame on resolution transitions; default off avoids
  it.

## Phase 9 results: controller button glyphs (auto-detection and manual override)

Phase 9 adds `CRAFTED_GLYPHS` (default `auto`; also `xbox`, `dualsense`, `switch`, `steamdeck`, `generic`).
The option is in the F1 Controls tab, in the launcher and in `settings.ini`, with Spanish labels and help.
Auto follows the connected gamepad through SDL; with no gamepad it keeps the original Switch glyphs (the
previous behavior). `switch` always leaves the game's native glyphs untouched. Manual values win with or without
a gamepad. Accepted aliases are `xboxone`/`xinput` for `xbox`, `ps`/`ps4`/`ps5`/`playstation`/`dualshock` for
`dualsense`, `nintendo`/`pro` for `switch`, `deck`/`valve` for `steamdeck`, and `none` for `generic`; empty or
unknown values fall back to `auto`.

### 1.0.1 identification method (independent, local extraction)

The local 1.0.1 pak index (`PJ033-Switch.pak`) lists `PJ033/Content/Blueprints/UI/Common/PadButton`,
`ButtonAssignInfo`, `ButtonAssignInfoIcon`, `Blueprints/UI/Game/TutorialButton`,
`Assets/UI/Fonts/StandardFont` and `Assets/UI/Widgets/Textures/Common/TU_PadButtonBase00` and `TU_PadButtonBase02`.
`StandardFont` is a composite font whose subfont `Fontface/NintendoExt003` is an OTF icon font with Private Use
Area glyphs; `PadButton` uses `PadButtonText` with `StandardFont` over the `TU_PadButtonBase` backdrop. The
`TU_PadButtonBase00/02` textures are 128x128 DXT5 backdrops with no button label; the visible button letters and
symbols are `NintendoExt003` glyphs rasterized by UE4's Slate/FreeType cache.

Runtime instrumentation (`CRAFTED_GLYPH_DUMP` debug builds kept outside the repository) confirmed that the
engine rasterizes those icons into one shared font atlas texture: 1024x1024 `NVN_FORMAT_R8` (format `0x01`),
2D, 1 level, mirrored pool storage (1,048,576 bytes). The atlas is created and uploaded empty once, then updated
through `nvnCommandBufferCopyBufferToTexture` with full 1024x1024, stride 1024 copies from a CPU-readable guest
staging buffer. It is not uploaded through the texture upload path after creation. The atlas layout and cell
bitmaps are identical at 1920x1080 and 2560x1440.

Native icon cells observed in the title, map, stage, intro prompt bar, pause and level captures:

| Glyph | Meaning | Action | Cell size | Native cell FNV-1a 64 |
|---|---|---|---|---|
| U+E0A0 circled A | title/stage prompt A | A | 56x56 | `24185eab362ad4ed` |
| U+E0A1 circled B | stage prompt B | B | 56x56 | `a10305e82fe50d64` |
| U+E0B3 circled Plus | map Menu | PLUS | 42x42 | `0287b9935a099d21` |
| U+E0A2 circled X | map Alejar vista / stage prompt X | X | 42x42 | `093d3da5c31b05fb` |
| U+E0A3 circled Y | map Lista de niveles | Y | 42x42 | `b99610912f9ee026` |
| circled Plus (compact prompt size) | compact prompt bar | PLUS | 36x36 | `28d7df54dc34b230` |
| filled-disc A | intro bottom prompt bar Aceptar | A | 32x32 | `d5e30787eb795985` |
| filled-disc B | intro bottom prompt bar Atras | B | 32x32 | `9a1128164683be` |

The 32x32 double-circle select/stick symbol is controller-neutral and stays native. Other `NintendoExt003`
button codepoints (L, R, ZL, ZR, Minus, D-pad directions, stick labels and alternate sets) are documented in the
generator's action list but were not drawn by the captured 1080p routes, so no native probe rows exist for them
yet; if a screen shows one, it falls back safely to the native glyph.

Each cell is recognized by 16 exact byte probes. Probe 0 is a rare byte anchor so the runtime scan uses `memchr`
per row and tests the other 15 probes only at anchor hits; the same native cell is unique across every dumped
atlas state. Matching is position independent: glyphs are packed into the atlas in the order the engine first
draws them, so matching scans by content, not by a fixed rectangle.

### Clean-room artwork and controller mapping

All replacement icons are original clean-room artwork generated by `tools/build_glyphs.py` (Python + Pillow,
vector strokes on a 4x supersampled 256x256 canvas, LANCZOS downsampled to 64x64 R8 coverage masks). No external
art or font files are used or downloaded. The generator writes 85 PNGs under `runtime/assets/glyphs/<style>/` and
the embedded masks in `runtime/vk_glyphs_data.h` (`python tools/build_glyphs.py --check` verifies both). The
masks are coverage only: the game's atlas is R8 and colors come from the game's UI tint. `switch` artwork exists
for preview/completeness; the runtime never applies it.

The mapping follows `input.c`'s position-based gamepad mapping, so the icon shown always matches the physical
button that performs the action:

| Action (Switch label) | Switch | Xbox | DualSense | Steam Deck | Generic |
|---|---|---|---|---|---|
| A (east face) | A | B | Circle | B | B keycap |
| B (south face) | B | A | Cross | A | A keycap |
| X (north face) | X | Y | Triangle | Y | Y keycap |
| Y (west face) | Y | X | Square | X | X keycap |
| L / R | L / R | LB / RB | L1 / R1 | L1 / R1 | L / R |
| ZL / ZR | ZL / ZR | LT / RT | L2 / R2 | L2 / R2 | LT / RT |
| Plus | + | Menu (3 bars) | Options (3 bars) | Menu | Menu |
| Minus | - | View | Create/Share | View | Back |

### Runtime integration

- `runtime/input.c/.h`: maps `SDL_GetGamepadType` plus vendor/product (`SDL_GetGamepadVendor`/`Product`) to
  `xbox`, `dualsense`, `switch`, `steamdeck` or `generic` (`XBOX360/XBOXONE`, `PS3/PS4/PS5`, Switch Pro/Joy-Con,
  `GAMEPAD_TYPE_STEAM` or Valve `0x28de`/product fallback). The detected kind and effective style are stored in
  atomics and logged once when a gamepad opens or closes. `input_glyph_style()` is thread-safe and reads
  `CRAFTED_GLYPHS` each call.
- `runtime/vk_texture.c`: tracks each font atlas snapshot by `TexKey` (not by a texture pointer), intercepts full
  1024x1024 R8 `buffer->texture` copies through `vk_texture_glyph_b2t`, saves the native snapshot, and for a
  non-switch style builds the linear atlas with matching cells replaced and uploads it to the same `VkImage`
  through the upload batch. The tracked entry remembers the `VkImage` handle that received the substituted cells,
  so a recreated image is always written again. On each submit, `glyphs_tick_locked` checks the effective style and
  rewrites tracked atlases in place only when it changed. `switch` returns 0 so the engine's native copy runs
  untouched; it keeps the snapshot so a later live switch can restore or replace immediately. No image or view
  is recreated by glyph replacement. Shutdown frees every snapshot.
- `runtime/vk_exec_xfer.c` (`copy_buffer_image`): one hook calls `vk_texture_glyph_b2t` before the native
  buffer->image copy and skips that copy only when the hook records a staged replacement copy.
- `runtime/vk_glyphs.c/.h`: native fingerprints, cell box-filter blit and rate-limited logging. The first scan
  implementation took about 17 ms per atlas update and caused a 30 ms frame during gameplay; switching to the
  `memchr` anchor scan reduced the scan to about 0.9 ms per 1024x1024 atlas in a standalone benchmark.
- Config/UI: `CRAFTED_GLYPHS` default `auto`; F1 Controls tab row `Button glyphs` (12 rows, page scrolls),
  launcher Settings row, Spanish locale, and expanded `tests/launcher/prefs_test.c` coverage.

### Gate 9 verification

- Builds: `yoshi_game.exe` and `CraftedRecomp.exe` with 0 warnings; `ninja -n` reports no work.
- Visual (1920x1080, FSR 1, 60 FIFO): captures for `switch`, `xbox`, `dualsense`, `steamdeck` and `generic` in
  title, map, stage card, pause and Rail-Yard Run frames. Title A maps to Xbox B, DualSense Circle, Steam Deck B and
  Generic B; map Plus/X/Y map to Menu bars and Y/triangle/square according to the table; stage B maps to Xbox A /
  DualSense Cross / Steam Deck A / Generic A; stage X maps to Xbox Y / DualSense Triangle / Steam Deck Y / Generic Y.
  No clipping, broken halo, inverted alpha or tint changes were seen. The intro bottom prompt bar was also
  checked: with Xbox style `Aceptar` shows B and `Atras` shows A, while the neutral select symbol stays native.
  The pause overlay and Rail-Yard Run frames contain no button-label glyphs in the scripted routes; no in-level
  tutorial prompt appeared in the captured frames (the game did not display one on the loaded saves).
- Auto-detection: the test machine exposes a physical Xbox 360 Controller (`SDL type xbox360`, `vid 045e pid 028e`);
  with `CRAFTED_GLYPHS=auto` (default) the log reported `pad xbox, glyphs xbox` and the map showed Xbox glyphs.
  Overriding `CRAFTED_GLYPHS=switch` with the same pad connected restored native Switch glyphs.
- Live F1 switching: with no `CRAFTED_GLYPHS` override, the Controls row switched Auto -> Switch -> DualSense ->
  Steam Deck -> Generic -> Xbox -> Auto in one run. Log lines: `glyphs: style switch: refreshed 1 tracked font
  atlas(es)`, then dualsense, steamdeck, generic, xbox; 0 validation/shader errors; `settings.ini` ended with
  `glyphs = auto`. Screenshots at each step showed the expected map icons; Auto (pad Xbox) matched explicit Xbox
  within 4 RGB units in the icon region.
- Integrity: `tools/build_shaders.py --check` RC 0; `tools/build_glyphs.py --check` OK (85 masks up to date);
  `--selftest` and `--probe-loader` 0 failures; `prefs_test.py` and `nvn_tex_test.py` passed; Blood `0.0.22`
  `25/25` passed (0 failed/refused); `CRAFTED_DESWIZZLE=check` 15,360 regions 0 differ (final build; 12,288/13,312
  in an earlier check); `CRAFTED_BIND_INC=check` 0 mismatches; `tools/check_content.py` RC 0.
- Performance (GTX 1650, 1080p 16:9, FSR 1 sharpness 80, Rail-Yard Run 2404 frames, window 1800-2404):

| Build / style | Mean fps | 1% low | p99 ms | Max ms | GPU mean ms |
|---|---|---|---|---|---|
| `671bce4` 60 FIFO default (FXAA, native Switch) | 60.0 | 47.6 | 21.00 | 22.78 | 4.73 |
| Phase 9 60 FIFO `auto` (physical Xbox pad -> Xbox glyphs) | 60.0 | 48.8 | 20.50 | 25.57 | 4.72 |
| Phase 9 60 FIFO `switch` (native) | 60.0 | 48.8 | 20.50 | 22.69 | 4.63 |
| `671bce4` unlimited default | 131.6 | 74.1 | 13.50 | 18.08 | 5.74 |
| Phase 9 unlimited `auto` (Xbox glyphs) | 155.7 | 100.0 | 10.00 | 21.29 | 4.89 |
| Phase 9 unlimited `switch` (native) | 155.5 | 100.0 | 10.00 | 19.47 | 4.98 |

Auto with active glyph replacement matches the native Switch path and the `671bce4` 60 FIFO baseline within
noise (mean 60.0 fps, 1% low 48.8 vs 47.6, p99 20.50 vs 21.00, GPU mean 4.72 vs 4.73 ms). One frame in the auto
60 FIFO run took 25.57 ms (the glyph atlas update copy) versus 22.78 ms baseline maximum and 22.69 ms in the
switch run; it stays below the 33.3 ms frame budget. Unlimited numbers are higher than the earlier baseline on the
same machine; auto and switch measured in the same session differ by 0.2 fps and 0.09 ms GPU, showing no cost from
the glyph substitution itself.

### Phase 9 known issues and pending edges

- Only native cells observed in captured routes are fingerprinted (A/B 56 and 32, Plus 42 and 36, X/Y 42). L/R/ZL/ZR,
  Minus, D-pad and stick prompt cells and alternate `NintendoExt003` codepoints were not drawn by the captured
  screens, so they remain native until probe rows are added from a new atlas dump. Artwork for all 17 actions is
  already generated for every style.
- The Rail-Yard Run in-level tutorial prompt was not reached by the scripted save routes; title, map, stage card,
  intro prompt bar and pause were checked. No in-level prompt glyph rendered incorrectly in the level captures.
- Physical hardware testing covered an Xbox 360 controller. DualSense, Switch Pro and Steam Deck sets were verified
  by manual override and the detection mapping by unit harness; no physical DualSense, Switch or Steam Deck pad was
  attached.
- The replacement assumes the single 1024x1024 R8 Slate font atlas update (full 1024x1024 buffer->texture copy).
  A second page, another size or format falls back to the native copy.
- The atlas is monochrome R8; icon colors come from the game's UI tint. The clean-room icons are coverage shapes
  and cannot carry per-button colors.
- Font atlas updates in non-switch styles upload one 1 MiB staged copy; one 25.57 ms frame appeared in the auto
  60 FIFO benchmark during an atlas update (table above).

## Phase 10 results (2026-12-28, v0.3.0 work in progress)

Objective: validate 1440p and 2160p outputs (including FSR 3.1 and DLSS fallback on non-RTX hardware), extend
`CRAFTED_SCENE_SCALE` up to `200%` with device-limit and VRAM budget safety, and add GPU tier graphics presets
in F1 and the launcher.

### Render scale up to 200% and VRAM budget hardening

- `runtime/gfx_res.c`: `scene_scale()` now uses `cfg_scene_scale()` (`50..200`, default `100`).
- `runtime/vk_texture.c`: added `render_scale_cap()` and `fit_scale_to_limits()` to clamp render scale uniformly
  against `maxImageDimension2D` and `maxViewportDimensions` for the active game aspect (preventing mixed-scale
  attachments, e.g. 32:9 2160p 200% clamps uniformly from x6.033 to x4.267). `create_tex()` now runs
  `oom_release()` + `vk_mem_collect()` synchronously on image-creation OOM before retrying, and adds an OOM-only
  `drop_dead()` reclamation stage for released image-only entries.
- `runtime/vk_scene.c` and `runtime/vk_smaa.c`: validate `maxImageDimension2D`, use dedicated VMA allocations for
  targets >= 16 MiB (so large resize/upscaler/SMAA images return to the driver immediately), handle partial
  allocation failures cleanly via `vk_oom_release()`, and track live/peak counts and bytes.
- `runtime/vk_memory.c`: added session peak VRAM tracking (`vram_peak_used`, `vram_peak_budget`) and extended
  `mem: vram frame ...` perf-trace lines with driver usage/budget, session peak, and SMAA/upscaler peaks.

### GPU tier presets (`Low`, `Balanced`, `High`, `Ultra`, `Custom`)

- Defined in `runtime/cfg_defaults.h` (`cfg_presets[]`, `cfg_preset_match()`, `cfg_preset_find()`), exposed as
  the first row (`Graphics preset` / `Preajuste grafico`) in F1 `Graphics` (`ROWS_MAX` 13 -> 14) and the
  launcher (`installer/src/prefs.c`), with Spanish strings in `runtime/menu_locale.h`.
- Derived on load (never overwrites manual settings on startup). Selecting a preset stages all 7 dependent keys
  and persists them to `settings.ini` on Apply/Save; editing any dependent row flips the selector to `Custom`:

| Preset | `SCENE_SCALE` | `UPSCALER` | `AA` | `DOF` | `SHADOWS` | `BLOOM` | `DYNAMIC_RES` |
|---|---|---|---|---|---|---|---|
| `Low` | 75 | `fsr` | `off` | `off` | `off` | `off` | `1` |
| `Balanced` | 100 | `fsr` | `fxaa` | `off` | `on` | `on` | `0` |
| `High` | 125 | `fsr3` | `smaa` | `full` | `on` | `on` | `0` |
| `Ultra` | 150 | `fsr3` | `smaa` | `full` | `on` | `on` | `0` |

### Gate 10 visual, VRAM and benchmark results (GTX 1650 4 GB)

- Visual capture gate (9 runs, 2220 frames, title + Rail-Yard Run + pause, 9 shots each): all 9 passed with
  `rc=0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`:
  - `1440p` FSR 1 FXAA (peak VRAM 1865 / 3545 MiB, 53%), FSR 1 SMAA (1956 / 3545 MiB, 55%, SMAA peak 123.9 MiB),
    FSR 3.1 (2328 / 3064 MiB, 76%, upscaler peak 55.0 MiB), DLSS fallback (2085 / 3547 MiB, 59%).
  - `2160p` FSR 1 FXAA (2938 / 3327 MiB, 88%), FSR 1 SMAA (3417 / 3328 MiB, 103%, eviction kept 0 errors, SMAA
    peak 269.5 MiB), FSR 3.1 (3164 / 3328 MiB, 95%, upscaler peak 116.6 MiB), DLSS fallback (2989 / 3328 MiB, 90%).
  - `1080p` `CRAFTED_SCENE_SCALE=200` (2582 / 3346 MiB, 77%, 0 errors).
- Benchmarks (GTX 1650, FSR sharpness 80, Rail-Yard Run 2404 frames, window 1800-2404, no `--shot`):

| Run | Mean fps | 1% low | p99 ms | Max ms | GPU f1800 / f2400 ms | Peak VRAM MiB |
|---|---|---|---|---|---|---|
| `1080p` 60 FIFO FSR 1 (vs `6a4aced` 60.0) | 60.0 | 46.0 | 21.75 | 28.12 | 4.56 / 5.08 | 1537 / 3547 (43%) |
| `1440p` 60 FIFO FSR 1 | 60.0 | 41.2 | 24.25 | 26.43 | 8.40 / 9.38 | 2078 / 3547 (59%) |
| `1440p` unlimited FSR 1 | 88.8 | 54.8 | 18.25 | 26.41 | 8.61 / 9.99 | 2031 / 3547 (57%) |
| `1440p` 60 FIFO FSR 3.1 | 58.6 | 29.0 | 34.50 | 39.27 | 14.45 / 15.26 | 2330 / 3547 (66%) |
| `1440p` unlimited FSR 3.1 | 57.5 | 32.8 | 30.50 | 43.70 | 14.82 / 15.70 | 2277 / 3547 (64%) |
| `2160p` unlimited FSR 1 | 40.6 | 31.7 | 31.50 | 58.94 | 19.30 / 23.06 | 2650 / 3377 (78%) |
| `2160p` unlimited FSR 3.1 | 26.6 | 21.9 | 45.75 | 96.81 | 33.63 / 35.49 | 3137 / 3430 (91%) |
| `1080p` unlimited `SCENE_SCALE=150` | 75.7 | 38.8 | 25.75 | 29.12 | 10.80 / 11.80 | 2168 / 3547 (61%) |
| `1080p` unlimited `SCENE_SCALE=200` | 46.3 | 33.9 | 29.50 | 54.26 | 17.77 / 20.96 | 3143 / 3448 (91%) |

- Integrity: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings; `tools/build_shaders.py --check` RC 0;
  `tools/build_glyphs.py --check` OK (85 masks); `--selftest` and `--probe-loader` 0 failures; `prefs_test.py`
  and `nvn_tex_test.py` passed; `CRAFTED_DESWIZZLE=check` 0 differ; `CRAFTED_BIND_INC=check` 0 mismatches;
  `tools/check_content.py` RC 0.

### Phase 10 known issues and pending edges

- DLSS hardware execution could not be tested on the GTX 1650 (no RTX Tensor cores); fallback to FSR/game upscale
  at 1440p and 2160p was verified clean with 0 errors.
- Above `100%` render scale (`150%`/`200%`), `vk_exec_draw.c` and `vk_scene_upscale()` bypass FSR 1 / FSR 3.1 /
  DLSS because the 3D scene exceeds output dimensions; downsampling is handled by the game's bilinear pass (or
  SMAA blit).
- On 4 GB GPUs, `2160p` with SMAA briefly exceeds driver budget (103% peak, 3417 / 3328 MiB) before eviction
  stabilizes; `2160p` `200%` with SMAA + DoF `full` is intended for 6-8 GB+ GPUs.

## Phase 11 results (2026-12-28, v0.3.0 work in progress)

Objective: unify F1 overlay and Windows launcher UI strings under clean EN/ES string tables with automatic
English fallback, OS locale auto-detection, live switching, and automated key-parity tests.

### Runtime F1 unified string table

- `runtime/locale.h` (new, header-only): 213 `LocaleEntry { key, en, es }` entries (213 unique keys, 213 EN /
  213 ES, 0 empty strings, 0 em-dashes or middle dots). Covers all F1 tabs, rows, choices, help texts, action
  rows, control remapping, dialogs, restart notices, and dynamic value suffixes (`Custom`, `On, now N%`,
  `Display (N FPS)`, `(using FSR 1)`, `(got ...)`, `(unavailable)`), including all Phase 1, 2, 4, 9, and 10
  settings.
- `runtime/menu_locale.h` is now a compatibility shim over `runtime/locale.h`; `runtime/menu.c` routes all F1
  draws through `locale_t` / `locale_en`.
- `CRAFTED_UI_LANG` (`auto`, `en`, `es`, default `auto`) added in `cfg_defaults.h`, `cfg.h`, `settings_schema.c`,
  and `settings_model.c` as a live `Interface language` row in General without disturbing the 14 NACP game
  language codes in `CRAFTED_LANG`. Resolution order: explicit `CRAFTED_UI_LANG` wins; else explicit
  `CRAFTED_LANG` (`es`/`es-419` -> ES, other explicit -> EN); else `auto` follows OS UI language (`es*` -> ES,
  fallback EN).

### Windows launcher EN/ES string table and tests

- `installer/src/locale.h` (new, header-only): 354 EN / 354 ES keys covering sidebar, Home cards, Game files,
  Settings chrome, Launcher tab, Safe Display, modals, toasts, file dialog filters, task steps, error/notice
  messages, and all schema labels/choices/help texts.
- Syncs with `CRAFTED_LANG` / `CRAFTED_UI_LANG` in `settings.ini` and detects Windows UI language via
  `GetUserDefaultUILanguage()` when `auto`. UTF-8 rendering via `draw.c` and Baloo 2 SemiBold covers all
  Spanish accents and `ñ` without mojibake.
- `tests/launcher/prefs_test.c`: added `CRAFTED_LANG` resolution, alias canonicalization, `settings.ini`
  round-trip, and automated parity checks (354 keys, 0 missing, 0 empty, 0 forbidden chars, 0 format-specifier
  mismatches).

### Gate 11 verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` compiled with 0 warnings (no build-script changes required).
- Visual F1 captures (`C:\research\p11\f1_en` and `f1_es`, 1920x1080): `Display`, `Graphics`, `Audio`, and
  `Controls` tabs captured in both EN and ES with `rc=0`, `validation errors 0`, `shader failures 0`, clean
  layout and no clipping.
- Integrity: `prefs_test.py` passed (`locale table: 354 keys, 0/0/0/0 errors`), `nvn_tex_test.py` passed,
  `tools/build_shaders.py --check` RC 0, `tools/build_glyphs.py --check` OK (85 masks), `--selftest` and
  `--probe-loader` 0 failures, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Item 12 results (2026-12-28, Low VRAM protection < 4 GB, issue #2)

Objective: protect GPUs with less than 4 GB of VRAM without degrading 4 GB GPUs, add preventive VRAM-budget
scale-down with hysteresis, and provide structured diagnostics plus a friendly EN/ES dialog on
`VK_ERROR_DEVICE_LOST`.

### Implementation

- **Startup `< 4 GB` detection** (`runtime/vk_memory.c`, `runtime/vk_device.c`, `runtime/cfg.c/.h`): queries
  `DEVICE_LOCAL` heap total and `VK_EXT_memory_budget` at init. Threshold is `device_local_heap < 3840 MiB`
  (a real 4 GiB GTX 1650 reports 4149 MiB heap / ~3543 MiB WDDM budget and does not falsely trigger). When
  `< 3840 MiB` and the user has no explicit graphics overrides in `settings.ini` or environment, runtime-only
  overrides (`cfg_override_set()`, never written to `settings.ini`) apply `SCENE_SCALE=75`, `UPSCALER=fsr`,
  `AA=off`, `DOF=off`, `DYNAMIC_RES=1`. Opt-in `CRAFTED_TEST_VRAM_CAP_MB` caps heap and budget for testing.
- **Preventive scale-down with hysteresis** (`runtime/gfx_res.c`, `runtime/vk_memory.c`, `runtime/vk_texture.c`):
  samples every 8 presents; steps down by `0.88x` after 12 consecutive samples >= `91%` (cooldown 24 samples),
  and restores only after 24 consecutive samples < `78%` (cooldown 16 samples). Bounds dynamic resolution
  scale-up via `vram_ceiling`.
- **Friendly `VK_ERROR_DEVICE_LOST`** (`runtime/vk_device.c`, `runtime/oom.c`, `runtime/locale.h`,
  `installer/src/locale.h`): logs structured diagnostics (GPU, VRAM used/budget/peak, window size, scene scale,
  last step), shows a localized UTF-16 `MessageBoxW` (skipped in headless/automated runs), flushes saves, and
  exits cleanly. Opt-in `CRAFTED_TEST_DEVICE_LOST=1` triggers the handler at present 1.

### Verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Simulated tests on GTX 1650 (`C:\research\item12\test_item12.py`):
  - `2048 MiB` and `3072 MiB` clean profiles: Low VRAM profile applied, 0 errors.
  - `2048 MiB` with `scene_scale = 90` in `settings.ini`: manual settings preserved, 0 errors.
  - Normal 4 GB GTX 1650 (4149 MiB heap / 3543 MiB budget): Low VRAM mode not triggered.
  - `384 MiB` pressure test (320 frames): preventive scale-down `100% -> 88%` at 95% usage, 0 errors.
  - `CRAFTED_TEST_DEVICE_LOST=1` (EN and ES): diagnostics logged, clean exit `rc=0`.
- Non-regression benchmarks (GTX 1650, Rail-Yard Run 2404 f, 1800-2404, FSR 1 80):
  - `1080p 60 FIFO`: 60.0 fps mean, 1% low 42.1, p99 23.75 ms, GPU 6.19/6.80 ms, VRAM peak 1547 / 3534 MiB (44%).
  - `1440p 60 FIFO`: 58.2 fps mean (one isolated 103.49 ms hitch), GPU 9.48/10.47 ms, VRAM peak 2092 / 3534 MiB (59%).
- Integrity: `--selftest` and `--probe-loader` 0 failures, `prefs_test.py` (`356 keys, 0/0/0/0 errors`),
  `nvn_tex_test.py` OK, `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (85 masks), Blood
  `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check` 0 differ, `CRAFTED_BIND_INC=check` 0 mismatches,
  `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Item 10 results (2026-12-28, in-game "Report a problem" diagnostic bundle)

Objective: add a privacy-safe diagnostic report generator in `F1 -> General` that packages system info,
sanitized settings, and recent logs into a GitHub-ready `.zip` without ever including game files, saves,
keys, or unredacted Windows usernames.

### Implementation

- `runtime/diag_bundle.h` and `runtime/diag_bundle.c`: pure-C atomic ZIP Store writer with zlib CRC-32,
  writing `profile/reports/craftedrecomp-report-YYYYMMDD-HHMMSS.zip`. Strict whitelist: `system_info.txt`,
  sanitized `settings.ini`, up to 8 recent `.log`/`.txt` files (last 512 KiB each), and `README_ATTACH.txt`
  (EN/ES). Case-insensitive `%USERPROFILE%` redaction across all copied text; sensitive key/path lines omitted
  from `settings.ini`.
- `runtime/settings_schema.h/.c` and `runtime/menu.c`: added `Report a problem` / `Informar de un problema`
  action row in `F1 -> General` with a non-blocking 8 s notice banner displaying the generated filename.
- `runtime/locale.h` (219 keys) and `installer/src/locale.h` (360 keys): 100% EN/ES parity verified by
  `tests/launcher/prefs_test.c`.
- `tests/diag_bundle_test.py`: automated privacy and integrity test with decoy `prod.keys`, `save/Slot00`,
  `romfs/dummy.pak`, `.nsp`, `.xci`, and `C:\Users\TestUserName\...` paths confirming `testzip() is None`,
  whitelisted entries only, and 0 username/decoy leaks.

### Verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Live F1 test (1080p, EN and ES, `C:\research\item10\live_report_test.py`): both runs created valid zips
  (`testzip=None`, entries `system_info.txt`, `settings.ini`, `README_ATTACH.txt`, `username_leaks=[]`) and
  rendered the localized notice banner cleanly without disrupting the session.
- Integrity: `prefs_test.py` (`360/219` keys, `0/0/0/0` errors), `diag_bundle_test.py` OK, `nvn_tex_test.py`
  OK, `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (85 masks), `--selftest` and
  `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check` 0 differ,
  `CRAFTED_BIND_INC=check` 0 mismatches, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Item 4 closure results (2026-12-28, Aniso 16x, Sharpening, Vignette, Background Blur audit)

Objective: complete Item 4 with live Anisotropic Filtering up to 16x in Vulkan, independent 1.0.1 CVar
discovery for Sharpening and Vignette, and an empirical audit of Background Blur.

### 1.0.1 CVars discovered (clean room, from local `exefs/main`)

Method: decompressed local `exefs/main` (NSO0), scanned UTF-32LE CVar strings, resolved ADRP+ADD/LDR xrefs,
disassembled registration and consumer blocks with Capstone, and verified live reads/writes and visual deltas
with runtime probes.

| CVar | Type | `TConsoleVariableData` slot | Default / game value | Setting |
|---|---|---|---|---|
| `r.Tonemapper.Sharpen` | `float` | `main+0x68a8bb0` (`main+0x1655fac`) | `0.0` / `0.0` | `CRAFTED_SHARPEN` (`0..100`, default `0`) |
| `r.Tonemapper.Quality` | `int32` | `main+0x6907468` (`main+0x2320d28`) | `5` / `2` | `CRAFTED_VIGNETTE` (`on` default / `off` -> `1`) |

- `r.Tonemapper.Quality`: game scalability sets `5 -> 2` (Vignette on; FilmShadowTint, Grain and GrainJitter
  already off). Setting `Quality=1` for `CRAFTED_VIGNETTE=off` disables only vignette while keeping ACES filmic
  tonemapping (`r.TonemapperFilm=1`) and FilmContrast intact (radial brightness delta `+1.24` center to
  `+40.26` outer edge).
- **Background blur audit:** outside the pause menu, background blur is 100% `r.DepthOfFieldQuality` (already
  exposed via `CRAFTED_DOF`). Pause-menu blur is Slate `UBackgroundBlur` in `Pause.uasset` (independent of
  `CRAFTED_DOF`). No dedicated `r.Vignette` or separate background-blur CVar exists in 1.0.1; no fake toggle
  was added.

### Vulkan Anisotropic Filtering (`CRAFTED_ANISO`)

- `runtime/vk_device.c`, `runtime/vk_texture.c`, `runtime/vk.h`: explicitly enables `samplerAnisotropy` and
  clamps to `min(16, limits.maxSamplerAnisotropy)`. Override applies strictly to 2D linear mipmapped samplers
  with repeat/mirrored-repeat on all 3 axes, no compare mode, no reduction filter, and no border color
  (excluding shadow maps, point/nearest, 1D/3D LUTs, and non-mipmapped UI/font samplers).
- Live switching on F1 Apply: `vk_sampler_gen()` detects live `CRAFTED_ANISO` changes, retires old `VkSampler`s
  safely until `vk_texture_shutdown()`, and bumps `samp_gen`.
- `runtime/settings_schema.h/.c`, `runtime/cfg*`, `runtime/locale.h` (223 keys), `installer/src/locale.h`
  (364 keys), `installer/src/prefs.c`, `tests/launcher/prefs_test.c`: `ROWS_MAX` bumped 14 -> 16 (Graphics has
  15 rows), 100% EN/ES parity (`0/0/0/0` errors).

### Verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Visual captures (5 runs, 2220 f, 9 shots each, 1080p Aniso `game`/`16x`, `Sharpen 100`, `Vignette off`, and
  1440p `16x` + `Sharpen 50` + `Vignette off`): all 5 passed with `rc=0`, `validation errors 0`,
  `shader failures 0`, `draws skipped 0`.
- Benchmarks (GTX 1650, 1080p, FSR 1 80, Rail-Yard Run 2404 f, window 1800-2404, no `--shot`):
  - `60 FIFO game`: 60.0 fps, 1% low 46.5, p99 21.50 ms, max 23.30 ms, GPU 4.97/5.26 ms.
  - `60 FIFO 16x`: 59.9 fps, 1% low 36.7, p99 27.25 ms, max 57.84 ms, GPU 4.89/5.41 ms (~0 ms GPU cost).
  - `unlimited game`: 138.8 fps, 1% low 88.9, p99 11.25 ms, max 22.27 ms, GPU 5.25/5.53 ms.
  - `unlimited 16x`: 144.6 fps, 1% low 90.9, p99 11.00 ms, max 14.83 ms, GPU 4.88/5.81 ms.
- Integrity: `--selftest` and `--probe-loader` 0 failures, `prefs_test.py` (`364/223` keys, `0/0/0/0`),
  `nvn_tex_test.py` OK, `diag_bundle_test.py` OK, `build_shaders.py --check` RC 0, `build_glyphs.py --check`
  OK (85 masks), Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check` 0 differ, `CRAFTED_BIND_INC=check`
  0 mismatches, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase A results (2026-12-28, Install-time shader precompilation and `--prewarm-pipelines`)

Objective: extract and pre-translate all unique Maxwell shader stages from `PJ033-Switch.pak` at install time
into an indexed, per-entry zlib-compressed pack (`TKSPB001`) with strict `.use` mask equivalence in the runtime,
plus a headless `--prewarm-pipelines` CLI mode and installer progress/ETA/skip/resume UX.

### Clean-room `PJ033-Switch.pak` format and `TKSPB001` pack

- `tools/precompile_shaders.py`: clean-room UE4 v4 `.pak` reader (footer SHA-1 check, stored and multi-block zlib
  entries) scanning `.uexp` (2,669 material entries) and `GlobalShaderCache-GLSL_SWITCH.bin`. Discovered
  **23,497 unique Maxwell stages** (18,221 FS, 5,029 VS, 232 CS, 15 GS).
- Translates via persistent `CraftedRecomp_xlate.exe --serve` workers (`sbuf_align=16`, `reduced=true`, zero
  152-byte `GfxShaderAnswers`), deriving 20-byte `TKUM` `.use` masks. Supports append-only `<out>.ckpt`
  checkpoint/resume every 500 shaders and flushed `SCAN`/`PRECOMPILE` progress lines with ETA.
- `TKSPB001` format: 88-byte header (`magic`, `version=1`, `count`, `flags`, `xlate_id[64]` ASCII hex) + sorted
  64-byte index entries `(code_hash[32], stage, payload_flags, offset, comp_size, raw_size, spv_size, res_size)`
  + per-entry zlib-compressed payloads (`[u32 answers_size][u32 use_size][answers][use][spv][res_json]`).
- Full real precompilation on Ryzen 5 4600H (K=8): **23,497/23,497 stages** in **211.6 s (~3.5 min)**, **0
  failures**, final pack **206,036,920 B (196.5 MiB)**, runtime index RAM **1.50 MiB**.

### Runtime fast-path, `--prewarm-pipelines`, and installer integration

- `runtime/gfx_shader.h` and `runtime/gfx_shader.c`: opens `<profile>/shader-cache/shader-prebuilt.pack`,
  validates `xlate_id` and `flags`, binary-searches by `(code_hash, stage)`, decompresses on demand, and
  enforces **100% exact `.use` masked `GfxShaderAnswers` equivalence** before returning a hit (falling back
  transparently to on-demand translation on any `.use` mismatch).
- `runtime/main.c`: added headless `--prewarm-pipelines` CLI mode (`RC=0` no-op when no `pipeline-keys.bin`).
- `installer/src/tasks.c`, `installer/src/main.c`, `installer/src/locale.h`: optional post-install precompilation
  step with live progress bar, ETA, **Skip / Omitir** button (terminates child cleanly, keeps `.ckpt` for resume,
  leaves game playable), non-fatal `--prewarm-pipelines` call, and 9 new EN/ES keys (`373` total, `0/0/0/0`).

### Gate A verification (GTX 1650 4 GB, 1080p 60 FIFO, FSR 1 80, Rail-Yard Run 2404 f, no `--shot`)

| Run | Wall time | Prewarm shaders | 1% low | p99 ms | Max ms | Frames >25 / >50 / >100 ms | Errors |
|---|---:|---:|---:|---:|---:|---|---|
| Cold (no pack) | 123.5 s | 17,908 ms (total 18.55 s) | 18.8 fps | 53.25 | 94.29 | 970 / 16 / 0 | 0 |
| Precompiled (`TKSPB001`) | 91.6 s | 1,586 ms (total 1.82 s) | 22.7 fps | 44.00 | 91.71 | 699 / 3 / 0 | 0 |

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- `--prewarm-pipelines`: `prewarm_empty` `rc=0` (0.24 s); `prewarm_keys` `rc=0` (0.04 s).
- Integrity: 11/11 Python tests (`prefs_test.py` `373` keys `0/0/0/0`, `precompile_shaders_test.py` 5/5,
  `nvn_tex_test.py`, `diag_bundle_test.py`, `game_profile*`, `xlate_smoke.py`, `extract_test.py`,
  `audit_exefs_test.py`, `hostenv_test.py`, `check_content_test.py`), `build_shaders.py --check` RC 0,
  `build_glyphs.py --check` OK (85 masks), `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22`
  `25/25 passed`, `CRAFTED_DESWIZZLE=check` 0 differ, `CRAFTED_BIND_INC=check` 0 mismatches,
  `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase B results (2026-12-28, Local Multiplayer 2P co-op and 3P/4P 1.0.1 audit)

Objective: deliver rock-solid local 2-player co-op across SDL gamepads and keyboard, clean
`ShowControllerSupport` HLE, live `CRAFTED_P2_INPUT` configuration in F1 and the launcher, and a
time-boxed clean-room feasibility audit of 3P/4P in Update 1.0.1.

### Step B1: Multi-player input, Npad slots, and `CRAFTED_P2_INPUT`

- `runtime/input.h`, `runtime/input.c`: expanded internal player slot management to `INPUT_MAX_PLAYERS = 4`
  with independent per-player button latches, stick axes, hot-plug/disconnect reconciliation, and per-slot
  SDL gamepad handles (ready for per-player rumble). Added live `CRAFTED_P2_INPUT` modes:
  - `auto` (default): 2+ SDL gamepads assign P1 and P2 automatically; with 1 gamepad, keyboard stays merged
    into P1 and P2 stays disconnected (preserving 1P behavior).
  - `gamepad`: P2 binds only to a second SDL gamepad; keyboard stays on P1.
  - `keyboard`: keyboard routes exclusively to P2 while P1 uses its gamepad.
  - `off`: strict 1P mode (slots 1..3 disconnected).
  - Added `CRAFTED_TEST_P2=1` and `P2:` input-script prefix for automated 2P verification.
- `runtime/ov_hid.c`: multi-slot Npad support (`NpadId` 0..3 as FullKey, `0x20` as Handheld for P1),
  dynamic join/leave (`GetNpadStyleSet` / `GetNpadState` / `DisconnectNpad`), and clean
  `ShowControllerSupport` HLE (`_ZN2nn3hid21ShowControllerSupportEPNS0_27ControllerSupportResultInfoERKNS0_20ControllerSupportArgE`)
  returning Result `0` immediately with `player_count` clamped to `[min, max]` (or `0` for clean cancel
  when fewer than `min` players are connected).
- `runtime/cfg_defaults.h`, `runtime/cfg.h`, `runtime/cfg.c`, `runtime/settings_schema.h`,
  `runtime/settings_schema.c`, `runtime/settings_model.c`, `runtime/ui_locale.h`, `installer/src/prefs.c`,
  `installer/src/locale.h`, `tests/launcher/prefs_test.c`: added live `Player 2 input` row in `F1 -> Controls`
  and the launcher with full EN/ES parity (`377` launcher keys, `227` runtime keys, `0/0/0/0` errors).

### Step B2: 1.0.1 3P/4P feasibility audit (NO-GO)

Clean-room static audit of local Update `1.0.1` (`main`, build `44ae9fd12897c7028bdc393bb0d833d3`, base
`0x7000000000`) concluded **NO-GO** for 3P/4P in Phase B:

- Hard 2-player clamp at `main+0x6f99e0` (`fn 0x6f98b4`): `ldr w8,[x19,#0x3cc]; sub w8,w8,#1; cmp w8,#1; b.hi main+0x6f9a54`.
  Only counts in `{1, 2}` enter the `ShowControllerSupport` wrapper path (`main+0x54c19c`, `main+0x6f9b4c`).
- Although `EPlayerID` reflection lists `Player1..Player4` (`main+0x4a5f792..0x4a5f7db`), gameplay, UI,
  animation, ride/carry, goal demos, and camera are structurally hard-wired for 2 players: fixed 2-slot HUD
  widgets (`PlayerIcon00/01`, `PlayerNumIcon00/01`, `PlayerNumPicture00/01`), paired members
  (`meshComponentPlayer1_/2_`, `Player1Animation/Player2Animation`, `player1AttachActor_/player2AttachActor_`),
  2-player ride sockets (`SinglePlayerRideSocket_`, `DoublePlayerFrontRideSocket_`,
  `DoublePlayerRearRideSocket_`), and 2-player goal demos (`Single/Multi_00/Multi_01` only).
- Phase B therefore ships verified 2P co-op without unstable 3P/4P patches.

### Gate B verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Live 2P co-op script (`CRAFTED_TEST_P2=1`, `CRAFTED_P2_INPUT=auto`, 1,900 frames): `RC=0`, `0` Vulkan/shader
  errors, confirmed `hid: player 2 connected (NpadId 1, style full-key)` and independent simultaneous P1/P2
  stick and button inputs (`hid: buttons` and `hid: player 2 buttons` logged independently).
- 1P non-regression (`1080p 60 FIFO`, 2,404 f, window 1800-2404): `RC=0`, `clean=True`, GPU `4.94/4.21 ms`.
- Integrity: 11/11 Python tests (`prefs_test.py` `377/227` keys `0/0/0/0`, `precompile_shaders_test.py`,
  `nvn_tex_test.py`, `diag_bundle_test.py`, `game_profile*`, `xlate_smoke.py`, `extract_test.py`,
  `audit_exefs_test.py`, `hostenv_test.py`, `check_content_test.py`), `build_shaders.py --check` RC 0,
  `build_glyphs.py --check` OK (85 masks), `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22`
  `25/25 passed`, `CRAFTED_DESWIZZLE=check` 0 differ, `CRAFTED_BIND_INC=check` 0 mismatches,
  `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase C results (2026-12-28, Per-player rumble and DualSense HD Rumble via RenHDrum)

Objective: route Switch `nn::hid` vibration per player slot (`NpadId` 0..3 and `0x20` handheld), integrate
upstream **RenHDrum** (`trzz1214/RenHDrum`, MIT) as a pure C DualSense HD Rumble backend (USB 4-channel
haptics and Bluetooth HID `0x32` with CRC-32), fall back seamlessly to standard per-player SDL rumble on
other controllers, and expose live `CRAFTED_HD_RUMBLE` (`auto`/`off`) in F1 and the launcher.

### Upstream RenHDrum integration and DualSense backend

- Upstream source: `https://github.com/trzz1214/RenHDrum`, commit `546460844ae0c29d702849a2982ef76ad7a3afb0`
  (`v0.8.1-3-g5464608`), MIT OR Apache-2.0 (MIT option used). Upstream licenses, `UPSTREAM.txt`, reference
  sources, and golden waveforms are stored under `THIRD_PARTY/renhdrum/` and credited in
  `THIRD_PARTY_NOTICES.md` and `README.md`.
- `runtime/hd_rumble.h`, `runtime/hd_rumble.c`: pure C port of RenHDrum's DualSense dual-band synthesizer
  (no Rust/Cargo required in the end-user toolchain), 4-channel 48 kHz USB haptic buffer formatting
  (`ch0/ch1 = 0.0f`, `ch2/ch3 = L/R`), SDL3 USB haptic endpoint discovery that skips the default audio device
  and `CRAFTED_OUTPUT_DEVICE`, upstream-exact 142-byte Bluetooth HID `0x32` report packing with `0xA2`-seeded
  CRC-32 at bytes `138..141` (plus 78-byte `0x31` helper), rate-limited Bluetooth worker thread, and safe
  `0`-return fallback without log spam.
- `tests/hd_rumble_test.py`: C harness compiled with `-DHD_RUMBLE_TEST_HARNESS`; **54,875 checks, 0 failures**,
  golden waveform max diff `2.4e-06`, silent `0x32` CRC `0x26E20C96`.

### Per-player routing, config, F1/launcher UI, and localization

- `runtime/ov_hid.c`: vibration handles encode real player slots (`0..3` full-key, `0x20` handheld);
  `GetVibrationDeviceHandles`, `SendVibrationValue`, `detail::SendVibrationValues`, `GetVibrationDeviceInfo`,
  `InitializeVibrationDevice`, and `detail::GetActualVibrationValue` all operate per player slot.
- `runtime/input.h`, `runtime/input.c`: background rumble worker dispatches per player slot using live
  `CRAFTED_RUMBLE` (`0..100`) and `cfg_hd_rumble()`; detects DualSense (`SDL_GAMEPAD_TYPE_PS5` or Sony
  `0x054C` PID `0x0CE6`/`0x0DF2`), routes to `hd_rumble_send` with instant fallback to per-player
  `SDL_RumbleGamepad`, and guarantees clean `(0, 0)` stop on disconnect, focus loss, pause, or shutdown.
- `runtime/cfg_defaults.h`, `runtime/cfg.h`, `runtime/cfg.c`, `runtime/settings_schema.h/.c`,
  `runtime/settings_model.c`, `runtime/ui_locale.h`, `installer/src/prefs.c`, `installer/src/locale.h`,
  `tests/launcher/prefs_test.c`: added live `CRAFTED_HD_RUMBLE` (`auto`/`off`) next to `CRAFTED_RUMBLE` in
  `F1 -> Controls` and the launcher (`379` launcher keys, `229` runtime keys, `0/0/0/0` errors).

### Gate C verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Harness: `tests/hd_rumble_test.py` `54,875 checks, 0 failures`.
- Live 2P + physical Xbox 360 hardware (`CRAFTED_TEST_P2=1`, `CRAFTED_HD_RUMBLE=auto`, `CRAFTED_RUMBLE=100`,
  1,900 frames): `RC=0`, `0` Vulkan/shader errors, `0` audio underruns (`audout: closed after 0 samples, 0
  underruns`), confirmed `hid: player 1 rumble active (backend sdl)` and `input: first rumble, low 1503 high
  578 of 65535` on Xbox 360 (`045e:028e`) plus independent P2 inputs and clean exit stop.
- Note: no physical DualSense was attached to this test machine; DualSense USB 4-channel and Bluetooth HID
  `0x32` synthesis and packet framing were verified via the upstream golden waveform and protocol harness.
- Integrity: 12/12 Python tests, `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (85 masks),
  `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check`
  0 differ, `CRAFTED_BIND_INC=check` 0 mismatches, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase D results (2026-12-28, Input, Glyphs, Legion Go, and Ultrawide Polish)

Objective: add Lenovo Legion Go / Legion Go 2 SDL detection and clean-room glyph set, full mouse
navigation in the F1 overlay, remaining glyph atlas probe coverage, and a time-boxed 1.0.1 audit of
cutscene 16:9 pillarboxing plus 21:9/32:9 side-culling and HUD checks.

### Input, Legion Go, and F1 mouse navigation

- `runtime/input.h`, `runtime/input.c`: added `INPUT_PAD_LEGIONGO` with automatic SDL detection for
  Lenovo Legion Go / Legion Go 2 (Lenovo VID `0x17EF` PIDs and `"Legion Go"` / `"Legion Controller"`
  names, preserving Xbox fallback in generic XInput mode).
- `runtime/menu.c`: full mouse navigation in the `F1` overlay (tab/row/button hover highlight, left-click
  to select tabs, activate buttons, or step values forward, right-click to step backward, mouse wheel
  scrolling on long lists) without interfering with gamepad play.

### Clean-room `legiongo` glyph set and atlas coverage

- `tools/build_glyphs.py`, `runtime/assets/glyphs/legiongo/`, `runtime/vk_glyphs_data.h`,
  `runtime/vk_glyphs.h`, `runtime/vk_glyphs.c`: generated 17 clean-room procedural `legiongo` masks
  (`102` total masks across all sets; `tools/build_glyphs.py --check` RC `0`) and wired `legiongo`
  (aliases `legion`, `legiongo2`, `lenovo`) plus `INPUT_PAD_LEGIONGO` mapping in `vk_glyphs.c`, keeping
  `0` GPU cost in `switch` mode.
- `runtime/cfg.h`, `runtime/settings_schema.c`, `runtime/ui_locale.h`, `tests/launcher/prefs_test.c`:
  added `Legion Go` choice to `CRAFTED_GLYPHS` in `F1 -> Controls` and the launcher (`379` launcher keys,
  `230` runtime keys, `0/0/0/0` errors).

### Ultrawide cutscene pillarbox audit (NO-GO) and 21:9 / 32:9 verification

- Clean-room 1.0.1 cutscene signal probe (`C:\research\phaseD\cutprobe.log`) inspected runtime demo/cutscene
  state flags across title, map, stage select, intro, and gameplay; within the 25-minute time-box, no
  zero-false-positive cutscene-only flag was isolated, so `CRAFTED_CUTSCENE_PILLARBOX` is closed as
  **NO-GO** (no fragile toggle added).
- Captured 9-screen sets (`title`, `map`, `stage`, `shades`, `intro`, `level_a`, `level_b`, `level_c`,
  `pause`) in both `21:9` (`C:\research\phaseD\shots_uw219`) and `32:9` (`C:\research\phaseD\shots_uw329`)
  with `0` Vulkan/shader errors.

### Gate D verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Live `CRAFTED_GLYPHS=legiongo` run (950 frames, 1080p): `RC=0`, confirmed `glyphs: first match: font
  atlas 1024x1024 R8 hash 99d9d32661ca8d31, style legiongo, 1 cell(s) replaced`, `0` errors.
- Integrity: 12/12 Python tests (`prefs_test.py` `379/230` keys `0/0/0/0`, `hd_rumble_test.py`,
  `precompile_shaders_test.py`, `nvn_tex_test.py`, `diag_bundle_test.py`, `game_profile*`, `xlate_smoke.py`,
  `extract_test.py`, `audit_exefs_test.py`, `hostenv_test.py`, `check_content_test.py`),
  `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (102 masks), `--selftest` and
  `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check` `5,120` regions
  `0 differ`, `CRAFTED_BIND_INC=check` `0 mismatches`, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Issue #4 fixes and Phase E results (2026-12-28)

### GitHub Issue #4 (`Jusabi`, `v0.3.1`, RTX 4070 Ti `621.47`)

- **Bug B (fixed, `runtime/vk_scene.c`)**: `vk_scene_upscale()` previously ran FSR 3.1 temporal upscaling
  on near-native targets (`1913x1080 -> 1920x1080` in 16:9 and `2552x1080 -> 2560x1080` in 21:9 at
  `SCENE_SCALE=100`) using camera-only motion vectors, causing visible ghosting on moving objects (eggs,
  Yoshi, enemies). Fixed by requiring output dimensions `>= 1.05x` the 3D picture rect on both axes before
  invoking temporal upscaling (logging `vk: FSR 3.1 bypassed` once), while `SCENE_SCALE=85` continues to
  upscale cleanly.
- **Bug C (fixed, `runtime/vk_texture.c`)**: in `slot_resolve()`, falling back to a released key-matched
  entry when `pos == UINT32_MAX` omitted `entry_live(own)`, preventing `takeback_storage()` from re-uploading
  CPU-rewritten texture streamer storage after a GPU write. Fixed by calling `entry_live(own)` in that
  fallback path.
- **Bug A (unproven locally, no speculative patch)**: full tails of both user logs (`C:\research\issue4\`)
  showed zero frames rendered for 8m09s after focus loss in 3440x1440 fullscreen @ 240.09 Hz mailbox with
  zero Vulkan/device/OOM errors and clean window exit. Did not reproduce on local GTX 1650/180 Hz; left
  unpatched per the no-guessing rule.

### Phase E: Steam Deck preset, Linux/Proton updates, and RecompLauncher staging

- `runtime/cfg_defaults.h`, `runtime/cfg.h`, `runtime/cfg.c`, `runtime/settings_schema.c`,
  `runtime/settings_model.c`, `tests/launcher/prefs_test.c`: added the `Steam Deck` (`800p 60`) preset
  (`CRAFTED_SCENE_SCALE=80`, `fsr`, `fxaa`, `dof=off`, `shadows=on`, `bloom=on`, `dynamic_res=0`) in
  `F1 -> Graphics`, the launcher, and the Linux `cfg_deck_defaults[]` auto-detection table (read-only,
  never overwrites `settings.ini`).
- `installer/src/plat_linux.c`, `tools/package_linux.py`, `tools/setup_linux.sh`, `docs/linux-handheld.md`:
  updated Linux/Proton packaging and setup scripts for `v0.3.x`/`v0.4.0` (`yoshi_game` binary name, SMAA and
  RenHDrum licenses, `--prebuilt PACK` with `TKSPB001` validation, `pthread_once` libcurl init). All Linux
  checks were static on Windows (`py_compile`, `bash -n`, `sh -n`); real SteamOS/Bazzite hardware runs remain
  pending.
- `docs/recomp-launcher/`: local staging manifest (`manifest.json`, `recomplauncher.json` validated against
  Draft 7 `format: 1` schema, `DRAFT_SUBMISSION.md`), not submitted externally.

### Combined Gate verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Integrity: 12/12 Python tests (`prefs_test.py` `379/230` keys `0/0/0/0`), `build_shaders.py --check` RC 0,
  `build_glyphs.py --check` OK (102 masks), `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22`
  `25/25 passed`, `CRAFTED_DESWIZZLE=check` `8,192` regions `0 differ`, `CRAFTED_BIND_INC=check`
  `0 mismatches`, `audout` `0` underruns, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase F results (2026-12-28, 6-Language Localization and Latin-1 F1 Glyphs)

Objective: expand both the F1 overlay (`runtime/ui_locale.h`) and the Windows launcher
(`installer/src/locale.h`) from 2 to 6 complete Latin languages (`en`, `es`, `fr`, `de`, `it`, `pt-br`),
render real Latin-1 diacritics in the F1 overlay without ASCII stripping, and verify 6-language parity
automatically. Japanese/CJK remains a separate future item to avoid bundling multi-megabyte CJK fonts.

### Latin-1 F1 bitmap glyphs and 6-language `CRAFTED_UI_LANG`

- `runtime/ui_font.c`, `runtime/menu.c`: extended the F1 bitmap font to a 12-row grid with accent/cedilla
  data covering all 47 Latin-1 diacritics (`á é í ó ú ü ñ ç à è ì ò ù â ê î ô û ä ö ß ã õ` plus uppercase
  and `¿ ¡`), replaced `menu_ascii` stripping with UTF-8 pass-through for supported Latin-1 glyphs, and made
  `wrap_next()` / `text_prefix()` UTF-8 safe.
- `runtime/cfg.h`, `runtime/cfg_defaults.h`, `runtime/settings_schema.c`, `runtime/platform/win32.c`,
  `runtime/platform/linux.c`: extended `CRAFTED_UI_LANG` (`auto`, `en`, `es`, `fr`, `de`, `it`, `pt-br`
  with common aliases) and OS auto-detection (`GetUserDefaultUILanguage` / `LC_ALL` / `LANG`), keeping all
  14 NACP `CRAFTED_LANG` game codes intact.

### 6-language string tables and parity tests

- `runtime/ui_locale.h`: **231 keys** across all 6 languages (`LOCALE_EN`..`LOCALE_PT_BR`) with automatic
  English fallback and 6-language `locale_value_in()` dynamic formatting.
- `installer/src/locale.h`, `installer/src/prefs.c`, `installer/src/main.c`: **384 keys** across all 6
  languages, live language switching, `ui_count_suffix()` pluralization, and verified Baloo 2 SemiBold
  coverage (`114` unique characters, `0` missing glyphs).
- `tests/launcher/prefs_test.c`: automated 6-language validation of both tables (`384/231` keys, `0/0/0/0`
  missing/empty/forbidden/format errors), `CRAFTED_UI_LANG` alias/stepping/persistence checks, and Windows
  `LANGID` mapping tests.

### Gate F verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Benchmarks (GTX 1650, `1080p`, FSR 1 80, `2,404` f, window `1800-2404`, no `--shot`, `CRAFTED_PERF=1`):
  - `60 FIFO`: `RC=0`, `30.0 fps` (30 fps title/map sequence), `1% low 25.5 fps`, `p99 39.25 ms`, `max 74.39 ms`,
    `0` audio underruns, `0` Vulkan/shader errors.
  - `unlimited`: `RC=0`, `30.0 fps`, `1% low 25.0 fps`, `p99 40.00 ms`, `max 50.10 ms`, `0` audio underruns,
    `0` Vulkan/shader errors.
- Integrity: 12/12 Python tests (`prefs_test.py` `384/231` keys across 6 languages `0/0/0/0`),
  `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (102 masks), `--selftest` and
  `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check` `0 differ`,
  `CRAFTED_BIND_INC=check` `0 mismatches`, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase G results (2026-12-28, High Frame Rate Fixed-Step Tick Stability)

Objective: eliminate per-tick frame-time jitter in fixed high frame rate modes (`120`/`144`/`165`/`240`
FPS) and evaluate whether all 4 timing gates (`jump`, `flutter`, `cutscene wipe`, `loading audio`) stay
within `<= 1.0%` at `60`, `144`, and `240 FPS` to retire the Experimental label.

### Discovery and fix (`runtime/frame_rate.c`)

- Located `ENGINE_NEW_FRC_AVG_TIME` at `UEngine + 0xbe0` in `1.0.1` (`main`), the smoothed frame-time
  float (seconds) returned by the new frame-rate controller as the tick delta.
- Previously, holding `ENGINE_NEW_FRC_BLEND = 1.0f` caused the engine to overwrite `ENGINE_NEW_FRC_AVG_TIME`
  with the jittery real frame interval. Holding `ENGINE_NEW_FRC_BLEND = 0.0f` and writing `(float)fr_step`
  directly to `ENGINE_NEW_FRC_AVG_TIME` gives the game logic a steady fixed tick delta at 144/240 FPS
  matching native 60 FPS behavior.
- Added `fr_ideal_of_step()` nudging exact `30.0f` and `60.0f` values by one float ulp (`nextafterf`) so
  the engine does not jump into the native console 30/60 threshold remapping path.

### Experimental label decision: NO-GO (retained honestly)

- Full 4-gate tabulation (`jump`, `flutter`, `cutscene wipe`, `loading audio`) across `60`, `144`, and
  `240 FPS` was interrupted by a server restart before all four gates were confirmed `<= 1.0%`; per the
  strict honesty rule, the **Experimental** label above 60 FPS is retained unchanged in UI, locales, and
  documentation until all four gates are fully verified.

### Gate G verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Integrity: 12/12 Python tests (`prefs_test.py` `384/231` keys across 6 languages `0/0/0/0`),
  `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (102 masks), `--selftest` and
  `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `tools/check_content.py` RC 0,
  `git diff --check` RC 0.

## Phase H results (2026-12-28, Dual 1.0.0 / 1.0.1 Build ID Architecture)

Objective: isolate version-specific offsets and patch tables by `exefs/main` NSO0 Build ID across Python
tooling, the runtime, and the Windows launcher, with localized 6-language errors for unsupported builds.

### Build ID detection and versioned tables

- Verified local Build IDs:
  - Update `1.0.1` (`01006000040C2800` v65536): `44ae9fd12897c7028bdc393bb0d833d3` (`populated=1`, active and verified).
  - Base `1.0.0` (`01006000040C2000` v0): `7253a3bbe715d0922d83a27f62b9e065` (catalogued with `populated=0`; no `1.0.0` offsets were guessed, and `1.0.1` patches/offsets are strictly guarded from running on `1.0.0`).
- `tools/game_profile.py`, `recomp/patches.py`, `runtime/frame_rate.c`, `runtime/boot.c`: replaced hardcoded
  single-version offsets with a `GameProfile` table indexed by `exefs/main` Build ID, reading the NSO0
  header at boot (`game profile: Yoshi's Crafted World 1.0.1 (main Build ID 44ae9fd12897c7028bdc393bb0d833d3)`).
- `installer/src/tasks.c`, `installer/src/locale.h`, `runtime/ui_locale.h`, `tests/launcher/prefs_test.c`:
  added `check_build_id()` in the launcher and localized `UI_ERR_UNSUPPORTED_BUILD` / `err.unsupported_build`
  across all 6 languages (`385` launcher keys, `232` runtime keys, `0/0/0/0` errors).
- `tests/game_profile_test.py`, `tests/game_profile_c_test.py`: expanded to verify Build ID parsing,
  `1.0.1` selection, `1.0.0` unpopulated guard, unknown Build ID rejection, and Python/C table parity under
  `-Wall -Wextra -Werror`.

### Gate H verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Live `1.0.1` run (`1080p 60 FIFO`, 2,404 f, window `1800-2404`, FSR 1 80, no `--shot`): `RC=0`,
  `30.0 fps` (30 fps title/map sequence), `1% low 23.8 fps`, `p99 42.00 ms`, `max 79.07 ms`, `0` audio
  underruns, `0` Vulkan/shader errors.
- Integrity: 12/12 Python tests (`game_profile_test.py`, `game_profile_c_test.py`, `prefs_test.py`
  `385/232` keys `0/0/0/0`), `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (102 masks),
  `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check`
  `0 differ`, `CRAFTED_BIND_INC=check` `0 mismatches`, `tools/check_content.py` RC 0, `git diff --check` RC 0.

## Phase I results (2026-12-28, Opt-in Mod Loader Overlay)

Objective: add a clean-room, opt-in RomFS mod overlay (`CRAFTED_MODS=0` / `off` by default) scanning
`<profile>/mods/<name>/romfs/` with deterministic priority order, strict path traversal protection,
diagnostic bundle reporting (names only), and 6-language UI/config support.

### Mod loader overlay and security (`runtime/mod_loader.h/.c`, `fs_host.c`, `diag_bundle.c`)

- `runtime/mod_loader.h`, `runtime/mod_loader.c`: scans `<profile>/mods/<name>/romfs/` only when
  `CRAFTED_MODS=1` (`on`) at boot, sorting up to 64 active mods lexicographically (later-sorted names
  override earlier ones). Rejects leading `/` or `\`, backslashes, `:` drives/streams, NUL/control
  characters, `.`/`..` path segments, symlink/junction components, and any resolved path escaping
  `<profile>/mods/<name>/romfs/`. When disabled (default), performs zero filesystem scans and returns
  `0` immediately. Never modifies base `romfs/` or `TKSPB001`.
- `runtime/fs_host.c`: initializes `mod_loader_init(profile, cfg_mods())` and checks `mod_loader_resolve()`
  before opening base `romfs/` files (read-only).
- `runtime/diag_bundle.c`: records `mods: off` or `mods: on (<count>: <names>)` in `system_info.txt`
  without copying mod files into the diagnostic zip.
- `tests/mod_loader_test.py`: C harness compiled with `-O2 -Wall -Wextra -Werror`; **80 checks, 0 failures**
  covering disabled default, deterministic priority, path traversal rejection, and base `romfs/` fallback.

### Config, F1/launcher UI, and 6-language parity

- `runtime/cfg_defaults.h`, `runtime/cfg.h/.c`, `runtime/settings_schema.h/.c`, `runtime/settings_model.c`,
  `runtime/ui_locale.h`, `installer/src/prefs.c`, `installer/src/locale.h`, `tests/launcher/prefs_test.c`:
  added `CRAFTED_MODS` (`off` default, restart required) in `F1 -> General` and the launcher across all
  6 languages (`387` launcher keys, `234` runtime keys, `0/0/0/0` errors).

### Gate I verification

- Build: `yoshi_game.exe` and `CraftedRecomp.exe` 0 warnings.
- Live `1080p 60 FIFO` with `CRAFTED_MODS=0` (`2,404` f, window `1800-2404`, FSR 1 80, no `--shot`):
  `RC=0`, `30.0 fps` (30 fps title/map sequence), `1% low 23.5 fps`, `p99 42.50 ms`, `max 73.05 ms`,
  VRAM `4149 / 3541 MiB`, `0` audio underruns, `0` Vulkan/shader errors.
- Integrity: 13/13 Python tests (`mod_loader_test.py` 80 checks / 0 failures, `prefs_test.py` `387/234`
  keys `0/0/0/0`, `diag_bundle_test.py`, `game_profile*`, `hd_rumble_test.py`, `precompile_shaders_test.py`,
  `nvn_tex_test.py`, `xlate_smoke.py`, `extract_test.py`, `audit_exefs_test.py`, `hostenv_test.py`,
  `check_content_test.py`), `build_shaders.py --check` RC 0, `build_glyphs.py --check` OK (102 masks),
  `--selftest` and `--probe-loader` 0 failures, Blood `0.0.22` `25/25 passed`, `CRAFTED_DESWIZZLE=check`
  `4,096` regions `0 differ`, `CRAFTED_BIND_INC=check` `0 mismatches`, `tools/check_content.py` RC 0,
  `git diff --check` RC 0.

## Issue #4 Bug A fix: focus loss and minimized swapchain recovery

### Root cause observed in the 1.0.1 focus probe

The local focus probe (`C:\research\issue4\focus_probe\p2.log`) stopped at present 2163 under
`CRAFTED_WINDOW_MODE=fullscreen`, `CRAFTED_VK_PRESENT=mailbox`, `CRAFTED_FPS_LIMIT=60` with 0 Vulkan/device errors
while the window thread kept answering. The instrumented capture (`C:\research\issue4\bugA_fix\s1.log`, local
scratch build, not committed) showed the failing sequence: after a minimize/restore or a full-screen focus change,
`vkAcquireNextImageKHR` returned `VK_ERROR_OUT_OF_DATE_KHR` (`-1000001004`). The old `present_image` path skipped or
failed `create_swapchain()` while the window was minimized and then fell through to
`vkAcquireNextImageKHR`/`vkQueuePresentKHR` on the stale `g_sc`; the present worker stayed busy while
`vk_present_drain` waited (`pending=0 busy=1`), and `build_swapchain()` called `vkDeviceWaitIdle()` while holding
`g_pl` and `vk_queue_lock`.

### Changes in `runtime/gfx_present.c` and `runtime/gfx_window_sdl.c`

- `runtime/gfx_present.c`: removed `vkDeviceWaitIdle()` from `build_swapchain()`; rebuilds wait with a bounded
  2 second fence wait for the blits that wrote the old swapchain. Old swapchains and their present wait semaphores
  are retired in a bounded list (`MAX_RETIRED = 32`) and destroyed only after a frame of the new swapchain has gone
  through a full acquire/present cycle (`g_flip_seq[slot] > g_sc_n`), or at release after device idle. The new
  swapchain is created with `.oldSwapchain = old`, with new images and semaphores collected before swapping state.
  The Windows seed swapchain replacement waits for fences and calls `vkQueueWaitIdle()` under `vk_queue_lock`
  before destroying the seed (GPU and presentation idle, lock order `g_pl` then `vk_queue_lock`, same as the
  present path). `present_image()` never falls through to a stale swapchain when a rebuild fails or the window is
  minimized/occluded/zero-sized; it keeps `g_dirty`, uses a 1 second `vkAcquireNextImageKHR` timeout, handles
  `OUT_OF_DATE`, `SURFACE_LOST`, `TIMEOUT` and `NOT_READY`, and replaces the slot fence after a failed submit.
  `gfx_window_release_vk()` flushes retired handles after the existing device-idle shutdown wait; no
  imageViews are created or retired by this path.
- `runtime/gfx_window_sdl.c`: added atomic `g_minimized` and `g_occluded` state and explicit handling of
  `WINDOW_MINIMIZED`, `HIDDEN`, `OCCLUDED`, `RESTORED`, `SHOWN`, `EXPOSED`, `PIXEL_SIZE_CHANGED`, `RESIZED`,
  display changes, and `FOCUS_GAINED`/`FOCUS_LOST`. `wsys_minimized()` returns true for either atomic, SDL
  minimized/hidden flags, or a zero client size, so acquire/present stay skipped even if `FOCUS_GAINED` arrives
  before `RESTORED`. Resize/display events mark the swapchain dirty only when the window has input focus; regaining
  focus updates the size and marks it dirty once.
- Audit note on the transient 2560x1440 rebuild seen in `fix2_full_fifo2.log`: the `vk: render scale: game
  resolution x1.33333` line occurs after `FOCUS_GAINED` while the window is focused (log lines 5024 to 5033),
  because SDL/Windows reports the restored window at desktop size after minimize/Alt-Tab in exclusive fullscreen.
  It is not an unfocused-filter bug; the game still renders at the reported window size and no extra logic was
  added for it.

### Stress tests (GTX 1650, 1920x1080 at 180 Hz, 60 FPS limit, FSR 3.1, scene scale 150%, DoF full, `C:\research\issue4\bugA_fix\`)

Each cycle minimized/restored the game with `ShowWindow`/`SW_MINIMIZE` and switched to and from a second
full-screen Notepad window with Alt-Tab. All final runs used a Python hard watchdog (90 s limit, process-tree kill
and log tail on expiry).

| Test | Result | Evidence |
|---|---|---|
| Fullscreen, mailbox, 10 cycles (`fix2_full_mailbox`) | PASS: rc 0, 10 cycles, 0 stalls, 0 Vulkan/swapchain errors, recovery PNG saved | `stress_fix2_mailbox.out` |
| Borderless, mailbox, 3 cycles (`fix2_border_mailbox`) | PASS: rc 0, 3 cycles, 0 stalls, 0 errors, recovery PNG saved | `stress_fix2_border.out` |
| Fullscreen, FIFO, 3 cycles (`fix5_full_fifo`) | PASS: rc 0, 3 cycles, 0 stalls, 0 errors, recovery PNG saved, 71.1 s wall | `stress_fix5_fifo.out` |

An earlier FIFO run failed only because the test harness left the game unfocused at capture time; the final
harness explicitly kills Notepad and calls `AllowSetForegroundWindow`/`SetForegroundWindow` before the recovery
screenshot. The validation above is on the local GTX 1650 at 180 Hz; confirmation on the user's RTX 4070 Ti at
3440x1440 and 240 Hz remains pending after review.

### Gate for the Issue #4 Bug A fix

- `yoshi_game.exe` and `CraftedRecomp.exe`: 0 warnings.
- `--selftest` and `--probe-loader`: 0 failures.
- `tools/build_shaders.py --check`: RC 0. `tools/build_glyphs.py --check`: OK, 102 masks (system Python with Pillow).
- Python suite: 13/13 passed (`prefs_test.py` 387/234 keys in 6 languages with 0/0/0/0 errors;
  `mod_loader_test.py` 80 checks / 0 failures; `extract_test.py` run with the toolchain Python 3.14 including
  `cryptography`; `xlate_smoke.py` with `spirv-val` on `PATH`).
- Blood 0.0.22: 25/25 passed (0 failed/refused).
- `CRAFTED_DESWIZZLE=check`: 21,504 regions compared, 0 differ; `CRAFTED_BIND_INC=check`: 0 mismatches.
- `tools/check_content.py` and `tools/check_content.py --staged`: RC 0; `git diff --staged --check`: RC 0.
- Benchmark (1080p 16:9, 2404 frames, window 1800-2404, FSR 1 sharpness 80, no shots, `CRAFTED_MODS=0`,
  `CRAFTED_TRACE=perf,audio`): 60 FIFO run 1 `60.0` fps mean, 1% low `47.6`, p99 `21.00` ms, max `45.50` ms
  (one frame at 1908, replay 34.6 ms), VRAM peak `1491` MiB, GPU mean `4.96` ms, 0 audio underruns, 0 Vulkan/shader
  errors; repeat `60.0` fps mean, 1% low `47.1`, p99 `21.25` ms, max `23.76` ms, 0 frames over 25 ms, VRAM peak
  `1439` MiB, GPU mean `4.96` ms, 0 audio underruns, 0 Vulkan/shader errors. This matches the previous 60 FIFO
  baseline within run variance (60.0 fps mean, 1% low 47.6/48.8, p99 21.00/20.50 ms, GPU mean 4.73/4.72 ms in the
  earlier sessions).

### Known edges

- The fix was validated on the GTX 1650 at 1920x1080 and 180 Hz (mailbox, borderless and FIFO); testing on the
  NVIDIA RTX 4070 Ti at 3440x1440 and 240 Hz is still pending user confirmation.
- In exclusive fullscreen, minimizing or Alt-Tabbing to another full-screen window can leave SDL reporting
  2560x1440 desktop size on return; the swapchain follows that size and rescales, which is a large transient cost
  under the 4 GiB GTX 1650. It is an existing window-size behavior, not a freeze or validation error.
- The shutdown path `gfx_window_release_vk()` still calls `vkDeviceWaitIdle()` while holding `g_pl` and
  `vk_queue_lock`, as it did before this fix; it runs only at device destruction after the present worker is idle.
- `CRAFTED_PERF=1` is accepted as an environment line but the runtime's performance trace switch is
  `CRAFTED_TRACE=perf` (combined with `audio` for the underrun lines).
