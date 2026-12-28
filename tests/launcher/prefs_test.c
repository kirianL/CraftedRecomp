// The launcher's Settings page model (installer/src/prefs.c) on a profile tests/launcher/prefs_test.py writes: values
// read from settings.ini, a hand-typed frame limit shown as Custom and stepped to the nearest preset, rows with no
// effect, a typed frame limit, Apply keeping comments and other lines, and Restore defaults. Run by prefs_test.py.
#include "launcher.h"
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
static int find(int t, const char *label) { for (int r = 0; r < prefs_rows(t); r++) if (!strcmp(prefs_label(t, r), label)) return r; return -1; }
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    str_copy(g_dir, sizeof g_dir, argv[1]);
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
        {"xbox one", "auto", CFG_GLYPHS_AUTO}, {"123", "auto", CFG_GLYPHS_AUTO},
    };
    for (unsigned i = 0; i < sizeof glyph_cfg_cases / sizeof *glyph_cfg_cases; i++) {
        CHECK(!strcmp(cfg_glyphs_canonical(glyph_cfg_cases[i].in), glyph_cfg_cases[i].canon));
        CHECK(cfg_glyphs_mode(glyph_cfg_cases[i].in) == glyph_cfg_cases[i].mode);
    }
    // The F1 schema row and its six choices, on the Controls tab, applied with ON_APPLY and no restart
    static const char *const glyph_values[6] = {"auto", "xbox", "dualsense", "switch", "steamdeck", "generic"};
    static const char *const glyph_names[6] = {"Auto", "Xbox", "DualSense", "Switch", "Steam Deck", "Generic"};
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
        CHECK(!strcmp(glyph_row->label, "Button glyphs") && glyph_row->choices == glyphs_choices && glyph_row->n == 6);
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
    CHECK(pos == 0 && cnt == 6 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && !prefs_pending(3, glyph));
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
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);   // already at the last choice: stays Generic
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 1);   // wrap to Auto, the value in use: nothing pending
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Auto") && !prefs_pending(3, glyph));
    prefs_step(3, glyph, -1, 1);  // wrap back to Generic
    CHECK(!strcmp(prefs_value(3, glyph, b, sizeof b), "Generic") && prefs_pending(3, glyph));
    prefs_step(3, glyph, -1, 0);   // Generic -> Steam Deck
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
    CHECK(pos == 3 && cnt == 6 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Switch") && !prefs_pending(3, glyph));
    prefs_step(3, glyph, 1, 0);   // Switch -> Steam Deck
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
        {"glyphs = VALVE\n", "Steam Deck", 4}, {"glyphs = generic\n", "Generic", 5}, {"glyphs = NONE\n", "Generic", 5},
    };
    for (unsigned i = 0; i < sizeof glyph_ini_cases / sizeof *glyph_ini_cases; i++) {
        char ini[160];
        int len = snprintf(ini, sizeof ini, "# glyph alias check\n%s", glyph_ini_cases[i].lines);
        CHECK(!write_file_atomic(p, ini, (size_t)len));
        prefs_load();
        prefs_position(3, glyph, &pos, &cnt);
        CHECK(pos == glyph_ini_cases[i].idx && cnt == 6 && !prefs_pending(3, glyph) &&
              !strcmp(prefs_value(3, glyph, b, sizeof b), glyph_ini_cases[i].label));
    }
    // An alias shows its canonical choice, stepping back to it clears the change, and Apply writes the canonical value
    {
        const char *ini = "# alias apply\nshadows = off\nglyphs = PS5\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(3, glyph, &pos, &cnt);
        CHECK(pos == 2 && cnt == 6 && !strcmp(prefs_value(3, glyph, b, sizeof b), "DualSense") && !prefs_pending(3, glyph));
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
        CHECK(pos == 5 && !strcmp(prefs_value(3, glyph, b, sizeof b), "Generic"));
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
    printf(fails ? "%d failed\n" : "Launcher settings tests passed\n", fails);
    return fails != 0;
}
