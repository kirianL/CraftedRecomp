"""Checks runtime/frame_pace.h: present-interval unlocking for Title Screen / World Map / menus,
CRAFTED_FR_RESPECT_INTERVAL opt-in legacy mode, explicit CRAFTED_FPS_LIMIT caps (including 30 FPS),
high-refresh targets, and unlimited mode. Standard library only."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402

PROGRAM = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "frame_pace.h"

static int failures;

static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) failures++;
}

static int near(double a, double b, double eps) { return fabs(a - b) <= eps; }

int main(void) {
    check("parse NULL/empty default 0",
          fr_parse_respect_interval(NULL) == 0 && fr_parse_respect_interval("") == 0);
    check("parse falsey values",
          fr_parse_respect_interval("0") == 0 && fr_parse_respect_interval("off") == 0 &&
          fr_parse_respect_interval("OFF") == 0 && fr_parse_respect_interval("false") == 0 &&
          fr_parse_respect_interval("False") == 0 && fr_parse_respect_interval("no") == 0 &&
          fr_parse_respect_interval("NO") == 0);
    check("parse truthy opt-in values",
          fr_parse_respect_interval("1") == 1 && fr_parse_respect_interval("on") == 1 &&
          fr_parse_respect_interval("true") == 1 && fr_parse_respect_interval("yes") == 1);

    check("effective interval unlocked",
          fr_effective_interval(0, 0) == 1 && fr_effective_interval(1, 0) == 1 &&
          fr_effective_interval(2, 0) == 1 && fr_effective_interval(3, 0) == 1);
    check("effective interval respected",
          fr_effective_interval(0, 1) == 1 && fr_effective_interval(1, 1) == 1 &&
          fr_effective_interval(2, 1) == 2 && fr_effective_interval(3, 1) == 3);

    double thz = 0.0;
    uint64_t p;

    // Default (respect=0): native 60 unlocks interval 2/3 to 60 Hz.
    p = fr_present_period_ns(0.0, 1, 60, 0, &thz);
    check("native 60 iv=1 unlocked", p == 16666666ull && near(thz, 60.0, 1e-6));
    p = fr_present_period_ns(0.0, 2, 60, 0, &thz);
    check("native 60 iv=2 unlocked", p == 16666666ull && near(thz, 60.0, 1e-6));
    p = fr_present_period_ns(0.0, 3, 60, 0, &thz);
    check("native 60 iv=3 unlocked", p == 16666666ull && near(thz, 60.0, 1e-6));
    p = fr_present_period_ns(0.0, 0, 60, 0, &thz);
    check("native 60 iv=0 unlocked", p == 16666666ull && near(thz, 60.0, 1e-6));

    // Explicit 30 FPS limit stays strictly 30 FPS regardless of interval.
    p = fr_present_period_ns(30.0, 1, 60, 0, &thz);
    check("explicit 30 iv=1", p == 33333333ull && near(thz, 30.0, 1e-6));
    p = fr_present_period_ns(30.0, 2, 60, 0, &thz);
    check("explicit 30 iv=2", p == 33333333ull && near(thz, 30.0, 1e-6));
    check("explicit 30 base step", near(fr_fixed_base_step_sec(30.0, 2, 60, 0, 1.0 / 30.0), 1.0 / 30.0, 1e-9));

    // High-refresh limits stay unlocked on interval=2 when respect=0.
    p = fr_present_period_ns(120.0, 2, 60, 0, &thz);
    check("120 Hz iv=2 unlocked", p == 8333333ull && near(thz, 120.0, 1e-6));
    check("120 Hz base step unlocked", near(fr_fixed_base_step_sec(120.0, 2, 60, 0, 1.0 / 30.0), 1.0 / 120.0, 1e-9));
    p = fr_present_period_ns(180.0, 2, 60, 0, &thz);
    check("180 Hz iv=2 unlocked", p == 5555555ull && near(thz, 180.0, 1e-6));
    check("180 Hz base step unlocked", near(fr_fixed_base_step_sec(180.0, 2, 60, 0, 1.0 / 30.0), 1.0 / 180.0, 1e-9));

    // Unlimited mode returns 0 ns period.
    p = fr_present_period_ns(INFINITY, 1, 60, 0, &thz);
    check("unlimited iv=1", p == 0ull && isinf(thz));
    p = fr_present_period_ns(INFINITY, 2, 60, 0, &thz);
    check("unlimited iv=2", p == 0ull && isinf(thz));

    // Opt-in legacy mode (respect=1) restores 30 Hz clamp on interval >= 2.
    p = fr_present_period_ns(0.0, 1, 60, 1, &thz);
    check("legacy native 60 iv=1", p == 16666666ull && near(thz, 60.0, 1e-6));
    p = fr_present_period_ns(0.0, 2, 60, 1, &thz);
    check("legacy native 60 iv=2 clamped", p == 33333333ull && near(thz, 30.0, 1e-6));
    p = fr_present_period_ns(120.0, 2, 60, 1, &thz);
    check("legacy 120 Hz iv=2 clamped", p == 33333333ull && near(thz, 30.0, 1e-6));
    check("legacy 120 Hz base step clamped", near(fr_fixed_base_step_sec(120.0, 2, 60, 1, 1.0 / 30.0), 1.0 / 30.0, 1e-9));
    p = fr_present_period_ns(25.0, 2, 60, 1, &thz);
    check("legacy 25 Hz iv=2 kept at 25 Hz", p == 40000000ull && near(thz, 25.0, 1e-6));

    return failures ? 1 : 0;
}
"""


def main() -> int:
    hostenv.ensure()
    prefix = hostenv.toolchain_prefix()
    clang = str(prefix / "bin" / "clang.exe") if prefix and os.name == "nt" else (
        str(prefix / "bin" / "clang") if prefix else "clang"
    )
    exe = "frame_pace_test.exe" if os.name == "nt" else "frame_pace_test"
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "t.c"
        out = Path(tmp) / exe
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.run([clang, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "runtime"),
                        str(src), "-o", str(out)], cwd=ROOT, check=True)
        res = subprocess.run([str(out)], cwd=ROOT, capture_output=True, text=True)
        print(res.stdout, end="")
        if res.stderr:
            print(res.stderr, end="", file=sys.stderr)
        good = res.returncode == 0 and "FAIL" not in res.stdout
        print(f"{'ok  ' if good else 'FAIL'} frame pace C checks (rc {res.returncode})")
        return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
