// The settings' values (settings_model.h): what each row shows, the changes waiting for Apply, Apply itself and the
// display preview. The rows are settings_schema.c's; the page that drives this is settings_page.c, through menu.c on
// the window thread.
#include "settings_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "audio.h"
#include "cfg.h"
#include "cfg_defaults.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "platform/platform.h"

// The values changed and not applied: the choice's index plus one, 0 for none.
volatile int32_t settings_pending[TAB_MAX][ROWS_ALLOC];
// The Map controls page's bindings changed and not applied: the packed binding (input.h) | BIND_PENDING, 0 for none.
volatile int32_t settings_bind[INPUT_ACTIONS][2];
volatile int32_t settings_save_failed, settings_locked_binding;
uint64_t settings_preview_until;

static int ld(volatile int32_t *p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static void st(volatile int32_t *p, int v) { __atomic_store_n(p, v, __ATOMIC_RELAXED); }

void settings_discard(void) {
    st(&settings_save_failed, 0);
    st(&settings_locked_binding, 0);
    int n = 0;
    for (int t = 0; t < settings_tab_count(); t++)
        for (int r = 0; r < settings_tabs[t].n; r++) n += __atomic_exchange_n(&settings_pending[t][r], 0, __ATOMIC_RELAXED) != 0;
    for (int a = 0; a < INPUT_ACTIONS; a++)
        for (int d = 0; d < 2; d++) n += __atomic_exchange_n(&settings_bind[a][d], 0, __ATOMIC_RELAXED) != 0;
    if (n) rt_log("settings: %d changed setting%s not applied, dropped", n, n == 1 ? "" : "s");
}

// A restart is due for the row: it is read at the start and the value applied since differs from the one in use.
int settings_restart_due(int tab, int row) {
    const Row *r = &settings_tabs[tab].rows[row];
    return r->restart && strcmp(cfg_start_value(r->key), cfg_value(r->key));
}

int settings_any_restart_due(void) {
    for (int t = 0; t < settings_tab_count(); t++)
        for (int r = 0; r < settings_tabs[t].n; r++)
            if (settings_restart_due(t, r)) return 1;
    return 0;
}

int settings_any_pending(void) {
    for (int t = 0; t < settings_tab_count(); t++)
        for (int r = 0; r < settings_tabs[t].n; r++)
            if (ld(&settings_pending[t][r])) return 1;
    for (int a = 0; a < INPUT_ACTIONS; a++)
        if (ld(&settings_bind[a][0]) || ld(&settings_bind[a][1])) return 1;
    return 0;
}

int settings_pending_count(void) {
    int n = 0;
    for (int t = 0; t < settings_tab_count(); t++)
        for (int r = 0; r < settings_tabs[t].n; r++) n += ld(&settings_pending[t][r]) != 0;
    for (int a = 0; a < INPUT_ACTIONS; a++) n += (ld(&settings_bind[a][0]) != 0) + (ld(&settings_bind[a][1]) != 0);
    return n;
}

// ---- the bindings the Map controls page shows: changed and not applied, else the ones in use
int32_t settings_shown_bind(int a, int dev) {
    int32_t p = ld(&settings_bind[a][dev]);
    return p ? p & ~BIND_PENDING : input_bind_get(a, dev);
}

// Shows packed as action a's binding on dev, to apply; the binding in use leaves nothing to apply.
void settings_set_bind(int a, int dev, int32_t packed) {
    if (cfg_from_env(input_bind_cfg(a, dev))) return;
    st(&settings_bind[a][dev], packed == input_bind_get(a, dev) ? 0 : packed | BIND_PENDING);
}


// code becomes action a's only input on dev and leaves every other action's binding on dev.
void settings_bind_capture(int a, int dev, int code) {
    st(&settings_locked_binding, 0);
    // Check all locked cells before taking this input away from any other action.
    for (int b = 0; b < INPUT_ACTIONS; b++) {
        if (dev == BIND_PAD && !input_action_has_pad(b)) continue;
        if (!cfg_from_env(input_bind_cfg(b, dev))) continue;
        for (int k = 0; k < BIND_MAX; k++) {
            if (bind_code(settings_shown_bind(b, dev), k) != code) continue;
            st(&settings_locked_binding, 1 + a * 2 + dev);
            return;
        }
    }
    for (int b = 0; b < INPUT_ACTIONS; b++) {
        if (b == a || (dev == BIND_PAD && !input_action_has_pad(b))) continue;
        int32_t old = settings_shown_bind(b, dev), keep = 0;
        int n = 0, moved = 0;
        for (int k = 0; k < BIND_MAX; k++) {
            int c = bind_code(old, k);
            if (c == code) moved = 1;
            else if (c >= 0) keep |= (int32_t)(c + 1) << (10 * n++);
        }
        if (moved) settings_set_bind(b, dev, keep);
    }
    settings_set_bind(a, dev, bind_pack1(code));
    rt_log("settings: %s %s bound to code %d, to apply", input_action_label(a), dev == BIND_KEY ? "key" : "gamepad", code);
}

void settings_bind_reset(void) {
    st(&settings_locked_binding, 0);
    for (int a = 0; a < INPUT_ACTIONS; a++)
        for (int d = BIND_KEY; d <= BIND_PAD; d++)
            if (d == BIND_KEY || input_action_has_pad(a)) settings_set_bind(a, d, input_bind_default(a, d));
}

// ---- the values
// A 3D render scale value clamped to 50..200 as a number string (cfg_scene_scale_parse). Ring of buffers for callers
// that hold the result across a second call (window thread only).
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

static const char *preset_name_for(const char *scene_scale, const char *upscaler, const char *aa, const char *dof,
                                   const char *shadows, const char *bloom, const char *dynamic_res) {
    int k = cfg_preset_match(scene_scale, upscaler, aa, dof, shadows, bloom, dynamic_res);
    return k >= 0 ? cfg_presets[k].name : "custom";
}

static const char *preset_in_use(void) {
    return preset_name_for(cfg_value("CRAFTED_SCENE_SCALE"), cfg_value("CRAFTED_UPSCALER"), cfg_value("CRAFTED_AA"),
                           cfg_value("CRAFTED_DOF"), cfg_value("CRAFTED_SHADOWS"), cfg_value("CRAFTED_BLOOM"),
                           cfg_value("CRAFTED_DYNAMIC_RES"));
}

static const char *preset_shown(void) {
    return preset_name_for(settings_shown_value("CRAFTED_SCENE_SCALE"), settings_shown_value("CRAFTED_UPSCALER"),
                           settings_shown_value("CRAFTED_AA"), settings_shown_value("CRAFTED_DOF"),
                           settings_shown_value("CRAFTED_SHADOWS"), settings_shown_value("CRAFTED_BLOOM"),
                           settings_shown_value("CRAFTED_DYNAMIC_RES"));
}

// "" for an unset key without a default. The window mode shows the mode in use when unset (gfx_cfg_window_mode reads
// the older CRAFTED_FULLSCREEN then).
const char *settings_row_value(const Row *r) {
    if (r->choices == preset_choices) return preset_in_use();
    if (r->choices == scene_choices) return scene_scale_canonical(cfg_value(r->key));
    if (r->choices == sharpen_choices) return sharpen_canonical(cfg_value(r->key));
    if (!strcmp(r->key, "CRAFTED_ANISO")) return cfg_aniso_canonical(cfg_value(r->key));
    if (!strcmp(r->key, "CRAFTED_MODS")) return cfg_mods_normalize(cfg_value(r->key));
    if (r->choices == window_mode_choices) return gfx_window_mode_name(gfx_cfg_window_mode());
    if (r->choices == dof_choices) return cfg_dof_normalize(cfg_value(r->key));
    if (r->choices == aa_choices) return cfg_aa_canonical(cfg_value(r->key));
    if (r->choices == onoff_choices) return cfg_onoff_canonical(cfg_value(r->key));
    if (r->choices == glyphs_choices) return cfg_glyphs_canonical(cfg_value(r->key));
    if (r->choices == p2_input_choices) return cfg_p2_input_canonical(cfg_value(r->key));
    if (r->choices == hd_rumble_choices) return cfg_hd_rumble_canonical(cfg_value(r->key));
    if (!strcmp(r->key, "CRAFTED_UI_LANG")) return cfg_ui_lang_canonical(cfg_value(r->key));
    return cfg_value(r->key);
}

int settings_row_index(const Row *r) {
    const char *v = settings_row_value(r);
    for (int i = 0; i < r->n; i++)
        if (!strcmp(r->choices[i].value, v)) return i;
    return -1;   // a value set by hand that the row does not list
}

// The choice a row shows: the value changed and not applied, else the one in use. The preset row is derived from the
// values the seven dependent rows show, so it follows staged changes at once and reads Custom when they match none.
int settings_shown_index(int tab, int row) {
    const Row *r = &settings_tabs[tab].rows[row];
    if (r->choices == preset_choices) {
        const char *v = preset_shown();
        for (int i = 0; i < r->n; i++)
            if (!strcmp(r->choices[i].value, v)) return i;
        return -1;
    }
    int p = ld(&settings_pending[tab][row]);
    return p ? p - 1 : settings_row_index(r);
}

// The value a setting's row shows: changed and not applied, else the one in use.
const char *settings_shown_value(const char *key) {
    for (int t = 0; t < settings_tab_count(); t++)
        for (int k = 0; k < settings_tabs[t].n; k++) {
            const Row *r = &settings_tabs[t].rows[k];
            if (strcmp(r->key, key)) continue;
            int i = settings_shown_index(t, k);
            if (i >= 0) return r->choices[i].value;
            return r->choices == preset_choices ? "custom" : settings_row_value(r);
        }
    return cfg_value(key);
}

// The text a row shows for choice i (-1: the value in use, which the row does not list: a frame limit typed into
// settings.ini shows as Custom).
const char *settings_row_text(const Row *r, int i, char *buf, size_t cap) {
    if (i < 0) {
        if (r->choices == preset_choices) return "Custom";
        if (r->choices == scene_choices) {
            snprintf(buf, cap, "Custom (%d%%)", cfg_scene_scale_parse(settings_row_value(r)));
            return buf;
        }
        if (r->choices == sharpen_choices) {
            snprintf(buf, cap, "Custom (%d%%)", cfg_sharpen_parse(settings_row_value(r)));
            return buf;
        }
        if (r->choices == fps_choices && atoi(settings_row_value(r)) > 0)
            snprintf(buf, cap, "Custom (%d FPS)", atoi(settings_row_value(r)));
        else snprintf(buf, cap, "%.31s", settings_row_value(r));
        return buf;
    }
    if (r->choices == device_choices && i > 0) {
        int n = 0;
        const char *name = NULL;
        if (r->apply == input_select_controller) {
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            if (ids && i <= n) name = SDL_GetGamepadNameForID(ids[i - 1]);
            SDL_free(ids);
        } else {
            SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
            if (ids && i <= n) name = SDL_GetAudioDeviceName(ids[i - 1]);
            SDL_free(ids);
        }
        snprintf(buf, cap, "%d %.20s", i, name ? name : "(unavailable)");
        return buf;
    }
    if (r->choices == upscaler_choices && !strcmp(r->choices[i].value, cfg_value(r->key)) && gfx_upscaler_failed()) {
        snprintf(buf, cap, "%s (using FSR 1)", r->choices[i].name);
        return buf;
    }
    // VSync applied but the driver offers another mode: the one the swapchain got (pick_present_mode falls back to fifo)
    if (r->choices == vsync_choices && !strcmp(r->choices[i].value, cfg_value(r->key))) {
        const char *got = gfx_window_present_mode();
#ifdef __linux__
        // Fast on a surface without mailbox (NVIDIA under X11): FIFO_LATEST_READY, the Linux fallback, does the same
        if (!strcmp(got, "fifo_latest_ready")) {
            snprintf(buf, cap, "%s (latest ready)", r->choices[i].name);
            return buf;
        }
#endif
        if (*got && strcmp(got, r->choices[i].value)) {
            for (int k = 0; k < r->n; k++)
                if (!strcmp(r->choices[k].value, got)) {
                    snprintf(buf, cap, "%s (got %s)", r->choices[i].name, r->choices[k].name);
                    return buf;
                }
        }
    }
    // Dynamic resolution on and applied: the 3D render scale it uses now
    if (r->choices == overlay_choices && !strcmp(r->key, "CRAFTED_DYNAMIC_RES") && !strcmp(r->choices[i].value, "1") &&
        cfg_bool("CRAFTED_DYNAMIC_RES")) {
        snprintf(buf, cap, "On, now %.0f%%", gfx_res_scene_scale() * 100);   // of the game's own 3D size
        return buf;
    }
    if (r->choices == fps_choices && !strcmp(r->choices[i].value, "display")) {
        snprintf(buf, cap, "Display (%d FPS)", frame_display_limit());
        return buf;
    }
    return r->choices[i].name;
}

// Why a row has no effect with the values the menu shows (changes not yet applied included), NULL when it has one.
// Such a row is drawn dimmed and its value does not step: FSR sharpness with the bilinear upscaler or DLSS.
const char *settings_row_unused(const Row *r) {
    if (cfg_from_env(r->key)) return "Controlled by the environment.";
    if (!strcmp(r->key, "CRAFTED_WINDOW_SIZE") && !strcmp(settings_shown_value("CRAFTED_WINDOW_MODE"), "borderless"))
        return "Borderless fills your monitor. Choose Windowed or Fullscreen to set a size.";
    if (!strcmp(r->key, "CRAFTED_BACKGROUND_INPUT") && !strcmp(settings_shown_value("CRAFTED_ASSUME_FOCUS"), "0"))
        return "Turn on Run in background to control the game while another window has focus.";
    if (!strcmp(r->key, "CRAFTED_SCENE_SCALE") && cfg_from_env("CRAFTED_RENDER_SCALE"))
        return "The CRAFTED_RENDER_SCALE test override controls the scene.";
    if (!strcmp(r->key, "CRAFTED_MOUSE_SENSITIVITY") && !strcmp(settings_shown_value("CRAFTED_MOUSE_CAMERA"), "0"))
        return "Enable Mouse camera first.";
    if ((r->apply == audio_apply_volume || !strcmp(r->key, "CRAFTED_OUTPUT_DEVICE")) && !cfg_bool("CRAFTED_AUDIO"))
        return "Audio output is disabled. Remove CRAFTED_AUDIO=0 from your environment or profile and restart.";
    if (strcmp(r->key, "CRAFTED_FSR_SHARPNESS")) return NULL;
    const char *u = settings_shown_value("CRAFTED_UPSCALER");
    if (!strcmp(u, cfg_value("CRAFTED_UPSCALER")) && gfx_upscaler_failed()) return NULL;
    return !strcmp(u, "game") ? "Not used: the upscaler is bilinear."
           : !strcmp(u, "dlss") ? "Not used: DLSS does not sharpen." : NULL;
}

// Steps the row's shown value by d, stopping at the ends; wrap: Enter and A go round to the first value after the
// last. The new value waits for Apply; stepping back to the value in use leaves nothing to apply.
void settings_step(int tab, int row, int d, int wrap) {
    const Row *r = &settings_tabs[tab].rows[row];
    if (r->choices == preset_choices) {
        // Selecting a preset stages its seven dependent settings; Custom (no match) steps to the first or last preset.
        int i = settings_shown_index(tab, row), j = i >= 0 ? i + d : d < 0 ? r->n - 1 : 0;
        if (wrap) j = (j + r->n) % r->n;
        else if (j < 0 || j >= r->n) return;
        int pi = cfg_preset_find(r->choices[j].value);
        if (pi < 0) return;
        const CfgPreset *p = &cfg_presets[pi];
        static const char *const keys[] = {"CRAFTED_SCENE_SCALE", "CRAFTED_UPSCALER", "CRAFTED_AA", "CRAFTED_DOF",
                                           "CRAFTED_SHADOWS", "CRAFTED_BLOOM", "CRAFTED_DYNAMIC_RES"};
        const char *vals[] = {p->scene_scale, p->upscaler, p->aa, p->dof, p->shadows, p->bloom, p->dynamic_res};
        for (int k = 0; k < 7; k++)
            for (int t = 0; t < settings_tab_count(); t++)
                for (int q = 0; q < settings_tabs[t].n; q++) {
                    const Row *dr = &settings_tabs[t].rows[q];
                    if (strcmp(dr->key, keys[k]) || !dr->choices || cfg_from_env(dr->key)) continue;
                    int c = 0;
                    while (c < dr->n && strcmp(dr->choices[c].value, vals[k])) c++;
                    if (c == dr->n) continue;
                    st(&settings_pending[t][q], c == settings_row_index(dr) ? 0 : c + 1);
                }
        return;
    }
    int i = settings_shown_index(tab, row), j = i < 0 ? 0 : i + d;
    // A hand-edited percentage or frame limit between two ticks steps to the nearest tick in the requested direction.
    if (i < 0 && (r->choices == volume_choices || r->choices == dead_choices || r->choices == sharpness_choices ||
                  r->choices == sharpen_choices || r->choices == scene_choices || r->choices == gain_choices ||
                  r->choices == fps_choices || r->choices == saturation_choices || r->choices == color_choices)) {
        int value = r->choices == scene_choices    ? cfg_scene_scale_parse(cfg_value(r->key))
                    : r->choices == sharpen_choices ? cfg_sharpen_parse(cfg_value(r->key))
                                                    : cfg_int(r->key);
        while (j < r->n && atoi(r->choices[j].value) < value) j++;
        if (d < 0 && j > 0) j--;
        if (j == r->n) j--;
    }
    if (wrap) j = (j + r->n) % r->n;
    else if (j < 0 || j >= r->n) return;
    if (j == i) return;
    st(&settings_pending[tab][row], j == settings_row_index(r) ? 0 : j + 1);
}

// Stage only ordinary rows. Defaults follow the host, including the Deck's legacy borderless default and its preset
// graphics defaults.
void settings_reset_tab(int tab) {
    for (int k = 0; k < settings_tabs[tab].n; k++) {
        const Row *r = &settings_tabs[tab].rows[k];
        if (!r->choices || r->choices == preset_choices || cfg_from_env(r->key)) continue;
        const char *v = cfg_default(r->key);
        if (r->choices == window_mode_choices)
            v = !strcmp(cfg_default("CRAFTED_FULLSCREEN"), "1") ? "borderless" : "windowed";
        for (int i = 0; i < r->n; i++)
            if (!strcmp(v, r->choices[i].value)) st(&settings_pending[tab][k], i == settings_row_index(r) ? 0 : i + 1);
    }
}

// Saves every changed value, then runs each distinct apply hook once (the window mode and the resolution share one).
int settings_commit(void) {
    void (*hooks[TAB_MAX * ROWS_ALLOC])(void);
    CfgEdit edits[TAB_MAX * ROWS_ALLOC + INPUT_ACTIONS * 2];
    char bindings[INPUT_ACTIONS * 2][128];
    int nh = 0, n = 0, nb = 0;
    for (int t = 0; t < settings_tab_count(); t++)
        for (int k = 0; k < settings_tabs[t].n; k++) {
            int p = ld(&settings_pending[t][k]);
            if (!p) continue;
            const Row *r = &settings_tabs[t].rows[k];
            edits[n++] = (CfgEdit){r->key, r->choices[p - 1].value};
            int seen = 0;
            for (int h = 0; h < nh; h++) seen |= hooks[h] == r->apply;
            if (r->apply && !seen) hooks[nh++] = r->apply;
        }
    for (int a = 0; a < INPUT_ACTIONS; a++)
        for (int d = BIND_KEY; d <= BIND_PAD; d++) {
            int32_t p = ld(&settings_bind[a][d]);
            if (!p) continue;
            input_bind_value(a, d, p & ~BIND_PENDING, bindings[nb], sizeof bindings[0]);
            edits[n++] = (CfgEdit){input_bind_cfg(a, d), bindings[nb++]};
        }
    if (!cfg_save(edits, n)) {
        st(&settings_save_failed, 1);
        return 0;
    }
    st(&settings_save_failed, 0);
    for (int t = 0; t < settings_tab_count(); t++)
        for (int k = 0; k < settings_tabs[t].n; k++) st(&settings_pending[t][k], 0);
    for (int a = 0; a < INPUT_ACTIONS; a++)
        for (int d = BIND_KEY; d <= BIND_PAD; d++) st(&settings_bind[a][d], 0);
    if (n) rt_log("settings: applied %d setting%s", n, n == 1 ? "" : "s");
    for (int h = 0; h < nh; h++)
        if (hooks[h] != wsys_apply_display) hooks[h]();   // display edits were already previewed
    if (nb) input_apply_bindings();
    settings_after_commit();
    return 1;
}

void settings_apply(void) {
    for (int t = 0; t < settings_tab_count(); t++)
        for (int i = 0; i < settings_tabs[t].n; i++)
            if (settings_tabs[t].rows[i].apply == wsys_apply_display && ld(&settings_pending[t][i])) {
                if (wsys_preview_display(settings_shown_value("CRAFTED_WINDOW_MODE"), settings_shown_value("CRAFTED_WINDOW_SIZE"))) {
                    __atomic_store_n(&settings_preview_until, plat_now_ns() + 15000000000ull, __ATOMIC_RELEASE);
                } else {
                    st(&settings_save_failed, 2);
                    wsys_apply_display();
                }
                return;
            }
    settings_commit();
}

void settings_preview_finish(int keep) {
    __atomic_store_n(&settings_preview_until, 0, __ATOMIC_RELEASE);
    if (keep) settings_commit();
    if (!keep || ld(&settings_save_failed)) wsys_apply_display();
}
