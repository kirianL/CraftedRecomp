# Building CraftedRecomp

## Prerequisites (Windows 10/11 x64)

- MSYS2 **CLANG64** at `C:\msys64\clang64` (clang, lld, ninja, libc++, SDL3, Vulkan headers/loader, VMA, libvpx,
  opus, zlib, libiconv, shaderc, spirv-tools). Set `CRAFTED_TOOLCHAIN` if installed elsewhere.
- Python 3.12+ virtual environment (`.venv`) with packages from `requirements.txt` (`cryptography`, `lz4`, `numpy`).
- .NET 10 SDK and MSVC x64 build tools (required only to rebuild `CraftedRecomp_xlate.exe`).
- Your own dump of *Yoshi's Crafted World* (base `01006000040C2000` + update 1.0.1 `01006000040C2800` v65536) and
  `prod.keys`.

## Build steps

```powershell
# 1. Extract your dump (configured in config.local.toml)
.venv\Scripts\python tools\extract.py --dest ..\game_files

# 2. Build the Maxwell-to-SPIR-V shader translator
.venv\Scripts\python tools\build_xlate.py

# 3. Lift ARM64 modules (main, sdk) to C (output in generated/01006000040C2800-v65536/)
#    --fpnative and --v-trust are enabled by default; --no-fpnative and --no-v-trust opt out.
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs

# 4. Compile yoshi_game.exe (output in build/01006000040C2800-v65536/)
#    Defaults: --arch x86-64-v3, runtime-only ThinLTO (--lto thin), no -g.
#    Options: --arch x86-64-v2|x86-64|native, --lto off, --debug-info, --pgo-gen/--pgo-use.
.venv\Scripts\python tools\build_game.py --exefs ..\game_files\exefs --romfs ..\game_files\romfs

# 5. Build the standalone launcher (CraftedRecomp.exe)
.venv\Scripts\python installer\build_launcher.py --out build\launcher\bin
```

## Building GitHub Release assets

Assemble the real MSYS2 CLANG64 toolchain directory with `installer/toolchain.py` (Python 3.14+ for
`compression.zstd`) or from a verified CLANG64 tree, then run:

```powershell
.venv\Scripts\python installer\make_release.py --platform windows `
  --launcher build\launcher\bin `
  --xlate build\xlate `
  --toolchain <toolchain_dir> `
  --out ..\github-release
```

This produces `CraftedRecomp-0.2.0-windows-x64.zip`, `CraftedRecomp-toolchain-<id16>-windows-x64.zip`,
`release.json` and `SHA256SUMS`.

## Running tests

```powershell
.venv\Scripts\python tools\check_content.py
.venv\Scripts\python tests\check_content_test.py
.venv\Scripts\python tests\nvn_tex_test.py
.venv\Scripts\python tests\game_profile_test.py
.venv\Scripts\python tests\game_profile_c_test.py
.venv\Scripts\python tests\xlate_smoke.py
.venv\Scripts\python tests\launcher\prefs_test.py
.venv\Scripts\python tests\extract_test.py
.venv\Scripts\python tests\audit_exefs_test.py
.venv\Scripts\python tests\hostenv_test.py
build\01006000040C2800-v65536\yoshi_game.exe --selftest --exefs ..\game_files\exefs --romfs ..\game_files\romfs
build\01006000040C2800-v65536\yoshi_game.exe --probe-loader --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

`xlate_smoke.py` needs `spirv-val` on `PATH` (the pinned toolchain provides it in `bin/`). `runtime_profile_smoke.py`
is not part of this repository's test suite; `tests/linux_toolchain_smoke.py` requires a Linux toolchain and
`tests/settings_test.py` expects a Ninja build directory outside paths with spaces.
