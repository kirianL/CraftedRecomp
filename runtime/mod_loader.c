// Opt-in read-only mod overlay for the RomFS (mod_loader.h).
//
// Priority: active mods are sorted ascending by byte-wise strcmp on their
// folder name. mod_loader_resolve walks them from last to first, so a later
// (higher-sorted) mod overrides an earlier one; within each mod only regular
// files reached without any symbolic link or junction are accepted, and the
// resolved path must stay inside <profile>/mods/<name>/romfs/.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "mod_loader.h"
#include "platform/platform.h"

#define MOD_LOADER_MAX_MODS 64
#define MOD_NAME_MAX 128

typedef struct {
    char name[MOD_NAME_MAX];
    char root[PLAT_PATH_MAX];       // <profile>/mods/<name>/romfs
    char root_abs[PLAT_PATH_MAX];   // absolute form of root for containment checks
} ModEntry;

static int mods_enabled;
static int mods_count;
static ModEntry mods[MOD_LOADER_MAX_MODS];

static int mod_name_valid(const char *name) {
    size_t n = strlen(name);
    if (!n || n >= MOD_NAME_MAX || name[0] == '.') return 0;
    if (!strcmp(name, ".") || !strcmp(name, "..")) return 0;
    if (name[n - 1] == '.' || name[n - 1] == ' ') return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == 0x7f) return 0;
        if (strchr("/\\:*?\"<>|", c)) return 0;
    }
    return 1;
}

// A RomFS-relative path: non-empty, no leading separator, no backslash, drive
// letter or stream colon, no control characters, no empty, "." or ".."
// components and no component ending in a dot or space (Windows aliases).
static int rel_path_valid(const char *path) {
    if (!path || !*path || path[0] == '/' || path[0] == '\\') return 0;
    size_t total = 0;
    const char *p = path;
    for (;;) {
        const char *slash = strchr(p, '/');
        size_t n = slash ? (size_t)(slash - p) : strlen(p);
        if (!n) return 0;   // double slash or trailing slash
        if ((n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return 0;
        if (p[n - 1] == '.' || p[n - 1] == ' ') return 0;
        for (size_t i = 0; i < n; i++) {
            unsigned char c = (unsigned char)p[i];
            if (c < 0x20 || c == 0x7f) return 0;
            if (c == '\\' || c == ':' || strchr("*?\"<>|", c)) return 0;
        }
        total += n + (slash ? 1 : 0);
        if (!slash) break;
        if (total >= PLAT_PATH_MAX) return 0;
        p = slash + 1;
    }
    return total < PLAT_PATH_MAX;
}

typedef struct {
    char **names;
    int count, cap;
} ModNames;

static int names_add(ModNames *l, const char *name) {
    if (l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 16;
        char **p = realloc(l->names, (size_t)cap * sizeof *p);
        if (!p) return 0;
        l->names = p;
        l->cap = cap;
    }
    size_t n = strlen(name);
    char *copy = malloc(n + 1);
    if (!copy) return 0;
    memcpy(copy, name, n + 1);
    l->names[l->count++] = copy;
    return 1;
}

static int scan_mods_cb(const char *name, int kind, uint64_t size, void *ctx) {
    (void)size;
    if (kind != PLAT_FS_DIR || !mod_name_valid(name)) return 1;
    return names_add(ctx, name) ? 1 : 0;
}

static int names_cmp(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void strip_trailing_sep(char *p) {
    size_t n = strlen(p);
    while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) p[--n] = 0;
}

static int path_within(const char *root, const char *path) {
    size_t n = strlen(root);
    if (!n || strncmp(root, path, n) != 0) return 0;
    char c = path[n];
    return c == '/' || c == '\\';
}

// Every component from the mod's romfs root to rel must be a real directory
// (intermediate) and the last a real regular file: links and junctions are
// rejected, so a mod cannot escape its romfs/ tree through the filesystem.
static int rel_path_is_safe_file(const ModEntry *m, const char *rel) {
    char path[PLAT_PATH_MAX];
    size_t len = strlen(m->root);
    if (len >= sizeof path) return 0;
    memcpy(path, m->root, len + 1);
    for (const char *p = rel;;) {
        const char *slash = strchr(p, '/');
        size_t clen = slash ? (size_t)(slash - p) : strlen(p);
        if (len + 1 + clen >= sizeof path) return 0;
        path[len++] = '/';
        memcpy(path + len, p, clen);
        len += clen;
        path[len] = 0;
        int kind = plat_fs_kind(path);
        if (slash) {
            if (kind != PLAT_FS_DIR) return 0;
            p = slash + 1;
        } else {
            return kind == PLAT_FS_FILE;
        }
    }
}

void mod_loader_init(const char *profile_dir, int enabled) {
    mods_enabled = 0;
    mods_count = 0;
    if (!enabled) return;
    mods_enabled = 1;
    char mods_dir[PLAT_PATH_MAX];
    mods_dir[0] = 0;
    if (profile_dir && *profile_dir) {
        int k = snprintf(mods_dir, sizeof mods_dir, "%s/mods", profile_dir);
        if (k < 0 || (size_t)k >= sizeof mods_dir) {
            mods_dir[0] = 0;
            rt_log("mods: profile path too long");
        }
    }
    if (mods_dir[0] && plat_fs_kind(mods_dir) == PLAT_FS_DIR) {
        ModNames names = {0};
        plat_fs_list(mods_dir, scan_mods_cb, &names);
        if (names.count > 1) qsort(names.names, (size_t)names.count, sizeof *names.names, names_cmp);
        for (int i = 0; i < names.count; i++) {
            const char *name = names.names[i];
            char root[PLAT_PATH_MAX];
            int k = snprintf(root, sizeof root, "%s/%s/romfs", mods_dir, name);
            if (k < 0 || (size_t)k >= sizeof root) {
                rt_log("mods: ignored %s (path too long)", name);
                continue;
            }
            if (plat_fs_kind(root) != PLAT_FS_DIR) {
                rt_log("mods: ignored %s (no romfs directory)", name);
                continue;
            }
            if (mods_count >= MOD_LOADER_MAX_MODS) {
                rt_log("mods: ignored %s (limit %d mods)", name, MOD_LOADER_MAX_MODS);
                continue;
            }
            char root_abs[PLAT_PATH_MAX];
            if (!plat_full_path(root, root_abs, sizeof root_abs)) {
                rt_log("mods: ignored %s (cannot resolve path)", name);
                continue;
            }
            strip_trailing_sep(root);
            strip_trailing_sep(root_abs);
            ModEntry *e = &mods[mods_count];
            snprintf(e->name, sizeof e->name, "%s", name);
            snprintf(e->root, sizeof e->root, "%s", root);
            snprintf(e->root_abs, sizeof e->root_abs, "%s", root_abs);
            mods_count++;
            rt_log("mods: loaded %s", name);
        }
        for (int i = 0; i < names.count; i++) free(names.names[i]);
        free(names.names);
    }
    rt_log("mods: %d active mod(s)", mods_count);
}

int mod_loader_enabled(void) { return mods_enabled; }

int mod_loader_count(void) { return mods_enabled ? mods_count : 0; }

const char *mod_loader_name(int index) {
    if (!mods_enabled || index < 0 || index >= mods_count) return NULL;
    return mods[index].name;
}

int mod_loader_resolve(const char *rel_romfs_path, char *out_path, size_t out_cap) {
    if (!mods_enabled || mods_count <= 0) return 0;
    if (!rel_romfs_path || !out_path || !out_cap) return 0;
    if (!rel_path_valid(rel_romfs_path)) return 0;
    for (int i = mods_count - 1; i >= 0; i--) {
        const ModEntry *m = &mods[i];
        char candidate[PLAT_PATH_MAX];
        int n = snprintf(candidate, sizeof candidate, "%s/%s", m->root, rel_romfs_path);
        if (n < 0 || (size_t)n >= sizeof candidate) continue;
        if (!rel_path_is_safe_file(m, rel_romfs_path)) continue;
        char abs[PLAT_PATH_MAX];
        if (!plat_full_path(candidate, abs, sizeof abs)) continue;
        if (!path_within(m->root_abs, abs)) continue;
        n = snprintf(out_path, out_cap, "%s", candidate);
        if (n < 0 || (size_t)n >= out_cap) continue;
        return 1;
    }
    return 0;
}
