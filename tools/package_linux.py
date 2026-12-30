"""Linux: make a folder to copy to a Steam Deck (or another Linux machine) from a Linux build and its translator.

    python tools/package_linux.py --build ~/craftedrecomp-linux/<title>-v<version> --out ~/craftedrecomp-linux/deck/CraftedRecomp

The folder holds:
- yoshi_game (the Linux game binary, tools/build_game.py --out) and the libraries build_game.py bundles beside it
  (SDL3, libvpx, Opus; it finds them through its RPATH of $ORIGIN), with their licences in licenses/, and this
  project's LICENSE, THIRD_PARTY_NOTICES.md and the SMAA and RenHDrum licence texts;
- the shader translator, CraftedRecomp_xlate and CraftedRecomp_xlate.id beside yoshi_game, where runtime/gfx_shader.c
  init_paths looks first;
- the build's shader cache (shader-cache/: SPIR-V, use masks and the stored shader inputs in/) and pipeline-keys.bin,
  so the boot prewarm (runtime/vk_pipeline.c vk_pipeline_prewarm) builds on the new machine the pipelines met here,
  translating from the stored inputs any shader whose cache key differs there (other host options, runtime/gfx_shader.c
  gfx_shader_set_host). --no-caches leaves them out. pipeline-cache.bin is never copied: it is the Vulkan driver's own
  blob, which another GPU or driver (the Deck's RADV) rejects by its header and rebuilds;
- optionally, with --prebuilt, a shader-prebuilt.pack made by tools/precompile_shaders.py (the launcher keeps it in
  profile/shader-cache/shader-prebuilt.pack of an install): copied to profile/shader-cache/shader-prebuilt.pack here,
  where runtime/gfx_shader.c prebuilt_open reads it; entries whose answers differ on another GPU are translated;
- yoshi_game.sh, which runs yoshi_game with the game's ExeFS and RomFS (the paths baked into the binary point into
  the checkout it was built from) and a profile inside the folder, and README.txt.

The folder is built from the user's game: yoshi_game holds its recompiled code and the shader cache its shaders and
their translations. It is for the user's own machines, like the build folder. The game's ExeFS and RomFS are not in
it; they are copied separately (yoshi_game.sh says where it looks). The folder must lie outside the checkout.

An existing --out folder is replaced only if it holds yoshi_game.sh (one this tool made). Standard library only.
"""
import argparse
import os
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME_BIN = 'yoshi_game'   # tools/build_game.py EXE on Linux
LIBS = ['libSDL3.so.0', 'libvpx.so.9', 'libopus.so.0']   # tools/build_game.py BUNDLED_SOS
CACHES = ['shader-cache', 'pipeline-keys.bin']
# Licences of the code in the binary and in this folder beside the ones build_game.py copies from the build's
# licenses/ directory (SDL3, libvpx, Opus). THIRD_PARTY_NOTICES.md lists every component and its terms.
EXTRA_LICENSES = [
    ('LICENSE', 'CraftedRecomp.txt'),
    ('THIRD_PARTY_NOTICES.md', 'THIRD_PARTY_NOTICES.md'),
    ('THIRD_PARTY/smaa/LICENSE.txt', 'SMAA.txt'),
    ('THIRD_PARTY/renhdrum/LICENSE-MIT', 'RenHDrum-MIT.txt'),
]

LAUNCHER = r'''#!/bin/sh
# Starts CraftedRecomp from this folder: yoshi_game.sh [GAME_DIR] [yoshi_game options...]
#
# GAME_DIR holds the game's exefs/ and romfs/ folders (build/extract/<title>/<version>/ of the checkout the build came
# from). Without it on the command line, the first line of game-dir.txt next to this script names it (a path relative
# to this folder, or absolute; ~/ is the home folder); without that, ./game next to this script. --exefs DIR and
# --romfs DIR among the options name the two folders one by one instead.
#
# The profile (settings.ini, saves) is ./profile here unless the options name another with --profile. The log goes to
# ./logs/yoshi_game.log, the shader and pipeline caches stay in this folder.
here=$(cd "$(dirname "$0")" && pwd)
game=
if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
    game=$1
    shift
elif [ -f "$here/game-dir.txt" ]; then
    game=$(head -n 1 "$here/game-dir.txt" | tr -d '\r')
fi
[ -z "$game" ] && game=game
case $game in
    "~/"*) game=$HOME/${game#"~/"} ;;
    /*) ;;
    *) game=$here/$game ;;
esac
exefs=$game/exefs romfs=$game/romfs
for a in "$@"; do   # explicit --exefs / --romfs win: yoshi_game takes the last of each
    case $a in --exefs | --romfs) game= ;; esac
done
if [ -n "$game" ] && { [ ! -d "$exefs" ] || [ ! -d "$romfs" ]; }; then
    echo "yoshi_game.sh: no exefs/ and romfs/ in $game" >&2
    echo "Copy the game's exefs/ and romfs/ there, put their folder's path in $here/game-dir.txt, or pass it first." >&2
    exit 1
fi
if [ -n "$game" ]; then
    exec "$here/yoshi_game" --exefs "$exefs" --romfs "$romfs" --profile "$here/profile" "$@"
fi
exec "$here/yoshi_game" --profile "$here/profile" "$@"
'''

README = '''CraftedRecomp for Linux (built {built}).

Run ./yoshi_game.sh. It needs your own dump of Yoshi's Crafted World (base game + Update 1.0.1 / v65536): copy the
extracted exefs/ and romfs/ folders to ./game/ (./game/exefs, ./game/romfs), write the path of the folder that holds
them into game-dir.txt, or pass it as the first argument. This folder contains no game files or keys. Settings and
saves go to ./profile, the log to ./logs/yoshi_game.log.

As a non-Steam game in Steam (Steam Deck, SteamOS, Bazzite): Games > Add a Non-Steam Game to My Library, Browse, pick
yoshi_game.sh. Leave Steam Play (Proton) off for this native Linux build: it uses the system Vulkan driver directly.

Needs glibc 2.38 or newer (SteamOS 3, or Steam's Steam Linux Runtime 4), a Vulkan 1.3 driver, and the Vulkan loader
and zlib from the system. SDL3, libvpx and Opus are bundled beside the binary with their licences in licenses/.
DLSS is not offered by this package; the game upscales with FSR 1 or FSR 3.1. On a Steam Deck the game starts
borderless at 1280x800 in handheld mode with the Steam Deck graphics defaults. Button glyphs follow the pad type
(Steam Deck, Xbox, DualSense, Switch, Legion Go, Generic) unless CRAFTED_GLYPHS overrides them; F1 opens the in-game
overlay.

A precompiled shader pack included with --prebuilt is read from ./profile/shader-cache/shader-prebuilt.pack when it
matches the GPU and driver; other shaders are translated on demand.

The licences of the bundled libraries and the components in the binary are in licenses/.
'''


def is_within(p, root):
    try:
        p.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


def is_prebuilt_pack(path):
    """True when path starts with the TKSPB001/TKSPB002 magic of tools/precompile_shaders.py."""
    try:
        with open(path, 'rb') as f:
            return f.read(8) in (b'TKSPB001', b'TKSPB002')
    except OSError:
        return False


def main():
    if os.name == 'nt':
        sys.exit('package_linux.py packages a Linux build; run it on Linux')
    ap = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    ap.add_argument('--build', type=Path, required=True, help='the build folder (tools/build_game.py --out)')
    ap.add_argument('--xlate', type=Path, help='the translator folder (default: xlate/ beside the build folder)')
    ap.add_argument('--out', type=Path, required=True, help='the folder to make, outside the checkout')
    ap.add_argument('--no-caches', action='store_true', help='leave out the shader cache and pipeline-keys.bin')
    ap.add_argument('--prebuilt', type=Path,
                    help='shader-prebuilt.pack from tools/precompile_shaders.py (profile/shader-cache/ of an install)')
    args = ap.parse_args()

    build = args.build.expanduser().resolve()
    xlate = (args.xlate.expanduser() if args.xlate else build.parent / 'xlate').resolve()
    out = args.out.expanduser().resolve()
    prebuilt = args.prebuilt.expanduser().resolve() if args.prebuilt else None
    if is_within(out, ROOT):
        sys.exit(f'{out} is inside the checkout: the folder holds the recompiled game and must stay outside it')
    if is_within(out, build) or is_within(build, out):
        sys.exit(f'{out} and the build folder {build} must not contain each other')
    need = [build / GAME_BIN, *(build / so for so in LIBS), build / 'licenses', xlate / 'CraftedRecomp_xlate',
            xlate / 'CraftedRecomp_xlate.id']
    missing = [str(p) for p in need if not p.exists()]
    if missing:
        sys.exit('missing (build without --no-bundle, and tools/build_xlate.py):\n  ' + '\n  '.join(missing))
    if prebuilt is not None and not is_prebuilt_pack(prebuilt):
        sys.exit(f'{prebuilt}: not a TKSPB001/TKSPB002 precompiled shader pack (run tools/precompile_shaders.py)')

    if out.exists():
        if not (out / 'yoshi_game.sh').is_file():
            sys.exit(f'{out} exists and was not made by this tool (no yoshi_game.sh): pick another --out')
        # keep what the user put there: the game, its path, the profile and logs
        for p in out.iterdir():
            if p.name in ('game', 'game-dir.txt', 'profile', 'logs', 'mesa-cache'):
                continue
            shutil.rmtree(p) if p.is_dir() and not p.is_symlink() else p.unlink()
    out.mkdir(parents=True, exist_ok=True)

    for name in [GAME_BIN, *LIBS]:
        shutil.copy2(build / name, out / name)
    shutil.copytree(build / 'licenses', out / 'licenses')
    for src, name in EXTRA_LICENSES:
        src_path = ROOT / src
        if not src_path.is_file():
            sys.exit(f'{src_path} not found: the licence text is part of the release')
        shutil.copy2(src_path, out / 'licenses' / name)
    for name in ['CraftedRecomp_xlate', 'CraftedRecomp_xlate.id']:
        shutil.copy2(xlate / name, out / name)
    if not args.no_caches:
        for name in CACHES:
            src = build / name
            if src.is_dir():
                shutil.copytree(src, out / name, ignore=shutil.ignore_patterns('*.tmp'))
            elif src.is_file():
                shutil.copy2(src, out / name)
    if prebuilt is not None:
        dst = out / 'profile' / 'shader-cache' / 'shader-prebuilt.pack'
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(prebuilt, dst)
    (out / 'yoshi_game.sh').write_text(LAUNCHER, newline='\n')
    (out / 'yoshi_game.sh').chmod(0o755)
    stamp = (build / GAME_BIN).stat().st_mtime
    import time
    (out / 'README.txt').write_text(README.format(built=time.strftime('%Y-%m-%d', time.localtime(stamp))), newline='\n')

    size = sum(p.stat().st_size for p in out.rglob('*') if p.is_file() and p.parts[len(out.parts)] not in
               ('game', 'profile', 'logs', 'mesa-cache'))
    print(f'{out}: {size / 2**20:.0f} MiB')


if __name__ == '__main__':
    main()
