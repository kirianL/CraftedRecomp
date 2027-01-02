// The game's PC settings on the launcher's Settings page (launcher.h, prefs.c): the rows of the game's own PC Settings
// page (runtime/settings_schema.c, built into the launcher), their values in profile/settings.ini, the changes waiting
// for Apply and Apply itself. The game reads settings.ini when it starts, so everything applied here takes effect at
// the next Play.
//
// This follows runtime/settings_model.c, which does the same for the page inside the game: a value is the
// environment's, else settings.ini's, else the default (runtime/cfg_defaults.h); a change is a choice of the row's list
// or, for the frame limit, a number typed from 30 to 240; Apply writes every change in one atomic edit that keeps
// comments and other lines (runtime/settings_ini.h ini_edit). Map controls (key bindings) and the Debug tab stay in the
// game, which can capture the inputs they need.
#include "launcher.h"
#include "locale.h"
#include "../../runtime/cfg_defaults.h"
#include "../../runtime/settings_ini.h"
#include "../../runtime/settings_schema.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The launcher's interface language and the Windows UI language the tests feed it (0: ask Windows).
int g_ui_lang = UI_LANG_EN;
unsigned short g_ui_test_langid = 0;

void input_select_controller(void);   // schema_stubs.c: the hook that marks the Controller row
void audio_apply_volume(void);        // and the volume rows

// ---- settings.ini as read at prefs_load

#define FILE_MAX 160
static struct { char name[64]; char value[64]; } file_vals[FILE_MAX];
static int file_n, file_bad;   // file_bad: settings.ini is there but could not be read; Apply refuses to write it

static void ini_path(char *out, size_t cap) { path_join(out, cap, g_dir, "profile/settings.ini"); }

static const char *file_get(const char *name) {
    for (int i = 0; i < file_n; i++)
        if (!strcmp(file_vals[i].name, name)) return *file_vals[i].value ? file_vals[i].value : NULL;
    return NULL;
}

const char *prefs_file_value(const char *name) { return file_get(name); }

static int from_env(const char *name) {
    const char *v = getenv(name);
    return v && *v;
}

// The value the game would start with (runtime/cfg.c cfg_value).
static const char *value_of(const char *name) {
    const char *v = getenv(name);
    if (v && *v) return v;
    v = file_get(name);
    return v ? v : cfg_default_of(name);
}

// ---- the rows the page shows: every row with a setting behind it, tabs Display to CraftedRecomp

#define TABS 5   // TAB_DISPLAY .. TAB_GENERAL
static int rows_of[TABS][ROWS_ALLOC], rows_n[TABS];
static char pend[TABS][ROWS_ALLOC][24];   // a change waiting for Apply: the value; "" for none
static int typing_tab = -1, typing_row, typing_val;   // a frame limit being typed

static const Row *row(int t, int r) { return &settings_tabs[t].rows[rows_of[t][r]]; }

extern int gfx_upscaler_failed(void);

static int flag_is_off(const char *v) { return !strcmp(cfg_flag_canonical(v), "0"); }
static int flag_is_on(const char *v) { return !strcmp(cfg_flag_canonical(v), "1"); }

static const char *window_mode(void) {
    const char *m = getenv("CRAFTED_WINDOW_MODE");
    if (!m || !*m) m = file_get("CRAFTED_WINDOW_MODE");
    if (m) return m;
    // Unset: the older CRAFTED_FULLSCREEN decides, 1 being borderless (runtime/gfx_present.c gfx_cfg_window_mode)
    return flag_is_on(value_of("CRAFTED_FULLSCREEN")) ? "borderless" : "windowed";
}

static const char *shown_key(const char *key);
static const char *preset_shown(void);

// A 3D render scale value clamped to 50..200 as a number string (cfg_scene_scale_parse).
static const char *scene_scale_canonical(const char *v) {
    static char bufs[4][16];
    static unsigned next;
    char *b = bufs[next++ & 3];
    snprintf(b, sizeof bufs[0], "%d", cfg_scene_scale_parse(v));
    return b;
}

// A sharpening value clamped to 0..100 as a number string (cfg_sharpen_parse).
static const char *sharpen_canonical(const char *v) {
    static char bufs[4][16];
    static unsigned next;
    char *b = bufs[next++ & 3];
    snprintf(b, sizeof bufs[0], "%d", cfg_sharpen_parse(v));
    return b;
}

static const char *current(const Row *r) {
    if (r->choices == preset_choices) return preset_shown();
    if (r->choices == scene_choices) return scene_scale_canonical(value_of(r->key));
    if (r->choices == sharpen_choices) return sharpen_canonical(value_of(r->key));
    if (!strcmp(r->key, "CRAFTED_ANISO")) return cfg_aniso_canonical(value_of(r->key));
    if (!strcmp(r->key, "CRAFTED_MODS")) return cfg_mods_normalize(value_of(r->key));
    if (r->choices == window_mode_choices) return window_mode();
    if (r->choices == dof_choices) return cfg_dof_canonical(value_of(r->key));
    if (r->choices == aa_choices) return cfg_aa_canonical(value_of(r->key));
    if (r->choices == onoff_choices) return cfg_onoff_canonical(value_of(r->key));
    if (r->choices == glyphs_choices) return cfg_glyphs_canonical(value_of(r->key));
    if (r->choices == p2_input_choices) return cfg_p2_input_canonical(value_of(r->key));
    if (r->choices == hd_rumble_choices) return cfg_hd_rumble_canonical(value_of(r->key));
    if (!strcmp(r->key, "CRAFTED_LANG")) return ui_game_lang_value(value_of(r->key));
    if (!strcmp(r->key, "CRAFTED_UI_LANG")) return ui_lang_value(value_of(r->key));
    return value_of(r->key);
}

static const char *shown(int t, int r) { return pend[t][r][0] ? pend[t][r] : current(row(t, r)); }

// The value shown for a setting by name: changed and not applied, else in use.
static const char *shown_key(const char *key) {
    for (int t = 0; t < TABS; t++)
        for (int r = 0; r < rows_n[t]; r++)
            if (!strcmp(row(t, r)->key, key)) return shown(t, r);
    return value_of(key);
}

const char *prefs_shown_value(const char *key) { return shown_key(key); }

// The preset the seven dependent Graphics settings shown match, or "custom".
static const char *preset_shown(void) {
    int k = cfg_preset_match(shown_key("CRAFTED_SCENE_SCALE"), shown_key("CRAFTED_UPSCALER"),
                             shown_key("CRAFTED_AA"), shown_key("CRAFTED_DOF"), shown_key("CRAFTED_SHADOWS"),
                             shown_key("CRAFTED_BLOOM"), shown_key("CRAFTED_DYNAMIC_RES"));
    return k >= 0 ? cfg_presets[k].name : "custom";
}

static int index_of(const Row *r, const char *v) {
    for (int i = 0; i < r->n; i++)
        if (!strcmp(r->choices[i].value, v)) return i;
    return -1;
}

void prefs_load(void) {
    file_n = file_bad = 0;
    char path[PATH_CAP];
    ini_path(path, sizeof path);
    size_t len = 0;
    char *text = read_file(path, &len);
    file_bad = (!text && file_exists(path)) || (text && memchr(text, 0, len));
    for (char *line = text, *next; line && *line && !file_bad; line = next) {
        next = line + strcspn(line, "\n");
        if (*next) *next++ = 0;
        char *hash = strchr(line, '#'), *eq = strchr(line, '='), name[64];
        if (hash) *hash = 0;
        if (!eq || !full_name(line, (size_t)(eq - line), name, sizeof name)) continue;
        char *v = eq + 1, *e;
        while (*v == ' ' || *v == '\t') v++;
        for (e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'); e--) {}
        *e = 0;
        int i = 0;
        while (i < file_n && strcmp(file_vals[i].name, name)) i++;
        if (i == FILE_MAX) break;
        if (i == file_n) file_n++;
        str_copy(file_vals[i].name, sizeof file_vals[i].name, name);
        str_copy(file_vals[i].value, sizeof file_vals[i].value, v);
    }
    free(text);
    // The launcher follows CRAFTED_UI_LANG and CRAFTED_LANG (environment first, then settings.ini; auto asks Windows)
    // across all six interface languages: en, es, fr, de, it and pt-br.
    const char *ui_lang = getenv("CRAFTED_UI_LANG");
    if (!ui_lang || !*ui_lang) ui_lang = file_get("CRAFTED_UI_LANG");
    if (!ui_lang || !*ui_lang) ui_lang = "auto";
    ui_apply_languages(ui_lang, value_of("CRAFTED_LANG"));
    // Changes that now match the file leave nothing to apply.
    for (int t = 0; t < TABS; t++) {
        rows_n[t] = 0;
        for (int k = 0; k < settings_tabs[t].n; k++) {
            const Row *rw = &settings_tabs[t].rows[k];
            if (rw->key[0] && rw->choices) rows_of[t][rows_n[t]++] = k;
        }
        for (int r = 0; r < rows_n[t]; r++)
            if (pend[t][r][0] && !strcmp(pend[t][r], current(row(t, r)))) pend[t][r][0] = 0;
    }
}

int prefs_tabs(void) { return TABS; }
const char *prefs_tab_name(int t) { return ui_label(settings_tabs[t].name); }
int prefs_rows(int t) { return rows_n[t]; }
const char *prefs_label(int t, int r) { return ui_label(row(t, r)->label); }
int prefs_pending(int t, int r) { return pend[t][r][0] != 0; }
int prefs_typing(int t, int r) { return t == typing_tab && r == typing_row ? typing_val : 0; }
int prefs_is_fps(int t, int r) { return row(t, r)->choices == fps_choices; }

// The help text without what is true only inside the game (Apply there, its 15 second display check).
const char *prefs_help(int t, int r, char *buf, size_t cap) {
    static const char *const drop[] = {" Takes effect on Apply.", " Applies the next time you start CraftedRecomp.",
                                       " Applies the next time you start the game.",
                                       " You confirm the new mode within 15 seconds.",
                                       " You confirm the new size within 15 seconds.", " F11 switches too.",
                                       " Se aplica con Aplicar.",
                                       " Se aplica la próxima vez que inicies CraftedRecomp.",
                                       " Se aplica la próxima vez que inicies el juego.",
                                       " Confirmas el modo nuevo en 15 segundos.",
                                       " Confirmas el tamaño nuevo en 15 segundos.",
                                       " F11 también cambia de modo.", " F11 también alterna.",
                                       " S'applique avec Appliquer.",
                                       " S'applique au prochain lancement de CraftedRecomp.",
                                       " S'applique au prochain lancement du jeu.",
                                       " Vous confirmez le nouveau mode dans les 15 secondes.",
                                       " Vous confirmez la nouvelle taille dans les 15 secondes.",
                                       " F11 change aussi de mode.",
                                       " Wirkt nach Übernehmen.",
                                       " Gilt beim nächsten Start von CraftedRecomp.",
                                       " Gilt beim nächsten Start des Spiels.",
                                       " Du bestätigst den neuen Modus innerhalb von 15 Sekunden.",
                                       " Du bestätigst die neue Größe innerhalb von 15 Sekunden.",
                                       " F11 wechselt ebenfalls.",
                                       " Ha effetto con Applica.",
                                       " Si applica al prossimo avvio di CraftedRecomp.",
                                       " Si applica al prossimo avvio del gioco.",
                                       " Confermi la nuova modalità entro 15 secondi.",
                                       " Confermi la nuova dimensione entro 15 secondi.",
                                       " Anche F11 cambia modalità.",
                                       " Tem efeito ao Aplicar.",
                                       " Aplica-se na próxima vez que iniciar o CraftedRecomp.",
                                       " Aplica-se na próxima vez que iniciar o jogo.",
                                       " Você confirma o novo modo em até 15 segundos.",
                                       " Você confirma o novo tamanho em até 15 segundos.",
                                       " F11 também alterna.",
                                       " Takes effect on restart.",
                                       " Se aplica al reiniciar.",
                                       " Prend effet au redémarrage.",
                                       " Wirkt nach einem Neustart.",
                                       " Ha effetto dopo il riavvio.",
                                       " Tem efeito após reiniciar."};
    const char *desc = row(t, r)->desc ? row(t, r)->desc : "";
    str_copy(buf, cap, ui_label(desc));
    for (size_t i = 0; i < sizeof drop / sizeof *drop; i++) {
        char *p = strstr(buf, drop[i]);
        if (p) memmove(p, p + strlen(drop[i]), strlen(p + strlen(drop[i])) + 1);
    }
    if (prefs_is_fps(t, r)) {
        size_t n = strlen(buf);
        snprintf(buf + n, cap - n, "%s", ui_text(UI_FPS_TYPED_HINT));
    }
    return buf;
}

// The choice's position, for the value's track: *i of n, *i -1 for a value the row does not list.
void prefs_position(int t, int r, int *i, int *n) {
    *n = row(t, r)->n;
    *i = index_of(row(t, r), shown(t, r));
}

// 1 for numeric/percentage ranges or long lists (drawn with a slim slider bar), 0 for short discrete options (dots).
int prefs_is_range(int t, int r) {
    const Row *rw = row(t, r);
    if (rw->choices == volume_choices || rw->choices == dead_choices || rw->choices == scene_choices ||
        rw->choices == gain_choices || rw->choices == color_choices || rw->choices == saturation_choices ||
        rw->choices == sharpness_choices || rw->choices == sharpen_choices)
        return 1;
    return rw->n > 5;
}

static int refresh_rate(void) {
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
    double hz = 0.0;
    if (m && m->refresh_rate_denominator > 0)
        hz = (double)m->refresh_rate_numerator / m->refresh_rate_denominator;
    else if (m)
        hz = m->refresh_rate;
    if (!(hz > 0.0)) hz = 60.0;
    if (hz > 1000.0) hz = 1000.0;
    int rounded = (int)(hz + 0.5);
    return rounded > 0 ? rounded : 60;
}

const char *prefs_value(int t, int r, char *buf, size_t cap) {
    const Row *rw = row(t, r);
    if (prefs_typing(t, r)) {
        snprintf(buf, cap, "%d FPS", typing_val);
        return buf;
    }
    const char *v = shown(t, r);
    int i = index_of(rw, v);
    if (i < 0) {   // a value typed into settings.ini or here that the list does not have
        if (rw->choices == preset_choices) snprintf(buf, cap, "%s", ui_text(UI_CUSTOM));
        else if (rw->choices == scene_choices)
            snprintf(buf, cap, ui_text(UI_CUSTOM_PERCENT), cfg_scene_scale_parse(v));
        else if (rw->choices == sharpen_choices)
            snprintf(buf, cap, ui_text(UI_CUSTOM_PERCENT), cfg_sharpen_parse(v));
        else if (rw->choices == fps_choices && atoi(v) > 0)
            snprintf(buf, cap, ui_text(UI_CUSTOM_FPS), atoi(v));
        else snprintf(buf, cap, "%.31s", v);
        return buf;
    }
    if (rw->choices == device_choices && i > 0) {
        int n = 0;
        const char *name = NULL;
        if (rw->apply == input_select_controller) {
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            if (ids && i <= n) name = SDL_GetGamepadNameForID(ids[i - 1]);
            SDL_free(ids);
        } else {
            SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
            if (ids && i <= n) name = SDL_GetAudioDeviceName(ids[i - 1]);
            SDL_free(ids);
        }
        snprintf(buf, cap, "%d %.24s", i, name ? name : ui_text(UI_NOT_CONNECTED));
        return buf;
    }
    if (rw->choices == fps_choices && !strcmp(v, "display")) {
        snprintf(buf, cap, ui_text(UI_DISPLAY_FPS), refresh_rate());
        return buf;
    }
    return ui_label(rw->choices[i].name);
}

// Why a row has no effect with the values shown, else NULL (runtime/settings_model.c settings_row_unused).
const char *prefs_unused(int t, int r) {
    const Row *rw = row(t, r);
    if (from_env(rw->key)) return ui_text(UI_UNUSED_ENV);
    if (!strcmp(rw->key, "CRAFTED_WINDOW_SIZE") && !strcmp(shown_key("CRAFTED_WINDOW_MODE"), "borderless"))
        return ui_text(UI_UNUSED_BORDERLESS);
    if (!strcmp(rw->key, "CRAFTED_BACKGROUND_INPUT") && flag_is_off(shown_key("CRAFTED_ASSUME_FOCUS")))
        return ui_text(UI_UNUSED_BG_INPUT);
    if (!strcmp(rw->key, "CRAFTED_SCENE_SCALE") && from_env("CRAFTED_RENDER_SCALE"))
        return ui_text(UI_UNUSED_RENDER_SCALE);
    if (!strcmp(rw->key, "CRAFTED_MOUSE_SENSITIVITY") && flag_is_off(shown_key("CRAFTED_MOUSE_CAMERA")))
        return ui_text(UI_UNUSED_MOUSE_CAMERA);
    if ((rw->apply == audio_apply_volume || !strcmp(rw->key, "CRAFTED_OUTPUT_DEVICE")) &&
        flag_is_off(value_of("CRAFTED_AUDIO")))
        return ui_text(UI_UNUSED_AUDIO_OFF);
    if (!strcmp(rw->key, "CRAFTED_FSR_SHARPNESS")) {
        const char *u = shown_key("CRAFTED_UPSCALER");
        if (!strcmp(u, value_of("CRAFTED_UPSCALER")) && gfx_upscaler_failed()) return NULL;
        if (!strcmp(u, "game")) return ui_text(UI_UNUSED_BILINEAR);
        if (!strcmp(u, "dlss")) return ui_text(UI_UNUSED_DLSS_SHARP);
    }
    return NULL;
}

static void stage(int t, int r, const char *v) {
    if (!strcmp(v, current(row(t, r)))) pend[t][r][0] = 0;
    else str_copy(pend[t][r], sizeof pend[t][r], v);
}

// Stages a value on the row with this key, if the row lists it.
static void stage_key(const char *key, const char *value) {
    for (int t = 0; t < TABS; t++)
        for (int r = 0; r < rows_n[t]; r++)
            if (!strcmp(row(t, r)->key, key)) {
                if (index_of(row(t, r), value) >= 0) stage(t, r, value);
                return;
            }
}

// Steps the shown value by d, stopping at the ends, or going round with wrap (runtime/settings_model.c settings_step).
void prefs_step(int t, int r, int d, int wrap) {
    typing_tab = -1;
    const Row *rw = row(t, r);
    if (prefs_unused(t, r)) return;
    if (rw->choices == preset_choices) {
        // Custom (no match) steps to the first or last preset. The preset stages its seven dependent settings.
        int i = index_of(rw, shown(t, r)), j = i >= 0 ? i + d : d < 0 ? rw->n - 1 : 0;
        if (wrap) j = (j + rw->n) % rw->n;
        else if (j < 0 || j >= rw->n) return;
        int pi = cfg_preset_find(rw->choices[j].value);
        if (pi < 0) return;
        const CfgPreset *p = &cfg_presets[pi];
        static const char *const keys[] = {"CRAFTED_SCENE_SCALE", "CRAFTED_UPSCALER", "CRAFTED_AA", "CRAFTED_DOF",
                                           "CRAFTED_SHADOWS", "CRAFTED_BLOOM", "CRAFTED_DYNAMIC_RES"};
        const char *vals[] = {p->scene_scale, p->upscaler, p->aa, p->dof, p->shadows, p->bloom, p->dynamic_res};
        for (int k = 0; k < 7; k++)
            if (!from_env(keys[k])) stage_key(keys[k], vals[k]);
        return;
    }
    int i = index_of(rw, shown(t, r)), j = i < 0 ? 0 : i + d;
    if (i < 0 && rw->choices == sharpen_choices) {   // a value between two ticks: the nearest one that way
        int value = cfg_sharpen_parse(shown(t, r));
        j = 0;
        while (j < rw->n && atoi(rw->choices[j].value) < value) j++;
        if (d < 0 && j > 0) j--;
        if (j == rw->n) j--;
    } else if (i < 0 && atoi(shown(t, r)) > 0) {   // a number between two of the list's: the nearest one that way
        int value = atoi(shown(t, r));
        j = 0;
        while (j < rw->n && atoi(rw->choices[j].value) < value && atoi(rw->choices[j].value) > 0) j++;
        if (d < 0 && j > 0) j--;
        if (j == rw->n) j--;
    }
    if (wrap) j = (j + rw->n) % rw->n;
    else if (j < 0 || j >= rw->n) return;
    stage(t, r, rw->choices[j].value);
}

// A digit typed on the frame limit row: the number grows to three digits, then starts again; it is staged once it is
// from 30 to 240. digit < 0 takes the last digit away.
void prefs_type(int t, int r, int digit) {
    if (!prefs_is_fps(t, r) || prefs_unused(t, r)) return;
    if (typing_tab != t || typing_row != r) typing_tab = t, typing_row = r, typing_val = 0;
    if (digit < 0) typing_val /= 10;
    else typing_val = (typing_val >= 100 ? 0 : typing_val * 10) + digit;
    if (typing_val >= 30 && typing_val <= 240) {
        char v[8];
        snprintf(v, sizeof v, "%d", typing_val);
        stage(t, r, v);
    }
    if (!typing_val) typing_tab = -1;
}

void prefs_typing_done(void) { typing_tab = -1; }

// Stages the tab's defaults (runtime/settings_model.c settings_reset_tab).
void prefs_reset_tab(int t) {
    typing_tab = -1;
    for (int r = 0; r < rows_n[t]; r++) {
        const Row *rw = row(t, r);
        if (from_env(rw->key) || rw->choices == preset_choices) continue;
        const char *v = cfg_default_of(rw->key);
        if (rw->choices == window_mode_choices)
            v = flag_is_on(cfg_default_of("CRAFTED_FULLSCREEN")) ? "borderless" : "windowed";
        if (index_of(rw, v) >= 0) stage(t, r, v);
    }
}

int prefs_pending_count(void) {
    int n = 0;
    for (int t = 0; t < TABS; t++)
        for (int r = 0; r < rows_n[t]; r++) n += pend[t][r][0] != 0;
    return n;
}

void prefs_discard(void) {
    typing_tab = -1;
    memset(pend, 0, sizeof pend);
}

// Writes every change to profile/settings.ini; 1 on success, the changes then gone, 0 with them kept.
int prefs_apply(void) {
    typing_tab = -1;
    CfgEdit edits[TABS * ROWS_ALLOC];
    int n = 0;
    for (int t = 0; t < TABS; t++)
        for (int r = 0; r < rows_n[t]; r++)
            if (pend[t][r][0]) edits[n++] = (CfgEdit){row(t, r)->key, pend[t][r]};
    if (!n) return 1;
    char folder[PATH_CAP], path[PATH_CAP];
    path_join(folder, sizeof folder, g_dir, "profile");
    ini_path(path, sizeof path);
    if (mkdirs(folder)) return 0;
    size_t len = 0;
    char *old = read_file(path, &len);
    if ((!old && file_exists(path)) || (old && memchr(old, 0, len))) {
        free(old);
        return 0;
    }
    char *out = ini_edit(old, len, edits, n, &len);
    int ok = out && !write_file_atomic(path, out, len);
    free(out);
    free(old);
    if (!ok) return 0;
    launcher_log("settings: applied %d change%s to profile/settings.ini", n, n == 1 ? "" : "s");
    prefs_discard();
    prefs_load();
    return 1;
}
