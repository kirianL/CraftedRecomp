// Opt-in mod overlay for the host RomFS (CRAFTED_MODS, cfg_mods in cfg.c).
//
// Layout: <profile>/mods/<name>/romfs/<path relative to the RomFS>.
// Mods are discovered once at startup by mod_loader_init(). Directories under
// <profile>/mods/ that contain a real romfs/ directory are loaded, sorted by
// byte-wise strcmp ascending on <name>. Deterministic priority: a later
// (higher-sorted) mod overrides an earlier one, and every mod overrides the
// base romfs/ files.
//
// The overlay is read-only: base romfs/ and TKSPB001 files are never modified.
// When the option is off (default), init does not scan any directory and
// mod_loader_resolve returns 0 at once.
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Load <profile_dir>/mods/*/romfs when enabled != 0; when enabled == 0, turn
// the overlay off without touching the filesystem. Resets previous state.
void mod_loader_init(const char *profile_dir, int enabled);

// 1 when the overlay was enabled at init, 0 otherwise.
int mod_loader_enabled(void);

// Number of active mods, in ascending name order.
int mod_loader_count(void);

// Name of active mod at index (0 <= index < mod_loader_count()), NULL otherwise.
const char *mod_loader_name(int index);

// Resolve a RomFS-relative path (for example "Content/Texture.uexp").
// Returns 1 and writes the host path of the override into out_path when an
// active mod provides a regular file for it; 0 otherwise (the caller falls
// back to the base romfs/). Paths with traversal segments (".."), leading
// '/', '\', ':' (Windows drives or streams), control characters, empty or
// "." components, or any path that would leave
// <profile>/mods/<name>/romfs/ are rejected.
int mod_loader_resolve(const char *rel_romfs_path, char *out_path, size_t out_cap);

#ifdef __cplusplus
}
#endif
