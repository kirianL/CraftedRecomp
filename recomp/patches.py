"""Per-instruction patches for Yoshi's Crafted World during static recompilation.

rt_dispatch_reroute (runtime/dispatch.c) catches indirect calls; direct `bl` sites that ever need a fix inside
lifted code live here as `{module: {offset: (expected_word, C)}}`, keyed by main NSO Build ID.

All offsets in the 1.0.1 table were located from the local 1.0.1 extraction (NSO0 `main`, base 0x7000000000) and the
lifted C, not taken from another version. The 1.0.0 profile is catalogued by its Build ID only; its table is left
unpopulated until every site is located and verified from a local 1.0.0 dump, and is guarded from applying another
version's patches.

Game aspect (runtime/gfx_res.c rt_game_width): the engine resolution update at main+0x24b4bf4 parses the resolution
string into width, height and window mode, compares them with GSystemResolution (main+0x6917198: width +0, height +4,
window mode +8, force refresh +12) and resizes the game viewport when they differ. At main+0x24b4c98 the parsed width
loads into w1; rt_game_width widens a 16:9 console resolution to CRAFTED_GAME_ASPECT at the same height, so the
engine, the camera and the game's canvas lay out the wider or taller picture.

Camera view (main+0x1e419a0, FMinimalViewInfo::CalculateProjectionMatrixGivenView): x0 is FMinimalViewInfo, x1 the
aspect axis constraint, x2 the viewport and x3 FSceneViewProjectionData (ViewRect at +0x90, constrained view rect at
+0xa0, projection matrix at +0x50 with M[0][0] at +0x50 and M[1][1] at +0x64).

- main+0x1e419c4 (tbnz w8, #0, +0x1e41aa0): w8 is byte [x0+0x2c], whose bit 0 is bConstrainAspectRatio. The game's
  cameras set it with a 16:9 aspect ratio, and the branch calls FViewport::CalculateViewExtents (main+0x24b2734) to
  pillarbox or letterbox the view. Cleared, the view fills the game's canvas at any aspect.
- main+0x1e41af0 (fmov s11, #1.0): in the Maintain-X-FOV perspective path, after s9 = SizeX / SizeY. Setting the x
  multiplier s11 to rt_camera_proj_x(s9) = (16/9) / aspect * 100 / CRAFTED_CAMERA_WIDTH and the y multiplier s9 to
  16/9 gives Hor+: the vertical field of view stays the one the 16:9 view has and the horizontal one grows with the
  canvas width. At 16:9 the multipliers are 1 and 16/9 as before.
"""
import game_profile
from lifter import Insn, set_reg

PATCHES_1_0_1 = {
    'main': {
        # main+0x24b4c98: ldr w1, [sp, #12], the parsed width
        0x24b4c98: (0xb9400fe1, '{ uint32_t rt_game_width(uint32_t w, uint32_t h); '
                                + set_reg(0, 1, 'rt_game_width(LD32(c->sp + 0xc), LD32(c->sp + 8))') + ' }'),
        # main+0x1e419c4: tbnz w8, #0, view constrained branch
        0x1e419c4: (0x370006e8, '(void)0;'),
        # main+0x1e41af0: fmov s11, #1.0, x multiplier of the Maintain-X-FOV projection
        0x1e41af0: (0x1e2e100b, '{ float rt_camera_proj_x(float aspect); FP_SETS(11, rt_camera_proj_x(VSF32(9))); '
                                'VSET(9, 0x3fe38e39ull); }'),
    },
}

# None: recognized profile whose addresses are not populated/verified yet (no patches applied, guarded).
PATCHES_BY_BUILD_ID = {
    game_profile.VERIFIED_BUILD_ID: PATCHES_1_0_1,
    game_profile.BASE_BUILD_ID: None,
}

# Active verified patch table (1.0.1), kept as PATCHES for gen.py's compatibility check and the active profile.
PATCHES = PATCHES_BY_BUILD_ID[game_profile.ACTIVE_BUILD_ID]


def table_for_build_id(build_id):
    """Patch table for a known main Build ID, or None for a known but unpopulated profile."""
    profile = game_profile.profile_info(build_id)
    table = PATCHES_BY_BUILD_ID.get(profile['build_id'])
    if profile['populated'] and table is None:
        raise ValueError(
            f'patches: profile {profile["version"]} ({profile["build_id"]}) is marked populated but has no patch '
            'table')
    return table


def _table_for_module(module):
    if module.name != 'main':
        return None
    nso = getattr(module, 'nso', None)
    build_id = getattr(nso, 'build_id', None)
    if not build_id:
        raise ValueError('patches: main module has no NSO Build ID')
    if build_id == game_profile.ACTIVE_BUILD_ID:
        return PATCHES
    return table_for_build_id(build_id)


def patched(module, a, word):
    """The Insn to emit at absolute address a of module instead of lifting word, or None."""
    table = _table_for_module(module)
    if table is None:
        return None
    p = table.get(module.name, {}).get(a - module.base)
    if p is None or p[0] != word:
        return None
    return Insn('op', p[1])


def chunk_patches(name, base, fns, build_id=None):
    """The patches inside the functions fns [(entry, end), ...] of module name at base, for the chunk's key.

    build_id selects the versioned table; None uses the active verified profile (1.0.1). An unpopulated profile yields
    no patches without raising; an unknown Build ID raises ValueError.
    """
    if name != 'main':
        return []
    table = PATCHES if build_id is None else table_for_build_id(build_id)
    if not table:
        return []
    out = []
    for off, p in sorted(table.get(name, {}).items()):
        a = base + off
        if any(e <= a < end for e, end in fns):
            out.append([off, p[0], p[1]])
    return out
