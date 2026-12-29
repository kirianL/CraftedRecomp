"""Checks runtime/game_profile.h constants and the versioned Build ID profiles in runtime/frame_rate.c.
Standard library only."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402

VERIFIED = "44ae9fd12897c7028bdc393bb0d833d3"
BASE = "7253a3bbe715d0922d83a27f62b9e065"

PROGRAM = r"""
#include <stdio.h>
#include <string.h>

#define CRAFTED_GAME_PROFILE_TEST
#include "frame_rate.c"
#include "game_profile.h"

static int failures;

static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) failures++;
}

static int offsets_zero(const GameProfile *p) {
    return p->engine_ptr == 0 && p->engine_tick == 0 && p->engine_mode_fn == 0 &&
           p->app_fixed_dt_slot == 0 && p->app_dt_slot == 0 && p->app_benchmarking_slot == 0 &&
           p->app_fixed_step_slot == 0 && p->cvar_dof_data_slot == 0 && p->cvar_bloom_data_slot == 0 &&
           p->cvar_shadow_data_slot == 0 && p->cvar_post_aa_data_slot == 0 && p->cvar_screen_pct_data_slot == 0 &&
           p->cvar_feature_aa_data_slot == 0 && p->cvar_dyn_res_data_slot == 0 && p->cvar_tonemap_q_data_slot == 0 &&
           p->cvar_sharpen_data_slot == 0 && p->cvar_reg_post_fn == 0 && p->cvar_reg_drs_fn == 0 &&
           p->cvar_reg_tonemap_fn == 0;
}

int main(int argc, char **argv) {
    double scene_base = (double)CRAFTED_SCENE_BASE;
    check("game_profile.h constants",
          CRAFTED_NATIVE_HZ == 60 && (unsigned)CRAFTED_VIEW_UB_SIZE == 2848 &&
          CRAFTED_VIEW_WORLD_TO_CLIP == 16 && (unsigned)CRAFTED_VIEW_VIEW_TO_CLIP == 96 &&
          (unsigned)CRAFTED_VIEW_SIZE_OFFSET == 472 && CRAFTED_MAIN_STACK == 0x20000 &&
          scene_base > 1080.0 / 716.0 - 1e-6 && scene_base < 1080.0 / 716.0 + 1e-6);
    check("profile count", sizeof game_profiles / sizeof game_profiles[0] == 2);

    const GameProfile *p101 = game_profile_find("44ae9fd12897c7028bdc393bb0d833d3");
    const GameProfile *p100 = game_profile_find("7253a3bbe715d0922d83a27f62b9e065");
    check("1.0.1 profile present", p101 != NULL);
    check("1.0.0 profile present", p100 != NULL);
    check("1.0.1 profile fields", p101 && p101->populated == 1 && !strcmp(p101->version, "1.0.1") &&
          p101->engine_ptr == 0x6036b38u && p101->engine_tick == 0x24b9d30u &&
          p101->engine_mode_fn == 0x61c61cull && p101->app_fixed_dt_slot == 0x6036bb8u &&
          p101->app_dt_slot == 0x6036c38u && p101->app_benchmarking_slot == 0x6036a38u &&
          p101->app_fixed_step_slot == 0x6036a40u && p101->cvar_dof_data_slot == 0x6098d50u &&
          p101->cvar_bloom_data_slot == 0x6098c48u && p101->cvar_shadow_data_slot == 0x6098ca8u &&
          p101->cvar_post_aa_data_slot == 0x6098cd8u && p101->cvar_screen_pct_data_slot == 0x6098d68u &&
          p101->cvar_feature_aa_data_slot == 0x69073f0u && p101->cvar_dyn_res_data_slot == 0x6907510u &&
          p101->cvar_tonemap_q_data_slot == 0x6907468u && p101->cvar_sharpen_data_slot == 0x68a8bb0u &&
          p101->cvar_reg_post_fn == 0xab4a58u && p101->cvar_reg_drs_fn == 0x2320d28u &&
          p101->cvar_reg_tonemap_fn == 0x1655facull);
    check("1.0.0 profile unpopulated", p100 && p100->populated == 0 && !strcmp(p100->version, "1.0.0") &&
          offsets_zero(p100));
    check("unknown build id absent", game_profile_find("deadbeef") == NULL &&
          game_profile_find("") == NULL && game_profile_find(NULL) == NULL);

    const GameProfile *selected = NULL;
    check("select 1.0.1", game_profile_select("44ae9fd12897c7028bdc393bb0d833d3", &selected) == GAME_PROFILE_OK &&
          selected == p101);
    selected = NULL;
    check("select 1.0.0 unpopulated",
          game_profile_select("7253a3bbe715d0922d83a27f62b9e065", &selected) == GAME_PROFILE_UNPOPULATED &&
          selected == NULL);
    check("select unknown", game_profile_select("deadbeef", &selected) == GAME_PROFILE_UNKNOWN && selected == NULL);
    check("select empty", game_profile_select("", &selected) == GAME_PROFILE_UNKNOWN && selected == NULL);

    uint8_t hdr[0x60];
    char out[65];
    memset(hdr, 0, sizeof hdr);
    memcpy(hdr, "NSO0", 4);
    memcpy(hdr + 0x40, "0123456789abcdef", 16);
    check("parse synthetic header", game_profile_parse_build_id(hdr, sizeof hdr, out) == 0 &&
          !strcmp(out, "30313233343536373839616263646566"));
    memcpy(hdr, "NOPE", 4);
    check("parse rejects bad magic", game_profile_parse_build_id(hdr, sizeof hdr, out) != 0);
    memcpy(hdr, "NSO0", 4);
    check("parse rejects short header", game_profile_parse_build_id(hdr, 0x20, out) != 0);
    memset(hdr + 0x40, 0, 0x20);
    check("parse rejects empty build id", game_profile_parse_build_id(hdr, sizeof hdr, out) != 0);

    if (argc >= 2) {
        check("read build id from file", game_profile_read_build_id(argv[1], out) == 0 &&
              !strcmp(out, "44ae9fd12897c7028bdc393bb0d833d3"));
    } else {
        check("read build id from file", 0);
    }
    if (argc >= 3) {
        check("read missing file rejected", game_profile_read_build_id(argv[2], out) != 0);
    } else {
        check("read missing file rejected", 0);
    }

    return failures ? 1 : 0;
}
"""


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
        fake_main = Path(tmp) / "main"
        fake_main.write_bytes(b"NSO0" + b"\0" * (0x40 - 4) + bytes.fromhex(VERIFIED) + b"\0" * 16 + b"\0" * 0x40)
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.run([clang, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "runtime"),
                        str(src), "-o", str(out)], cwd=ROOT, check=True)
        res = subprocess.run([str(out), str(fake_main), str(Path(tmp) / "missing")],
                             cwd=ROOT, capture_output=True, text=True)
        print(res.stdout, end="")
        if res.stderr:
            print(res.stderr, end="", file=sys.stderr)
        good = res.returncode == 0 and "FAIL" not in res.stdout
        print(f"{'ok  ' if good else 'FAIL'} game profile C checks (rc {res.returncode})")
        return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
