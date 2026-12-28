"""Checks tools/game_profile.py, recomp/patches.py, tools/data/exefs_hashes.json and installer metadata
for Yoshi's Crafted World (1.0.1 / v65536). Standard library only."""

import json
import sys
import tempfile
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
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "exefs").mkdir()
        results.append(check("exefs_name without manifest", game_profile.exefs_name(Path(d) / "exefs"), Path(d).name))
        (Path(d) / "manifest.json").write_text('{"title_id": "01006000040C2800", "version": 65536}')
        results.append(check("exefs_name from manifest", game_profile.exefs_name(Path(d) / "exefs"),
                              "01006000040C2800-v65536"))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
