"""Compile the generated C of one game version and link it with runtime/ into build/<version>/yoshi_game.exe.

Writes build/<version>/build.ninja and runs Ninja on it. Ninja keeps the build incremental: a chunk is recompiled
only when it, a header it includes or its flags change.

    python tools/build_game.py                    # newest generated/<title>-v<version> -> build/<title>-v<version>/
    python tools/build_game.py --jobs 8
    python tools/build_game.py --runtime-only     # compile runtime/ only (no link): a quick syntax check; works
                                                    # without generated code and compiles the runtime for --game
    python tools/build_game.py --runtime-only --game yoshi   # smoke build of runtime/ for a game profile

--game selects the game profile (tools/game_profile.py: yoshi; default: the game in the generated
layout.json, else yoshi). It becomes -DCRAFTED_GAME_<NAME>=1 for runtime/game_profile.h.

--lto defaults to thin: runtime/ C and C++ files get -flto=thin and the link runs ThinLTO with 4 jobs; generated
code is never built with LTO. --lto off disables it. Release builds omit debug info; --debug-info adds -g to
runtime/ C and C++ files. --arch sets -march for generated and runtime code and defines RT_CPU_LEVEL for the
runtime's CPU feature check: x86-64-v3 (default), x86-64-v2, x86-64, native (host features detected with clang) or
any other clang -march value. A layout.json with fpnative: true adds -DRT_FPNATIVE=1 to the runtime C flags.

build/<version>/modules.c carries the module layout, the linked function tables (runtime/dispatch.h), the expected
SHA-256 of each ExeFS file (tools/data/exefs_hashes.json) and the default ExeFS and RomFS paths, which yoshi_game.exe
uses unless its own command line names others.

Compile jobs share a memory budget: the default job count is the smaller of the CPU count and
(free RAM - 2 GiB) / JOB_MEM.

Design and flags from TotK Recomp tools/build_game.py (MIT); see THIRD_PARTY_NOTICES.md. Standard library only.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import game_profile  # noqa: E402
import hostenv  # noqa: E402
from build_shaders import stale as stale_shaders  # noqa: E402
from check_content import GENERATED_MARKER  # noqa: E402

hostenv.ensure()   # TEMP/TMP and the standard Windows variables clang and Ninja expect (tools/hostenv.py)

ROOT = Path(__file__).resolve().parent.parent
RUNTIME = ROOT / 'runtime'
WIN = os.name == 'nt'
EXE = 'yoshi_game.exe' if WIN else 'yoshi_game'
# CRAFTED_TOOLCHAIN names the player's toolchain (installer/toolchain.py, set by the launcher): clang, lld and Ninja
# come from its bin/ and the CLANG64 libraries below from its include/ and lib/, whatever else is installed. When it is
# not set on Windows and C:\msys64\clang64 has clang.exe, that CLANG64 prefix is used (hostenv.toolchain_prefix):
# the runtime links libc++, which the UCRT64 clang does not use.
TOOLCHAIN = hostenv.toolchain_prefix()
UCRT = TOOLCHAIN / 'bin' if TOOLCHAIN else Path(r'C:\msys64\ucrt64\bin')
# On Linux the player's toolchain (installer/toolchain_linux.py) is a sysroot of Ubuntu 24.04 packages: clang and lld in
# usr/lib/llvm-20/bin, Ninja in usr/bin, glibc, libstdc++ and the runtime's libraries under usr/, SDL3, the Vulkan
# headers and VMA under usr/local/, laid out as tools/setup_linux.sh installs them on a developer's machine. Its
# programs find its libraries through their RPATH (installer/toolchain_linux.py set_rpaths).
SYSROOT = TOOLCHAIN if TOOLCHAIN and not WIN else None
ROOTFS = SYSROOT or Path('/')
# The Vulkan headers and loader import library, SDL3, the Vulkan Memory Allocator header, glslc and spirv-val come from
# MSYS2 CLANG64 (packages mingw-w64-clang-x86_64-vulkan-devel, -sdl3, -vulkan-memory-allocator, -shaderc,
# -spirv-tools). Its headers are searched after the compiler's own (-idirafter), so its C library headers never
# replace those of the compiler in use.
CLANG64 = TOOLCHAIN or Path(r'C:\msys64\clang64')
# DLLs yoshi_game.exe loads from its own folder: SDL3 and the libiconv it imports.
RUNTIME_DLLS = [CLANG64 / 'bin' / 'SDL3.dll', CLANG64 / 'bin' / 'libiconv-2.dll'] if WIN else []
# Linux: the shared libraries copied beside the binary (rpath $ORIGIN, LINK_FLAGS) so that it runs where they are
# missing or older: SteamOS itself, the Steam Runtime's scout LD_LIBRARY_PATH runtime Steam starts a non-Steam game
# in. SteamLinuxRuntime_4 has all three, SDL3 3.4.18 against the 3.4.20 the build pins. The Vulkan loader, zlib and
# the C library always come from the system or the runtime: the loader must match the system's drivers.
BUNDLED_SOS = [] if WIN else ['libSDL3.so.0', 'libvpx.so.9', 'libopus.so.0']
# Their licences, copied into licenses/ beside them: SDL3's as its install from source put it (tools/setup_linux.sh),
# libvpx's and Opus's Debian copyright files (libvpx's carries the WebM patent grant).
BUNDLED_LICENSES = [] if WIN else [
    (ROOTFS / 'usr/local/share/licenses/SDL3/LICENSE.txt', 'SDL3.txt'),
    (ROOTFS / 'usr/share/doc/libvpx9/copyright', 'libvpx.txt'),
    (ROOTFS / 'usr/share/doc/libopus0/copyright', 'opus.txt'),
]

# Flags for generated code as TotK Recomp builds it (LAS Recomp's GENFLAGS plus -march for the FP/SIMD lowering).
GEN_FLAGS = ['-O1', '-fno-strict-aliasing', '-Wno-return-type', '-Wno-unused-label', '-fvisibility=hidden',
             '-march=x86-64-v3']
RT_FLAGS = ['-O2', '-Wall', '-Wno-unused-function', '-fno-strict-aliasing', '-march=x86-64-v3', '-std=gnu11']
if WIN:
    RT_FLAGS.append('-D_WIN32_WINNT=0x0A00')   # Windows 10 APIs (CPU sets, stack limits); llvm-mingw defaults lower
LINK_FLAGS = ['-fuse-ld=lld'] + (['-Wl,--stack,8388608', '-Wl,--no-insert-timestamp'] if WIN else ['-pthread'])
CXX_FLAGS = ['-O2', '-march=x86-64-v3', '-std=c++17', '-Wno-nullability-completeness']   # vk_vma.cpp, vk_fsr3.cpp, the FidelityFX SDK
if WIN:
    RT_FLAGS += ['-idirafter', str(CLANG64 / 'include'), '-idirafter', str(CLANG64 / 'include' / 'vma')]
    CXX_FLAGS += ['-idirafter', str(CLANG64 / 'include'), '-idirafter', str(CLANG64 / 'include' / 'vma')]
    LINK_FLAGS += ['-L', str(CLANG64 / 'lib')]
else:
    # tools/setup_linux.sh installs SDL3 into /usr/local, which clang, unlike gcc, does not search for libraries.
    # The binary looks for libraries in its own folder first (BUNDLED_SOS), with DT_RPATH, which unlike DT_RUNPATH is
    # searched before LD_LIBRARY_PATH: the Steam Runtime's LD_LIBRARY_PATH (scout) carries an older libopus and no
    # libvpx.so.9 or SDL3. $$ is Ninja's escape for $, and the quotes keep the shell from expanding $ORIGIN.
    if SYSROOT:   # headers and libraries from the toolchain's sysroot only, its usr/local/ included
        GEN_FLAGS.append(f'--sysroot={SYSROOT}')
        RT_FLAGS.append(f'--sysroot={SYSROOT}')
        CXX_FLAGS.append(f'--sysroot={SYSROOT}')
        LINK_FLAGS += [f'--sysroot={SYSROOT}', f'-L{SYSROOT / "usr" / "local" / "lib"}']
    else:
        LINK_FLAGS.append('-L/usr/local/lib')
    LINK_FLAGS += ["-Wl,-rpath,'$$ORIGIN'", '-Wl,--disable-new-dtags']
LINK_LIBS = (['-lbcrypt', '-lsynchronization', '-lntdll', '-lwinmm', '-lvulkan-1', '-lSDL3', '-luser32', '-lgdi32',
              '-lshell32', '-lole32', '-l:libvpx.a', '-l:libz.a', '-l:libopus.a', '-l:libwinpthread.a', '-Wl,-Bstatic', '-lc++', '-Wl,-Bdynamic'] if WIN
             else ['-lvulkan', '-lSDL3', '-lvpx', '-lz', '-lopus', '-l:libstdc++.a', '-lm', '-ldl'])
# Peak commit of one generated-chunk compile at -O1 (TotK Recomp's measurement: 120-180 MiB per ~3 MiB chunk, more for
# the function tables), with headroom.
JOB_MEM = 400 * 2**20


def tool(name):
    """A tool from the player's toolchain or MSYS2 UCRT64 when it is there, else from PATH."""
    exe = name + ('.exe' if WIN else '')
    if SYSROOT:
        for d in (SYSROOT / 'usr' / 'lib' / 'llvm-20' / 'bin', SYSROOT / 'usr' / 'bin'):
            if (d / exe).exists():
                return str(d / exe)
        sys.exit(f'{name} not found in the toolchain {SYSROOT}')
    if (WIN or TOOLCHAIN) and (UCRT / exe).exists():
        return str(UCRT / exe)
    if TOOLCHAIN:
        sys.exit(f'{name} not found in {UCRT}')
    found = shutil.which(name)
    if not found:
        sys.exit(f'{name} not found: install it (docs/building.md) or put it on PATH')
    return found


def ninja_path(p):
    return str(p).replace('\\', '/').replace(':', '$:').replace(' ', '$ ')


def cmd_path(p):
    s = str(p).replace('\\', '/')
    return f'"{s}"' if ' ' in s else s


def c_string(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def find_generated():
    """The newest generated/<title>-v<version>/ with layout.json, or None."""
    gens = sorted((p for p in (ROOT / 'generated').glob('*-v*') if (p / 'layout.json').is_file()),
                  key=lambda p: int(p.name.rsplit('-v', 1)[1]))
    return gens[-1] if gens else None


def newest_generated():
    gen = find_generated()
    if gen is None:
        sys.exit('no generated/<title>-v<version>/ with layout.json: run recomp/gen.py first')
    return gen


def read_layout(gen):
    """(modules, game, fpnative): [(name, base, size)], the game profile recorded by recomp/gen.py (or None) and
    whether layout.json says the generated code uses RT_FPNATIVE."""
    data = json.loads((gen / 'layout.json').read_text())
    mods = [(m['name'], int(m['base'], 16), int(m['size'], 16)) for m in data['modules']]
    return mods, data.get('game'), bool(data.get('fpnative', False))


def stub_layout(out):
    """Minimal layout.h for --runtime-only without generated C: runtime/memory.c only needs MOD_MAIN_BASE."""
    out.mkdir(parents=True, exist_ok=True)
    write_if_changed(out / 'layout.h', '\n'.join([
        '// Stub layout for --runtime-only without generated C; written by tools/build_game.py. Do not edit.',
        '#pragma once',
        '#define MOD_MAIN_BASE 0x7000000000ull',
        '#define MOD_MAIN_SIZE 0x0ull',
        '#define MOD_COUNT 1',
        '#define MOD_LIST(X) X(main, MAIN)',
        '']))


def chunk_files(gen, mod):
    """The C files of a module, in the order of its manifest: chunks, then the table."""
    man = json.loads((gen / mod / 'manifest.json').read_text())
    files = [gen / mod / f for f in man['chunks']] + [gen / mod / f'{mod}_table.c']
    missing = [f for f in files if not f.is_file()]
    if missing:
        sys.exit(f'{mod}: {len(missing)} generated files missing, first {missing[0]}: run recomp/gen.py again')
    return files


def exefs_hashes(title, version):
    """{file: sha256} of the ExeFS this build expects, from tools/data/exefs_hashes.json."""
    data = json.loads((ROOT / 'tools' / 'data' / 'exefs_hashes.json').read_text())
    # main.npdm is left out: releases of one version differ in its signature, and runtime/boot.c check_npdm checks
    # the launch settings it reads (tools/extract.py METADATA_FILES).
    hashes = {n: h for n, h in data.get(title, {}).get(str(version), {}).items() if n != 'main.npdm'}
    for name, value in hashes.items():
        if not isinstance(value, str):
            sys.exit(f'{title} v{version} {name}: the runtime checks one hash per file; this entry lists several')
    return hashes


def module_glue(layout, linked, hashes, paths):
    out = [f'// Module glue written by tools/build_game.py; do not edit. {GENERATED_MARKER}',
           '#include "dispatch.h"', '#include "host.h"', '#include "layout.h"', '']
    for name, base, size in layout:
        u = name.upper()
        out.append(f'_Static_assert(MOD_{u}_BASE == {base:#x}ull && MOD_{u}_SIZE == {size:#x}ull, '
                   f'"layout.h and layout.json disagree on {name}");')
    out += ['', 'const RtLayoutEntry rt_layout[] = {']
    out += [f'    {{"{n}", MOD_{n.upper()}_BASE, MOD_{n.upper()}_SIZE}},' for n, _, _ in layout]
    out += ['};', f'const int rt_layout_count = {len(layout)};', '']
    for name in linked:
        out += [f'extern const uint64_t {name}_fn_addrs[];', f'extern const GuestFn {name}_fn_ptrs[];',
                f'extern const uint64_t {name}_fn_count;']
    out += ['', 'int rt_linked_modules(RtModule *out, int max) {', '    int n = 0;']
    for name in linked:
        u = name.upper()
        out.append(f'    if (n < max) out[n++] = (RtModule){{"{name}", MOD_{u}_BASE, MOD_{u}_SIZE, {name}_fn_addrs, '
                   f'{name}_fn_ptrs, {name}_fn_count}};')
    out += ['    return n;', '}', '', 'const RtFileHash rt_exefs_sha256[] = {']
    out += [f'    {{{c_string(f)}, {c_string(h)}}},' for f, h in sorted(hashes.items())]
    out += ['    {0, 0}', '};', f'const int rt_exefs_sha256_count = {len(hashes)};', '']
    for name in ('exefs', 'romfs'):
        out.append(f'const char rt_default_{name}[] = {c_string(paths[name].as_posix())};')
    version = (ROOT / 'VERSION').read_text().strip() if (ROOT / 'VERSION').is_file() else 'unknown'
    out += [f'const char rt_port_version[] = {c_string(version)};', '']
    return '\n'.join(out)


# AMD's FidelityFX SDK, the FSR 3.1 upscaler's part (runtime/third_party/FidelityFX/README.md): its host headers, the
# blob lookup's declaration and the SPIR-V header of tools/ffx_shaders.py, for its sources and runtime/vk_fsr3.cpp
FFX = RUNTIME / 'third_party' / 'FidelityFX'
FFX_INC = ' '.join(f'-I {cmd_path(d)}' for d in (FFX / 'sdk' / 'include', FFX / 'sdk' / 'src' / 'backends' / 'shared',
                                                 FFX / 'spirv'))


def runtime_sources():
    other = 'linux.c' if WIN else 'win32.c'
    ffx = [p for d in ('shared', 'backends/vk', 'components/fsr3upscaler') for p in (FFX / 'sdk' / 'src' / d).glob('*.cpp')]
    return sorted([p for p in list(RUNTIME.rglob('*.c')) + list(RUNTIME.glob('*.cpp'))
                   if p.name != other and 'third_party' not in p.parts and not p.name.endswith('_test.c')] + ffx)


def write_if_changed(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.is_file() or path.read_text(encoding='utf-8') != text:
        path.write_text(text, encoding='utf-8')


def resource_compiler():
    """Toolchain llvm-windres first, then the Windows SDK rc.exe."""
    for name in ('llvm-windres.exe', 'llvm-windres'):
        p = CLANG64 / 'bin' / name
        if p.is_file():
            return 'windres', p
    w = shutil.which('llvm-windres')
    if w:
        return 'windres', Path(w)
    sdk = Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Windows Kits' / '10' / 'bin'
    choices = []
    if sdk.is_dir():
        for d in sdk.iterdir():
            exe = d / 'x64' / 'rc.exe'
            if exe.is_file():
                try:
                    key = tuple(int(x) for x in d.name.split('.'))
                except ValueError:
                    key = (0,)
                choices.append((key, exe))
    if choices:
        return 'rc', max(choices, key=lambda x: x[0])[1]
    w = shutil.which('rc.exe')
    if w:
        return 'rc', Path(w)
    return None, None


def version_rc_header(version, desc, orig, internal):
    import re
    nums = [int(x) for x in re.findall(r'\d+', version)[:4]]
    while len(nums) < 4:
        nums.append(0)
    csv = ','.join(str(x) for x in nums)
    return (
        f'#define CRAFTED_VER_CSV {csv}\n'
        f'#define CRAFTED_VER_STR "{version}"\n'
        f'#define CRAFTED_RC_DESC "{desc}"\n'
        f'#define CRAFTED_RC_ORIG "{orig}"\n'
        f'#define CRAFTED_RC_INTERNAL "{internal}"\n'
    )


def compile_game_res(out):
    """Compile runtime/platform/game.rc into out/game.res on Windows if a resource compiler is available."""
    rc_file = RUNTIME / 'platform' / 'game.rc'
    if not WIN or not rc_file.is_file():
        return None
    kind, rc_tool = resource_compiler()
    if not rc_tool:
        print('build: note: llvm-windres / rc.exe not found; skipping Windows manifest/version resource', flush=True)
        return None
    version = (ROOT / 'VERSION').read_text(encoding='utf-8').strip() if (ROOT / 'VERSION').is_file() else '0.0.0'
    write_if_changed(out / 'ver_rc.h', version_rc_header(version, 'CraftedRecomp Game Runtime', EXE, 'yoshi_game'))
    res = out / 'game.res'
    if kind == 'windres':
        cmd = [str(rc_tool), '-I', str(out), '-I', str(rc_file.parent), str(rc_file), '-O', 'coff', '-o', str(res)]
    else:
        cmd = [str(rc_tool), '/nologo', '/I', str(out), '/fo', str(res), rc_file.name]
    r = subprocess.run(cmd, cwd=str(rc_file.parent))
    if r.returncode:
        sys.exit('build: failed to compile runtime/platform/game.rc')
    return res


def ninja_file(gen, out, mods, depth, cc, cxx, runtime_only, defines=(), extra_link=()):
    inc = f'-I {cmd_path(RUNTIME)} -I {cmd_path(gen)}'
    defs = ' '.join(cmd_path(d) for d in defines)
    lines = [
        '# Written by tools/build_game.py; do not edit.',
        'ninja_required_version = 1.10',
        f'builddir = {ninja_path(out)}',
        f'cc = {cmd_path(cc)}',
        f'genflags = {" ".join(cmd_path(f) for f in GEN_FLAGS)} {defs} {inc}',
        f'rtflags = {" ".join(cmd_path(f) for f in RT_FLAGS)} {defs} {inc}',
        f'cxx = {cmd_path(cxx)}',
        f'cxxflags = {" ".join(cmd_path(f) for f in CXX_FLAGS)} {defs} {inc} {FFX_INC}',
        f'ldflags = {" ".join(cmd_path(f) for f in LINK_FLAGS)}',
        f'libs = {" ".join(LINK_LIBS)}',
        '', 'pool gen', f'  depth = {depth}', '',
        'rule cc_gen', '  command = $cc $genflags -MD -MF $out.d -c $in -o $out', '  deps = gcc',
        '  depfile = $out.d', '  description = CC $in', '',
        'rule cc_rt', '  command = $cc $rtflags -MD -MF $out.d -c $in -o $out', '  deps = gcc',
        '  depfile = $out.d', '  description = CC $in', '',
        'rule cxx_rt', '  command = $cxx $cxxflags -MD -MF $out.d -c $in -o $out', '  deps = gcc',
        '  depfile = $out.d', '  description = CXX $in', '',
        # AMD's FidelityFX SDK (runtime/third_party/FidelityFX/sdk/src, the FSR 3.1 upscaler and its Vulkan backend):
        # ffx_compat.h is force-included so it builds with clang (what MSVC's headers bring in on their own, the _s string
        # functions); -w: AMD's code is not ours to fix
        'rule cxx_ffx', f'  command = $cxx $cxxflags {FFX_INC} -include ffx_compat.h -I {cmd_path(FFX)} '
        f'-I {cmd_path(FFX / "sdk" / "src" / "shared")} -w -MD -MF $out.d -c $in -o $out', '  deps = gcc',
        '  depfile = $out.d', '  description = CXX $in', '',
        'rule link', '  command = $cc $ldflags @$out.rsp $libs -o $out', '  rspfile = $out.rsp',
        '  rspfile_content = $in_newline', '  description = LINK $out', '',
    ]
    gen_objs, rt_objs = [], []
    if not runtime_only:
        for mod, files in mods.items():
            for f in files:
                o = out / 'obj' / mod / (f.stem + '.o')
                lines += [f'build {ninja_path(o)}: cc_gen {ninja_path(f)}', '  pool = gen']
                gen_objs.append(o)
    for src in runtime_sources() + ([] if runtime_only else [out / 'modules.c']):
        rel = src.relative_to(RUNTIME) if src.is_relative_to(RUNTIME) else Path(src.name)
        o = out / 'obj' / 'runtime' / rel.with_suffix('.o')
        rule = 'cxx_ffx' if src.is_relative_to(FFX) else 'cxx_rt' if src.suffix == '.cpp' else 'cc_rt'
        lines.append(f'build {ninja_path(o)}: {rule} {ninja_path(src)}')
        rt_objs.append(o)
    every = gen_objs + rt_objs + list(extra_link)
    lines.append('build runtime: phony ' + ' '.join(ninja_path(o) for o in rt_objs))
    if runtime_only:
        lines += ['default runtime', '']
    else:
        exe = out / EXE
        lines += [f'build {ninja_path(exe)}: link ' + ' '.join(ninja_path(o) for o in every),
                  'build generated: phony ' + ' '.join(ninja_path(o) for o in gen_objs),
                  f'default {ninja_path(exe)}', '']
    return '\n'.join(lines)


def system_so(soname):
    """The file the dynamic linker's cache gives for soname (ldconfig -p), the one the binary was linked against;
    with the player's toolchain, the toolchain's."""
    if SYSROOT:
        for d in ('usr/local/lib', 'usr/lib/x86_64-linux-gnu'):
            if (SYSROOT / d / soname).exists():
                return (SYSROOT / d / soname).resolve()
        return None
    out = subprocess.run(['/sbin/ldconfig', '-p'], capture_output=True, text=True).stdout
    for line in out.splitlines():
        name, _, path = line.strip().partition(' => ')
        if name.split(' ', 1)[0] == soname and 'x86-64' in name:
            return Path(path).resolve()
    return None


def copy_if_changed(src, dst):
    if not dst.is_file() or dst.stat().st_size != src.stat().st_size or dst.stat().st_mtime < src.stat().st_mtime:
        shutil.copy2(src, dst)


def free_ram():
    if WIN:
        import ctypes

        class MemStatus(ctypes.Structure):
            _fields_ = [('dwLength', ctypes.c_ulong), ('dwMemoryLoad', ctypes.c_ulong),
                        ('ullTotalPhys', ctypes.c_ulonglong), ('ullAvailPhys', ctypes.c_ulonglong),
                        ('ullTotalPageFile', ctypes.c_ulonglong), ('ullAvailPageFile', ctypes.c_ulonglong),
                        ('ullTotalVirtual', ctypes.c_ulonglong), ('ullAvailVirtual', ctypes.c_ulonglong),
                        ('ullAvailExtendedVirtual', ctypes.c_ulonglong)]
        st = MemStatus()
        st.dwLength = ctypes.sizeof(st)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(st))
        return st.ullAvailPhys
    # MemAvailable counts the page cache the kernel can drop. SC_AVPHYS_PAGES is MemFree only, which is near zero
    # right after the game is extracted (gigabytes sit in the cache) and held the build to one compile at a time.
    try:
        with open('/proc/meminfo') as f:
            for line in f:
                if line.startswith('MemAvailable:'):
                    return int(line.split()[1]) * 1024
    except OSError:
        pass
    return os.sysconf('SC_AVPHYS_PAGES') * os.sysconf('SC_PAGE_SIZE')


def host_cpu_level(cc, march):
    """RT_CPU_LEVEL for -march=<march>: the features clang enables for that target, read from its predefined macros."""
    r = subprocess.run([cc, f'-march={march}', '-dM', '-E', '-x', 'c', '-'], input='', capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'{cc} -march={march} failed while detecting CPU features: {r.stderr.strip()}')
    macros = {line.split()[1] for line in r.stdout.splitlines() if line.startswith('#define ')}
    if {'__AVX2__', '__FMA__', '__BMI2__'} <= macros:
        return 3
    if {'__SSE4_2__', '__POPCNT__'} <= macros:
        return 2
    return 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--gen', type=Path, help='generated C directory (default: the newest generated/<title>-v<version>)')
    ap.add_argument('--out', type=Path, help='build directory (default build/<title>-v<version>)')
    ap.add_argument('--exefs', type=Path, help='default ExeFS directory baked into the exe')
    ap.add_argument('--romfs', type=Path, help='default RomFS directory baked into the exe')
    ap.add_argument('--jobs', type=int, help='parallel generated-code compiles (default: by free memory)')
    ap.add_argument('--runtime-only', action='store_true', help='compile runtime/ only, no generated code, no link')
    ap.add_argument('--game', help='game profile (yoshi, yoshi; default: the one in layout.json, else '
                                    'yoshi; tools/game_profile.py)')
    ap.add_argument('--keep-going', action='store_true', help='build what does not depend on a failed step')
    ap.add_argument('--no-bundle', action='store_true',
                    help='Linux: do not copy SDL3, libvpx and Opus beside the binary (it then uses the system\'s)')
    ap.add_argument('--arch', default='x86-64-v3',
                    help='target -march value and RT_CPU_LEVEL (default: x86-64-v3 -> 3; x86-64-v2 -> 2; x86-64 -> 1; '
                         'native or any other clang -march: features detected with clang)')
    ap.add_argument('--debug-info', action='store_true',
                    help='add -g to runtime/ C and C++ flags (release builds omit debug info)')
    ap.add_argument('--lto', choices=['off', 'thin'], default='thin',
                    help='runtime/ ThinLTO: thin adds -flto=thin to runtime/ only and links with 4 ThinLTO jobs; '
                         'off disables it (default: thin)')
    ap.add_argument('--pgo-gen', nargs='?', const='', default=None, metavar='DIR',
                    help='build with -fprofile-instr-generate[=DIR] for PGO collection')
    ap.add_argument('--pgo-use', metavar='PROFDATA', help='build with -fprofile-instr-use=PROFDATA')
    ap.add_argument('--target',help='ninja target to build instead of the default (generated, runtime)')
    args = ap.parse_args()

    # Apply requested architecture, CPU level, ThinLTO, debug info and PGO flags cleanly
    march = args.arch
    if march == 'x86-64-v3':
        cpu_level = 3
    elif march == 'x86-64-v2':
        cpu_level = 2
    elif march == 'x86-64':
        cpu_level = 1
    else:
        cpu_level = host_cpu_level(tool('clang'), march)
    for lst in (GEN_FLAGS, RT_FLAGS, CXX_FLAGS):
        for i, fl in enumerate(lst):
            if fl.startswith('-march='):
                lst[i] = f'-march={march}'
                break
    RT_FLAGS[:] = [fl for fl in RT_FLAGS if not fl.startswith('-DRT_CPU_LEVEL=')]
    RT_FLAGS.append(f'-DRT_CPU_LEVEL={cpu_level}')
    if args.lto == 'thin':
        RT_FLAGS.append('-flto=thin')
        CXX_FLAGS.append('-flto=thin')
        LINK_FLAGS.extend(['-flto=thin', '-Wl,--thinlto-jobs=4'])
    if args.debug_info:
        RT_FLAGS.append('-g')
        CXX_FLAGS.append('-g')
    if args.pgo_gen is not None:
        pf = f'-fprofile-instr-generate={args.pgo_gen}' if args.pgo_gen else '-fprofile-instr-generate'
        GEN_FLAGS.append(pf)
        RT_FLAGS.append(pf)
        RT_FLAGS.append('-DCRAFTED_PGO_GEN')   # platform plat_exit: __llvm_profile_dump before ExitProcess
        CXX_FLAGS.append(pf)
        LINK_FLAGS.append(pf)
    elif args.pgo_use:
        pf = f'-fprofile-instr-use={args.pgo_use}'
        extra = [pf, '-Wno-profile-instr-out-of-date', '-Wno-profile-instr-unprofiled']
        GEN_FLAGS.extend(extra)
        RT_FLAGS.extend(extra)
        CXX_FLAGS.extend(extra)
        LINK_FLAGS.append(pf)

    game = game_profile.GAME
    gen = args.gen.resolve() if args.gen else (None if args.runtime_only else newest_generated())
    layout, gen_game, fpnative = read_layout(gen) if gen is not None else ([], None, False)
    if fpnative:
        RT_FLAGS.append('-DRT_FPNATIVE=1')
    if gen_game and gen_game != game:
        sys.exit(f'{gen}/layout.json was generated for {gen_game}, expected {game}')
    if gen is None:
        # --runtime-only without generated code: stub layout.h, built under build/runtime-yoshi.
        out = (args.out or ROOT / 'build' / 'runtime-yoshi').resolve()
        stub_layout(out)
        gen_for_inc = out
    else:
        out = (args.out or ROOT / 'build' / ('runtime-yoshi' if args.runtime_only else gen.name)).resolve()
        gen_for_inc = gen
    mods = {name: chunk_files(gen, name) for name, _, _ in layout} if not args.runtime_only else {}
    if gen is not None and not args.runtime_only:
        title, version = gen.name.rsplit('-v', 1)
        extract = ROOT / 'build' / 'extract' / title / f'v{version}'
        paths = {'exefs': (args.exefs or extract / 'exefs').resolve(),
                 'romfs': (args.romfs or extract / 'romfs').resolve()}
        write_if_changed(out / 'modules.c', module_glue(layout, list(mods), exefs_hashes(title, version), paths))
    defines = []
    cpus = os.cpu_count() or 4
    jobs = args.jobs or max(1, min(cpus, int((free_ram() - 2 * 2**30) // JOB_MEM)))
    cc, cxx = tool('clang'), tool('clang++')
    stale = stale_shaders(RUNTIME)
    if stale:
        sys.exit(f'{stale[0]}: its SPIR-V header no longer matches; run python tools/build_shaders.py')
    res = compile_game_res(out) if not args.runtime_only else None
    extra_link = [res] if res is not None else []
    write_if_changed(out / 'build.ninja', ninja_file(gen_for_inc, out, mods, jobs, cc, cxx, args.runtime_only,
                                                      defines, extra_link))
    cmd = [tool('ninja'), '-C', str(out), '-j', str(max(jobs, cpus))]
    if args.keep_going:
        cmd += ['-k', '0']
    if args.target:
        cmd.append(args.target)
    what = gen.name if gen is not None else 'runtime only'
    print(f'build: {what} -> {out} (game {game}, {jobs} generated-code jobs, {cc})', flush=True)
    rc = subprocess.call(cmd)
    if rc == 0 and not args.runtime_only:
        for dll in RUNTIME_DLLS:   # loaded from the exe's folder; copied when missing or changed
            dst = out / dll.name
            if not dll.is_file():
                sys.exit(f'{dll} not found: install the MSYS2 CLANG64 packages (docs/building.md)')
            copy_if_changed(dll, dst)
        for so in ([] if args.no_bundle else BUNDLED_SOS):   # copied under the soname the binary asks for
            src = system_so(so)
            if not src:
                sys.exit(f'{so} not found by ldconfig: run tools/setup_linux.sh (docs/building.md)')
            copy_if_changed(src, out / so)
        if not args.no_bundle and BUNDLED_LICENSES:
            (out / 'licenses').mkdir(exist_ok=True)
            for src, name in BUNDLED_LICENSES:
                if not src.is_file():
                    sys.exit(f'{src} not found: the licence of a bundled library (run tools/setup_linux.sh)')
                copy_if_changed(src, out / 'licenses' / name)
    sys.exit(rc)


if __name__ == '__main__':
    main()
