"""Standalone unit test for NVN sparse/non-sparse texture layout and block-linear deswizzle."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402


def main():
    hostenv.ensure()
    prefix = hostenv.toolchain_prefix()
    clang = str(prefix / "bin" / "clang.exe") if prefix and os.name == "nt" else (
        str(prefix / "bin" / "clang") if prefix else "clang"
    )
    exe_name = "nvn_tex_test.exe" if os.name == "nt" else "nvn_tex_test"
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / exe_name
        cmd = [
            clang,
            "-std=c11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I", str(ROOT / "runtime"),
        ]
        if prefix:
            cmd += ["-idirafter", str(prefix / "include"), "-idirafter", str(prefix / "include" / "vma")]
        elif os.name != "nt":
            cmd += ["-idirafter", "/usr/include/vma"]
        cmd += [
            str(ROOT / "tests" / "nvn_tex_test.c"),
            str(ROOT / "runtime" / "nvn_tex.c"),
            str(ROOT / "runtime" / "tex_deswizzle.c"),
            "-o", str(out),
        ]
        env = os.environ.copy()
        if prefix:
            bin_dir = str(prefix / "bin")
            env["PATH"] = bin_dir + os.pathsep + env.get("PATH", "")
        subprocess.run(cmd, env=env, cwd=ROOT, check=True)
        res = subprocess.run([str(out)], env=env, cwd=ROOT, capture_output=True, text=True)
        if res.returncode != 0:
            sys.stderr.write(res.stdout + res.stderr)
            sys.exit(res.returncode)
        print(res.stdout.strip())


if __name__ == "__main__":
    main()
