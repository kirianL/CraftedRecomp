// Settings from CRAFTED_* environment variables and <profile>/settings.ini (cfg.h). Defaults from TotK Recomp
// runtime/cfg.c's metas table @ afae80c (MIT).
//
// settings.ini holds one `name = value` per line (the CRAFTED_ prefix optional, any case; # starts a comment). The
// PC Settings page writes it through cfg_save, which preserves comments and unrelated lines
// (debug_menu too, which cfg_save itself refuses to set). An environment variable wins
// over the file. Values read before main.c calls cfg_load (memory.c, the timer) see the environment only.
//
// Threads: cfg_get may run on any thread while the window thread calls cfg_save. A value string is never freed or
// changed once published: cfg_save stores a new copy and swaps the pointer, so a reader keeps a valid, whole string.
#include "cfg.h"
#include "cfg_defaults.h"
#include "settings_ini.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "platform/platform.h"

// ---- settings.ini
#define FILE_MAX 160   // the settings and up to 40 bindings (input.c)
static struct { char name[64]; const char *volatile value; } file_vals[FILE_MAX];   // value "" = removed
static volatile int32_t file_n;
static PlatMutex file_lock = PLAT_MUTEX_INIT;   // cfg_set and cfg_load; readers go without it
static volatile uint32_t cfg_gen;               // bumped on every completed cfg_load / cfg_save; 0: not loaded yet
// Frozen after cfg_load, before the window or renderer starts. Later resizes must use the same console
// mode and aspect as the running game even if the player saved different settings for the next run.
static struct { const char *name, *value; } startup[] = {
    {"CRAFTED_OPERATION_MODE"}, {"CRAFTED_LANG"},
    {"CRAFTED_OUTPUT_DEVICE"}, {"CRAFTED_GAME_ASPECT"},
    {"CRAFTED_MODS"},
};
static int load_failed;
static char file_path[PLAT_PATH_MAX], profile_dir[PLAT_PATH_MAX];

static const char *file_get(const char *name) {
    int n = __atomic_load_n(&file_n, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; i++)
        if (!strcmp(file_vals[i].name, name)) {
            const char *v = __atomic_load_n(&file_vals[i].value, __ATOMIC_ACQUIRE);
            return v && *v ? v : NULL;
        }
    return NULL;
}

// Runtime-only overrides (automatic Low VRAM profile): names and values are never freed once published, as in
// file_vals. file_lock serialises writers; readers take the count with acquire and the value pointer with acquire.
#define OVR_MAX 32
static struct { char name[64]; const char *volatile value; } ovr_vals[OVR_MAX];
static volatile int32_t ovr_n;

static const char *override_get(const char *name) {
    int n = __atomic_load_n(&ovr_n, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; i++)
        if (!strcmp(ovr_vals[i].name, name)) {
            const char *v = __atomic_load_n(&ovr_vals[i].value, __ATOMIC_ACQUIRE);
            return v && *v ? v : NULL;
        }
    return NULL;
}

const char *cfg_override_get(const char *name) { return override_get(name); }

void cfg_override_set(const char *name, const char *value) {
    if (!name || !*name || strlen(name) >= sizeof ovr_vals[0].name) return;
    char *copy = value && *value ? strdup(value) : NULL;
    if (value && *value && !copy) return;
    plat_mutex_lock(&file_lock);
    int n = ovr_n, slot = -1;
    for (int i = 0; i < n; i++)
        if (!strcmp(ovr_vals[i].name, name)) { slot = i; break; }
    if (slot < 0) {
        if (!copy || n == OVR_MAX) {
            plat_mutex_unlock(&file_lock);
            free(copy);
            return;
        }
        slot = n;
        snprintf(ovr_vals[slot].name, sizeof ovr_vals[slot].name, "%s", name);
        __atomic_store_n(&ovr_vals[slot].value, copy, __ATOMIC_RELEASE);
        __atomic_store_n(&ovr_n, n + 1, __ATOMIC_RELEASE);
    } else {
        __atomic_store_n(&ovr_vals[slot].value, copy, __ATOMIC_RELEASE);   // old string stays valid for readers
    }
    __atomic_fetch_add(&cfg_gen, 1, __ATOMIC_RELEASE);
    plat_mutex_unlock(&file_lock);
    rt_log("cfg: runtime override %s=%s (settings.ini unchanged)", name, copy ? copy : "");
}

int cfg_explicit(const char *name) {
    return cfg_from_env(name) || file_get(name) != NULL;
}

// The value without the hot cache or file_lock: environment, then settings.ini, then a runtime override, then the default.
static const char *cfg_value_raw(const char *name) {
    const char *v = cfg_get(name);
    return v ? v : cfg_default(name);
}

// Under file_lock. 0 when the table is full.
static int file_put(const char *name, char *copy) {
    if (!copy) return 0;
    int n = file_n;
    for (int i = 0; i < n; i++)
        if (!strcmp(file_vals[i].name, name)) {
            __atomic_store_n(&file_vals[i].value, copy, __ATOMIC_RELEASE);   // the old string stays valid for readers
            return 1;
        }
    if (n == FILE_MAX) {
        free(copy);
        return 0;
    }
    snprintf(file_vals[n].name, sizeof file_vals[n].name, "%s", name);
    __atomic_store_n(&file_vals[n].value, copy, __ATOMIC_RELEASE);
    __atomic_store_n(&file_n, n + 1, __ATOMIC_RELEASE);
    return 1;
}

int cfg_from_env(const char *name) {
    const char *v = getenv(name);
    return v && *v;
}

void cfg_load(const char *profile) {
    plat_mutex_lock(&file_lock);
    int n = snprintf(file_path, sizeof file_path, "%s/settings.ini", profile);
    if (n < 0 || (size_t)n >= sizeof file_path) {
        file_path[0] = 0;
        plat_mutex_unlock(&file_lock);
        return;
    }
    snprintf(profile_dir, sizeof profile_dir, "%s", profile);
    uint64_t size = 0;
    char *text = (char *)plat_file_read(file_path, &size);
    load_failed = !text && plat_file_exists(file_path) && plat_file_size(file_path) != 0;
    for (char *line = text, *next; line && *line; line = next) {
        next = line + strcspn(line, "\n");
        if (*next) *next++ = 0;
        char *hash = strchr(line, '#'), *eq = strchr(line, '='), name[64];
        if (hash) *hash = 0;
        if (!eq || (hash && eq > hash)) continue;
        if (!full_name(line, (size_t)(eq - line), name, sizeof name)) {
            rt_log("cfg: %s: '%s' is not a setting name; line ignored", file_path, line);
            continue;
        }
        char *v = eq + 1, *e;
        while (isspace((unsigned char)*v)) v++;
        for (e = v + strlen(v); e > v && isspace((unsigned char)e[-1]); e--) {}
        *e = 0;
        if (!file_put(name, strdup(v))) { load_failed = 1; break; }
        rt_log("cfg: %s=%s (settings.ini%s)", name, v, cfg_from_env(name) ? "; the environment's value wins" : "");
    }
    free(text);
    for (size_t i = 0; i < sizeof startup / sizeof *startup; i++)
        startup[i].value = cfg_value_raw(startup[i].name);
    __atomic_fetch_add(&cfg_gen, 1, __ATOMIC_RELEASE);
    plat_mutex_unlock(&file_lock);
}

// Preserve comments and unknown settings. Replace all occurrences of edited keys so an older duplicate
// cannot become active when a binding is reset. Reserve all storage before committing the file.
int cfg_save(const CfgEdit *edits, int count) {
    if (!count) return 1;
    if (count < 0 || count > FILE_MAX) return 0;
    char *copies[FILE_MAX] = {0}, *out = NULL, *old = NULL;
    int ok = 0;
    plat_mutex_lock(&file_lock);
    if (load_failed || !*file_path) goto done;
    uint64_t size = 0;
    old = (char *)plat_file_read(file_path, &size);
    if (old && memchr(old, 0, size)) goto done;
    if (!old && plat_file_exists(file_path) && plat_file_size(file_path) != 0) goto done;
    int slots = file_n;
    for (int i = 0; i < count; i++) {
        const char *key = edits[i].name, *v = edits[i].value;
        char name[64];
        if (!full_name(key, strlen(key), name, sizeof name) || strcmp(key, name) ||
            strpbrk(v, "#\r\n")) goto done;
        for (int j = 0; j < i; j++) if (!strcmp(edits[j].name, key)) goto done;
        int j = 0;
        while (j < file_n && strcmp(file_vals[j].name, key)) j++;
        if (j == file_n && ++slots > FILE_MAX) goto done;
        copies[i] = strdup(v);
        if (!copies[i]) goto done;
    }
    size_t len;
    out = ini_edit(old, (size_t)size, edits, count, &len);
    if (!out) goto done;
    plat_file_mkdir_p(profile_dir);
    ok = plat_file_write_atomic(file_path, out, len);
    if (ok) {
        for (int i = 0; i < count; i++) file_put(edits[i].name, copies[i]);
        __atomic_fetch_add(&cfg_gen, 1, __ATOMIC_RELEASE);
    }
done:
    if (!ok) {
        for (int i = 0; i < count; i++) free(copies[i]);
        rt_log("cfg: cannot save changes to %s", file_path);
    }
    free(old);
    free(out);
    plat_mutex_unlock(&file_lock);
    return ok;
}

int cfg_set(const char *name, const char *value) {
    char full[64];
    if (!full_name(name, strlen(name), full, sizeof full)) return 0;
    return cfg_save(&(CfgEdit){full, value ? value : ""}, 1);
}

const char *cfg_get(const char *name) {
    const char *v = getenv(name);
    if (v && *v) return v;
    v = file_get(name);
    return v ? v : override_get(name);
}

const char *cfg_file_get(const char *name) { return file_get(name); }

// Lock-free hot cache of cfg_value results: cfg_value runs on every thread and frame, while settings.ini
// changes rarely (cfg_load once, cfg_save from the PC Settings page). Entries are (name, value, generation);
// a change under file_lock bumps cfg_gen so older entries stop matching and are replaced on the next read.
// Values in the cache are never freed (the same invariant as file_put).
#define VAL_CACHE_MAX 128   // every setting key and the runtime test knobs fit without eviction
static struct {
    const char *lit;              // fast hint: the name pointer the entry was stored with (callers pass literals)
    char name[64];
    const char *volatile val;
    volatile uint32_t gen;
} val_cache[VAL_CACHE_MAX];
static volatile int32_t val_cache_n;

const char *cfg_value(const char *name) {
    uint32_t g = __atomic_load_n(&cfg_gen, __ATOMIC_ACQUIRE);
    if (!g) return cfg_value_raw(name);
    int n = __atomic_load_n(&val_cache_n, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; i++)
        if ((val_cache[i].lit == name || !strcmp(val_cache[i].name, name)) &&
            __atomic_load_n(&val_cache[i].gen, __ATOMIC_ACQUIRE) == g)
            return __atomic_load_n(&val_cache[i].val, __ATOMIC_ACQUIRE);
    const char *env = getenv(name);
    int from_env = env && *env;
    const char *v = from_env ? env : file_get(name);
    if (!v) v = override_get(name);
    if (!v) v = cfg_default(name);
    plat_mutex_lock(&file_lock);
    uint32_t g2 = __atomic_load_n(&cfg_gen, __ATOMIC_ACQUIRE);
    if (g2 != g) {
        env = getenv(name);
        from_env = env && *env;
        v = from_env ? env : file_get(name);
        if (!v) v = override_get(name);
        if (!v) v = cfg_default(name);
    }
    if (strlen(name) >= sizeof val_cache[0].name) {
        plat_mutex_unlock(&file_lock);
        return v;
    }
    int cur = __atomic_load_n(&val_cache_n, __ATOMIC_ACQUIRE), slot = -1;
    for (int i = 0; i < cur; i++)
        if (!strcmp(val_cache[i].name, name)) { slot = i; break; }
    if (slot < 0) {
        if (cur >= VAL_CACHE_MAX) {
            plat_mutex_unlock(&file_lock);
            return v;
        }
        slot = cur;
    }
    const char *pub = v;
    if (from_env) {
        char *copy = strdup(v);
        if (!copy) {
            plat_mutex_unlock(&file_lock);
            return v;
        }
        pub = copy;
    }
    if (slot == cur) {
        val_cache[slot].lit = name;
        snprintf(val_cache[slot].name, sizeof val_cache[slot].name, "%s", name);
    }
    __atomic_store_n(&val_cache[slot].val, pub, __ATOMIC_RELEASE);
    __atomic_store_n(&val_cache[slot].gen, g2, __ATOMIC_RELEASE);
    if (slot == cur) __atomic_store_n(&val_cache_n, cur + 1, __ATOMIC_RELEASE);
    plat_mutex_unlock(&file_lock);
    return pub;
}

const char *cfg_start_value(const char *name) {
    for (size_t i = 0; i < sizeof startup / sizeof *startup; i++)
        if (!strcmp(name, startup[i].name) && startup[i].value) return startup[i].value;
    return cfg_value(name);
}

const char *cfg_default(const char *name) { return cfg_default_of(name); }

int cfg_bool(const char *name) {
    const char *v = cfg_value(name);
    return *v != 0 && !cfg_ci_eq(v, "0") && !cfg_ci_eq(v, "off") && !cfg_ci_eq(v, "false") && !cfg_ci_eq(v, "no");
}
int cfg_int(const char *name) { return atoi(cfg_value(name)); }
const char *cfg_dof_normalize(const char *v) { return cfg_dof_canonical(v); }
int cfg_dof(void) { return cfg_dof_mode(cfg_value("CRAFTED_DOF")); }
int cfg_scene_scale(void) { return cfg_scene_scale_parse(cfg_value("CRAFTED_SCENE_SCALE")); }
const char *cfg_aa_normalize(const char *v) { return cfg_aa_canonical(v); }
int cfg_aa(void) { return cfg_aa_mode(cfg_value("CRAFTED_AA")); }
const char *cfg_glyphs_normalize(const char *v) { return cfg_glyphs_canonical(v); }
int cfg_glyphs(void) { return cfg_glyphs_mode(cfg_value("CRAFTED_GLYPHS")); }
const char *cfg_p2_input_normalize(const char *v) { return cfg_p2_input_canonical(v); }
int cfg_p2_input(void) { return cfg_p2_input_mode(cfg_value("CRAFTED_P2_INPUT")); }
int cfg_hd_rumble(void) { return cfg_hd_rumble_mode(cfg_value("CRAFTED_HD_RUMBLE")); }
int cfg_vignette(void) { return cfg_onoff_mode(cfg_value("CRAFTED_VIGNETTE")); }
int cfg_mods(void) { return cfg_onoff_mode(cfg_mods_normalize(cfg_start_value("CRAFTED_MODS"))); }
int cfg_sharpen(void) { return cfg_sharpen_parse(cfg_value("CRAFTED_SHARPEN")); }

int rt_knob(const char *name, const char *def) {
    char key[64];
    snprintf(key, sizeof key, "CRAFTED_%s", name);
    const char *e = cfg_get(key);
    if (!e) e = def;
    return strcmp(e, "0") != 0;
}

#ifndef _WIN32
extern char **environ;   // Windows: stdlib.h declares it
#endif

void cfg_init(void) {
    for (char **e = environ; e && *e; e++)
        if (!strncmp(*e, "CRAFTED_", 8)) rt_log("cfg: %s", *e);
#ifdef __linux__
    const char *why;
    if (cfg_steam_deck(&why))
        rt_log("cfg: Steam Deck (%s): defaults window size %s, window mode borderless, console mode %s, preset %s",
               why, cfg_deck_defaults[0].def, cfg_deck_defaults[2].def, cfg_presets[CFG_PRESET_STEAMDECK].name);
#endif
}
