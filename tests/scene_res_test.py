"""Standalone unit test for per-buffer scene view tracking and Handheld/Docked resolution scaling."""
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
    if prefix is None and os.name == "nt":
        crafted = Path(r"C:\CraftedToolchain")
        if (crafted / "bin" / "clang.exe").is_file():
            prefix = crafted
    clang = str(prefix / "bin" / "clang.exe") if prefix and os.name == "nt" else (
        str(prefix / "bin" / "clang") if prefix else "clang"
    )
    exe_name = "scene_res_test.exe" if os.name == "nt" else "scene_res_test"
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        (tmp_path / "scene_mv_spv.h").write_text(
            "static const uint32_t scene_mv_spv[1] = {0};\n", encoding="utf-8"
        )
        out = tmp_path / exe_name
        cmd = [
            clang,
            "-std=c11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I", str(tmp_path),
            "-I", str(ROOT / "runtime"),
        ]
        if prefix:
            cmd += ["-idirafter", str(prefix / "include"), "-idirafter", str(prefix / "include" / "vma")]
        elif os.name != "nt":
            cmd += ["-idirafter", "/usr/include/vma"]
        cmd += [
            str(ROOT / "tests" / "scene_res_test.c"),
            str(ROOT / "runtime" / "vk_scene.c"),
            str(ROOT / "runtime" / "gfx_res.c"),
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
