"""Checks the Yoshi's Crafted World constants in runtime/game_profile.h. Standard library only."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402

PROGRAM = r"""
#include <stdio.h>
#include "game_profile.h"
int main(void) {
    printf("%d %u %d %u %u %d %.9f\n",
           CRAFTED_NATIVE_HZ, (unsigned)CRAFTED_VIEW_UB_SIZE, CRAFTED_VIEW_WORLD_TO_CLIP,
           (unsigned)CRAFTED_VIEW_VIEW_TO_CLIP, (unsigned)CRAFTED_VIEW_SIZE_OFFSET,
           CRAFTED_MAIN_STACK, (double)CRAFTED_SCENE_BASE);
    return 0;
}
"""

WANT = (60, 2848, 16, 96, 472, 0x20000, 1080.0 / 716.0)


def main() -> int:
    hostenv.ensure()
    prefix = hostenv.toolchain_prefix()
    clang = str(prefix / "bin" / "clang.exe") if prefix and os.name == "nt" else (
        str(prefix / "bin" / "clang") if prefix else "clang"
    )
    exe = "game_profile_c_test.exe" if os.name == "nt" else "game_profile_c_test"
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "t.c"
        out = Path(tmp) / exe
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.run([clang, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "runtime"),
                        str(src), "-o", str(out)], cwd=ROOT, check=True)
        res = subprocess.run([str(out)], cwd=ROOT, capture_output=True, text=True)
        parts = res.stdout.split()
        got = tuple(int(p) for p in parts[:6]) + (float(parts[6]),)
        good = res.returncode == 0 and got[:6] == WANT[:6] and abs(got[6] - WANT[6]) < 1e-6
        print(f"{'ok  ' if good else 'FAIL'} CraftedRecomp constants: {got} (expected {WANT})")
        return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
