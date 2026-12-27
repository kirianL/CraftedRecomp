# Architecture

CraftedRecomp statically recompiles *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3,
NintendoSDK 4.4.1, update `1.0.1` / `01006000040C2800` v65536) into a native Windows x86-64 executable with a Vulkan
renderer.

## Pipeline

1. **Input (`tools/extract.py`):** Reads the user's base NSP/XCI (`01006000040C2000`), update 1.0.1 NSP
   (`01006000040C2800`, v65536) and `prod.keys`, extracting `exefs/` (`main`, `sdk`, `rtld`, `main.npdm`) and `romfs/`
   (`PJ033-Switch.pak`). Module SHA-256 hashes are verified against `tools/data/exefs_hashes.json`.
2. **CPU lifter (`recomp/`):** Lifts ARM64 modules (`main` at `0x7000000000`, `sdk` at `0x7007200000`) to portable
   C with static jump-table resolution, register locals and bit-exact FP/AdvSIMD (`runtime/simd.h`). Every emitted file
   carries the generated-code guard marker (`CRAFTED_` + `GENERATED_FROM_GAME_CODE`) so `tools/check_content.py` keeps
   generated code out of Git.
3. **Host runtime (`runtime/`):** Maps NSO modules and binds `nn::*` overrides (`fs_host.c`, `romfs.c`,
   `ov_system.c`, `ov_services.c`, `ov_hid.c`, `ov_movie.c`, `ov_ssl.c`), Horizon kernel/SVCs (`memory.c`,
   `kernel.c`, `svc.c`), IPC (`ipc.c`) and audio (`audout.c`, `audren.c`, `audio_mixer.c`, `audio_sdl.c`).
   - `boot.c` invokes 4-argument `nn::init::Start` (SDK 4.4.1) with main stack `0x20000` (128 KiB).
   - `frame_rate.c` controls UE4 4.18.3 `UEngine::bUseFixedFrameRate` and `bUseNewFrameRateCtrl` above 60 fps.
   - `gfx_res.c` scales the 3D scene (`1268x716` inside `1584x892` at 1080p) by `1080 / 716 = 1.50838`.
4. **Graphics (`runtime/vk_*.c` & `tools/xlate/`):**
   - NVN front end records commands into host op streams replayed on Vulkan 1.3 via VMA.
   - `nvn_tex.c` / `tex_deswizzle.c` implement NVN 4.4.1 sparse 64 KiB tile layouts and mip-tail rules.
   - `vk_texture.c` tracks GPU ownership per mip level (`gpu_mips`).
   - `CraftedRecomp_xlate.exe` (Ryujinx 1.3.2 shader translator + patches, NativeAOT) translates Maxwell shaders to
     SPIR-V, cached by `CraftedRecomp_xlate.id`.
   - `vk_fsr.c` (FSR 1), `vk_fsr3.cpp` (FSR 3.1) and `vk_dlss.c` (optional DLSS) replace Yoshi's upscale pass using
     `FViewUniformShaderParameters` (`2848 B`, `WorldToClip` float `16`, `ViewToClip` float `96`,
     `ViewSizeAndInvSize` float `472`).
5. **Launcher and release (`installer/`):** C11 + SDL3 GUI (`CraftedRecomp.exe`) that fetches the pinned MSYS2
   CLANG64 toolchain asset from `kirianL/CraftedRecomp` GitHub Releases, extracts the player's dump, generates C,
   compiles `game/yoshi_game.exe`, manages `profile/settings.ini` and verifies SHA-256 checksums. It checks
   `releases/latest` quietly in the background at startup (offline or API errors only go to `logs/launcher.log`),
   shows Update Available / Install Update when a newer SemVer tag exists, keeps Play disabled until that update is
   installed, updates an installed game in place via `update.journal`, and before the first install swaps the launcher
   and `versions/<new>` in place and relaunches. On GitHub.com, the toolchain asset uses the release's direct
   `releases/download/...` URL (no anonymous API lookup); downloads are retried up to three times on transient
   network or server errors, and only a final failure after the retries is reported in the window.
6. **Optional Blood tools (`blood/`):** Companion tools in Blood `0.0.22` (`save-editor`, `cli`, `verify`,
   `launcher`, `c-abi`) that do not affect C builds or runtime execution.
