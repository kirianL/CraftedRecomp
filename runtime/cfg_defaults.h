// The settings' defaults (cfg.h cfg_default), shared by runtime/cfg.c and the launcher's Settings page
// (installer/src/prefs.c), so both show the same value for a setting settings.ini leaves out. Defaults from TotK Recomp
// runtime/cfg.c's metas table @ afae80c (MIT).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cfg.h"
#include "game_profile.h"

static const struct { const char *name, *def; } cfg_defaults[] = {
    {"CRAFTED_ASYNC_PREEMPT", "2"},     // kernel.c: priority inheritance and disable only (no thread interruption)
    {"CRAFTED_FREE_CORES", "0"},        // kernel.c: 1 lifts the virtual core gate (experiments only)
    {"CRAFTED_TIMER_1MS", "1"},         // main.c: 1 ms system timer resolution
    {"CRAFTED_OPERATION_MODE", "docked"},   // ov_system.c: nn::oe::GetOperationMode
    {"CRAFTED_LANG", "auto"},           // ov_system.c ov_language: auto follows CRAFTED_LOCALE or the user locale
    {"CRAFTED_UI_LANG", "auto"},        // ui_locale.h: interface language (auto, en, es, fr, de, it, pt-br); auto follows the OS UI language
    {"CRAFTED_MODS", "off"},            // mod_loader.c: optional romfs file overrides from profile/mods/, read once at start
    {"CRAFTED_ASSUME_FOCUS", "1"},      // gfx_present.c: keep guest threads running out of focus
    {"CRAFTED_BACKGROUND_INPUT", "0"},  // input.c: 1 reads the gamepad while the window has no focus
    {"CRAFTED_RUMBLE", "100"},          // input.c input_apply_rumble: the gamepad's rumble strength in percent
    {"CRAFTED_HD_RUMBLE", "auto"},      // hd_rumble.c: auto uses DualSense HD rumble when available, off uses standard SDL rumble
    {"CRAFTED_MUSIC_VOLUME", "100"}, {"CRAFTED_VOICE_VOLUME", "100"}, {"CRAFTED_EFFECTS_VOLUME", "100"},
    {"CRAFTED_GAME_VOLUME", "100"}, {"CRAFTED_MOVIE_VOLUME", "100"}, {"CRAFTED_OUTPUT_DEVICE", "0"},
    {"CRAFTED_MOUSE_CAMERA", "0"}, {"CRAFTED_CONTROLLER", "0"},
    {"CRAFTED_GLYPHS", "auto"},         // button glyphs on screen: auto, xbox, dualsense, switch, steamdeck, generic
    {"CRAFTED_P2_INPUT", "auto"},       // player 2 input: auto, gamepad, keyboard, off
    {"CRAFTED_MOUSE_SENSITIVITY", "100"},
    {"CRAFTED_STICK_SENSITIVITY", "100"},
    {"CRAFTED_SCENE_SCALE", "100"}, {"CRAFTED_BRIGHTNESS", "100"}, {"CRAFTED_SATURATION", "100"},
    {"CRAFTED_VOLUME", "100"}, {"CRAFTED_BACKGROUND_MUTE", "0"},
    {"CRAFTED_LEFT_DEADZONE", "10"}, {"CRAFTED_RIGHT_DEADZONE", "10"},
    {"CRAFTED_INVERT_RIGHT_X", "0"}, {"CRAFTED_INVERT_RIGHT_Y", "0"},
    {"CRAFTED_AUDIO", "1"},             // audio_sdl.c: 0 plays no sound in a windowed run (no device opened)
    // Window and present (gfx_present.c, gfx_window_sdl.c)
    // CRAFTED_WINDOW_MODE has no default here: unset, gfx_cfg_window_mode falls back to the older CRAFTED_FULLSCREEN.
    // 1280x720 fits above the taskbar on 1080p laptop screens; the player can pick a larger window or borderless.
    {"CRAFTED_FULLSCREEN", "0"}, {"CRAFTED_WINDOW_SIZE", "1280x720"}, {"CRAFTED_VK_PRESENT", "mailbox"},
    {"CRAFTED_ASPECT", "fit"}, {"CRAFTED_GAME_ASPECT", "auto"}, {"CRAFTED_CAMERA_WIDTH", "100"},
    {"CRAFTED_FPS_LIMIT", "60"},        // frame_rate.c: 60 is Yoshi's native gameplay rate
    {"CRAFTED_FPS_60_NATIVE", "1"},     // frame_rate.c: 0 opts 60 FPS into FR_FIXED pacing
    {"CRAFTED_FPS_OVERLAY", "0"},       // fps_overlay.c: the frame rate in the window's top left corner
    // Rendering resolution (gfx_res.c, vk_texture.c render_scale_of)
    {"CRAFTED_RENDER_SCALE", "100"}, {"CRAFTED_DYNAMIC_RES", "0"},
    {"CRAFTED_UPSCALER", "fsr"}, {"CRAFTED_FSR_SHARPNESS", "80"},   // vk_fsr.c
    {"CRAFTED_DLSS_PRESET", "default"},   // vk_dlss.c
    {"CRAFTED_DOF", "off"},               // frame_rate.c, gfx_res.c, vk_texture.c: off, native, full
    {"CRAFTED_AA", "fxaa"},               // frame_rate.c: fxaa (default), smaa (SMAA 1x), off
    {"CRAFTED_SHADOWS", "on"},            // frame_rate.c: dynamic shadows, on/off
    {"CRAFTED_BLOOM", "on"},              // frame_rate.c: bloom, on/off
    {"CRAFTED_SHARPEN", "0"},             // post-processing: picture sharpening, 0 (off) to 100 percent
    {"CRAFTED_VIGNETTE", "on"},           // post-processing: darkening around the picture edges, on/off
    // Vulkan device and memory (vk_device.c, vk_caps.c, vk_memory.c)
    {"CRAFTED_VK_VALIDATION", "0"}, {"CRAFTED_VK_SUBGROUP_PIN", "1"}, {"CRAFTED_MEMORY", "auto"},
    {"CRAFTED_VMA_BLOCK_MIB", "64"}, {"CRAFTED_TEX_BLOCK_MIB", "64"}, {"CRAFTED_FIX_ZERO", "1"},
    {"CRAFTED_WB_EXACT", "1"}, {"CRAFTED_WB_MERGE", "1"},
    {"CRAFTED_WB_FENCE_LIMIT", "65536"}, {"CRAFTED_MEMX", "1"}, {"CRAFTED_FREEZE_IDLE", "200"},
    // Textures (vk_texture.c, vk_astc.c)
    {"CRAFTED_ASTC", "auto"}, {"CRAFTED_TEX_ALIAS", "1"}, {"CRAFTED_TEX_MEMO", "1"}, {"CRAFTED_ANISO", "game"},
    {"CRAFTED_SHADOW_SCALE", "1"},
    // Replay (vk_exec*.c, vk_sync.c, vk_backend.c)
    {"CRAFTED_REPLAY_ASYNC", "0"}, {"CRAFTED_REPLAY_STATE_CHECK", "0"}, {"CRAFTED_REPLAY_CHUNKS", "0"},
    {"CRAFTED_REPLAY_CHUNK_DRAWS", "128"}, {"CRAFTED_REPLAY_SKEW_US", "0"}, {"CRAFTED_REPLAY_WORKERS", "0"},
    {"CRAFTED_SPLIT_DRAWS", "64"}, {"CRAFTED_SPLIT_US", "1000"}, {"CRAFTED_ADDR_REPORT", "0"},
    {"CRAFTED_PUSH_STAGE", "vs"}, {"CRAFTED_UBO_SNAPSHOT", "1"},
    {"CRAFTED_BARRIER_MERGE", "0"}, {"CRAFTED_FIX_C0", "1"}, {"CRAFTED_PUSH_SKIP", "1"}, {"CRAFTED_VB_USED", "1"},
    {"CRAFTED_BIND_INC", "1"}, {"CRAFTED_BIND_SKIP", "1"}, {"CRAFTED_SHADER_MEMO", "1"},
    // Pipelines (vk_pipeline.c)
    {"CRAFTED_DESC_TEMPLATE", "1"}, {"CRAFTED_PIPE_MEMO", "1"}, {"CRAFTED_PIPE_PREBUILD", "1"},
    {"CRAFTED_PIPE_SKIP", "fullscreen"}, {"CRAFTED_PIPE_WAIT", "default"}, {"CRAFTED_SHADER_REDUCED", "1"},
};

// The Steam Deck handheld profile: a solid 60 FPS at the Deck's 800p 16:10 screen. The Steam Deck preset and the
// Linux Steam Deck defaults below share these values, so auto-detection selects the same profile as the preset.
#define CFG_STEAMDECK_SCENE_SCALE "80"
#define CFG_STEAMDECK_UPSCALER "fsr"
#define CFG_STEAMDECK_AA "fxaa"
#define CFG_STEAMDECK_DOF "off"
#define CFG_STEAMDECK_SHADOWS "on"
#define CFG_STEAMDECK_BLOOM "on"
#define CFG_STEAMDECK_DYNAMIC_RES "0"

// ---- Steam Deck
#ifdef __linux__
// On a Steam Deck these replace the defaults above; the environment and settings.ini still win (cfg_value). The
// Deck's screen is 1280x800: borderless covers it (in Game Mode gamescope shows the window over the whole screen, in
// Desktop Mode the window covers the monitor), and the present letterboxes the 16:9 picture into it
// (gfx_present.c gfx_fit_rect). Handheld console mode has the game render at the console's handheld 1280x720, the size
// the 16:9 picture is shown at on that screen (gfx_res.c out_scale_of), where docked renders for 1080 and is scaled down.
// The graphics defaults match the Steam Deck preset. They are defaults only: reading them never writes settings.ini,
// so an existing profile keeps its own values.
static const struct { const char *name, *def; } cfg_deck_defaults[] = {
    {"CRAFTED_WINDOW_SIZE", "1280x800"},
    {"CRAFTED_FULLSCREEN", "1"},   // borderless while CRAFTED_WINDOW_MODE is unset (gfx_present.c gfx_cfg_window_mode)
    {"CRAFTED_OPERATION_MODE", "handheld"},
    {"CRAFTED_SCENE_SCALE", CFG_STEAMDECK_SCENE_SCALE},
    {"CRAFTED_UPSCALER", CFG_STEAMDECK_UPSCALER},
    {"CRAFTED_AA", CFG_STEAMDECK_AA},
    {"CRAFTED_DOF", CFG_STEAMDECK_DOF},
    {"CRAFTED_SHADOWS", CFG_STEAMDECK_SHADOWS},
    {"CRAFTED_BLOOM", CFG_STEAMDECK_BLOOM},
    {"CRAFTED_DYNAMIC_RES", CFG_STEAMDECK_DYNAMIC_RES},
};

// 1 on a Steam Deck: SteamDeck=1 in the environment (Steam sets it on the Deck; set it by hand to test the defaults
// on another machine), or the DMI board name of the LCD (Jupiter) or OLED (Galileo) Deck. SteamDeck=0 says no
// whatever the board. Read once; a race between two first readers gives both the same answer.
static int cfg_steam_deck(const char **why) {
    static volatile int deck = -1;
    static const char *reason = "";
    if (deck < 0) {
        const char *e = getenv("SteamDeck");
        int d = 0;
        if (e && *e) {
            d = !strcmp(e, "1");
            reason = d ? "SteamDeck=1" : "";
        } else {
            char board[64] = "";
            FILE *f = fopen("/sys/class/dmi/id/board_name", "r");
            if (f) {
                if (!fgets(board, sizeof board, f)) board[0] = 0;
                fclose(f);
            }
            board[strcspn(board, "\r\n")] = 0;
            if (!strcmp(board, "Jupiter")) d = 1, reason = "board Jupiter";
            if (!strcmp(board, "Galileo")) d = 1, reason = "board Galileo";
        }
        deck = d;
    }
    if (why) *why = reason;
    return deck;
}
#endif

// The default of a setting: on a Steam Deck its Deck default first (Linux only), else the table's; "" for a key
// without a row.
static inline const char *cfg_default_of(const char *name) {
#ifdef __linux__
    if (cfg_steam_deck(NULL))
        for (unsigned i = 0; i < sizeof cfg_deck_defaults / sizeof *cfg_deck_defaults; i++)
            if (!strcmp(cfg_deck_defaults[i].name, name)) return cfg_deck_defaults[i].def;
#endif
    for (unsigned i = 0; i < sizeof cfg_defaults / sizeof *cfg_defaults; i++)
        if (!strcmp(cfg_defaults[i].name, name)) return cfg_defaults[i].def;
    return "";
}

#ifndef CFG_DOF_ENUM_DEFINED
#define CFG_DOF_ENUM_DEFINED
enum { CFG_DOF_OFF = 0, CFG_DOF_NATIVE = 1, CFG_DOF_FULL = 2 };
#endif

static inline int cfg_ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

// Canonical value for CRAFTED_DOF aliases: off/0 -> "off", native/half -> "native", full/on/1 -> "full".
// Unrecognized non-empty values pass through unchanged for UI display while cfg_dof_mode falls back to CFG_DOF_OFF.
static inline const char *cfg_dof_canonical(const char *v) {
    if (!v || !*v) return "off";
    if (cfg_ieq(v, "off") || !strcmp(v, "0")) return "off";
    if (cfg_ieq(v, "native") || cfg_ieq(v, "half")) return "native";
    if (cfg_ieq(v, "full") || cfg_ieq(v, "on") || !strcmp(v, "1")) return "full";
    return v;
}

static inline int cfg_dof_mode(const char *v) {
    const char *c = cfg_dof_canonical(v);
    if (!strcmp(c, "full")) return CFG_DOF_FULL;
    if (!strcmp(c, "native")) return CFG_DOF_NATIVE;
    return CFG_DOF_OFF;
}

// GPU and handheld presets: a named combination of the seven graphics settings below (CRAFTED_SCENE_SCALE,
// CRAFTED_UPSCALER, CRAFTED_AA, CRAFTED_DOF, CRAFTED_SHADOWS, CRAFTED_BLOOM, CRAFTED_DYNAMIC_RES). The selector is
// derived, not stored: it shows the preset whose seven values all match the settings shown, else Custom. Applying a
// preset stages those seven settings, so settings.ini always holds the individual values. Balanced matches the regular
// defaults; steamdeck matches the Steam Deck's Linux defaults (cfg_deck_defaults). Every entry is distinct.
typedef struct {
    const char *name, *scene_scale, *upscaler, *aa, *dof, *shadows, *bloom, *dynamic_res;
} CfgPreset;
static const CfgPreset cfg_presets[] = {
    {"low", "75", "fsr", "off", "off", "off", "off", "1"},
    {"balanced", "100", "fsr", "fxaa", "off", "on", "on", "0"},
    {"high", "125", "fsr3", "smaa", "full", "on", "on", "0"},
    {"ultra", "150", "fsr3", "smaa", "full", "on", "on", "0"},
    {"steamdeck", CFG_STEAMDECK_SCENE_SCALE, CFG_STEAMDECK_UPSCALER, CFG_STEAMDECK_AA, CFG_STEAMDECK_DOF,
     CFG_STEAMDECK_SHADOWS, CFG_STEAMDECK_BLOOM, CFG_STEAMDECK_DYNAMIC_RES},
};
#define CFG_PRESET_COUNT ((int)(sizeof cfg_presets / sizeof *cfg_presets))
#define CFG_PRESET_STEAMDECK 4   // index of the Steam Deck preset in cfg_presets and preset_choices

// An on/off-like value as "1" or "0", matching cfg_bool.
static inline const char *cfg_flag_canonical(const char *v) {
    if (!v || !*v) return "0";
    if (cfg_ieq(v, "0") || cfg_ieq(v, "off") || cfg_ieq(v, "false") || cfg_ieq(v, "no")) return "0";
    return "1";
}

// The preset index (into cfg_presets) the seven graphics values match, or -1 for Custom.
static inline int cfg_preset_match(const char *scene_scale, const char *upscaler, const char *aa, const char *dof,
                                   const char *shadows, const char *bloom, const char *dynamic_res) {
    int scale = cfg_scene_scale_parse(scene_scale);
    const char *aa_c = cfg_aa_canonical(aa), *dof_c = cfg_dof_canonical(dof);
    const char *sh_c = cfg_onoff_canonical(shadows), *bl_c = cfg_onoff_canonical(bloom);
    const char *dyn_c = cfg_flag_canonical(dynamic_res);
    const char *up_c = upscaler && *upscaler ? upscaler : "fsr";
    for (int i = 0; i < CFG_PRESET_COUNT; i++) {
        const CfgPreset *p = &cfg_presets[i];
        if (scale == atoi(p->scene_scale) && cfg_ieq(up_c, p->upscaler) && cfg_ieq(aa_c, p->aa) &&
            cfg_ieq(dof_c, p->dof) && cfg_ieq(sh_c, p->shadows) && cfg_ieq(bl_c, p->bloom) &&
            !strcmp(dyn_c, p->dynamic_res))
            return i;
    }
    return -1;
}

// The preset index for a canonical name (low, balanced, high, ultra, steamdeck), or -1 (custom or unknown).
static inline int cfg_preset_find(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < CFG_PRESET_COUNT; i++)
        if (cfg_ieq(name, cfg_presets[i].name)) return i;
    return -1;
}
