// Every setting the settings screens show (runtime/settings_schema.c): its cfg key, label, choices, help text, whether
// it is read only at the start, and the hook that puts it in effect. The tabs group them. No drawing and no state:
// the values shown and changed live in settings_model.c; the overlay page is menu.c (opened with F1).
#pragma once
#include <stddef.h>

#include "input.h"

#define N(a) (int)(sizeof a / sizeof *a)

typedef struct { const char *value, *name; } Choice;
typedef struct {
    const char *(*text)(char *buf, size_t cap);
    void (*step)(int d);
    void (*pick)(void);
} Action;
typedef struct {
    const char *key;          // the cfg name
    const char *label;
    const Choice *choices;
    int n;
    const char *desc;         // the help box under the row
    int restart;              // read once: applies at the next start
    void (*apply)(void);      // window thread, after Apply saved the value: puts it in effect; NULL when read where used
    const Action *act;        // an action row: key, choices and n are unused
    int bind;                 // a Controls row: input.c's action bind - 1, its keys and gamepad inputs; else 0
} Row;

// The groups ("tabs") on the host F1 overlay. Map controls, the last, opens from the Controls row.
typedef struct { const char *name; const Row *rows; int n; int controls; } Tab;
extern const Tab settings_tabs[];
#define TAB_MAX 6
enum { TAB_DISPLAY, TAB_GRAPHICS, TAB_AUDIO, TAB_CONTROLS, TAB_GENERAL, TAB_MAP };
#define MAP_ROW 0                       // the Controls tab's Map controls row, which Back on that page returns to
#define ROWS_MAX 16                     // the most rows a tab has; a tab with more rows than fit on the page scrolls
#define ROWS_ALLOC 32                   // the most rows any tab may have, including Map controls
int settings_tab_count(void);           // the groups shown: Debug, the last of them, when turned on

// The choice lists the model and the pages tell apart (row values shown with live state, typed frame limits, ...)
extern const Choice fps_choices[], window_mode_choices[], device_choices[], upscaler_choices[], vsync_choices[],
    overlay_choices[], volume_choices[], dead_choices[], sharpness_choices[], sharpen_choices[], scene_choices[],
    gain_choices[], saturation_choices[], color_choices[], dof_choices[], aa_choices[], onoff_choices[],
    glyphs_choices[], p2_input_choices[], hd_rumble_choices[], preset_choices[];
extern const int fps_choice_count;
extern const Action settings_map_act;      // the Controls tab's Map controls row
extern const Action settings_report_act;   // the General tab's Report a problem row

// The action rows Restore defaults, Map controls and Report a problem (menu.c), which the pages tell apart by these.
void settings_ui_reset_tab(void);
void settings_ui_map_open(void);
void settings_ui_report_problem(void);
