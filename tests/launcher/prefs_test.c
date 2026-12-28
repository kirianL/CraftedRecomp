// The launcher's Settings page model (installer/src/prefs.c) on a profile tests/launcher/prefs_test.py writes: values
// read from settings.ini, a hand-typed frame limit shown as Custom and stepped to the nearest preset, rows with no
// effect, a typed frame limit, Apply keeping comments and other lines, and Restore defaults. Run by prefs_test.py.
#include "launcher.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
char g_dir[PATH_CAP];
void launcher_log(const char *fmt, ...) { (void)fmt; }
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
    CHECK(fps >= 0 && vol >= 0 && mode >= 0 && size >= 0 && sharp >= 0 && up >= 0);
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
    printf(fails ? "%d failed\n" : "Launcher settings tests passed\n", fails);
    return fails != 0;
}
