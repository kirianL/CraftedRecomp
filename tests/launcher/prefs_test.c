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
    // The schema rows: preset selector first on Graphics (13 rows fit ROWS_MAX), scene scale steps up to 200%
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
          preset_row->bind == 0 && preset_row->choices == preset_choices && preset_row->n == 4);
    CHECK(!strcmp(preset_row->label, "Graphics preset") && strstr(preset_row->desc, "Takes effect on Apply.") &&
          strstr(preset_row->desc, "Custom"));
    static const char *const preset_values[4] = {"low", "balanced", "high", "ultra"};
    static const char *const preset_names[4] = {"Low", "Balanced", "High", "Ultra"};
    for (int k = 0; k < 4; k++)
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
    // ---- GPU tier presets: cfg_defaults.h table and helpers
    CHECK(CFG_PRESET_COUNT == 4 && !strcmp(cfg_presets[0].name, "low") && !strcmp(cfg_presets[1].name, "balanced") &&
          !strcmp(cfg_presets[2].name, "high") && !strcmp(cfg_presets[3].name, "ultra"));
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
    CHECK(cfg_preset_match(cfg_default_of("CRAFTED_SCENE_SCALE"), cfg_default_of("CRAFTED_UPSCALER"),
                           cfg_default_of("CRAFTED_AA"), cfg_default_of("CRAFTED_DOF"),
                           cfg_default_of("CRAFTED_SHADOWS"), cfg_default_of("CRAFTED_BLOOM"),
                           cfg_default_of("CRAFTED_DYNAMIC_RES")) == 1);
    CHECK(cfg_preset_find("LOW") == 0 && cfg_preset_find("balanced") == 1 && cfg_preset_find("High") == 2 &&
          cfg_preset_find("ultra") == 3 && cfg_preset_find("custom") == -1 && cfg_preset_find("banana") == -1 &&
          cfg_preset_find(NULL) == -1);
    for (int k = 0; k < CFG_PRESET_COUNT; k++) {
        const CfgPreset *pr = &cfg_presets[k];
        CHECK(cfg_preset_match(pr->scene_scale, pr->upscaler, pr->aa, pr->dof, pr->shadows, pr->bloom,
                               pr->dynamic_res) == k);
    }
    CHECK(cfg_preset_match("100", "FSR", "FXAA", "OFF", "ON", "ON", "0") == 1);
    CHECK(cfg_preset_match("150%", "fsr3", "SMAA 1x", "on", "1", "true", "false") == 3);
    CHECK(cfg_preset_match("75", "", "0", "off", "0", "off", "on") == 0);
    CHECK(cfg_preset_match("100", "fsr", "fxaa", "full", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("99", "fsr", "fxaa", "off", "on", "on", "0") == -1);
    CHECK(cfg_preset_match("75", "fsr", "off", "off", "off", "off", "0") == -1);
    // Spanish strings for the preset row and Custom
    test_language = "es";
    CHECK(!strcmp(menu_label("Graphics preset"), "Preajuste gráfico"));
    CHECK(!strcmp(menu_label("Low"), "Baja") && !strcmp(menu_label("Balanced"), "Equilibrado") &&
          !strcmp(menu_label("High"), "Alto") && !strcmp(menu_label("Ultra"), "Ultra") &&
          !strcmp(menu_label("Custom"), "Personalizado"));
    const char *preset_es = menu_help("CRAFTED_PRESET", NULL);
    CHECK(preset_es && strstr(preset_es, "Personalizado") && strstr(preset_es, "Aplicar"));
    const char *scale_es = menu_help("CRAFTED_SCENE_SCALE", NULL);
    CHECK(scale_es && strstr(scale_es, "200%"));
    char cbuf[64];
    CHECK(!strcmp(menu_value("Custom", cbuf, sizeof cbuf), "Personalizado") &&
          !strcmp(menu_value("Custom (130%)", cbuf, sizeof cbuf), "Personalizado (130%)") &&
          !strcmp(menu_value("Balanced", cbuf, sizeof cbuf), "Equilibrado"));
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
    // ---- Launcher GPU presets: Custom on a manual mix, every preset stages its seven settings and persists
    CHECK(CFG_PRESET_COUNT == 4);
    {
        const char *ini = "# presets check\nscene_scale = 100\nupscaler = fsr\naa = fxaa\ndof = off\n"
                          "shadows = off\nbloom = off\ndynamic_res = 0\n";
        CHECK(!write_file_atomic(p, ini, strlen(ini)));
        prefs_load();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == -1 && cnt == 4 && !prefs_pending(1, preset) &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
        char ph[600];
        const char *phelp = prefs_help(1, preset, ph, sizeof ph);
        CHECK(strstr(phelp, "Sets the 3D render scale") && !strstr(phelp, "Takes effect on Apply."));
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
        CHECK(pos == 3 && !prefs_pending(1, preset) && prefs_pending_count() == 0);
        // Ultra at the end: stepping forward without wrap stays; with wrap goes to Low
        prefs_step(1, preset, 1, 0);
        CHECK(!prefs_pending(1, preset) && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Ultra"));
        prefs_step(1, preset, 1, 1);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Low") && prefs_pending_count() > 0);
        prefs_discard();
        prefs_position(1, preset, &pos, &cnt);
        CHECK(pos == 3 && prefs_pending_count() == 0);
        // Changing any one dependent setting by hand flips the shown preset to Custom; discard restores Ultra
        const int flip_rows[7] = {scale, up, aa_row, dof_row, sh_row, bl_row, dyn_row};
        const int flip_dirs[7] = {1, -1, 1, -1, 1, 1, 1};   // 150 -> 175 for scale: no preset uses 175
        for (int k = 0; k < 7; k++) {
            prefs_step(1, flip_rows[k], flip_dirs[k], 0);
            CHECK(prefs_pending(1, flip_rows[k]) && prefs_pending_count() == 1);
            prefs_position(1, preset, &pos, &cnt);
            CHECK(pos == -1 && !strcmp(prefs_value(1, preset, b, sizeof b), "Custom"));
            prefs_discard();
            prefs_position(1, preset, &pos, &cnt);
            CHECK(pos == 3 && prefs_pending_count() == 0 && !strcmp(prefs_value(1, preset, b, sizeof b), "Ultra"));
        }
        // 150 -> 125 is exactly High: the selector follows the values between presets too
        prefs_step(1, scale, -1, 0);
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "High") && prefs_pending(1, scale));
        prefs_discard();
        // A manual edit applied on its own persists as Custom and never writes a preset key
        prefs_step(1, scale, 1, 0);    // 150 -> 175: between presets
        CHECK(!strcmp(prefs_value(1, preset, b, sizeof b), "Custom") && prefs_apply() == 1);
        free(txt);
        txt = read_file(p, NULL);
        CHECK(txt && strstr(txt, "scene_scale = 175") && strstr(txt, "upscaler = fsr3") &&
              strstr(txt, "aa = smaa") && strstr(txt, "dof = full") && !strstr(txt, "preset ="));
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
        CHECK(pos == 1 && cnt == 4 && prefs_pending_count() == 0 &&
              !strcmp(prefs_value(1, preset, b, sizeof b), "Balanced"));
    }
    printf(fails ? "%d failed\n" : "Launcher settings tests passed\n", fails);
    return fails != 0;
}
