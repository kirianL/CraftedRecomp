# Yoshi's Crafted World port (game profile `yoshi`)

Status: **Fases 1-7 completas**: el juego arranca, avanza por seleccion de modo, cinematicas iniciales, selector de
Yoshi, mapa del mundo (**Region Ferroviaria**) y **Villa Locomotora** (pausa, submenues, regreso al mapa y reentrada
validados a 60 y 120 fps), con vista 3D nativa (1080p, 1440p, 4K), FSR 1/3.1, guardado persistente (`Slot00`),
audio WASAPI 48 kHz continuo, overlay F1 y lanzador `--game yoshi` sin referencias visibles a CraftedRecomp ni a the legacy target.
0 errores de validacion/shaders/`draws skipped`/`unimplemented`.

- Objetivo: **Yoshi's Crafted World** (Nintendo Switch, Unreal Engine 4), Title ID `01006000040C2000`.
- Base: **CraftedRecomp** v0.4.0 (recompilacion estatica de *the legacy target*, MIT, `upstream base`, commit `e17b039`).
- Rama de trabajo: `yoshi-port`.

## Datos confirmados de Yoshi's Crafted World (Fase 2)

| Dato | Valor | Evidencia |
|---|---|---|
| Version extraida | Base `01006000040C2000` v0 + Patch `01006000040C2800` v65536 | `game_files/manifest.json` |
| DisplayVersion (NACP) | `1.0.0` (base) -> `1.0.1` (update) | NACP+0x3060 |
| Modulos ExeFS | `main` 42.624.011 B, `sdk` 4.408.087 B, `rtld` 7.112 B, `main.npdm` 1.476 B (sin `subsdk*`) | `tools/audit_exefs.py` |
| Compresion | NSO0 flags `0x3f`: LZ4 en text/rodata/data; **sin zbic** (bit 7 = 0) | header NSO |
| `main.npdm` | Title ID `01006000040C2000`, proceso `PJ033`, prioridad main **44**, core **0**, stack **`0x20000` (128 KiB)** | META+0x0E/0x0F/0x1C, ACI0+0x10 |
| NintendoSDK | **4.4.1** (`NintendoSDK-4_4_1`, `SDK MW+Nintendo+NintendoSDK_libz-4_4_1-Release`) | DT_NEEDED y `sdk` |
| Unreal Engine | **4.18.3** (`SDK MW+EpicGames+UnrealEngine-4_18_3`, `++UE4+Release-4.18`) | `main` |
| Proyecto UE4 | `PJ033`, codigo `Omelet` (`Omelet-Switch-Shipping.nss`) | `main` |
| NACP | `SupportedLanguageFlag = 0x7bff`: los 16 idiomas Switch menos `pt` y `pt-BR` (incluye `ru`) | `control.nacp` base y update |
| Guardado | `SaveDataOwnerId = 01006000040C2000`, `AddOnContentBaseId = 01006000040C3000` | NACP |
| RomFS | 4 archivos, 5.626.486.892 B: `PJ033/Content/Paks/PJ033-Switch.pak` (5.626.486.809 B), `UE4CommandLine.txt`, `Manifest_NonUFSFiles_Switch.txt`, `__rom` | `manifest.json` |
| Imports `main` | 568 indefinidos: 436 de `sdk`, 127 `HOST_OVERRIDE`, 1 `HOST_OBSERVER`, 4 weak, **0 strong sin resolver** | `audit.json` |
| Imports `nn::` de `main` | 337: 123 `HOST_OVERRIDE`, 1 `HOST_OBSERVER`, 213 exportados por `sdk` | `audit.json` |
| Overrides del runtime | 255 enlazados; `probe-loader` instala 142 + 6 observers | `yoshi_game.exe --probe-loader` |

## Perfiles de juego

`tools/game_profile.py` define los perfiles y su macro de C (`runtime/game_profile.h`):

| Perfil | Macro | Title ID | Nombre | Modulos por defecto |
|---|---|---|---|---|
| `legacy` (antes) | `CRAFTED_GAME_LEGACY` | `0100B7C00933A000` | the legacy target | `main,subsdk0,sdk` |
| `yoshi` | `CRAFTED_GAME_YOSHI` | `01006000040C2000` | Yoshi's Crafted World | `main,sdk` |

Se elige con `--game NAME` en `recomp/gen.py` y `tools/build_game.py`, o con la variable `CRAFTED_GAME`.
`recomp/gen.py` lo escribe en `generated/<title>-v<version>/layout.json` (`"game"`) y `tools/build_game.py` lo lee de
ahi si no se pasa `--game`; un `--game` distinto del de `layout.json` se rechaza. `tools/build_game.py` traduce el
perfil a `-DCRAFTED_GAME_<NOMBRE>=1` para compilar `runtime/`.

## Que queda aislado por perfil

| Archivo | En `legacy` | En `yoshi` |
|---|---|---|
| `recomp/patches.py` | parches por offset exacto de `main` v2.0.0 | tabla vacia: no se parchea nada |
| `runtime/fs_host.c`, `runtime/svc.c` | `CRAFTED_APPLICATION_ID` = `0x0100b7c00933a000` | `0x01006000040C2000` |
| `runtime/boot.c` `check_npdm`, `runtime/kernel.c` | comprueba prioridad 44, core 0, stack 64 KiB | comprueba prioridad 44, core 0, stack **128 KiB** (`0x20000`) |
| `runtime/boot.c` `nn::init::Start` | firma de 5 argumentos `_ZN2nn4init5StartEmmPFvvES2_S2_` (con `module_finis`) | firma de 4 argumentos `_ZN2nn4init5StartEmmPFvvES2_` (SDK 4.4.1, sin `module_finis`) |
| `runtime/boot.c` `cb_module_inits` | recorre los modulos cargados en orden de layout (`main`, `subsdk0`, `sdk`) | igual, con los modulos que existan (`main`, `sdk`) |
| `runtime/loader.c` `--probe-loader` | valida contra `rt_layout_count` | igual |
| `runtime/game_state.c`, `game_settings.c`, `debug_warp.c` | hooks de secuencia de arranque, boton PC Settings y pestana Debug | no se instalan (offsets de the legacy UE4 build) |
| `runtime/frame_rate.c` | hooks de `GEngine`, `FApp` y `UpdateTimeAndHandleMaxTickRate` por offset | no se instalan; el limite de FPS solo marca presents |
| `runtime/gfx_res.c` | `rt_game_width`, `rt_canvas_slot_widen`, `rt_view_aspect_bits`, `rt_view_fov_bits` | identidad |
| `runtime/ov_system.c` | 14 idiomas del NACP de the legacy target (`pt-BR`, sin `ru`) | 14 idiomas del NACP de Yoshi (`ru`, sin `pt` ni `pt-BR`) |
| `runtime/main.c` | log `version: CraftedRecomp <ver> (legacy)` | log `version: CraftedRecomp <ver> (yoshi)` |

Pendiente de adaptar en fases de graficos/empaquetado: `runtime/vk_scene.c` (offsets del view uniform buffer de UE4),
`installer/game.json` (metadatos del lanzador).

## Entorno de compilacion

`tools/hostenv.py` (`ensure()`) completa las variables estandar de Windows que falten en el shell antes de invocar
clang, Ninja, dotnet, NuGet o vswhere: `TEMP`, `TMP`, `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `HOMEDRIVE`,
`HOMEPATH`, `ProgramData`, `ALLUSERSPROFILE`, `PUBLIC`, `ProgramFiles`, `ProgramFiles(x86)`, `CommonProgramFiles`,
`SystemDrive`, `SystemRoot`, `windir`, `ComSpec` y `OS=Windows_NT`. La usan `tools/build_game.py`,
`tools/build_xlate.py`, `tools/build_shaders.py`, `recomp/gen.py` y los smoke tests.

El compilador de MSYS2 UCRT64 usa las cabeceras de libstdc++, mientras que `tools/build_game.py` enlaza `libc++` (lo
que espera el toolchain CLANG64 que reparte CraftedRecomp). Compilar solo (`--runtime-only`) funciona con cualquiera de
los dos; para enlazar hace falta el prefijo CLANG64, que trae clang + libc++ + ninja. `tools/hostenv.py`
(`toolchain_prefix()`) usa `CRAFTED_TOOLCHAIN` si esta definida y, si no, `C:\msys64\clang64` cuando esa carpeta
tiene `bin\clang.exe`: en este PC el prefijo CLANG64 se usa automaticamente.

## Comandos

### 1. Extraer tu copia (NSP/XCI + prod.keys) a `game_files/`

Crea `CraftedRecomp\config.local.toml` (ignorado por git) a partir de `config.example.toml`:

```toml
[input]
base = 'C:\ruta\a\Yoshi_Crafted_World.nsp'   # o .xci
updates = []                                   # o ['C:\ruta\a\update.nsp']
keys = 'C:\ruta\a\prod.keys'

[work]
dir = 'build'
```

Y ejecuta:

```
cd CraftedRecomp
.venv\Scripts\python tools\extract.py --dest ..\game_files
```

Resultado: `..\game_files\exefs\` (`main`, `main.npdm`, `rtld`, `sdk`), `..\game_files\romfs\` y
`..\game_files\manifest.json`. Si ya tienes `exefs/` y `romfs/` extraidos, basta con copiarlos a
`..\game_files\exefs` y `..\game_files\romfs`.

### 2. Auditar los binarios

```
.venv\Scripts\python tools\audit_exefs.py ..\game_files\exefs --json ..\game_files\audit.json
```

Lista modulos NSO, build ids, flags/zbic, segmentos, `DT_NEEDED`, `main.npdm`, imports clasificados contra los
exports de los modulos y las tablas `HOST_OVERRIDE`/`HOST_OBSERVER` del runtime, imports `nn::` demangled y
marcadores de NintendoSDK, UE4 y middleware.

### 3. Levantar a C y compilar

```
.venv\Scripts\python recomp\gen.py --exefs ..\game_files\exefs --game yoshi
.venv\Scripts\python tools\build_game.py --game yoshi --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

`recomp/gen.py` usa por defecto los modulos del perfil (`main,sdk` en `yoshi`; `--modules` lo sobreescribe) y
escribe en `generated/<title id>-v<version>/` (`01006000040C2800-v65536`), tomando el nombre del
`manifest.json` que `extract.py --dest` deja al lado de `exefs/`.

El runtime verifica el SHA-256 de cada modulo del ExeFS contra `tools/data/exefs_hashes.json` (via `modules.c`); las
entradas de Yoshi base y update ya estan en la tabla.

### 4. Pruebas de humo

```
.venv\Scripts\python tests\runtime_profile_smoke.py     # compila runtime/ para legacy y yoshi, 0 warnings
.venv\Scripts\python tools\build_game.py --runtime-only --game yoshi
build\01006000040C2800-v65536\yoshi_game.exe --selftest --exefs ..\game_files\exefs --romfs ..\game_files\romfs
build\01006000040C2800-v65536\yoshi_game.exe --probe-loader --exefs ..\game_files\exefs --romfs ..\game_files\romfs
```

## Resultados de la Fase 3 (2026-12-23)

- Recompilacion (`recomp/gen.py --exefs ..\game_files\exefs --modules main,sdk --game yoshi`): exit 0 en 716 s.
  - `main`: 279.887 funciones, 337 chunks (+ tabla), 948 MB de C, 4916 jump tables (28.297 destinos), 23 all-label
    fallbacks, 11.012 `br` via dispatch, 17 traps, **0 instrucciones no soportadas**. Base `0x7000000000`.
  - `sdk`: 28.229 funciones, 32 chunks (+ tabla), 74 MB de C, 429 jump tables (3.295 destinos), 4 all-label
    fallbacks, 10.162 `br` via dispatch, 45 traps, **0 no soportadas**. Base `0x7007200000`.
  - Salida en `generated/01006000040C2800-v65536/` (993 MB).
- Compilacion (`tools/build_game.py --game yoshi --exefs ..\game_files\exefs --romfs ..\game_files\romfs`): exit 0
  en 12 m 43 s, 456 objetivos, 0 warnings, con `C:\msys64\clang64\bin\clang.exe` y 8 jobs de codigo generado.
  - `build/01006000040C2800-v65536/yoshi_game.exe`: 229.014.016 bytes, junto a `SDL3.dll` y `libiconv-2.dll`.
- `--selftest`: `[host] version: CraftedRecomp 0.4.0 (yoshi)`, 2 modulos, 308.116 funciones en la tabla de dispatch
  (279.887 de `main`, 28.229 de `sdk`), `selftest: passed (0 failures)`.
- `--probe-loader`: exit 0, `probe-loader: passed (0 failures)`. Carga `main` (918.704 relocations, 568 imports) y
  `sdk` (32.752 relocations, 13 imports), 0 strong unresolved, 142 overrides y 6 observers instalados, `nnMain`
  identity ok, `.text`/`.rodata` iguales al NSO y en solo lectura. El sitio setjmp de `main+0x8ca6f4` es de the legacy target
  y se omite (`skipped`).

## Resultados de la Fase 4 (2026-12-23)

Primer arranque real. Hitos, en orden:

1. `nn::init::Start` (firma de 4 argumentos de SDK 4.4.1) -> `nnosInitialize` -> callback `rtld` -> `nninitInitializeSdkModule`
   -> `nninitStartup` -> `main DT_INIT` (544 entradas) -> `sdk DT_INIT` (105) -> `nnMain`.
2. `nn::os` / `nn::fs` inicializados; RomFS montado como `rom:`; `rom:/UE4CommandLine.txt` leido
   (`../../../PJ033/PJ033.uproject`); UE4 abre `rom:/PJ033/Content/Paks/PJ033-Switch.pak` (3 lecturas, traza `fs`).
3. `nv: graphics work memory ...` y primera llamada NVN `nvnBootstrapLoader("nvnDeviceInitialize")` desde
   `main+0x27eb20c`.
4. `yoshi_game.exe --boot --null-gfx ...`: exit 0, `boot: passed (819 SVCs, 14 threads)`.
5. `yoshi_game.exe --frames 1 --null-gfx ...`: exit 0, `gfx: present 1: 1280x720 RGBA8`.
6. `yoshi_game.exe --frames 1 ...` (Vulkan, GTX 1650): exit 0 en 4,4 s, `boot: present 1 reached (nvn calls 3072,
   distinct procs 80, unimplemented 0, validation errors 0, shader failures 0, draws skipped 0)`.
7. `yoshi_game.exe --frames 30 ...` (Vulkan): exit 0 en 13,7 s, presents 1..30 (1280x720 y luego 1920x1080),
   `oe: the game finished its startup logo`, `boot: present 30 reached (nvn calls 39936, distinct procs 159,
   unimplemented 0, validation errors 0, shader failures 0, draws skipped 0)`, `boot: passed (43957 SVCs, 27 threads)`.

Correcciones en `runtime/` para llegar hasta aqui:

- `runtime/ov_ssl.c` + `runtime/ipc.c` + `runtime/ipc.h`: servicio `ssl` para `nn::ssl::Initialize()`, que Yoshi llama
  en `nnMain` y the legacy target no. Responde `SetInterfaceVersion` (cmd 5, version 1) con exito.
- `runtime/ov_services.c`: `HOST_OVERRIDE("_ZN2nn7friends10InitializeEv", ov_ok)`; sin el, el SDK se conecta a
  `friend:u` (`sm: service "friend:u" is not implemented`).
- `runtime/ov_services.c`: `HOST_OVERRIDE("_ZN2nn2vi19SetLayerScalingModeEPNS0_5LayerENS0_11ScalingModeE", ...)`;
  la implementacion del SDK llama a `nn::vi::GetService()`, que solo crea el `nn::vi::Initialize` que el host
  reemplaza, y leia un puntero nulo. Yoshi la llama tras `CreateLayer` con modo 2.
- `runtime/audout.c`: los datos se leen de `ab.buffer` y ya no se suma `ab.data_offset` (+0x20). Ese campo es
  "unused/ignored?" segun switchbrew y `nn::audio::SetAudioOutBufferInfo` de SDK 4.4.1 (`sdk+0x184ed4`) solo escribe
  +0x08, +0x10 y +0x18; UE4 4.18 deja +0x00 y +0x20 sin inicializar y sumar ese valor daba
  `FATAL: ipc: client buffer 0xb63452e0ad3df977+0x1000`.

## Resultados de la Fase 5A (2026-12-23)

Estabilizacion del arranque. Estado: el juego arranca, monta el `.pak`, termina el logo de arranque y llega a la
pantalla de carga de UE4, pero **todavia no es estable** en `--frames 300`.

Captura (`--frames 100 --shot ..\game_files\shot_100.png`, Vulkan): PNG de 1920x1080 RGBA8, 29.864 bytes, con
contenido real: fondo negro y, abajo a la derecha, el texto "Cargando..." y el icono de carga con forma de ovillo.
El texto sale en espanol porque el locale del host es `es-CR` -> `oe: game language es-419`.

`--null-gfx` tambien falla, asi que la causa no es Vulkan/NVN:

- `--frames 300 --null-gfx`, ultima tanda de 3 corridas: 2 aserciones de UE4 `AsyncLoading.cpp` linea 3481
  (`Serial size mismatch`) en present 3 y 1 que llego a `present 300 reached` (941.056 llamadas NVN).
- `--frames 300 --null-gfx` en tandas anteriores: tambien aserciones de `AsyncLoading.cpp` lineas 1390, 3190 y 5263,
  crashes de puntero nulo en `main` y un cuelgue (`Waited for 10 seconds on IO....`).
- `--frames 300 --null-gfx` con `CRAFTED_ASYNC_PREEMPT=0`, 4 corridas: 2 llegaron a `present 300 reached`, 1
  asercion `Serial size mismatch` y 1 cuelgue.
- `--frames 300` Vulkan, ultima tanda de 3 corridas: 3 crashes en puntos distintos (`main+0xcc432c` leyendo 0xb6,
  lectura de 0x8, y `main+0x241bedc` leyendo 0x90); tanda anterior: 5 de 5 crashes, incluidos `main+0x1263ea4`,
  `main+0x1267ae4`, `main+0x27973d8`, `main+0x2799328`, `main+0x2138388` y `__memcpy_device` escribiendo fuera de
  las paginas mapeadas.
- `--frames 600` Vulkan: crash (`main+0x1263ea4`, leyendo 0x50).

Fallos observados (todos durante la carga asincrona de la pantalla de carga): aserciones de UE4 en
`AsyncLoading.cpp` lineas 1390 (`PackagesWithNodes`), 3190 (`PadButton_C ... does not have all load flags`), 3481
(`Serial size mismatch: Got 69, Expected 1442126` en `TU_LoadingFlake06/07/08`), 5263 (`Invalid object in Async
Objects Referencer`); cuelgue con `Waited for 10 seconds on IO....`; crashes de puntero nulo o indice corrupto en
codigo de UE4 (`main+0x1263ea4`, `main+0x1267ae4`, `main+0xaa072c`, `main+0x27973d8`, `main+0x2799328`,
`main+0x2138388`, `main+0xc80274`) y en `__memcpy_device`.

Sitio A (`main+0x1263ea4`, llamado desde el bucle `main+0x2162810` sobre el `TArray` de `[x19+8]`): el objeto
`x22 = [array]` queda a ceros (en otra corrida `[x22+0x40]` apunta a memoria a ceros) y `[x22+0x90] = 0` se pasa
como `x0`; la funcion accede a `[x0+0x50]`. La cadena de llamadas pasa por `AsyncLoading.cpp` (`main+0xc857e8`,
`main+0xc84f90`, `main+0xc8bca4`) y `UObjectGlobals.cpp` (`main+0xdc637c`).

Sitio B (`__memcpy_device`): p. ej. `memcpy(dst=0x3d7350000, src=0x3d60d0000, size=0x4d0000)` con la ultima pagina
mapeada de la region alias en `0x3d7800000` (traza `CRAFTED_TRACE=svc`: ultimo `svc 0x2c` en
`0x3d7000000+0x800000`, sin `svc 0x2d` que libere esa zona). La escritura cruza a una pagina sin mapear.

Comprobaciones de ABI de SDK 4.4.1 con desensamblado real:

- `nn::audio::SetAudioOutBufferInfo` (`sdk+0x184ed4`): `stp x1, x2, [x0, #8]; str x3, [x0, #0x18]` -> escribe
  +0x08 buffer, +0x10 buffer_size, +0x18 data_size; +0x00 y +0x20 no se tocan (corregido en `audout.c`).
- `nn::time::ClockSnapshot::ClockSnapshot()` (`sdk+0x17eee8`): `memset(0xd0)` -> coincide con el `ClockSnapshot` de
  0xd0 de `ov_system.c`.
- `nn::fs::detail::DirectoryServiceObjectAdapter::DoRead` (`sdk+0x5fa94`): `mov w8, #0x310` -> `DirectoryEntry`
  de 0x310, igual que `fs_host.c`.
- `nn::time::ToCalendarTime` (`sdk+0x17ffd0`) y `GetDeviceLocationName` (`sdk+0x17fe20`): `CalendarAdditionalInfo`
  de 0x18, `LocationName` de 0x24, igual que `ov_system.c`.
- `TimeZoneRule`: las funciones de `timesrv` manejan 0x4000 bytes (`sdk+0x181910`: `mov w2, #0x4000`), igual que
  `ov_system.c`.
- `nn::account::OpenPreselectedUser` (`sdk+0xb3478`): aserta si no se inicializo su servicio; el host reemplaza
  `nn::account::Initialize()`, asi que se overridea.
- `nn::os::detail::ThreadImpl` (`sdk+0x9577c-0x95784`) lee el TLS de `[TLR+0x1F0]` y lo escribe en `TPIDR_EL0`; el
  runtime ahora guarda ahi `t->tls`.
- Pruebas diferenciales del lifter con los NSO reales de Yoshi: `tests/diff/lift.py --encodings 5000
  --cases 3 --jobs 8` -> 10.000 encodings, 29.991 casos, 0 fallos; `tests/diff/atomic.py` -> 198 tests, 12.672
  casos, 0 fallos. Sin evidencia de bug en el codigo C generado (no se re-ejecuto `recomp/gen.py`).

Arreglos en `runtime/` de esta fase:

- `runtime/ov_system.c`: `nn::account::OpenPreselectedUser(UserHandle*)` y `nn::account::OpenUser(UserHandle*,
  Uid const&)` con el mismo usuario local que `TryOpenPreselectedUser` (`open_user_token`). Sin esto, UE4 llama a
  `OpenPreselectedUser` del SDK, que aserta (`sdk+0xb3478`, `[x21+0x10]`/`[x21+0x18]` a cero).
- `runtime/kernel.c`: `thr_new` escribe `t->tls` en `TLR+0x1F0` (lo que el arranque de hilo del SDK copia a
  `TPIDR_EL0`).
- `runtime/romfs.c`: con `CRAFTED_TRACE=fs` registra cada lectura de RomFS (handle, offset, tamano, tamano del
  archivo). Las relecturas consecutivas del mismo rango comparadas en ejecucion coincidieron siempre (experimento
  `CRAFTED_VERIFY_READS`, no incluido).

Bloqueante resuelto en la Fase 5B (ver abajo).

## Resultados de la Fase 5B (2026-12-24)

### Causa raiz

UE4 4.18 marca las texturas cocinadas de Switch con `NVN_TEXTURE_FLAGS_SPARSE` (`0x20`). Al crear cada textura,
`FNVNTextureBase` llama a `nvnTextureGetViewOffset` para cada nivel `1..NumMips` y calcula
`MipSizes[i-1] = MipOffsets[i] - MipOffsets[i-1]`; luego `RHILockTexture2D` reserva `MipSizes[mip]` bytes y copia
alli `BulkData.ElementCount` bytes cocinados con el layout real de NVN 4.4.1.

`runtime/nvn_tex.c` no implementaba las reglas de tiles sparse de 64 KiB de NVN 4.4.1 (confirmadas en `sdk`:
`f_70074d40d0`, `f_70074d425c`, `f_70074d455c`, `f_7007512818`, `f_7007512b30`, `f_7007512f40` y `f_7007513038`). En
texturas sparse con dimensiones no alineadas al tile (p. ej. `2688x288` DXT5: `0x150000` vs `0x160000`; `1920x912`
DXT5: `0x1e0000` vs `0x200000`; `384x384` DXT5: `0x30000` vs `0x40000`), `nvn_tex.c` subestimaba el tamano en 64-128
KiB y `memcpy` desbordaba el heap, corrompiendo objetos de `AsyncLoading` y disparando las aserciones/crashes de la
Fase 5A. En otras (`1920x1080` DXT1: `0x168000` vs `0x140000`; `2320x1080` DXT5: `0x366000` vs `0x320000`), usaba
`tileH=4` en vez del `tileH=3` del tile sparse.

Validacion contra las 343 copias de `copies2.log`:

- Antes del arreglo: 326 / 343 coincidencias (17 discrepancias, todas texturas `flags=0x20`).
- Con la formula sparse + mip tail de NVN 4.4.1: **343 / 343 coincidencias exactas (0 discrepancias)**.

### Correccion aplicada

- `runtime/nvn_tex.h` / `runtime/nvn_tex.c`:
  - Tabla de tiles sparse de 64 KiB de NVN 4.4.1 (`sparse_tile_gobs`) para texturas no lineales, no empaquetadas,
    no 1D/buffer y con `bpb` potencia de 2 (excluyendo formatos de 12 bytes).
  - Activacion solo cuando el nivel base cubre al menos un tile sparse (`sparse_base_active`); si no (`numTiles == 0`)
    o si la textura no lleva `NVN_TEXTURE_FLAGS_SPARSE`, mantiene intacto el algoritmo previo (conserva `legacy`).
  - Alineacion por nivel de `gobs_x` a `w_align = 1 << tileWLog2` fuera del mip tail (`level_gobs_x`) y alineacion
    de `layer_size` a 64 KiB en texturas sparse con capas.
  - Nueva funcion `nvn_tex_level_gobs_x(const nvn_texdesc *d, unsigned level)` sin modificar `struct nvn_texlayout`.
- `runtime/tex.h` / `runtime/tex_deswizzle.c`:
  - `nvn_bl_offset_gobs` y `tex_bl_copy_gobs` (conservando `nvn_bl_offset` y `tex_bl_copy` como wrappers); `move` y
    `nvn_texels_box` usan `nvn_tex_level_gobs_x`.
- `runtime/vk_texture.c`:
  - `upload_gpu` pasa `nvn_tex_level_gobs_x(d, lv)` en vez de `(row_bytes + 63) / 64` al shader `bl_deswizzle.comp`
    (el shader ya omite segmentos de padding cuando `xseg >= pc.pitch16`).

### Verificacion y estabilidad

- Con instrumentacion temporal `DIAG5B` aun activa (`--frames 300 --null-gfx`): reportes de overflow **36 -> 0**,
  `present 300 reached`, exit 0 (`503101 SVCs, 27 threads`). Instrumentacion revertida antes de las pruebas finales.
- Compilacion incremental con Ninja (0 warnings) y tests:
  - **5/5** `--frames 300 --null-gfx`: exit 0 en 13.8-14.0 s cada una (`present 300 reached`, `distinct procs 164`,
    `unimplemented 0`, `validation errors 0`, `shader failures 0`).
  - **3/3** `--frames 300` Vulkan real (GTX 1650): exit 0 en 18.9-26.6 s cada una (`present 300 reached`,
    `distinct procs 164`, `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`).
  - `CRAFTED_DESWIZZLE=check --frames 600` Vulkan: exit 0 en 33.1 s (`4097 regions, 61.4 MiB`, 0 filas con
    diferencias entre GPU y CPU).
  - `--frames 600 --shot ..\game_files\shot_600.png` Vulkan: exit 0 en 38.2 s (`present 600 reached`, 4.956.160
    llamadas NVN, 708.186 SVCs, 0 errores). La captura 1920x1080 muestra la pantalla "Elige un modo de juego"
    ("Modo apacible" / "Modo clasico") con texturas y tipografia limpias sin artefactos de deswizzle.
- Pruebas unitarias nuevas: `tests/nvn_tex_test.c` + `tests/nvn_tex_test.py` (texturas sparse de `copies2.log`,
  cadenas mip entrando al mip tail, fallback `numTiles == 0`, 1/2 bpp, 3D sparse, capas/cubemap alineadas a 64 KiB,
  casos no elegibles, regresiones no-sparse/MINIMAL_LAYOUT/LINEAR para `legacy` y round-trips de
  `nvn_swizzle`/`nvn_deswizzle`/`nvn_texels_box` verificando sentinelas en columnas de padding).
- Suite completa: `tests/nvn_tex_test.py` ok, `tools/check_content.py` exit 0, `tests/runtime_profile_smoke.py`
  (`legacy` y `yoshi`, 0 warnings), `tests/check_content_test.py`, `tests/audit_exefs_test.py`,
  `tests/game_profile_test.py`, `tests/hostenv_test.py`, `tests/extract_test.py` (12/12), `--selftest` (0 fallos) y
  `--probe-loader` (0 fallos).

## Resultados de la Fase 6A (2026-12-24)

Objetivo cumplido: avanzar en Vulkan real (GTX 1650, 1920x1080) desde "Elige un modo de juego" hasta el mapa del mundo
(**Region Ferroviaria**) y el primer nivel jugable en 3D (**Villa Locomotora**) con controles en vivo, persistencia de
guardado (`save:`) y audio continuo (`audout` / `audren`).

### Correcciones aplicadas

- `runtime/loader.c` (`resolve()`): precedencia de simbolos por orden de carga para definiciones `STB_WEAK`. Los
  `operator new`/`delete` debiles de `sdk` ceden ante los globales (`STB_GLOBAL`) de `main` (UE4 `FMemory`),
  evitando el crash `nnmem_nlib_debug_break` en `VibrationPlayer::D0` -> `CentralHeap::Free` al confirmar
  "Modo clasico".
- `runtime/main.c` (`rt_udf()`): volcado de registros y backtrace de frame pointers del guest al caer en `udf`.
- `runtime/vk.h`, `runtime/vk_texture.c`, `runtime/vk_exec_xfer.c`: propiedad GPU por nivel mip (`gpu_mips`,
  `vk_texture_gpu_written_level`, `all_mips`, `cpu_mips_range` y filtrado por mip en subida/descarga/write-back).
  En UE4 4.18, `RHIAsyncReallocateTexture2D` -> `CopySharedMips` copia los mips inferiores compartidos via
  `OP_COPY_T2T` y escribe los superiores por CPU en el pool mapeado; rastrear solo un flag global descartaba los
  mips cargados por CPU y corrompia las texturas del escenario 3D.
- `tools/xlate/Program.cs` + `runtime/vk_exec_draw.c`:
  - `Program.cs`: `SlotAt()` ahora mapea handles combinados de `c[2]` `[0x20, 0x120)` ademas de los separados
    `[0x168, 0x568)`, y `QueryTextureFormat()` consulta `ImgSlot` antes de `TexSlot`. Identidad nueva del traductor:
    `073dbd82d2bf0f69`.
  - `vk_exec_draw.c` (`type_of_handle()`): devuelve `GFX_TEX_BUFFER` cuando el slot es `NVN_TEXTURE_TARGET_BUFFER`
    antes de llamar a `vk_texture_by_id_locked()` (que devuelve `NULL` para buffer textures).
  - Esto corrige los personajes/mallas skinned invisibles: antes 43 shaders tenian `has no type, taken as 2D` en
    handles `0x8`/`0xA`/`0xC`/`0xE` y 0 bindings `type == 2` (`TextureBuffer`), colapsando los huesos a `(0,0,0)`.
    Tras el arreglo: 245 `.res.json` nuevos, **38 bindings `type == 2` (`TextureBuffer`)**, **0 notas `has no type`**
    y 0 avisos `W_TEXEL`.

### Verificacion en Vulkan real (GTX 1650, 1920x1080)

| Corrida | Frames | NVN calls | Distinct procs | SVCs | Errores | Resultado |
|---|---:|---:|---:|---:|---|---|
| `probe_skin` | 1800 | 22.318.080 | 165 | 1.784.028 | 0 | Todos los Yoshis (8) y la Piedra de los Sueños visibles y sombreados |
| `probe_6a2` (perfil limpio) | 5800 | 86.967.296 | 165 | 4.839.020 | 0 | Modo -> Titulo -> cinematicas (Bowsy/Kamek) -> **Region Ferroviaria** -> ficha **Villa Locomotora**; 3 commits `fs commit save`, `Slot00` de 9.860 B |
| `reload_audio` (mismo perfil) | 900 | 9.878.528 | 164 | 1.117.854 | 0 | `host save working copy: 1 files`, omite seleccion de modo y abre directo el titulo 3D; audio WASAPI 48 kHz x2, **1.439.744 samples PCM**, 2 buffers (32 ms), 0 underruns, 0 stalls |
| `probe_stage1` (copia del perfil) | 2300 | 28.212.224 | 165 | 1.922.643 | 0 | Gameplay 3D en **Villa Locomotora**; inputs `LS=1,0`/`B`/`Y`/`A` mueven a Yoshi, recogen monedas, ponen un huevo y suben plataformas |

En todas las corridas: `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`, 27 threads,
0 errores IPC ni de `nn::fs`. Unico aviso informativo no bloqueante: `nvn: SetDepthBounds ... depth-bounds test not
applied`.

### Suite de regresion y pruebas

- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` y `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: passed.
- `tests/xlate_smoke.py`: `spirv-val exit 0`.
- `yoshi_game.exe --selftest`: passed (0 fallos).
- `yoshi_game.exe --probe-loader`: passed (0 fallos, 146 overrides + 6 observers).

### Pendiente para la Fase 6B

- Adaptar offsets propios de Yoshi heredados de the legacy target: `frame_rate.c`, `game_settings.c`, `game_state.c`,
  `debug_warp.c`, `gfx_res.c`, `vk_scene.c`, `recomp/patches.py`, `installer/game.json`.
- Medir rendimiento real sin capturas/trazas y evaluar `CRAFTED_BIND_INC`, GPL y sesiones largas.

## Resultados de la Fase 6B (2026-12-24)

Objetivo: rendimiento real, resolucion nativa PC, `vk_scene.c` y frame pacing, solo en `runtime/`. Todo queda
aislado bajo el perfil `yoshi` (`CRAFTED_GAME_IS_YOSHI`) y `legacy` conserva sus valores.

### 1. Medicion base y resolucion interna actual

Sesion en **Villa Locomotora** con una copia del perfil con `Slot00` (`profile_6a_s1`) y el script de entrada
(`A` en los presents 600, 800, 1000, 1200 y 1400; en el present ~1700 ya se controla a Yoshi en el nivel), ventana y
swapchain **1920x1080**:

- Resolucion interna de render targets (`CRAFTED_PASS_PROBE=1830-1831` + `CRAFTED_UB_DUMP`): la escena 3D
  (depth D32F y color) es **1584x892** (0,825 de 1920x1080), con cadenas a la mitad (**792x446**) y un cuarto
  (**396x223**). Las imagenes de ventana del juego son 1920x1080 (`flags 0x9`, DISPLAY). El tamano es constante
  entre el titulo 3D y Villa Locomotora: es la resolucion interna del juego, no un efecto de `gfx_res.c`
  (`rs_out = 1`, `rs_scene = 1` en la base).
- Rendimiento base (60 fps, `CRAFTED_TRACE=perf`): gameplay a **60,0 fps** (intervalo medio 16,67 ms, max
  18,5-19,4 ms), **GPU 2,42-2,47 ms**, `bound: cpu`. La tasa nativa en gameplay es 60 fps (intervalo de presentacion 1
  de la ventana); en algunas pantallas el juego pone intervalo 2 (30 fps, p. ej. el titulo 3D).
- Con `CRAFTED_FPS_LIMIT=unlimited` (antes de tocar `frame_rate.c`): **180-182 fps** (GPU 4,06 ms), pero el juego
  corre ~3 veces mas rapido: `UEngine` tiene `bUseFixedFrameRate = 0` y `bUseNewFrameRateCtrl = 1`
  (`FrameCtrlIdealFPS = 60`), lo que fija `FApp::DeltaTime = 1/60` en cada frame sea cual sea el tiempo real.
- `CRAFTED_BIND_INC=1` con `unlimited`: 178-184 fps (sin cambio significativo frente a 180-182). GPL ya esta activo
  por defecto en esta GPU.

### 2. `runtime/vk_scene.c` para UE4 4.18.3

Valores reales medidos volcando los uniform buffers de los draws de juego (`CRAFTED_PASS_PROBE=1830-1831` +
`CRAFTED_UB_DUMP`, y `CRAFTED_SCENE_PROBE=1` + `CRAFTED_TRACE=gfx`):

| Constante | the legacy UE4 build | Yoshi UE4 4.18.3 |
|---|---:|---:|
| `sizeof(FViewUniformShaderParameters)` (`CRAFTED_VIEW_UB_SIZE`) | 4704 | **2848** |
| `WorldToClip` (offset en floats) | 16 | **16** |
| `ViewToClip` (offset en floats) | 112 | **96** |

Evidencia: el UB de 2848 bytes es identico (mismo SHA-256) en todos los passes y se enlaza en VS slot 0 y FS slot 0.
En el volcado de Villa Locomotora, float 16 es `WorldToClip` (misma 3x3 que float 0 = `TranslatedWorldToClip`, con
fila de traslacion `[14436, -1020, 10, 2131]`), float 96 es la proyeccion `ViewToClip`
(`[0][0]=1.99116`, `[1][1]=3.53985`, `[2][3]=1`, `[3][2]=10` = plano cercano; su inversa `ClipToView` en 112).
El sondeo encuentra camaras reales en gameplay (`ViewToClip[0][0]=1.9912 [1][1]=3.5398 near=10`) y en menus
(p. ej. `1.7321/3.0792` y `1.0000/1.7778`).

Cambios:
- `runtime/game_profile.h`: nuevos `CRAFTED_VIEW_UB_SIZE`, `CRAFTED_VIEW_WORLD_TO_CLIP` y
  `CRAFTED_VIEW_VIEW_TO_CLIP` por perfil.
- `runtime/vk_scene.c`: usa esos valores; `vk_scene_view_ub_size()` los expone; `_Static_assert` de que las dos
  matrices caben en los 128 floats que lee `vk_scene_view` y en el UB; log con `CRAFTED_TRACE=gfx` cuando encuentra
  la camara; `vk_scene_probe()` para el modo `CRAFTED_SCENE_PROBE=1`.
- `runtime/vk_exec_draw.c`: `scene_draw` usa `vk_scene_view_ub_size()` en vez de `4704` fijo, y se factoriza
  `scene_find_view()`.

`fsr`/`fsr3`/`dlss` de CraftedRecomp siguen detectando el draw de upscale de the legacy target por su hash de shader
(`UPSCALE_FS`); el de Yoshi es otro (`fs=78dfa451...`, pass de 3 vertices 1584x892 -> 1920x1080), asi que el
traductor de FSR 3.1/DLSS aun no reemplaza el upscale de Yoshi.
Con los offsets corregidos, el siguiente paso seria
anadir el hash del shader de upscale de Yoshi.

### 3. `runtime/gfx_res.c`: resolucion nativa PC

- `CRAFTED_SCENE_BASE` por perfil: `1.0` en `legacy`, `1080 / 892 = 1.21076` en `yoshi`
  (`CRAFTED_SCENE_HEIGHT 892.0f`).
`gfx_res_apply` multiplica `scene_scale()` (el porcentaje de `CRAFTED_SCENE_SCALE`, 50..120 %)
  por ese factor.
- Efecto en la misma sesion de Villa Locomotora:
  - antes: 3D a **1584x892** (targets de escena), 792x446 a la mitad, 396x223 a un cuarto;
  - despues: 3D a **1918x1080** (y 959x540 a la mitad) con `vk: render scale: game resolution x1, 3D x1.21076`;
  - a mayor ventana se mantiene la proporcion: el 3D sigue la altura de la ventana (1440p -> 2557x1440,
    4K -> 3836x2160, por formula).
- Validacion visual: captura en el mismo punto de Villa Locomotora (present 2000, mismo script) antes y despues,
  ambas 1920x1080: luminancia media 148,24 -> 147,99; gradiente medio horizontal (nitidez) 1,970 -> 2,083
  (+5,7 %).
Misma escena, HUD, cartel "1-1", corazones y monedas; sin artefactos ni errores de validacion.
- Coste: GPU media 2,42-2,47 ms -> 3,45-3,59 ms a 60 fps; sigue a 60,0 fps.
- `budget_ns()` (resolucion dinamica) usa `game_native_hz()` (60 en Yoshi, 30 en the legacy target) en vez de 30 fijo.

### 4. `runtime/frame_rate.c` para UE4 4.18.3

Offsets reales en `main` (todos verificados en ejecucion en Villa Locomotora, present 1860):

| Dato | Valor |
|---|---|
| GEngine | global `main+0x6036b38` -> slot `main+0x6916bc0` -> `UEngine*` |
| `UEngine::UpdateTimeAndHandleMaxTickRate` | `main+0x24b9d30` |
| `UEngine::bUseFixedFrameRate` | byte `+0x750`, bit `0x40` (valor nativo: 0) |
| `UEngine::bSmoothFrameRate` | byte `+0x750`, bit `0x20` (valor nativo: 1) |
| `UEngine::FixedFrameRate` | float `+0x754` = 60 |
| `UEngine::bUseNewFrameRateCtrl` | byte `+0x768`, bit `0x01` (valor nativo: 1) |
| `UEngine::FrameCtrlIdealFPS` | float `+0x76c` = 60 |
| `UEngine::FrameCtrlAverageFrameTimeBlendRate` | float `+0x770` = 0.1 |
| `UEngine::FrameCtrlThresholdFPS60` / `FrameCtrlMinFPS60` | `+0x774` = 57 / `+0x778` = 30 |
| `UEngine::FrameCtrlThresholdFPS30` / `FrameCtrlMinFPS30` | `+0x77c` = 28.5 / `+0x780` = 20 |
| `FApp::FixedDeltaTime` | `main+0x5b6b228` (slot `main+0x6036bb8`) = 1/30 |
| `FApp::DeltaTime` | `main+0x5b6b230` (slot `main+0x6036c38`) = 1/60 (float) |
| `FApp::bIsBenchmarking` | `main+0x609e2a0` (slot `main+0x6036a38`) |
| `FApp::bUseFixedTimeStep` | `main+0x609e2a2` (slot `main+0x6036a40`) |

Comportamiento implementado:
- Limite <= 60 (incluido el valor por defecto): no se toca nada; el juego usa su ritmo nativo (60 fps con intervalo 1,
  30 fps en las pantallas con intervalo 2).
El log no imprime ninguna linea de `frame rate:`.
- Limite > 60 (o `display`/`unlimited`): en el primer present se activa `bUseFixedFrameRate = 1`,
  `FixedFrameRate = limite` (`display` = refresco del monitor, `unlimited` = 240) y se apaga
  `bUseNewFrameRateCtrl`, de modo que `UpdateTimeAndHandleMaxTickRate` duerme hasta `1 / FixedFrameRate` y entrega
  `FApp::DeltaTime = 1 / FixedFrameRate`; `FApp::FixedDeltaTime` sigue a `DeltaTime`.
  Se registra `frame rate: fixed rate at <N> fps at present <k>` y
  `frame rate: FApp::FixedDeltaTime was 0.0333333; it follows the frame time above 60 fps`.
- A 120 fps: el trazado `perf` da 118,5-120,1 fps en gameplay (GPU 3,87 ms), sin errores.
  Para comprobar que no acelera el juego se corrio el mismo tramo a 60 fps (entrada en presents 600..1400, captura
  en 2000) y a 120 fps (entrada duplicada 1200..2800, captura en 4000): ambas capturas muestran el mismo estado de
  Villa Locomotora (misma posicion de Yoshi, cartel "1-1", corona de corazones y monedas).
- A `unlimited`: el motor pide 240 fps y llega a ~180 fps (GPU 4,07 ms).
En modo de tasa fija, si la maquina no
  sostiene el limite pedido el juego va mas lento (DeltaTime = 1/limite); nunca mas rapido.
El valor por defecto
  sigue siendo el ritmo nativo de 60 fps.

### 5. Aviso `SetDepthBounds`

Yoshi llama a `nvnCommandBufferSetDepthBounds` con `enable = 1`, `[0.02, 1]` (en profundidad invertida de UE4:
descarta la zona del plano lejano).
El runtime lo registra una vez y sigue dibujando sin el test:
`nvn: SetDepthBounds [0.02, 1]: depth-bounds test not applied (fragments outside the range are kept)`.

Soportarlo no es trivial: requiere `VK_EXT_depth_bounds_test` y su feature en `vk_device.c`,
`VK_DYNAMIC_STATE_DEPTH_BOUNDS`, un estado nuevo en `VkPipeState` y en la clave de pipeline (`vk_pipeline.c`),
una operacion nueva en el flujo de comandos (`nvn_obj.h`, `nvn_api_cmd.c`, `vk_exec.c`) y flags de estado en
`VkExec`.
Se evaluo y **se deja tal cual** en la Fase 6B: no se observo ningun artefacto visual por su ausencia en las
capturas de Villa Locomotora.
Queda anotado para mas adelante.

### 6. Bateria de validacion de esta fase

- **5/5** `--frames 300 --null-gfx`: exit 0 en 14 s cada una, `present 300 reached`, `unimplemented 0`, `validation
  errors 0`, `shader failures 0`, `draws skipped 0`, `boot: passed` (27 threads).
- **3/3** `--frames 300` Vulkan real (GTX 1650): exit 0 en 18-19 s, `present 300 reached`, 0 errores.
- **1x** `--frames 600` Vulkan con `--shot ..\game_files\shot_600.png`: exit 0 en 29 s, `present 600 reached`,
  `nvn calls 5273600`, 0 errores.
La captura 1920x1080 muestra la pantalla "Elige un modo de juego" ("Modo apacible" /
  "Modo clasico") con textos y texturas nitidos y sin artefactos de deswizzle.
- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` y `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: `nvn_tex_test: passed` (incluye el layout sparse que usa Yoshi).
- `tests/game_profile_c_test.py` (nuevo): comprueba las constantes C por perfil (UB 2848/16/96 en Yoshi vs
  4704/16/112 en the legacy target, 60/30 Hz nativos, stack, factor de escena 1080/892).
- `tests/xlate_smoke.py`: `spirv-val exit 0`.
- Resto de tests: `check_content_test.py`, `audit_exefs_test.py`, `game_profile_test.py`, `hostenv_test.py`,
  `extract_test.py` (12/12), `launcher/prefs_test.py`, todos exit 0.
- `yoshi_game.exe --selftest`: `selftest: passed (0 failures)`; `--probe-loader`: `probe-loader: passed (0 failures)`.

### Pendiente para la Fase 6C

- `recomp/patches.py`: parches propios de Yoshi si hacen falta (el actual solo tiene offsets de the legacy target y en
  `yoshi` la tabla esta vacia).
La logica de Yoshi que cuenta frames en vez de tiempo correra mas rapido por encima de 60 fps.
- `runtime/game_settings.c`, `runtime/game_state.c`, `runtime/debug_warp.c`, `runtime/settings_page.c`: boton PC
  Settings y pestana Debug de the legacy target desactivados en Yoshi.
- `installer/game.json` (metadatos del lanzador, sigue con los datos de the legacy target).
- Soporte real de `SetDepthBounds` (`VK_EXT_depth_bounds_test`).
- Hash del shader de upscale de Yoshi (`fs=78dfa451...` en el pass de 3 vertices 1584x892 -> 1920x1080) para que
  FSR 1, FSR 3.1 o DLSS reemplacen su draw de upscale.
- Revision de otros parametros de rendimiento de UE4 4.18.3 si se quiere subir de 60 fps de forma estable en todas
  las pantallas.

## Resultados de la Fase 6C (2026-12-24)

### 1. FSR 1 / FSR 3.1 / upscaling en Yoshi

- **Hash del shader de upscale de Yoshi** (`gfx_shader_input_id`, 32 bytes):
  `78dfa451f1f5081b317234e27db262b03cd929d8b13d1c02552e6cc584365b96`.
Es el fragment shader del pass de 3
  vertices que muestrea la imagen 3D como unica textura (`nres=1`, `type=3` = 2D, UB de FS de 64 bytes) y la
  escribe en la imagen de ventana de 1920x1080.
Registrado en `runtime/vk_exec_draw.c` (`UPSCALE_FS_GAME` bajo
  `CRAFTED_GAME_IS_YOSHI`); el de the legacy target queda igual.
- **Rectangulo de la imagen dentro de la textura**: en Yoshi la vista 3D (`1268x716` en texels del juego) se dibuja
  en la esquina superior izquierda de un buffer 3D mayor (`1584x892`).
`scene_draw` anota el tamano de la vista
  desde `ViewSizeAndInvSize` (offset float 472 de `FViewUniformShaderParameters`) con `vk_scene_note_view()`, y
  `upscale_draw` usa `vk_scene_view_rect()` en vez de las constantes `c3` de the legacy target (que en Yoshi son
  `[1/1584, 1/892, 1, 0, 0.166, 1.5, 1.5, 0]`, no el rectangulo de la imagen).
- **Resolucion nativa**: `CRAFTED_SCENE_HEIGHT` pasa de 892 (tamano del buffer) a **716** (altura real de la vista
  3D): `CRAFTED_SCENE_BASE = 1080 / 716 = 1.50838`.
A ventana 1920x1080 el buffer 3D queda en 2389x1345 y
  la vista 3D en **1913x1080**; a 1440p 2550x1440; a 4K 3825x2160.
- **Validacion en Villa Locomotora** (perfil `profile_6a_s1`, script de entrada `A` en 600/800/1000/1200/1400,
  captura en present 2000, 0 errores de validacion Vulkan en ambas):
  - `CRAFTED_UPSCALER=fsr` (por defecto): `vk: FSR upscales the 3D picture 1912.63x1080 to 1920x1080
    (sharpness 80)`, exit 0, `present 2000 reached (nvn calls 24409088, distinct procs 165, unimplemented 0,
    validation errors 0, shader failures 0, draws skipped 0)`.
Captura completa 1920x1080 (`shot_6c_villa_fsr1.png`,
    luma media 147,86; gradiente medio horizontal 2,535 frente a 2,082 del upscale propio del juego).
  - `CRAFTED_UPSCALER=fsr3`: `vk: FSR 3.1 upscales the 3D picture 1913x1080 to 1920x1080 (frame 10, near 10,
    fov 58.7 deg, jitter -0.250 0.167)`, despues `fov 26.2` / `31.5` en otras pantallas; exit 0, `present 2000
    reached ...
validation errors 0`.
Captura completa (`shot_6c_villa_fsr3.png`).
Esto valida en ejecucion los offsets de
    `vk_scene.c` de la Fase 6B (`VIEW_UB_SIZE 2848`, `WorldToClip 16`, `ViewToClip 96`) con FSR 3.1 real.
  - Captura previa (Fase 6B, upscale propio del juego, vista 1535x867): `shot_6c_before_6b_villa.png`.

Benchmark en Villa Locomotora (mismo perfil y script, `PLUKOMP_TRACE=perf`):

| Configuracion | Buffer 3D / vista 3D | Upscale | Gameplay fps | GPU media | Notas |
|---|---|---|---:|---:|---|
| Fase 6A (`15a993a`) | 1584x892 / 1268x716 | juego | 60,0 | 2,42-2,47 ms | base |
| Fase 6B (`9e1b8aa`) | 1918x1080 / 1535x867 | juego | 60,0 | 3,45-3,59 ms | 1% low 51,9 fps |
| Fase 6C | 2389x1345 / 1913x1080 | FSR 1 | 60,0 | 6,75-7,15 ms | 1% low 46,0 fps, `over 25 ms 6` |
| Fase 6C, `CRAFTED_FPS_LIMIT=120` | 2389x1345 / 1913x1080 | FSR 1 | ~110 | 7,36-7,46 ms | `fixed rate at 120 fps` |

A 60 fps la GPU sigue muy por debajo de 16,67 ms; a 120 fps el limite pasa a ser la GPU (~7,4 ms).

### 2. Metadatos del lanzador (`installer/game.json`)

- Nuevo `installer/game.yoshi.json`:
  `{"name": "Yoshi's Crafted World", "base_id": "01006000040C2000", "update_id": "01006000040C2800",
  "version": 65536, "display": "1.0.1", "romfs_bytes": 5626486892}`.
- `installer/make_release.py --game yoshi` empaqueta ese archivo como `versions/<version>/game.json`; con
  `legacy` (o sin `--game`) sigue usando `installer/game.json` sin cambios.
`installer/src/tasks.c` ya lee
  `base_id`, `update_id`, `version`, `display` y `romfs_bytes` de forma generica (el texto fijo del lanzador sigue
  diciendo the legacy target).
- Tests anadidos en `tests/game_profile_test.py` (seleccion de archivo meta por perfil y valores de Yoshi/the legacy target).

### 3. PC Settings (`game_settings.c` / `game_state.c` / `settings_page.c`)

No se conecta en Yoshi: los hooks son especificos de la UI UMG de the legacy target y no hay offsets limpios verificables en
Yoshi.
Evidencia sobre el `main` de Yoshi (tamano `0x715b000`):

- `runtime/game_settings.c` comprueba `main+0x8218d6a` para `"MyPlayerController"` en UTF-16: esa direccion queda
  fuera de la imagen de Yoshi.
- El `main` de Yoshi no contiene `"MyPlayerController"` en UTF-16 ni la cadena de estados de arranque
  `"OnStart, OnFirstBoot, "` de `runtime/game_state.c`.
- `main+0x291a530` (`TITLE_OPEN`), `main+0x2d5f210` (`TEXT_SET`) y demas caen en codigo arbitrario.
- La UI de Yoshi usa widgets UMG/Blueprint (p. ej.
`PadButton_C`, `/Game/Blueprints/UI/Common/PadButton`), distintos de
  las clases `UOptionTitlePresenter` / `UPauseMenuPresenter` de the legacy target que engancha `game_settings.c`.
- Para conectarlo harian falta: los objetos/vtables de los menus de titulo y pausa de Yoshi, la lista de botones y
  sus handlers de confirmacion/movimiento, las funciones de creacion de widgets/FText y los offsets del objeto de
  estado de secuencia de arranque.
Queda para una fase dedicada.
En ejecucion se mantiene el log
  `game: Yoshi's Crafted World: no game-specific hooks installed (the legacy boot sequence, Options and debug hooks
  are off)`.

### 4. `SetDepthBounds`

Yoshi llama a `nvnCommandBufferSetDepthBounds` una vez con `[0.02, 1]`; el runtime lo registra y no aplica el test.
Se mantiene tal cual: soportarlo requiere `VK_EXT_depth_bounds_test` y su feature en `vk_device.c`,
`VK_DYNAMIC_STATE_DEPTH_BOUNDS`, un campo nuevo en `VkPipeState` y en la clave de pipeline (`vk_pipeline.c`), y una
operacion nueva en el flujo de comandos (`nvn_obj.h`, `nvn_api_cmd.c`, `vk_exec.c`), y no se observa artefacto
visual en las capturas.

### 5. Verificacion de la Fase 6C

- `tools/check_content.py`: exit 0.
- `tests/runtime_profile_smoke.py`: `legacy` y `yoshi`, exit 0, 0 warnings.
- `tests/nvn_tex_test.py`: `nvn_tex_test: passed`.
- `tests/game_profile_c_test.py`: exit 0 (constantes por perfil; actualizado `CRAFTED_SCENE_BASE = 1080/716`).
- `tests/game_profile_test.py`: exit 0 (incluye metadatos de `installer/game.yoshi.json`).
- `tests/check_content_test.py`, `tests/audit_exefs_test.py`, `tests/hostenv_test.py`, `tests/extract_test.py`,
  `tests/launcher/prefs_test.py`, `tests/xlate_smoke.py`: exit 0.
- `yoshi_game.exe --selftest`: `selftest: passed (0 failures)`; `--probe-loader`: `probe-loader: passed (0 failures)`.
- Bateria: **5/5** `--frames 300 --null-gfx` y **3/3** `--frames 300` Vulkan real, exit 0, `present 300 reached`,
  0 errores; **1x** `--frames 600` Vulkan con `--shot ..\game_files\shot_600.png`: exit 0, `present 600 reached`,
  0 errores, captura de "Elige un modo de juego" (bbox 1350x810 centrada, igual que sin FSR).
- Capturas: `shot_6c_before_6b_villa.png` (6B, vista 1535x867), `shot_6c_villa_fsr1.png`,
  `shot_6c_villa_fsr3.png`.

## Resultados de la Fase 7 (2026-12-24)

Objetivo: QA de gameplay extendido (pausa, submenus, regreso al mapa, reentrada, 60 vs 120 fps), validacion de
1440p/4K con FSR 1 y FSR 3.1, auditoria del overlay del host y del lanzador para Yoshi (sin marca visible de
CraftedRecomp ni opciones exclusivas de the legacy target) y empaquetado de release con `installer/make_release.py --game yoshi`.

### 1. QA de gameplay extendido (Vulkan GTX 1650, perfil temporal con copia de `Slot00`)

Todas las corridas terminaron con exit 0, `distinct procs 165`, `unimplemented 0`, `validation errors 0`,
`shader failures 0` y `draws skipped 0`:

| Corrida | Frames | NVN calls | Notas y evidencia |
|---|---:|---:|---|
| `qa_60` (1080p FSR 1, 60 fps) | 4000 | 57.912.320 | Menu de pausa (`PLUS`), dialogo `"¿Quieres salir del nivel y regresar al mapa?"`, upscale de fondo de pausa a media resolucion (`959.33x543.017 -> 1920x1080`), submenu **Configuracion de controles** (Botones / Tipo de lanzamiento / Vibracion); GPU `6.05-6.09 ms`, `60.0 fps` en gameplay/pausa, audio WASAPI 48 kHz sin underruns ni stalls |
| `qa_120` (1080p FSR 1, limite 120) | 4100 | 51.864.576 | `fixed rate at 120 fps at present 3`, `FApp::FixedDeltaTime` sigue `DeltaTime`; timing real 1:1 (al frame 3400 = 1700x2 inicia el nivel, en 3550 camina, en 4000 pausa con 6 monedas y 10/20 corazones); GPU `6.59 ms` en pausa/carga |
| `qa_map_reenter` (1080p FSR 1, 60 fps) | 3600 | 47.986.688 | Pausa -> **Regresar al mapa -> Si** -> **Region Ferroviaria** (`Villa Locomotora 0/8`) -> cortina de carton -> reentrada a *Villa Locomotora* con tren en movimiento; GPU `6.06 ms`, `Slot00` actualizado y respaldado (`9.860 B`) |

No se detectaron nuevos servicios `nn::` sin implementar, errores de `fs commit save` ni temporizadores acelerados al
doble a 120 fps dentro del tramo probado de *Villa Locomotora*. Queda pendiente probar la finalizacion completa de
niveles largos a 120 fps para descartar logica dependiente de frames fuera del inicio.

### 2. Resoluciones altas (1440p / 4K), FSR 1 / FSR 3.1 y aspecto 21:9

Todas con exit 0, `distinct procs 165`, `unimplemented 0`, `validation errors 0`, `shader failures 0` y
`draws skipped 0` (capturas `shot_2000.png` inspeccionadas a tamano real):

| Corrida | Resolucion | Upscaler | Escala (`game` / `3D`) | Vista 3D -> salida | FPS / frame avg (GTX 1650) | VRAM |
|---|---|---|---|---|---|---|
| `res_1440_fsr1` | 2560x1440 | FSR 1 | `x1.33333` / `x1.50838` | `2550.17x1440 -> 2560x1440` | `59.8 fps` (`16.73 ms`) | ~1.8 GiB |
| `res_1440_fsr3` | 2560x1440 | FSR 3.1 | `x1.33333` / `x1.50838` | `2550x1440 -> 2560x1440` | `51.6 fps` (`19.40 ms`, GPU bound) | `2167 / 3515 MiB` |
| `res_4k_fsr1` | 3840x2160 | FSR 1 | `x2` / `x1.50838` | `3825.25x2160 -> 3840x2160` | `31.5 fps` (`31.70 ms`, GPU bound) | `2812 / 3300 MiB` |
| `res_4k_fsr3_ok` | 3840x2160 | FSR 3.1 | `x2` / `x1.50838` | `3825x2160 -> 3840x2160` | `13.5 fps` (`74.16 ms`, GPU/VRAM bound) | `2885 / 3097 MiB` |

- **Estado de 21:9**: desactivado en Yoshi (solo 16:9). `runtime/gfx_res.c` mantiene como no-op `rt_game_width`,
  `rt_canvas_slot_widen`, `rt_view_aspect_bits` y `rt_view_fov_bits` en el antiguo perfil (sin parches
  propios de `r.SetRes`/proyeccion en `recomp/patches.py`), y `runtime/vk_scene.c:174` filtra `shape < 1.70 ||
  shape > 1.86`.
- Unico detalle visual menor observado en `1440p FSR 3.1`: leve destello temporal en el contacto Yoshi/Shy Guy. En
  `4K FSR 3.1` se liberaron 4 texturas bajo presion de VRAM en la GTX 1650 de 4 GiB.

### 3. Overlay del host y lanzador para Yoshi (sin marca visible de CraftedRecomp)

Cambios aislados en el perfil `yoshi` (antes de eliminar el perfil heredado en `CraftedRecomp`):

- `runtime/debug_warp.c`: `debug_menu_on()` devuelve `0` en Yoshi y oculta `g_on`; la pestana `Debug` y el badge
  `DEBUG` ya no aparecen ni con `debug_menu = 1` en `settings.ini`.
- `runtime/settings_schema.c`:
  - `language_choices[]` con los **14 idiomas reales del NACP `0x7bff`** (`ru` / `"Russian"`, sin `pt-BR`).
  - Oculta `CRAFTED_GAME_ASPECT` y `game_aspect_choices[]` en Yoshi.
  - Texto de ayuda de `CRAFTED_FPS_LIMIT` corregido a `"Above 60 FPS is experimental..."` (y en espanol en
    `runtime/menu_locale.h`, que ademas suma `{"Russian", "Ruso"}`).
  - Pestana `"CraftedRecomp"` renombrada a `"General"` y `NEXT_START` cambiado a `" Applies the next time you start the game."`.
- `runtime/cfg_defaults.h`: `CRAFTED_FPS_LIMIT` por defecto pasa a `"60"` en Yoshi (`"30"` en the legacy target).
- `runtime/menu.c`: cabecera `"Yoshi"` y nota `"Yoshi's Crafted World"` en lugar de `"CraftedRecomp"` y
  `"Also in Options > PC Settings"`.
- `runtime/gfx_window_sdl.c`: titulo de ventana `"Yoshi's Crafted World"` y `SDL_HINT_APP_ID = "yoshi"`.
- `installer/build_launcher.py`: nuevo `--game` que define `-DCRAFTED_GAME_<GAME>` (por defecto `legacy`).
- `installer/src/main.c`, `installer/src/tasks.c`, `installer/src/util.c`, `installer/src/prefs.c`:
  - Logo del lanzador `"Yoshi"` / `"Crafted World, PC port"`; titulo de ventana y dialogos `"Yoshi's Crafted World"`;
    sin `"CraftedRecomp"` en textos visibles, errores ni avisos de ruta (`C:\Yoshi`).
  - `Update 1.0.1` en `Game files` y `--preview-install`; `SAFE[]` usa `60` FPS en Yoshi; pie de barra lateral en 3
    lineas y subtitulo de inicio acortado para evitar cualquier recorte.
  - `prefs.c` elimina el sufijo `" Applies the next time you start the game."` en la vista del lanzador.

Verificado visualmente con `ov_test` (2200 f, `debug_menu = 1`, 0 errores) y con capturas frescas del lanzador
empaquetado (`launcher_home.png`, `launcher_disp.png` mostrando `Frame limit: 60 FPS` y `General`,
`launcher_files.png` mostrando `Update 1.0.1`).

### 4. Empaquetado de release (`installer/make_release.py --game yoshi`)

Generado en `%TEMP%\yoshi_7\release_out` con `toolchain` mock (sin ensuciar el repo):

- `CraftedRecomp-0.4.0-windows-x64.zip` (`5.5 MiB`, SHA-256
  `3c5b9e8d5d6d0b8faae1e0ebe1fa3517167cc7d6d2525d47e200448989c8ff4f`), 290 entradas: `CraftedRecomp.exe`, `SDL3.dll`,
  `libiconv-2.dll`, `README.txt`, `versions/0.4.0/game.json` (metadatos de Yoshi `01006000040C2000` /
  `01006000040C2800` v65536), `toolchain.json`, `xlate/CraftedRecomp_xlate.exe` + `.id`, `runtime/`, `recomp/` y
  `tools/`.
- El binario extraido del zip arranca y renderiza `Home`, `Settings` (`60 FPS`, `General`) y `Game files`
  (`Update 1.0.1`) sin errores.
- Nota: los nombres internos de archivo/empaquetado (`CraftedRecomp.exe`, `CraftedRecomp-0.4.0-windows-x64.zip`, variables
  `CRAFTED_*`) y `installer/README.md` (`README.txt` dentro del zip, que aun menciona *the legacy target* 2.0.0) se
  conservan para no romper el perfil `legacy`.

### 5. Pendientes conocidos fuera de Fase 7

- Bug visual reportado en la cinematica del tren de *Villa Locomotora*: Kamek (la bruja) aparece en blanco solido
  (`probe_kamek6` en `%TEMP%\yoshi_6a\shots_kamek6\` pendiente de revisar).
- `recomp/patches.py` para posibles timers por frame en niveles largos >60 fps y para relacion de aspecto 21:9.
- Offsets propios de UI Blueprint de Yoshi si en el futuro se quiere integrar `PC Settings` dentro del menu del juego.
- `SetDepthBounds` (`VK_EXT_depth_bounds_test`) opcional (sin artefactos visibles actuales).

## Resultados de la pasada de optimizacion en `runtime/` (2026-12-24)

Benchmark determinista (copia temporal de `Slot00`, `2400` frames en *Villa Locomotora* con `bench_input.txt`,
GTX 1650, `FSR 1`, `sharpness 100`, `pipeline-cache.bin` caliente):

### Causas medidas
1. **`mem: mirror` (`5.33-5.62 MiB/frame`, `30-32` rangos/frame, `tracking cpu 0.89-0.96 ms/frame`)**: el grueso de
   los `MiB/frame` corresponde a paginas escritas por CPU (`5.21-5.40 MiB/f`) y snapshots de merge de shaders
   (`4.77-4.88 MiB/f`). El **`70-81%` del CPU de tracking** se iba en `pre-snap` (`0.62-0.99 ms/f`) porque
   `mirror_gap = 2` fusionaba regiones de 2 MiB separadas hasta 4 MiB, consultando paginas virtuales vacias
   (`105-114 MiB/f` en `31-32` llamadas `GetWriteWatch`).
2. **`vk_deswizzle` (`~521-656 MiB` en 1800-2400 frames)**: uploads reales por streaming en entrada de zona. Validado
   con `CRAFTED_DESWIZZLE=check`: **`9,216` regiones comparadas, `0 differ`**.
3. **Picos de `250-2612 ms` y `gpl: 0 fast links`**: ocurrian en frames de carga nuevos cuando `pipeline-cache.bin`
   aun no tenia el pipeline (`pipeline build 843-847 ms` con `CRAFTED_PIPE_WAIT=draw`). En una corrida aparte se
   descarto `CRAFTED_GPL_DRAW_BUILD=0` porque regreso a `37.8 fps` / `7.6 fps` 1% low y `188` frames >50 ms.

### Cambios aplicados (`runtime/vk_memory.c`)
- **`mirror_gap = 0` por defecto** (antes `2`): consulta solo regiones activas con mirrors en `vk_mem_mirror_begin()`.
- **Coalescing de paginas sucias contiguas (4 KiB)** en `mirror_sync()`: agrupa corridas contiguas antes de llamar
  a `range_add()`.

### Comparativa Antes vs. Despues (`yoshi_game.exe` en `Yoshi-PC\game\`)

| Metrica | Base `60 fps` | Opt `60 fps` | Base `unlimited` | Opt `unlimited` |
|---|---:|---:|---:|---:|
| Mean FPS (ventana) | 46.4 fps (exit) | **51.2 fps** (exit, +10.3%) | 39.0 fps (60s) | **60.8 fps** (40.8s, +55.9%) |
| 1% low | 8.9 fps (60s) | 8.3 fps (60s) / 33.9 (exit) | 9.4 fps | **12.3 fps** (+30.9%) |
| Frames >25 ms / >50 ms / >100 ms | 533 / 74 / 25 | 612 / **67** / **23** | 441 / 71 / 29 | **105** / **46** / **21** |
| `tracking cpu` (frame 1800) | 0.955 ms/f | **0.845 ms/f** (-11.5%) | 0.888 ms/f | **0.842 ms/f** (-5.2%) |
| `pre-snap` CPU (frame 1800) | 0.711 ms/f | **0.601 ms/f** (-15.5%) | 0.617 ms/f | **0.600 ms/f** (-2.8%) |
| `pre-snap` queries / MiB | 32.4 / 113.9 MiB | 33.0 / 110.9 MiB | 31.3 / 105.1 MiB | **23.2** / **91.6 MiB** (-25.9%) |
| `stay imported: budget` | 3 (4.5 MiB) | **0 (0.0 MiB)** | 4 (16.2 MiB) | **0 (0.0 MiB)** |
| `validation` / `shaders` / `skipped` | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |

### Verificacion
- `ninja` (`build/01006000040C2800-v65536`): `EXIT:0`, 0 warnings.
- `yoshi_game.exe --selftest`: `passed (0 failures)`.
- `yoshi_game.exe --probe-loader`: `passed (0 failures)`.
- `CRAFTED_DESWIZZLE=check`: `9,216` regiones comparadas, `0 differ`.
- Captura visual verificada sin texturas congeladas ni artefactos.
- Desplegado en `Yoshi-PC\game\yoshi_game.exe`.

## Resultados de la pasada integral de optimizacion (Fases A, B y C, 2026-12-24)

Base de partida: `631a567` (tras `mirror_gap=0` y coalescing en `mirror_sync()`).

### Hallazgo clave sobre `--shot` y metricas base
- Confirmado en `runtime/boot.c:298`: `if (!cfg->shot) vk_pipeline_async_enable();`. Pasar `--shot` desactivaba la
  compilacion asincrona de pipelines, causando los picos previos de `687-847 ms` en `pipeline build` y `gpl: 0 fast
  links` (ademas `SHOT=bench_end` introducia un readback de `~1.2 s`).
- Por ello, todas las corridas de benchmark de esta pasada usan `bench_input_noshot.txt` **sin `--shot`** y con
  `pipeline-cache.bin` caliente (2400 frames en *Villa Locomotora*, copia temporal de `Slot00`, GTX 1650, FSR 1).
- `yoshi_game.exe` registra FPS medios, `1% low`, conteo de frames `>25 / >50 / >100 ms` y los 5 peores frames; no
  reporta `0.1% low`.
- Con `CRAFTED_TRACE=perf` se confirmo que **el 100% de las subidas de textura se deswizzlean en GPU** (0 deswizzles
  CPU en 2400 frames) y que `vk_staging()` ya usa `HOST_ACCESS_RANDOM_BIT` (`HOST_CACHED`). Tampoco hubo cambios de
  `FPCR.RMode` en ninguna corrida.

### Tabla comparativa A0 -> Fase A (`5c173e5`) -> Fase B (`3d443e4`)

| Metrica (2404 f, sin `--shot`) | A0 `60 fps` | Fase A `60 fps` | Fase B `60 fps` | A0 `unlimited` | Fase A `unlimited` | Fase B `unlimited` |
|---|---:|---:|---:|---:|---:|---:|
| Tiempo total (s) | 58.8 | 59.7 | 59.9 | 34.2 | 36.1 | 35.1 |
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
| `yoshi_game.exe` (bytes / MiB) | 228,868,608 / 218.27 | 228,876,288 / 218.27 | **202,552,320 / 193.17** | igual | igual | igual |

Nota: en `a13_unlim.log` (Fase A antes del ruido del frame 4 en `fa_unlim`: `4686.5 ms` vs `2764.0 ms`), `unlimited`
marco **71.2 fps** en `33.8 s` (`replay max 162.6 ms`, `>25/50/100 ms: 85/38/18`), y en `a13_perf_diag.log` el estado
estacionario f2280 subio a **124.1 fps** (`replay avg 4.45 ms`) frente a `118.6 fps` (`4.91 ms`) en A0. En Fase B el
binario se redujo **-25.10 MiB (-11.5%)** y `unlimited` mejoro 1% low (`15.0 fps`), frames `>50/>100 ms` (`34/16`),
`tracking cpu` (`0.805 ms/f`) y `pre-snap` (`0.548 ms/f`, `22.5` queries).

### Cambios conservados vs. descartados
- **Conservados en Fase A (`5c173e5`)**:
  - `runtime/vk_memory.c`: cola `vk_guest_written` double-buffered (`gw_buf[2]`, `gw_lock`, `gw_drain_locked()`).
    Medido `a11_unlim`: `71.2 fps` (`33.8 s`), `tracking cpu 0.835 ms/f`, worst frame 4 `4429.1 -> 2742.7 ms`.
  - `runtime/vk_exec.h`, `vk_exec.c`, `vk_exec_draw.c`: early-out de `feedback_prepare()`, `ftex_serial` separado
    para `NVN_STAGE_FS`, `c0_info()` omite `ubo`/`dim` en draws graficos, `vk_exec_pass_begin()` solo si `!ex->in_pass`
    y `__builtin_prefetch` en `walk()`. Medido `a12_unlim`: `70.9 fps` (`34.0 s`), `>100 ms: 17 -> 15`.
  - `runtime/vk_exec_draw.c`, `cfg_defaults.h`: `CRAFTED_BIND_INC=1` por defecto con `float scale` en `BiMeta` y hasta
    2 support buffers. Verificado con `CRAFTED_BIND_INC=check`: **`0 mismatches`** en 2400 f (pipe state `48.5-58.9%`,
    vb `23.9-42.6%`); `a13_unlim`: `71.2 fps` (`33.8 s`), `>25 ms: 93 -> 85`.
  - `runtime/input.c`: hilo asincrono no bloqueante `rumble_thread` (`rumble_io_lock`, `atexit`).
- **Conservados en Fase B (`3d443e4`)**:
  - `runtime/cpu.h`, `runtime/simd_fp.h`, `recomp/layout.py`, `recomp/gen.py`: flag `--fpnative` (IEEE-754 nativo
    x86-64 sin checks software `FOKT`/`redo` en operaciones puras, mapeando `FPCR.RMode` -> `MXCSR.RC` con `RP`/`RM`
    invertidos). Test unitario `fpnative_test.c`: `0 failures` en ambos modos (`-Wall -Werror`). Regeneracion completa
    (`369/369` chunks, `520 s`, `0 unsupported`) y build (`438/438`, `11m16s`, `0 warnings`, `-25.10 MiB` en exe).
  - `tools/build_game.py`: flags `--arch` (default `x86-64-v3`), `--lto` (`off`/`thin`, default `off`), `--pgo-gen`
    y `--pgo-use`.
- **Descartados / no aplicados**:
  - `CRAFTED_GPL_DRAW_BUILD=0` (pasada previa): regreso a `37.8 fps` / `7.6 fps` 1% low / `188` frames >50 ms.
  - `CRAFTED_REPLAY_WORKERS=2`: regreso `71.2 -> 66.6 fps`, `33.8 -> 36.2 s`, `>25 ms: 85 -> 96`, `replay max: 162.6 -> 188.3 ms`.
  - `TEX_ASYNC` (deswizzle CPU en hilos): innecesario porque el 100% del deswizzle ocurre en GPU (`0` CPU deswizzles).
  - `--lto thin` por defecto: smoke test runtime-only paso en `17 s`, pero se deja opcional (`--lto off` por defecto)
    para mantener builds locales rapidos y con menor consumo de RAM.

### Fase C: pre-warmer, regresion, despliegue y release
- **Pre-warmer**: `runtime/vk_pipeline.c` ya precompila automaticamente los `644-645` pipelines en ~2.0-2.2 s en 12
  hilos usando `pipeline-keys.bin` + `pipeline-cache.bin`; no requiere cambios adicionales en el lanzador.
- **Regresion final sobre `Yoshi-PC\game\yoshi_game.exe` (`193.17 MiB`, `--fpnative`)**:
  - `--selftest`: `passed (0 failures)`; `--probe-loader`: `passed (0 failures)`.
  - `CRAFTED_DESWIZZLE=check` (1600 f): **`11,264` regiones comparadas, `0 differ`**, `0` errores Vulkan/shaders/skipped.
  - Vulkan 600 f (`task-506`): `EXIT600:0`, `present 600 reached` (`nvn calls 6744064`, `distinct procs 165`,
    `unimplemented 0`, `validation errors 0`, `shader failures 0`, `draws skipped 0`).
  - Vulkan 2400 f (`fb_60`, `fb_unlim`): `0` errores, `0` avisos `fpcr`/`rmode`; captura visual `shots_fb\final.png`
    identica en fisica/escena a `shots_fa\final.png`.
  - Suite Blood (`blood.exe test`, `task-505` con MSVC `vcvars64.bat`): **`25/25 passed`**, `0 failed`, `0 skipped`,
    `0 refused`.
  - Suite Python (`.venv\Scripts\python.exe`): `nvn_tex_test.py`, `game_profile_test.py`,
    `game_profile_c_test.py`, `xlate_smoke.py` (`spirv-val exit 0`) todos `RC:0`. `tools/check_content.py` solo fallo
    por el archivo local no rastreado `installer\assets\logo.png` (`3047 KiB` > `1024 KiB`); 0 fallos en archivos
    versionados.
- **Release `github-release\` actualizado** (toolchain zip reutilizado sin cambios):
  - `CraftedRecomp-0.1.0-windows-x64.zip`: `5,651,455 B` (`5.4 MiB`), SHA-256
    `cd38cc3f111dbed6155a37fd73714e81b7dfe4d06cd6605ea78846153fa370a0`.
  - `CraftedRecomp-toolchain-f22d119354ffc45c-windows-x64.zip`: `190,528,271 B` (`181.7 MiB`, intacto), SHA-256
    `58cc23bcfe8590c9f485e796698d9ba6e58e924a582158fc83869090d04b07a`.
  - `release.json` y `SHA256SUMS` actualizados.

## Correccion de Bokeh DoF en traductor de shaders (2026-12-25)

### Sintoma y causa raiz
- En escenas con profundidad de campo (Bokeh DoF de UE4 4.18), los personajes y bordes en foco mostraban un halo
  borroso coloreado hacia el fondo oscuro mientras las zonas desenfocadas uniformes (nubes cercanas y fondo lejano)
  permanecian nitidas en su interior.
- En el shader de vertices adaptativo de scatter Bokeh DoF (`shader-cache/in/27c446e6319b76bc...in`, previamente
  cacheado como `74106071...spv`), `Optimizer.cs` propagaba y eliminaba las copias `QuadSize = (0, 0)` de los
  sub-quads `SubQuadIndex != 0` directamente hacia los `PhiNode` del bloque de mezcla, dejando un bloque que solo
  contenia `Branch Merge`.
- `BranchElimination.cs` en `tools/vendor/ryujinx` eliminaba la rama condicional hacia `Merge` sin comprobar si el
  bloque destino tenia `PhiNode`. Al bajar los phis en `PhiFunctions.Remove()`, la rama tomada caia sobre la copia
  de `0.0` y anulaba `QuadSize` en el sub-quad 0 de cada bloque uniforme `2x2` fuera de foco; solo las siluetas de
  alto contraste (`bAdaptiveSplit == true`) seguian emitiendo quads bokeh sin peso del fondo oscuro.

### Correccion y verificacion
- Parche `tools/xlate/patches/0020-keep-phi-branches.patch`: agrega `HasPhi(BasicBlock target)` en
  `BranchElimination.cs` para impedir eliminar ramas condicionales cuyo destino contiene `PhiNode` (omitiendo
  `Instruction.Comment` previos).
- Traductor recompilado con nueva identidad `1a4f2a1cdc496d06` (`CraftedRecomp_xlate.exe`, `SHA-256`
  `8A2929C927BD58C231573CA054D98A3420FBF7A42C82A5BDA79E9566BEDF82C2`).
- Auditoria sobre los 637 `.in` cacheados: `637/637` traducidos sin fallos, `TOTAL_REAL_DROPS=0` (`27c446e6319b76bc`
  pasa de 29 a 30 `OpBranchConditional` con la guarda `SubQuadIndex != 0`), y `spirv-val --target-env vulkan1.3`
  con `0` errores en los 17 shaders revisados.
- Desplegado en `Yoshi-PC\game\` (invalidando solo `*.spv`, `*.res.json` y `pipeline-cache.bin`, conservando `in\`,
  `*.use`, `Slot00` y `settings.ini`).
- Verificacion Vulkan (`4610` frames, `CRAFTED_SCENE_SCALE=80`, `CRAFTED_UPSCALER=fsr`): `0` errores de validacion,
  `0` fallos de shaders, `0` `draws skipped`, `637` `.spv` regenerados. Comparacion visual en frames `1700`, `3000`
  y `4600`: Bokeh DoF suave y fiel en primer plano y fondo, sin halos artificiales de borde.
