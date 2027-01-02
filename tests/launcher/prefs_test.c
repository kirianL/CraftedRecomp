// The launcher's Settings page model (installer/src/prefs.c) on a profile tests/launcher/prefs_test.py writes: values
// read from settings.ini, a hand-typed frame limit shown as Custom and stepped to the nearest preset, rows with no
// effect, a typed frame limit, Apply keeping comments and other lines, and Restore defaults. Run by prefs_test.py.
#include "launcher.h"
#include "../../installer/src/locale.h"
#include "../../installer/src/pad_tester.h"
#include "../../installer/src/ui_layout.h"
#include "../../runtime/cfg.h"
#include "../../runtime/cfg_defaults.h"
#include "../../runtime/menu_locale.h"
#include "../../runtime/settings_schema.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
char g_dir[PATH_CAP];
void launcher_log(const char *fmt, ...) { (void)fmt; }
static const char *test_language = "en-US";
const char *ov_language(void) { return test_language; }
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static void putenv_kv(const char *k, const char *v) {
#ifdef _WIN32
    _putenv_s(k, v ? v : "");
#else
    if (v) setenv(k, v, 1);
    else unsetenv(k);
#endif
}
static int find(int t, const char *label) { for (int r = 0; r < prefs_rows(t); r++) if (!strcmp(prefs_label(t, r), label)) return r; return -1; }
static unsigned fmt_specs(const char *s, char *out, unsigned cap) {
    unsigned n = 0;
    for (; *s; s++) {
        if (*s != '%') continue;
        const char *p = s + 1;
        while (*p == '-' || *p == '+' || *p == '#' || *p == '0') p++;
        while (*p >= '0' && *p <= '9') p++;
        if (*p == '.') { p++; while (*p >= '0' && *p <= '9') p++; }
        if (p[0] == 'l' && p[1] == 'l') p += 2;
        else if (p[0] == 'h' && p[1] == 'h') p += 2;
        else if (*p == 'h' || *p == 'l' || *p == 'z' || *p == 'j' || *p == 't') p++;
        if (*p == '%') { s = p; continue; }
        if (*p && strchr("diuoxXfFeEgGaAcspn", *p)) {
            if (n + 2 < cap) out[n++] = '%', out[n++] = *p;
            s = p;
        }
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return n;
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    str_copy(g_dir, sizeof g_dir, argv[1]);
    g_ui_test_langid = 0x0409;   // English Windows UI: the existing tests below run in English
    SDL_Init(SDL_INIT_VIDEO);
    prefs_load();
    char b[128];
    int fps = find(0, "Frame limit"), vol = find(2, "Master volume"), mode = find(0, "Window mode"), size = find(0, "Window size");
    int sharp = find(1, "FSR sharpness"), up = find(1, "Upscaler");
    int glyph = find(3, "Button glyphs");
    CHECK(fps >= 0 && vol >= 0 && mode >= 0 && size >= 0 && sharp >= 0 && up >= 0 && glyph >= 0);
    if (glyph < 0) return 1;
    printf("fps: %s, volume: %s, mode: %s\n", prefs_value(0, fps, b, sizeof b), prefs_value(2, vol, b + 64, 64), prefs_value(0, mode, b + 96, 32));
    CHECK(!strcmp(prefs_value(0, fps, b, sizeof b), "Custom (117 FPS)"));
    CHECK(!strcmp(prefs_value(2, vol, b, sizeof b), "40%"));
    prefs_step(0, fps, 1, 0);   // 117 -> the next preset up, 120
    CHECK(!strcmp(prefs_value(0, fps, b, sizeof b), "120 FPS"));
    prefs_step(2, vol, 1, 0);
    CHECK(!strcmp(prefs_value(2, vol, b, sizeof b), "45%"));
    prefs_step(2, vol, -1, 0);  // back to the value in use: nothing to apply
    CHECK(!prefs_pending(2, vol));
    prefs_step(0, mode, 1, 0);  // windowed -> borderless: the size row has no effect
    CHECK(prefs_unused(0, size) != NULL);
    prefs_step(1, up, 1, 1); prefs_step(1, up, 1, 1);   // fsr -> fsr3 -> dlss: sharpness unused
    CHECK(prefs_unused(1, sharp) != NULL);
    prefs_type(0, fps, 1); prefs_type(0, fps, 4); prefs_type(0, fps, 4);   // typed 144
    CHECK(!strcmp(prefs_value(0, fps, b, sizeof b), "144 FPS"));
    prefs_typing_done();
    CHECK(prefs_pending_count() == 3);
    CHECK(prefs_apply() == 1);
    CHECK(prefs_pending_count() == 0);
    char p[PATH_CAP]; path_join(p, sizeof p, g_dir, "profile/settings.ini");
    char *txt = read_file(p, NULL);
    if (!txt) return 1;
    printf("--- settings.ini\n%s---\n", txt);
    CHECK(strstr(txt, "# my comment") && strstr(txt, "# quieter") && strstr(txt, "key_a = 12"));
    CHECK(strstr(txt, "fps_limit = 144") && strstr(txt, "window_mode = borderless") && strstr(txt, "upscaler = dlss"));
    CHECK(!strstr(txt, "117"));
    prefs_reset_tab(0);   // display defaults: fps 60, windowed
    CHECK(!strcmp(prefs_value(0, fps, b, sizeof b), "60 FPS") && !strcmp(prefs_value(0, mode, b + 64, 64), "Windowed"));
    prefs_discard();
    CHECK(prefs_pending_count() == 0);
    // CRAFTED_DOF: default off, stepping off -> native -> full -> wrap off, apply, and all aliases
    int dof = find(1, "Depth of field");
    CHECK(dof >= 0);
    int pos = -1, cnt = 0;
    prefs_position(1, dof, &pos, &cnt);
    CHECK(pos == 0 && cnt == 3 && !strcmp(prefs_value(1, dof, b, sizeof b), "Off"));
    prefs_step(1, dof, 1, 0);
    CHECK(!strcmp(prefs_value(1, dof, b, sizeof b), "Native"));
    prefs_step(1, dof, 1, 0);
    CHECK(!strcmp(prefs_value(1, dof, b, sizeof b), "Full"));
    prefs_step(1, dof, 1, 1);   // wrap back to Off: matches current -> nothing pending
    CHECK(!strcmp(prefs_value(1, dof, b, sizeof b), "Off") && !prefs_pending(1, dof));
    prefs_step(1, dof, 1, 0);   // Off -> Native and apply
    CHECK(prefs_apply() == 1);
    free(txt);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "dof = native") && strstr(txt, "# my comment"));
    static const struct { const char *alias, *label; int idx; } dof_cases[] = {
        {"off", "Off", 0}, {"OFF", "Off", 0}, {"0", "Off", 0},
        {"native", "Native", 1}, {"half", "Native", 1}, {"HALF", "Native", 1},
        {"full", "Full", 2}, {"on", "Full", 2}, {"ON", "Full", 2}, {"1", "Full", 2},
    };
    for (unsigned i = 0; i < sizeof dof_cases / sizeof *dof_cases; i++) {
        char ini[128];
        int len = snprintf(ini, sizeof ini, "# alias check\ndof = %s\n", dof_cases[i].alias);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(1, dof, &pos, &cnt);
        CHECK(pos == dof_cases[i].idx && cnt == 3 && !strcmp(prefs_value(1, dof, b, sizeof b), dof_cases[i].label));
    }
    prefs_reset_tab(1);   // Graphics defaults: Depth of field -> Off
    CHECK(!strcmp(prefs_value(1, dof, b, sizeof b), "Off"));
    CHECK(prefs_apply() == 1);
    free(txt);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "dof = off"));
    free(txt);
    // Graphics: CRAFTED_AA, CRAFTED_SHADOWS, CRAFTED_BLOOM and CRAFTED_DYNAMIC_RES
    int aa = find(1, "Anti-aliasing"), shadows = find(1, "Shadows"), bloom = find(1, "Bloom");
    int dyn = find(1, "Dynamic resolution");
    CHECK(aa >= 0 && shadows >= 0 && bloom >= 0 && dyn >= 0);
    prefs_position(1, aa, &pos, &cnt);
    CHECK(pos == 1 && cnt == 3 && !strcmp(prefs_value(1, aa, b, sizeof b), "FXAA"));
    const int toggles[2] = {shadows, bloom};
    for (int k = 0; k < 2; k++) {
        prefs_position(1, toggles[k], &pos, &cnt);
        CHECK(pos == 0 && cnt == 2 && !strcmp(prefs_value(1, toggles[k], b, sizeof b), "On"));
    }
    prefs_position(1, dyn, &pos, &cnt);
    CHECK(pos == 0 && cnt == 2 && !strcmp(prefs_value(1, dyn, b, sizeof b), "Off"));
    // The launcher's help trims the in-game "when it applies" notes and keeps the description
    const int help_rows[4] = {dyn, aa, shadows, bloom};
    char help_a[600], help_b[600], help_c[600];
    for (int k = 0; k < 4; k++) {
        const char *t = prefs_help(1, help_rows[k], help_a, sizeof help_a);
        CHECK(t[0] && !strstr(t, "Takes effect on Apply.") && !strstr(t, "Applies the next time"));
    }
    CHECK(strstr(prefs_help(1, aa, help_b, sizeof help_b), "SMAA 1x") &&
          strstr(prefs_help(1, dyn, help_c, sizeof help_c), "Switch behavior"));
    // Stepping: FXAA -> Off -> wrap SMAA 1x -> FXAA; toggles step On -> Off; dynamic resolution Off -> On
    prefs_step(1, aa, 1, 0);
    CHECK(!strcmp(prefs_value(1, aa, b, sizeof b), "Off") && prefs_pending(1, aa));
    prefs_step(1, aa, 1, 1);
    CHECK(!strcmp(prefs_value(1, aa, b, sizeof b), "SMAA 1x") && prefs_pending(1, aa));
    prefs_step(1, aa, 1, 0);
    CHECK(!strcmp(prefs_value(1, aa, b, sizeof b), "FXAA") && !prefs_pending(1, aa));
    for (int k = 0; k < 2; k++) {
        prefs_step(1, toggles[k], 1, 0);
        CHECK(!strcmp(prefs_value(1, toggles[k], b, sizeof b), "Off") && prefs_pending(1, toggles[k]));
        prefs_step(1, toggles[k], 1, 0);   // already at the last choice: stays Off
        CHECK(!strcmp(prefs_value(1, toggles[k], b, sizeof b), "Off") && prefs_pending(1, toggles[k]));
    }
    prefs_step(1, dyn, 1, 0);
    CHECK(!strcmp(prefs_value(1, dyn, b, sizeof b), "On") && prefs_pending(1, dyn));
    CHECK(prefs_pending_count() == 3);
    prefs_discard();
    CHECK(prefs_pending_count() == 0 && !strcmp(prefs_value(1, shadows, b, sizeof b), "On") &&
          !strcmp(prefs_value(1, dyn, b, sizeof b), "Off"));
    // Stage all four (AA SMAA 1x), apply, and check the file
    prefs_step(1, aa, -1, 0);
    for (int k = 0; k < 2; k++) prefs_step(1, toggles[k], 1, 0);
    prefs_step(1, dyn, 1, 0);
    CHECK(prefs_pending_count() == 4);
    CHECK(prefs_apply() == 1);
    CHECK(prefs_pending_count() == 0);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "aa = smaa") && strstr(txt, "shadows = off") && strstr(txt, "bloom = off") &&
          strstr(txt, "dynamic_res = 1") && strstr(txt, "dof = off"));
    free(txt);
    // Restore defaults: AA FXAA, effects On, dynamic resolution Off
    prefs_reset_tab(1);
    CHECK(!strcmp(prefs_value(1, aa, b, sizeof b), "FXAA") &&
          !strcmp(prefs_value(1, shadows, b, sizeof b), "On") &&
          !strcmp(prefs_value(1, bloom, b, sizeof b), "On") &&
          !strcmp(prefs_value(1, dyn, b, sizeof b), "Off"));
    CHECK(prefs_pending_count() == 4 && prefs_apply() == 1);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "aa = fxaa") && strstr(txt, "shadows = on") && strstr(txt, "bloom = on") &&
          strstr(txt, "dynamic_res = 0") && strstr(txt, "dof = off"));
    free(txt);
    // CRAFTED_AA aliases: smaa/on/1 -> SMAA 1x, fxaa -> FXAA, off/0 -> Off; an unknown value falls back to FXAA
    static const struct { const char *alias, *label; int idx; } aa_cases[] = {
        {"smaa", "SMAA 1x", 0}, {"SMAA", "SMAA 1x", 0}, {"SMAA 1x", "SMAA 1x", 0}, {"on", "SMAA 1x", 0},
        {"ON", "SMAA 1x", 0}, {"1", "SMAA 1x", 0},
        {"fxaa", "FXAA", 1}, {"FXAA", "FXAA", 1},
        {"off", "Off", 2}, {"OFF", "Off", 2}, {"0", "Off", 2},
        {"other", "FXAA", 1},
    };
    for (unsigned i = 0; i < sizeof aa_cases / sizeof *aa_cases; i++) {
        char ini[160];
        int len = snprintf(ini, sizeof ini, "# aa alias check\naa = %s\n", aa_cases[i].alias);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(1, aa, &pos, &cnt);
        CHECK(pos == aa_cases[i].idx && cnt == 3 && !strcmp(prefs_value(1, aa, b, sizeof b), aa_cases[i].label));
    }
    // On/off aliases for the new graphics switches
    static const struct { const char *alias, *label; int idx; } onoff_cases[] = {
        {"on", "On", 0}, {"ON", "On", 0}, {"1", "On", 0}, {"true", "On", 0},
        {"off", "Off", 1}, {"OFF", "Off", 1}, {"0", "Off", 1}, {"false", "Off", 1},
    };
    for (unsigned i = 0; i < sizeof onoff_cases / sizeof *onoff_cases; i++) {
        char ini[160];
        int len = snprintf(ini, sizeof ini, "# switch alias check\nshadows = %s\n", onoff_cases[i].alias);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(1, shadows, &pos, &cnt);
        CHECK(pos == onoff_cases[i].idx && cnt == 2 &&
              !strcmp(prefs_value(1, shadows, b, sizeof b), onoff_cases[i].label));
    }
    // ---- CRAFTED_GLYPHS: config helpers (cfg.h), F1 schema row (settings_schema.c), locale and launcher (prefs.c)
    txt = NULL;   // the previous section freed it
    CHECK(CFG_GLYPHS_AUTO == 0 && CFG_GLYPHS_XBOX == 1 && CFG_GLYPHS_DUALSENSE == 2 && CFG_GLYPHS_SWITCH == 3 &&
          CFG_GLYPHS_STEAMDECK == 4 && CFG_GLYPHS_GENERIC == 5);
    CHECK(!strcmp(cfg_default_of("CRAFTED_GLYPHS"), "auto"));
    static const struct { const char *in, *canon; int mode; } glyph_cfg_cases[] = {
        {NULL, "auto", CFG_GLYPHS_AUTO}, {"", "auto", CFG_GLYPHS_AUTO},
        {"auto", "auto", CFG_GLYPHS_AUTO}, {"Auto", "auto", CFG_GLYPHS_AUTO}, {"AUTO", "auto", CFG_GLYPHS_AUTO},
        {"xbox", "xbox", CFG_GLYPHS_XBOX}, {"Xbox", "xbox", CFG_GLYPHS_XBOX}, {"XBOX", "xbox", CFG_GLYPHS_XBOX},
        {"xboxone", "xbox", CFG_GLYPHS_XBOX}, {"XboxOne", "xbox", CFG_GLYPHS_XBOX}, {"XBOXONE", "xbox", CFG_GLYPHS_XBOX},
        {"xinput", "xbox", CFG_GLYPHS_XBOX}, {"XInput", "xbox", CFG_GLYPHS_XBOX},
        {"dualsense", "dualsense", CFG_GLYPHS_DUALSENSE}, {"DualSense", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"DUALSENSE", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"ps", "dualsense", CFG_GLYPHS_DUALSENSE}, {"PS", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"ps4", "dualsense", CFG_GLYPHS_DUALSENSE}, {"PS4", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"ps5", "dualsense", CFG_GLYPHS_DUALSENSE}, {"PS5", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"playstation", "dualsense", CFG_GLYPHS_DUALSENSE}, {"PlayStation", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"PLAYSTATION", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"dualshock", "dualsense", CFG_GLYPHS_DUALSENSE}, {"DualShock", "dualsense", CFG_GLYPHS_DUALSENSE},
        {"switch", "switch", CFG_GLYPHS_SWITCH}, {"Switch", "switch", CFG_GLYPHS_SWITCH},
        {"SWITCH", "switch", CFG_GLYPHS_SWITCH},
        {"nintendo", "switch", CFG_GLYPHS_SWITCH}, {"Nintendo", "switch", CFG_GLYPHS_SWITCH},
        {"pro", "switch", CFG_GLYPHS_SWITCH}, {"Pro", "switch", CFG_GLYPHS_SWITCH}, {"PRO", "switch", CFG_GLYPHS_SWITCH},
        {"steamdeck", "steamdeck", CFG_GLYPHS_STEAMDECK}, {"SteamDeck", "steamdeck", CFG_GLYPHS_STEAMDECK},
        {"STEAMDECK", "steamdeck", CFG_GLYPHS_STEAMDECK},
        {"deck", "steamdeck", CFG_GLYPHS_STEAMDECK}, {"Deck", "steamdeck", CFG_GLYPHS_STEAMDECK},
        {"DECK", "steamdeck", CFG_GLYPHS_STEAMDECK},
        {"valve", "steamdeck", CFG_GLYPHS_STEAMDECK}, {"Valve", "steamdeck", CFG_GLYPHS_STEAMDECK},
        {"generic", "generic", CFG_GLYPHS_GENERIC}, {"Generic", "generic", CFG_GLYPHS_GENERIC},
        {"GENERIC", "generic", CFG_GLYPHS_GENERIC},
        {"none", "generic", CFG_GLYPHS_GENERIC}, {"None", "generic", CFG_GLYPHS_GENERIC},
        {"NONE", "generic", CFG_GLYPHS_GENERIC},
        {"unknown", "auto", CFG_GLYPHS_AUTO}, {"banana", "auto", CFG_GLYPHS_AUTO},
        {"legiongo", "legiongo", CFG_GLYPHS_LEGIONGO}, {"legion", "legiongo", CFG_GLYPHS_LEGIONGO},
        {"legiongo2", "legiongo", CFG_GLYPHS_LEGIONGO}, {"lenovo", "legiongo", CFG_GLYPHS_LEGIONGO},
        {"xbox one", "auto", CFG_GLYPHS_AUTO}, {"123", "auto", CFG_GLYPHS_AUTO},
    };
    for (unsigned i = 0; i < sizeof glyph_cfg_cases / sizeof *glyph_cfg_cases; i++) {
        CHECK(!strcmp(cfg_glyphs_canonical(glyph_cfg_cases[i].in), glyph_cfg_cases[i].canon));
        CHECK(cfg_glyphs_mode(glyph_cfg_cases[i].in) == glyph_cfg_cases[i].mode);
    }
    // The F1 schema row and its seven choices, on the Controls tab, applied with ON_APPLY and no restart
    static const char *const glyph_values[7] = {"auto", "xbox", "dualsense", "switch", "steamdeck", "legiongo", "generic"};
    static const char *const glyph_names[7] = {"Auto", "Xbox", "DualSense", "Switch", "Steam Deck", "Legion Go", "Generic"};
    const Row *glyph_row = NULL;
    int glyph_schema_row = -1;
    for (int k = 0; k < settings_tabs[TAB_CONTROLS].n; k++)
        if (!strcmp(settings_tabs[TAB_CONTROLS].rows[k].key, "CRAFTED_GLYPHS")) {
            glyph_row = &settings_tabs[TAB_CONTROLS].rows[k];
            glyph_schema_row = k;
        }
    CHECK(glyph_row != NULL && glyph_schema_row >= 0 &&
          glyph_row == &settings_tabs[TAB_CONTROLS].rows[glyph_schema_row] && !strcmp(glyph_row->label, prefs_label(3, glyph)));
    CHECK(settings_tabs[TAB_CONTROLS].n <= ROWS_MAX &&
          !strcmp(settings_tabs[TAB_CONTROLS].rows[settings_tabs[TAB_CONTROLS].n - 1].label, "Restore defaults"));
    if (glyph_row) {
        CHECK(!strcmp(glyph_row->label, "Button glyphs") && glyph_row->choices == glyphs_choices && glyph_row->n == 7);
        CHECK(!glyph_row->restart && !glyph_row->apply && !glyph_row->act && glyph_row->bind == 0);
        CHECK(strstr(glyph_row->desc, "Chooses the button icons shown on screen. ") != NULL);
        CHECK(strstr(glyph_row->desc, "Auto follows the connected controller; Switch keeps the original icons. ") != NULL);
        CHECK(strstr(glyph_row->desc, "Takes effect on Apply.") != NULL);
        CHECK(!strstr(glyph_row->desc, "next time you start"));
        for (int k = 0; k < 6; k++)
            CHECK(!strcmp(glyphs_choices[k].value, glyph_values[k]) && !strcmp(glyphs_choices[k].name, glyph_names[k]));
    }
    // Spanish locale (menu_locale.h): the row's label, choices and help; every choice row has help and every label a translation
    test_language = "en-US";
    CHECK(!menu_spanish() && !strcmp(menu_label("Button glyphs"), "Button glyphs") && !strcmp(menu_label("Generic"), "Generic"));
    CHECK(!strcmp(menu_help("CRAFTED_GLYPHS", "fallback"), "fallback"));
    test_language = "es";
    CHECK(menu_spanish() && !strcmp(menu_label("Button glyphs"), "Iconos de botones"));
    CHECK(!strcmp(menu_label("Auto"), "Automático") && !strcmp(menu_label("Xbox"), "Xbox"));
    CHECK(!strcmp(menu_label("DualSense"), "DualSense") && !strcmp(menu_label("Switch"), "Switch"));
    CHECK(!strcmp(menu_label("Steam Deck"), "Steam Deck") && !strcmp(menu_label("Generic"), "Genérico"));
    const char *glyph_es_help = menu_help("CRAFTED_GLYPHS", NULL);
    CHECK(glyph_es_help && strstr(glyph_es_help, "Switch") && strstr(glyph_es_help, "Aplicar"));
    char gbuf[64];
    CHECK(!strcmp(menu_value("Auto", gbuf, sizeof gbuf), "Automático") &&
          !strcmp(menu_value("Generic", gbuf, sizeof gbuf), "Genérico"));
    test_language = "es-419";
    CHECK(menu_spanish() && !strcmp(menu_label("Button glyphs"), "Iconos de botones"));
    for (int t = 0; t < TAB_MAX; t++)
        for (int i = 0; i < settings_tabs[t].n; i++) {
            const Row *r = &settings_tabs[t].rows[i];
            if (r->choices) CHECK(menu_help(r->key, NULL) != NULL);
            if (r->label) CHECK(menu_label(r->label) != r->label || !strcmp(r->label, "VSync"));
        }
    test_language = "en-US";
    // Launcher: default auto, stepping through every choice, apply, persist, alias canonicalization, remove and reset
    prefs_discard();
    char gini[160];
    int glen = snprintf(gini, sizeof gini, "# glyphs check\nshadows = off\n");
    CHECK(!write_file_atomic(p, gini, (size_t)glen));
    prefs_load();
    pos = -1, cnt = 0;
    prefs_position(3, glyph, &pos, &cnt);
    CHECK(pos == 0 && cnt == 7 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && !prefs_pending(3, glyph));
    char gh[600];
    const char *ghelp = prefs_help(3, glyph, gh, sizeof gh);
    CHECK(strstr(ghelp, "Chooses the button icons shown on screen.") &&
          strstr(ghelp, "Switch keeps the original icons.") && !strstr(ghelp, "Takes effect on Apply."));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Xbox") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "DualSense") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Switch") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Steam Deck") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Legion Go") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);   // already at the last choice: stays Generic
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 1);   // wrap to Auto, the value in use: nothing pending
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && !prefs_pending(3, glyph));
    prefs_step(3, glyph, -1, 1);  // wrap back to Generic
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, -1, 0);   // Generic -> Legion Go
    prefs_step(3, glyph, -1, 0);   // Legion Go -> Steam Deck
    prefs_step(3, glyph, -1, 0);
    prefs_step(3, glyph, -1, 0);
    prefs_step(3, glyph, -1, 0);
    prefs_step(3, glyph, -1, 0);
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && !prefs_pending(3, glyph));
    for (int k = 0; k < 3; k++) prefs_step(3, glyph, 1, 0);   // Auto -> Switch
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Switch") && prefs_pending(3, glyph) && prefs_pending_count() == 1);
    CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
    free(txt);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "glyphs = switch") && strstr(txt, "# glyphs check") && strstr(txt, "shadows = off"));
    free(txt);
    txt = NULL;
    prefs_load();   // persists across a fresh load
    prefs_position(3, glyph, &pos, &cnt);
    CHECK(pos == 3 && cnt == 7 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Switch") && !prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);   // Switch -> Steam Deck
    prefs_step(3, glyph, 1, 0);   // -> Legion Go
    prefs_step(3, glyph, 1, 0);   // -> Generic
    CHECK(prefs_pending(3, glyph) && prefs_pending_count() == 1 && prefs_apply() == 1 && prefs_pending_count() == 0);
    txt = read_file(p, NULL);
    CHECK(txt && strstr(txt, "glyphs = generic") && !strstr(txt, "switch"));
    free(txt);
    txt = NULL;
    // Removing the line from settings.ini, or leaving it empty or unknown, shows Auto again
    static const struct { const char *lines, *label; int idx; } glyph_ini_cases[] = {
        {"shadows = off\n", "Auto", 0},
        {"glyphs =\n", "Auto", 0},
        {"glyphs = AUTO\n", "Auto", 0},
        {"glyphs = banana\n", "Auto", 0},
        {"glyphs = auto\n", "Auto", 0},
        {"glyphs = xbox\n", "Xbox", 1}, {"glyphs = XboxOne\n", "Xbox", 1}, {"glyphs = XINPUT\n", "Xbox", 1},
        {"glyphs = dualsense\n", "DualSense", 2}, {"glyphs = PS4\n", "DualSense", 2}, {"glyphs = ps5\n", "DualSense", 2},
        {"glyphs = PlayStation\n", "DualSense", 2}, {"glyphs = DualShock\n", "DualSense", 2},
        {"glyphs = switch\n", "Switch", 3}, {"glyphs = NINTENDO\n", "Switch", 3}, {"glyphs = pro\n", "Switch", 3},
        {"glyphs = steamdeck\n", "Steam Deck", 4}, {"glyphs = deck\n", "Steam Deck", 4},
        {"glyphs = VALVE\n", "Steam Deck", 4}, {"glyphs = legiongo\n", "Legion Go", 5},
        {"glyphs = legion\n", "Legion Go", 5}, {"glyphs = lenovo\n", "Legion Go", 5},
        {"glyphs = generic\n", "Generic", 6}, {"glyphs = NONE\n", "Generic", 6},
    };
    for (unsigned i = 0; i < sizeof glyph_ini_cases / sizeof *glyph_ini_cases; i++) {
        char ini[160];
        int len = snprintf(ini, sizeof ini, "# glyph alias check\n%s", glyph_ini_cases[i].lines);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(3, glyph, &pos, &cnt);
        CHECK(pos == glyph_ini_cases[i].idx && cnt == 7 && !prefs_pending(3, glyph) &&
              !strcmp(prefs_value(3, glyph, b, sizeof b), glyph_ini_cases[i].label));
    }
    // An alias shows its canonical choice, stepping back to it clears the change, and Apply writes the canonical value
    {
        const char *ini = "# alias apply\nshadows = off\nglyphs = PS5\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(3, glyph, &pos, &cnt);
        CHECK(pos == 2 && cnt == 7 && !strcmp(prefs_value(3, glyph, b, sizeof b), "DualSense") && !prefs_pending(3, glyph));
        prefs_step(3, glyph, -1, 0);
        CHECK(prefs_pending(3, glyph) && !strcmp(prefs_value(3, glyph, b, sizeof b), "Xbox"));
        prefs_step(3, glyph, 1, 0);
        CHECK(!prefs_pending(3, glyph) && !strcmp(prefs_value(3, glyph, b, sizeof b), "DualSense"));
        prefs_step(3, glyph, 1, 0);
        CHECK(prefs_pending(3, glyph) && !strcmp(prefs_value(3, glyph, b, sizeof b), "Switch"));
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "glyphs = switch") && !strstr(txt, "PS5") && strstr(txt, "# alias apply") &&
              strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
    }
    // Discard drops a pending glyph change
    prefs_step(3, glyph, -1, 0);   // Switch -> DualSense
    CHECK(prefs_pending(3, glyph) && !strcmp(prefs_value(3, glyph, b, sizeof b), "DualSense"));
    prefs_discard();
    CHECK(!prefs_pending(3, glyph) && prefs_pending_count() == 0 &&
          !strcmp(prefs_value(3, glyph, b, sizeof b), "Switch"));
    // Restore defaults stages Auto and Apply writes it; resetting again when already Auto stages nothing
    {
        const char *ini = "# reset check\nglyphs = generic\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(3, glyph, &pos, &cnt);
        CHECK(pos == 6 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Generic"));
        prefs_step(3, glyph, -1, 0);   // Generic -> Steam Deck
        CHECK(prefs_pending(3, glyph));
        prefs_reset_tab(3);
        CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && prefs_pending(3, glyph) && prefs_pending_count() == 1);
        CHECK(prefs_apply() == 1 && !prefs_pending(3, glyph) && prefs_pending_count() == 0);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "glyphs = auto") && strstr(txt, "# reset check"));
        free(txt);
        txt = NULL;
        prefs_reset_tab(3);
        CHECK(!prefs_pending(3, glyph) && prefs_pending_count() == 0);
    }
    // ---- CRAFTED_SCENE_SCALE up to 200%: parsing and clamping helpers (cfg.h), schema row and launcher behavior
    CHECK(!strcmp(cfg_default_of("CRAFTED_SCENE_SCALE"), "100"));
    CHECK(CFG_SCENE_SCALE_MIN == 50 && CFG_SCENE_SCALE_MAX == 200);
    static const struct { const char *in; int out; } scale_cases[] = {
        {NULL, 100}, {"", 100}, {"abc", 100}, {"abc%", 100}, {"12x", 100}, {"%", 100},
        {"50", 50}, {"50%", 50}, {" 75 ", 75}, {"100", 100}, {"125", 125}, {"150", 150}, {"175", 175},
        {"200", 200}, {"200%", 200}, {"+200", 200}, {"0", 50}, {"20", 50}, {"49", 50}, {"-10", 50},
        {"201", 200}, {"250", 200}, {"999", 200},
    };
    for (unsigned i = 0; i < sizeof scale_cases / sizeof *scale_cases; i++)
        CHECK(cfg_scene_scale_parse(scale_cases[i].in) == scale_cases[i].out);
    CHECK(cfg_scene_scale_clamp(20) == 50 && cfg_scene_scale_clamp(75) == 75 &&
          cfg_scene_scale_clamp(200) == 200 && cfg_scene_scale_clamp(300) == 200);
    // The schema rows: preset selector first on Graphics (15 rows fit ROWS_MAX), scene scale steps up to 200%
    const Row *scale_row = NULL, *preset_row = NULL;
    int scale_schema = -1, preset_schema = -1;
    for (int k = 0; k < settings_tabs[TAB_GRAPHICS].n; k++) {
        const Row *r = &settings_tabs[TAB_GRAPHICS].rows[k];
        if (!strcmp(r->key, "CRAFTED_SCENE_SCALE")) scale_row = r, scale_schema = k;
        if (!strcmp(r->key, "CRAFTED_PRESET")) preset_row = r, preset_schema = k;
    }
    CHECK(scale_row && scale_schema >= 0 && preset_row && preset_schema >= 0);
    CHECK(settings_tabs[TAB_GRAPHICS].n <= ROWS_MAX && ROWS_MAX >= 14);
    CHECK(preset_schema == 0 && !preset_row->restart && !preset_row->apply && !preset_row->act &&
          preset_row->bind == 0 && preset_row->choices == preset_choices && preset_row->n == 5);
    CHECK(!strcmp(preset_row->label, "Graphics preset") && strstr(preset_row->desc, "Takes effect on Apply.") &&
          strstr(preset_row->desc, "Custom"));
    static const char *const preset_values[5] = {"low", "balanced", "high", "ultra", "steamdeck"};
    static const char *const preset_names[5] = {"Low", "Balanced", "High", "Ultra", "Steam Deck"};
    for (int k = 0; k < 5; k++)
        CHECK(!strcmp(preset_choices[k].value, preset_values[k]) && !strcmp(preset_choices[k].name, preset_names[k]));
    CHECK(scale_row->choices == scene_choices && scale_row->n == 13);
    CHECK(!strcmp(scene_choices[0].value, "50") && !strcmp(scene_choices[scale_row->n - 1].value, "200") &&
          !strcmp(scene_choices[scale_row->n - 1].name, "200%"));
    int seen_scale[201] = {0};
    for (int k = 0; k < scale_row->n; k++) {
        int v = atoi(scene_choices[k].value);
        CHECK(v >= 50 && v <= 200 && !seen_scale[v]);
        if (v >= 0 && v <= 200) seen_scale[v] = 1;
    }
    CHECK(seen_scale[50] && seen_scale[75] && seen_scale[100] && seen_scale[125] && seen_scale[150] &&
          seen_scale[175] && seen_scale[200]);
    // ---- GPU tier and handheld presets: cfg_defaults.h table and helpers
    CHECK(CFG_PRESET_COUNT == 5 && CFG_PRESET_STEAMDECK == 4 && !strcmp(cfg_presets[0].name, "low") &&
          !strcmp(cfg_presets[1].name, "balanced") && !strcmp(cfg_presets[2].name, "high") &&
          !strcmp(cfg_presets[3].name, "ultra") && !strcmp(cfg_presets[4].name, "steamdeck"));
    CHECK(!strcmp(cfg_presets[0].scene_scale, "75") && !strcmp(cfg_presets[0].upscaler, "fsr") &&
          !strcmp(cfg_presets[0].aa, "off") && !strcmp(cfg_presets[0].dof, "off") &&
          !strcmp(cfg_presets[0].shadows, "off") && !strcmp(cfg_presets[0].bloom, "off") &&
          !strcmp(cfg_presets[0].dynamic_res, "1"));
    CHECK(!strcmp(cfg_presets[1].scene_scale, "100") && !strcmp(cfg_presets[1].upscaler, "fsr") &&
          !strcmp(cfg_presets[1].aa, "fxaa") && !strcmp(cfg_presets[1].dof, "off") &&
          !strcmp(cfg_presets[1].shadows, "on") && !strcmp(cfg_presets[1].bloom, "on") &&
          !strcmp(cfg_presets[1].dynamic_res, "0"));
    CHECK(!strcmp(cfg_presets[2].scene_scale, "125") && !strcmp(cfg_presets[2].upscaler, "fsr3") &&
          !strcmp(cfg_presets[2].aa, "smaa") && !strcmp(cfg_presets[2].dof, "full") &&
          !strcmp(cfg_presets[2].shadows, "on") && !strcmp(cfg_presets[2].bloom, "on") &&
          !strcmp(cfg_presets[2].dynamic_res, "0"));
    CHECK(!strcmp(cfg_presets[3].scene_scale, "150") && !strcmp(cfg_presets[3].upscaler, "fsr3") &&
          !strcmp(cfg_presets[3].aa, "smaa") && !strcmp(cfg_presets[3].dof, "full") &&
          !strcmp(cfg_presets[3].shadows, "on") && !strcmp(cfg_presets[3].bloom, "on") &&
          !strcmp(cfg_presets[3].dynamic_res, "0"));
    // Steam Deck handheld preset: 80% scene scale, FSR 1, FXAA, no depth of field, shadows and bloom on, fixed resolution
    CHECK(!strcmp(cfg_presets[4].scene_scale, "80") && !strcmp(cfg_presets[4].upscaler, "fsr") &&
          !strcmp(cfg_presets[4].aa, "fxaa") && !strcmp(cfg_presets[4].dof, "off") &&
          !strcmp(cfg_presets[4].shadows, "on") && !strcmp(cfg_presets[4].bloom, "on") &&
          !strcmp(cfg_presets[4].dynamic_res, "0"));
    CHECK(cfg_preset_match(cfg_default_of("CRAFTED_SCENE_SCALE"), cfg_default_of("CRAFTED_UPSCALER"),
                           cfg_default_of("CRAFTED_AA"), cfg_default_of("CRAFTED_DOF"),
                           cfg_default_of("CRAFTED_SHADOWS"), cfg_default_of("CRAFTED_BLOOM"),
                           cfg_default_of("CRAFTED_DYNAMIC_RES")) == 1);
    CHECK(cfg_preset_find("LOW") == 0 && cfg_preset_find("balanced") == 1 && cfg_preset_find("High") == 2 &&
          cfg_preset_find("ultra") == 3 && cfg_preset_find("steamdeck") == 4 && cfg_preset_find("SteamDeck") == 4 &&
          cfg_preset_find("custom") == -1 && cfg_preset_find("banana") == -1 && cfg_preset_find(NULL) == -1);
    for (int k = 0; k < CFG_PRESET_COUNT; k++) {
        const CfgPreset *pr = &cfg_presets[k];
        CHECK(cfg_preset_match(pr->scene_scale, pr->upscaler, pr->aa, pr->dof, pr->shadows, pr->bloom,
                               pr->dynamic_res) == k);
    }
    CHECK(cfg_preset_match("100", "FSR", "FXAA", "OFF", "ON", "ON", "0") == 1);
    CHECK(cfg_preset_match("150%", "fsr3", "SMAA 1x", "on", "1", "true", "false") == 3);
    CHECK(cfg_preset_match("75", "", "0", "off", "0", "off", "on") == 0);
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "off", "on", "on", "0") == 4);
    CHECK(cfg_preset_match("80%", "FSR", "FXAA", "OFF", "ON", "true", "false") == 4);
    CHECK(cfg_preset_match("80", "", "fxaa", "off", "on", "on", "0") == 4);
    CHECK(cfg_preset_match("100", "fsr", "fxaa", "full", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("99", "fsr", "fxaa", "off", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("75", "fsr", "off", "off", "off", "off", "0") == -1);
    // Steam Deck stays distinct from Balanced and Low, and none of its values can be confused with another preset
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "off", "on", "on", "1") == -1);
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "off", "off", "on", "0") == -1);
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "off", "on", "off", "0") == -1);
    CHECK(cfg_preset_match("80", "fsr", "off", "off", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("80", "fsr3", "fxaa", "off", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "full", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("75", "fsr", "fxaa", "off", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("80", "fsr", "fxaa", "off", "on", "on", "") == 4);   // empty dynamic_res = off
#ifdef __linux__
    // Steam Deck auto-detection defaults (cfg_defaults.h cfg_deck_defaults) match the Steam Deck preset
    {
        static const char *const deck_keys[7] = {"CRAFTED_SCENE_SCALE", "CRAFTED_UPSCALER", "CRAFTED_AA",
                                                 "CRAFTED_DOF", "CRAFTED_SHADOWS", "CRAFTED_BLOOM",
                                                 "CRAFTED_DYNAMIC_RES"};
        const CfgPreset *sd = &cfg_presets[CFG_PRESET_STEAMDECK];
        const char *want[7] = {sd->scene_scale, sd->upscaler, sd->aa, sd->dof, sd->shadows, sd->bloom, sd->dynamic_res};
        CHECK(!strcmp(cfg_deck_defaults[0].name, "CRAFTED_WINDOW_SIZE") &&
              !strcmp(cfg_deck_defaults[0].def, "1280x800") &&
              !strcmp(cfg_deck_defaults[2].name, "CRAFTED_OPERATION_MODE") &&
              !strcmp(cfg_deck_defaults[2].def, "handheld"));
        for (int k = 0; k < 7; k++) {
            const char *got = NULL;
            for (unsigned i = 0; i < sizeof cfg_deck_defaults / sizeof *cfg_deck_defaults; i++)
                if (!strcmp(cfg_deck_defaults[i].name, deck_keys[k])) got = cfg_deck_defaults[i].def;
            CHECK(got && !strcmp(got, want[k]));
        }
    }
#endif
    // Spanish strings for the preset row, the Steam Deck preset and Custom
    test_language = "es";
    CHECK(!strcmp(menu_label("Graphics preset"), "Preajuste gráfico"));
    CHECK(!strcmp(menu_label("Low"), "Baja") && !strcmp(menu_label("Balanced"), "Equilibrado") &&
          !strcmp(menu_label("High"), "Alto") && !strcmp(menu_label("Ultra"), "Ultra") &&
          !strcmp(menu_label("Steam Deck"), "Steam Deck") &&
          !strcmp(menu_label("Custom"), "Personalizado"));
    const char *preset_es = menu_help("CRAFTED_PRESET", NULL);
    CHECK(preset_es && strstr(preset_es, "Personalizado") && strstr(preset_es, "Aplicar"));
    const char *scale_es = menu_help("CRAFTED_SCENE_SCALE", NULL);
    CHECK(scale_es && strstr(scale_es, "200%"));
    char cbuf[64];
    CHECK(!strcmp(menu_value("Custom", cbuf, sizeof cbuf), "Personalizado") &&
          !strcmp(menu_value("Custom (130%)", cbuf, sizeof cbuf), "Personalizado (130%)") &&
          !strcmp(menu_value("Balanced", cbuf, sizeof cbuf), "Equilibrado") &&
          !strcmp(menu_value("Steam Deck", cbuf, sizeof cbuf), "Steam Deck"));
    // Runtime locale entry for the Steam Deck preset label: EN/ES parity and no forbidden punctuation
    const LocaleEntry *c_sd = locale_find_key("choice.steamdeck");
    CHECK(c_sd && !strcmp(c_sd->en, "Steam Deck") && !strcmp(c_sd->es, "Steam Deck"));
    CHECK(c_sd && !strstr(c_sd->en, " - ") && !strstr(c_sd->es, " - ") &&
          !strstr(c_sd->en, "\xE2\x80\x94") && !strstr(c_sd->es, "\xE2\x80\x94") &&
          !strstr(c_sd->en, "\xE2\x80\x93") && !strstr(c_sd->es, "\xE2\x80\x93") &&
          !strstr(c_sd->en, "\xC2\xB7") && !strstr(c_sd->es, "\xC2\xB7"));
    test_language = "en-US";
    // ---- Launcher 3D render scale: 50..200 read, clamp, custom display, step, wrap and Apply
    prefs_discard();
    int scale = find(1, "3D render scale");
    int preset = find(1, "Graphics preset");
    int dof_row = find(1, "Depth of field"), aa_row = find(1, "Anti-aliasing");
    int sh_row = find(1, "Shadows"), bl_row = find(1, "Bloom"), dyn_row = find(1, "Dynamic resolution");
    CHECK(scale >= 0 && preset >= 0 && up >= 0 && dof_row >= 0 && aa_row >= 0 && sh_row >= 0 && bl_row >= 0 &&
          dyn_row >= 0);
    static const struct { const char *ini; const char *shown; int idx; } scale_ini_cases[] = {
        {"# scale\nscene_scale = 50\n", "50%", 0},
        {"# scale\nscene_scale = 75\n", "75%", 3},
        {"# scale\nscene_scale = 100\n", "100%", 6},
        {"# scale\nscene_scale = 125\n", "125%", 9},
        {"# scale\nscene_scale = 150%\n", "150%", 10},
        {"# scale\nscene_scale = 175\n", "175%", 11},
        {"# scale\nscene_scale = 200\n", "200%", 12},
        {"# scale\nscene_scale = 250\n", "200%", 12},     // clamped high
        {"# scale\nscene_scale = 201\n", "200%", 12},     // clamped high
        {"# scale\nscene_scale = 20\n", "50%", 0},        // clamped low
        {"# scale\nscene_scale = banana\n", "100%", 6},   // invalid -> default
        {"# scale\nscene_scale = 130\n", "Custom (130%)", -1},   // between ticks
    };
    for (unsigned i = 0; i < sizeof scale_ini_cases / sizeof *scale_ini_cases; i++) {
        CHECK(!write_file_atomic(p, scale_ini_cases[i].ini, strlen(scale_ini_cases[i].ini)));
        prefs_load();
        prefs_position(1, scale, &pos, &cnt);
        CHECK(pos == scale_ini_cases[i].idx && cnt == 13 && !prefs_pending(1, scale) &&
              !strcmp(prefs_value(1, scale, b, sizeof b), scale_ini_cases[i].shown));
    }
    {
        const char *ini = "# scale step\nscene_scale = 130\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_step(1, scale, 1, 0);
        CHECK(!strcmp(prefs_value(1, scale, b, sizeof b), "150%") && prefs_pending(1, scale));
        prefs_discard();
        prefs_step(1, scale, -1, 0);
        CHECK(!strcmp(prefs_value(1, scale, b, sizeof b), "125%") && prefs_pending(1, scale));
        prefs_discard();
        CHECK(!prefs_pending(1, scale) && !strcmp(prefs_value(1, scale, b, sizeof b), "Custom (130%)"));
    }
    {
        const char *ini = "# scale max\nscene_scale = 225\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, scale, &pos, &cnt);
        CHECK(pos == 12 && cnt == 13 && !strcmp(prefs_value(1, scale, b, sizeof b), "200%"));
        prefs_step(1, scale, 1, 0);   // already at the last choice: stays 200%, nothing pending
        CHECK(!prefs_pending(1, scale) && !strcmp(prefs_value(1, scale, b, sizeof b), "200%"));
        prefs_step(1, scale, 1, 1);   // wrap to 50%
        CHECK(prefs_pending(1, scale) && !strcmp(prefs_value(1, scale, b, sizeof b), "50%"));
        CHECK(prefs_apply() == 1 && !prefs_pending(1, scale));
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 50") && strstr(txt, "# scale max"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, scale, &pos, &cnt);
        CHECK(pos == 0 && cnt == 13 && !strcmp(prefs_value(1, scale, b, sizeof b), "50%"));
        prefs_step(1, scale, -1, 1);  // wrap from 50% back to 200%
        CHECK(prefs_pending(1, scale) && !strcmp(prefs_value(1, scale, b, sizeof b), "200%"));
        CHECK(prefs_apply() == 1 && !prefs_pending(1, scale));
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 200") && strstr(txt, "# scale max"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, scale, &pos, &cnt);
        CHECK(pos == 12 && cnt == 13 && !strcmp(prefs_value(1, scale, b, sizeof b), "200%"));
    }
    {
        const char *ini = "# scale to 200\nscene_scale = 100\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        for (int k = 0; k < 6; k++) prefs_step(1, scale, 1, 0);   // 100 -> 110 -> 120 -> 125 -> 150 -> 175 -> 200
        CHECK(!strcmp(prefs_value(1, scale, b, sizeof b), "200%") && prefs_pending(1, scale));
        // staging a manual scale change flips the preset row to Custom
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 200") && !strstr(txt, "preset"));
        free(txt);
        txt = NULL;
    }
    // ---- Launcher GPU tier and handheld presets: Custom on a manual mix, every preset stages its seven settings and persists
    CHECK(CFG_PRESET_COUNT == 5);
    {
        const char *ini = "# presets check\nscene_scale = 100\nupscaler = fsr\naa = fxaa\ndof = off\n"
                          "shadows = off\nbloom = off\ndynamic_res = 0\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && cnt == 5 && !prefs_pending(1, preset) &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
        char ph[600];
        const char *phelp = prefs_help(1, preset, ph, sizeof ph);
        CHECK(strstr(phelp, "Sets the 3D render scale") && !strstr(phelp, "Takes effect on Apply."));
        // Custom steps backward to the last preset, Steam Deck, and discarding keeps the manual mix untouched
        prefs_step(1, preset, -1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck") &&
              !strcmp(prefs_value(1, scale, b, sizeof b), "80%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "FXAA") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Off") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "On") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "On") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "Off"));
        prefs_discard();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && cnt == 5 && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 100") && strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        // Custom steps forward to the first preset, Low
        prefs_step(1, preset, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Low") && !prefs_pending(1, preset));
        CHECK(!strcmp(prefs_value(1, scale, b, sizeof b), "75%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "Off") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Off"));
        CHECK(!strcmp(prefs_value(1, sh_row, b + 64, 32), "Off") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "Off") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "On"));
        CHECK(prefs_pending_count() == 3 && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 75") && strstr(txt, "aa = off") &&
              strstr(txt, "dynamic_res = 1") && strstr(txt, "upscaler = fsr") && strstr(txt, "dof = off") &&
              strstr(txt, "shadows = off") && strstr(txt, "bloom = off") && strstr(txt, "# presets check"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 0 && !prefs_pending(1, preset) && prefs_pending_count() == 0);
        // Low -> Balanced (the defaults): all seven values apply and persist
        prefs_step(1, preset, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Balanced") &&
              !strcmp(prefs_value(1, scale, b, sizeof b), "100%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "FXAA") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Off") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "On") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "On") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "Off"));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 100") && strstr(txt, "upscaler = fsr") &&
              strstr(txt, "aa = fxaa") && strstr(txt, "dof = off") && strstr(txt, "shadows = on") &&
              strstr(txt, "bloom = on") && strstr(txt, "dynamic_res = 0"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 1 && !prefs_pending(1, preset) && prefs_pending_count() == 0);
        // Balanced -> High
        prefs_step(1, preset, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "High") &&
              !strcmp(prefs_value(1, scale, b, sizeof b), "125%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 3.1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "SMAA 1x") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Full") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "On") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "On") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "Off"));
        CHECK(prefs_pending_count() == 4 && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 125") && strstr(txt, "upscaler = fsr3") &&
              strstr(txt, "aa = smaa") && strstr(txt, "dof = full") && strstr(txt, "shadows = on") &&
              strstr(txt, "bloom = on") && strstr(txt, "dynamic_res = 0"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 2 && !prefs_pending(1, preset) && prefs_pending_count() == 0);
        // High -> Ultra
        prefs_step(1, preset, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Ultra") &&
              !strcmp(prefs_value(1, scale, b, sizeof b), "150%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 3.1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "SMAA 1x") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Full") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "On") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "On") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "Off"));
        CHECK(prefs_pending_count() == 1 && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 150") && strstr(txt, "upscaler = fsr3") &&
              strstr(txt, "aa = smaa") && strstr(txt, "dof = full") && strstr(txt, "shadows = on") &&
              strstr(txt, "bloom = on") && strstr(txt, "dynamic_res = 0"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 3 && cnt == 5 && !prefs_pending(1, preset) && prefs_pending_count() == 0);
        // Ultra -> Steam Deck: the handheld preset stages its own seven values and persists
        prefs_step(1, preset, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck") &&
              !strcmp(prefs_value(1, scale, b, sizeof b), "80%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "FSR 1") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "FXAA") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Off") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "On") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "On") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "Off"));
        CHECK(prefs_pending(1, scale) && prefs_pending(1, up) && prefs_pending(1, aa_row) &&
              prefs_pending(1, dof_row) && !prefs_pending(1, sh_row) && !prefs_pending(1, bl_row) &&
              !prefs_pending(1, dyn_row) && prefs_pending_count() == 4 && !prefs_pending(1, preset));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 80") && strstr(txt, "upscaler = fsr") &&
              strstr(txt, "aa = fxaa") && strstr(txt, "dof = off") && strstr(txt, "shadows = on") &&
              strstr(txt, "bloom = on") && strstr(txt, "dynamic_res = 0") && !strstr(txt, "fsr3") &&
              !strstr(txt, "smaa") && !strstr(txt, "preset ="));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 4 && cnt == 5 && !prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck"));
        // Steam Deck at the end: stepping forward without wrap stays; with wrap goes to Low
        prefs_step(1, preset, 1, 0);
        CHECK(!prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck"));
        prefs_step(1, preset, 1, 1);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Low") && prefs_pending_count() > 0);
        prefs_discard();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 4 && prefs_pending_count() == 0);
        // Changing any one dependent setting by hand flips the shown preset to Custom; discard restores Steam Deck
        const int flip_rows[7] = {scale, up, aa_row, dof_row, sh_row, bl_row, dyn_row};
        const int flip_dirs[7] = {1, 1, 1, 1, 1, 1, 1};   // 80 -> 90 for scale: no preset uses 90
        for (int k = 0; k < 7; k++) {
            prefs_step(1, flip_rows[k], flip_dirs[k], 0);
            CHECK(prefs_pending(1, flip_rows[k]) && prefs_pending_count() == 1);
            prefs_position(1, preset, &pos, &cnt);
            CHECK(pos == -1 && !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
            prefs_discard();
            prefs_position(1, preset, &pos, &cnt);
            CHECK(pos == 4 && prefs_pending_count() == 0 && !strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck"));
        }
        // 80 -> 90 -> 100 on the scale is exactly Balanced: the selector follows the values between presets too
        prefs_step(1, scale, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Custom") && prefs_pending(1, scale));
        prefs_step(1, scale, 1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Balanced") && prefs_pending(1, scale));
        prefs_discard();
        // A manual edit applied on its own persists as Custom and never writes a preset key
        prefs_step(1, scale, 1, 0);    // 80 -> 90: between presets
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Custom") && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 90") && strstr(txt, "upscaler = fsr") &&
              strstr(txt, "aa = fxaa") && strstr(txt, "dof = off") && !strstr(txt, "preset ="));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && !strcmp(prefs_value(1, preset, b, sizeof b), "Custom") && prefs_pending_count() == 0);
    }
    // Loading a manual mix (no preset line) never overwrites it; Restore defaults stages Balanced
    {
        const char *ini = "# manual mix\nscene_scale = 200\nupscaler = dlss\naa = off\ndof = native\n"
                          "shadows = off\nbloom = off\ndynamic_res = 1\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && !prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
        CHECK(!strcmp(prefs_value(1, scale, b, sizeof b), "200%") &&
              !strcmp(prefs_value(1, up, b + 64, 64), "DLSS") &&
              !strcmp(prefs_value(1, aa_row, b + 96, 32), "Off") &&
              !strcmp(prefs_value(1, dof_row, b + 32, 32), "Native") &&
              !strcmp(prefs_value(1, sh_row, b + 64, 32), "Off") &&
              !strcmp(prefs_value(1, bl_row, b + 96, 32), "Off") &&
              !strcmp(prefs_value(1, dyn_row, b, sizeof b), "On"));
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 200") && strstr(txt, "upscaler = dlss") &&
              strstr(txt, "aa = off") && strstr(txt, "dof = native") && strstr(txt, "shadows = off") &&
              strstr(txt, "bloom = off") && strstr(txt, "dynamic_res = 1") && !strstr(txt, "preset"));
        free(txt);
        txt = NULL;
        // Restore defaults: the seven dependent rows stage the defaults, which match Balanced; the preset row itself
        // carries no pending change
        prefs_reset_tab(1);
        CHECK(!prefs_pending(1, preset) && prefs_pending_count() > 0);
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 1 && !strcmp(prefs_value(1, preset, b, sizeof b), "Balanced"));
        prefs_discard();
        CHECK(prefs_pending_count() == 0);
        // Fresh defaults (no lines) show Balanced with nothing to apply
        const char *empty = "# defaults\n";
        CHECK(!write_file_atomic(p, empty, strlen(empty)));
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 1 && cnt == 5 && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Balanced"));
    }
    // A profile written with the Steam Deck preset's values loads as Steam Deck without pending changes
    {
        const char *ini = "# deck profile\nscene_scale = 80\nupscaler = fsr\naa = fxaa\ndof = off\n"
                          "shadows = on\nbloom = on\ndynamic_res = 0\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 4 && cnt == 5 && !prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck"));
        // Staging the preset again from its own values leaves nothing to apply
        prefs_step(1, preset, 0, 0);
        CHECK(!prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Steam Deck"));
        // The same Steam Deck profile in Spanish: value, row label and stepping around the preset
        g_ui_test_langid = 0x0C0A;
        g_ui_lang = UI_LANG_ES;
        int preset_es = find(1, "Preajuste gráfico");
        int scale_es = find(1, "Escala 3D");
        CHECK(preset_es >= 0 && scale_es >= 0 &&
              !strcmp(prefs_value(1, preset_es, b, sizeof b), "Steam Deck") &&
              !strcmp(prefs_value(1, scale_es, b + 64, 64), "80%") && !prefs_pending(1, preset_es));
        prefs_step(1, preset_es, -1, 0);   // Steam Deck -> Ultra
        CHECK(!strcmp(prefs_value(1, preset_es, b, sizeof b), "Ultra") &&
              !strcmp(prefs_value(1, preset_es, b + 64, 64), "Ultra"));
        prefs_step(1, preset_es, 1, 0);    // Ultra -> Steam Deck
        CHECK(!strcmp(prefs_value(1, preset_es, b + 64, 64), "Steam Deck"));
        prefs_discard();
        CHECK(!prefs_pending(1, preset_es) && prefs_pending_count() == 0);
        g_ui_test_langid = 0x0409;
        g_ui_lang = UI_LANG_EN;
        CHECK(!strcmp(ui_label("Steam Deck"), "Steam Deck"));
    }
    // ---- Launcher interface language: six-language string table parity, language sync and CRAFTED_UI_LANG
    g_ui_test_langid = 0x0409;
    g_ui_lang = UI_LANG_EN;
    static const char *const ui_lang_codes[UI_LANG_COUNT] = {"en", "es", "fr", "de", "it", "pt-br"};
    static const char *const ui_lang_tab0[UI_LANG_COUNT] = {"Display", "Pantalla", "Affichage", "Anzeige", "Schermo",
                                                            "Tela"};
    static const char *const ui_lang_uirow[UI_LANG_COUNT] = {
        "Interface language", "Idioma de la interfaz", "Langue de l'interface", "Oberflächensprache",
        "Lingua dell'interfaccia", "Idioma da interface"};
    static const char *const ui_lang_sel[7] = {"Auto", "English", "Español", "Français", "Deutsch", "Italiano",
                                               "Português (BR)"};
    CHECK(UI_LANG_COUNT == 6 && UI_LANG_EN == 0 && UI_LANG_ES == 1 && UI_LANG_FR == 2 && UI_LANG_DE == 3 &&
          UI_LANG_IT == 4 && UI_LANG_PT_BR == 5);
    int ui_bad_key = 0, ui_empty = 0, ui_forbidden = 0, ui_fmt_bad = 0;
    int ui_missing[UI_LANG_COUNT] = {0}, ui_translated[UI_LANG_COUNT] = {0};
    for (int i = 0; i < UI_KEY_COUNT; i++) {
        const char *k = ui_key_name((UiKey)i);
        if (!k || !*k) ui_bad_key++;
        for (int j = i + 1; j < UI_KEY_COUNT; j++)
            if (k && ui_key_name((UiKey)j) && !strcmp(k, ui_key_name((UiKey)j))) ui_bad_key++;
        const char *en = ui_en_text((UiKey)i);
        if (!en || !*en) ui_empty++;
        char fe[256];
        fmt_specs(en ? en : "", fe, sizeof fe);
        for (int l = 0; l < UI_LANG_COUNT; l++) {
            const char *s = ui_lang_text(l, (UiKey)i);
            if (!s || !*s) {
                ui_missing[l]++;
                continue;
            }
            const char *all[2] = {k, s};
            for (int a = 0; a < 2; a++)
                if (all[a] && (strstr(all[a], "\xE2\x80\x94") || strstr(all[a], "\xE2\x80\x93") ||
                               strstr(all[a], " - ") || strstr(all[a], "\xC2\xB7")))
                    ui_forbidden++;
            char fl[256];
            fmt_specs(s, fl, sizeof fl);
            if (strcmp(fe, fl)) {
                printf("format mismatch %s [%s]: %s vs %s\n", k ? k : "?", ui_lang_codes[l], fe, fl);
                ui_fmt_bad++;
            }
            if (strcmp(ui_lookup(l, (UiKey)i), s) != 0) ui_missing[l]++;
            if (l != UI_LANG_EN && strcmp(s, en ? en : "") != 0) ui_translated[l]++;
        }
    }
    printf("locale table: %d keys, 6 languages, key / empty / forbidden / format errors: %d / %d / %d / %d\n",
           UI_KEY_COUNT, ui_bad_key, ui_empty, ui_forbidden, ui_fmt_bad);
    printf("locale translations differing from English: en %d, es %d, fr %d, de %d, it %d, pt-br %d\n",
           ui_translated[0], ui_translated[1], ui_translated[2], ui_translated[3], ui_translated[4],
           ui_translated[5]);
    CHECK(ui_bad_key == 0 && ui_empty == 0 && ui_forbidden == 0 && ui_fmt_bad == 0);
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        CHECK(ui_missing[l] == 0);
        if (l != UI_LANG_EN) CHECK(ui_translated[l] >= 350);
        CHECK(ui_lang_text(l, (UiKey)-1) == NULL && ui_lang_text(l, (UiKey)UI_KEY_COUNT) == NULL);
        CHECK(!strcmp(ui_lookup(l, (UiKey)-1), "") && !strcmp(ui_lookup(l, (UiKey)UI_KEY_COUNT), ""));
    }
    // Unsupported exefs/main Build ID error: stable key, non-empty and distinct in all six languages, each naming
    // exefs/main and the supported 1.0.1 version, with no dashes or middle dot.
    CHECK(!strcmp(ui_key_name(UI_ERR_UNSUPPORTED_BUILD), "ui.err.unsupported_build"));
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        const char *s = ui_lookup(l, UI_ERR_UNSUPPORTED_BUILD);
        CHECK(s && *s && strstr(s, "exefs/main") != NULL && strstr(s, "1.0.1") != NULL);
        CHECK(s && !strstr(s, "\xE2\x80\x94") && !strstr(s, "\xE2\x80\x93") && !strstr(s, " - ") &&
              !strstr(s, "\xC2\xB7"));
        if (l != UI_LANG_EN)
            CHECK(s && strcmp(s, ui_lookup(UI_LANG_EN, UI_ERR_UNSUPPORTED_BUILD)) != 0);
    }
    CHECK(!strcmp(ui_pick(UI_LANG_EN, "Hello", "Hola"), "Hello") && !strcmp(ui_pick(UI_LANG_ES, "Hello", "Hola"), "Hola"));
    CHECK(!strcmp(ui_pick(UI_LANG_ES, "Hello", NULL), "Hello") && !strcmp(ui_pick(UI_LANG_ES, "Hello", ""), "Hello") &&
          !strcmp(ui_pick(UI_LANG_ES, "", ""), ""));
    CHECK(!strcmp(ui_lookup(UI_LANG_EN, UI_SAFE_DISPLAY), "Safe display") &&
          !strcmp(ui_lookup(UI_LANG_ES, UI_SAFE_DISPLAY), "Pantalla segura") &&
          !strcmp(ui_lookup(UI_LANG_FR, UI_SAFE_DISPLAY), "Affichage sûr") &&
          !strcmp(ui_lookup(UI_LANG_DE, UI_SAFE_DISPLAY), "Sichere Anzeige") &&
          !strcmp(ui_lookup(UI_LANG_IT, UI_SAFE_DISPLAY), "Schermo sicuro") &&
          !strcmp(ui_lookup(UI_LANG_PT_BR, UI_SAFE_DISPLAY), "Tela segura"));
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        CHECK(strstr(ui_lookup(l, UI_PRECOMPILE_PROGRESS), "%d/%d") != NULL &&
              strstr(ui_lookup(l, UI_PRECOMPILE_PROGRESS), "ETA %ds") != NULL &&
              strstr(ui_lookup(l, UI_PRECOMPILE_SCAN), "%d/%d") != NULL);
        if (l != UI_LANG_EN) {
            CHECK(strcmp(ui_lookup(UI_LANG_EN, UI_PRECOMPILE_SKIP), ui_lookup(l, UI_PRECOMPILE_SKIP)) != 0 &&
                  strcmp(ui_lookup(UI_LANG_EN, UI_NOTICE_PRECOMPILE_SKIPPED),
                         ui_lookup(l, UI_NOTICE_PRECOMPILE_SKIPPED)) != 0);
            CHECK(strstr(ui_lookup(l, UI_HELP_SCENE_SCALE), "200%") != NULL &&
                  strcmp(ui_lookup(l, UI_HELP_SCENE_SCALE), ui_lookup(UI_LANG_EN, UI_HELP_SCENE_SCALE)) != 0);
        }
    }
    CHECK(strstr(ui_lookup(UI_LANG_ES, UI_HELP_SCENE_SCALE), "resolución") != NULL &&
          strstr(ui_lookup(UI_LANG_ES, UI_HELP_SCENE_SCALE), "límite máximo") != NULL);
    // ui_label translates the schema's English literals into the active language, leaving unknown text as it is.
    static const struct { int lang; const char *settings, *display, *scene_scale; } ui_label_cases[] = {
        {UI_LANG_EN, "Settings", "Display", "3D render scale"},
        {UI_LANG_ES, "Ajustes", "Pantalla", "Escala 3D"},
        {UI_LANG_FR, "Paramètres", "Affichage", "Échelle de rendu 3D"},
        {UI_LANG_DE, "Einstellungen", "Anzeige", "3D-Renderskalierung"},
        {UI_LANG_IT, "Impostazioni", "Schermo", "Scala di rendering 3D"},
        {UI_LANG_PT_BR, "Configurações", "Tela", "Escala de renderização 3D"},
    };
    for (unsigned i = 0; i < sizeof ui_label_cases / sizeof *ui_label_cases; i++) {
        g_ui_lang = ui_label_cases[i].lang;
        CHECK(!strcmp(ui_label("Settings"), ui_label_cases[i].settings));
        CHECK(!strcmp(ui_label("Display"), ui_label_cases[i].display));
        CHECK(!strcmp(ui_label("3D render scale"), ui_label_cases[i].scene_scale));
        CHECK(!strcmp(ui_label("Steam Deck"), "Steam Deck") && !strcmp(ui_label("not a key"), "not a key"));
    }
    // The interface language selector shows its native names localized in the active language.
    g_ui_lang = UI_LANG_ES;
    CHECK(!strcmp(ui_label("English"), "Inglés") && !strcmp(ui_label("Español"), "Español") &&
          !strcmp(ui_label("Français"), "Francés") && !strcmp(ui_label("Deutsch"), "Alemán") &&
          !strcmp(ui_label("Italiano"), "Italiano") && !strcmp(ui_label("Português (BR)"), "Portugués (BR)"));
    g_ui_lang = UI_LANG_FR;
    CHECK(!strcmp(ui_label("English"), "Anglais") && !strcmp(ui_label("Español"), "Espagnol") &&
          !strcmp(ui_label("Français"), "Français") && !strcmp(ui_label("Deutsch"), "Allemand") &&
          !strcmp(ui_label("Italiano"), "Italien") && !strcmp(ui_label("Português (BR)"), "Portugais (BR)"));
    g_ui_lang = UI_LANG_DE;
    CHECK(!strcmp(ui_label("English"), "Englisch") && !strcmp(ui_label("Español"), "Spanisch") &&
          !strcmp(ui_label("Français"), "Französisch") && !strcmp(ui_label("Deutsch"), "Deutsch") &&
          !strcmp(ui_label("Italiano"), "Italienisch") && !strcmp(ui_label("Português (BR)"), "Portugiesisch (BR)"));
    g_ui_lang = UI_LANG_IT;
    CHECK(!strcmp(ui_label("English"), "Inglese") && !strcmp(ui_label("Español"), "Spagnolo") &&
          !strcmp(ui_label("Français"), "Francese") && !strcmp(ui_label("Deutsch"), "Tedesco") &&
          !strcmp(ui_label("Italiano"), "Italiano") && !strcmp(ui_label("Português (BR)"), "Portoghese (BR)"));
    g_ui_lang = UI_LANG_PT_BR;
    CHECK(!strcmp(ui_label("English"), "Inglês") && !strcmp(ui_label("Español"), "Espanhol") &&
          !strcmp(ui_label("Français"), "Francês") && !strcmp(ui_label("Deutsch"), "Alemão") &&
          !strcmp(ui_label("Italiano"), "Italiano") && !strcmp(ui_label("Português (BR)"), "Português (BR)"));
    g_ui_lang = UI_LANG_EN;
    // Counted messages: singular and plural endings per language.
    static const struct { int lang; const char *one, *two; } apply_cases[] = {
        {UI_LANG_EN, "Apply 1 change", "Apply 2 changes"},
        {UI_LANG_ES, "Aplicar 1 cambio", "Aplicar 2 cambios"},
        {UI_LANG_FR, "Appliquer 1 modification", "Appliquer 2 modifications"},
        {UI_LANG_DE, "Übernehmen (1 Änderung)", "Übernehmen (2 Änderungen)"},
        {UI_LANG_IT, "Applica 1 modifica", "Applica 2 modifiche"},
        {UI_LANG_PT_BR, "Aplicar 1 modificação", "Aplicar 2 modificações"},
    };
    for (unsigned i = 0; i < sizeof apply_cases / sizeof *apply_cases; i++) {
        g_ui_lang = apply_cases[i].lang;
        char one[80], two[80];
        snprintf(one, sizeof one, ui_text(UI_APPLY_CHANGES), 1, ui_count_suffix(UI_APPLY_CHANGES, 1));
        snprintf(two, sizeof two, ui_text(UI_APPLY_CHANGES), 2, ui_count_suffix(UI_APPLY_CHANGES, 2));
        CHECK(!strcmp(one, apply_cases[i].one) && !strcmp(two, apply_cases[i].two));
    }
    static const struct { int lang; const char *one, *two; } leave_cases[] = {
        {UI_LANG_EN, "You changed 1 setting.", "You changed 2 settings."},
        {UI_LANG_ES, "Has cambiado 1 ajuste.", "Has cambiado 2 ajustes."},
        {UI_LANG_FR, "Vous avez modifié 1 paramètre.", "Vous avez modifié 2 paramètres."},
        {UI_LANG_DE, "Du hast 1 Einstellung geändert.", "Du hast 2 Einstellungen geändert."},
        {UI_LANG_IT, "Hai cambiato 1 impostazione.", "Hai cambiato 2 impostazioni."},
        {UI_LANG_PT_BR, "Você alterou 1 configuração.", "Você alterou 2 configurações."},
    };
    for (unsigned i = 0; i < sizeof leave_cases / sizeof *leave_cases; i++) {
        g_ui_lang = leave_cases[i].lang;
        char one[200], two[200];
        snprintf(one, sizeof one, ui_text(UI_LEAVE_MODAL_TEXT), 1, ui_count_suffix(UI_LEAVE_MODAL_TEXT, 1));
        snprintf(two, sizeof two, ui_text(UI_LEAVE_MODAL_TEXT), 2, ui_count_suffix(UI_LEAVE_MODAL_TEXT, 2));
        CHECK(strstr(one, leave_cases[i].one) != NULL && strstr(two, leave_cases[i].two) != NULL);
    }
    g_ui_lang = UI_LANG_EN;
    // Device-lost error panel: runtime keys and launcher keys carry the same EN/ES text
    const LocaleEntry *dl_title = locale_find_key("err.device_lost.title");
    const LocaleEntry *dl_body = locale_find_key("err.device_lost.body");
    CHECK(dl_title && dl_title->en && dl_title->es && dl_body && dl_body->en && dl_body->es);
    CHECK(dl_title && !strcmp(dl_title->en, "Graphics device lost") &&
          !strcmp(dl_title->es, "Se perdió el dispositivo gráfico"));
    CHECK(dl_body && strstr(dl_body->en, "VK_ERROR_DEVICE_LOST") && strstr(dl_body->es, "VK_ERROR_DEVICE_LOST"));
    CHECK(!strcmp(ui_key_name(UI_ERR_DEVICE_LOST_TITLE), "ui.err.device_lost.title") &&
          !strcmp(ui_key_name(UI_ERR_DEVICE_LOST_BODY), "ui.err.device_lost.body"));
    CHECK(dl_title && dl_body &&
          !strcmp(ui_lookup(UI_LANG_EN, UI_ERR_DEVICE_LOST_TITLE), dl_title->en) &&
          !strcmp(ui_lookup(UI_LANG_ES, UI_ERR_DEVICE_LOST_TITLE), dl_title->es) &&
          !strcmp(ui_lookup(UI_LANG_EN, UI_ERR_DEVICE_LOST_BODY), dl_body->en) &&
          !strcmp(ui_lookup(UI_LANG_ES, UI_ERR_DEVICE_LOST_BODY), dl_body->es));
    CHECK(ui_lookup(UI_LANG_FR, UI_ERR_DEVICE_LOST_TITLE)[0] && ui_lookup(UI_LANG_DE, UI_ERR_DEVICE_LOST_TITLE)[0] &&
          ui_lookup(UI_LANG_IT, UI_ERR_DEVICE_LOST_TITLE)[0] &&
          ui_lookup(UI_LANG_PT_BR, UI_ERR_DEVICE_LOST_TITLE)[0] &&
          strstr(ui_lookup(UI_LANG_FR, UI_ERR_DEVICE_LOST_BODY), "VK_ERROR_DEVICE_LOST") &&
          strstr(ui_lookup(UI_LANG_DE, UI_ERR_DEVICE_LOST_BODY), "VK_ERROR_DEVICE_LOST") &&
          strstr(ui_lookup(UI_LANG_IT, UI_ERR_DEVICE_LOST_BODY), "VK_ERROR_DEVICE_LOST") &&
          strstr(ui_lookup(UI_LANG_PT_BR, UI_ERR_DEVICE_LOST_BODY), "VK_ERROR_DEVICE_LOST"));
    // Pure language rule: explicit CRAFTED_UI_LANG, then CRAFTED_LANG, then the Windows UI language id
    static const struct { const char *ui, *game; unsigned short langid; int want; } lang_cases[] = {
        {"auto", "auto", 0x0409, UI_LANG_EN}, {"auto", "auto", 0x0C0A, UI_LANG_ES},
        {"auto", "auto", 0x080A, UI_LANG_ES}, {"auto", "auto", 0x0C0C, UI_LANG_FR},
        {"auto", "auto", 0x040C, UI_LANG_FR}, {"auto", "auto", 0x080C, UI_LANG_FR},
        {"auto", "auto", 0x0407, UI_LANG_DE}, {"auto", "auto", 0x0807, UI_LANG_DE},
        {"auto", "auto", 0x0410, UI_LANG_IT}, {"auto", "auto", 0x0810, UI_LANG_IT},
        {"auto", "auto", 0x0416, UI_LANG_PT_BR}, {"auto", "auto", 0x0816, UI_LANG_PT_BR},
        {"auto", "auto", 0x0411, UI_LANG_EN}, {"auto", "auto", 0x0419, UI_LANG_EN},
        {"auto", NULL, 0x0C0A, UI_LANG_ES}, {NULL, NULL, 0x0409, UI_LANG_EN},
        {NULL, NULL, 0x040C, UI_LANG_FR}, {NULL, NULL, 0x0407, UI_LANG_DE},
        {NULL, NULL, 0x0410, UI_LANG_IT}, {NULL, NULL, 0x0816, UI_LANG_PT_BR},
        {"auto", "es", 0x0409, UI_LANG_ES}, {"auto", "es-419", 0x0409, UI_LANG_ES},
        {"auto", "ES", 0x0409, UI_LANG_ES}, {"auto", "es_MX", 0x0409, UI_LANG_ES},
        {"auto", "fr", 0x0409, UI_LANG_FR}, {"auto", "fr-CA", 0x0409, UI_LANG_FR},
        {"auto", "FR", 0x0409, UI_LANG_FR}, {"auto", "de", 0x0409, UI_LANG_DE},
        {"auto", "de-AT", 0x0409, UI_LANG_DE}, {"auto", "it", 0x0409, UI_LANG_IT},
        {"auto", "pt-BR", 0x0409, UI_LANG_PT_BR}, {"auto", "pt", 0x0409, UI_LANG_PT_BR},
        {"auto", "en", 0x0C0A, UI_LANG_EN}, {"auto", "en-US", 0x0C0A, UI_LANG_EN},
        {"auto", "en-GB", 0x0C0A, UI_LANG_EN}, {"auto", "EN", 0x0C0A, UI_LANG_EN},
        {"auto", "ja", 0x0C0A, UI_LANG_EN}, {"auto", "ru", 0x0C0C, UI_LANG_EN},
        {"auto", "zh-Hans", 0x0407, UI_LANG_EN},
        {"es", "en-US", 0x0409, UI_LANG_ES}, {"es-419", "en-US", 0x0409, UI_LANG_ES},
        {"fr", "en-US", 0x0409, UI_LANG_FR}, {"fr-CA", "en-US", 0x0409, UI_LANG_FR},
        {"French", "en-US", 0x0409, UI_LANG_FR}, {"francais", "en-US", 0x0409, UI_LANG_FR},
        {"de", "en-US", 0x0409, UI_LANG_DE}, {"Deutsch", "en-US", 0x0409, UI_LANG_DE},
        {"german", "es", 0x0409, UI_LANG_DE}, {"it", "en-US", 0x0409, UI_LANG_IT},
        {"italiano", "en-US", 0x0409, UI_LANG_IT}, {"italian", "es", 0x0409, UI_LANG_IT},
        {"pt-br", "en-US", 0x0409, UI_LANG_PT_BR}, {"pt_br", "en-US", 0x0409, UI_LANG_PT_BR},
        {"pt", "en-US", 0x0409, UI_LANG_PT_BR}, {"pt-pt", "en-US", 0x0409, UI_LANG_PT_BR},
        {"pt_pt", "en-US", 0x0409, UI_LANG_PT_BR}, {"portuguese", "es", 0x0409, UI_LANG_PT_BR},
        {"portugues", "en-US", 0x0409, UI_LANG_PT_BR}, {"english", "es", 0x0409, UI_LANG_EN},
        {"en", "es", 0x0C0A, UI_LANG_EN}, {"en-US", "es", 0x0C0A, UI_LANG_EN},
        {"banana", "es", 0x0409, UI_LANG_ES}, {"banana", "auto", 0x0407, UI_LANG_DE},
        {"", "fr", 0x0409, UI_LANG_FR},
    };
    for (unsigned i = 0; i < sizeof lang_cases / sizeof *lang_cases; i++)
        CHECK(ui_lang_resolve(lang_cases[i].ui, lang_cases[i].game, lang_cases[i].langid) == lang_cases[i].want);
    static const struct { const char *in, *want; } game_canon[] = {
        {NULL, "auto"}, {"", "auto"}, {"auto", "auto"}, {"AUTO", "auto"}, {"system", "auto"},
        {"en", "en-US"}, {"EN", "en-US"}, {"en_US", "en-US"}, {"en-US", "en-US"}, {"English", "en-US"},
        {"en-GB", "en-GB"}, {"EN_GB", "en-GB"},
        {"es", "es"}, {"ES", "es"}, {"es-ES", "es"}, {"Spanish", "es"}, {"Español", "es"},
        {"es-419", "es-419"}, {"es-419", "es-419"}, {"es-MX", "es-419"}, {"es_MX", "es-419"}, {"es-CR", "es-419"},
        {"fr", "fr"}, {"fr-CA", "fr-CA"}, {"fr-ca", "fr-CA"}, {"de", "de"}, {"ja", "ja"}, {"ja-JP", "ja"},
        {"zh-CN", "zh-Hans"}, {"zh-TW", "zh-Hant"}, {"ru", "ru"}, {"ko", "ko"}, {"it", "it"}, {"nl", "nl"},
        {"banana", "en-US"}, {"pt-BR", "en-US"},
    };
    for (unsigned i = 0; i < sizeof game_canon / sizeof *game_canon; i++)
        CHECK(!strcmp(ui_game_lang_value(game_canon[i].in), game_canon[i].want));
    static const struct { const char *in, *want; } ui_canon[] = {
        {NULL, "auto"}, {"", "auto"}, {"   ", "auto"}, {"auto", "auto"}, {"AUTO", "auto"}, {"system", "auto"},
        {"default", "auto"}, {"en", "en"}, {"EN", "en"}, {"en-US", "en"}, {"en_GB", "en"}, {"English", "en"},
        {"english", "en"}, {"eng", "en"},
        {"es", "es"}, {"ES", "es"}, {"es-419", "es"}, {"es_MX", "es"}, {"Spanish", "es"}, {"Español", "es"},
        {"espanol", "es"},
        {"fr", "fr"}, {"FR", "fr"}, {"fr-CA", "fr"}, {"fr_CA", "fr"}, {"French", "fr"}, {"francais", "fr"},
        {"français", "fr"}, {"  fr  ", "fr"},
        {"de", "de"}, {"DE", "de"}, {"de-AT", "de"}, {"German", "de"}, {"deutsch", "de"}, {"Deutsch", "de"},
        {"it", "it"}, {"IT", "it"}, {"it-CH", "it"}, {"Italian", "it"}, {"italian", "it"}, {"italiano", "it"},
        {"Italiano", "it"},
        {"pt", "pt-br"}, {"PT", "pt-br"}, {"pt-BR", "pt-br"}, {"pt_br", "pt-br"},
        {"pt-PT", "pt-br"}, {"pt_pt", "pt-br"}, {"Portuguese", "pt-br"}, {"portuguese", "pt-br"},
        {"portugues", "pt-br"}, {"português", "pt-br"}, {"Brazilian", "pt-br"},
        {"banana", "auto"}, {"   banana   ", "auto"},
    };
    for (unsigned i = 0; i < sizeof ui_canon / sizeof *ui_canon; i++)
        CHECK(!strcmp(ui_lang_value(ui_canon[i].in), ui_canon[i].want));

    // CRAFTED_LANG in settings.ini drives the launcher language and the game text row; auto follows the Windows UI.
    char lini[192];
    int llen = snprintf(lini, sizeof lini, "# lang check\nfps_limit = 117\nwindow_mode = borderless\nlang = auto\n");
    CHECK(!write_file_atomic(p, lini, (size_t)llen));
    g_ui_test_langid = 0x0409;
    prefs_discard();
    prefs_load();
    CHECK(g_ui_lang == UI_LANG_EN && !ui_is_spanish());
    CHECK(!strcmp(prefs_tab_name(0), "Display") && !strcmp(prefs_tab_name(1), "Graphics"));
    int fps_row = find(0, "Frame limit");
    CHECK(fps_row >= 0 && !strcmp(prefs_value(0, fps_row, b, sizeof b), "Custom (117 FPS)"));
    // Every language renders the Settings tabs, rows, values and help, and strips the game-only help phrases.
    static const char *const help_tails[] = {
        "Takes effect on Apply.", "Applies the next time you start", "You confirm the new", "F11 switches too.",
        "Se aplica con Aplicar.", "Se aplica la próxima vez", "Confirmas el", "F11 también",
        "S'applique avec Appliquer.", "S'applique au prochain", "Vous confirmez", "F11 change aussi",
        "Wirkt nach Übernehmen.", "Gilt beim nächsten Start", "Du bestätigst", "F11 wechselt ebenfalls.",
        "Ha effetto con Applica.", "Si applica al prossimo", "Confermi la nuova", "Anche F11",
        "Tem efeito ao Aplicar.", "Aplica-se na próxima", "Você confirma o novo", "F11 também alterna.",
        "Takes effect on restart.", "Se aplica al reiniciar.", "Prend effet au redémarrage.",
        "Wirkt nach einem Neustart.", "Ha effetto dopo il riavvio.", "Tem efeito após reiniciar.",
    };
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        g_ui_lang = l;
        g_ui_test_langid = l == UI_LANG_EN ? 0x0409 : l == UI_LANG_ES ? 0x0C0A : l == UI_LANG_FR ? 0x040C
                          : l == UI_LANG_DE ? 0x0407 : l == UI_LANG_IT ? 0x0410 : 0x0816;
        prefs_load();
        CHECK(g_ui_lang == l && !strcmp(prefs_tab_name(0), ui_lang_tab0[l]));
        for (int t = 0; t < prefs_tabs(); t++)
            for (int r = 0; r < prefs_rows(t); r++) {
                char help[600];
                const char *hv = prefs_help(t, r, help, sizeof help);
                CHECK(hv && *hv);
                for (unsigned k = 0; k < sizeof help_tails / sizeof *help_tails; k++)
                    CHECK(!strstr(hv, help_tails[k]));
                CHECK(prefs_value(t, r, b, sizeof b) != NULL);
            }
    }
    g_ui_test_langid = 0x0C0A;   // Spanish Windows UI: auto shows Spanish
    g_ui_lang = UI_LANG_EN;
    prefs_load();
    CHECK(g_ui_lang == UI_LANG_ES && ui_is_spanish());
    CHECK(!strcmp(prefs_tab_name(0), "Pantalla") && !strcmp(prefs_tab_name(1), "Gráficos") &&
          !strcmp(prefs_tab_name(2), "Audio") && !strcmp(prefs_tab_name(3), "Controles") &&
          !strcmp(prefs_tab_name(4), "General"));
    int fps_es = find(0, "Límite de FPS");
    CHECK(fps_es >= 0 && !strcmp(prefs_label(0, fps_es), "Límite de FPS") &&
          !strcmp(prefs_value(0, fps_es, b, sizeof b), "Personalizado (117 FPS)"));
    int size_es = find(0, "Resolución");
    CHECK(size_es >= 0 && prefs_unused(0, size_es) != NULL &&
          strstr(prefs_unused(0, size_es), "Sin bordes ocupa todo el monitor") != NULL);
    int aa_es = find(1, "Antialiasing");
    const char *aa_help = aa_es >= 0 ? prefs_help(1, aa_es, help_a, sizeof help_a) : "";
    CHECK(aa_es >= 0 && strstr(aa_help, "SMAA 1x") && !strstr(aa_help, "Takes effect on Apply.") &&
          !strstr(aa_help, "Se aplica con Aplicar.") && !strstr(aa_help, "Se aplica"));
    const char *fps_help = fps_row >= 0 ? prefs_help(0, fps_row, help_b, sizeof help_b) : "";
    CHECK(strstr(fps_help, "Escribe un número del 30 al 240") != NULL && !strstr(fps_help, "Takes effect on Apply."));
    // Every row's label and help are translated (VSync keeps its name); every choice value differs where it has words
    for (int t = 0; t < prefs_tabs(); t++)
        for (int r = 0; r < prefs_rows(t); r++) {
            char eh[600], sh[600], el[96];
            g_ui_lang = UI_LANG_EN;
            str_copy(el, sizeof el, prefs_label(t, r));
            prefs_help(t, r, eh, sizeof eh);
            g_ui_lang = UI_LANG_ES;
            const char *sl = prefs_label(t, r);
            prefs_help(t, r, sh, sizeof sh);
            if (strcmp(el, "VSync")) CHECK(strcmp(sl, el) != 0);
            CHECK(strcmp(sh, eh) != 0);
        }
    g_ui_lang = UI_LANG_ES;
    int lang_row = find(4, "Idioma del texto");
    int ui_lang_row = find(4, "Idioma de la interfaz");
    CHECK(lang_row >= 0 && ui_lang_row >= 0);
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        g_ui_lang = l;
        CHECK(find(4, ui_lang_uirow[l]) == ui_lang_row);
    }
    g_ui_lang = UI_LANG_EN;
    CHECK(find(4, "Text language") == lang_row && find(4, "Interface language") == ui_lang_row);

    // CRAFTED_LANG aliases resolve to their canonical choice and launcher language
    static const struct { const char *line; unsigned short langid; int lang, idx; const char *shown; } lang_ini[] = {
        {"lang = es\n", 0x0409, UI_LANG_ES, 7, "Español"},
        {"lang = ES\n", 0x0409, UI_LANG_ES, 7, "Español"},
        {"lang = es-419\n", 0x0409, UI_LANG_ES, 8, "Español (Latinoamérica)"},
        {"lang = es-MX\n", 0x0409, UI_LANG_ES, 8, "Español (Latinoamérica)"},
        {"lang = es_CR\n", 0x0409, UI_LANG_ES, 8, "Español (Latinoamérica)"},
        {"lang = es_ES\n", 0x0409, UI_LANG_ES, 7, "Español"},
        {"lang = Spanish\n", 0x0409, UI_LANG_ES, 7, "Español"},
        {"lang = en\n", 0x0C0A, UI_LANG_EN, 1, "English (US)"},
        {"lang = EN\n", 0x0C0A, UI_LANG_EN, 1, "English (US)"},
        {"lang = en-US\n", 0x0C0A, UI_LANG_EN, 1, "English (US)"},
        {"lang = en_GB\n", 0x0C0A, UI_LANG_EN, 2, "English (UK)"},
        {"lang = english\n", 0x0C0A, UI_LANG_EN, 1, "English (US)"},
        {"lang = fr\n", 0x0C0A, UI_LANG_FR, 4, "Français"},
        {"lang = FR\n", 0x0409, UI_LANG_FR, 4, "Français"},
        {"lang = fr-CA\n", 0x0409, UI_LANG_FR, 5, "Français (Canada)"},
        {"lang = de\n", 0x0409, UI_LANG_DE, 6, "Deutsch"},
        {"lang = DE\n", 0x0409, UI_LANG_DE, 6, "Deutsch"},
        {"lang = it\n", 0x0409, UI_LANG_IT, 9, "Italiano"},
        {"lang = pt-BR\n", 0x0409, UI_LANG_PT_BR, 1, "Inglês (EUA)"},
        {"lang = ja\n", 0x0C0A, UI_LANG_EN, 3, "Japanese"},
        {"lang = zh-CN\n", 0x0409, UI_LANG_EN, 13, "Chinese (simplified)"},
        {"lang = zh-TW\n", 0x0409, UI_LANG_EN, 14, "Chinese (traditional)"},
        {"lang = auto\n", 0x0C0A, UI_LANG_ES, 0, "Automático"},
        {"lang = auto\n", 0x0409, UI_LANG_EN, 0, "Auto"},
        {"lang = banana\n", 0x0409, UI_LANG_EN, 1, "English (US)"},
    };
    for (unsigned i = 0; i < sizeof lang_ini / sizeof *lang_ini; i++) {
        char ini[160];
        int n = snprintf(ini, sizeof ini, "# lang alias check\n%s", lang_ini[i].line);
        CHECK(!write_file_atomic(p, ini, (size_t)n));
        g_ui_test_langid = lang_ini[i].langid;
        prefs_discard();
        prefs_load();
        int pos = -1, cnt = 0;
        prefs_position(4, lang_row, &pos, &cnt);
        CHECK(g_ui_lang == lang_ini[i].lang);
        CHECK(cnt == 15 && pos == lang_ini[i].idx && !prefs_pending(4, lang_row));
        const char *shown = prefs_value(4, lang_row, b, sizeof b);
        // A game language whose name is translated in the launcher UI is compared in that UI language.
        if (strcmp(shown, lang_ini[i].shown) != 0 && lang_ini[i].lang != UI_LANG_EN)
            printf("lang shown %s: got '%s', want '%s' (lang %s)\n", lang_ini[i].line, shown, lang_ini[i].shown,
                   ui_lang_codes[lang_ini[i].lang]);
        CHECK(!strcmp(shown, lang_ini[i].shown));
    }

    // Selecting the language row stages a canonical value; Apply persists CRAFTED_LANG and switches the launcher
    {
        const char *ini = "# lang persist\nfps_limit = 117\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        g_ui_test_langid = 0x0409;
        prefs_discard();
        prefs_load();
        prefs_position(4, lang_row, &pos, &cnt);
        CHECK(pos == 0 && cnt == 15 && !strcmp(prefs_value(4, lang_row, b, sizeof b), "Auto") &&
              !prefs_pending(4, lang_row));
        for (int k = 0; k < 7; k++) prefs_step(4, lang_row, 1, 0);   // auto -> en-US -> en-GB -> ja -> fr -> fr-CA -> de -> es
        CHECK(prefs_pending(4, lang_row) && !strcmp(prefs_value(4, lang_row, b, sizeof b), "Spanish"));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "lang = es\n") && strstr(txt, "fps_limit = 117") && strstr(txt, "# lang persist"));
        free(txt);
        txt = NULL;
        CHECK(g_ui_lang == UI_LANG_ES && !prefs_pending(4, lang_row));
        prefs_position(4, lang_row, &pos, &cnt);
        CHECK(pos == 7 && !strcmp(prefs_value(4, lang_row, b, sizeof b), "Español") &&
              !strcmp(prefs_label(4, lang_row), "Idioma del texto"));
        for (int k = 0; k < 7; k++) prefs_step(4, lang_row, -1, 0);  // back to auto
        CHECK(prefs_pending(4, lang_row) && !strcmp(prefs_value(4, lang_row, b, sizeof b), "Automático"));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "lang = auto\n"));
        free(txt);
        txt = NULL;
        CHECK(g_ui_lang == UI_LANG_EN && !prefs_pending(4, lang_row));
        prefs_position(4, lang_row, &pos, &cnt);
        CHECK(pos == 0 && !strcmp(prefs_label(4, lang_row), "Text language") &&
              !strcmp(prefs_value(4, lang_row, b, sizeof b), "Auto"));
        // Applying a language row also follows CRAFTED_UI_LANG from settings.ini
        const char *uini = "# ui lang\nlang = en-US\nui_lang = es\n";
        CHECK(!write_file_atomic(p, uini, strlen(uini)));
        prefs_discard();
        prefs_load();
        CHECK(g_ui_lang == UI_LANG_ES && !strcmp(prefs_tab_name(0), "Pantalla"));
        prefs_position(4, ui_lang_row, &pos, &cnt);
        CHECK(pos == 2 && cnt == 7 && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), "Español"));
        const char *uini2 = "# ui lang\nlang = es\nui_lang = en\n";
        CHECK(!write_file_atomic(p, uini2, strlen(uini2)));
        g_ui_test_langid = 0x0C0A;
        prefs_discard();
        prefs_load();
        CHECK(g_ui_lang == UI_LANG_EN && !strcmp(prefs_tab_name(0), "Display"));
        prefs_position(4, ui_lang_row, &pos, &cnt);
        CHECK(pos == 1 && cnt == 7 && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), "English"));
        // Step the interface language row from auto to Spanish and persist it
        const char *uini3 = "# ui lang persist\nlang = auto\n";
        CHECK(!write_file_atomic(p, uini3, strlen(uini3)));
        g_ui_test_langid = 0x0409;
        prefs_discard();
        prefs_load();
        prefs_position(4, ui_lang_row, &pos, &cnt);
        CHECK(pos == 0 && cnt == 7 && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), "Auto"));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(prefs_pending(4, ui_lang_row) && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), "English"));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(prefs_pending(4, ui_lang_row) && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), "Español"));
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "ui_lang = es\n") && strstr(txt, "lang = auto\n"));
        free(txt);
        txt = NULL;
        CHECK(g_ui_lang == UI_LANG_ES && !strcmp(prefs_tab_name(0), "Pantalla"));
        // In Spanish UI the selector offers every language label translated into Spanish.
        prefs_position(4, ui_lang_row, &pos, &cnt);
        static const char *const es_sel[7] = {"Automático", "Inglés", "Español", "Francés", "Alemán", "Italiano",
                                              "Portugués (BR)"};
        CHECK(pos == 2 && cnt == 7 && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[2]));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[3]));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[4]));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[5]));
        prefs_step(4, ui_lang_row, 1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[6]));
        for (int k = 0; k < 4; k++) prefs_step(4, ui_lang_row, -1, 0);
        CHECK(!prefs_pending(4, ui_lang_row) && !strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[2]));
        prefs_step(4, ui_lang_row, -1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[1]));
        prefs_step(4, ui_lang_row, -1, 0);
        CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), es_sel[0]));
        prefs_discard();

        // Step through all seven CRAFTED_UI_LANG choices, apply each and verify live switching and settings.ini.
        static const char *const ui_vals[7] = {"auto", "en", "es", "fr", "de", "it", "pt-br"};
        for (int target = 1; target <= 6; target++) {
            const char *start = "# ui six\nlang = auto\nui_lang = auto\n";
            CHECK(!write_file_atomic(p, start, strlen(start)));
            g_ui_test_langid = 0x0409;
            prefs_discard();
            prefs_load();
            CHECK(g_ui_lang == UI_LANG_EN);
            for (int k = 0; k < target; k++) prefs_step(4, ui_lang_row, 1, 0);
            CHECK(prefs_pending(4, ui_lang_row));
            CHECK(prefs_apply() == 1);
            free(txt);
            txt = read_file(p, NULL);
            char want_line[48];
            snprintf(want_line, sizeof want_line, "ui_lang = %s\n", ui_vals[target]);
            if (!txt || !strstr(txt, want_line)) printf("ui_lang persistence: want %s in:\n%s\n", want_line, txt ? txt : "(null)");
            CHECK(txt && strstr(txt, want_line) && strstr(txt, "lang = auto\n"));
            free(txt);
            txt = NULL;
            int want_lang = target - 1;
            CHECK(g_ui_lang == want_lang);
            CHECK(!strcmp(prefs_tab_name(0), ui_lang_tab0[want_lang]));
            CHECK(!strcmp(prefs_label(4, ui_lang_row), ui_lang_uirow[want_lang]));
            prefs_position(4, ui_lang_row, &pos, &cnt);
            CHECK(pos == target && cnt == 7 && !prefs_pending(4, ui_lang_row));
            CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), ui_lang_sel[target]));
        }

        // CRAFTED_UI_LANG aliases and tags canonicalize to the same choices and switch the launcher live.
        static const struct { const char *in; int want; } ui_aliases[] = {
            {"auto", -1}, {"AUTO", -1}, {"system", -1},
            {"en", UI_LANG_EN}, {"EN", UI_LANG_EN}, {"en-US", UI_LANG_EN}, {"English", UI_LANG_EN},
            {"english", UI_LANG_EN},
            {"es", UI_LANG_ES}, {"ES", UI_LANG_ES}, {"es-419", UI_LANG_ES}, {"es_MX", UI_LANG_ES},
            {"Spanish", UI_LANG_ES}, {"espanol", UI_LANG_ES},
            {"fr", UI_LANG_FR}, {"FR", UI_LANG_FR}, {"fr-CA", UI_LANG_FR}, {"fr_CA", UI_LANG_FR},
            {"French", UI_LANG_FR}, {"francais", UI_LANG_FR}, {"français", UI_LANG_FR},
            {"de", UI_LANG_DE}, {"DE", UI_LANG_DE}, {"de-AT", UI_LANG_DE}, {"German", UI_LANG_DE},
            {"deutsch", UI_LANG_DE}, {"Deutsch", UI_LANG_DE},
            {"it", UI_LANG_IT}, {"IT", UI_LANG_IT}, {"it-CH", UI_LANG_IT}, {"Italian", UI_LANG_IT},
            {"italiano", UI_LANG_IT}, {"Italiano", UI_LANG_IT},
            {"pt", UI_LANG_PT_BR}, {"pt-br", UI_LANG_PT_BR}, {"pt-BR", UI_LANG_PT_BR}, {"pt_br", UI_LANG_PT_BR},
            {"pt-pt", UI_LANG_PT_BR}, {"pt_pt", UI_LANG_PT_BR}, {"Portuguese", UI_LANG_PT_BR},
            {"portuguese", UI_LANG_PT_BR}, {"portugues", UI_LANG_PT_BR}, {"português", UI_LANG_PT_BR},
        };
        for (unsigned i = 0; i < sizeof ui_aliases / sizeof *ui_aliases; i++) {
            char ini[160];
            int n = snprintf(ini, sizeof ini, "# ui alias\nlang = auto\nui_lang = %s\n", ui_aliases[i].in);
            CHECK(!write_file_atomic(p, ini, (size_t)n));
            g_ui_test_langid = 0x0409;
            prefs_discard();
            prefs_load();
            int want = ui_aliases[i].want < 0 ? UI_LANG_EN : ui_aliases[i].want;
            int want_pos = ui_aliases[i].want < 0 ? 0 : ui_aliases[i].want + 1;
            CHECK(g_ui_lang == want);
            prefs_position(4, ui_lang_row, &pos, &cnt);
            CHECK(cnt == 7 && pos == want_pos && !prefs_pending(4, ui_lang_row));
            CHECK(!strcmp(prefs_label(4, ui_lang_row), ui_lang_uirow[want]));
            CHECK(!strcmp(prefs_tab_name(0), ui_lang_tab0[want]));
            CHECK(!strcmp(prefs_value(4, ui_lang_row, b, sizeof b), ui_lang_sel[want_pos]));
        }
        // CRAFTED_UI_LANG wins over CRAFTED_LANG, and auto with no Windows match falls back to English.
        const char *uini4 = "# ui wins\nlang = es\nui_lang = fr\n";
        CHECK(!write_file_atomic(p, uini4, strlen(uini4)));
        g_ui_test_langid = 0x0C0A;
        prefs_discard();
        prefs_load();
        CHECK(g_ui_lang == UI_LANG_FR && !strcmp(prefs_tab_name(0), "Affichage"));
        const char *uini5 = "# ui wins\nlang = fr\nui_lang = pt-br\n";
        CHECK(!write_file_atomic(p, uini5, strlen(uini5)));
        g_ui_test_langid = 0x040C;
        prefs_discard();
        prefs_load();
        CHECK(g_ui_lang == UI_LANG_PT_BR && !strcmp(prefs_tab_name(0), "Tela"));
        // auto follows the Windows UI language for all six languages.
        static const struct { unsigned short langid; int lang; } win_cases[] = {
            {0x0409, UI_LANG_EN}, {0x0C0A, UI_LANG_ES}, {0x080A, UI_LANG_ES}, {0x040C, UI_LANG_FR},
            {0x0C0C, UI_LANG_FR}, {0x0407, UI_LANG_DE}, {0x0807, UI_LANG_DE}, {0x0410, UI_LANG_IT},
            {0x0810, UI_LANG_IT}, {0x0416, UI_LANG_PT_BR}, {0x0816, UI_LANG_PT_BR}, {0x0411, UI_LANG_EN},
        };
        const char *uini6 = "# ui os\nlang = auto\nui_lang = auto\n";
        CHECK(!write_file_atomic(p, uini6, strlen(uini6)));
        for (unsigned i = 0; i < sizeof win_cases / sizeof *win_cases; i++) {
            g_ui_test_langid = win_cases[i].langid;
            prefs_discard();
            prefs_load();
            CHECK(g_ui_lang == win_cases[i].lang);
            CHECK(!strcmp(prefs_tab_name(0), ui_lang_tab0[win_cases[i].lang]));
            CHECK(!strcmp(prefs_label(4, ui_lang_row), ui_lang_uirow[win_cases[i].lang]));
        }
        // Restore an English profile for any later code
        const char *uini7 = "# ui restore\nlang = auto\nui_lang = auto\n";
        CHECK(!write_file_atomic(p, uini7, strlen(uini7)));
        g_ui_test_langid = 0x0409;
        prefs_discard();
        prefs_load();
        prefs_reset_tab(4);
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "ui_lang = auto\n") && strstr(txt, "lang = auto\n"));
        free(txt);
        txt = NULL;
        CHECK(g_ui_lang == UI_LANG_EN);
    }
    // ---- Report a problem: F1 General action row, runtime/launcher locale entries and their parity
    // ---- Runtime unified locale table: six-language parity, duplicates, forbidden characters and format specs
    int loc_bad_key = 0, loc_empty = 0, loc_forbidden = 0, loc_fmt_bad = 0, loc_n = locale_entry_count();
    int loc_missing[LOCALE_COUNT] = {0}, loc_translated[LOCALE_COUNT] = {0};
    CHECK(LOCALE_COUNT == 6 && LOCALE_EN == 0 && LOCALE_ES == 1 && LOCALE_FR == 2 && LOCALE_DE == 3 &&
          LOCALE_IT == 4 && LOCALE_PT_BR == 5 && LOCALE_COUNT == UI_LANG_COUNT);
    static const char *const loc_lang_codes[LOCALE_COUNT] = {"en", "es", "fr", "de", "it", "pt-br"};
    for (int i = 0; i < loc_n; i++) {
        const LocaleEntry *e = locale_entry_at(i);
        if (!e || !e->key || !*e->key) {
            loc_empty++;
            continue;
        }
        const char *all[LOCALE_COUNT] = {e->en, e->es, e->fr, e->de, e->it, e->pt_br};
        const char *names[LOCALE_COUNT + 1] = {e->key, e->en, e->es, e->fr, e->de, e->it, e->pt_br};
        for (int l = 0; l < LOCALE_COUNT; l++)
            if (!all[l] || !*all[l]) {
                loc_empty++;
                loc_missing[l]++;
            }
        for (int a = 0; a <= LOCALE_COUNT; a++)
            if (names[a] && (strstr(names[a], "\xE2\x80\x94") || strstr(names[a], "\xE2\x80\x93") ||
                             strstr(names[a], " - ") || strstr(names[a], "\xC2\xB7")))
                loc_forbidden++;
        char fe[256];
        fmt_specs(e->en ? e->en : "", fe, sizeof fe);
        for (int l = 0; l < LOCALE_COUNT; l++) {
            char fl[256];
            fmt_specs(all[l] ? all[l] : "", fl, sizeof fl);
            if (strcmp(fe, fl)) {
                printf("runtime format mismatch %s [%s]: %s vs %s\n", e->key, loc_lang_codes[l], fe, fl);
                loc_fmt_bad++;
            }
            if (l != LOCALE_EN && all[l] && *all[l] && strcmp(all[l], e->en) != 0) loc_translated[l]++;
        }
        for (int j = i + 1; j < loc_n; j++) {
            const LocaleEntry *o = locale_entry_at(j);
            if (o && o->key && !strcmp(e->key, o->key)) loc_bad_key++;
        }
    }
    printf("runtime locale table: %d keys, 6 languages, duplicate / empty / forbidden / format errors: %d / %d / %d / %d\n",
           loc_n, loc_bad_key, loc_empty, loc_forbidden, loc_fmt_bad);
    printf("runtime locale translations differing from English: en %d, es %d, fr %d, de %d, it %d, pt-br %d\n",
           loc_translated[0], loc_translated[1], loc_translated[2], loc_translated[3], loc_translated[4],
           loc_translated[5]);
    CHECK(loc_bad_key == 0 && loc_empty == 0 && loc_forbidden == 0 && loc_fmt_bad == 0);
    for (int l = 0; l < LOCALE_COUNT; l++) {
        CHECK(loc_missing[l] == 0);
        if (l != LOCALE_EN) CHECK(loc_translated[l] >= 180);
    }
    // Runtime unsupported exefs/main Build ID error: key err.unsupported_build, six languages, all naming exefs/main
    // and the supported 1.0.1 version, with no dashes or middle dot and a distinct translation per language.
    const LocaleEntry *ub = locale_find_key("err.unsupported_build");
    CHECK(ub != NULL);
    if (ub) {
        const char *ub_text[LOCALE_COUNT] = {ub->en, ub->es, ub->fr, ub->de, ub->it, ub->pt_br};
        CHECK(strstr(ub->en, "exefs/main") != NULL && strstr(ub->en, "1.0.1") != NULL);
        for (int l = 0; l < LOCALE_COUNT; l++) {
            const char *s = ub_text[l];
            CHECK(s && *s && strstr(s, "exefs/main") != NULL && strstr(s, "1.0.1") != NULL);
            CHECK(s && !strstr(s, "\xE2\x80\x94") && !strstr(s, "\xE2\x80\x93") && !strstr(s, " - ") &&
                  !strstr(s, "\xC2\xB7"));
            CHECK(l == LOCALE_EN || (s && strcmp(s, ub->en) != 0));
            CHECK(s && !strcmp(locale_pick(ub, l, NULL), s) &&
                  !strcmp(locale_t_in(l, "err.unsupported_build", NULL), s));
        }
    }
    // Runtime language rule and lookups across all six languages.
    CHECK(locale_resolve("fr", "en-US", "en-US") == LOCALE_FR && locale_resolve("auto", "de", "en-US") == LOCALE_DE &&
          locale_resolve("auto", "auto", "it-IT") == LOCALE_IT &&
          locale_resolve("pt-br", "fr", "en-US") == LOCALE_PT_BR &&
          locale_resolve("auto", "ja", "fr-FR") == LOCALE_EN &&
          locale_resolve("banana", "auto", "de-DE") == LOCALE_DE);
    const LocaleEntry *pc = locale_find_key("ui.pc_settings");
    CHECK(pc && !strcmp(locale_pick(pc, LOCALE_EN, NULL), "PC Settings") &&
          !strcmp(locale_pick(pc, LOCALE_ES, NULL), "Ajustes del PC") &&
          !strcmp(locale_pick(pc, LOCALE_FR, NULL), "Paramètres PC") &&
          !strcmp(locale_pick(pc, LOCALE_DE, NULL), "PC-Einstellungen") &&
          !strcmp(locale_pick(pc, LOCALE_IT, NULL), "Impostazioni PC") &&
          !strcmp(locale_pick(pc, LOCALE_PT_BR, NULL), "Ajustes do PC"));
    CHECK(!strcmp(locale_pick(NULL, LOCALE_FR, "fallback"), "fallback"));
    CHECK(!strcmp(locale_t_in(LOCALE_FR, "ui.quit.resume", NULL), "Reprendre") &&
          !strcmp(locale_t_in(LOCALE_DE, "ui.quit.resume", NULL), "Fortsetzen") &&
          !strcmp(locale_t_in(LOCALE_IT, "ui.quit.resume", NULL), "Riprendi") &&
          !strcmp(locale_t_in(LOCALE_PT_BR, "ui.quit.resume", NULL), "Continuar"));
    const Row *report_row = NULL;
    for (int k = 0; k < settings_tabs[TAB_GENERAL].n; k++)
        if (!strcmp(settings_tabs[TAB_GENERAL].rows[k].label, "Report a problem"))
            report_row = &settings_tabs[TAB_GENERAL].rows[k];
    CHECK(report_row != NULL && report_row->act == &settings_report_act && !report_row->choices &&
          !report_row->restart && !report_row->apply && report_row->bind == 0 &&
          report_row->key && !*report_row->key);
    CHECK(settings_tabs[TAB_GENERAL].n <= ROWS_MAX &&
          !strcmp(settings_tabs[TAB_GENERAL].rows[settings_tabs[TAB_GENERAL].n - 1].label, "Restore defaults"));
    if (report_row) {
        CHECK(report_row->act->pick != NULL && report_row->act->step == NULL);
        CHECK(strstr(report_row->desc, "profile/reports/") != NULL);
        CHECK(strstr(report_row->desc, "Game files") != NULL && strstr(report_row->desc, "saves") != NULL);
    }
    g_ui_lang = UI_LANG_EN;
    CHECK(find(4, "Report a problem") == -1);   // action rows stay in the F1 panel, not the launcher settings rows
    const LocaleEntry *rp = locale_find_key("row.report_problem");
    const LocaleEntry *rh = locale_find_key("help.ACTION_REPORT_PROBLEM");
    const LocaleEntry *rok = locale_find_key("ui.notice.report_ok");
    const LocaleEntry *rfail = locale_find_key("ui.notice.report_fail");
    CHECK(rp && !strcmp(rp->en, "Report a problem") && !strcmp(rp->es, "Informar de un problema"));
    CHECK(rh && strstr(rh->en, "profile/reports/") && strstr(rh->es, "profile/reports/"));
    CHECK(rh && report_row && !strcmp(rh->en, report_row->desc));
    CHECK(rok && strstr(rok->en, "%s") && strstr(rok->es, "%s"));
    CHECK(rfail && rfail->en[0] && rfail->es[0]);
    CHECK(!strcmp(ui_key_name(UI_LABEL_REPORT_PROBLEM), "schema.label.report_problem") &&
          rp && !strcmp(ui_en_text(UI_LABEL_REPORT_PROBLEM), rp->en) &&
          !strcmp(ui_es_text(UI_LABEL_REPORT_PROBLEM), rp->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_REPORT_PROBLEM), "schema.help.report_problem") &&
          rh && !strcmp(ui_en_text(UI_HELP_REPORT_PROBLEM), rh->en) &&
          !strcmp(ui_es_text(UI_HELP_REPORT_PROBLEM), rh->es));
    CHECK(!strcmp(ui_key_name(UI_NOTICE_REPORT_OK), "ui.notice.report_ok") &&
          rok && !strcmp(ui_en_text(UI_NOTICE_REPORT_OK), rok->en) &&
          !strcmp(ui_es_text(UI_NOTICE_REPORT_OK), rok->es));
    CHECK(!strcmp(ui_key_name(UI_NOTICE_REPORT_FAIL), "ui.notice.report_fail") &&
          rfail && !strcmp(ui_en_text(UI_NOTICE_REPORT_FAIL), rfail->en) &&
          !strcmp(ui_es_text(UI_NOTICE_REPORT_FAIL), rfail->es));
    test_language = "en-US";
    CHECK(!strcmp(menu_label("Report a problem"), "Report a problem"));
    test_language = "es";
    CHECK(!strcmp(menu_label("Report a problem"), "Informar de un problema"));
    CHECK(report_row && rh && !strcmp(menu_label(report_row->desc), rh->es));
    char nbuf[160];
    CHECK(snprintf(nbuf, sizeof nbuf, locale_t_in(LOCALE_ES, "ui.notice.report_ok", NULL), "report.zip") ==
              (int)strlen("Informe de diagnóstico guardado: report.zip") &&
          strstr(nbuf, "report.zip") != NULL);
    const char *nfail_es = locale_t_in(LOCALE_ES, "ui.notice.report_fail", NULL);
    CHECK(nfail_es && strstr(nfail_es, "diagnóstico") != NULL);
    test_language = "en-US";

    // ---- CRAFTED_ANISO: game (default), off/1, 2x, 4x, 8x, 16x; config canonicalization, F1 row and launcher
    CHECK(!strcmp(cfg_default_of("CRAFTED_ANISO"), "game"));
    static const struct { const char *in, *canon; } aniso_cfg_cases[] = {
        {NULL, "game"}, {"", "game"}, {"game", "game"}, {"Game", "game"}, {"GAME", "game"}, {"auto", "game"},
        {"default", "game"}, {"banana", "game"}, {"3", "game"}, {"x2", "game"},
        {"off", "off"}, {"OFF", "off"}, {"Off", "off"}, {"1", "off"}, {"1x", "off"}, {"1X", "off"}, {"none", "off"},
        {"0", "off"},
        {"2", "2"}, {"2x", "2"}, {"2X", "2"}, {"4", "4"}, {"4x", "4"}, {"4X", "4"},
        {"8", "8"}, {"8x", "8"}, {"8X", "8"}, {"16", "16"}, {"16x", "16"}, {"16X", "16"},
    };
    for (unsigned i = 0; i < sizeof aniso_cfg_cases / sizeof *aniso_cfg_cases; i++)
        CHECK(!strcmp(cfg_aniso_canonical(aniso_cfg_cases[i].in), aniso_cfg_cases[i].canon));
    const Row *aniso_row = NULL;
    for (int k = 0; k < settings_tabs[TAB_GRAPHICS].n; k++)
        if (!strcmp(settings_tabs[TAB_GRAPHICS].rows[k].key, "CRAFTED_ANISO"))
            aniso_row = &settings_tabs[TAB_GRAPHICS].rows[k];
    CHECK(aniso_row != NULL && settings_tabs[TAB_GRAPHICS].n <= ROWS_MAX && ROWS_MAX == 16);
    if (aniso_row) {
        static const char *const aniso_values[6] = {"game", "off", "2", "4", "8", "16"};
        static const char *const aniso_names[6] = {"Game", "Off", "2x", "4x", "8x", "16x"};
        CHECK(!strcmp(aniso_row->label, "Anisotropic filtering") && aniso_row->n == 6 &&
              aniso_row->choices != NULL && aniso_row->restart == 0 && aniso_row->apply == NULL);
        for (int k = 0; k < 6; k++)
            CHECK(!strcmp(aniso_row->choices[k].value, aniso_values[k]) &&
                  !strcmp(aniso_row->choices[k].name, aniso_names[k]));
        CHECK(strstr(aniso_row->desc, "Game keeps the original filtering.") != NULL);
        CHECK(strstr(aniso_row->desc, "Off disables the added filtering.") != NULL);
        CHECK(strstr(aniso_row->desc, "Takes effect on Apply.") != NULL);
        CHECK(!strstr(aniso_row->desc, "next time you start"));
    }
    char an_help[600];
    const char *an_en_help = prefs_help(1, find(1, "Anisotropic filtering"), an_help, sizeof an_help);
    CHECK(strstr(an_en_help, "Game keeps the original filtering.") &&
          !strstr(an_en_help, "Takes effect on Apply."));
    int aniso = find(1, "Anisotropic filtering");
    CHECK(aniso >= 0);
    prefs_discard();
    static const struct { const char *ini; const char *shown; int idx; } aniso_ini_cases[] = {
        {"# aniso\n", "Game", 0},
        {"# aniso\naniso =\n", "Game", 0},
        {"# aniso\naniso = game\n", "Game", 0},
        {"# aniso\naniso = GAME\n", "Game", 0},
        {"# aniso\naniso = banana\n", "Game", 0},
        {"# aniso\naniso = off\n", "Off", 1},
        {"# aniso\naniso = OFF\n", "Off", 1},
        {"# aniso\naniso = 1\n", "Off", 1},
        {"# aniso\naniso = 1x\n", "Off", 1},
        {"# aniso\naniso = 0\n", "Off", 1},
        {"# aniso\naniso = 2\n", "2x", 2},
        {"# aniso\naniso = 2x\n", "2x", 2},
        {"# aniso\naniso = 4x\n", "4x", 3},
        {"# aniso\naniso = 8\n", "8x", 4},
        {"# aniso\naniso = 8X\n", "8x", 4},
        {"# aniso\naniso = 16\n", "16x", 5},
        {"# aniso\naniso = 16x\n", "16x", 5},
    };
    for (unsigned i = 0; i < sizeof aniso_ini_cases / sizeof *aniso_ini_cases; i++) {
        CHECK(!write_file_atomic(p, aniso_ini_cases[i].ini, strlen(aniso_ini_cases[i].ini)));
        prefs_load();
        prefs_position(1, aniso, &pos, &cnt);
        CHECK(pos == aniso_ini_cases[i].idx && cnt == 6 && !prefs_pending(1, aniso) &&
              !strcmp(prefs_value(1, aniso, b, sizeof b), aniso_ini_cases[i].shown));
    }
    {
        const char *ini = "# aniso step\naniso = 1\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_step(1, aniso, 1, 0);   // off -> 2x
        CHECK(prefs_pending(1, aniso) && !strcmp(prefs_value(1, aniso, b, sizeof b), "2x"));
        prefs_step(1, aniso, 1, 0);
        prefs_step(1, aniso, 1, 0);
        prefs_step(1, aniso, 1, 0);
        CHECK(prefs_pending(1, aniso) && !strcmp(prefs_value(1, aniso, b, sizeof b), "16x"));
        prefs_step(1, aniso, 1, 0);   // already at 16x: stays
        CHECK(!strcmp(prefs_value(1, aniso, b, sizeof b), "16x"));
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "aniso = 16\n") && strstr(txt, "# aniso step"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, aniso, &pos, &cnt);
        CHECK(pos == 5 && !prefs_pending(1, aniso) && !strcmp(prefs_value(1, aniso, b, sizeof b), "16x"));
        prefs_step(1, aniso, 1, 1);   // wrap to game
        CHECK(prefs_pending(1, aniso) && !strcmp(prefs_value(1, aniso, b, sizeof b), "Game"));
        prefs_discard();
        // An alias shows its canonical choice, steps from it, and Apply writes the canonical value
        const char *ini2 = "# aniso apply\naniso = 2x\n";
        CHECK(!write_file_atomic(p, ini2, strlen(ini2)));
        prefs_load();
        prefs_position(1, aniso, &pos, &cnt);
        CHECK(pos == 2 && !strcmp(prefs_value(1, aniso, b, sizeof b), "2x") && !prefs_pending(1, aniso));
        prefs_step(1, aniso, 1, 0);
        prefs_step(1, aniso, 1, 0);
        prefs_step(1, aniso, 1, 0);
        CHECK(prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "aniso = 16\n") && !strstr(txt, "2x") && strstr(txt, "# aniso apply"));
        free(txt);
        txt = NULL;
        // Restore defaults stages Game for aniso and the sharpen/vignette defaults
        prefs_reset_tab(1);
        CHECK(!strcmp(prefs_value(1, aniso, b, sizeof b), "Game") && prefs_pending(1, aniso));
        prefs_discard();
    }
    // ---- CRAFTED_SHARPEN: 0 (off) to 100 in steps of 25, live; parsing/clamping, F1 row and launcher
    CHECK(!strcmp(cfg_default_of("CRAFTED_SHARPEN"), "0"));
    CHECK(CFG_SHARPEN_MIN == 0 && CFG_SHARPEN_MAX == 100);
    static const struct { const char *in; int out; } sharpen_cases[] = {
        {NULL, 0}, {"", 0}, {"abc", 0}, {"abc%", 0}, {"%", 0}, {"12x", 0},
        {"0", 0}, {"0%", 0}, {" 0 ", 0}, {"25", 25}, {"25%", 25}, {"30", 30}, {"50", 50}, {"50%", 50},
        {"75", 75}, {"100", 100}, {"100%", 100}, {"+50", 50}, {" 75 % ", 75},
        {"-10", 0}, {"-1%", 0}, {"101", 100}, {"150", 100}, {"999", 100},
    };
    for (unsigned i = 0; i < sizeof sharpen_cases / sizeof *sharpen_cases; i++)
        CHECK(cfg_sharpen_parse(sharpen_cases[i].in) == sharpen_cases[i].out);
    CHECK(cfg_sharpen_clamp(-5) == 0 && cfg_sharpen_clamp(40) == 40 &&
          cfg_sharpen_clamp(100) == 100 && cfg_sharpen_clamp(140) == 100);
    const Row *sharpen_row = NULL;
    for (int k = 0; k < settings_tabs[TAB_GRAPHICS].n; k++)
        if (!strcmp(settings_tabs[TAB_GRAPHICS].rows[k].key, "CRAFTED_SHARPEN"))
            sharpen_row = &settings_tabs[TAB_GRAPHICS].rows[k];
    CHECK(sharpen_row != NULL && sharpen_row != aniso_row);
    if (sharpen_row) {
        static const char *const sharpen_values[5] = {"0", "25", "50", "75", "100"};
        static const char *const sharpen_names[5] = {"Off", "25%", "50%", "75%", "100%"};
        CHECK(!strcmp(sharpen_row->label, "Sharpening") && sharpen_row->choices == sharpen_choices &&
              sharpen_row->n == 5);
        CHECK(!sharpen_row->restart && !sharpen_row->apply && !sharpen_row->act && sharpen_row->bind == 0);
        CHECK(strstr(sharpen_row->desc, "Sharpens the final picture.") != NULL &&
              strstr(sharpen_row->desc, "Off keeps the image unchanged.") != NULL &&
              strstr(sharpen_row->desc, "Takes effect on Apply.") != NULL &&
              !strstr(sharpen_row->desc, "next time you start"));
        for (int k = 0; k < 5; k++)
            CHECK(!strcmp(sharpen_choices[k].value, sharpen_values[k]) &&
                  !strcmp(sharpen_choices[k].name, sharpen_names[k]));
    }
    int sharpen = find(1, "Sharpening");
    CHECK(sharpen >= 0);
    char sh_help[600];
    const char *sh_en_help = prefs_help(1, sharpen, sh_help, sizeof sh_help);
    CHECK(strstr(sh_en_help, "Sharpens the final picture.") && !strstr(sh_en_help, "Takes effect on Apply."));
    prefs_discard();
    {
        const char *ini = "# sharpen check\nshadows = off\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, sharpen, &pos, &cnt);
        CHECK(pos == 0 && cnt == 5 && !strcmp(prefs_value(1, sharpen, b, sizeof b), "Off") &&
              !prefs_pending(1, sharpen));
        prefs_step(1, sharpen, 1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "25%") && prefs_pending(1, sharpen));
        prefs_step(1, sharpen, 1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "50%") && prefs_pending(1, sharpen));
        prefs_step(1, sharpen, 1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "75%"));
        prefs_step(1, sharpen, 1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "100%"));
        prefs_step(1, sharpen, 1, 0);   // already at 100%: stays
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "100%") && prefs_pending(1, sharpen));
        prefs_step(1, sharpen, 1, 1);   // wrap to Off, the value in use: nothing pending
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "Off") && !prefs_pending(1, sharpen));
        prefs_step(1, sharpen, -1, 1);  // wrap back to 100%
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "100%") && prefs_pending(1, sharpen));
        for (int k = 0; k < 4; k++) prefs_step(1, sharpen, -1, 0);   // 100 -> 75 -> 50 -> 25 -> Off
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "Off") && !prefs_pending(1, sharpen));
        for (int k = 0; k < 2; k++) prefs_step(1, sharpen, 1, 0);   // Off -> 25% -> 50%
        CHECK(prefs_pending(1, sharpen) && prefs_pending_count() == 1 &&
              !strcmp(prefs_value(1, sharpen, b, sizeof b), "50%"));
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "sharpen = 50\n") && strstr(txt, "# sharpen check") &&
              strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        prefs_load();   // persists across a fresh load
        prefs_position(1, sharpen, &pos, &cnt);
        CHECK(pos == 2 && cnt == 5 && !strcmp(prefs_value(1, sharpen, b, sizeof b), "50%") &&
              !prefs_pending(1, sharpen));
    }
    static const struct { const char *ini; const char *shown; int idx; } sharpen_ini_cases[] = {
        {"# sharpen\n", "Off", 0},
        {"# sharpen\nsharpen = 0\n", "Off", 0},
        {"# sharpen\nsharpen = 0%\n", "Off", 0},
        {"# sharpen\nsharpen = 25\n", "25%", 1},
        {"# sharpen\nsharpen = 25%\n", "25%", 1},
        {"# sharpen\nsharpen = 50\n", "50%", 2},
        {"# sharpen\nsharpen = 75\n", "75%", 3},
        {"# sharpen\nsharpen = 100\n", "100%", 4},
        {"# sharpen\nsharpen = 100%\n", "100%", 4},
        {"# sharpen\nsharpen = 150\n", "100%", 4},          // clamped high
        {"# sharpen\nsharpen = -5\n", "Off", 0},            // clamped low
        {"# sharpen\nsharpen = banana\n", "Off", 0},        // invalid -> off
        {"# sharpen\nsharpen = 30\n", "Custom (30%)", -1},  // between ticks
    };
    for (unsigned i = 0; i < sizeof sharpen_ini_cases / sizeof *sharpen_ini_cases; i++) {
        CHECK(!write_file_atomic(p, sharpen_ini_cases[i].ini, strlen(sharpen_ini_cases[i].ini)));
        prefs_load();
        prefs_position(1, sharpen, &pos, &cnt);
        CHECK(pos == sharpen_ini_cases[i].idx && cnt == 5 && !prefs_pending(1, sharpen) &&
              !strcmp(prefs_value(1, sharpen, b, sizeof b), sharpen_ini_cases[i].shown));
    }
    {
        const char *ini = "# sharpen step\nsharpen = 30\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_step(1, sharpen, 1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "50%") && prefs_pending(1, sharpen));
        prefs_discard();
        prefs_step(1, sharpen, -1, 0);
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "25%") && prefs_pending(1, sharpen));
        prefs_discard();
        CHECK(!prefs_pending(1, sharpen) && !strcmp(prefs_value(1, sharpen, b, sizeof b), "Custom (30%)"));
        prefs_step(1, sharpen, 1, 0);
        prefs_reset_tab(1);   // restore defaults stages Off for sharpen
        CHECK(!strcmp(prefs_value(1, sharpen, b, sizeof b), "Off") && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "sharpen = 0\n"));
        free(txt);
        txt = NULL;
    }
    // ---- CRAFTED_VIGNETTE: on (default) / off, live; F1 row and launcher
    CHECK(!strcmp(cfg_default_of("CRAFTED_VIGNETTE"), "on"));
    CHECK(!strcmp(cfg_vignette_normalize(NULL), "on") && !strcmp(cfg_vignette_normalize("off"), "off") &&
          !strcmp(cfg_vignette_normalize("0"), "off") && !strcmp(cfg_vignette_normalize("on"), "on") &&
          !strcmp(cfg_vignette_normalize("false"), "off") && !strcmp(cfg_vignette_normalize("1"), "on") &&
          !strcmp(cfg_vignette_normalize("banana"), "on"));
    const Row *vignette_row = NULL;
    for (int k = 0; k < settings_tabs[TAB_GRAPHICS].n; k++)
        if (!strcmp(settings_tabs[TAB_GRAPHICS].rows[k].key, "CRAFTED_VIGNETTE"))
            vignette_row = &settings_tabs[TAB_GRAPHICS].rows[k];
    CHECK(vignette_row != NULL && vignette_row != aniso_row && vignette_row != sharpen_row);
    if (vignette_row) {
        CHECK(!strcmp(vignette_row->label, "Vignette") && vignette_row->choices == onoff_choices &&
              vignette_row->n == 2);
        CHECK(!vignette_row->restart && !vignette_row->apply && !vignette_row->act && vignette_row->bind == 0);
        CHECK(strstr(vignette_row->desc, "Adds a soft darkening around the edges of the final picture.") != NULL &&
              strstr(vignette_row->desc, "Off keeps the whole picture at full brightness.") != NULL &&
              strstr(vignette_row->desc, "Takes effect on Apply.") != NULL &&
              !strstr(vignette_row->desc, "next time you start"));
        CHECK(!strcmp(onoff_choices[0].value, "on") && !strcmp(onoff_choices[0].name, "On") &&
              !strcmp(onoff_choices[1].value, "off") && !strcmp(onoff_choices[1].name, "Off"));
    }
    int vignette = find(1, "Vignette");
    CHECK(vignette >= 0);
    prefs_discard();
    {
        const char *ini = "# vignette check\nshadows = off\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, vignette, &pos, &cnt);
        CHECK(pos == 0 && cnt == 2 && !strcmp(prefs_value(1, vignette, b, sizeof b), "On") &&
              !prefs_pending(1, vignette));
        prefs_step(1, vignette, 1, 0);
        CHECK(!strcmp(prefs_value(1, vignette, b, sizeof b), "Off") && prefs_pending(1, vignette));
        prefs_step(1, vignette, 1, 0);   // already at Off: stays
        CHECK(!strcmp(prefs_value(1, vignette, b, sizeof b), "Off") && prefs_pending(1, vignette));
        prefs_step(1, vignette, 1, 1);   // wrap to On, the value in use: nothing pending
        CHECK(!strcmp(prefs_value(1, vignette, b, sizeof b), "On") && !prefs_pending(1, vignette));
        prefs_step(1, vignette, -1, 1);  // wrap back to Off
        CHECK(!strcmp(prefs_value(1, vignette, b, sizeof b), "Off") && prefs_pending(1, vignette));
        CHECK(prefs_pending_count() == 1 && prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "vignette = off\n") && strstr(txt, "# vignette check") &&
              strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        prefs_load();
        prefs_position(1, vignette, &pos, &cnt);
        CHECK(pos == 1 && cnt == 2 && !strcmp(prefs_value(1, vignette, b, sizeof b), "Off") &&
              !prefs_pending(1, vignette));
        prefs_reset_tab(1);
        CHECK(!strcmp(prefs_value(1, vignette, b, sizeof b), "On") && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "vignette = on\n"));
        free(txt);
        txt = NULL;
    }
    static const struct { const char *alias, *label; int idx; } vignette_cases[] = {
        {"on", "On", 0}, {"ON", "On", 0}, {"1", "On", 0}, {"true", "On", 0},
        {"off", "Off", 1}, {"OFF", "Off", 1}, {"0", "Off", 1}, {"false", "Off", 1},
    };
    for (unsigned i = 0; i < sizeof vignette_cases / sizeof *vignette_cases; i++) {
        char ini[128];
        int len = snprintf(ini, sizeof ini, "# vignette alias\nvignette = %s\n", vignette_cases[i].alias);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(1, vignette, &pos, &cnt);
        CHECK(pos == vignette_cases[i].idx && cnt == 2 && !prefs_pending(1, vignette) &&
              !strcmp(prefs_value(1, vignette, b, sizeof b), vignette_cases[i].label));
    }
    // ---- EN/ES parity for the new rows: runtime table (F1) and launcher table carry the same strings
    const LocaleEntry *r_sharpen = locale_find_key("row.sharpen");
    const LocaleEntry *r_vignette = locale_find_key("row.vignette");
    const LocaleEntry *h_sharpen = locale_find_key("help.SHARPEN");
    const LocaleEntry *h_vignette = locale_find_key("help.VIGNETTE");
    const LocaleEntry *h_aniso = locale_find_key("help.ANISO");
    CHECK(r_sharpen && !strcmp(r_sharpen->en, "Sharpening") && !strcmp(r_sharpen->es, "Nitidez"));
    CHECK(r_vignette && !strcmp(r_vignette->en, "Vignette") && !strcmp(r_vignette->es, "Viñeta"));
    CHECK(h_sharpen && sharpen_row && !strcmp(h_sharpen->en, sharpen_row->desc));
    CHECK(h_vignette && vignette_row && !strcmp(h_vignette->en, vignette_row->desc));
    CHECK(h_aniso && aniso_row && !strcmp(h_aniso->en, aniso_row->desc));
    CHECK(!strcmp(ui_key_name(UI_LABEL_SHARPEN), "schema.label.sharpen") &&
          r_sharpen && !strcmp(ui_en_text(UI_LABEL_SHARPEN), r_sharpen->en) &&
          !strcmp(ui_es_text(UI_LABEL_SHARPEN), r_sharpen->es));
    CHECK(!strcmp(ui_key_name(UI_LABEL_VIGNETTE), "schema.label.vignette") &&
          r_vignette && !strcmp(ui_en_text(UI_LABEL_VIGNETTE), r_vignette->en) &&
          !strcmp(ui_es_text(UI_LABEL_VIGNETTE), r_vignette->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_SHARPEN), "schema.help.sharpen") &&
          h_sharpen && !strcmp(ui_en_text(UI_HELP_SHARPEN), h_sharpen->en) &&
          !strcmp(ui_es_text(UI_HELP_SHARPEN), h_sharpen->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_VIGNETTE), "schema.help.vignette") &&
          h_vignette && !strcmp(ui_en_text(UI_HELP_VIGNETTE), h_vignette->en) &&
          !strcmp(ui_es_text(UI_HELP_VIGNETTE), h_vignette->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_ANISO), "schema.help.aniso") &&
          h_aniso && !strcmp(ui_en_text(UI_HELP_ANISO), h_aniso->en) &&
          !strcmp(ui_es_text(UI_HELP_ANISO), h_aniso->es));
    // Runtime Spanish text for the new rows, choices and help
    test_language = "es";
    CHECK(!strcmp(menu_label("Sharpening"), "Nitidez") && !strcmp(menu_label("Vignette"), "Viñeta"));
    CHECK(!strcmp(menu_label("Game"), "Juego") && !strcmp(menu_label("Off"), "No") &&
          !strcmp(menu_label("On"), "Sí"));
    const char *sh_es_help = menu_help("CRAFTED_SHARPEN", NULL);
    const char *vg_es_help = menu_help("CRAFTED_VIGNETTE", NULL);
    const char *an_es_help = menu_help("CRAFTED_ANISO", NULL);
    CHECK(sh_es_help && strstr(sh_es_help, "nitidez") && strstr(sh_es_help, "Aplicar"));
    CHECK(vg_es_help && strstr(vg_es_help, "oscurecimiento") && strstr(vg_es_help, "Aplicar"));
    CHECK(an_es_help && strstr(an_es_help, "filtrado añadido") && strstr(an_es_help, "Aplicar"));
    CHECK(!strcmp(menu_value("Custom (30%)", b, sizeof b), "Personalizado (30%)"));
    test_language = "en-US";
    // Launcher Spanish text for the new rows and their help
    g_ui_lang = UI_LANG_ES;
    g_ui_test_langid = 0x0C0A;
    {
        const char *ini = "# es check\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        int sh_es = find(1, "Nitidez"), vg_es = find(1, "Viñeta"), an_es = find(1, "Filtro anisotrópico");
        CHECK(sh_es >= 0 && vg_es >= 0 && an_es >= 0);
        char eh[600], vh[600];
        CHECK(sh_es >= 0 && !strcmp(prefs_value(1, sh_es, b, sizeof b), "No") &&
              strstr(prefs_help(1, sh_es, eh, sizeof eh), "Aumenta la nitidez de la imagen final") &&
              !strstr(eh, "Se aplica con Aplicar."));
        CHECK(vg_es >= 0 && !strcmp(prefs_value(1, vg_es, b, sizeof b), "Sí") &&
              strstr(prefs_help(1, vg_es, vh, sizeof vh), "oscurecimiento suave") &&
              !strstr(vh, "Se aplica con Aplicar."));
        CHECK(an_es >= 0 && !strcmp(prefs_value(1, an_es, b, sizeof b), "Juego") &&
              strstr(prefs_help(1, an_es, vh, sizeof vh), "No: desactiva el filtrado añadido"));
        prefs_position(1, sh_es, &pos, &cnt);
        CHECK(pos == 0 && cnt == 5);
    }
    // ---- CRAFTED_P2_INPUT: config helpers (cfg.h), F1 schema row (settings_schema.c), locale and launcher (prefs.c)
    test_language = "en-US";
    g_ui_test_langid = 0x0409;
    g_ui_lang = UI_LANG_EN;
    prefs_discard();
    txt = NULL;
    CHECK(CFG_P2_INPUT_AUTO == 0 && CFG_P2_INPUT_GAMEPAD == 1 && CFG_P2_INPUT_KEYBOARD == 2 && CFG_P2_INPUT_OFF == 3);
    CHECK(!strcmp(cfg_default_of("CRAFTED_P2_INPUT"), "auto"));
    static const struct { const char *in, *canon; int mode; } p2_cfg_cases[] = {
        {NULL, "auto", CFG_P2_INPUT_AUTO}, {"", "auto", CFG_P2_INPUT_AUTO},
        {"auto", "auto", CFG_P2_INPUT_AUTO}, {"Auto", "auto", CFG_P2_INPUT_AUTO}, {"AUTO", "auto", CFG_P2_INPUT_AUTO},
        {"gamepad", "gamepad", CFG_P2_INPUT_GAMEPAD}, {"Gamepad", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"GAMEPAD", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"pad", "gamepad", CFG_P2_INPUT_GAMEPAD}, {"Pad", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"PAD", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"controller", "gamepad", CFG_P2_INPUT_GAMEPAD}, {"Controller", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"CONTROLLER", "gamepad", CFG_P2_INPUT_GAMEPAD},
        {"keyboard", "keyboard", CFG_P2_INPUT_KEYBOARD}, {"Keyboard", "keyboard", CFG_P2_INPUT_KEYBOARD},
        {"KEYBOARD", "keyboard", CFG_P2_INPUT_KEYBOARD},
        {"kbd", "keyboard", CFG_P2_INPUT_KEYBOARD}, {"KBD", "keyboard", CFG_P2_INPUT_KEYBOARD},
        {"kb", "keyboard", CFG_P2_INPUT_KEYBOARD}, {"KB", "keyboard", CFG_P2_INPUT_KEYBOARD},
        {"off", "off", CFG_P2_INPUT_OFF}, {"Off", "off", CFG_P2_INPUT_OFF}, {"OFF", "off", CFG_P2_INPUT_OFF},
        {"none", "off", CFG_P2_INPUT_OFF}, {"NONE", "off", CFG_P2_INPUT_OFF}, {"0", "off", CFG_P2_INPUT_OFF},
        {"1", "auto", CFG_P2_INPUT_AUTO}, {"00", "auto", CFG_P2_INPUT_AUTO},
        {"unknown", "auto", CFG_P2_INPUT_AUTO}, {"banana", "auto", CFG_P2_INPUT_AUTO},
        {"game pad", "auto", CFG_P2_INPUT_AUTO}, {"key board", "auto", CFG_P2_INPUT_AUTO},
    };
    for (unsigned i = 0; i < sizeof p2_cfg_cases / sizeof *p2_cfg_cases; i++) {
        CHECK(!strcmp(cfg_p2_input_canonical(p2_cfg_cases[i].in), p2_cfg_cases[i].canon));
        CHECK(cfg_p2_input_mode(p2_cfg_cases[i].in) == p2_cfg_cases[i].mode);
    }
    // The F1 schema row and its four choices, on the Controls tab, applied with ON_APPLY and no restart
    static const char *const p2_values[4] = {"auto", "gamepad", "keyboard", "off"};
    static const char *const p2_names[4] = {"Auto", "Gamepad", "Keyboard", "Off"};
    const Row *p2_row = NULL;
    int p2_schema_row = -1;
    for (int k = 0; k < settings_tabs[TAB_CONTROLS].n; k++)
        if (!strcmp(settings_tabs[TAB_CONTROLS].rows[k].key, "CRAFTED_P2_INPUT")) {
            p2_row = &settings_tabs[TAB_CONTROLS].rows[k];
            p2_schema_row = k;
        }
    int p2 = find(3, "Player 2 input");
    CHECK(p2_row != NULL && p2_schema_row >= 0 && p2 >= 0 &&
          p2_row == &settings_tabs[TAB_CONTROLS].rows[p2_schema_row] &&
          !strcmp(p2_row->label, prefs_label(3, p2)));
    CHECK(settings_tabs[TAB_CONTROLS].n == 14 && settings_tabs[TAB_CONTROLS].n <= ROWS_MAX && ROWS_MAX == 16 &&
          !strcmp(settings_tabs[TAB_CONTROLS].rows[settings_tabs[TAB_CONTROLS].n - 1].label, "Restore defaults"));
    if (p2_row) {
        CHECK(!strcmp(p2_row->label, "Player 2 input") && p2_row->choices == p2_input_choices && p2_row->n == 4);
        CHECK(!p2_row->restart && !p2_row->apply && !p2_row->act && p2_row->bind == 0);
        CHECK(strstr(p2_row->desc, "Chooses how Player 2 is controlled.") != NULL);
        CHECK(strstr(p2_row->desc, "Gamepad uses only a second gamepad.") != NULL);
        CHECK(strstr(p2_row->desc, "Off turns Player 2 input off.") != NULL);
        CHECK(strstr(p2_row->desc, "Takes effect on Apply.") != NULL);
        CHECK(!strstr(p2_row->desc, "next time you start"));
        for (int k = 0; k < 4; k++)
            CHECK(!strcmp(p2_input_choices[k].value, p2_values[k]) && !strcmp(p2_input_choices[k].name, p2_names[k]));
    }
    if (p2 >= 0) {
        // Launcher: default auto, stepping through every choice, wrap, apply, persist, alias canonicalization and reset
        char p2ini[160];
        int p2len = snprintf(p2ini, sizeof p2ini, "# p2 check\nshadows = off\n");
        CHECK(!write_file_atomic(p, p2ini, (size_t)p2len));
        prefs_load();
        pos = -1, cnt = 0;
        prefs_position(3, p2, &pos, &cnt);
        CHECK(pos == 0 && cnt == 4 && !strcmp(prefs_value(3, p2, b, sizeof b), "Auto") && !prefs_pending(3, p2));
        char ph[600];
        const char *p2help = prefs_help(3, p2, ph, sizeof ph);
        CHECK(strstr(p2help, "Chooses how Player 2 is controlled.") &&
              strstr(p2help, "Off turns Player 2 input off.") &&
              !strstr(p2help, "Takes effect on Apply.") && !strstr(p2help, "next time you start"));
        prefs_step(3, p2, 1, 0);
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Gamepad") && prefs_pending(3, p2));
        prefs_step(3, p2, 1, 0);
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Keyboard") && prefs_pending(3, p2));
        prefs_step(3, p2, 1, 0);
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Off") && prefs_pending(3, p2));
        prefs_step(3, p2, 1, 0);   // already at the last choice: stays Off
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Off") && prefs_pending(3, p2));
        prefs_step(3, p2, 1, 1);   // wrap to Auto, the value in use: nothing pending
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Auto") && !prefs_pending(3, p2));
        prefs_step(3, p2, -1, 1);  // wrap back to Off
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Off") && prefs_pending(3, p2));
        for (int k = 0; k < 3; k++) prefs_step(3, p2, -1, 0);   // Off -> Keyboard -> Gamepad -> Auto
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Auto") && !prefs_pending(3, p2));
        prefs_step(3, p2, 1, 0);   // Auto -> Gamepad
        prefs_step(3, p2, 1, 0);   // Gamepad -> Keyboard
        CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Keyboard") && prefs_pending(3, p2) &&
              prefs_pending_count() == 1);
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "p2_input = keyboard") && strstr(txt, "# p2 check") && strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        prefs_load();   // persists across a fresh load
        prefs_position(3, p2, &pos, &cnt);
        CHECK(pos == 2 && cnt == 4 && !strcmp(prefs_value(3, p2, b, sizeof b), "Keyboard") &&
              !prefs_pending(3, p2));
        prefs_step(3, p2, 1, 0);   // Keyboard -> Off
        CHECK(prefs_pending(3, p2) && prefs_pending_count() == 1 && prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "p2_input = off") && !strstr(txt, "keyboard"));
        free(txt);
        txt = NULL;
        // Removing the line, or leaving it empty, unknown or mis-cased, shows Auto again; aliases map to canonical choices
        static const struct { const char *lines, *label; int idx; } p2_ini_cases[] = {
            {"shadows = off\n", "Auto", 0},
            {"p2_input =\n", "Auto", 0},
            {"p2_input = AUTO\n", "Auto", 0},
            {"p2_input = banana\n", "Auto", 0},
            {"p2_input = 1\n", "Auto", 0},
            {"p2_input = auto\n", "Auto", 0},
            {"p2_input = gamepad\n", "Gamepad", 1}, {"p2_input = PAD\n", "Gamepad", 1},
            {"p2_input = Controller\n", "Gamepad", 1},
            {"p2_input = keyboard\n", "Keyboard", 2}, {"p2_input = KBD\n", "Keyboard", 2},
            {"p2_input = kb\n", "Keyboard", 2},
            {"p2_input = off\n", "Off", 3}, {"p2_input = NONE\n", "Off", 3}, {"p2_input = 0\n", "Off", 3},
        };
        for (unsigned i = 0; i < sizeof p2_ini_cases / sizeof *p2_ini_cases; i++) {
            char ini[160];
            int io = snprintf(ini, sizeof ini, "# p2 alias check\n%s", p2_ini_cases[i].lines);
            CHECK(!write_file_atomic(p, ini, (size_t)io));
            prefs_load();
            prefs_position(3, p2, &pos, &cnt);
            CHECK(pos == p2_ini_cases[i].idx && cnt == 4 && !prefs_pending(3, p2) &&
                  !strcmp(prefs_value(3, p2, b, sizeof b), p2_ini_cases[i].label));
        }
        // An alias shows its canonical choice, stepping away and back clears the change, and Apply writes the canonical value
        {
            const char *ini = "# p2 alias apply\nshadows = off\np2_input = Controller\n";
            CHECK(!write_file_atomic(p, ini, strlen(ini)));
            prefs_load();
            prefs_position(3, p2, &pos, &cnt);
            CHECK(pos == 1 && cnt == 4 && !strcmp(prefs_value(3, p2, b, sizeof b), "Gamepad") &&
                  !prefs_pending(3, p2));
            prefs_step(3, p2, 1, 0);
            CHECK(prefs_pending(3, p2) && !strcmp(prefs_value(3, p2, b, sizeof b), "Keyboard"));
            prefs_step(3, p2, -1, 0);
            CHECK(!prefs_pending(3, p2) && !strcmp(prefs_value(3, p2, b, sizeof b), "Gamepad"));
            prefs_step(3, p2, 1, 0);   // Gamepad -> Keyboard
            CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
            free(txt);
            txt = read_file(p, NULL);
            CHECK(txt && strstr(txt, "p2_input = keyboard") && !strstr(txt, "Controller") &&
                  strstr(txt, "# p2 alias apply") && strstr(txt, "shadows = off"));
            free(txt);
            txt = NULL;
        }
        // Discard drops a pending change
        prefs_step(3, p2, 1, 0);   // Keyboard -> Off
        CHECK(prefs_pending(3, p2) && !strcmp(prefs_value(3, p2, b, sizeof b), "Off"));
        prefs_discard();
        CHECK(!prefs_pending(3, p2) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(3, p2, b, sizeof b), "Keyboard"));
        // Restore defaults stages Auto and Apply writes it; resetting again when already Auto stages nothing
        {
            const char *ini = "# p2 reset\np2_input = off\n";
            CHECK(!write_file_atomic(p, ini, strlen(ini)));
            prefs_load();
            prefs_position(3, p2, &pos, &cnt);
            CHECK(pos == 3 && cnt == 4 && !strcmp(prefs_value(3, p2, b, sizeof b), "Off"));
            prefs_step(3, p2, -1, 0);   // Off -> Keyboard
            CHECK(prefs_pending(3, p2));
            prefs_reset_tab(3);
            CHECK(!strcmp(prefs_value(3, p2, b, sizeof b), "Auto") && prefs_pending(3, p2) &&
                  prefs_pending_count() == 1);
            CHECK(prefs_apply() == 1 && !prefs_pending(3, p2) && prefs_pending_count() == 0);
            free(txt);
            txt = read_file(p, NULL);
            CHECK(txt && strstr(txt, "p2_input = auto") && strstr(txt, "# p2 reset"));
            free(txt);
            txt = NULL;
            prefs_reset_tab(3);
            CHECK(!prefs_pending(3, p2) && prefs_pending_count() == 0);
        }
    }
    // EN/ES parity for the new row, choices and help in both the runtime and launcher tables
    const LocaleEntry *r_p2 = locale_find_key("row.p2_input");
    const LocaleEntry *h_p2 = locale_find_key("help.P2_INPUT");
    const LocaleEntry *c_gp = locale_find_key("choice.gamepad");
    const LocaleEntry *c_kb = locale_find_key("choice.keyboard");
    CHECK(r_p2 && !strcmp(r_p2->en, "Player 2 input") && !strcmp(r_p2->es, "Entrada del jugador 2"));
    CHECK(c_gp && !strcmp(c_gp->en, "Gamepad") && !strcmp(c_gp->es, "Mando"));
    CHECK(c_kb && !strcmp(c_kb->en, "Keyboard") && !strcmp(c_kb->es, "Teclado"));
    CHECK(h_p2 && p2_row && !strcmp(h_p2->en, p2_row->desc) && strstr(h_p2->es, "jugador 2") &&
          strstr(h_p2->es, "Aplicar"));
    CHECK(!strcmp(ui_key_name(UI_LABEL_P2_INPUT), "schema.label.p2_input") &&
          r_p2 && !strcmp(ui_en_text(UI_LABEL_P2_INPUT), r_p2->en) &&
          !strcmp(ui_es_text(UI_LABEL_P2_INPUT), r_p2->es));
    CHECK(!strcmp(ui_key_name(UI_CHOICE_GAMEPAD), "schema.choice.gamepad") &&
          c_gp && !strcmp(ui_en_text(UI_CHOICE_GAMEPAD), c_gp->en) &&
          !strcmp(ui_es_text(UI_CHOICE_GAMEPAD), c_gp->es));
    CHECK(!strcmp(ui_key_name(UI_CHOICE_KEYBOARD), "schema.choice.keyboard") &&
          c_kb && !strcmp(ui_en_text(UI_CHOICE_KEYBOARD), c_kb->en) &&
          !strcmp(ui_es_text(UI_CHOICE_KEYBOARD), c_kb->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_P2_INPUT), "schema.help.p2_input") &&
          h_p2 && !strcmp(ui_en_text(UI_HELP_P2_INPUT), h_p2->en) &&
          !strcmp(ui_es_text(UI_HELP_P2_INPUT), h_p2->es));
    test_language = "en-US";
    CHECK(!menu_spanish() && !strcmp(menu_label("Player 2 input"), "Player 2 input") &&
          !strcmp(menu_label("Gamepad"), "Gamepad") && !strcmp(menu_label("Keyboard"), "Keyboard"));
    CHECK(!strcmp(menu_help("CRAFTED_P2_INPUT", "fallback"), "fallback"));
    test_language = "es";
    CHECK(menu_spanish() && !strcmp(menu_label("Player 2 input"), "Entrada del jugador 2"));
    CHECK(!strcmp(menu_label("Auto"), "Automático") && !strcmp(menu_label("Gamepad"), "Mando") &&
          !strcmp(menu_label("Keyboard"), "Teclado") && !strcmp(menu_label("Off"), "No"));
    const char *p2_es_help = menu_help("CRAFTED_P2_INPUT", NULL);
    CHECK(p2_es_help && strstr(p2_es_help, "jugador 2") && strstr(p2_es_help, "Aplicar"));
    test_language = "en-US";
    // Launcher Spanish rendering of the row, choices and help
    g_ui_test_langid = 0x0C0A;
    g_ui_lang = UI_LANG_ES;
    {
        static const char *const p2_es_cases[4][2] = {{"auto", "Automático"}, {"gamepad", "Mando"},
                                                      {"keyboard", "Teclado"}, {"off", "No"}};
        for (int k = 0; k < 4; k++) {
            char ini[128];
            int len = snprintf(ini, sizeof ini, "# p2 es\np2_input = %s\n", p2_es_cases[k][0]);
            CHECK(!write_file_atomic(p, ini, (size_t)len));
            prefs_load();
            int p2_es = find(3, "Entrada del jugador 2");
            CHECK(p2_es >= 0 && !strcmp(prefs_label(3, p2_es), "Entrada del jugador 2") &&
                  !strcmp(prefs_value(3, p2_es, b, sizeof b), p2_es_cases[k][1]) && !prefs_pending(3, p2_es));
            if (k == 0 && p2_es >= 0) {
                char eh[600];
                const char *es_help = prefs_help(3, p2_es, eh, sizeof eh);
                CHECK(strstr(es_help, "Elige cómo se controla el jugador 2.") &&
                      !strstr(es_help, "Se aplica con Aplicar.") && !strstr(es_help, "Takes effect on Apply."));
            }
        }
    }
    // ---- CRAFTED_HD_RUMBLE: config helpers (cfg.h), F1 schema row (settings_schema.c), locale and launcher (prefs.c)
    g_ui_test_langid = 0x0409;
    g_ui_lang = UI_LANG_EN;
    test_language = "en-US";
    prefs_discard();
    txt = NULL;
    CHECK(!strcmp(cfg_default_of("CRAFTED_HD_RUMBLE"), "auto"));
    static const struct { const char *in, *canon; int on; } hd_cfg_cases[] = {
        {NULL, "auto", 1}, {"", "auto", 1},
        {"auto", "auto", 1}, {"Auto", "auto", 1}, {"AUTO", "auto", 1},
        {"on", "auto", 1}, {"On", "auto", 1}, {"ON", "auto", 1},
        {"1", "auto", 1}, {"true", "auto", 1}, {"TRUE", "auto", 1},
        {"yes", "auto", 1}, {"Yes", "auto", 1}, {"YES", "auto", 1},
        {"off", "off", 0}, {"Off", "off", 0}, {"OFF", "off", 0},
        {"0", "off", 0}, {"false", "off", 0}, {"FALSE", "off", 0},
        {"no", "off", 0}, {"No", "off", 0}, {"NO", "off", 0},
        {"sdl", "off", 0}, {"SDL", "off", 0}, {"Sdl", "off", 0},
        {"banana", "auto", 1}, {"unknown", "auto", 1}, {"00", "auto", 1},
        {"sdl2", "auto", 1}, {"auto ", "auto", 1}, {"hd", "auto", 1},
    };
    for (unsigned i = 0; i < sizeof hd_cfg_cases / sizeof *hd_cfg_cases; i++) {
        CHECK(!strcmp(cfg_hd_rumble_canonical(hd_cfg_cases[i].in), hd_cfg_cases[i].canon));
        CHECK(cfg_hd_rumble_mode(hd_cfg_cases[i].in) == hd_cfg_cases[i].on);
    }
    // The F1 schema row and its two choices, on the Controls tab, right after Rumble, applied with ON_APPLY
    const Row *hd_row = NULL;
    int hd_schema_row = -1, rumble_schema_row = -1;
    for (int k = 0; k < settings_tabs[TAB_CONTROLS].n; k++) {
        const Row *r = &settings_tabs[TAB_CONTROLS].rows[k];
        if (!strcmp(r->key, "CRAFTED_RUMBLE")) rumble_schema_row = k;
        if (!strcmp(r->key, "CRAFTED_HD_RUMBLE")) {
            hd_row = r;
            hd_schema_row = k;
        }
    }
    int hd = find(3, "HD rumble");
    CHECK(hd_row != NULL && hd_schema_row >= 0 && rumble_schema_row >= 0 && hd >= 0 &&
          hd_schema_row == rumble_schema_row + 1 &&
          hd_row == &settings_tabs[TAB_CONTROLS].rows[hd_schema_row] &&
          !strcmp(hd_row->label, prefs_label(3, hd)));
    if (hd_row) {
        CHECK(!strcmp(hd_row->label, "HD rumble") && hd_row->choices == hd_rumble_choices && hd_row->n == 2);
        CHECK(!hd_row->restart && !hd_row->apply && !hd_row->act && hd_row->bind == 0);
        CHECK(strstr(hd_row->desc, "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to "
                                   "standard controller vibration.") != NULL);
        CHECK(strstr(hd_row->desc, "Takes effect on Apply.") != NULL);
        CHECK(!strstr(hd_row->desc, "next time you start"));
        CHECK(!strcmp(hd_rumble_choices[0].value, "auto") && !strcmp(hd_rumble_choices[0].name, "Auto") &&
              !strcmp(hd_rumble_choices[1].value, "off") && !strcmp(hd_rumble_choices[1].name, "Off"));
    }
    if (hd >= 0) {
        // Launcher: default auto, stepping, wrap, apply, persist, alias canonicalization and reset
        char hdini[160];
        int hdlen = snprintf(hdini, sizeof hdini, "# hd check\nshadows = off\n");
        CHECK(!write_file_atomic(p, hdini, (size_t)hdlen));
        prefs_load();
        pos = -1, cnt = 0;
        prefs_position(3, hd, &pos, &cnt);
        CHECK(pos == 0 && cnt == 2 && !strcmp(prefs_value(3, hd, b, sizeof b), "Auto") && !prefs_pending(3, hd));
        char hh[600];
        const char *hdhelp = prefs_help(3, hd, hh, sizeof hh);
        CHECK(strstr(hdhelp, "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to standard "
                             "controller vibration.") &&
              !strstr(hdhelp, "Takes effect on Apply.") && !strstr(hdhelp, "next time you start"));
        prefs_step(3, hd, 1, 0);
        CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Off") && prefs_pending(3, hd));
        prefs_step(3, hd, 1, 0);   // already at the last choice: stays Off
        CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Off") && prefs_pending(3, hd));
        prefs_step(3, hd, 1, 1);   // wrap to Auto, the value in use: nothing pending
        CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Auto") && !prefs_pending(3, hd));
        prefs_step(3, hd, -1, 1);  // wrap back to Off
        CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Off") && prefs_pending(3, hd));
        prefs_step(3, hd, -1, 0);  // Off -> Auto
        CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Auto") && !prefs_pending(3, hd));
        prefs_step(3, hd, 1, 0);   // Auto -> Off
        CHECK(prefs_pending(3, hd) && prefs_pending_count() == 1);
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "hd_rumble = off") && strstr(txt, "# hd check") && strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        prefs_load();   // persists across a fresh load
        prefs_position(3, hd, &pos, &cnt);
        CHECK(pos == 1 && cnt == 2 && !strcmp(prefs_value(3, hd, b, sizeof b), "Off") &&
              !prefs_pending(3, hd));
        prefs_step(3, hd, -1, 0);   // Off -> Auto
        CHECK(prefs_pending(3, hd) && prefs_pending_count() == 1 && prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "hd_rumble = auto") && !strstr(txt, "hd_rumble = off"));
        free(txt);
        txt = NULL;
        // Removing the line, or leaving it empty, unknown or mis-cased, shows Auto again; aliases map to canonical choices
        static const struct { const char *lines, *label; int idx; } hd_ini_cases[] = {
            {"shadows = off\n", "Auto", 0},
            {"hd_rumble =\n", "Auto", 0},
            {"hd_rumble = AUTO\n", "Auto", 0},
            {"hd_rumble = banana\n", "Auto", 0},
            {"hd_rumble = ON\n", "Auto", 0},
            {"hd_rumble = 1\n", "Auto", 0},
            {"hd_rumble = true\n", "Auto", 0},
            {"hd_rumble = YES\n", "Auto", 0},
            {"hd_rumble = auto\n", "Auto", 0},
            {"hd_rumble = off\n", "Off", 1},
            {"hd_rumble = OFF\n", "Off", 1},
            {"hd_rumble = 0\n", "Off", 1},
            {"hd_rumble = False\n", "Off", 1},
            {"hd_rumble = NO\n", "Off", 1},
            {"hd_rumble = SDL\n", "Off", 1},
            {"hd_rumble = sdl\n", "Off", 1},
        };
        for (unsigned i = 0; i < sizeof hd_ini_cases / sizeof *hd_ini_cases; i++) {
            char ini[160];
            int io = snprintf(ini, sizeof ini, "# hd alias check\n%s", hd_ini_cases[i].lines);
            CHECK(!write_file_atomic(p, ini, (size_t)io));
            prefs_load();
            prefs_position(3, hd, &pos, &cnt);
            CHECK(pos == hd_ini_cases[i].idx && cnt == 2 && !prefs_pending(3, hd) &&
                  !strcmp(prefs_value(3, hd, b, sizeof b), hd_ini_cases[i].label));
        }
        // An alias shows its canonical choice, stepping away and back clears the change, and Apply writes the canonical value
        {
            const char *ini = "# hd alias apply\nshadows = off\nhd_rumble = SDL\n";
            CHECK(!write_file_atomic(p, ini, strlen(ini)));
            prefs_load();
            prefs_position(3, hd, &pos, &cnt);
            CHECK(pos == 1 && cnt == 2 && !strcmp(prefs_value(3, hd, b, sizeof b), "Off") &&
                  !prefs_pending(3, hd));
            prefs_step(3, hd, -1, 0);
            CHECK(prefs_pending(3, hd) && !strcmp(prefs_value(3, hd, b, sizeof b), "Auto"));
            prefs_step(3, hd, 1, 0);
            CHECK(!prefs_pending(3, hd) && !strcmp(prefs_value(3, hd, b, sizeof b), "Off"));
            prefs_step(3, hd, -1, 0);   // Off -> Auto
            CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
            free(txt);
            txt = read_file(p, NULL);
            CHECK(txt && strstr(txt, "hd_rumble = auto") && !strstr(txt, "SDL") &&
                  strstr(txt, "# hd alias apply") && strstr(txt, "shadows = off"));
            free(txt);
            txt = NULL;
        }
        // Discard drops a pending change
        prefs_step(3, hd, 1, 0);   // Auto -> Off
        CHECK(prefs_pending(3, hd) && !strcmp(prefs_value(3, hd, b, sizeof b), "Off"));
        prefs_discard();
        CHECK(!prefs_pending(3, hd) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(3, hd, b, sizeof b), "Auto"));
        // Restore defaults stages Auto and Apply writes it; resetting again when already Auto stages nothing
        {
            const char *ini = "# hd reset\nhd_rumble = off\n";
            CHECK(!write_file_atomic(p, ini, strlen(ini)));
            prefs_load();
            prefs_position(3, hd, &pos, &cnt);
            CHECK(pos == 1 && cnt == 2 && !strcmp(prefs_value(3, hd, b, sizeof b), "Off"));
            prefs_reset_tab(3);
            CHECK(!strcmp(prefs_value(3, hd, b, sizeof b), "Auto") && prefs_pending(3, hd) &&
                  prefs_pending_count() == 1);
            CHECK(prefs_apply() == 1 && !prefs_pending(3, hd) && prefs_pending_count() == 0);
            free(txt);
            txt = read_file(p, NULL);
            CHECK(txt && strstr(txt, "hd_rumble = auto") && strstr(txt, "# hd reset"));
            free(txt);
            txt = NULL;
            prefs_reset_tab(3);
            CHECK(!prefs_pending(3, hd) && prefs_pending_count() == 0);
        }
    }
    // EN/ES parity for the new row, choices and help in both the runtime and launcher tables
    const LocaleEntry *r_hd = locale_find_key("row.hd_rumble");
    const LocaleEntry *h_hd = locale_find_key("help.HD_RUMBLE");
    const LocaleEntry *c_auto = locale_find_key("choice.auto");
    const LocaleEntry *c_off = locale_find_key("choice.off");
    CHECK(r_hd && !strcmp(r_hd->en, "HD rumble") && !strcmp(r_hd->es, "Vibración HD"));
    CHECK(c_auto && !strcmp(c_auto->en, "Auto") && !strcmp(c_auto->es, "Automático"));
    CHECK(c_off && !strcmp(c_off->en, "Off") && !strcmp(c_off->es, "No"));
    CHECK(h_hd && hd_row && !strcmp(h_hd->en, hd_row->desc) && strstr(h_hd->es, "vibración HD") &&
          strstr(h_hd->es, "DualSense") && strstr(h_hd->es, "Aplicar"));
    CHECK(r_hd && h_hd &&
          !strstr(r_hd->en, " - ") && !strstr(r_hd->es, " - ") &&
          !strstr(h_hd->en, " - ") && !strstr(h_hd->es, " - ") &&
          !strstr(h_hd->en, "\xE2\x80\x94") && !strstr(h_hd->en, "\xE2\x80\x93") &&
          !strstr(h_hd->es, "\xE2\x80\x94") && !strstr(h_hd->es, "\xE2\x80\x93") &&
          !strstr(h_hd->en, "\xC2\xB7") && !strstr(h_hd->es, "\xC2\xB7"));
    CHECK(!strcmp(ui_key_name(UI_LABEL_HD_RUMBLE), "schema.label.hd_rumble") &&
          r_hd && !strcmp(ui_en_text(UI_LABEL_HD_RUMBLE), r_hd->en) &&
          !strcmp(ui_es_text(UI_LABEL_HD_RUMBLE), r_hd->es));
    CHECK(!strcmp(ui_key_name(UI_HELP_HD_RUMBLE), "schema.help.hd_rumble") &&
          h_hd && !strcmp(ui_en_text(UI_HELP_HD_RUMBLE), h_hd->en) &&
          !strcmp(ui_es_text(UI_HELP_HD_RUMBLE), h_hd->es));
    test_language = "en-US";
    CHECK(!menu_spanish() && !strcmp(menu_label("HD rumble"), "HD rumble") &&
          !strcmp(menu_help("CRAFTED_HD_RUMBLE", "fallback"), "fallback"));
    test_language = "es";
    CHECK(menu_spanish() && !strcmp(menu_label("HD rumble"), "Vibración HD"));
    CHECK(!strcmp(menu_label("Auto"), "Automático") && !strcmp(menu_label("Off"), "No"));
    const char *hd_es_help = menu_help("CRAFTED_HD_RUMBLE", NULL);
    CHECK(hd_es_help && strstr(hd_es_help, "vibración HD") && strstr(hd_es_help, "Aplicar"));
    test_language = "en-US";
    // Launcher Spanish rendering of the row, choices and help
    g_ui_test_langid = 0x0C0A;
    g_ui_lang = UI_LANG_ES;
    {
        static const char *const hd_es_cases[2][2] = {{"auto", "Automático"}, {"off", "No"}};
        for (int k = 0; k < 2; k++) {
            char ini[128];
            int len = snprintf(ini, sizeof ini, "# hd es\nhd_rumble = %s\n", hd_es_cases[k][0]);
            CHECK(!write_file_atomic(p, ini, (size_t)len));
            prefs_load();
            int hd_es = find(3, "Vibración HD");
            CHECK(hd_es >= 0 && !strcmp(prefs_label(3, hd_es), "Vibración HD") &&
                  !strcmp(prefs_value(3, hd_es, b, sizeof b), hd_es_cases[k][1]) && !prefs_pending(3, hd_es));
            if (k == 0 && hd_es >= 0) {
                char eh[600];
                const char *es_help = prefs_help(3, hd_es, eh, sizeof eh);
                CHECK(strstr(es_help, "Usa la vibración HD de DualSense por USB o Bluetooth") &&
                      !strstr(es_help, "Se aplica con Aplicar.") && !strstr(es_help, "Takes effect on Apply."));
            }
        }
    }
    // ---- CRAFTED_MODS: config helpers (cfg_defaults.h / cfg.h), F1 row on General, six-language locale parity and launcher
    g_ui_test_langid = 0x0409;
    g_ui_lang = UI_LANG_EN;
    test_language = "en-US";
    prefs_discard();
    txt = NULL;
    CHECK(!strcmp(cfg_default_of("CRAFTED_MODS"), "off"));
    static const struct { const char *in, *canon; } mods_cfg_cases[] = {
        {NULL, "off"}, {"", "off"}, {"off", "off"}, {"OFF", "off"}, {"Off", "off"}, {"0", "off"},
        {"false", "off"}, {"FALSE", "off"}, {"on", "on"}, {"ON", "on"}, {"On", "on"}, {"1", "on"},
        {"true", "on"}, {"TRUE", "on"}, {"banana", "on"},
    };
    for (unsigned i = 0; i < sizeof mods_cfg_cases / sizeof *mods_cfg_cases; i++)
        CHECK(!strcmp(cfg_mods_normalize(mods_cfg_cases[i].in), mods_cfg_cases[i].canon));
    const Row *mods_row = NULL;
    int mods_schema_row = -1;
    for (int k = 0; k < settings_tabs[TAB_GENERAL].n; k++)
        if (!strcmp(settings_tabs[TAB_GENERAL].rows[k].key, "CRAFTED_MODS")) {
            mods_row = &settings_tabs[TAB_GENERAL].rows[k];
            mods_schema_row = k;
        }
    static const char *const mods_desc =
        "Loads optional romfs file overrides from profile/mods/ in alphabetical order. Disabled by default. "
        "Takes effect on restart.";
    int mods = find(4, "Mod loader");
    CHECK(mods_row != NULL && mods_schema_row >= 0 && mods >= 0 &&
          mods_row == &settings_tabs[TAB_GENERAL].rows[mods_schema_row] &&
          !strcmp(mods_row->label, prefs_label(4, mods)));
    CHECK(settings_tabs[TAB_GENERAL].n == 9 && settings_tabs[TAB_GENERAL].n <= ROWS_MAX && ROWS_MAX == 16 &&
          !strcmp(settings_tabs[TAB_GENERAL].rows[settings_tabs[TAB_GENERAL].n - 1].label, "Restore defaults"));
    if (mods_row) {
        CHECK(!strcmp(mods_row->label, "Mod loader") && mods_row->choices == onoff_choices && mods_row->n == 2);
        CHECK(mods_row->restart == 1 && !mods_row->apply && !mods_row->act && mods_row->bind == 0);
        CHECK(!strcmp(mods_row->desc, mods_desc));
        CHECK(!strstr(mods_row->desc, " - ") && !strstr(mods_row->desc, "\xE2\x80\x94") &&
              !strstr(mods_row->desc, "\xE2\x80\x93") && !strstr(mods_row->desc, "\xC2\xB7"));
        CHECK(!strcmp(onoff_choices[0].value, "on") && !strcmp(onoff_choices[0].name, "On") &&
              !strcmp(onoff_choices[1].value, "off") && !strcmp(onoff_choices[1].name, "Off"));
    }
    // Runtime and launcher locale tables: "Mod loader" and its help in all six languages, identical across both
    const LocaleEntry *r_mods = locale_find_key("row.mod_loader");
    const LocaleEntry *h_mods = locale_find_key("help.MODS");
    CHECK(r_mods && h_mods && r_mods->en && h_mods->en);
    if (r_mods && h_mods) {
        CHECK(!strcmp(r_mods->en, "Mod loader") && !strcmp(r_mods->es, "Cargador de mods"));
        CHECK(mods_row && !strcmp(h_mods->en, mods_row->desc));
        CHECK(!strcmp(ui_key_name(UI_LABEL_MOD_LOADER), "schema.label.mod_loader") &&
              !strcmp(ui_key_name(UI_HELP_MOD_LOADER), "schema.help.mod_loader"));
        CHECK(!strcmp(ui_en_text(UI_LABEL_MOD_LOADER), r_mods->en) &&
              !strcmp(ui_en_text(UI_HELP_MOD_LOADER), h_mods->en));
        int mods_empty = 0, mods_forbidden = 0, mods_same = 0, mods_table_diff = 0;
        for (int l = 0; l < LOCALE_COUNT; l++) {
            const char *lr = locale_pick(r_mods, l, NULL);
            const char *lh = locale_pick(h_mods, l, NULL);
            const char *ur = ui_lang_text(l, UI_LABEL_MOD_LOADER);
            const char *uh = ui_lang_text(l, UI_HELP_MOD_LOADER);
            if (!lr || !*lr || !lh || !*lh || !ur || !*ur || !uh || !*uh) mods_empty++;
            const char *all[4] = {lr ? lr : "", lh ? lh : "", ur ? ur : "", uh ? uh : ""};
            for (int a = 0; a < 4; a++)
                if (strstr(all[a], "\xE2\x80\x94") || strstr(all[a], "\xE2\x80\x93") ||
                    strstr(all[a], " - ") || strstr(all[a], "\xC2\xB7"))
                    mods_forbidden++;
            if (strcmp(lr ? lr : "", ur ? ur : "") || strcmp(lh ? lh : "", uh ? uh : "")) mods_table_diff++;
            if (l != LOCALE_EN && (!strcmp(lr ? lr : "", r_mods->en) || !strcmp(lh ? lh : "", h_mods->en))) mods_same++;
            if (!strstr(lh ? lh : "", "profile/mods/")) mods_forbidden++;
        }
        CHECK(mods_empty == 0 && mods_forbidden == 0 && mods_same == 0 && mods_table_diff == 0);
    }
    test_language = "en-US";
    CHECK(!menu_spanish() && !strcmp(menu_label("Mod loader"), "Mod loader") &&
          !strcmp(menu_help("CRAFTED_MODS", "fallback"), "fallback"));
    test_language = "es";
    CHECK(menu_spanish() && !strcmp(menu_label("Mod loader"), "Cargador de mods"));
    const char *mods_es_help = menu_help("CRAFTED_MODS", NULL);
    CHECK(mods_es_help && strstr(mods_es_help, "profile/mods/") && strstr(mods_es_help, "al reiniciar"));
    test_language = "en-US";
    if (mods >= 0) {
        // Launcher: default off, help without the restart tail, toggle to on, Apply persistence, aliases and reset defaults
        const char *ini = "# mods check\nshadows = off\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        pos = -1, cnt = 0;
        prefs_position(4, mods, &pos, &cnt);
        CHECK(pos == 1 && cnt == 2 && !strcmp(prefs_value(4, mods, b, sizeof b), "Off") &&
              !prefs_pending(4, mods));
        char mh[600];
        const char *mhelp = prefs_help(4, mods, mh, sizeof mh);
        CHECK(strstr(mhelp, "Loads optional romfs file overrides from profile/mods/ in alphabetical order.") &&
              strstr(mhelp, "Disabled by default.") && !strstr(mhelp, "Takes effect on restart."));
        prefs_step(4, mods, -1, 0);   // Off -> On
        CHECK(!strcmp(prefs_value(4, mods, b, sizeof b), "On") && prefs_pending(4, mods) &&
              prefs_pending_count() == 1);
        prefs_step(4, mods, 1, 0);    // On -> Off: back to the value in use
        CHECK(!strcmp(prefs_value(4, mods, b, sizeof b), "Off") && !prefs_pending(4, mods));
        prefs_step(4, mods, 1, 1);    // wrap Off -> On
        CHECK(!strcmp(prefs_value(4, mods, b, sizeof b), "On") && prefs_pending(4, mods));
        CHECK(prefs_apply() == 1 && prefs_pending_count() == 0);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "mods = on") && strstr(txt, "# mods check") && strstr(txt, "shadows = off"));
        free(txt);
        txt = NULL;
        prefs_load();   // persists across a fresh load
        prefs_position(4, mods, &pos, &cnt);
        CHECK(pos == 0 && cnt == 2 && !strcmp(prefs_value(4, mods, b, sizeof b), "On") &&
              !prefs_pending(4, mods));
        static const struct { const char *lines, *label; int idx; } mods_ini_cases[] = {
            {"shadows = off\n", "Off", 1},
            {"mods =\n", "Off", 1},
            {"mods = off\n", "Off", 1},
            {"mods = OFF\n", "Off", 1},
            {"mods = 0\n", "Off", 1},
            {"mods = false\n", "Off", 1},
            {"mods = on\n", "On", 0},
            {"mods = ON\n", "On", 0},
            {"mods = 1\n", "On", 0},
            {"mods = true\n", "On", 0},
        };
        for (unsigned i = 0; i < sizeof mods_ini_cases / sizeof *mods_ini_cases; i++) {
            char mini[160];
            int io = snprintf(mini, sizeof mini, "# mods alias check\n%s", mods_ini_cases[i].lines);
            CHECK(!write_file_atomic(p, mini, (size_t)io));
            prefs_load();
            prefs_position(4, mods, &pos, &cnt);
            CHECK(pos == mods_ini_cases[i].idx && cnt == 2 && !prefs_pending(4, mods) &&
                  !strcmp(prefs_value(4, mods, b, sizeof b), mods_ini_cases[i].label));
        }
        {
            const char *rini = "# mods reset\nmods = on\n";
            CHECK(!write_file_atomic(p, rini, strlen(rini)));
            prefs_load();
            prefs_position(4, mods, &pos, &cnt);
            CHECK(pos == 0 && !strcmp(prefs_value(4, mods, b, sizeof b), "On"));
            prefs_reset_tab(4);
            CHECK(!strcmp(prefs_value(4, mods, b, sizeof b), "Off") && prefs_pending(4, mods) &&
                  prefs_pending_count() == 1);
            CHECK(prefs_apply() == 1 && !prefs_pending(4, mods) && prefs_pending_count() == 0);
            free(txt);
            txt = read_file(p, NULL);
            CHECK(txt && strstr(txt, "mods = off") && strstr(txt, "# mods reset"));
            free(txt);
            txt = NULL;
            prefs_reset_tab(4);
            CHECK(!prefs_pending(4, mods) && prefs_pending_count() == 0);
        }
    }
    // Launcher rendering of the row, its Off default and help in all six languages
    static const unsigned short mods_langids[UI_LANG_COUNT] = {0x0409, 0x0C0A, 0x040C, 0x0407, 0x0410, 0x0816};
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        g_ui_test_langid = mods_langids[l];
        g_ui_lang = l;
        const char *lini = "# mods locale\nshadows = off\n";
        CHECK(!write_file_atomic(p, lini, strlen(lini)));
        prefs_load();
        const char *label = r_mods ? locale_pick(r_mods, l, NULL) : "";
        int r = find(4, label);
        char lh[600];
        const char *lhelp = r >= 0 ? prefs_help(4, r, lh, sizeof lh) : "";
        const char *off = ui_lang_text(l, UI_OFF);
        CHECK(r >= 0 && !strcmp(prefs_label(4, r), label) &&
              !strcmp(prefs_value(4, r, b, sizeof b), off) && !prefs_pending(4, r));
        CHECK(*lhelp && strstr(lhelp, "profile/mods/") != NULL &&
              !strstr(lhelp, "\xE2\x80\x94") && !strstr(lhelp, "\xE2\x80\x93") &&
              !strstr(lhelp, " - ") && !strstr(lhelp, "\xC2\xB7"));
    }
    g_ui_test_langid = 0x0409;
    g_ui_lang = UI_LANG_EN;
    test_language = "en-US";
    prefs_discard();
    prefs_load();

    // Layout math, range-vs-discrete classification, and RecompLauncher card text length/hygiene.
    {
        UiSettingsLayout l0 = ui_settings_layout(104, 80, 1150, 616, 0);
        UiSettingsLayout l1 = ui_settings_layout(104, 80, 1150, 616, 1);
        UiSettingsLayout l2 = ui_settings_layout(104, 80, 1150, 616, 2);
        CHECK(l1.area_h == l0.area_h && l2.area_h == l0.area_h);
        CHECK(l1.notice_h == 38.0f && l2.notice_h == 56.0f && l0.notice_h == 0.0f);
        CHECK(l1.area_y + l1.area_h + 8.0f <= l1.notice_y);
        CHECK(l2.area_y + l2.area_h + 8.0f <= l2.notice_y);
        CHECK(l1.notice_y + l1.notice_h + 10.0f <= l1.footer_y);
        CHECK(l2.notice_y + l2.notice_h + 10.0f <= l2.footer_y);
        CHECK(l2.footer_y + l2.footer_h <= 80.0f + 616.0f);
        float cards_bot = l2.area_y + 4.0f * l2.launcher_card_h + 3.0f * l2.launcher_card_gap;
        CHECK(cards_bot <= l2.area_y + l2.area_h && cards_bot + 8.0f <= l2.notice_y);

        UiControlsSplit wide = ui_controls_split(128, 224, 1102, 342);
        CHECK(!wide.stacked && wide.left_w > 500.0f && wide.right_w > 400.0f);
        CHECK(wide.left_x + wide.left_w + 18.0f == wide.right_x);
        CHECK(wide.right_x + wide.right_w == 128.0f + 1102.0f);
        UiControlsSplit narrow = ui_controls_split(0, 0, 720, 480);
        CHECK(narrow.stacked && narrow.left_w == 720.0f && narrow.right_w == 720.0f);

        // Numeric/percent rows and >5-choice lists use slider bars; short discrete toggles/modes use dots.
        int r;
        CHECK((r = find(1, "Sharpening")) >= 0 && prefs_is_range(1, r) == 1);
        CHECK((r = find(1, "FSR sharpness")) >= 0 && prefs_is_range(1, r) == 1);
        CHECK((r = find(1, "3D render scale")) >= 0 && prefs_is_range(1, r) == 1);
        CHECK((r = find(1, "Brightness")) >= 0 && prefs_is_range(1, r) == 1);
        CHECK((r = find(1, "Saturation")) >= 0 && prefs_is_range(1, r) == 1);
        CHECK((r = find(3, "Left stick dead zone")) >= 0 && prefs_is_range(3, r) == 1);
        CHECK((r = find(3, "Right stick dead zone")) >= 0 && prefs_is_range(3, r) == 1);
        CHECK((r = find(1, "Upscaler")) >= 0 && prefs_is_range(1, r) == 0);
        CHECK((r = find(1, "Anti-aliasing")) >= 0 && prefs_is_range(1, r) == 0);
        CHECK((r = find(1, "Shadows")) >= 0 && prefs_is_range(1, r) == 0);
        CHECK((r = find(3, "Rumble")) >= 0 && prefs_is_range(3, r) == 0);

        for (int l = 0; l < UI_LANG_COUNT; l++) {
            const char *s = ui_lang_text(l, UI_UPDATES_BY_RECOMPLAUNCHER);
            CHECK(s && *s && strlen(s) <= 30 &&
                  !strstr(s, "\xE2\x80\x94") && !strstr(s, "\xE2\x80\x93") &&
                  !strstr(s, " - ") && !strstr(s, "\xC2\xB7"));
        }

        for (int l = 0; l < UI_LANG_COUNT; l++) {
            const char *s = ui_lang_text(l, UI_UPDATES_BY_RECOMPLAUNCHER);
            CHECK(s && *s && strlen(s) <= 30 &&
                  !strstr(s, "\xE2\x80\x94") && !strstr(s, "\xE2\x80\x93") &&
                  !strstr(s, " - ") && !strstr(s, "\xC2\xB7"));
        }

        // Gamepad visualizer pure helpers (deadzone, right-stick inversion, glyphs, slot selection, rumble scaling).
        PadStickOut dz0 = pad_apply_deadzone(0.14f, 0.0f, 0.15f);
        CHECK(!dz0.active && dz0.x == 0.0f && dz0.y == 0.0f && dz0.mag == 0.0f);
        PadStickOut dz1 = pad_apply_deadzone(0.6f, 0.0f, 0.2f);
        CHECK(dz1.active && dz1.x > 0.49f && dz1.x < 0.51f && dz1.y == 0.0f && dz1.mag > 0.49f && dz1.mag < 0.51f);
        PadStickOut dzc = pad_apply_deadzone(1.5f, 0.0f, 0.2f);
        CHECK(dzc.active && dzc.mag <= 1.0001f && dzc.x <= 1.0001f);
        PadStickOut inv_x = pad_apply_right_invert(dz1, 1, 0);
        CHECK(inv_x.x < -0.49f && inv_x.y == 0.0f);
        PadStickOut inv_xy = pad_apply_right_invert((PadStickOut){0.4f, -0.3f, 0.5f, 1}, 1, 1);
        CHECK(inv_xy.x == -0.4f && inv_xy.y == 0.3f);

        CHECK(pad_resolve_glyph_style("switch", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_STYLE_NINTENDO);
        CHECK(pad_resolve_glyph_style("dualsense", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_STYLE_PLAYSTATION);
        CHECK(pad_resolve_glyph_style("xbox", SDL_GAMEPAD_TYPE_PS5) == PAD_STYLE_XBOX);
        CHECK(pad_resolve_glyph_style("steamdeck", SDL_GAMEPAD_TYPE_PS5) == PAD_STYLE_XBOX);
        CHECK(pad_resolve_glyph_style("generic", SDL_GAMEPAD_TYPE_PS5) == PAD_STYLE_GENERIC);
        CHECK(pad_resolve_glyph_style("auto", SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) == PAD_STYLE_NINTENDO);
        CHECK(pad_resolve_glyph_style("auto", SDL_GAMEPAD_TYPE_PS5) == PAD_STYLE_PLAYSTATION);
        CHECK(pad_resolve_glyph_style("auto", SDL_GAMEPAD_TYPE_XBOX360) == PAD_STYLE_XBOX);
        CHECK(pad_resolve_glyph_style("auto", SDL_GAMEPAD_TYPE_STANDARD) == PAD_STYLE_GENERIC);
        CHECK(pad_resolve_glyph_style("nintendo", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_STYLE_NINTENDO);
        CHECK(pad_resolve_glyph_style("playstation", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_STYLE_PLAYSTATION);

        // Hardware shell selection (Auto by SDL type + explicit glyph overrides) & layout anchor bounds.
        CHECK(pad_resolve_shell_kind("auto", SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) == PAD_SHELL_NINTENDO);
        CHECK(pad_resolve_shell_kind("auto", SDL_GAMEPAD_TYPE_PS4) == PAD_SHELL_PLAYSTATION);
        CHECK(pad_resolve_shell_kind("auto", SDL_GAMEPAD_TYPE_PS5) == PAD_SHELL_PLAYSTATION);
        CHECK(pad_resolve_shell_kind("auto", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_SHELL_XBOX);
        CHECK(pad_resolve_shell_kind("auto", SDL_GAMEPAD_TYPE_UNKNOWN) == PAD_SHELL_XBOX);
        CHECK(pad_resolve_shell_kind("switch", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_SHELL_NINTENDO);
        CHECK(pad_resolve_shell_kind("nintendo", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_SHELL_NINTENDO);
        CHECK(pad_resolve_shell_kind("dualsense", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_SHELL_PLAYSTATION);
        CHECK(pad_resolve_shell_kind("playstation", SDL_GAMEPAD_TYPE_XBOXONE) == PAD_SHELL_PLAYSTATION);
        CHECK(pad_resolve_shell_kind("xbox", SDL_GAMEPAD_TYPE_PS5) == PAD_SHELL_XBOX);
        for (int s = 0; s < PAD_SHELL_COUNT; s++) {
            const PadShellLayout *L = &PAD_SHELL_LAYOUTS[s];
            CHECK(L->ls_x > 0.0f && L->ls_x < 1.0f && L->ls_y > 0.0f && L->ls_y < 1.0f && L->ls_r > 0.0f);
            CHECK(L->rs_x > 0.0f && L->rs_x < 1.0f && L->rs_y > 0.0f && L->rs_y < 1.0f && L->rs_r > 0.0f);
            CHECK(L->dpad_x > 0.0f && L->dpad_x < 1.0f && L->dpad_y > 0.0f && L->dpad_y < 1.0f);
            CHECK(L->face_x > 0.0f && L->face_x < 1.0f && L->face_y > 0.0f && L->face_y < 1.0f);
            CHECK(L->back_x > 0.0f && L->back_x < 1.0f && L->start_x > 0.0f && L->start_x < 1.0f);
            CHECK(L->lb_x > 0.0f && L->rb_x < 1.0f && L->lt_x > 0.0f && L->rt_x < 1.0f);
            if (s == PAD_SHELL_PLAYSTATION) CHECK(L->touch_w > 0.0f && L->touch_h > 0.0f && L->ls_y == L->rs_y);
            else CHECK(L->touch_w == 0.0f && L->ls_y < L->rs_y);
        }

        CHECK(pad_select_index(0, 0, 0) == -1);
        CHECK(pad_select_index(3, 0, 2) == 2);
        CHECK(pad_select_index(3, 0, 9) == 0);
        CHECK(pad_select_index(3, 2, 0) == 1);
        CHECK(pad_select_index(2, 4, 1) == 1);

        uint16_t lo0 = 1, hi0 = 1, lo50 = 0, hi50 = 0, lo100 = 0, hi100 = 0, lo150 = 0, hi150 = 0;
        CHECK(pad_rumble_strength(0, &lo0, &hi0) == 0 && lo0 == 0 && hi0 == 0);
        CHECK(pad_rumble_strength(50, &lo50, &hi50) == 1 && lo50 > 0 && hi50 > 0);
        CHECK(pad_rumble_strength(100, &lo100, &hi100) == 1 && lo100 > lo50 && hi100 > hi50);
        CHECK(pad_rumble_strength(150, &lo150, &hi150) == 1 && lo150 == 65535 && hi150 > hi100);

        // prefs_shown_value reflects staged (unapplied) edits immediately for the live tester.
        int ldz = find(3, "Left stick dead zone");
        CHECK(ldz >= 0);
        const char *old_dz = prefs_shown_value("CRAFTED_LEFT_DEADZONE");
        prefs_step(3, ldz, 1, 1);
        CHECK(strcmp(prefs_shown_value("CRAFTED_LEFT_DEADZONE"), old_dz) != 0);
        prefs_discard();

        // Pad escape chord state machine (LB + RB held >= 700 ms fires once; release resets).
        PadEscapeHold eh = {0};
        CHECK(pad_escape_hold_update(&eh, 1, 0, 1000, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 1000, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 1699, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 1700, 700) == 1);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 2000, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 0, 1, 2100, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 2200, 700) == 0);
        CHECK(pad_escape_hold_update(&eh, 1, 1, 2900, 700) == 1);
        CHECK(pad_flag_on("0") == 0 && pad_flag_on("off") == 0 && pad_flag_on("FALSE") == 0 && pad_flag_on("no") == 0);
        CHECK(pad_flag_on("1") == 1 && pad_flag_on("on") == 1 && pad_flag_on("true") == 1);

        SDL_FRect rbr = pad_rumble_button_rect(763.0f, 224.0f, 467.0f, 342.0f, 126.0f);
        CHECK(rbr.x == 1090.0f && rbr.y == 528.0f && rbr.w == 126.0f && rbr.h == 28.0f);

        // prefs.c vs cfg_bool() parity for CRAFTED_AUDIO / CRAFTED_ASSUME_FOCUS / CRAFTED_MOUSE_CAMERA / CRAFTED_FULLSCREEN.
        int aud_vol = find(2, "Master volume");
        CHECK(aud_vol >= 0);
        static const char *const off_vals[] = {"0", "off", "OFF", "false", "no"};
        for (unsigned i = 0; i < sizeof off_vals / sizeof *off_vals; i++) {
            putenv_kv("CRAFTED_AUDIO", off_vals[i]);
            CHECK(prefs_unused(2, aud_vol) != NULL);
        }
        static const char *const on_vals[] = {"1", "on", "true"};
        for (unsigned i = 0; i < sizeof on_vals / sizeof *on_vals; i++) {
            putenv_kv("CRAFTED_AUDIO", on_vals[i]);
            CHECK(prefs_unused(2, aud_vol) == NULL);
        }
        putenv_kv("CRAFTED_AUDIO", NULL);

        int bg_in = find(4, "Gamepad in background");
        if (bg_in >= 0) {
            putenv_kv("CRAFTED_ASSUME_FOCUS", "off");
            prefs_load();
            CHECK(prefs_unused(4, bg_in) != NULL);
            putenv_kv("CRAFTED_ASSUME_FOCUS", NULL);
            prefs_load();
        }
        int ws_row = find(0, "Window size");
        if (ws_row >= 0) {
            putenv_kv("CRAFTED_WINDOW_MODE", NULL);
            putenv_kv("CRAFTED_FULLSCREEN", "on");
            prefs_load();
            CHECK(prefs_unused(0, ws_row) != NULL);
            putenv_kv("CRAFTED_FULLSCREEN", "off");
            prefs_load();
            CHECK(prefs_unused(0, ws_row) == NULL);
            putenv_kv("CRAFTED_FULLSCREEN", NULL);
            prefs_load();
        }

        static const UiKey pad_keys[] = {
            UI_PAD_TEST_TITLE, UI_PAD_CONNECTED, UI_PAD_DISCONNECTED, UI_PAD_EMPTY_HINT, UI_PAD_GENERIC_BADGE,
            UI_PAD_SLOT_FMT, UI_PAD_DEADZONE_FMT, UI_PAD_TEST_RUMBLE, UI_PAD_RUMBLE_OFF, UI_PAD_NO_RUMBLE,
            UI_PAD_RAW_AXES, UI_PAD_RAW_BUTTONS, UI_PAD_INVERTED_TAG,
            UI_PAD_TEST_ESCAPE_HINT, UI_DLSS_BY_RECOMPLAUNCHER, UI_RL_SETTINGS_SHARED_NOTE,
        };
        for (unsigned i = 0; i < sizeof pad_keys / sizeof *pad_keys; i++)
            for (int l = 0; l < UI_LANG_COUNT; l++) {
                const char *s = ui_lang_text(l, pad_keys[i]);
                CHECK(s && *s && !strstr(s, "\xE2\x80\x94") && !strstr(s, "\xE2\x80\x93") &&
                      !strstr(s, " - ") && !strstr(s, "\xC2\xB7"));
            }
    }

    printf(fails ? "%d failed\n" : "Launcher settings tests passed\n", fails);
    return fails != 0;
}
