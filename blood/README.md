# Herramientas oficiales en Blood (`blood 0.0.22`)

Conjunto oficial de herramientas complementarias escritas en [Blood](https://github.com/anomalyco/blood) (`0.0.22 #bf91a928`, Windows x86-64) para **CraftedRecomp** (*Yoshi's Crafted World*). El runtime principal (`runtime/`), el recompilador (`recomp/`) y el instalador C (`installer/`) siguen funcionando y compilando sin requerir Blood instalado.

## Requisitos locales

- Compilador local (no versionado): `blood/tools/blood/bin/blood.exe` (`blood 0.0.22`).
- Toolchain Windows: `BLOOD_CC=C:\msys64\clang64\bin\clang.exe` + `C:\msys64\clang64\bin` en `PATH` (`lld-link.exe`) + `LIB`/`INCLUDE` de MSVC y Windows SDK.
- `blood pkg fetch` / `test` / `build` validan `package.lock` contra `%LOCALAPPDATA%\blood`.

## Paquetes incluidos

| Paquete | Rol | Tests | Notas |
|---|---|---|---|
| `save-editor/` | Inspector/editor de `Slot00` (9,860 B, 12 bloques, sin checksum) en CLI + WebAssembly | `3/3` nativo + `smoke.mjs` Node | `.wasm` de **40,673 B** (0 imports), listo para uso web / GitHub Pages (`save-editor/web/`) |
| `cli/` | CLI con `bsqlite`: verificacion SHA-256 de `exefs`, stat de `.pak` >4 GiB, parseo de logs `CRAFTED_TRACE=perf` e historial SQLite | `6/6` nativo (incl. `MemFs`, `bsqlite` y regresion de `gfx: window lost focus`) | Arranque en frio mas rapido que Python (`1.84x-7.20x`) |
| `verify/` | Modelo formal `pkg/verify` (`gpu_mips` por mip vs flag global) + property tests de layout sparse | `7/7` nativo+VM + 256 semillas VM | Detecta el mutante global `gpu_owned` |
| `launcher/` | Launcher alternativo D3D12 + DirectWrite + `bsqlite` (`pkg/ui`, ventana `680x520`) | `2/2` headless (`ui.FakeShell`) | Configura `CRAFTED_*` y prepara el comando para `yoshi_game.exe`; `pkg/ui.desktop` sigue bloqueado en Blood `0.0.22` MSVC (`__asm__` en `win/desktop_win.c`), por lo que el instalador/lanzador principal sigue siendo `installer/` (`CraftedRecomp.exe`) |
| `c-abi/` | Referencia/benchmark opcional de interoperabilidad C y Blood para layout NVN y deswizzle | 26 conocidos + 3,000 aleatorios + 192 deswizzle | Solo referencia: `runtime/nvn_tex.c` y `runtime/tex_deswizzle.c` permanecen en C (`1.82x-5.00x` mas rapidos) |

## Formato de `Slot00` verificado (`save-editor/`)

Sin cifrado ni CRC/checksum (`0x2684` = 9,860 B): `u32 version = 1` en `0x0000`, 12 bloques con tags ASCII invertidos (LE: `emag`, `yalp`, `ihsy`, `rsca`, `rylp`, `mdlw`, `dlrw`, `tseq`, `stds`, `aeht`, `ahcg`, `omed`), `u32 4` en `0x267c` y `"EOF\0"` en `0x2680`.

## Comandos

```powershell
cd blood
$env:BLOOD_CC = "C:\msys64\clang64\bin\clang.exe"
$env:PATH = "C:\msys64\clang64\bin;$env:PATH"
.\tools\blood\bin\blood.exe test
```

Ver `.gitignore` para los artefactos locales excluidos (`tools/`, `notes/`, `.blood/`, `blood-publish-0/`, `scratch/`, `*.exe`, `*.dll`, `*.lib`, `*.obj`, `*.pdb`, `*.wasm`, `*.db`, `*.sqlite*`).
