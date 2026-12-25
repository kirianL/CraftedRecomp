"""Per-instruction patches for Yoshi's Crafted World (1.0.1 / v65536) during static recompilation.

rt_dispatch_reroute (runtime/dispatch.c) catches indirect calls; direct `bl` sites that ever need a fix inside
lifted code live here as `{module: {offset: (expected_word, C)}}`. The table is currently empty because
Yoshi's Crafted World needs no lifted-instruction patches for gameplay up to 120 fps.
"""
from lifter import Insn  # noqa: F401

PATCHES = {}


def patched(module, a, word):
    """The Insn to emit at absolute address a of module instead of lifting word, or None."""
    p = PATCHES.get(module.name, {}).get(a - module.base)
    if p is None or p[0] != word:
        return None
    return Insn('op', p[1])


def chunk_patches(name, base, fns):
    """The patches inside the functions fns [(entry, end), ...] of module name at base, for the chunk's key."""
    out = []
    for off, p in sorted(PATCHES.get(name, {}).items()):
        a = base + off
        if any(e <= a < end for e, end in fns):
            out.append([off, p[0], p[1]])
    return out
