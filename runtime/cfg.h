// Settings: CRAFTED_* environment variables, then <profile>/settings.ini, which the PC Settings page writes. The interface of
// TotK Recomp runtime/cfg.h (MIT): what the copied runtime files call.
#pragma once

// A setting's value: the environment's, else settings.ini's; NULL when unset or empty. Safe from any thread.
const char *cfg_get(const char *name);
// The value settings.ini holds, the environment aside; NULL when the file does not set it. For switches that only a
// hand edit of the file may turn on (debug_warp.c debug_menu_on).
const char *cfg_file_get(const char *name);
// main.c, once the profile is known: reads <profile>/settings.ini, where cfg_set writes.
void cfg_load(const char *profile);
// Sets name (CRAFTED_NAME, NAME or name) in settings.ini and rewrites the file; "" or NULL removes it, so the default
// applies again. An environment variable of the same name still wins. 1 when kept and written; 0 for
// CRAFTED_DEBUG_MENU, which only the player sets.
int cfg_set(const char *name, const char *value);
// Apply a menu edit with a single atomic write. Names must be unique, canonical CRAFTED_ names.
// No values are published if saving fails.
typedef struct { const char *name, *value; } CfgEdit;
int cfg_save(const CfgEdit *edits, int count);
// 1 when the environment sets name, so cfg_set does not change what the game sees.
int cfg_from_env(const char *name);
// Logs the CRAFTED_* variables the environment sets. Called once at start.
void cfg_init(void);
// Runtime-only overrides (not written to settings.ini), for automatic profiles such as Low VRAM. Precedence is the
// environment, then settings.ini, then the override, then the default in cfg.c's table. Setting one bumps the cache
// generation so later reads pick it up; an empty or NULL value removes it.
void cfg_override_set(const char *name, const char *value);
const char *cfg_override_get(const char *name);
// 1 when the environment or settings.ini sets name (non-empty), so a manual setting wins over an automatic profile.
int cfg_explicit(const char *name);
// The setting's value: the environment's, else settings.ini's, else a runtime override, else the default in cfg.c's
// table (on a Steam Deck its Deck table first, Linux only); "" for a key without a row.
const char *cfg_value(const char *name);
// Restart-only settings as read by cfg_load, even after a menu edit.
const char *cfg_start_value(const char *name);
const char *cfg_default(const char *name);
// cfg_value parsed: "0", "off", "false" or "no" (any case) is false, anything else true; a number that does not
// parse gives 0.
int cfg_bool(const char *name);
int cfg_int(const char *name);
// CRAFTED_DOF parsed with aliases (full/on/1 -> CFG_DOF_FULL, native/half -> CFG_DOF_NATIVE, off/0 -> CFG_DOF_OFF).
#ifndef CFG_DOF_ENUM_DEFINED
#define CFG_DOF_ENUM_DEFINED
enum { CFG_DOF_OFF = 0, CFG_DOF_NATIVE = 1, CFG_DOF_FULL = 2 };
#endif
const char *cfg_dof_normalize(const char *v);
int cfg_dof(void);

// CRAFTED_SCENE_SCALE (gfx_res.c scene_scale): 3D render scale in percent, 50 to 200, default 100 (80 on a Steam Deck).
// Values outside the range are clamped; empty or non-numeric values fall back to 100.
#define CFG_SCENE_SCALE_MIN 50
#define CFG_SCENE_SCALE_MAX 200
static inline int cfg_scene_scale_clamp(int pct) {
    return pct < CFG_SCENE_SCALE_MIN ? CFG_SCENE_SCALE_MIN : pct > CFG_SCENE_SCALE_MAX ? CFG_SCENE_SCALE_MAX : pct;
}
static inline int cfg_scene_scale_parse(const char *v) {
    if (!v) return 100;
    while (*v == ' ' || *v == '\t') v++;
    if (!*v) return 100;
    int neg = 0;
    if (*v == '-') neg = 1, v++;
    else if (*v == '+') v++;
    if (*v < '0' || *v > '9') return 100;
    long n = 0;
    while (*v >= '0' && *v <= '9') {
        if (n < 100000) n = n * 10 + (*v - '0');
        v++;
    }
    while (*v == ' ' || *v == '\t') v++;
    if (*v == '%') v++;
    while (*v == ' ' || *v == '\t') v++;
    if (*v) return 100;
    return cfg_scene_scale_clamp((int)(neg ? -n : n));
}
int cfg_scene_scale(void);

// Case-insensitive ASCII comparison of two whole strings.
static inline int cfg_ci_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

// CRAFTED_AA (frame_rate.c): FXAA (default), SMAA 1x, off. Aliases: smaa/on/1 -> "smaa", fxaa -> "fxaa", off/0 ->
// "off"; an empty or unrecognized value falls back to "fxaa". The renderer mode is CFG_AA_SMAA / CFG_AA_FXAA /
// CFG_AA_OFF.
#ifndef CFG_AA_ENUM_DEFINED
#define CFG_AA_ENUM_DEFINED
enum { CFG_AA_OFF = 0, CFG_AA_SMAA = 1, CFG_AA_FXAA = 2 };
#endif
static inline const char *cfg_aa_canonical(const char *v) {
    if (!v || !*v) return "fxaa";
    if (cfg_ci_eq(v, "fxaa")) return "fxaa";
    if (cfg_ci_eq(v, "off") || (v[0] == '0' && !v[1])) return "off";
    if (cfg_ci_eq(v, "smaa") || cfg_ci_eq(v, "smaa 1x") || cfg_ci_eq(v, "on") || (v[0] == '1' && !v[1]))
        return "smaa";
    return "fxaa";
}
static inline int cfg_aa_mode(const char *v) {
    const char *c = cfg_aa_canonical(v);
    return cfg_ci_eq(c, "off") ? CFG_AA_OFF : cfg_ci_eq(c, "fxaa") ? CFG_AA_FXAA : CFG_AA_SMAA;
}
const char *cfg_aa_normalize(const char *v);
int cfg_aa(void);

// On/off graphics switches (CRAFTED_SHADOWS, CRAFTED_BLOOM, CRAFTED_VIGNETTE): on/1/true -> "on",
// off/0/false -> "off"; an unrecognized value falls back to "on".
static inline const char *cfg_onoff_canonical(const char *v) {
    if (!v || !*v) return "on";
    if (cfg_ci_eq(v, "off") || cfg_ci_eq(v, "false") || (v[0] == '0' && !v[1])) return "off";
    return "on";
}
static inline int cfg_onoff_mode(const char *v) { return !cfg_ci_eq(cfg_onoff_canonical(v), "off"); }
static inline const char *cfg_vignette_normalize(const char *v) { return cfg_onoff_canonical(v); }
int cfg_vignette(void);

// CRAFTED_MODS (mod_loader.c): optional romfs file overrides from profile/mods/ in alphabetical order, off by default.
// on/1/true -> "on", off/0/false or empty -> "off"; an unrecognized non-empty value falls back to "on" like the other
// on/off switches. Read once at start (cfg_mods uses cfg_start_value), so a change applies after a restart.
static inline const char *cfg_mods_normalize(const char *v) {
    if (!v || !*v) return "off";
    return cfg_onoff_canonical(v);
}
int cfg_mods(void);

// CRAFTED_SHARPEN: final picture sharpening in percent, 0 (off) to 100, default 0. Values outside the range are
// clamped; empty or non-numeric values fall back to 0.
#define CFG_SHARPEN_MIN 0
#define CFG_SHARPEN_MAX 100
static inline int cfg_sharpen_clamp(int pct) {
    return pct < CFG_SHARPEN_MIN ? CFG_SHARPEN_MIN : pct > CFG_SHARPEN_MAX ? CFG_SHARPEN_MAX : pct;
}
static inline int cfg_sharpen_parse(const char *v) {
    if (!v) return 0;
    while (*v == ' ' || *v == '\t') v++;
    if (!*v) return 0;
    int neg = 0;
    if (*v == '-') neg = 1, v++;
    else if (*v == '+') v++;
    if (*v < '0' || *v > '9') return 0;
    long n = 0;
    while (*v >= '0' && *v <= '9') {
        if (n < 100000) n = n * 10 + (*v - '0');
        v++;
    }
    while (*v == ' ' || *v == '\t') v++;
    if (*v == '%') v++;
    while (*v == ' ' || *v == '\t') v++;
    if (*v) return 0;
    return cfg_sharpen_clamp((int)(neg ? -n : n));
}
int cfg_sharpen(void);

// CRAFTED_ANISO (vk_texture.c): anisotropic filtering override. Canonical values: game, off, 2, 4, 8, 16. Aliases
// 0/1/1x/none/off -> off; 2x/4x/8x/16x -> 2/4/8/16; empty or unknown -> game.
static inline const char *cfg_aniso_canonical(const char *v) {
    if (!v || !*v) return "game";
    if (cfg_ci_eq(v, "game") || cfg_ci_eq(v, "auto") || cfg_ci_eq(v, "default")) return "game";
    if (cfg_ci_eq(v, "off") || cfg_ci_eq(v, "none") || cfg_ci_eq(v, "1x") || (v[0] == '0' && !v[1]) ||
        (v[0] == '1' && !v[1]))
        return "off";
    if (cfg_ci_eq(v, "2x") || (v[0] == '2' && !v[1])) return "2";
    if (cfg_ci_eq(v, "4x") || (v[0] == '4' && !v[1])) return "4";
    if (cfg_ci_eq(v, "8x") || (v[0] == '8' && !v[1])) return "8";
    if (cfg_ci_eq(v, "16x") || (v[0] == '1' && v[1] == '6' && !v[2])) return "16";
    return "game";
}

// CRAFTED_GLYPHS: the controller button icons drawn on screen. Canonical values: auto, xbox, dualsense, switch,
// steamdeck, legiongo, generic; aliases are matched without case (xboxone/xinput -> xbox; ps/ps4/ps5/playstation/dualshock ->
// dualsense; nintendo/pro -> switch; deck/valve -> steamdeck; legion/legiongo2/lenovo -> legiongo; none -> generic). Empty or unknown -> "auto".
// The renderer/substitution mode is CFG_GLYPHS_AUTO / XBOX / DUALSENSE / SWITCH / STEAMDECK / GENERIC / LEGIONGO.
#ifndef CFG_GLYPHS_ENUM_DEFINED
#define CFG_GLYPHS_ENUM_DEFINED
enum {
    CFG_GLYPHS_AUTO = 0, CFG_GLYPHS_XBOX, CFG_GLYPHS_DUALSENSE, CFG_GLYPHS_SWITCH, CFG_GLYPHS_STEAMDECK,
    CFG_GLYPHS_GENERIC, CFG_GLYPHS_LEGIONGO,
};
#endif
static inline const char *cfg_glyphs_canonical(const char *v) {
    if (!v || !*v) return "auto";
    if (cfg_ci_eq(v, "xbox") || cfg_ci_eq(v, "xboxone") || cfg_ci_eq(v, "xinput")) return "xbox";
    if (cfg_ci_eq(v, "dualsense") || cfg_ci_eq(v, "ps") || cfg_ci_eq(v, "ps4") || cfg_ci_eq(v, "ps5") ||
        cfg_ci_eq(v, "playstation") || cfg_ci_eq(v, "dualshock"))
        return "dualsense";
    if (cfg_ci_eq(v, "switch") || cfg_ci_eq(v, "nintendo") || cfg_ci_eq(v, "pro")) return "switch";
    if (cfg_ci_eq(v, "steamdeck") || cfg_ci_eq(v, "deck") || cfg_ci_eq(v, "valve")) return "steamdeck";
    if (cfg_ci_eq(v, "legiongo") || cfg_ci_eq(v, "legion") || cfg_ci_eq(v, "legiongo2") || cfg_ci_eq(v, "lenovo"))
        return "legiongo";
    if (cfg_ci_eq(v, "generic") || cfg_ci_eq(v, "none")) return "generic";
    return "auto";
}
static inline int cfg_glyphs_mode(const char *v) {
    const char *c = cfg_glyphs_canonical(v);
    if (cfg_ci_eq(c, "xbox")) return CFG_GLYPHS_XBOX;
    if (cfg_ci_eq(c, "dualsense")) return CFG_GLYPHS_DUALSENSE;
    if (cfg_ci_eq(c, "switch")) return CFG_GLYPHS_SWITCH;
    if (cfg_ci_eq(c, "steamdeck")) return CFG_GLYPHS_STEAMDECK;
    if (cfg_ci_eq(c, "legiongo")) return CFG_GLYPHS_LEGIONGO;
    if (cfg_ci_eq(c, "generic")) return CFG_GLYPHS_GENERIC;
    return CFG_GLYPHS_AUTO;
}
const char *cfg_glyphs_normalize(const char *v);
int cfg_glyphs(void);

// CRAFTED_P2_INPUT: how Player 2 is controlled. Canonical values: auto, gamepad, keyboard, off; aliases are matched
// without case (pad/controller -> gamepad; kbd/kb -> keyboard; none/0 -> off). Empty or unknown -> "auto".
// The mode is CFG_P2_INPUT_AUTO / GAMEPAD / KEYBOARD / OFF.
#ifndef CFG_P2_INPUT_ENUM_DEFINED
#define CFG_P2_INPUT_ENUM_DEFINED
enum { CFG_P2_INPUT_AUTO = 0, CFG_P2_INPUT_GAMEPAD, CFG_P2_INPUT_KEYBOARD, CFG_P2_INPUT_OFF };
#endif
static inline const char *cfg_p2_input_canonical(const char *v) {
    if (!v || !*v) return "auto";
    if (cfg_ci_eq(v, "auto")) return "auto";
    if (cfg_ci_eq(v, "gamepad") || cfg_ci_eq(v, "pad") || cfg_ci_eq(v, "controller")) return "gamepad";
    if (cfg_ci_eq(v, "keyboard") || cfg_ci_eq(v, "kbd") || cfg_ci_eq(v, "kb")) return "keyboard";
    if (cfg_ci_eq(v, "off") || cfg_ci_eq(v, "none") || (v[0] == '0' && !v[1])) return "off";
    return "auto";
}
static inline int cfg_p2_input_mode(const char *v) {
    const char *c = cfg_p2_input_canonical(v);
    if (cfg_ci_eq(c, "gamepad")) return CFG_P2_INPUT_GAMEPAD;
    if (cfg_ci_eq(c, "keyboard")) return CFG_P2_INPUT_KEYBOARD;
    if (cfg_ci_eq(c, "off")) return CFG_P2_INPUT_OFF;
    return CFG_P2_INPUT_AUTO;
}
const char *cfg_p2_input_normalize(const char *v);
int cfg_p2_input(void);

// CRAFTED_HD_RUMBLE: HD rumble on a DualSense over USB or Bluetooth when available, else standard SDL rumble.
// Canonical values: auto, off. Aliases are matched without case (on/1/true/yes -> auto; 0/false/no/sdl -> off); empty
// or unknown -> "auto".
static inline const char *cfg_hd_rumble_canonical(const char *v) {
    if (!v || !*v) return "auto";
    if (cfg_ci_eq(v, "auto") || cfg_ci_eq(v, "on") || cfg_ci_eq(v, "1") || cfg_ci_eq(v, "true") ||
        cfg_ci_eq(v, "yes"))
        return "auto";
    if (cfg_ci_eq(v, "off") || cfg_ci_eq(v, "0") || cfg_ci_eq(v, "false") || cfg_ci_eq(v, "no") ||
        cfg_ci_eq(v, "sdl"))
        return "off";
    return "auto";
}
static inline int cfg_hd_rumble_mode(const char *v) {
    return cfg_ci_eq(cfg_hd_rumble_canonical(v), "off") ? 0 : 1;
}
int cfg_hd_rumble(void);

// CRAFTED_UI_LANG (ui_locale.h): interface language. Canonical values: auto, en, es, fr, de, it, pt-br. A language tag
// matches its language (en-US -> en, es-419 -> es, fr-CA -> fr, de-AT -> de, it-CH -> it, pt-BR and pt-PT -> pt-br);
// the language names and a few native spellings match too. An empty or unknown value falls back to auto.
static inline const char *cfg_ui_lang_canonical(const char *v) {
    if (!v || !*v || cfg_ci_eq(v, "auto") || cfg_ci_eq(v, "system") || cfg_ci_eq(v, "default")) return "auto";
    if ((v[0] == 'e' || v[0] == 'E') && (v[1] == 'n' || v[1] == 'N') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "en";
    if (cfg_ci_eq(v, "english") || cfg_ci_eq(v, "eng")) return "en";
    if ((v[0] == 'e' || v[0] == 'E') && (v[1] == 's' || v[1] == 'S') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "es";
    if (cfg_ci_eq(v, "spanish") || cfg_ci_eq(v, "espanol") || cfg_ci_eq(v, "español") || cfg_ci_eq(v, "castellano") ||
        cfg_ci_eq(v, "esp"))
        return "es";
    if ((v[0] == 'f' || v[0] == 'F') && (v[1] == 'r' || v[1] == 'R') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "fr";
    if (cfg_ci_eq(v, "french") || cfg_ci_eq(v, "francais") || cfg_ci_eq(v, "français") || cfg_ci_eq(v, "fra") ||
        cfg_ci_eq(v, "fre"))
        return "fr";
    if ((v[0] == 'd' || v[0] == 'D') && (v[1] == 'e' || v[1] == 'E') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "de";
    if (cfg_ci_eq(v, "german") || cfg_ci_eq(v, "deutsch") || cfg_ci_eq(v, "deu") || cfg_ci_eq(v, "ger")) return "de";
    if ((v[0] == 'i' || v[0] == 'I') && (v[1] == 't' || v[1] == 'T') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "it";
    if (cfg_ci_eq(v, "italian") || cfg_ci_eq(v, "italiano") || cfg_ci_eq(v, "ita")) return "it";
    if ((v[0] == 'p' || v[0] == 'P') && (v[1] == 't' || v[1] == 'T') &&
        (v[2] == 0 || v[2] == '-' || v[2] == '_'))
        return "pt-br";
    if (cfg_ci_eq(v, "portuguese") || cfg_ci_eq(v, "portugues") || cfg_ci_eq(v, "português") || cfg_ci_eq(v, "por") ||
        cfg_ci_eq(v, "brazilian"))
        return "pt-br";
    return "auto";
}
