"""Checks tools/game_profile.py, recomp/patches.py, tools/data/exefs_hashes.json, installer metadata and the
versioned Build ID profiles in runtime/frame_rate.c. Standard library only."""

import json
import re
import sys
import tempfile
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "recomp"))
sys.path.insert(0, str(ROOT / "installer"))
import build_launcher  # noqa: E402
import game_profile  # noqa: E402
import make_release  # noqa: E402
import patches  # noqa: E402


def check(name, got, want):
    ok = got == want
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {got!r} (expected {want!r})")
    return ok


def raises(fn, *args, **kwargs):
    try:
        fn(*args, **kwargs)
    except ValueError as e:
        return str(e)
    return None


def synth_nso_header(build_id_hex, magic=b"NSO0", size=0x60):
    raw = bytearray(size)
    raw[:len(magic)] = magic
    if size >= 0x60:
        bid = bytes.fromhex(build_id_hex)
        raw[0x40:0x40 + len(bid)] = bid
    return bytes(raw)


def parse_c_profiles():
    """(struct field names, parsed profiles) from runtime/frame_rate.c."""
    text = (ROOT / "runtime" / "frame_rate.c").read_text(encoding="utf-8")
    m = re.search(r"typedef struct\s*\{(.*?)\}\s*GameProfile;", text, re.S)
    fields = []
    if m:
        for line in m.group(1).splitlines():
            line = line.split("//", 1)[0]
            fm = re.match(r"\s*(?:(?:const\s+)?char\s*\*\s*|uint\d+_t\s+|int\s+)(\w+)\s*;", line)
            if fm:
                fields.append(fm.group(1))
    table = re.search(r"static const GameProfile game_profiles\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    entries = []
    if table:
        for em in re.finditer(r"\{([^{}]*)\}", table.group(1), re.S):
            body = em.group(1)
            entry = {}
            for vm in re.finditer(r'\.(\w+)\s*=\s*("(?:[^"]*)"|0x[0-9a-fA-F]+[uUlL]*|\d+[uUlL]*)', body):
                key, val = vm.group(1), vm.group(2)
                if val.startswith('"'):
                    val = val[1:-1]
                elif val.startswith("0x"):
                    val = int(val.rstrip("uUlL"), 16)
                else:
                    val = int(val.rstrip("uUlL"))
                entry[key] = val
            entries.append(entry)
    return fields, entries


def main() -> int:
    hashes = json.loads((ROOT / "tools" / "data" / "exefs_hashes.json").read_text(encoding="utf-8"))
    meta = json.loads((ROOT / "installer" / "game.json").read_text(encoding="utf-8"))
    results = [
        check("game id", game_profile.GAME, "yoshi"),
        check("title id", game_profile.TITLE_ID, "01006000040C2000"),
        check("update id", game_profile.UPDATE_ID, "01006000040C2800"),
        check("default modules", game_profile.DEFAULT_MODULES, "main,sdk"),
        check("hashes title ids", sorted(hashes), ["01006000040C2000", "01006000040C2800"]),
        check("hashes base", sorted(hashes["01006000040C2000"]["0"]), ["main", "main.npdm", "rtld", "sdk"]),
        check("hashes update", sorted(hashes["01006000040C2800"]["65536"]), ["main", "main.npdm", "rtld", "sdk"]),
        check("hashes update main", hashes["01006000040C2800"]["65536"]["main"][:8], "ad9ce4b9"),
        check("patches main offsets", sorted(patches.PATCHES.get("main", {})),
              [0x1e419c4, 0x1e41af0, 0x24b4c98]),
        check("game.json ids", (meta["base_id"], meta["update_id"]), ("01006000040C2000", "01006000040C2800")),
        check("game.json version", (meta["version"], meta["display"]), (65536, "1.0.1")),
        check("game.json romfs bytes", meta["romfs_bytes"], 5626486892),
        check("launcher name win", build_launcher.launcher_name(win=True), "CraftedRecomp.exe"),
        check("launcher files win", make_release.launcher_files("windows"),
              ["CraftedRecomp.exe", "SDL3.dll", "libiconv-2.dll"]),
        check("xlate files win", make_release.XLATE_FILES["windows"],
              ["CraftedRecomp_xlate.exe", "CraftedRecomp_xlate.id"]),
    ]

    # Version catalogue and Build ID selection.
    verified = "44ae9fd12897c7028bdc393bb0d833d3"
    base = "7253a3bbe715d0922d83a27f62b9e065"
    results += [
        check("same build id constants", (game_profile.VERIFIED_BUILD_ID, game_profile.BASE_BUILD_ID), (verified, base)),
        check("active build id verified", game_profile.ACTIVE_BUILD_ID, verified),
        check("profile build ids", sorted(game_profile.PROFILES), sorted([verified, base])),
        check("profile schema keys", all(set(p) == set(game_profile.PROFILE_SCHEMA)
                                         for p in game_profile.PROFILES.values()), True),
        check("verified profile info", game_profile.select_profile(verified),
              {"build_id": verified, "version": "1.0.1", "title_id": "01006000040C2800",
               "package_version": 65536, "populated": True}),
        check("base profile info", game_profile.profile_info(base)["populated"], False),
        check("base profile version", game_profile.profile_info(base)["version"], "1.0.0"),
    ]
    err = raises(game_profile.select_profile, base)
    results.append(check("base profile rejected unpopulated", bool(err and "not populated" in err), True))
    err = raises(game_profile.select_profile, "deadbeef")
    results.append(check("unknown build id rejected", bool(err and "unknown main NSO Build ID" in err), True))
    err = raises(game_profile.select_profile, "deadbeef")
    results.append(check("unknown error lists known build id", bool(err and verified in err), True))

    # Build ID parsing from NSO0 headers.
    hdr = synth_nso_header(verified)
    results += [
        check("parse build id", game_profile.parse_build_id(hdr), verified),
        check("parse short build id", game_profile.parse_build_id(synth_nso_header("10111213")), "10111213"),
        check("parse bad magic rejected", bool(raises(game_profile.parse_build_id,
                                                      synth_nso_header(verified, magic=b"NOPE"))), True),
        check("parse short header rejected", bool(raises(game_profile.parse_build_id, b"NSO0" + b"\0" * 0x10)), True),
        check("parse empty build id rejected", bool(raises(game_profile.parse_build_id,
                                                           synth_nso_header("00000000"))), True),
        check("read missing file rejected", bool(raises(game_profile.read_build_id, ROOT / "no-such-main")), True),
    ]
    with tempfile.TemporaryDirectory() as d:
        exefs = Path(d) / "exefs"
        exefs.mkdir()
        (exefs / "main").write_bytes(hdr + b"\0" * 0x40)
        results.append(check("exefs_name without manifest", game_profile.exefs_name(exefs), Path(d).name))
        (Path(d) / "manifest.json").write_text('{"title_id": "01006000040C2800", "version": 65536}')
        results.append(check("exefs build id", game_profile.exefs_build_id(exefs), verified))
        results.append(check("exefs_name from manifest", game_profile.exefs_name(exefs), "01006000040C2800-v65536"))

    # Versioned patch tables and lookup.
    results += [
        check("patch table profile parity", sorted(patches.PATCHES_BY_BUILD_ID), sorted(game_profile.PROFILES)),
        check("patch active table", patches.PATCHES is patches.PATCHES_BY_BUILD_ID[verified], True),
        check("patch verified lookup", patches.table_for_build_id(verified) is patches.PATCHES, True),
        check("patch base unpopulated", patches.table_for_build_id(base), None),
        check("patch verified words",
              [patches.PATCHES["main"][off][0] for off in sorted(patches.PATCHES["main"])],
              [0x370006e8, 0x1e2e100b, 0xb9400fe1]),
    ]
    err = raises(patches.table_for_build_id, "deadbeef")
    results.append(check("patch unknown build id rejected", bool(err and "unknown main NSO Build ID" in err), True))

    gbase = 0x7000000000
    hit = [(gbase + 0x24b4c90, gbase + 0x24b4ca0)]
    miss = [(gbase + 0x10, gbase + 0x20)]
    chunk = patches.chunk_patches("main", gbase, hit, build_id=verified)
    results += [
        check("chunk patches verified", [(c[0], c[1]) for c in chunk], [(0x24b4c98, 0xb9400fe1)]),
        check("chunk patches default active", patches.chunk_patches("main", gbase, hit), chunk),
        check("chunk patches outside fn", patches.chunk_patches("main", gbase, miss), []),
        check("chunk patches unpopulated", patches.chunk_patches("main", gbase, hit, build_id=base), []),
        check("chunk patches other module", patches.chunk_patches("sdk", gbase, hit, build_id=verified), []),
        check("chunk patches unknown rejected", bool(raises(patches.chunk_patches, "main", gbase, hit,
                                                           build_id="deadbeef")), True),
    ]

    mod101 = types.SimpleNamespace(name="main", base=gbase, nso=types.SimpleNamespace(build_id=verified))
    mod100 = types.SimpleNamespace(name="main", base=gbase, nso=types.SimpleNamespace(build_id=base))
    modunk = types.SimpleNamespace(name="main", base=gbase, nso=types.SimpleNamespace(build_id="deadbeef"))
    modsdk = types.SimpleNamespace(name="sdk", base=gbase, nso=types.SimpleNamespace(build_id="sdkbuild"))
    ins = patches.patched(mod101, gbase + 0x1e41af0, 0x1e2e100b)
    results += [
        check("patched 1.0.1 hit", (ins.kind, ins.code) if ins else None,
              ("op", patches.PATCHES["main"][0x1e41af0][1])),
        check("patched 1.0.1 wrong word", patches.patched(mod101, gbase + 0x1e41af0, 0), None),
        check("patched 1.0.0 guarded", patches.patched(mod100, gbase + 0x1e41af0, 0x1e2e100b), None),
        check("patched sdk none", patches.patched(modsdk, gbase + 0x1e41af0, 0x1e2e100b), None),
        check("patched unknown rejected", bool(raises(patches.patched, modunk, gbase + 0x1e41af0, 0x1e2e100b)), True),
    ]

    # Versioned runtime profile table in runtime/frame_rate.c matches the Python catalogue.
    c_fields, c_profiles = parse_c_profiles()
    results.append(check("runtime profile fields", tuple(c_fields), game_profile.RUNTIME_PROFILE_FIELDS))
    results.append(check("runtime profile count", len(c_profiles), len(game_profile.PROFILES)))
    results.append(check("runtime profile build ids", sorted(p.get("build_id") for p in c_profiles),
                          sorted(game_profile.PROFILES)))
    expected_101 = {
        "build_id": verified, "version": "1.0.1", "populated": 1,
        "engine_ptr": 0x6036b38, "engine_tick": 0x24b9d30, "engine_mode_fn": 0x61c61c,
        "app_fixed_dt_slot": 0x6036bb8, "app_dt_slot": 0x6036c38, "app_benchmarking_slot": 0x6036a38,
        "app_fixed_step_slot": 0x6036a40, "cvar_dof_data_slot": 0x6098d50,
        "cvar_bloom_data_slot": 0x6098c48, "cvar_shadow_data_slot": 0x6098ca8, "cvar_post_aa_data_slot": 0x6098cd8,
        "cvar_screen_pct_data_slot": 0x6098d68, "cvar_feature_aa_data_slot": 0x69073f0,
        "cvar_dyn_res_data_slot": 0x6907510, "cvar_tonemap_q_data_slot": 0x6907468,
        "cvar_sharpen_data_slot": 0x68a8bb0, "cvar_reg_post_fn": 0xab4a58, "cvar_reg_drs_fn": 0x2320d28,
        "cvar_reg_tonemap_fn": 0x1655fac,
    }
    results.append(check("runtime 1.0.1 profile", next((p for p in c_profiles if p.get("build_id") == verified), None),
                          expected_101))
    results.append(check("runtime 1.0.0 profile", next((p for p in c_profiles if p.get("build_id") == base), None),
                          {"build_id": base, "version": "1.0.0", "populated": 0}))
    for p in c_profiles:
        py = game_profile.PROFILES.get(p.get("build_id"))
        results.append(check(f"runtime parity {p.get('build_id')}",
                             (p.get("version"), bool(p.get("populated"))) if py else None,
                             (py["version"], py["populated"]) if py else None))

    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
