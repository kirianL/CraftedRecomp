"""Build the shader translator: build/xlate/CraftedRecomp_xlate.exe (Ryujinx 1.3.2 + patches, NativeAOT, SPIR-V for Vulkan).

Adapted from TotK Recomp tools/build_xlate.py @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh), without its
comparison against a MacNativeGames checkout and its Linux release options.

Copies tools/vendor/ryujinx to build/xlate/ryujinx, applies tools/xlate/patches/*.patch there (tools/vendor stays
byte-identical to upstream), then runs `dotnet publish`. Needs the .NET 10 SDK and, on Windows, the MSVC build tools
with vswhere.exe (NativeAOT links with them; docs/building.md). On Linux NativeAOT links with the system's clang.

Next to the exe it writes CraftedRecomp_xlate.id: the translator identity, a sha256 over everything the build reads (this
script, Program.cs, the csproj, the patches, the vendor tree), so the runtime's shader cache can be keyed by it.

  python tools/build_xlate.py [--id-only] [--out DIR]
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import hostenv

# TEMP/TMP, ProgramFiles(x86), ProgramData, OS... for dotnet, NuGet, vswhere and the linker. When the shell had
# none of them, MSBuild nodes started earlier from such a shell may still be alive with the incomplete environment,
# so this run does not reuse them.
BARE_ENV = bool(hostenv.ensure())

ROOT = Path(__file__).resolve().parent.parent
VENDOR = ROOT / "tools" / "vendor" / "ryujinx"
XLATE = ROOT / "tools" / "xlate"
BUILD = ROOT / "build" / "xlate"
WIN = os.name == "nt"
EXE = "CraftedRecomp_xlate.exe" if WIN else "CraftedRecomp_xlate"
PROJECT = "CraftedRecomp_xlate.csproj"
VSWHERE_DIR = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio" / "Installer"
VS_REQUIRES = "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"


def find_msvc() -> Path | None:
    """The MSVC x64 toolset directory (the one with bin/Hostx64/x64/link.exe), or None.

    vswhere first, with -prerelease so preview channels (Visual Studio 18 / 2026) are listed too. If vswhere finds
    nothing (an old vswhere, or a VS the installer has not registered), the standard install folders are scanned for
    VC/Tools/MSVC/<version>/bin/Hostx64/x64/link.exe and the highest version wins.
    """
    candidates = []
    vswhere = VSWHERE_DIR / "vswhere.exe"
    if not vswhere.is_file():
        vswhere = shutil.which("vswhere")
    if vswhere:
        for extra in (["-prerelease"], []):
            r = subprocess.run([str(vswhere), "-latest", "-products", "*", *extra, "-requires", VS_REQUIRES,
                                 "-property", "installationPath"], capture_output=True, text=True)
            for line in r.stdout.splitlines():
                line = line.strip()
                if line:
                    candidates += sorted((Path(line) / "VC" / "Tools" / "MSVC").glob("*"), reverse=True)
    if not candidates:
        for root in (Path(os.environ.get("ProgramFiles", r"C:\Program Files")),
                     Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))):
            for vs in root.glob("Microsoft Visual Studio/*/*"):
                candidates += sorted((vs / "VC" / "Tools" / "MSVC").glob("*"), reverse=True)
    for c in candidates:
        if (c / "bin" / "Hostx64" / "x64" / "link.exe").is_file():
            return c
    return None


def tree_hashes(base: Path) -> dict[str, str]:
    """Hash every source file; src/*/obj and src/*/bin are build output and left out."""
    def build_output(rel: Path) -> bool:
        return len(rel.parts) > 2 and rel.parts[0] == "src" and rel.parts[2] in ("obj", "bin")

    return {
        p.relative_to(base).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in sorted(base.rglob("*"))
        if p.is_file() and not build_output(p.relative_to(base))
    }


def prepare_sources() -> Path:
    src = BUILD / "ryujinx"
    shutil.rmtree(src, ignore_errors=True)
    shutil.copytree(VENDOR, src)
    for junk in list(src.glob("src/*/obj")) + list(src.glob("src/*/bin")):
        shutil.rmtree(junk)
    patches = sorted((XLATE / "patches").glob("*.patch"))
    if not patches:
        sys.exit("no patches in tools/xlate/patches")
    for patch in patches:
        # git apply works outside a repository when given a directory; --check first so a failure names the patch.
        for extra in (["--check"], []):
            r = subprocess.run(
                ["git", "apply", *extra, "--whitespace=nowarn", "--directory", str(src.relative_to(BUILD)), str(patch)],
                cwd=BUILD, capture_output=True, text=True,
            )
            if r.returncode != 0:
                sys.exit(f"patch does not apply: {patch.name}\n{r.stdout}{r.stderr}")
        print(f"applied {patch.name}")
    return src


def identity() -> str:
    """sha256 over the translator's inputs, in a fixed order: name and content hash of each file."""
    h = hashlib.sha256()
    files = [Path(__file__).resolve(), XLATE / "Program.cs", XLATE / PROJECT,
             *sorted((XLATE / "patches").glob("*.patch"))]
    for f in files:
        h.update(f"{f.name}\0{hashlib.sha256(f.read_bytes()).hexdigest()}\n".encode())
    for rel, digest in tree_hashes(VENDOR).items():
        h.update(f"vendor/{rel}\0{digest}\n".encode())
    return h.hexdigest()


def write_identity(exe: Path) -> None:
    ident = identity()
    exe.with_suffix(".id").write_text(ident + "\n", encoding="ascii")
    print(f"translator identity {ident[:16]} -> {exe.with_suffix('.id')}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--id-only", action="store_true", help="write CraftedRecomp_xlate.id for the exe already built")
    parser.add_argument("--out", type=Path, help="build directory instead of build/xlate")
    a = parser.parse_args()
    if a.out:
        global BUILD
        BUILD = a.out.resolve()
    if a.id_only:
        write_identity(BUILD / EXE)
        return
    started = time.time()
    dotnet = shutil.which("dotnet")
    if not dotnet:
        sys.exit("missing: dotnet (.NET 10 SDK)")
    env = dict(os.environ)
    if WIN:
        if not (VSWHERE_DIR / "vswhere.exe").is_file() and not shutil.which("vswhere"):
            sys.exit(f"missing: vswhere.exe (expected in {VSWHERE_DIR}); NativeAOT cannot link without it")
        env["PATH"] = str(VSWHERE_DIR) + os.pathsep + env["PATH"]
        msvc = find_msvc()
        if not msvc:
            sys.exit("missing: MSVC x64 toolset (cl.exe/link.exe): install the Visual Studio C++ build tools "
                     "(docs/building.md); NativeAOT cannot link without them")
        # NativeAOT calls findvcvarsall.bat, which runs vswhere itself and needs the standard Windows environment
        # variables hostenv.ensure() guarantees above; this line shows which toolset it is expected to pick.
        print(f"MSVC toolset: {msvc}", flush=True)
        if BARE_ENV:
            env["MSBUILDDISABLENODEREUSE"] = "1"

    BUILD.mkdir(parents=True, exist_ok=True)
    src = prepare_sources()
    work = BUILD / "xlate"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    for name in ("Program.cs", PROJECT):
        shutil.copy2(XLATE / name, work / name)
    out = BUILD / "publish"
    shutil.rmtree(out, ignore_errors=True)
    cmd = [
        dotnet, "publish", str(work / PROJECT), "-c", "Release", "-r", "win-x64" if WIN else "linux-x64",
        "-p:PublishAot=true", "-p:InvariantGlobalization=true", f"-p:RyuSrc={src}", "-o", str(out),
    ]
    if subprocess.run(cmd, env=env).returncode != 0:
        sys.exit("dotnet publish failed")
    exe = BUILD / EXE
    shutil.copy2(out / EXE, exe)
    write_identity(exe)
    print(f"built {exe} ({exe.stat().st_size / 1e6:.1f} MB) in {time.time() - started:.0f} s")


if __name__ == "__main__":
    main()
