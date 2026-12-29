// The settings' table (settings_schema.h): every row of the PC Settings tabs, in the order the page shows them.
// Labels and choice names are in sentence case, as both PC Settings pages draw them. Each help text ends with when the
// value takes effect. The host page (menu.c) shows the rows that fit and scrolls a tab with more of them.
#include "settings_schema.h"

#include "audio.h"
#include "cfg.h"
#include "game_profile.h"
#include "gfx.h"
#ifdef SETTINGS_TABLE_ONLY
// The launcher's Settings page (installer/src/prefs.c) reads this table alone: it builds without the Vulkan headers
// gfx_wsys.h brings and gives the apply hooks as no-ops (installer/src/schema_stubs.c).
void wsys_apply_display(void);
void gfx_window_mark_dirty(void);
#else
#include "gfx_wsys.h"
#endif
#include "host.h"
#include "settings_model.h"

// CRAFTED_FPS_LIMIT (frame_rate.c): presets. Any other cap from 30 to 240 typed into settings.ini or the launcher
// shows as Custom (settings_model.c settings_row_text) and steps to the nearest preset.
#define FPS(n) {#n, #n " FPS"}
const Choice fps_choices[] = {
    FPS(30), FPS(40), FPS(45), FPS(60), FPS(75), FPS(90), FPS(120), FPS(144), FPS(165), FPS(200), FPS(240),
    {"display", "Display"}, {"unlimited", "Unlimited"},
};
#undef FPS
const int fps_choice_count = N(fps_choices);
static const Choice mode_choices[] = {{"docked", "Docked"}, {"handheld", "Handheld"}};
// CRAFTED_LANG (ov_system.c ov_language): the 14 languages Yoshi's Crafted World declares in its NACP (0x7bff),
// including Russian and excluding Portuguese (Brazil). Read once at the start.
static const Choice language_choices[] = {
    {"auto", "Auto"}, {"en-US", "English (US)"}, {"en-GB", "English (UK)"}, {"ja", "Japanese"}, {"fr", "French"},
    {"fr-CA", "French (Canada)"}, {"de", "German"}, {"es", "Spanish"}, {"es-419", "Spanish (Latin America)"},
    {"it", "Italian"}, {"nl", "Dutch"}, {"ru", "Russian"}, {"ko", "Korean"},
    {"zh-Hans", "Chinese (simplified)"}, {"zh-Hant", "Chinese (traditional)"},
};
// CRAFTED_UI_LANG (ui_locale.h locale_lang): the language of the CraftedRecomp interface itself, independent of the
// game's text language. Read live, so an Apply switches the F1 panel and the launcher without a restart. Auto follows
// the system language (Spanish, French, German, Italian or Portuguese (Brazil) when it is one of those, English
// otherwise); the game's text language still applies when this is Auto and the game is set to one of its languages.
static const Choice ui_lang_choices[] = {
    {"auto", "Auto"},     {"en", "English"},  {"es", "Español"}, {"fr", "Français"},
    {"de", "Deutsch"},    {"it", "Italiano"}, {"pt-br", "Português (BR)"},
};
static const Choice focus_choices[] = {{"1", "On"}, {"0", "Off"}};
const Choice overlay_choices[] = {{"0", "Off"}, {"1", "On"}};
static const Choice resolution_choices[] = {
    {"1280x720", "1280 x 720"}, {"1280x800", "1280 x 800"}, {"1366x768", "1366 x 768"}, {"1600x900", "1600 x 900"},
    {"1920x1080", "1920 x 1080"}, {"1920x1200", "1920 x 1200"}, {"2560x1440", "2560 x 1440"},
    {"2560x1600", "2560 x 1600"}, {"3200x1800", "3200 x 1800"}, {"3840x2160", "3840 x 2160"},
    {"2560x1080", "2560 x 1080"}, {"3440x1440", "3440 x 1440"}, {"5120x1440", "5120 x 1440"},
};
// CRAFTED_UPSCALER and CRAFTED_FSR_SHARPNESS (vk_fsr.c, vk_scene.c, vk_dlss.c), read at each frame's upscale
const Choice upscaler_choices[] = {
    {"fsr", "FSR 1"}, {"fsr3", "FSR 3.1"}, {"dlss", "DLSS"}, {"game", "Bilinear (game)"},
};
const Choice sharpness_choices[] = {
    {"0", "0 (off)"}, {"20", "20"}, {"40", "40"}, {"60", "60"}, {"80", "80"}, {"100", "100"},
};
// CRAFTED_SHARPEN: final picture sharpening in percent, read live
const Choice sharpen_choices[] = {
    {"0", "Off"}, {"25", "25%"}, {"50", "50%"}, {"75", "75%"}, {"100", "100%"},
};
// CRAFTED_DOF (frame_rate.c, gfx_res.c, vk_texture.c): depth of field mode and intermediate target scaling
const Choice dof_choices[] = {{"off", "Off"}, {"native", "Native"}, {"full", "Full"}};
// CRAFTED_AA (frame_rate.c): anti-aliasing mode, read at each frame
const Choice aa_choices[] = {{"smaa", "SMAA 1x"}, {"fxaa", "FXAA"}, {"off", "Off"}};
// CRAFTED_SHADOWS, CRAFTED_BLOOM (frame_rate.c): graphics switches, read live
const Choice onoff_choices[] = {{"on", "On"}, {"off", "Off"}};
// CRAFTED_GLYPHS: the controller button icons drawn on screen, read live
const Choice glyphs_choices[] = {
    {"auto", "Auto"}, {"xbox", "Xbox"}, {"dualsense", "DualSense"}, {"switch", "Switch"},
    {"steamdeck", "Steam Deck"}, {"legiongo", "Legion Go"}, {"generic", "Generic"},
};
// CRAFTED_P2_INPUT: how Player 2 is controlled, read live
const Choice p2_input_choices[] = {
    {"auto", "Auto"}, {"gamepad", "Gamepad"}, {"keyboard", "Keyboard"}, {"off", "Off"},
};
const Choice window_mode_choices[] = {
    {"windowed", "Windowed"}, {"borderless", "Borderless"}, {"fullscreen", "Fullscreen"},
};
// CRAFTED_VK_PRESENT (gfx_present.c pick_present_mode): the swapchain's present mode
const Choice vsync_choices[] = {{"mailbox", "Fast"}, {"fifo", "On"}, {"immediate", "Off"}};
// CRAFTED_ASPECT (gfx_present.c gfx_fit_rect), read at each present
static const Choice aspect_choices[] = {{"fit", "Fit"}, {"stretch", "Stretch"}};
// CRAFTED_GAME_ASPECT (gfx_res.c gfx_game_aspect, rt_game_width): the game's own picture shape, read at the next start
const Choice game_aspect_choices[] = {
    {"auto", "Auto"}, {"16:9", "16:9"}, {"16:10", "16:10"}, {"21:9", "21:9"}, {"32:9", "32:9"},
};
// CRAFTED_RUMBLE (input.c input_apply_rumble): the gamepad's rumble strength in percent
static const Choice rumble_choices[] = {{"0", "Off"}, {"50", "Low"}, {"100", "Normal"}, {"150", "Strong"}};
// CRAFTED_HD_RUMBLE (hd_rumble.c): DualSense HD rumble when available, or standard SDL rumble
const Choice hd_rumble_choices[] = {{"auto", "Auto"}, {"off", "Off"}};

// The present mode is picked when the swapchain is made: the next present makes a new one.
static void apply_vsync(void) { gfx_window_mark_dirty(); }

#define PCT(n) {#n, #n "%"}
const Choice volume_choices[] = {
    {"0", "Muted"}, PCT(5), PCT(10), PCT(15), PCT(20), PCT(25), PCT(30), PCT(35), PCT(40), PCT(45),
    PCT(50), PCT(55), PCT(60), PCT(65), PCT(70), PCT(75), PCT(80), PCT(85), PCT(90), PCT(95), PCT(100),
};
const Choice dead_choices[] = {
    PCT(0), PCT(5), PCT(10), PCT(15), PCT(20), PCT(25), PCT(30), PCT(35), PCT(40),
};
const Choice scene_choices[] = {
    PCT(50), PCT(60), PCT(67), PCT(75), PCT(80), PCT(90), PCT(100), PCT(110), PCT(120), PCT(125), PCT(150), PCT(175),
    PCT(200),
};
// CRAFTED_PRESET (cfg_defaults.h cfg_presets): GPU tier and handheld presets, in cfg_presets order. Custom is derived
// when the seven dependent Graphics settings match none of them.
const Choice preset_choices[] = {
    {"low", "Low"}, {"balanced", "Balanced"}, {"high", "High"}, {"ultra", "Ultra"}, {"steamdeck", "Steam Deck"},
};
// CRAFTED_CAMERA_WIDTH (gfx_res.c rt_camera_proj_x): horizontal camera field around the 16:9 Hor+ view
const Choice camera_width_choices[] = {
    PCT(75), PCT(80), PCT(85), PCT(90), PCT(95), PCT(100), PCT(105), PCT(110), PCT(115), PCT(120), PCT(130),
    PCT(140), PCT(150),
};
const Choice gain_choices[] = {PCT(25), PCT(50), PCT(75), PCT(100), PCT(125), PCT(150), PCT(175), PCT(200), PCT(300), PCT(400)};
const Choice color_choices[] = {PCT(50), PCT(60), PCT(70), PCT(80), PCT(90), PCT(100), PCT(110), PCT(120), PCT(130), PCT(140), PCT(150)};
const Choice saturation_choices[] = {PCT(0), PCT(25), PCT(50), PCT(60), PCT(70), PCT(80), PCT(90), PCT(100), PCT(110), PCT(120), PCT(130), PCT(140), PCT(150)};
const Choice device_choices[] = {{"0", "Auto"}, {"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"},
                                 {"5", "5"}, {"6", "6"}, {"7", "7"}, {"8", "8"}};
#undef PCT
static const Choice filter_choices[] = {
    {"game", "Game"}, {"off", "Off"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"},
};

static const char *reset_text(char *buf, size_t cap) { (void)buf; (void)cap; return ""; }
static const Action defaults_act = {reset_text, NULL, settings_ui_reset_tab};
#ifdef SETTINGS_TABLE_ONLY
static void report_pick(void) {}
#else
static void report_pick(void) { settings_ui_report_problem(); }
#endif
const Action settings_report_act = {reset_text, NULL, report_pick};
#define RESTORE_DEFAULTS {"", "Restore defaults", NULL, 0, \
    "Stages this group's default values. Map controls has its own reset. Takes effect on Apply.", 0, NULL, &defaults_act}
#define REPORT_PROBLEM {"", "Report a problem", NULL, 0, \
    "Creates a diagnostic zip in profile/reports/ with system details, settings and logs. Game files, keys and saves " \
    "are not included.", 0, NULL, &settings_report_act}

#define ON_APPLY " Takes effect on Apply."
#define ON_RESTART " Takes effect on restart."
#define NEXT_START " Applies the next time you start the game."

static const Row display_rows[] = {
    {"CRAFTED_WINDOW_MODE", "Window mode", window_mode_choices, N(window_mode_choices),
     "Borderless: a window over the whole monitor. Fullscreen: the monitor is the game's alone, at the window size. "
     "F11 switches too. You confirm the new mode within 15 seconds." ON_APPLY, 0, wsys_apply_display},
    // The game renders at the window's size (gfx_res.c): a new size reaches it with the new swapchain
    {"CRAFTED_WINDOW_SIZE", "Window size", resolution_choices, N(resolution_choices),
     "Windowed uses this size. Fullscreen picks the nearest supported mode. Borderless uses the desktop. You "
     "confirm the new size within 15 seconds." ON_APPLY, 0, wsys_apply_display},
    {"CRAFTED_ASPECT", "Picture fit", aspect_choices, N(aspect_choices),
     "Fit: the picture keeps its shape, with black bars in a window of another shape. Stretch: it fills the "
     "window." ON_APPLY, 0,
#ifdef __linux__
     gfx_res_apply   // on Linux the game resolution follows the fitted picture (gfx_res.c out_scale_of)
#endif
    },
    {"CRAFTED_GAME_ASPECT", "Game aspect", game_aspect_choices, N(game_aspect_choices),
     "The shape of the 3D view and the interface. Auto follows the window's shape. Wider shapes show more at the "
     "sides; 16:10 keeps the height and trims the sides." NEXT_START, 1},
    {"CRAFTED_FPS_LIMIT", "Frame limit", fps_choices, N(fps_choices),
     "Display follows the monitor's refresh rate up to 240 FPS. Unlimited removes the cap. Other caps can be typed "
     "into settings.ini or the launcher. Above 60 FPS is experimental and can cause glitches." ON_APPLY, 0},
    {"CRAFTED_VK_PRESENT", "VSync", vsync_choices, N(vsync_choices),
     "Fast: no tearing or waiting, extra frames dropped. On: waits for the monitor. Off: no waiting, may tear."
     ON_APPLY, 0, apply_vsync},
    {"CRAFTED_CAMERA_WIDTH", "Camera width", camera_width_choices, N(camera_width_choices),
     "Widens or narrows the camera's horizontal view. 100% matches the 16:9 view; higher values show more at the "
     "sides and lower values less." ON_APPLY, 0},
    RESTORE_DEFAULTS,
};

static const Row graphics_rows[] = {
    {"CRAFTED_PRESET", "Graphics preset", preset_choices, N(preset_choices),
     "Sets the 3D render scale, upscaler, anti-aliasing, depth of field, shadows, bloom and dynamic resolution "
     "together. It shows Custom after you change one of those settings yourself." ON_APPLY, 0},
    {"CRAFTED_UPSCALER", "Upscaler", upscaler_choices, N(upscaler_choices),
     "FSR 1 sharpens. Bilinear is softer. FSR 3.1 and DLSS are experimental and may leave trails. DLSS needs an RTX "
     "GPU and NVIDIA's DLSS library. If either fails, FSR 1 takes over." ON_APPLY, 0},
    {"CRAFTED_FSR_SHARPNESS", "FSR sharpness", sharpness_choices, N(sharpness_choices),
     "How much FSR sharpens the upscaled 3D scene. 0 turns its sharpening pass off." ON_APPLY, 0},
    {"CRAFTED_SCENE_SCALE", "3D render scale", scene_choices, N(scene_choices),
     "Experimental. Scales each side of the 3D scene against the game's own resolution, from 50% to 200%. Dynamic "
     "resolution uses this as its ceiling. The HUD keeps its resolution." ON_APPLY, 0, gfx_res_apply},
    {"CRAFTED_DYNAMIC_RES", "Dynamic resolution", overlay_choices, N(overlay_choices),
     "Off keeps the internal 3D resolution fixed during gameplay and turns the engine's dynamic resolution off. On "
     "follows the Switch behavior." ON_APPLY, 0, gfx_res_apply},
    {"CRAFTED_ANISO", "Anisotropic filtering", filter_choices, N(filter_choices),
     "Keeps tiled textures sharper at an angle. Higher levels can cost GPU time. Game keeps the original filtering. "
     "Off disables the added filtering." ON_APPLY, 0},
    {"CRAFTED_BRIGHTNESS", "Brightness", color_choices, N(color_choices),
     "Adjusts the final picture. 100% keeps the original brightness." ON_APPLY, 0},
    {"CRAFTED_SATURATION", "Saturation", saturation_choices, N(saturation_choices),
     "Adjusts the colours' intensity. 0% is grey, 100% keeps the original colours." ON_APPLY, 0},
    {"CRAFTED_SHARPEN", "Sharpening", sharpen_choices, N(sharpen_choices),
     "Sharpens the final picture. Off keeps the image unchanged. Higher values add a stronger edge boost." ON_APPLY,
     0},
    {"CRAFTED_VIGNETTE", "Vignette", onoff_choices, N(onoff_choices),
     "Adds a soft darkening around the edges of the final picture. Off keeps the whole picture at full brightness."
     ON_APPLY, 0},
    {"CRAFTED_DOF", "Depth of field", dof_choices, N(dof_choices),
     "Off disables depth of field for a sharper image and better performance. Native keeps the Switch blur scale. "
     "Full scales depth-of-field blur with resolution." ON_APPLY, 0, gfx_res_apply},
    {"CRAFTED_AA", "Anti-aliasing", aa_choices, N(aa_choices),
     "SMAA 1x smooths edges with a small cost. FXAA is cheaper and softer. Off disables anti-aliasing." ON_APPLY, 0},
    {"CRAFTED_SHADOWS", "Shadows", onoff_choices, N(onoff_choices),
     "Turns the scene's dynamic shadows on or off." ON_APPLY, 0},
    {"CRAFTED_BLOOM", "Bloom", onoff_choices, N(onoff_choices),
     "Adds a soft glow around bright lights and highlights." ON_APPLY, 0},
    RESTORE_DEFAULTS,
};

static const Row audio_rows[] = {
    {"CRAFTED_VOLUME", "Master volume", volume_choices, N(volume_choices),
     "Adjusts all game audio. Muted is silence. Your system volume stays the same." ON_APPLY, 0, audio_apply_volume},
    {"CRAFTED_GAME_VOLUME", "Game mix", volume_choices, N(volume_choices),
     "Overall gameplay level after Music, Voices and Effects. Master volume also applies." ON_APPLY, 0,
     audio_apply_volume},
    {"CRAFTED_MUSIC_VOLUME", "Music", volume_choices, N(volume_choices),
     "Music routed through the game's music bus. Movie soundtracks follow Movie mix." ON_APPLY, 0, audio_apply_volume},
    {"CRAFTED_VOICE_VOLUME", "Voices", volume_choices, N(volume_choices),
     "Character dialogue. Creature calls and sounds mixed with actions follow Effects." ON_APPLY, 0,
     audio_apply_volume},
    {"CRAFTED_EFFECTS_VOLUME", "Effects", volume_choices, N(volume_choices),
     "Actions, surroundings, creature calls and interface sounds." ON_APPLY, 0, audio_apply_volume},
    {"CRAFTED_MOVIE_VOLUME", "Movie mix", volume_choices, N(volume_choices),
     "The separate audio stream of movies. Sounds the game plays over a movie keep their game mix level." ON_APPLY,
     0, audio_apply_volume},
    {"CRAFTED_BACKGROUND_MUTE", "Mute in background", overlay_choices, N(overlay_choices),
     "Silences the game while another window has the focus. Returning restores your volume." ON_APPLY, 0,
     audio_apply_volume},
    {"CRAFTED_OUTPUT_DEVICE", "Output device", device_choices, N(device_choices),
     "Auto follows your system's output. A numbered device is used if it is there, else Auto." NEXT_START, 1},
    RESTORE_DEFAULTS,
};

// ---- the Map controls page (input.c bindings), opened from the Controls tab: a row per Switch button and stick
// direction with its keys and gamepad inputs side by side. Changes wait for Apply.
static const char *open_text(char *buf, size_t cap) { (void)buf; (void)cap; return "Open"; }
static const Action reset_act = {reset_text, NULL, settings_bind_reset};
const Action settings_map_act = {open_text, NULL, settings_ui_map_open};
#define B(i) {"", NULL, NULL, 0, NULL, 0, NULL, NULL, (i) + 1}
static const Row map_rows[] = {
    B(0), B(1), B(2), B(3), B(4), B(5), B(6), B(7), B(8), B(9), B(10), B(11),
    B(12), B(13), B(14), B(15), B(16), B(17), B(18), B(19), B(20), B(21), B(22), B(23),
    {"", "Reset all bindings", NULL, 0,
     "Stages the default keyboard and gamepad bindings. Stick settings and rumble stay as they are." ON_APPLY,
     0, NULL, &reset_act},
};
#undef B
_Static_assert(N(map_rows) == INPUT_ACTIONS + 1, "the Map controls page needs a row per input.c action");

static const Row control_rows[] = {
    {"", "Map controls", NULL, 0,
     "Choose a Switch button or stick direction, then assign your own keys or gamepad buttons.", 0, NULL,
     &settings_map_act},
    {"CRAFTED_CONTROLLER", "Controller", device_choices, N(device_choices),
     "Auto keeps the current gamepad. A numbered slot switches to that connected gamepad, or another one if it is "
     "missing." ON_APPLY, 0, input_select_controller},
    {"CRAFTED_P2_INPUT", "Player 2 input", p2_input_choices, N(p2_input_choices),
     "Chooses how Player 2 is controlled. Auto uses a second gamepad when one is connected, or the keyboard otherwise. "
     "Gamepad uses only a second gamepad. Keyboard uses the keyboard. Off turns Player 2 input off." ON_APPLY, 0},
    {"CRAFTED_RUMBLE", "Rumble", rumble_choices, N(rumble_choices),
     "How strongly the gamepad rumbles when the game vibrates the controller. Off: never." ON_APPLY, 0,
     input_apply_rumble},
    {"CRAFTED_HD_RUMBLE", "HD rumble", hd_rumble_choices, N(hd_rumble_choices),
     "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to standard controller vibration."
     ON_APPLY, 0},
    {"CRAFTED_LEFT_DEADZONE", "Left stick dead zone", dead_choices, N(dead_choices),
     "Raise this if your character moves when you let go of the stick. Lower values answer smaller movements."
     ON_APPLY, 0, input_apply_sticks},
    {"CRAFTED_RIGHT_DEADZONE", "Right stick dead zone", dead_choices, N(dead_choices),
     "Raise this if the camera drifts when you let go of the stick." ON_APPLY, 0, input_apply_sticks},
    {"CRAFTED_INVERT_RIGHT_X", "Invert right stick X", overlay_choices, N(overlay_choices),
     "Reverses left and right for the right stick and its keyboard bindings, menus included." ON_APPLY, 0,
     input_apply_sticks},
    {"CRAFTED_INVERT_RIGHT_Y", "Invert right stick Y", overlay_choices, N(overlay_choices),
     "Reverses up and down for the right stick and its keyboard bindings, menus included." ON_APPLY, 0,
     input_apply_sticks},
    {"CRAFTED_STICK_SENSITIVITY", "Right stick speed", gain_choices, N(gain_choices),
     "Scales the physical right stick after its dead zone. Higher values reach full turning speed sooner." ON_APPLY,
     0, input_apply_camera},
    {"CRAFTED_MOUSE_CAMERA", "Mouse camera", overlay_choices, N(overlay_choices),
     "Hold the right mouse button and move the mouse to steer the right stick. The game limits the turning speed."
     ON_APPLY, 0, input_apply_camera},
    {"CRAFTED_MOUSE_SENSITIVITY", "Mouse sensitivity", gain_choices, N(gain_choices),
     "How much mouse movement turns the camera while the right mouse button is held." ON_APPLY, 0,
     input_apply_camera},
    {"CRAFTED_GLYPHS", "Button glyphs", glyphs_choices, N(glyphs_choices),
     "Chooses the button icons shown on screen. Auto follows the connected controller; Switch keeps the original "
     "icons." ON_APPLY, 0},
    RESTORE_DEFAULTS,
};

static const Row general_rows[] = {
    {"CRAFTED_OPERATION_MODE", "Console mode", mode_choices, N(mode_choices),
     "Whether the game runs as on a docked or a handheld console." NEXT_START, 1},
    {"CRAFTED_LANG", "Text language", language_choices, N(language_choices),
     "The language of the game's text. Auto: your system's language, or English (US) when the game does not have "
     "it." NEXT_START, 1},
    {"CRAFTED_UI_LANG", "Interface language", ui_lang_choices, N(ui_lang_choices),
     "The language of the CraftedRecomp menus and overlay. Auto follows the system language (Spanish, French, German, "
     "Italian or Portuguese) and uses English otherwise." ON_APPLY, 0},
    {"CRAFTED_ASSUME_FOCUS", "Run in background", focus_choices, N(focus_choices),
     "On keeps the game running when you switch windows. Off pauses gameplay and loading until you return."
     ON_APPLY, 0, input_apply_background},
    {"CRAFTED_BACKGROUND_INPUT", "Gamepad in background", overlay_choices, N(overlay_choices),
     "On: the gamepad keeps controlling the game while another window has the focus, with Run in background on. The "
     "keyboard works only in the game's window." ON_APPLY, 0, input_apply_background},
    {"CRAFTED_FPS_OVERLAY", "FPS overlay", overlay_choices, N(overlay_choices),
     "Shows the game's frame rate and frame time in the top left corner, averaged over half a second." ON_APPLY, 0},
    {"CRAFTED_MODS", "Mod loader", onoff_choices, N(onoff_choices),
     "Loads optional romfs file overrides from profile/mods/ in alphabetical order. Disabled by default." ON_RESTART,
     1},
    REPORT_PROBLEM,
    RESTORE_DEFAULTS,
};

const Tab settings_tabs[] = {
    {"Display", display_rows, N(display_rows)}, {"Graphics", graphics_rows, N(graphics_rows)},
    {"Audio", audio_rows, N(audio_rows)}, {"Controls", control_rows, N(control_rows)},
    {"General", general_rows, N(general_rows)}, {"Map controls", map_rows, N(map_rows), 1},
};
_Static_assert(sizeof settings_tabs / sizeof *settings_tabs == TAB_MAX, "TAB_MAX counts the tabs");
_Static_assert(N(display_rows) <= ROWS_MAX && N(graphics_rows) <= ROWS_MAX && N(audio_rows) <= ROWS_MAX &&
               N(general_rows) <= ROWS_MAX && N(control_rows) <= ROWS_ALLOC &&
               N(map_rows) <= ROWS_ALLOC, "a tab has more rows than ROWS_MAX");
int settings_tab_count(void) { return TAB_MAX - 1; }
