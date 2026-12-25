"""Build the CraftedRecomp launcher: CraftedRecomp.exe with SDL3.dll and libiconv-2.dll beside it.

    python installer/build_launcher.py [--out DIR] [--version X.Y.Z] [--repo OWNER/NAME]

Standard library only.
"""

import argparse
import os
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
    windres = CLANG64 / "bin" / "llvm-windres.exe"
    rc = SRC / "app.rc"
    if windres.is_file() and rc.is_file():
        res = out / "app.res"
        rc_cmd = [str(windres), "-I", str(SRC), str(rc), "-O", "coff", "-o", str(res)]
        print(" ".join(rc_cmd), flush=True)
        if subprocess.run(rc_cmd).returncode:
            sys.exit("the launcher resource file did not compile")
        extra.append(str(res))
    cmd = [cc, "-std=gnu11", "-O2", "-g0", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers",
           "-D_WIN32_WINNT=0x0A00", "-DUNICODE", f'-DCRAFTED_VERSION="{a.version}"', f'-DCRAFTED_REPO="{a.repo}"',
           "-DSETTINGS_TABLE_ONLY",
           "-idirafter", str(CLANG64 / "include"), "-fuse-ld=lld", "-L", str(CLANG64 / "lib"),
           *sources(), *extra, "-o", str(exe),
           "-lSDL3", "-l:libz.a", "-lwinhttp", "-ladvapi32", "-lshell32", "-lole32", "-luser32", "-l:libwinpthread.a",
           "-static-libgcc", "-mconsole" if a.console else "-mwindows"]
    print(" ".join(cmd), flush=True)
    rc_exit = subprocess.run(cmd).returncode
    if res and res.is_file():
        res.unlink()
    if rc_exit:
        sys.exit("the launcher did not build")
    for dll in DLLS:
        shutil.copy2(CLANG64 / "bin" / dll, out / dll)
    print(f"built {exe} (version {a.version}, updates from {a.repo})")


if __name__ == "__main__":
    main()
