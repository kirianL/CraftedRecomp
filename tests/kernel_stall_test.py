"""Deterministic P0 unit test for the kernel stall watchdog (runtime/kernel.c).

Compiles tests/kernel_stall_guest.c into its own object file and links it FIRST, ahead of runtime/kernel.c and the
other runtime objects, so the guest spin functions occupy a contiguous host code range strictly below the runtime's
own host functions. Runs the executable twice: the default run covers Cases 1, 2, 3 and 5, and a second run with
CRAFTED_CORE_STALL_MS=0 covers Case 4 (core_stall_ns() caches its value once per process, so Case 4 needs its own
process).
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402

BASE_ENV = {
    "CRAFTED_ASYNC_PREEMPT": "2",
    "CRAFTED_STALL_RECOVER": "1",
    "CRAFTED_FREE_CORES": "0",
}

GUEST_FLAGS = [
    "-O1", "-fno-inline", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
    "-D_WIN32_WINNT=0x0A00", "-march=x86-64-v3", "-I", str(ROOT / "runtime"),
]
# The test driver itself is held to the full -Wextra -Werror standard.
TEST_FLAGS = [
    "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
    "-D_WIN32_WINNT=0x0A00", "-march=x86-64-v3", "-I", str(ROOT / "runtime"),
]
# The copied runtime units are not -Wextra-clean (missing-field-initializers and sign-compare are idiomatic there), and
# this test must not edit runtime/*.c. Those two categories are suppressed for the runtime objects only, so the runtime
# still builds with -Werror on everything else and the test's own files stay fully strict.
RT_FLAGS = TEST_FLAGS + ["-Wno-missing-field-initializers", "-Wno-sign-compare"]
LINK_LIBS = ["-lsynchronization", "-lntdll", "-lwinmm", "-lbcrypt"]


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
    exe_name = "kernel_stall_test.exe" if os.name == "nt" else "kernel_stall_test"

    if prefix:
        for flags in (GUEST_FLAGS, TEST_FLAGS, RT_FLAGS):
            flags += ["-idirafter", str(prefix / "include")]

    runtime_sources = [
        ("kernel.c", "kernel"),
        ("hostfn.c", "hostfn"),
        ("dispatch.c", "dispatch"),
        ("cfg.c", "cfg"),
        ("win32.c", "win32"),
    ]

    env = os.environ.copy()
    if prefix:
        env["PATH"] = str(prefix / "bin") + os.pathsep + env.get("PATH", "")

    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        out = tmp / exe_name

        # 1. The guest object, alone, so its functions form one contiguous range.
        guest_o = tmp / "kernel_stall_guest.o"
        subprocess.run(
            [clang] + GUEST_FLAGS + ["-c", str(ROOT / "tests" / "kernel_stall_guest.c"), "-o", str(guest_o)],
            env=env, cwd=ROOT, check=True,
        )

        # 2. The test driver and the copied runtime objects.
        objs = [tmp / "kernel_stall_test.o"]
        subprocess.run(
            [clang] + TEST_FLAGS + ["-c", str(ROOT / "tests" / "kernel_stall_test.c"), "-o", str(objs[0])],
            env=env, cwd=ROOT, check=True,
        )
        for source, stem in runtime_sources:
            obj = tmp / ("runtime_" + stem + ".o")
            subprocess.run(
                [clang] + RT_FLAGS + ["-c", str(ROOT / "runtime" / "platform" / source)
                                      if source == "win32.c" else str(ROOT / "runtime" / source),
                 "-o", str(obj)],
                env=env, cwd=ROOT, check=True,
            )
            objs.append(obj)

        # 3. Link with the guest object FIRST.
        link_cmd = [clang, "-fuse-ld=lld", "-Wl,--stack,8388608", str(guest_o)] + [str(o) for o in objs] + LINK_LIBS
        if prefix:
            link_cmd += ["-L", str(prefix / "lib")]
        link_cmd += ["-o", str(out)]
        subprocess.run(link_cmd, env=env, cwd=ROOT, check=True)

        # 4. Run 1: Cases 1, 2, 3 and 5 (the default stall threshold).
        run1_env = dict(env)
        run1_env.update(BASE_ENV)
        run1_env["CRAFTED_CORE_STALL_MS"] = "16"
        # 5. Run 2: Case 4 (CRAFTED_CORE_STALL_MS=0 disables the core_take fallback).
        run2_env = dict(env)
        run2_env.update(BASE_ENV)
        run2_env["CRAFTED_CORE_STALL_MS"] = "0"

        for run_env, args in (
            (run1_env, []),
            (run2_env, ["case4"]),
        ):
            res = subprocess.run([str(out)] + args, env=run_env, cwd=ROOT, capture_output=True, text=True)
            if res.returncode != 0:
                sys.stderr.write(res.stdout + res.stderr)
                sys.exit(res.returncode)
            print(res.stdout.strip())

    # Report the summary and confirm no middle dot anywhere in the new sources.
    for path in ("tests/kernel_stall_guest.c", "tests/kernel_stall_test.c", "tests/kernel_stall_test.py"):
        text = (ROOT / path).read_text(encoding="utf-8")
        assert "\u00b7" not in text, f"{path} contains the middle dot character"


if __name__ == "__main__":
    main()
