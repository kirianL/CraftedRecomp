# Official Blood tools (`blood 0.0.22`)

Official companion tool suite written in [Blood](https://github.com/anomalyco/blood) (`0.0.22 #bf91a928`, Windows x86-64) for **CraftedRecomp** (*Yoshi's Crafted World*). The main runtime (`runtime/`), recompiler (`recomp/`) and C installer (`installer/`) still work and compile without requiring Blood installed.

## Local requirements

- Local compiler (not versioned): `blood/tools/blood/bin/blood.exe` (`blood 0.0.22`).
- Windows toolchain: `BLOOD_CC=C:\msys64\clang64\bin\clang.exe` + `C:\msys64\clang64\bin` in `PATH` (`lld-link.exe`) + MSVC and Windows SDK `LIB`/`INCLUDE`.
- `blood pkg fetch` / `test` / `build` validate `package.lock` against `%LOCALAPPDATA%\blood`.

## Included packages

| Package | Role | Tests | Notes |
|---|---|---|---|
| `save-editor/` | `Slot00` inspector/editor (9,860 B, 12 blocks, no checksum) in CLI + WebAssembly | `3/3` native + Node `smoke.mjs` | **40,673 B** `.wasm` (0 imports), ready for web / GitHub Pages use (`save-editor/web/`) |
| `cli/` | CLI with `bsqlite`: SHA-256 verification of `exefs`, stat of `.pak` >4 GiB, parsing of `CRAFTED_TRACE=perf` logs and SQLite history | `6/6` native (incl. `MemFs`, `bsqlite` and `gfx: window lost focus` regression) | Faster cold start than Python (`1.84x-7.20x`) |
| `verify/` | Formal `pkg/verify` model (per-mip `gpu_mips` vs global flag) + sparse layout property tests | `7/7` native+VM + 256 VM seeds | Detects the global `gpu_owned` mutant |
| `launcher/` | Alternative D3D12 + DirectWrite + `bsqlite` launcher (`pkg/ui`, `680x520` window) | `2/2` headless (`ui.FakeShell`) | Configures `CRAFTED_*` and prepares the command for `yoshi_game.exe`; `pkg/ui.desktop` is still blocked on Blood `0.0.22` MSVC (`__asm__` in `win/desktop_win.c`), so the main installer/launcher remains `installer/` (`CraftedRecomp.exe`) |
| `c-abi/` | Optional C and Blood interoperability reference/benchmark for NVN layout and deswizzle | 26 known + 3,000 random + 192 deswizzle | Reference only: `runtime/nvn_tex.c` and `runtime/tex_deswizzle.c` stay in C (`1.82x-5.00x` faster) |

## Verified `Slot00` format (`save-editor/`)

No encryption or CRC/checksum (`0x2684` = 9,860 B): `u32 version = 1` at `0x0000`, 12 blocks with reversed ASCII tags (LE: `emag`, `yalp`, `ihsy`, `rsca`, `rylp`, `mdlw`, `dlrw`, `tseq`, `stds`, `aeht`, `ahcg`, `omed`), `u32 4` at `0x267c` and `"EOF\0"` at `0x2680`.

## Commands

```powershell
cd blood
$env:BLOOD_CC = "C:\msys64\clang64\bin\clang.exe"
$env:PATH = "C:\msys64\clang64\bin;$env:PATH"
.\tools\blood\bin\blood.exe test
```

See `.gitignore` for excluded local artifacts (`tools/`, `notes/`, `.blood/`, `blood-publish-0/`, `scratch/`, `*.exe`, `*.dll`, `*.lib`, `*.obj`, `*.pdb`, `*.wasm`, `*.db`, `*.sqlite*`).
