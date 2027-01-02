"""Build the CraftedRecomp launcher: CraftedRecomp.exe with SDL3.dll and libiconv-2.dll beside it.

    python installer/build_launcher.py [--out DIR] [--version X.Y.Z] [--repo OWNER/NAME]

Standard library only.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from build_game import CLANG64, ROOTFS, SYSROOT, system_so, tool  # noqa: E402

SRC = ROOT / "installer" / "src"
SCHEMA = ROOT / "runtime" / "settings_schema.c"
WIN = os.name == "nt"
DLLS = ["SDL3.dll", "libiconv-2.dll"]
SOS = ["libSDL3.so.0"]
SDL_LICENSE = ROOTFS / "usr" / "local" / "share" / "licenses" / "SDL3" / "LICENSE.txt"


def sources() -> list[str]:
    other = "plat_linux.c" if WIN else "plat_win.c"
    return [str(p) for p in sorted(SRC.glob("*.c")) if p.name != other] + [str(SCHEMA)]


def launcher_name(win: bool = WIN) -> str:
    return "CraftedRecomp.exe" if win else "CraftedRecomp"


def build_linux(a, out: Path) -> None:
    cc = tool("clang")
    exe = out / launcher_name(win=False)
    where = [f"--sysroot={SYSROOT}", f"-L{SYSROOT / 'usr' / 'local' / 'lib'}"] if SYSROOT else \
        ["-I/usr/local/include", "-L/usr/local/lib"]
    cmd = [cc, "-std=gnu11", "-O2", "-g0", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers",
           f'-DCRAFTED_VERSION="{a.version}"', f'-DCRAFTED_REPO="{a.repo}"', "-DSETTINGS_TABLE_ONLY", *where,
           "-fuse-ld=lld", *sources(), "-o", str(exe),
           "-lSDL3", "-lz", "-ldl", "-lm", "-pthread", "-Wl,-rpath,$ORIGIN", "-Wl,--disable-new-dtags"]
    print(" ".join(cmd), flush=True)
    if subprocess.run(cmd).returncode:
        sys.exit("the launcher did not build")
    for so in SOS:
        src = system_so(so)
        if not src:
            sys.exit(f"{so} not found by ldconfig: run tools/setup_linux.sh (docs/building.md)")
        shutil.copy2(src, out / so)
    if not SDL_LICENSE.is_file():
        sys.exit(f"{SDL_LICENSE} not found: SDL3's licence, installed by tools/setup_linux.sh")
    (out / "licenses").mkdir(exist_ok=True)
    shutil.copy2(SDL_LICENSE, out / "licenses" / "SDL3.txt")
    print(f"built {exe} (version {a.version}, updates from {a.repo})")


def resource_compiler() -> tuple[str | None, Path | None]:
    """Toolchain llvm-windres first, then the Windows SDK rc.exe (the pinned player toolchain ships no windres)."""
    for name in ("llvm-windres.exe", "llvm-windres"):
        p = CLANG64 / "bin" / name
        if p.is_file():
            return "windres", p
    w = shutil.which("llvm-windres")
    if w:
        return "windres", Path(w)
    sdk = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Windows Kits" / "10" / "bin"
    choices: list[tuple[tuple[int, ...], Path]] = []
    if sdk.is_dir():
        for d in sdk.iterdir():
            exe = d / "x64" / "rc.exe"
            if exe.is_file():
                try:
                    key = tuple(int(x) for x in d.name.split("."))
                except ValueError:
                    key = (0,)
                choices.append((key, exe))
    if choices:
        return "rc", max(choices, key=lambda x: x[0])[1]
    w = shutil.which("rc.exe")
    if w:
        return "rc", Path(w)
    return None, None


def version_rc_header(version: str, desc: str, orig: str, internal: str) -> str:
    nums = [int(x) for x in re.findall(r"\d+", version)[:4]]
    while len(nums) < 4:
        nums.append(0)
    csv = ",".join(str(x) for x in nums)
    return (
        f'#define CRAFTED_VER_CSV {csv}\n'
        f'#define CRAFTED_VER_STR "{version}"\n'
        f'#define CRAFTED_RC_DESC "{desc}"\n'
        f'#define CRAFTED_RC_ORIG "{orig}"\n'
        f'#define CRAFTED_RC_INTERNAL "{internal}"\n'
    )


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "launcher" / "bin")
    ap.add_argument("--version", default=(ROOT / "VERSION").read_text().strip())
    ap.add_argument("--repo", default="kirianL/CraftedRecomp")
    ap.add_argument("--console", action="store_true", help="a console program (for debugging) instead of a window one")
    a = ap.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if not WIN:
        build_linux(a, out)
        return
    cc = tool("clang")
    exe = out / launcher_name(win=True)
    extra: list[str] = []
    res: Path | None = None
    ver_h: Path | None = None
    rc = SRC / "app.rc"
    if rc.is_file():
        kind, rc_tool = resource_compiler()
        if not rc_tool:
            sys.exit("cannot embed the launcher icon: llvm-windres or Windows SDK rc.exe not found")
        ver_h = out / "ver_rc.h"
        ver_h.write_text(
            version_rc_header(a.version, "CraftedRecomp Launcher", "CraftedRecomp.exe", "CraftedRecomp"),
            encoding="utf-8", newline="\n",
        )
        res = out / "app.res"
        if kind == "windres":
            rc_cmd = [str(rc_tool), "-I", str(out), "-I", str(SRC), str(rc), "-O", "coff", "-o", str(res)]
        else:
            rc_cmd = [str(rc_tool), "/nologo", "/I", str(out), "/fo", str(res), rc.name]
        print(" ".join(rc_cmd), flush=True)
        if subprocess.run(rc_cmd, cwd=str(SRC)).returncode:
            if ver_h.is_file():
                ver_h.unlink()
            sys.exit("the launcher resource file did not compile")
        extra.append(str(res))
    cmd = [cc, "-std=gnu11", "-O2", "-g0", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers",
           "-D_WIN32_WINNT=0x0A00", "-DUNICODE", f'-DCRAFTED_VERSION="{a.version}"', f'-DCRAFTED_REPO="{a.repo}"',
           "-DSETTINGS_TABLE_ONLY",
           "-idirafter", str(CLANG64 / "include"), "-fuse-ld=lld", "-Wl,--no-insert-timestamp",
           "-L", str(CLANG64 / "lib"),
           *sources(), *extra, "-o", str(exe),
           "-lSDL3", "-l:libz.a", "-lwinhttp", "-ladvapi32", "-lshell32", "-lole32", "-luser32", "-l:libwinpthread.a",
           "-static-libgcc", "-mconsole" if a.console else "-mwindows"]
    print(" ".join(cmd), flush=True)
    rc_exit = subprocess.run(cmd).returncode
    if res and res.is_file():
        res.unlink()
    if ver_h and ver_h.is_file():
        ver_h.unlink()
    if rc_exit:
        sys.exit("the launcher did not build")
    for dll in DLLS:
        shutil.copy2(CLANG64 / "bin" / dll, out / dll)
    print(f"built {exe} (version {a.version}, updates from {a.repo})")


if __name__ == "__main__":
    main()
