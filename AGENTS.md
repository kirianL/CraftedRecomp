# CraftedRecomp

Static recompilation of *Yoshi's Crafted World* (Nintendo Switch, ARM64, Unreal Engine 4.18.3, NintendoSDK 4.4.1,
update 1.0.1 / v65536) into a native Windows x86-64 executable with a Vulkan renderer.

## Rules
- Never commit game dumps, `exefs/`, `romfs/`, `prod.keys`, saves, screenshots of Nintendo assets, or generated C
  code (`tools/check_content.py` enforces this in CI and `.githooks/pre-commit`).
- All environment variables and config keys use the `CRAFTED_` prefix.
- Keep `LICENSE` and `THIRD_PARTY_NOTICES.md` upstream attributions intact.
- Runtime and graphics live in C (`runtime/`); official companion tools live in `blood/` (Blood 0.0.22, optional).
