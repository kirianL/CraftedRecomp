// The CraftedRecomp launcher's interface strings in English (en), Spanish (es), French (fr), German (de), Italian (it)
// and Brazilian Portuguese (pt-br), in UTF-8 for the TrueType text renderer (installer/src/draw.c decodes UTF-8;
// Windows message boxes receive UTF-8 through SDL). Every key has a non-empty string in all six languages; ui_lookup
// falls back to English when a translation is missing or empty, and ui_label falls back to the English text passed in
// when no entry matches it. The table is header-only so the launcher build and tests/launcher/prefs_test.c both pick it
// up without another source file.
//
// Language selection reads CRAFTED_UI_LANG when it names a supported language (auto, en, es, fr, de, it or pt-br and
// their aliases), then CRAFTED_LANG (es, fr, de, it and pt tags show their language, en and every other explicit game
// language show English), and with both set to auto it asks Windows for the user's UI language with
// GetUserDefaultUILanguage (LANG_SPANISH, LANG_FRENCH, LANG_GERMAN, LANG_ITALIAN and LANG_PORTUGUESE show their
// language, anything else English). The values come from the environment first and settings.ini second, like the
// game's cfg_value.
#pragma once
#include <stddef.h>
#include <string.h>

#ifdef _WIN32
// Declared here instead of including windows.h in every launcher source; the signature is the Win32 one.
__declspec(dllimport) unsigned short __stdcall GetUserDefaultUILanguage(void);
#endif

enum {
    UI_LANG_EN = 0,
    UI_LANG_ES = 1,
    UI_LANG_FR = 2,
    UI_LANG_DE = 3,
    UI_LANG_IT = 4,
    UI_LANG_PT_BR = 5,
    UI_LANG_COUNT = 6,
};
#define UI_LANGID_SPANISH 0x0au
#define UI_LANGID_FRENCH 0x0cu
#define UI_LANGID_GERMAN 0x07u
#define UI_LANGID_ITALIAN 0x10u
#define UI_LANGID_PORTUGUESE 0x16u

typedef enum {
    UI_APP_NAME,
    UI_LAUNCHER,
    UI_SETTINGS,
    UI_ON,
    UI_OFF,
    UI_AUTO,
    UI_OPEN,
    UI_CANCEL,
    UI_APPLY,
    UI_DISCARD,
    UI_KEEP_EDITING,
    UI_DOWNLOAD,
    UI_INSTALLED,
    UI_INSTALL,
    UI_PLAY,
    UI_CUSTOM,
    UI_RESTORE_DEFAULTS,
    UI_ENGLISH,
    UI_SPANISH,
    UI_STATUS_PLAYING,
    UI_STATUS_WORKING,
    UI_STATUS_UPDATE_READY,
    UI_STATUS_READY,
    UI_STATUS_SETUP,
    UI_SOMETHING_WRONG,
    UI_OPEN_LOGS,
    UI_DISMISS,
    UI_STEP_OF,
    UI_GAME_RUNNING,
    UI_WORKING,
    UI_NOW_PLAYING,
    UI_UPDATE_AVAILABLE,
    UI_READY_TO_PLAY,
    UI_SETUP_REQUIRED,
    UI_HERO_CRAFTED,
    UI_HERO_RECOMP,
    UI_DESC_INSTALLED,
    UI_DESC_NOT_INSTALLED,
    UI_BTN_PLAYING,
    UI_BTN_WORKING,
    UI_BTN_UPDATE_FIRST,
    UI_BTN_PLAY,
    UI_BTN_INSTALL,
    UI_BTN_SET_UP,
    UI_BTN_SETTINGS,
    UI_BTN_GAME_FILES,
    UI_UPDATE_HINT,
    UI_BADGE_PENDING,
    UI_UPDATE_REQUIRED,
    UI_SETUP_GAME,
    UI_UPDATE_1_0_1,
    UI_GAME_FILES_TITLE,
    UI_PC_OPTIONS,
    UI_GRAPHICS_AUDIO,
    UI_RELEASES,
    UI_INSTALL_UPDATE,
    UI_CHECK_UPDATES,
    UI_LOCAL_FOLDER,
    UI_SAVES_LOGS,
    UI_OPEN_SETTINGS,
    UI_GAME_FILES_HEADING,
    UI_GAME_FILES_SUB,
    UI_BASE_GAME,
    UI_KEYS,
    UI_HINT_BASE,
    UI_HINT_UPDATE,
    UI_HINT_KEYS,
    UI_NOT_CHOSEN_OPTIONAL,
    UI_NOT_CHOSEN,
    UI_CHOOSE,
    UI_FACT_DISK,
    UI_FACT_MEMORY,
    UI_FACT_TIME,
    UI_STEP_CHOOSE_FILES,
    UI_STEP_CHOOSE_FILES_SUB,
    UI_STEP_INSTALL_SUB,
    UI_STEP_PLAY_SUB,
    UI_REBUILD,
    UI_REBUILD_NOTE,
    UI_INSTALL_NOTE_READY,
    UI_INSTALL_NOTE_NEED,
    UI_STATE_CLOSE_GAME,
    UI_STATE_WAIT_TASK,
    UI_STATE_CHANGES_NEXT,
    UI_SWITCH_TABS,
    UI_CONTROLS_NOTE,
    UI_TAB_DEFAULT_TOAST,
    UI_APPLY_CHANGES,
    UI_ALL_SAVED,
    UI_SAVED_TOAST,
    UI_SAVE_BAD_TOAST,
    UI_LAUNCHER_TAB_NOTE,
    UI_DOWNLOADING,
    UI_DOWNLOADING_PCT,
    UI_NO_NGX_WIN,
    UI_NO_NGX_LINUX,
    UI_DLSS_INSTALLED_STATE,
    UI_DLSS_NOT_DOWNLOADED,
    UI_DLSS_ROW_TITLE,
    UI_SAFE_DISPLAY,
    UI_SAFE_ON_DESC,
    UI_SAFE_OFF_DESC,
    UI_RESET_ALL_SETTINGS,
    UI_RESET_ALL_DESC,
    UI_PROFILE_FOLDER,
    UI_PROFILE_FOLDER_DESC,
    UI_LICENSE,
    UI_RESET_ELLIPSIS,
    UI_WRITE_SETTINGS_FAIL,
    UI_SAFE_ON_TOAST,
    UI_SAFE_OFF_TOAST,
    UI_RESET_MODAL_TITLE,
    UI_RESET_MODAL_TEXT,
    UI_RESET_BUTTON,
    UI_DLSS_MODAL_TITLE,
    UI_DLSS_MODAL_TEXT,
    UI_READ_LICENSE,
    UI_LEAVE_MODAL_TITLE,
    UI_LEAVE_MODAL_TEXT,
    UI_QUIT_MODAL_TITLE,
    UI_QUIT_MODAL_TEXT,
    UI_STOP_AND_QUIT,
    UI_KEEP_GOING,
    UI_RESET_DONE_TOAST,
    UI_NOTHING_TO_RESET_TOAST,
    UI_RESET_FAILED_TOAST,
    UI_SAVE_KEPT_TOAST,
    UI_FILTER_GAME,
    UI_FILTER_ALL_FILES,
    UI_FILTER_UPDATE,
    UI_FILTER_KEYS,
    UI_CUSTOM_PERCENT,
    UI_CUSTOM_FPS,
    UI_DISPLAY_FPS,
    UI_NOT_CONNECTED,
    UI_FPS_TYPED_HINT,
    UI_STEP_CHECK_SPACE,
    UI_STEP_TOOLCHAIN,
    UI_STEP_CHECK_FILES,
    UI_STEP_EXTRACT,
    UI_STEP_GENERATE,
    UI_STEP_COMPILE,
    UI_STEP_TRANSLATOR,
    UI_STEP_INSTALLING,
    UI_STEP_DOWNLOAD_DLSS,
    UI_STEP_CHECK_UPDATES,
    UI_STEP_DOWNLOADING,
    UI_STEP_UNPACKING,
    UI_STEP_UPDATE_LAUNCHER,
    UI_WHAT_CHECK_FILES,
    UI_WHAT_EXTRACT,
    UI_WHAT_GENERATOR,
    UI_WHAT_COMPILE,
    UI_ERR_NOT_FOUND,
    UI_ERR_HTTP_URL,
    UI_ERR_NOT_JSON,
    UI_ERR_GAME_JSON,
    UI_ERR_MOVE_ASIDE,
    UI_ERR_MOVE_TO,
    UI_ERR_WRITE_CURRENT,
    UI_ERR_WRITE_DISK,
    UI_ERR_DISK_FULL_WRITE,
    UI_ERR_HTTP,
    UI_ERR_CONNECTION,
    UI_ERR_VERIFY,
    UI_ERR_SAVE_DOWNLOAD,
    UI_ERR_DOWNLOAD_ATTEMPTS,
    UI_NOTICE_DLSS_PLACE,
    UI_ERR_TOOLCHAIN_JSON,
    UI_ERR_RELEASE_NO_ASSET,
    UI_ERR_OTHER_TOOLCHAIN,
    UI_ERR_RENAME,
    UI_ERR_OOM_EXPLAIN,
    UI_ERR_NO_DISK_EXPLAIN,
    UI_ERR_KEYS_UNUSABLE,
    UI_ERR_TITLE_KEY,
    UI_ERR_DUMP_MISMATCH,
    UI_ERR_TOOL_FAILED,
    UI_NO_OUTPUT,
    UI_ERR_START_TOOL,
    UI_ERR_GLIBC,
    UI_ERR_PATH_LONG,
    UI_ERR_CHOOSE_BASE,
    UI_ERR_CHOOSE_KEYS,
    UI_ERR_BASE_MISSING,
    UI_ERR_KEYS_MISSING,
    UI_ERR_UPDATE_MISSING,
    UI_ERR_DISK_INSTALL,
    UI_ERR_MEM_INSTALL,
    UI_ERR_WRITE_EXTRACT,
    UI_ERR_UNSUPPORTED_VERSION,
    UI_ERR_UNSUPPORTED_BUILD,
    UI_ERR_BASE_NO_GAME,
    UI_ERR_NO_UPDATE_FOUND,
    UI_ERR_SYNC,
    UI_ERR_NO_TRANSLATOR,
    UI_ERR_COPY,
    UI_ERR_CHMOD,
    UI_ERR_WRITE_JOURNAL,
    UI_ERR_NO_VERSIONS,
    UI_NOTICE_INSTALLED_NO_DLSS,
    UI_NOTICE_INSTALLED,
    UI_ERR_LATEST_NO_TAG,
    UI_NOTICE_VERSION_AVAILABLE,
    UI_NOTICE_UP_TO_DATE,
    UI_ERR_CANNOT_LIST,
    UI_ERR_NO_LAUNCHER_FILES,
    UI_ERR_RELEASE_ASSETS,
    UI_ERR_RELEASE_MISMATCH,
    UI_ERR_ZIP_CONTENT,
    UI_ERR_PUT_VERSIONS,
    UI_NOTICE_LAUNCHER_UPDATED,
    UI_NOTICE_UPDATED,
    UI_UPDATED_NO_DLSS,
    UI_ERR_NO_UPDATE_BEFORE_PLAY_VER,
    UI_ERR_NO_UPDATE_BEFORE_PLAY,
    UI_ERR_NOT_INSTALLED,
    UI_NOTICE_DLSS_DL_FAILED,
    UI_ERR_START_GAME,
    UI_ERR_GAME_EXIT,
    UI_ERR_DEVICE_LOST_TITLE,
    UI_ERR_DEVICE_LOST_BODY,
    UI_NO_LOG,
    UI_TAB_DISPLAY,
    UI_TAB_GRAPHICS,
    UI_TAB_AUDIO,
    UI_TAB_CONTROLS,
    UI_TAB_GENERAL,
    UI_LABEL_WINDOW_MODE,
    UI_LABEL_WINDOW_SIZE,
    UI_LABEL_ASPECT,
    UI_LABEL_GAME_ASPECT,
    UI_LABEL_FPS_LIMIT,
    UI_LABEL_VSYNC,
    UI_LABEL_CAMERA_WIDTH,
    UI_LABEL_PRESET,
    UI_LABEL_UPSCALER,
    UI_LABEL_FSR_SHARPNESS,
    UI_LABEL_SCENE_SCALE,
    UI_LABEL_DYNAMIC_RES,
    UI_LABEL_ANISO,
    UI_LABEL_BRIGHTNESS,
    UI_LABEL_SATURATION,
    UI_LABEL_DOF,
    UI_LABEL_AA,
    UI_LABEL_SHADOWS,
    UI_LABEL_BLOOM,
    UI_LABEL_SHARPEN,
    UI_LABEL_VIGNETTE,
    UI_LABEL_MASTER_VOLUME,
    UI_LABEL_GAME_MIX,
    UI_LABEL_MUSIC,
    UI_LABEL_VOICES,
    UI_LABEL_EFFECTS,
    UI_LABEL_MOVIE_MIX,
    UI_LABEL_MUTE_BACKGROUND,
    UI_LABEL_OUTPUT_DEVICE,
    UI_LABEL_CONTROLLER,
    UI_LABEL_RUMBLE,
    UI_LABEL_LEFT_DEADZONE,
    UI_LABEL_RIGHT_DEADZONE,
    UI_LABEL_INVERT_RX,
    UI_LABEL_INVERT_RY,
    UI_LABEL_STICK_SPEED,
    UI_LABEL_MOUSE_CAMERA,
    UI_LABEL_MOUSE_SENS,
    UI_LABEL_GLYPHS,
    UI_LABEL_CONSOLE_MODE,
    UI_LABEL_TEXT_LANG,
    UI_LABEL_UI_LANG,
    UI_LABEL_RUN_BG,
    UI_LABEL_GAMEPAD_BG,
    UI_LABEL_FPS_OVERLAY,
    UI_CHOICE_UNLIMITED,
    UI_CHOICE_DOCKED,
    UI_CHOICE_HANDHELD,
    UI_CHOICE_LANG_EN_US,
    UI_CHOICE_LANG_EN_GB,
    UI_CHOICE_LANG_JA,
    UI_CHOICE_LANG_FR,
    UI_CHOICE_LANG_FR_CA,
    UI_CHOICE_LANG_DE,
    UI_CHOICE_LANG_ES_419,
    UI_CHOICE_LANG_IT,
    UI_CHOICE_LANG_NL,
    UI_CHOICE_LANG_RU,
    UI_CHOICE_LANG_KO,
    UI_CHOICE_LANG_ZH_HANS,
    UI_CHOICE_LANG_ZH_HANT,
    UI_CHOICE_BILINEAR,
    UI_CHOICE_ZERO_OFF,
    UI_CHOICE_NATIVE,
    UI_CHOICE_FULL,
    UI_CHOICE_WINDOWED,
    UI_CHOICE_BORDERLESS,
    UI_CHOICE_FULLSCREEN,
    UI_CHOICE_FAST,
    UI_CHOICE_FIT,
    UI_CHOICE_STRETCH,
    UI_CHOICE_MUTED,
    UI_CHOICE_LOW,
    UI_CHOICE_NORMAL,
    UI_CHOICE_STRONG,
    UI_CHOICE_BALANCED,
    UI_CHOICE_HIGH,
    UI_CHOICE_ULTRA,
    UI_CHOICE_GAME,
    UI_CHOICE_GENERIC,
    UI_UNUSED_ENV,
    UI_UNUSED_BORDERLESS,
    UI_UNUSED_BG_INPUT,
    UI_UNUSED_RENDER_SCALE,
    UI_UNUSED_MOUSE_CAMERA,
    UI_UNUSED_AUDIO_OFF,
    UI_UNUSED_BILINEAR,
    UI_UNUSED_DLSS_SHARP,
    UI_HELP_WINDOW_MODE,
    UI_HELP_WINDOW_SIZE,
    UI_HELP_ASPECT,
    UI_HELP_GAME_ASPECT,
    UI_HELP_FPS_LIMIT,
    UI_HELP_VK_PRESENT,
    UI_HELP_CAMERA_WIDTH,
    UI_HELP_PRESET,
    UI_HELP_UPSCALER,
    UI_HELP_FSR_SHARPNESS,
    UI_HELP_SCENE_SCALE,
    UI_HELP_DYNAMIC_RES,
    UI_HELP_ANISO,
    UI_HELP_BRIGHTNESS,
    UI_HELP_SATURATION,
    UI_HELP_DOF,
    UI_HELP_AA,
    UI_HELP_SHADOWS,
    UI_HELP_BLOOM,
    UI_HELP_SHARPEN,
    UI_HELP_VIGNETTE,
    UI_HELP_VOLUME,
    UI_HELP_GAME_VOLUME,
    UI_HELP_MUSIC_VOLUME,
    UI_HELP_VOICE_VOLUME,
    UI_HELP_EFFECTS_VOLUME,
    UI_HELP_MOVIE_VOLUME,
    UI_HELP_BACKGROUND_MUTE,
    UI_HELP_OUTPUT_DEVICE,
    UI_HELP_CONTROLLER,
    UI_HELP_RUMBLE,
    UI_HELP_LEFT_DEADZONE,
    UI_HELP_RIGHT_DEADZONE,
    UI_HELP_INVERT_RIGHT_X,
    UI_HELP_INVERT_RIGHT_Y,
    UI_HELP_STICK_SENSITIVITY,
    UI_HELP_MOUSE_CAMERA,
    UI_HELP_MOUSE_SENSITIVITY,
    UI_HELP_GLYPHS,
    UI_HELP_OPERATION_MODE,
    UI_HELP_LANG,
    UI_HELP_UI_LANG,
    UI_HELP_ASSUME_FOCUS,
    UI_HELP_BACKGROUND_INPUT,
    UI_HELP_FPS_OVERLAY,
    UI_LABEL_REPORT_PROBLEM,
    UI_HELP_REPORT_PROBLEM,
    UI_NOTICE_REPORT_OK,
    UI_NOTICE_REPORT_FAIL,
    UI_STEP_PRECOMPILE,
    UI_STEP_PREWARM,
    UI_PRECOMPILE_PROGRESS,
    UI_PRECOMPILE_SCAN,
    UI_PRECOMPILE_SKIP,
    UI_NOTICE_PRECOMPILE_SKIPPED,
    UI_NOTICE_PRECOMPILE_DONE,
    UI_NOTICE_INSTALLED_SKIPPED,
    UI_UPDATED_SKIPPED,
    UI_LABEL_P2_INPUT,
    UI_CHOICE_GAMEPAD,
    UI_CHOICE_KEYBOARD,
    UI_HELP_P2_INPUT,
    UI_LABEL_HD_RUMBLE,
    UI_HELP_HD_RUMBLE,
    UI_LABEL_MOD_LOADER,
    UI_HELP_MOD_LOADER,
    UI_ESPANOL,
    UI_FRANCAIS,
    UI_DEUTSCH,
    UI_ITALIANO,
    UI_PORTUGUES_BR,
    UI_STAR_GITHUB,
    UI_UPDATES_BY_RECOMPLAUNCHER,
    UI_BADGE_RECOMPLAUNCHER,
    UI_KEY_COUNT
} UiKey;

// The active launcher language, set by prefs_load (prefs.c) from the settings.ini values.
extern int g_ui_lang;
// Tests set this Windows UI language id (for example 0x0409 English or 0x0C0A Spanish); 0 asks Windows.
extern unsigned short g_ui_test_langid;

static inline const char *ui_key_name(UiKey k) {
    static const char *const keys[UI_KEY_COUNT] = {
        "ui.app_name",   // UI_APP_NAME
        "ui.launcher",   // UI_LAUNCHER
        "ui.settings",   // UI_SETTINGS
        "common.on",   // UI_ON
        "common.off",   // UI_OFF
        "common.auto",   // UI_AUTO
        "common.open",   // UI_OPEN
        "common.cancel",   // UI_CANCEL
        "common.apply",   // UI_APPLY
        "common.discard",   // UI_DISCARD
        "common.keep_editing",   // UI_KEEP_EDITING
        "common.download",   // UI_DOWNLOAD
        "common.installed",   // UI_INSTALLED
        "common.install",   // UI_INSTALL
        "common.play",   // UI_PLAY
        "common.custom",   // UI_CUSTOM
        "common.restore_defaults",   // UI_RESTORE_DEFAULTS
        "common.english",   // UI_ENGLISH
        "common.spanish",   // UI_SPANISH
        "ui.sidebar.playing",   // UI_STATUS_PLAYING
        "ui.sidebar.working",   // UI_STATUS_WORKING
        "ui.sidebar.update_ready",   // UI_STATUS_UPDATE_READY
        "ui.sidebar.ready",   // UI_STATUS_READY
        "ui.sidebar.setup",   // UI_STATUS_SETUP
        "ui.status.something_wrong",   // UI_SOMETHING_WRONG
        "ui.status.open_logs",   // UI_OPEN_LOGS
        "ui.status.dismiss",   // UI_DISMISS
        "ui.status.step_of",   // UI_STEP_OF
        "ui.status.game_running",   // UI_GAME_RUNNING
        "ui.status.working",   // UI_WORKING
        "ui.home.now_playing",   // UI_NOW_PLAYING
        "ui.home.update_available",   // UI_UPDATE_AVAILABLE
        "ui.home.ready_to_play",   // UI_READY_TO_PLAY
        "ui.home.setup_required",   // UI_SETUP_REQUIRED
        "ui.home.crafted",   // UI_HERO_CRAFTED
        "ui.home.recomp",   // UI_HERO_RECOMP
        "ui.home.desc_installed",   // UI_DESC_INSTALLED
        "ui.home.desc_not_installed",   // UI_DESC_NOT_INSTALLED
        "ui.home.btn_playing",   // UI_BTN_PLAYING
        "ui.home.btn_working",   // UI_BTN_WORKING
        "ui.home.btn_update_first",   // UI_BTN_UPDATE_FIRST
        "ui.home.btn_play",   // UI_BTN_PLAY
        "ui.home.btn_install",   // UI_BTN_INSTALL
        "ui.home.btn_set_up",   // UI_BTN_SET_UP
        "ui.home.btn_settings",   // UI_BTN_SETTINGS
        "ui.home.btn_game_files",   // UI_BTN_GAME_FILES
        "ui.home.update_hint",   // UI_UPDATE_HINT
        "ui.home.badge_pending",   // UI_BADGE_PENDING
        "ui.home.update_required",   // UI_UPDATE_REQUIRED
        "ui.home.setup_game",   // UI_SETUP_GAME
        "ui.home.update_101",   // UI_UPDATE_1_0_1
        "ui.home.game_files_title",   // UI_GAME_FILES_TITLE
        "ui.home.pc_options",   // UI_PC_OPTIONS
        "ui.home.graphics_audio",   // UI_GRAPHICS_AUDIO
        "ui.home.releases",   // UI_RELEASES
        "ui.home.install_update",   // UI_INSTALL_UPDATE
        "ui.home.check_updates",   // UI_CHECK_UPDATES
        "ui.home.local_folder",   // UI_LOCAL_FOLDER
        "ui.home.saves_logs",   // UI_SAVES_LOGS
        "ui.home.open_settings",   // UI_OPEN_SETTINGS
        "ui.files.heading",   // UI_GAME_FILES_HEADING
        "ui.files.sub",   // UI_GAME_FILES_SUB
        "ui.files.base_game",   // UI_BASE_GAME
        "ui.files.keys",   // UI_KEYS
        "ui.files.hint_base",   // UI_HINT_BASE
        "ui.files.hint_update",   // UI_HINT_UPDATE
        "ui.files.hint_keys",   // UI_HINT_KEYS
        "ui.files.not_chosen_optional",   // UI_NOT_CHOSEN_OPTIONAL
        "ui.files.not_chosen",   // UI_NOT_CHOSEN
        "ui.files.choose",   // UI_CHOOSE
        "ui.files.fact_disk",   // UI_FACT_DISK
        "ui.files.fact_memory",   // UI_FACT_MEMORY
        "ui.files.fact_time",   // UI_FACT_TIME
        "ui.files.step_choose",   // UI_STEP_CHOOSE_FILES
        "ui.files.step_choose_sub",   // UI_STEP_CHOOSE_FILES_SUB
        "ui.files.step_install_sub",   // UI_STEP_INSTALL_SUB
        "ui.files.step_play_sub",   // UI_STEP_PLAY_SUB
        "ui.files.rebuild",   // UI_REBUILD
        "ui.files.rebuild_note",   // UI_REBUILD_NOTE
        "ui.files.install_note_ready",   // UI_INSTALL_NOTE_READY
        "ui.files.install_note_need",   // UI_INSTALL_NOTE_NEED
        "ui.settings.state_close_game",   // UI_STATE_CLOSE_GAME
        "ui.settings.state_wait_task",   // UI_STATE_WAIT_TASK
        "ui.settings.state_changes_next",   // UI_STATE_CHANGES_NEXT
        "ui.settings.switch_tabs",   // UI_SWITCH_TABS
        "ui.settings.controls_note",   // UI_CONTROLS_NOTE
        "ui.settings.tab_default_toast",   // UI_TAB_DEFAULT_TOAST
        "ui.settings.apply_changes",   // UI_APPLY_CHANGES
        "ui.settings.all_saved",   // UI_ALL_SAVED
        "ui.settings.saved_toast",   // UI_SAVED_TOAST
        "ui.settings.save_bad_toast",   // UI_SAVE_BAD_TOAST
        "ui.settings.launcher_note",   // UI_LAUNCHER_TAB_NOTE
        "ui.launcher_tab.downloading",   // UI_DOWNLOADING
        "ui.launcher_tab.downloading_pct",   // UI_DOWNLOADING_PCT
        "ui.launcher_tab.no_ngx_win",   // UI_NO_NGX_WIN
        "ui.launcher_tab.no_ngx_linux",   // UI_NO_NGX_LINUX
        "ui.launcher_tab.dlss_installed",   // UI_DLSS_INSTALLED_STATE
        "ui.launcher_tab.dlss_not_downloaded",   // UI_DLSS_NOT_DOWNLOADED
        "ui.launcher_tab.dlss_title",   // UI_DLSS_ROW_TITLE
        "ui.launcher_tab.safe_display",   // UI_SAFE_DISPLAY
        "ui.launcher_tab.safe_on",   // UI_SAFE_ON_DESC
        "ui.launcher_tab.safe_off",   // UI_SAFE_OFF_DESC
        "ui.launcher_tab.reset_all",   // UI_RESET_ALL_SETTINGS
        "ui.launcher_tab.reset_all_desc",   // UI_RESET_ALL_DESC
        "ui.launcher_tab.profile_folder",   // UI_PROFILE_FOLDER
        "ui.launcher_tab.profile_folder_desc",   // UI_PROFILE_FOLDER_DESC
        "ui.launcher_tab.license",   // UI_LICENSE
        "ui.launcher_tab.reset_ellipsis",   // UI_RESET_ELLIPSIS
        "ui.launcher_tab.write_fail",   // UI_WRITE_SETTINGS_FAIL
        "ui.launcher_tab.safe_on_toast",   // UI_SAFE_ON_TOAST
        "ui.launcher_tab.safe_off_toast",   // UI_SAFE_OFF_TOAST
        "ui.launcher_tab.reset_modal_title",   // UI_RESET_MODAL_TITLE
        "ui.launcher_tab.reset_modal_text",   // UI_RESET_MODAL_TEXT
        "ui.launcher_tab.reset_button",   // UI_RESET_BUTTON
        "ui.modal.dlss_title",   // UI_DLSS_MODAL_TITLE
        "ui.modal.dlss_text",   // UI_DLSS_MODAL_TEXT
        "ui.modal.read_license",   // UI_READ_LICENSE
        "ui.modal.leave_title",   // UI_LEAVE_MODAL_TITLE
        "ui.modal.leave_text",   // UI_LEAVE_MODAL_TEXT
        "ui.modal.quit_title",   // UI_QUIT_MODAL_TITLE
        "ui.modal.quit_text",   // UI_QUIT_MODAL_TEXT
        "ui.modal.stop_and_quit",   // UI_STOP_AND_QUIT
        "ui.modal.keep_going",   // UI_KEEP_GOING
        "ui.modal.reset_done",   // UI_RESET_DONE_TOAST
        "ui.modal.nothing_to_reset",   // UI_NOTHING_TO_RESET_TOAST
        "ui.modal.reset_failed",   // UI_RESET_FAILED_TOAST
        "ui.modal.save_kept",   // UI_SAVE_KEPT_TOAST
        "ui.dialog.filter_game",   // UI_FILTER_GAME
        "ui.dialog.filter_all",   // UI_FILTER_ALL_FILES
        "ui.dialog.filter_update",   // UI_FILTER_UPDATE
        "ui.dialog.filter_keys",   // UI_FILTER_KEYS
        "ui.prefs.custom_percent",   // UI_CUSTOM_PERCENT
        "ui.prefs.custom_fps",   // UI_CUSTOM_FPS
        "ui.prefs.display_fps",   // UI_DISPLAY_FPS
        "ui.prefs.not_connected",   // UI_NOT_CONNECTED
        "ui.prefs.fps_hint",   // UI_FPS_TYPED_HINT
        "ui.task.step_check_space",   // UI_STEP_CHECK_SPACE
        "ui.task.step_toolchain",   // UI_STEP_TOOLCHAIN
        "ui.task.step_check_files",   // UI_STEP_CHECK_FILES
        "ui.task.step_extract",   // UI_STEP_EXTRACT
        "ui.task.step_generate",   // UI_STEP_GENERATE
        "ui.task.step_compile",   // UI_STEP_COMPILE
        "ui.task.step_translator",   // UI_STEP_TRANSLATOR
        "ui.task.step_installing",   // UI_STEP_INSTALLING
        "ui.task.step_download_dlss",   // UI_STEP_DOWNLOAD_DLSS
        "ui.task.step_check_updates",   // UI_STEP_CHECK_UPDATES
        "ui.task.step_downloading",   // UI_STEP_DOWNLOADING
        "ui.task.step_unpacking",   // UI_STEP_UNPACKING
        "ui.task.step_update_launcher",   // UI_STEP_UPDATE_LAUNCHER
        "ui.task.what_check_files",   // UI_WHAT_CHECK_FILES
        "ui.task.what_extract",   // UI_WHAT_EXTRACT
        "ui.task.what_generator",   // UI_WHAT_GENERATOR
        "ui.task.what_compile",   // UI_WHAT_COMPILE
        "ui.task.err_not_found",   // UI_ERR_NOT_FOUND
        "ui.task.err_http_url",   // UI_ERR_HTTP_URL
        "ui.task.err_not_json",   // UI_ERR_NOT_JSON
        "ui.task.err_game_json",   // UI_ERR_GAME_JSON
        "ui.task.err_move_aside",   // UI_ERR_MOVE_ASIDE
        "ui.task.err_move_to",   // UI_ERR_MOVE_TO
        "ui.task.err_write_current",   // UI_ERR_WRITE_CURRENT
        "ui.task.err_write_disk",   // UI_ERR_WRITE_DISK
        "ui.task.err_disk_full_write",   // UI_ERR_DISK_FULL_WRITE
        "ui.task.err_http",   // UI_ERR_HTTP
        "ui.task.err_connection",   // UI_ERR_CONNECTION
        "ui.task.err_verify",   // UI_ERR_VERIFY
        "ui.task.err_save_download",   // UI_ERR_SAVE_DOWNLOAD
        "ui.task.err_download_attempts",   // UI_ERR_DOWNLOAD_ATTEMPTS
        "ui.task.notice_dlss_place",   // UI_NOTICE_DLSS_PLACE
        "ui.task.err_toolchain_json",   // UI_ERR_TOOLCHAIN_JSON
        "ui.task.err_release_no_asset",   // UI_ERR_RELEASE_NO_ASSET
        "ui.task.err_other_toolchain",   // UI_ERR_OTHER_TOOLCHAIN
        "ui.task.err_rename",   // UI_ERR_RENAME
        "ui.task.err_oom_explain",   // UI_ERR_OOM_EXPLAIN
        "ui.task.err_no_disk_explain",   // UI_ERR_NO_DISK_EXPLAIN
        "ui.task.err_keys_unusable",   // UI_ERR_KEYS_UNUSABLE
        "ui.task.err_title_key",   // UI_ERR_TITLE_KEY
        "ui.task.err_dump_mismatch",   // UI_ERR_DUMP_MISMATCH
        "ui.task.err_tool_failed",   // UI_ERR_TOOL_FAILED
        "ui.task.no_output",   // UI_NO_OUTPUT
        "ui.task.err_start_tool",   // UI_ERR_START_TOOL
        "ui.task.err_glibc",   // UI_ERR_GLIBC
        "ui.task.err_path_long",   // UI_ERR_PATH_LONG
        "ui.task.err_choose_base",   // UI_ERR_CHOOSE_BASE
        "ui.task.err_choose_keys",   // UI_ERR_CHOOSE_KEYS
        "ui.task.err_base_missing",   // UI_ERR_BASE_MISSING
        "ui.task.err_keys_missing",   // UI_ERR_KEYS_MISSING
        "ui.task.err_update_missing",   // UI_ERR_UPDATE_MISSING
        "ui.task.err_disk_install",   // UI_ERR_DISK_INSTALL
        "ui.task.err_mem_install",   // UI_ERR_MEM_INSTALL
        "ui.task.err_write_extract",   // UI_ERR_WRITE_EXTRACT
        "ui.task.err_unsupported_version",   // UI_ERR_UNSUPPORTED_VERSION
        "ui.err.unsupported_build",   // UI_ERR_UNSUPPORTED_BUILD
        "ui.task.err_base_no_game",   // UI_ERR_BASE_NO_GAME
        "ui.task.err_no_update_found",   // UI_ERR_NO_UPDATE_FOUND
        "ui.task.err_sync",   // UI_ERR_SYNC
        "ui.task.err_no_translator",   // UI_ERR_NO_TRANSLATOR
        "ui.task.err_copy",   // UI_ERR_COPY
        "ui.task.err_chmod",   // UI_ERR_CHMOD
        "ui.task.err_write_journal",   // UI_ERR_WRITE_JOURNAL
        "ui.task.err_no_versions",   // UI_ERR_NO_VERSIONS
        "ui.task.notice_installed_no_dlss",   // UI_NOTICE_INSTALLED_NO_DLSS
        "ui.task.notice_installed",   // UI_NOTICE_INSTALLED
        "ui.task.err_latest_no_tag",   // UI_ERR_LATEST_NO_TAG
        "ui.task.notice_version_available",   // UI_NOTICE_VERSION_AVAILABLE
        "ui.task.notice_up_to_date",   // UI_NOTICE_UP_TO_DATE
        "ui.task.err_cannot_list",   // UI_ERR_CANNOT_LIST
        "ui.task.err_no_launcher_files",   // UI_ERR_NO_LAUNCHER_FILES
        "ui.task.err_release_assets",   // UI_ERR_RELEASE_ASSETS
        "ui.task.err_release_mismatch",   // UI_ERR_RELEASE_MISMATCH
        "ui.task.err_zip_content",   // UI_ERR_ZIP_CONTENT
        "ui.task.err_put_versions",   // UI_ERR_PUT_VERSIONS
        "ui.task.notice_launcher_updated",   // UI_NOTICE_LAUNCHER_UPDATED
        "ui.task.notice_updated",   // UI_NOTICE_UPDATED
        "ui.task.updated_no_dlss",   // UI_UPDATED_NO_DLSS
        "ui.task.err_no_update_before_play_ver",   // UI_ERR_NO_UPDATE_BEFORE_PLAY_VER
        "ui.task.err_no_update_before_play",   // UI_ERR_NO_UPDATE_BEFORE_PLAY
        "ui.task.err_not_installed",   // UI_ERR_NOT_INSTALLED
        "ui.task.notice_dlss_dl_failed",   // UI_NOTICE_DLSS_DL_FAILED
        "ui.task.err_start_game",   // UI_ERR_START_GAME
        "ui.task.err_game_exit",   // UI_ERR_GAME_EXIT
        "ui.err.device_lost.title",   // UI_ERR_DEVICE_LOST_TITLE
        "ui.err.device_lost.body",   // UI_ERR_DEVICE_LOST_BODY
        "ui.task.no_log",   // UI_NO_LOG
        "schema.tab.display",   // UI_TAB_DISPLAY
        "schema.tab.graphics",   // UI_TAB_GRAPHICS
        "schema.tab.audio",   // UI_TAB_AUDIO
        "schema.tab.controls",   // UI_TAB_CONTROLS
        "schema.tab.general",   // UI_TAB_GENERAL
        "schema.label.window_mode",   // UI_LABEL_WINDOW_MODE
        "schema.label.window_size",   // UI_LABEL_WINDOW_SIZE
        "schema.label.aspect",   // UI_LABEL_ASPECT
        "schema.label.game_aspect",   // UI_LABEL_GAME_ASPECT
        "schema.label.fps_limit",   // UI_LABEL_FPS_LIMIT
        "schema.label.vsync",   // UI_LABEL_VSYNC
        "schema.label.camera_width",   // UI_LABEL_CAMERA_WIDTH
        "schema.label.preset",   // UI_LABEL_PRESET
        "schema.label.upscaler",   // UI_LABEL_UPSCALER
        "schema.label.fsr_sharpness",   // UI_LABEL_FSR_SHARPNESS
        "schema.label.scene_scale",   // UI_LABEL_SCENE_SCALE
        "schema.label.dynamic_res",   // UI_LABEL_DYNAMIC_RES
        "schema.label.aniso",   // UI_LABEL_ANISO
        "schema.label.brightness",   // UI_LABEL_BRIGHTNESS
        "schema.label.saturation",   // UI_LABEL_SATURATION
        "schema.label.dof",   // UI_LABEL_DOF
        "schema.label.aa",   // UI_LABEL_AA
        "schema.label.shadows",   // UI_LABEL_SHADOWS
        "schema.label.bloom",   // UI_LABEL_BLOOM
        "schema.label.sharpen",   // UI_LABEL_SHARPEN
        "schema.label.vignette",   // UI_LABEL_VIGNETTE
        "schema.label.master_volume",   // UI_LABEL_MASTER_VOLUME
        "schema.label.game_mix",   // UI_LABEL_GAME_MIX
        "schema.label.music",   // UI_LABEL_MUSIC
        "schema.label.voices",   // UI_LABEL_VOICES
        "schema.label.effects",   // UI_LABEL_EFFECTS
        "schema.label.movie_mix",   // UI_LABEL_MOVIE_MIX
        "schema.label.mute_background",   // UI_LABEL_MUTE_BACKGROUND
        "schema.label.output_device",   // UI_LABEL_OUTPUT_DEVICE
        "schema.label.controller",   // UI_LABEL_CONTROLLER
        "schema.label.rumble",   // UI_LABEL_RUMBLE
        "schema.label.left_deadzone",   // UI_LABEL_LEFT_DEADZONE
        "schema.label.right_deadzone",   // UI_LABEL_RIGHT_DEADZONE
        "schema.label.invert_right_x",   // UI_LABEL_INVERT_RX
        "schema.label.invert_right_y",   // UI_LABEL_INVERT_RY
        "schema.label.stick_speed",   // UI_LABEL_STICK_SPEED
        "schema.label.mouse_camera",   // UI_LABEL_MOUSE_CAMERA
        "schema.label.mouse_sensitivity",   // UI_LABEL_MOUSE_SENS
        "schema.label.glyphs",   // UI_LABEL_GLYPHS
        "schema.label.console_mode",   // UI_LABEL_CONSOLE_MODE
        "schema.label.text_language",   // UI_LABEL_TEXT_LANG
        "schema.label.ui_language",   // UI_LABEL_UI_LANG
        "schema.label.run_background",   // UI_LABEL_RUN_BG
        "schema.label.gamepad_background",   // UI_LABEL_GAMEPAD_BG
        "schema.label.fps_overlay",   // UI_LABEL_FPS_OVERLAY
        "schema.choice.unlimited",   // UI_CHOICE_UNLIMITED
        "schema.choice.docked",   // UI_CHOICE_DOCKED
        "schema.choice.handheld",   // UI_CHOICE_HANDHELD
        "schema.choice.lang_en_us",   // UI_CHOICE_LANG_EN_US
        "schema.choice.lang_en_gb",   // UI_CHOICE_LANG_EN_GB
        "schema.choice.lang_ja",   // UI_CHOICE_LANG_JA
        "schema.choice.lang_fr",   // UI_CHOICE_LANG_FR
        "schema.choice.lang_fr_ca",   // UI_CHOICE_LANG_FR_CA
        "schema.choice.lang_de",   // UI_CHOICE_LANG_DE
        "schema.choice.lang_es_419",   // UI_CHOICE_LANG_ES_419
        "schema.choice.lang_it",   // UI_CHOICE_LANG_IT
        "schema.choice.lang_nl",   // UI_CHOICE_LANG_NL
        "schema.choice.lang_ru",   // UI_CHOICE_LANG_RU
        "schema.choice.lang_ko",   // UI_CHOICE_LANG_KO
        "schema.choice.lang_zh_hans",   // UI_CHOICE_LANG_ZH_HANS
        "schema.choice.lang_zh_hant",   // UI_CHOICE_LANG_ZH_HANT
        "schema.choice.bilinear",   // UI_CHOICE_BILINEAR
        "schema.choice.zero_off",   // UI_CHOICE_ZERO_OFF
        "schema.choice.native",   // UI_CHOICE_NATIVE
        "schema.choice.full",   // UI_CHOICE_FULL
        "schema.choice.windowed",   // UI_CHOICE_WINDOWED
        "schema.choice.borderless",   // UI_CHOICE_BORDERLESS
        "schema.choice.fullscreen",   // UI_CHOICE_FULLSCREEN
        "schema.choice.fast",   // UI_CHOICE_FAST
        "schema.choice.fit",   // UI_CHOICE_FIT
        "schema.choice.stretch",   // UI_CHOICE_STRETCH
        "schema.choice.muted",   // UI_CHOICE_MUTED
        "schema.choice.low",   // UI_CHOICE_LOW
        "schema.choice.normal",   // UI_CHOICE_NORMAL
        "schema.choice.strong",   // UI_CHOICE_STRONG
        "schema.choice.balanced",   // UI_CHOICE_BALANCED
        "schema.choice.high",   // UI_CHOICE_HIGH
        "schema.choice.ultra",   // UI_CHOICE_ULTRA
        "schema.choice.game",   // UI_CHOICE_GAME
        "schema.choice.generic",   // UI_CHOICE_GENERIC
        "schema.unused.env",   // UI_UNUSED_ENV
        "schema.unused.borderless",   // UI_UNUSED_BORDERLESS
        "schema.unused.background_input",   // UI_UNUSED_BG_INPUT
        "schema.unused.render_scale",   // UI_UNUSED_RENDER_SCALE
        "schema.unused.mouse_camera",   // UI_UNUSED_MOUSE_CAMERA
        "schema.unused.audio_off",   // UI_UNUSED_AUDIO_OFF
        "schema.unused.fsr_bilinear",   // UI_UNUSED_BILINEAR
        "schema.unused.fsr_dlss",   // UI_UNUSED_DLSS_SHARP
        "schema.help.window_mode",   // UI_HELP_WINDOW_MODE
        "schema.help.window_size",   // UI_HELP_WINDOW_SIZE
        "schema.help.aspect",   // UI_HELP_ASPECT
        "schema.help.game_aspect",   // UI_HELP_GAME_ASPECT
        "schema.help.fps_limit",   // UI_HELP_FPS_LIMIT
        "schema.help.vk_present",   // UI_HELP_VK_PRESENT
        "schema.help.camera_width",   // UI_HELP_CAMERA_WIDTH
        "schema.help.preset",   // UI_HELP_PRESET
        "schema.help.upscaler",   // UI_HELP_UPSCALER
        "schema.help.fsr_sharpness",   // UI_HELP_FSR_SHARPNESS
        "schema.help.scene_scale",   // UI_HELP_SCENE_SCALE
        "schema.help.dynamic_res",   // UI_HELP_DYNAMIC_RES
        "schema.help.aniso",   // UI_HELP_ANISO
        "schema.help.brightness",   // UI_HELP_BRIGHTNESS
        "schema.help.saturation",   // UI_HELP_SATURATION
        "schema.help.dof",   // UI_HELP_DOF
        "schema.help.aa",   // UI_HELP_AA
        "schema.help.shadows",   // UI_HELP_SHADOWS
        "schema.help.bloom",   // UI_HELP_BLOOM
        "schema.help.sharpen",   // UI_HELP_SHARPEN
        "schema.help.vignette",   // UI_HELP_VIGNETTE
        "schema.help.volume",   // UI_HELP_VOLUME
        "schema.help.game_volume",   // UI_HELP_GAME_VOLUME
        "schema.help.music_volume",   // UI_HELP_MUSIC_VOLUME
        "schema.help.voice_volume",   // UI_HELP_VOICE_VOLUME
        "schema.help.effects_volume",   // UI_HELP_EFFECTS_VOLUME
        "schema.help.movie_volume",   // UI_HELP_MOVIE_VOLUME
        "schema.help.background_mute",   // UI_HELP_BACKGROUND_MUTE
        "schema.help.output_device",   // UI_HELP_OUTPUT_DEVICE
        "schema.help.controller",   // UI_HELP_CONTROLLER
        "schema.help.rumble",   // UI_HELP_RUMBLE
        "schema.help.left_deadzone",   // UI_HELP_LEFT_DEADZONE
        "schema.help.right_deadzone",   // UI_HELP_RIGHT_DEADZONE
        "schema.help.invert_right_x",   // UI_HELP_INVERT_RIGHT_X
        "schema.help.invert_right_y",   // UI_HELP_INVERT_RIGHT_Y
        "schema.help.stick_sensitivity",   // UI_HELP_STICK_SENSITIVITY
        "schema.help.mouse_camera",   // UI_HELP_MOUSE_CAMERA
        "schema.help.mouse_sensitivity",   // UI_HELP_MOUSE_SENSITIVITY
        "schema.help.glyphs",   // UI_HELP_GLYPHS
        "schema.help.operation_mode",   // UI_HELP_OPERATION_MODE
        "schema.help.lang",   // UI_HELP_LANG
        "schema.help.ui_lang",   // UI_HELP_UI_LANG
        "schema.help.assume_focus",   // UI_HELP_ASSUME_FOCUS
        "schema.help.background_input",   // UI_HELP_BACKGROUND_INPUT
        "schema.help.fps_overlay",   // UI_HELP_FPS_OVERLAY
        "schema.label.report_problem",   // UI_LABEL_REPORT_PROBLEM
        "schema.help.report_problem",   // UI_HELP_REPORT_PROBLEM
        "ui.notice.report_ok",   // UI_NOTICE_REPORT_OK
        "ui.notice.report_fail",   // UI_NOTICE_REPORT_FAIL
        "ui.task.step_precompile",   // UI_STEP_PRECOMPILE
        "ui.task.step_prewarm",   // UI_STEP_PREWARM
        "ui.task.precompile_progress",   // UI_PRECOMPILE_PROGRESS
        "ui.task.precompile_scan",   // UI_PRECOMPILE_SCAN
        "ui.task.precompile_skip",   // UI_PRECOMPILE_SKIP
        "ui.task.notice_precompile_skipped",   // UI_NOTICE_PRECOMPILE_SKIPPED
        "ui.task.notice_precompile_done",   // UI_NOTICE_PRECOMPILE_DONE
        "ui.task.notice_installed_skipped",   // UI_NOTICE_INSTALLED_SKIPPED
        "ui.task.updated_skipped",   // UI_UPDATED_SKIPPED
        "schema.label.p2_input",   // UI_LABEL_P2_INPUT
        "schema.choice.gamepad",   // UI_CHOICE_GAMEPAD
        "schema.choice.keyboard",   // UI_CHOICE_KEYBOARD
        "schema.help.p2_input",   // UI_HELP_P2_INPUT
        "schema.label.hd_rumble",   // UI_LABEL_HD_RUMBLE
        "schema.help.hd_rumble",   // UI_HELP_HD_RUMBLE
        "schema.label.mod_loader",   // UI_LABEL_MOD_LOADER
        "schema.help.mod_loader",   // UI_HELP_MOD_LOADER
        "common.espanol",   // UI_ESPANOL
        "common.francais",   // UI_FRANCAIS
        "common.deutsch",   // UI_DEUTSCH
        "common.italiano",   // UI_ITALIANO
        "common.portugues_br",   // UI_PORTUGUES_BR
        "github.star",   // UI_STAR_GITHUB
        "ui.updates_by_recomplauncher",   // UI_UPDATES_BY_RECOMPLAUNCHER
        "ui.badge_recomplauncher",   // UI_BADGE_RECOMPLAUNCHER
    };
    return (unsigned)k < UI_KEY_COUNT ? keys[k] : "";
}

static inline const char *ui_en_text(UiKey k) {
    static const char *const en[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Launcher",
        "Settings",
        "On",
        "Off",
        "Auto",
        "Open",
        "Cancel",
        "Apply",
        "Discard",
        "Keep editing",
        "Download",
        "Installed",
        "Install",
        "Play",
        "Custom",
        "Restore defaults",
        "English",
        "Spanish",
        "Playing",
        "Working...",
        "Update ready",
        "Ready to play",
        "Setup needed",
        "Something went wrong",
        "Open logs",
        "Dismiss",
        "Step %d of %d",
        "The game is running",
        "Working",
        "Now Playing",
        "Update Available",
        "Ready to Play",
        "Setup Required",
        "Crafted",
        "Recomp",
        "Native PC port of Yoshi's Crafted World. High resolution, unlocked frame rates, FSR upscaling, and your saves kept safely in profile/.",
        "Fan-made native PC recompilation of Yoshi's Crafted World. Choose your own game dump and keys to build and play on Windows.",
        "PLAYING",
        "WORKING...",
        "UPDATE FIRST",
        "PLAY",
        "INSTALL",
        "SET UP",
        "SETTINGS",
        "GAME FILES",
        "Install the update before playing.",
        "Pending",
        "Update required",
        "Set up game",
        "Update 1.0.1",
        "Game Files",
        "PC Options",
        "Graphics & Audio",
        "Releases",
        "Install Update",
        "Check Updates",
        "Local Folder",
        "Saves & Logs",
        "OPEN SETTINGS  >",
        "Game files",
        "Builds Yoshi's Crafted World from your own dump. Your files and keys never leave this PC.",
        "Base game",
        "Keys",
        "NSP or XCI, from your cartridge or the eShop",
        "NSP, not needed if merged into the base game",
        "prod.keys, dumped from your own console",
        "Not chosen (optional)",
        "Not chosen",
        "Choose",
        "About 20 GB free disk space",
        "4 GB free memory (8 GB builds faster)",
        "20 to 30 minutes the first time",
        "Choose your files",
        "Your dump and your keys",
        "Builds a native PC game",
        "Saves stay in profile/",
        "Rebuild",
        "Rebuild makes the game again from these files, keeping your saves and the shader cache.",
        "Install downloads the build tools (about 190 MB), unpacks your game and compiles it.",
        "Choose the base game and the keys to install. The update is needed unless merged in.",
        "Close the game to change settings here",
        "Wait for the task to finish",
        "Changes apply the next time you play",
        "Q / E  or  LB / RB  switch tabs",
        "Key and button mapping is in the game: Options, PC Settings, Controls, Map controls.",
        "This tab's defaults are staged: Apply saves them.",
        "Apply %d change%s",
        "All saved",
        "Saved. Your settings apply the next time you play.",
        "Could not write profile/settings.ini. Check that the folder is writable.",
        "These act at once. Press F1 in-game to open the overlay.",
        "Downloading...",
        "Downloading... %d%%",
        "Not available: this PC has no NVIDIA driver with DLSS support.",
        "Not offered on Linux yet: the game upscales with FSR.",
        "Installed: game/nvngx_dlss.dll is in place.",
        "Not downloaded. The game uses AMD FSR, which is built in.",
        "NVIDIA DLSS (experimental)",
        "Safe display",
        "On: a 1280 x 720 window at 60 FPS with VSync and plain graphics. Off puts your own display settings back.",
        "A 1280 x 720 window at 60 FPS with VSync and plain graphics, for when the game shows nothing.",
        "Reset all settings",
        "Every PC setting back to its default, key bindings included. Your saves are kept.",
        "Profile folder",
        "Your saves and settings.ini.",
        "License",
        "Reset...",
        "Could not write profile/settings.ini.",
        "Safe display is on: a 720p window at 60 FPS the next time you play.",
        "Safe display is off: your own display settings are back.",
        "Reset every setting?",
        "Every PC setting goes back to its default, including window, graphics, audio and key bindings. Your saves are not touched. This cannot be undone.",
        "Reset",
        "Download NVIDIA DLSS?",
        "The launcher fetches nvngx_dlss.dll %s (56 MB) from NVIDIA's own repository, github.com/NVIDIA/DLSS, checks its SHA-256 and puts it in game/. This launcher does not ship it; NVIDIA's RTX SDK license applies to it.",
        "Read the license",
        "Apply your changes?",
        "You changed %d setting%s. Apply saves them for the next time you play.",
        "Stop and quit?",
        "A task is running. Quitting stops it; the game you had before stays as it was.",
        "Stop and quit",
        "Keep going",
        "Every setting is back to its default.",
        "Nothing to reset: every setting is at its default.",
        "Reset failed. Check profile/settings.ini permissions.",
        "Could not write profile/settings.ini; your changes are kept.",
        "Switch game (NSP, XCI)",
        "All files",
        "Switch update (NSP)",
        "Keys (prod.keys)",
        "Custom (%d%%)",
        "Custom (%d FPS)",
        "Display (%d FPS)",
        "(not connected)",
        " Type a number from 30 to 240 for a custom limit.",
        "Checking settings and space",
        "Toolchain",
        "Checking the game files",
        "Extracting the game data",
        "Generating C from the game code",
        "Compiling the game",
        "Shader translator",
        "Installing",
        "Downloading NVIDIA DLSS",
        "Checking for updates",
        "Downloading",
        "Unpacking",
        "Updating the launcher",
        "Checking the game files",
        "Extracting",
        "The generator",
        "The compile",
        "not found: %s",
        "%s answered HTTP %d",
        "%s did not answer JSON",
        "versions/%s/game.json is missing or damaged; unzip the release again",
        "cannot move %s aside (is the game running?)",
        "cannot move %s to %s",
        "cannot write current.txt",
        "cannot write the file to disk",
        "out of disk space writing the file",
        "the server answered HTTP %d",
        "the connection failed",
        "the downloaded file could not be verified",
        "the downloaded file could not be saved",
        "could not download the file after %d attempts (%s). Try again.",
        "DLSS is in place. Pick it in the game: Options, PC Settings, Graphics.",
        "versions/%s/toolchain.json is missing or damaged; unzip the release again",
        "release %s has no %s",
        "%s holds another toolchain",
        "cannot rename %s",
        "out of memory. %s needs about 1.5 GB per worker and %.1f GB are free now; close other programs and try again (log: logs/task.log)",
        "out of disk space on the launcher's drive: %.1f GB free. Free some space and try again",
        "the keys file is not usable: %s",
        "a title key is missing (keys file or ticket): %s",
        "the game files do not match the known-good dump of this version (%s). Dump them again",
        "%s failed (exit code %lld): %s",
        "no output",
        "cannot start %s: %s",
        "this system's C library is glibc %s, and the build tools and the game need 2.38 or newer. Update the system and try again",
        "the launcher's folder path is %zu characters long, and the install takes at most %d, because Windows opens no file whose path is longer than %d. Move the launcher's folder to a shorter path, such as C:\\\\CraftedRecomp, and try again",
        "choose your base game file (NSP or XCI) first",
        "choose your keys file first",
        "the base game file is not there: %s",
        "the keys file is not there: %s",
        "the update file is not there: %s",
        "out of disk space: the install needs about %.0f GB free on the launcher's drive and %.1f GB are",
        "out of memory: building needs at least 2.5 GB of free memory and %.1f GB are free. Close other programs and try again",
        "cannot write work/extract.toml",
        "unsupported game version: the update files are %s; only %s (v%ld) is supported. Choose the %s update",
        "Unsupported game build: exefs/main has an unknown Build ID. Only Yoshi's Crafted World version 1.0.1 is supported. Use the 1.0.1 update files and try again.",
        "the base game file holds no Yoshi's Crafted World (title %s)",
        "no Yoshi's Crafted World update among your files; %s (v%ld) is required: choose its file as the update, or a base game file with it merged in",
        "cannot sync work/src: %s",
        "versions/%s/xlate/ has no translator; unzip the release again",
        "cannot copy %s (out of disk space?)",
        "cannot make %s executable",
        "cannot write update.journal",
        "this folder has no versions/%s: unzip the whole release archive here",
        "Installed, without DLSS: its download failed. Press Play.",
        "Installed. Press Play.",
        "the latest release has no tag",
        "Version %s is available. Install it before playing.",
        "Up to date (%s).",
        "cannot list %s: %s",
        "%s holds no launcher files",
        "release %s has no release.json or %s",
        "release.json of %s does not describe %s",
        "%s does not hold version %s",
        "cannot put versions/%s in place",
        "Launcher updated to %s. Press Install to set up the game.",
        "Updated to %s%s.",
        ", without DLSS: its download failed",
        "version %s is available: install the update before playing",
        "an update is available: install it before playing",
        "the game is not installed yet: press Install",
        "DLSS could not be downloaded; FSR stands in for it.",
        "cannot start %s",
        "the game stopped with exit code %lld (0x%llx). The end of game/logs/yoshi_game.log:\\n%s",
        "Graphics device lost",
        "The graphics driver stopped responding (VK_ERROR_DEVICE_LOST). Try lowering the resolution or graphics preset, or launch with Safe Display enabled. Diagnostic details were written to the log.",
        "(no log)",
        "Display",
        "Graphics",
        "Audio",
        "Controls",
        "General",
        "Window mode",
        "Window size",
        "Picture fit",
        "Game aspect",
        "Frame limit",
        "VSync",
        "Camera width",
        "Graphics preset",
        "Upscaler",
        "FSR sharpness",
        "3D render scale",
        "Dynamic resolution",
        "Anisotropic filtering",
        "Brightness",
        "Saturation",
        "Depth of field",
        "Anti-aliasing",
        "Shadows",
        "Bloom",
        "Sharpening",
        "Vignette",
        "Master volume",
        "Game mix",
        "Music",
        "Voices",
        "Effects",
        "Movie mix",
        "Mute in background",
        "Output device",
        "Controller",
        "Rumble",
        "Left stick dead zone",
        "Right stick dead zone",
        "Invert right stick X",
        "Invert right stick Y",
        "Right stick speed",
        "Mouse camera",
        "Mouse sensitivity",
        "Button glyphs",
        "Console mode",
        "Text language",
        "Interface language",
        "Run in background",
        "Gamepad in background",
        "FPS overlay",
        "Unlimited",
        "Docked",
        "Handheld",
        "English (US)",
        "English (UK)",
        "Japanese",
        "French",
        "French (Canada)",
        "German",
        "Spanish (Latin America)",
        "Italian",
        "Dutch",
        "Russian",
        "Korean",
        "Chinese (simplified)",
        "Chinese (traditional)",
        "Bilinear (game)",
        "0 (off)",
        "Native",
        "Full",
        "Windowed",
        "Borderless",
        "Fullscreen",
        "Fast",
        "Fit",
        "Stretch",
        "Muted",
        "Low",
        "Normal",
        "Strong",
        "Balanced",
        "High",
        "Ultra",
        "Game",
        "Generic",
        "Set by an environment variable, which wins over settings.ini.",
        "Borderless fills your monitor. Choose Windowed or Fullscreen to set a size.",
        "Turn on Run in background to control the game while another window has focus.",
        "The CRAFTED_RENDER_SCALE test override controls the scene.",
        "Turn on Mouse camera first.",
        "Audio output is off (CRAFTED_AUDIO=0 in your environment or settings.ini).",
        "Not used: the upscaler is bilinear.",
        "Not used: DLSS does not sharpen.",
        "Borderless: a window over the whole monitor. Fullscreen: the monitor is the game's alone, at the window size. F11 switches too. You confirm the new mode within 15 seconds. Takes effect on Apply.",
        "Windowed uses this size. Fullscreen picks the nearest supported mode. Borderless uses the desktop. You confirm the new size within 15 seconds. Takes effect on Apply.",
        "Fit: the picture keeps its shape, with black bars in a window of another shape. Stretch: it fills the window. Takes effect on Apply.",
        "The shape of the 3D view and the interface. Auto follows the window's shape. Wider shapes show more at the sides; 16:10 keeps the height and trims the sides. Applies the next time you start the game.",
        "Display follows the monitor's refresh rate up to 240 FPS. Unlimited removes the cap. Other caps can be typed into settings.ini or the launcher. Above 60 FPS is experimental and can cause glitches. Takes effect on Apply.",
        "Fast: no tearing or waiting, extra frames dropped. On: waits for the monitor. Off: no waiting, may tear. Takes effect on Apply.",
        "Widens or narrows the camera's horizontal view. 100% matches the 16:9 view; higher values show more at the sides and lower values less. Takes effect on Apply.",
        "Sets the 3D render scale, upscaler, anti-aliasing, depth of field, shadows, bloom and dynamic resolution together. It shows Custom after you change one of those settings yourself. Takes effect on Apply.",
        "FSR 1 sharpens. Bilinear is softer. FSR 3.1 and DLSS are experimental and may leave trails. DLSS needs an RTX GPU and NVIDIA's DLSS library. If either fails, FSR 1 takes over. Takes effect on Apply.",
        "How much FSR sharpens the upscaled 3D scene. 0 turns its sharpening pass off. Takes effect on Apply.",
        "Experimental. Scales each side of the 3D scene against the game's own resolution, from 50% to 200%. Dynamic resolution uses this as its ceiling. The HUD keeps its resolution. Takes effect on Apply.",
        "Off keeps the internal 3D resolution fixed during gameplay and turns the engine's dynamic resolution off. On follows the Switch behavior. Takes effect on Apply.",
        "Keeps tiled textures sharper at an angle. Higher levels can cost GPU time. Game keeps the original filtering. Off disables the added filtering. Takes effect on Apply.",
        "Adjusts the final picture. 100% keeps the original brightness. Takes effect on Apply.",
        "Adjusts the colours' intensity. 0% is grey, 100% keeps the original colours. Takes effect on Apply.",
        "Off disables depth of field for a sharper image and better performance. Native keeps the Switch blur scale. Full scales depth-of-field blur with resolution. Takes effect on Apply.",
        "SMAA 1x smooths edges with a small cost. FXAA is cheaper and softer. Off disables anti-aliasing. Takes effect on Apply.",
        "Turns the scene's dynamic shadows on or off. Takes effect on Apply.",
        "Adds a soft glow around bright lights and highlights. Takes effect on Apply.",
        "Sharpens the final picture. Off keeps the image unchanged. Higher values add a stronger edge boost. Takes effect on Apply.",
        "Adds a soft darkening around the edges of the final picture. Off keeps the whole picture at full brightness. Takes effect on Apply.",
        "Adjusts all game audio. Muted is silence. Your system volume stays the same. Takes effect on Apply.",
        "Overall gameplay level after Music, Voices and Effects. Master volume also applies. Takes effect on Apply.",
        "Music routed through the game's music bus. Movie soundtracks follow Movie mix. Takes effect on Apply.",
        "Character dialogue. Creature calls and sounds mixed with actions follow Effects. Takes effect on Apply.",
        "Actions, surroundings, creature calls and interface sounds. Takes effect on Apply.",
        "The separate audio stream of movies. Sounds the game plays over a movie keep their game mix level. Takes effect on Apply.",
        "Silences the game while another window has the focus. Returning restores your volume. Takes effect on Apply.",
        "Auto follows your system's output. A numbered device is used if it is there, else Auto. Applies the next time you start the game.",
        "Auto keeps the current gamepad. A numbered slot switches to that connected gamepad, or another one if it is missing. Takes effect on Apply.",
        "How strongly the gamepad rumbles when the game vibrates the controller. Off: never. Takes effect on Apply.",
        "Raise this if your character moves when you let go of the stick. Lower values answer smaller movements. Takes effect on Apply.",
        "Raise this if the camera drifts when you let go of the stick. Takes effect on Apply.",
        "Reverses left and right for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
        "Reverses up and down for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
        "Scales the physical right stick after its dead zone. Higher values reach full turning speed sooner. Takes effect on Apply.",
        "Hold the right mouse button and move the mouse to steer the right stick. The game limits the turning speed. Takes effect on Apply.",
        "How much mouse movement turns the camera while the right mouse button is held. Takes effect on Apply.",
        "Chooses the button icons shown on screen. Auto follows the connected controller; Switch keeps the original icons. Takes effect on Apply.",
        "Whether the game runs as on a docked or a handheld console. Applies the next time you start the game.",
        "The language of the game's text. Auto: your system's language, or English (US) when the game does not have it. Applies the next time you start the game.",
        "The language of the CraftedRecomp menus and overlay. Auto follows the system language (Spanish, French, German, Italian or Portuguese) and uses English otherwise. Takes effect on Apply.",
        "On keeps the game running when you switch windows. Off pauses gameplay and loading until you return. Takes effect on Apply.",
        "On: the gamepad keeps controlling the game while another window has the focus, with Run in background on. The keyboard works only in the game's window. Takes effect on Apply.",
        "Shows the game's frame rate and frame time in the top left corner, averaged over half a second. Takes effect on Apply.",
        "Report a problem",
        "Creates a diagnostic zip in profile/reports/ with system details, settings and logs. Game files, keys and saves are not included.",
        "Diagnostic report saved: %s",
        "Could not create the diagnostic report. Check the profile folder.",
        "Precompiling shaders",
        "Preparing pipelines",
        "Precompiling shaders %d/%d, ETA %ds",
        "Scanning shaders %d/%d",
        "Skip precompilation",
        "Shader precompilation skipped. The game will translate shaders on demand.",
        "Shader cache ready.",
        "Installed and ready to play. Shader precompilation was skipped; the game translates shaders as needed.",
        ", shader precompilation skipped",
        "Player 2 input",
        "Gamepad",
        "Keyboard",
        "Chooses how Player 2 is controlled. Auto uses a second gamepad when one is connected, or the keyboard otherwise. Gamepad uses only a second gamepad. Keyboard uses the keyboard. Off turns Player 2 input off. Takes effect on Apply.",
        "HD rumble",
        "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to standard controller vibration. Takes effect on Apply.",
        "Mod loader",
        "Loads optional romfs file overrides from profile/mods/ in alphabetical order. Disabled by default. Takes effect on restart.",
        "Español",
        "Français",
        "Deutsch",
        "Italiano",
        "Português (BR)",
        "Star on GitHub",
        "RecompLauncher keeps this up to date",
        "Managed",
    };
    return (unsigned)k < UI_KEY_COUNT ? en[k] : NULL;
}

static inline const char *ui_es_text(UiKey k) {
    static const char *const es[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Lanzador",
        "Ajustes",
        "Sí",
        "No",
        "Automático",
        "Abrir",
        "Cancelar",
        "Aplicar",
        "Descartar",
        "Seguir editando",
        "Descargar",
        "Instalado",
        "Instalar",
        "Jugar",
        "Personalizado",
        "Restablecer valores",
        "Inglés",
        "Español",
        "Jugando",
        "Trabajando...",
        "Actualización lista",
        "Listo para jugar",
        "Configuración necesaria",
        "Algo salió mal",
        "Abrir registros",
        "Cerrar",
        "Paso %d de %d",
        "El juego está en marcha",
        "Trabajando",
        "En juego",
        "Actualización disponible",
        "Listo para jugar",
        "Configuración necesaria",
        "Crafted",
        "Recomp",
        "Port nativo para PC de Yoshi's Crafted World. Alta resolución, velocidad de fotogramas sin límite, reescalado FSR y tus partidas a salvo en profile/.",
        "Recompilación nativa para PC hecha por fans de Yoshi's Crafted World. Elige tu propia copia del juego y tus claves para compilar y jugar en Windows.",
        "JUGANDO",
        "TRABAJANDO...",
        "ACTUALIZAR",
        "JUGAR",
        "INSTALAR",
        "CONFIGURAR",
        "AJUSTES",
        "ARCHIVOS",
        "Instala la actualización antes de jugar.",
        "Pendiente",
        "Actualización necesaria",
        "Configurar juego",
        "Actualización 1.0.1",
        "Archivos del juego",
        "Opciones del PC",
        "Gráficos y audio",
        "Versiones",
        "Instalar actualización",
        "Buscar actualizaciones",
        "Carpeta local",
        "Partidas y registros",
        "ABRIR AJUSTES  >",
        "Archivos del juego",
        "Compila Yoshi's Crafted World a partir de tu propia copia. Tus archivos y claves nunca salen de este PC.",
        "Juego base",
        "Claves",
        "NSP o XCI, de tu cartucho o de la eShop",
        "NSP; no hace falta si está incluida en el juego base",
        "prod.keys, extraído de tu propia consola",
        "No elegido (opcional)",
        "No elegido",
        "Elegir",
        "Unos 20 GB de espacio libre en disco",
        "4 GB de memoria libre (8 GB compila más rápido)",
        "20 a 30 minutos la primera vez",
        "Elige tus archivos",
        "Tu copia y tus claves",
        "Compila un juego nativo para PC",
        "Las partidas quedan en profile/",
        "Recompilar",
        "Recompilar vuelve a crear el juego con estos archivos, conservando tus partidas y la caché de shaders.",
        "Instalar descarga las herramientas de compilación (unos 190 MB), extrae tu juego y lo compila.",
        "Elige el juego base y las claves para instalar. La actualización es necesaria salvo que ya esté incluida.",
        "Cierra el juego para cambiar ajustes aquí",
        "Espera a que termine la tarea",
        "Los cambios se aplican la próxima vez que juegues",
        "Q / E  o  LB / RB  cambian de pestaña",
        "La asignación de teclas y botones está en el juego: Opciones, Ajustes del PC, Controles, Asignar botones.",
        "Los valores por defecto de esta pestaña están preparados: Aplicar los guarda.",
        "Aplicar %d cambio%s",
        "Todo guardado",
        "Guardado. Tus ajustes se aplican la próxima vez que juegues.",
        "No se pudo escribir profile/settings.ini. Comprueba que la carpeta permita escribir.",
        "Estos actúan al momento. Pulsa F1 en el juego para abrir la superposición.",
        "Descargando...",
        "Descargando... %d%%",
        "No disponible: este PC no tiene un controlador NVIDIA con soporte DLSS.",
        "Aún no disponible en Linux: el juego reescala con FSR.",
        "Instalado: game/nvngx_dlss.dll está en su sitio.",
        "No descargado. El juego usa AMD FSR, que está integrado.",
        "NVIDIA DLSS (experimental)",
        "Pantalla segura",
        "Activada: una ventana de 1280 x 720 a 60 FPS con VSync y gráficos sencillos. Desactivarla devuelve tus propios ajustes de pantalla.",
        "Una ventana de 1280 x 720 a 60 FPS con VSync y gráficos sencillos, para cuando el juego no muestra nada.",
        "Restablecer todos los ajustes",
        "Todos los ajustes del PC a su valor por defecto, incluidas las asignaciones de teclas. Tus partidas se conservan.",
        "Carpeta de perfil",
        "Tus partidas y settings.ini.",
        "Licencia",
        "Restablecer...",
        "No se pudo escribir profile/settings.ini.",
        "La pantalla segura está activada: una ventana de 720p a 60 FPS la próxima vez que juegues.",
        "La pantalla segura está desactivada: tus propios ajustes de pantalla están de vuelta.",
        "¿Restablecer todos los ajustes?",
        "Todos los ajustes del PC vuelven a su valor por defecto, incluidos ventana, gráficos, audio y asignaciones de teclas. Tus partidas no se tocan. Esto no se puede deshacer.",
        "Restablecer",
        "¿Descargar NVIDIA DLSS?",
        "El lanzador descarga nvngx_dlss.dll %s (56 MB) del repositorio propio de NVIDIA, github.com/NVIDIA/DLSS, comprueba su SHA-256 y lo coloca en game/. Este lanzador no lo incluye; se aplica la licencia del SDK RTX de NVIDIA.",
        "Leer la licencia",
        "¿Aplicar los cambios?",
        "Has cambiado %d ajuste%s. Aplicar los guarda para la próxima vez que juegues.",
        "¿Detener y salir?",
        "Hay una tarea en curso. Salir la detiene; el juego que tenías antes queda como estaba.",
        "Detener y salir",
        "Seguir",
        "Todos los ajustes vuelven a su valor por defecto.",
        "Nada que restablecer: todos los ajustes ya están en su valor por defecto.",
        "Error al restablecer. Comprueba los permisos de profile/settings.ini.",
        "No se pudo escribir profile/settings.ini; tus cambios se conservan.",
        "Juego de Switch (NSP, XCI)",
        "Todos los archivos",
        "Actualización de Switch (NSP)",
        "Claves (prod.keys)",
        "Personalizado (%d%%)",
        "Personalizado (%d FPS)",
        "Pantalla (%d FPS)",
        "(no conectado)",
        " Escribe un número del 30 al 240 para un límite personalizado.",
        "Comprobación de ajustes y espacio",
        "Herramientas",
        "Comprobación de los archivos del juego",
        "Extracción de los datos del juego",
        "Generación de C a partir del código del juego",
        "Compilación del juego",
        "Traductor de shaders",
        "Instalación",
        "Descarga de NVIDIA DLSS",
        "Búsqueda de actualizaciones",
        "Descarga",
        "Desempaquetado",
        "Actualización del lanzador",
        "La comprobación de los archivos del juego",
        "La extracción",
        "El generador",
        "La compilación",
        "no encontrado: %s",
        "%s respondió HTTP %d",
        "%s no respondió JSON",
        "versions/%s/game.json falta o está dañado; vuelve a descomprimir la versión",
        "no se puede mover %s a un lado (¿está el juego en marcha?)",
        "no se puede mover %s a %s",
        "no se puede escribir current.txt",
        "no se puede escribir el archivo en el disco",
        "no hay espacio en el disco para escribir el archivo",
        "el servidor respondió HTTP %d",
        "falló la conexión",
        "no se pudo verificar el archivo descargado",
        "no se pudo guardar el archivo descargado",
        "no se pudo descargar el archivo tras %d intentos (%s). Inténtalo de nuevo.",
        "DLSS está en su sitio. Elígelo en el juego: Opciones, Ajustes del PC, Gráficos.",
        "versions/%s/toolchain.json falta o está dañado; vuelve a descomprimir la versión",
        "la versión %s no tiene %s",
        "%s contiene otras herramientas",
        "no se puede renombrar %s",
        "Sin memoria. %s necesita unos 1.5 GB por proceso y ahora hay %.1f GB libres; cierra otros programas e inténtalo de nuevo (registro: logs/task.log)",
        "No hay espacio en la unidad del lanzador: %.1f GB libres. Libera algo de espacio e inténtalo de nuevo",
        "el archivo de claves no sirve: %s",
        "falta una clave de título (archivo de claves o ticket): %s",
        "los archivos del juego no coinciden con la copia verificada de esta versión (%s). Vuelve a extraerlos",
        "La tarea falló: %s (código de salida %lld): %s",
        "sin salida",
        "no se puede iniciar %s: %s",
        "la biblioteca C de este sistema es glibc %s, y las herramientas de compilación y el juego necesitan 2.38 o posterior. Actualiza el sistema e inténtalo de nuevo",
        "la ruta de la carpeta del lanzador tiene %zu caracteres y la instalación admite como máximo %d, porque Windows no abre ningún archivo con una ruta de más de %d caracteres. Mueve la carpeta del lanzador a una ruta más corta, como C:\\\\CraftedRecomp, e inténtalo de nuevo",
        "elige primero tu archivo de juego base (NSP o XCI)",
        "elige primero tu archivo de claves",
        "el archivo de juego base no está ahí: %s",
        "el archivo de claves no está ahí: %s",
        "el archivo de actualización no está ahí: %s",
        "No hay espacio en disco: la instalación necesita unos %.0f GB libres en la unidad del lanzador y hay %.1f GB",
        "Sin memoria: la compilación necesita al menos 2.5 GB de memoria libre y hay %.1f GB libres. Cierra otros programas e inténtalo de nuevo",
        "no se puede escribir work/extract.toml",
        "versión del juego no compatible: los archivos de actualización son %s; solo se admite %s (v%ld). Elige la actualización %s",
        "Compilación del juego no compatible: exefs/main tiene un Build ID desconocido. Solo se admite la versión 1.0.1 de Yoshi's Crafted World. Usa los archivos de actualización 1.0.1 e inténtalo de nuevo.",
        "el archivo de juego base no contiene Yoshi's Crafted World (título %s)",
        "no hay ninguna actualización de Yoshi's Crafted World entre tus archivos; se necesita %s (v%ld): elige su archivo como actualización o un juego base que la incluya",
        "no se puede sincronizar work/src: %s",
        "versions/%s/xlate/ no tiene traductor; vuelve a descomprimir la versión",
        "no se puede copiar %s (¿sin espacio en disco?)",
        "no se puede hacer ejecutable %s",
        "no se puede escribir update.journal",
        "esta carpeta no tiene versions/%s: descomprime aquí el archivo completo de la versión",
        "Instalado, sin DLSS: falló su descarga. Pulsa Jugar.",
        "Instalado. Pulsa Jugar.",
        "la última versión no tiene etiqueta",
        "La versión %s está disponible. Instálala antes de jugar.",
        "Al día (%s).",
        "no se puede listar %s: %s",
        "%s no contiene archivos del lanzador",
        "la versión %s no tiene release.json ni %s",
        "el release.json de %s no describe %s",
        "%s no contiene la versión %s",
        "no se puede colocar versions/%s en su sitio",
        "Lanzador actualizado a %s. Pulsa Instalar para preparar el juego.",
        "Actualizado a %s%s.",
        ", sin DLSS: falló su descarga",
        "la versión %s está disponible: instala la actualización antes de jugar",
        "hay una actualización disponible: instálala antes de jugar",
        "el juego aún no está instalado: pulsa Instalar",
        "No se pudo descargar DLSS; FSR hace sus veces.",
        "no se puede iniciar %s",
        "el juego se detuvo con código de salida %lld (0x%llx). Final de game/logs/yoshi_game.log:\\n%s",
        "Se perdió el dispositivo gráfico",
        "El controlador gráfico dejó de responder (VK_ERROR_DEVICE_LOST). Prueba a bajar la resolución o el preajuste gráfico, o inicia con Pantalla segura activada. Los detalles de diagnóstico se guardaron en el registro.",
        "(sin registro)",
        "Pantalla",
        "Gráficos",
        "Audio",
        "Controles",
        "General",
        "Modo de ventana",
        "Resolución",
        "Ajuste de imagen",
        "Formato del juego",
        "Límite de FPS",
        "VSync",
        "Ancho de cámara",
        "Preajuste gráfico",
        "Reescalado",
        "Nitidez FSR",
        "Escala 3D",
        "Resolución dinámica",
        "Filtro anisotrópico",
        "Brillo",
        "Saturación",
        "Profundidad de campo",
        "Antialiasing",
        "Sombras",
        "Resplandor",
        "Nitidez",
        "Viñeta",
        "Volumen general",
        "Audio del juego",
        "Música",
        "Voces",
        "Efectos",
        "Audio de videos",
        "Silenciar en segundo plano",
        "Salida de audio",
        "Mando activo",
        "Vibración",
        "Zona muerta izquierda",
        "Zona muerta derecha",
        "Invertir eje X derecho",
        "Invertir eje Y derecho",
        "Velocidad palanca der.",
        "Cámara con ratón",
        "Sensibilidad del ratón",
        "Iconos de botones",
        "Modo de consola",
        "Idioma del texto",
        "Idioma de la interfaz",
        "Jugar en segundo plano",
        "Mando en segundo plano",
        "Mostrar FPS",
        "Sin límite",
        "Base",
        "Portátil",
        "Inglés (EE. UU.)",
        "Inglés (Reino Unido)",
        "Japonés",
        "Francés",
        "Francés (Canadá)",
        "Alemán",
        "Español (Latinoamérica)",
        "Italiano",
        "Neerlandés",
        "Ruso",
        "Coreano",
        "Chino (simplificado)",
        "Chino (tradicional)",
        "Bilineal (juego)",
        "0 (desactivado)",
        "Nativa",
        "Completa",
        "Ventana",
        "Sin bordes",
        "Pantalla completa",
        "Rápida",
        "Ajustar",
        "Estirar",
        "Silencio",
        "Baja",
        "Normal",
        "Fuerte",
        "Equilibrado",
        "Alto",
        "Ultra",
        "Juego",
        "Genérico",
        "Fijado por una variable de entorno, que tiene prioridad sobre settings.ini.",
        "Sin bordes ocupa todo el monitor. Elige Ventana o Pantalla completa para fijar un tamaño.",
        "Activa Jugar en segundo plano para controlar el juego desde otra ventana.",
        "La variable de prueba CRAFTED_RENDER_SCALE controla la escena.",
        "Activa antes Cámara con ratón.",
        "El audio está desactivado. Quita CRAFTED_AUDIO=0 del entorno o del perfil y reinicia.",
        "Sin efecto: el reescalado es bilineal.",
        "Sin efecto: DLSS no aplica nitidez.",
        "Sin bordes: una ventana sobre todo el monitor. Pantalla completa: el monitor es solo del juego, al tamaño de la ventana. F11 también cambia de modo. Confirmas el modo nuevo en 15 segundos. Se aplica con Aplicar.",
        "Ventana usa este tamaño. Pantalla completa elige el modo compatible más cercano. Sin bordes usa el escritorio. Confirmas el tamaño nuevo en 15 segundos. Se aplica con Aplicar.",
        "Ajustar: la imagen conserva su forma, con barras negras en una ventana de otra forma. Estirar: llena la ventana. Se aplica con Aplicar.",
        "La forma de la vista 3D y de la interfaz. Automático sigue la forma de la ventana. Los formatos más anchos muestran más a los lados; 16:10 conserva la altura y recorta los lados. Se aplica la próxima vez que inicies el juego.",
        "Pantalla sigue la frecuencia del monitor hasta 240 FPS. Sin límite quita el tope. Otros límites se pueden escribir en settings.ini o en el lanzador. Por encima de 60 FPS es experimental y puede causar fallos. Se aplica con Aplicar.",
        "Rápida: sin desgarros ni espera, descarta cuadros sobrantes. Sí: espera al monitor. No: no espera y puede desgarrar la imagen. Se aplica con Aplicar.",
        "Amplía o reduce el campo horizontal de la cámara. 100% coincide con la vista 16:9; los valores más altos muestran más a los lados y los más bajos, menos. Se aplica con Aplicar.",
        "Ajusta a la vez la escala 3D, el reescalado, el antialiasing, la profundidad de campo, las sombras, el resplandor y la resolución dinámica. Pasa a Personalizado si cambias uno de esos ajustes. Se aplica con Aplicar.",
        "FSR 1 aporta nitidez. Bilineal es más suave. FSR 3.1 y DLSS son experimentales y pueden dejar estelas. DLSS necesita una GPU RTX y la biblioteca DLSS de NVIDIA. Si alguno falla, FSR 1 toma el relevo. Se aplica con Aplicar.",
        "Cuánto enfoca FSR la escena 3D reescalada. 0 desactiva su pase de enfoque. Se aplica con Aplicar.",
        "Experimental. Escala cada lado de la escena 3D respecto a la resolución del propio juego, de 50% a 200%. La resolución dinámica usa este valor como límite máximo. El HUD conserva su resolución. Se aplica con Aplicar.",
        "No mantiene fija la resolución interna 3D durante el juego y desactiva la resolución dinámica del motor. Sí sigue el comportamiento de Switch. Se aplica con Aplicar.",
        "Mantiene las texturas repetidas más nítidas en ángulo. Los niveles altos pueden costar tiempo de GPU. Juego conserva el filtrado original. No: desactiva el filtrado añadido. Se aplica con Aplicar.",
        "Ajusta la imagen final. 100% conserva el brillo original. Se aplica con Aplicar.",
        "Ajusta la intensidad de los colores. 0% es gris, 100% conserva los colores originales. Se aplica con Aplicar.",
        "No: desactiva la profundidad de campo para una imagen más nítida y mejor rendimiento. Nativa mantiene la escala de desenfoque de Switch. Completa escala el desenfoque con la resolución. Se aplica con Aplicar.",
        "SMAA 1x suaviza los bordes con un coste pequeño. FXAA es más económico y suave. No desactiva el antialiasing. Se aplica con Aplicar.",
        "Activa o desactiva las sombras dinámicas de la escena. Se aplica con Aplicar.",
        "Añade un resplandor suave alrededor de luces y brillos. Se aplica con Aplicar.",
        "Aumenta la nitidez de la imagen final. No: mantiene la imagen tal cual. Los valores altos añaden un realce de bordes más fuerte. Se aplica con Aplicar.",
        "Añade un oscurecimiento suave alrededor de los bordes de la imagen final. No: mantiene toda la imagen a pleno brillo. Se aplica con Aplicar.",
        "Ajusta todo el audio del juego. Silencio no deja oír nada. El volumen del sistema no cambia. Se aplica con Aplicar.",
        "Nivel general del juego después de Música, Voces y Efectos. El volumen general también cuenta. Se aplica con Aplicar.",
        "Música que pasa por el bus de música del juego. Las bandas sonoras de los videos siguen Audio de videos. Se aplica con Aplicar.",
        "Diálogos de los personajes. Los sonidos y llamadas de criaturas mezclados con acciones siguen Efectos. Se aplica con Aplicar.",
        "Acciones, entorno, llamadas de criaturas y sonidos de la interfaz. Se aplica con Aplicar.",
        "El audio separado de los videos. Los sonidos que el juego reproduce sobre un video mantienen el nivel de Audio del juego. Se aplica con Aplicar.",
        "Silencia el juego mientras otra ventana tiene el foco. Al volver se restaura el volumen. Se aplica con Aplicar.",
        "Automático sigue la salida del sistema. Un dispositivo numerado se usa si está disponible; si no, Automático. Se aplica la próxima vez que inicies el juego.",
        "Automático mantiene el mando actual. Una ranura numerada cambia a ese mando conectado, u otro si no está. Se aplica con Aplicar.",
        "Con cuánta fuerza vibra el mando cuando el juego lo hace vibrar. No: nunca. Se aplica con Aplicar.",
        "Sube este valor si el personaje se mueve al soltar la palanca. Los valores bajos responden a movimientos más pequeños. Se aplica con Aplicar.",
        "Sube este valor si la cámara se mueve al soltar la palanca. Se aplica con Aplicar.",
        "Invierte izquierda y derecha en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar.",
        "Invierte arriba y abajo en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar.",
        "Escala la palanca derecha física después de su zona muerta. Los valores altos alcanzan la velocidad máxima de giro antes. Se aplica con Aplicar.",
        "Mantén pulsado el botón derecho del ratón y muévelo para manejar la palanca derecha. El juego limita la velocidad de giro. Se aplica con Aplicar.",
        "Cuánto gira la cámara al mover el ratón mientras mantienes pulsado el botón derecho. Se aplica con Aplicar.",
        "Elige los iconos de los botones que se ven en pantalla. Automático sigue al mando conectado; Switch mantiene los iconos originales. Se aplica con Aplicar.",
        "Si el juego funciona como en una consola de base o portátil. Se aplica la próxima vez que inicies el juego.",
        "El idioma del texto del juego. Automático: el idioma del sistema, o Inglés (EE. UU.) si el juego no lo tiene. Se aplica la próxima vez que inicies el juego.",
        "El idioma de los menús y la superposición de CraftedRecomp. Automático sigue el idioma del sistema (español, francés, alemán, italiano o portugués) y usa inglés en caso contrario. Se aplica con Aplicar.",
        "Sí mantiene el juego en marcha al cambiar de ventana. No pausa el juego y la carga hasta que vuelves. Se aplica con Aplicar.",
        "Sí: el mando sigue controlando el juego mientras otra ventana tiene el foco, con Jugar en segundo plano activado. El teclado solo funciona en la ventana del juego. Se aplica con Aplicar.",
        "Muestra los FPS y el tiempo de cada fotograma en la esquina superior izquierda, promediados durante medio segundo. Se aplica con Aplicar.",
        "Informar de un problema",
        "Crea un zip de diagnóstico en profile/reports/ con datos del sistema, ajustes y registros. No incluye archivos del juego, claves ni partidas.",
        "Informe de diagnóstico guardado: %s",
        "No se pudo crear el informe de diagnóstico. Revisa la carpeta del perfil.",
        "Precompilación de shaders",
        "Preparación de pipelines",
        "Precompilando shaders %d/%d, ETA %ds",
        "Analizando shaders %d/%d",
        "Omitir precompilación",
        "Precompilación de shaders omitida. El juego traducirá los shaders bajo demanda.",
        "Caché de shaders lista.",
        "Instalado y listo para jugar. Se omitió la precompilación de shaders; el juego los traduce cuando hace falta.",
        ", precompilación de shaders omitida",
        "Entrada del jugador 2",
        "Mando",
        "Teclado",
        "Elige cómo se controla el jugador 2. Automático usa un segundo mando si hay uno conectado o el teclado en caso contrario. Mando usa solo un segundo mando. Teclado usa el teclado. No desactiva la entrada del jugador 2. Se aplica con Aplicar.",
        "Vibración HD",
        "Usa la vibración HD de DualSense por USB o Bluetooth cuando está disponible y, si no, la vibración estándar del mando. Se aplica con Aplicar.",
        "Cargador de mods",
        "Carga sobrescrituras opcionales de archivos romfs desde profile/mods/ en orden alfabético. Desactivado de forma predeterminada. Se aplica al reiniciar.",
        "Español",
        "Francés",
        "Alemán",
        "Italiano",
        "Portugués (BR)",
        "Estrella en GitHub",
        "RecompLauncher lo mantiene al día",
        "Gestionado",
    };
    return (unsigned)k < UI_KEY_COUNT ? es[k] : NULL;
}

static inline const char *ui_fr_text(UiKey k) {
    static const char *const fr[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Lanceur",
        "Paramètres",
        "Oui",
        "Non",
        "Auto",
        "Ouvrir",
        "Annuler",
        "Appliquer",
        "Abandonner",
        "Continuer à modifier",
        "Télécharger",
        "Installé",
        "Installer",
        "Jouer",
        "Personnalisé",
        "Rétablir les valeurs par défaut",
        "Anglais",
        "Espagnol",
        "En jeu",
        "Traitement...",
        "Mise à jour prête",
        "Prêt à jouer",
        "Configuration requise",
        "Une erreur est survenue",
        "Ouvrir les journaux",
        "Fermer",
        "Étape %d sur %d",
        "Le jeu est en cours",
        "Traitement",
        "En cours",
        "Mise à jour disponible",
        "Prêt à jouer",
        "Configuration requise",
        "Crafted",
        "Recomp",
        "Portage PC natif de Yoshi's Crafted World. Haute résolution, fréquence d'images débloquée, mise à l'échelle FSR et sauvegardes protégées dans profile/.",
        "Recompilation PC native non officielle de Yoshi's Crafted World. Choisissez votre propre copie du jeu et vos clés pour compiler et jouer sous Windows.",
        "EN JEU",
        "TRAITEMENT...",
        "METTRE À JOUR",
        "JOUER",
        "INSTALLER",
        "CONFIGURER",
        "PARAMÈTRES",
        "FICHIERS DU JEU",
        "Installez la mise à jour avant de jouer.",
        "En attente",
        "Mise à jour requise",
        "Configurer le jeu",
        "Mise à jour 1.0.1",
        "Fichiers du jeu",
        "Options PC",
        "Graphismes et audio",
        "Versions",
        "Installer la mise à jour",
        "Rechercher des mises à jour",
        "Dossier local",
        "Sauvegardes et journaux",
        "OUVRIR LES PARAMÈTRES  >",
        "Fichiers du jeu",
        "Compile Yoshi's Crafted World à partir de votre propre copie. Vos fichiers et clés ne quittent jamais ce PC.",
        "Jeu de base",
        "Clés",
        "NSP ou XCI, de votre cartouche ou de l'eShop",
        "NSP, inutile s'il est intégré au jeu de base",
        "prod.keys, extrait de votre propre console",
        "Non choisi (facultatif)",
        "Non choisi",
        "Choisir",
        "Environ 20 Go d'espace disque libre",
        "4 Go de mémoire libre (8 Go accélèrent la compilation)",
        "20 à 30 minutes la première fois",
        "Choisissez vos fichiers",
        "Votre copie et vos clés",
        "Compile un jeu PC natif",
        "Les sauvegardes restent dans profile/",
        "Recompiler",
        "Recompiler recrée le jeu à partir de ces fichiers, en conservant vos sauvegardes et le cache des shaders.",
        "Installer télécharge les outils de compilation (environ 190 Mo), extrait votre jeu et le compile.",
        "Choisissez le jeu de base et les clés à installer. La mise à jour est nécessaire sauf si elle est intégrée.",
        "Fermez le jeu pour modifier les paramètres ici",
        "Attendez la fin de la tâche",
        "Les modifications s'appliquent à la prochaine partie",
        "Q / E  ou  LB / RB  changent d'onglet",
        "L'affectation des touches et boutons se fait dans le jeu : Options, Paramètres du PC, Contrôles, Affecter les boutons.",
        "Les valeurs par défaut de cet onglet sont prêtes : Appliquer les enregistre.",
        "Appliquer %d modification%s",
        "Tout est enregistré",
        "Enregistré. Vos paramètres s'appliquent à la prochaine partie.",
        "Impossible d'écrire profile/settings.ini. Vérifiez que le dossier est accessible en écriture.",
        "Ils agissent immédiatement. Appuyez sur F1 en jeu pour ouvrir la superposition.",
        "Téléchargement...",
        "Téléchargement... %d%%",
        "Non disponible : ce PC n'a pas de pilote NVIDIA compatible DLSS.",
        "Pas encore proposé sous Linux : le jeu utilise FSR pour la mise à l'échelle.",
        "Installé : game/nvngx_dlss.dll est en place.",
        "Non téléchargé. Le jeu utilise AMD FSR, qui est intégré.",
        "NVIDIA DLSS (expérimental)",
        "Affichage sûr",
        "Activé : une fenêtre 1280 x 720 à 60 FPS avec VSync et des graphismes simples. Désactivé restaure vos propres réglages d'affichage.",
        "Une fenêtre 1280 x 720 à 60 FPS avec VSync et des graphismes simples, pour quand le jeu n'affiche rien.",
        "Réinitialiser tous les paramètres",
        "Tous les paramètres PC reviennent à leur valeur par défaut, y compris les affectations de touches. Vos sauvegardes sont conservées.",
        "Dossier du profil",
        "Vos sauvegardes et settings.ini.",
        "Licence",
        "Réinitialiser...",
        "Impossible d'écrire profile/settings.ini.",
        "L'affichage sûr est activé : une fenêtre 720p à 60 FPS à la prochaine partie.",
        "L'affichage sûr est désactivé : vos propres réglages d'affichage sont revenus.",
        "Réinitialiser tous les paramètres ?",
        "Tous les paramètres PC reviennent à leur valeur par défaut, y compris fenêtre, graphismes, audio et affectations de touches. Vos sauvegardes ne sont pas touchées. Action irréversible.",
        "Réinitialiser",
        "Télécharger NVIDIA DLSS ?",
        "Le lanceur récupère nvngx_dlss.dll %s (56 Mo) depuis le dépôt officiel de NVIDIA, github.com/NVIDIA/DLSS, vérifie son SHA-256 et le place dans game/. Ce lanceur ne l'inclut pas ; la licence du SDK RTX de NVIDIA s'applique.",
        "Lire la licence",
        "Appliquer vos modifications ?",
        "Vous avez modifié %d paramètre%s. Appliquer les enregistre pour la prochaine fois que vous jouez.",
        "Arrêter et quitter ?",
        "Une tâche est en cours. Quitter l'arrête ; le jeu que vous aviez reste tel quel.",
        "Arrêter et quitter",
        "Continuer",
        "Tous les paramètres sont revenus à leur valeur par défaut.",
        "Rien à réinitialiser : tous les paramètres sont déjà par défaut.",
        "Échec de la réinitialisation. Vérifiez les droits de profile/settings.ini.",
        "Impossible d'écrire profile/settings.ini ; vos modifications sont conservées.",
        "Jeu Switch (NSP, XCI)",
        "Tous les fichiers",
        "Mise à jour Switch (NSP)",
        "Clés (prod.keys)",
        "Personnalisé (%d%%)",
        "Personnalisé (%d FPS)",
        "Écran (%d FPS)",
        "(non connecté)",
        " Saisissez un nombre de 30 à 240 pour une limite personnalisée.",
        "Vérification des paramètres et de l'espace",
        "Outils",
        "Vérification des fichiers du jeu",
        "Extraction des données du jeu",
        "Génération de C à partir du code du jeu",
        "Compilation du jeu",
        "Traducteur de shaders",
        "Installation",
        "Téléchargement de NVIDIA DLSS",
        "Recherche de mises à jour",
        "Téléchargement",
        "Décompression",
        "Mise à jour du lanceur",
        "La vérification des fichiers du jeu",
        "L'extraction",
        "Le générateur",
        "La compilation",
        "introuvable : %s",
        "%s a répondu HTTP %d",
        "%s n'a pas répondu en JSON",
        "versions/%s/game.json est absent ou endommagé ; décompressez à nouveau la version",
        "impossible de déplacer %s de côté (le jeu tourne-t-il ?)",
        "impossible de déplacer %s vers %s",
        "impossible d'écrire current.txt",
        "impossible d'écrire le fichier sur le disque",
        "espace disque insuffisant pour écrire le fichier",
        "le serveur a répondu HTTP %d",
        "la connexion a échoué",
        "le fichier téléchargé n'a pas pu être vérifié",
        "le fichier téléchargé n'a pas pu être enregistré",
        "impossible de télécharger le fichier après %d tentatives (%s). Réessayez.",
        "DLSS est en place. Choisissez-le dans le jeu : Options, Paramètres du PC, Graphismes.",
        "versions/%s/toolchain.json est absent ou endommagé ; décompressez à nouveau la version",
        "la version %s n'a pas de %s",
        "%s contient d'autres outils",
        "impossible de renommer %s",
        "mémoire insuffisante. %s a besoin d'environ 1,5 Go par processus et %.1f Go sont libres ; fermez d'autres programmes et réessayez (journal : logs/task.log)",
        "espace disque insuffisant sur le lecteur du lanceur : %.1f Go libres. Libérez de l'espace et réessayez",
        "le fichier de clés n'est pas utilisable : %s",
        "une clé de titre manque (fichier de clés ou ticket) : %s",
        "les fichiers du jeu ne correspondent pas à la copie vérifiée de cette version (%s). Extrayez-les à nouveau",
        "%s a échoué (code de sortie %lld) : %s",
        "aucune sortie",
        "impossible de lancer %s : %s",
        "la bibliothèque C de ce système est glibc %s, or les outils de compilation et le jeu nécessitent 2.38 ou plus récent. Mettez à jour le système et réessayez",
        "le chemin du dossier du lanceur fait %zu caractères, et l'installation en accepte au plus %d, car Windows n'ouvre aucun fichier dont le chemin dépasse %d caractères. Déplacez le dossier du lanceur vers un chemin plus court, comme C:\\CraftedRecomp, et réessayez",
        "choisissez d'abord votre fichier de jeu de base (NSP ou XCI)",
        "choisissez d'abord votre fichier de clés",
        "le fichier du jeu de base est introuvable : %s",
        "le fichier de clés est introuvable : %s",
        "le fichier de mise à jour est introuvable : %s",
        "espace disque insuffisant : l'installation a besoin d'environ %.0f Go libres sur le lecteur du lanceur et %.1f Go sont disponibles",
        "mémoire insuffisante : la compilation a besoin d'au moins 2,5 Go de mémoire libre et %.1f Go sont libres. Fermez d'autres programmes et réessayez",
        "impossible d'écrire work/extract.toml",
        "version du jeu non prise en charge : les fichiers de mise à jour sont %s ; seul %s (v%ld) est pris en charge. Choisissez la mise à jour %s",
        "Version du jeu non prise en charge : exefs/main a un Build ID inconnu. Seule la version 1.0.1 de Yoshi's Crafted World est prise en charge. Utilisez les fichiers de mise à jour 1.0.1 et réessayez.",
        "le fichier du jeu de base ne contient pas Yoshi's Crafted World (titre %s)",
        "aucune mise à jour de Yoshi's Crafted World parmi vos fichiers ; %s (v%ld) est requise : choisissez son fichier comme mise à jour, ou un jeu de base qui l'intègre",
        "impossible de synchroniser work/src : %s",
        "versions/%s/xlate/ n'a pas de traducteur ; décompressez à nouveau la version",
        "impossible de copier %s (espace disque insuffisant ?)",
        "impossible de rendre %s exécutable",
        "impossible d'écrire update.journal",
        "ce dossier n'a pas versions/%s : décompressez ici l'archive complète de la version",
        "Installé, sans DLSS : son téléchargement a échoué. Appuyez sur Jouer.",
        "Installé. Appuyez sur Jouer.",
        "la dernière version n'a pas d'étiquette",
        "La version %s est disponible. Installez-la avant de jouer.",
        "À jour (%s).",
        "impossible de lister %s : %s",
        "%s ne contient aucun fichier du lanceur",
        "la version %s n'a pas de release.json ni de %s",
        "le release.json de %s ne décrit pas %s",
        "%s ne contient pas la version %s",
        "impossible de placer versions/%s",
        "Lanceur mis à jour vers %s. Appuyez sur Installer pour configurer le jeu.",
        "Mis à jour vers %s%s.",
        ", sans DLSS : son téléchargement a échoué",
        "la version %s est disponible : installez la mise à jour avant de jouer",
        "une mise à jour est disponible : installez-la avant de jouer",
        "le jeu n'est pas encore installé : appuyez sur Installer",
        "DLSS n'a pas pu être téléchargé ; FSR le remplace.",
        "impossible de lancer %s",
        "le jeu s'est arrêté avec le code de sortie %lld (0x%llx). Fin de game/logs/yoshi_game.log :\n%s",
        "Périphérique graphique perdu",
        "Le pilote graphique a cessé de répondre (VK_ERROR_DEVICE_LOST). Essayez de réduire la résolution ou le préréglage graphique, ou lancez avec Affichage sûr activé. Les détails de diagnostic ont été écrits dans le journal.",
        "(aucun journal)",
        "Affichage",
        "Graphismes",
        "Audio",
        "Contrôles",
        "Général",
        "Mode de fenêtre",
        "Taille de fenêtre",
        "Ajustement de l'image",
        "Format du jeu",
        "Limite de FPS",
        "VSync",
        "Largeur de caméra",
        "Préréglage graphique",
        "Mise à l'échelle",
        "Netteté FSR",
        "Échelle de rendu 3D",
        "Résolution dynamique",
        "Filtrage anisotrope",
        "Luminosité",
        "Saturation",
        "Profondeur de champ",
        "Anti-aliasing",
        "Ombres",
        "Halo",
        "Netteté",
        "Vignette",
        "Volume général",
        "Mixage du jeu",
        "Musique",
        "Voix",
        "Effets",
        "Mixage des vidéos",
        "Muet en arrière-plan",
        "Périphérique de sortie",
        "Manette",
        "Vibrations",
        "Zone morte du stick gauche",
        "Zone morte du stick droit",
        "Inverser l'axe X du stick droit",
        "Inverser l'axe Y du stick droit",
        "Vitesse du stick droit",
        "Caméra à la souris",
        "Sensibilité de la souris",
        "Icônes de boutons",
        "Mode console",
        "Langue du texte",
        "Langue de l'interface",
        "Jouer en arrière-plan",
        "Manette en arrière-plan",
        "Superposition des FPS",
        "Sans limite",
        "Dock",
        "Portable",
        "Anglais (États-Unis)",
        "Anglais (Royaume-Uni)",
        "Japonais",
        "Français",
        "Français (Canada)",
        "Allemand",
        "Espagnol (Amérique latine)",
        "Italien",
        "Néerlandais",
        "Russe",
        "Coréen",
        "Chinois (simplifié)",
        "Chinois (traditionnel)",
        "Bilinéaire (jeu)",
        "0 (désactivé)",
        "Native",
        "Complète",
        "Fenêtré",
        "Sans bordure",
        "Plein écran",
        "Rapide",
        "Ajuster",
        "Étirer",
        "Muet",
        "Bas",
        "Normal",
        "Fort",
        "Équilibré",
        "Élevé",
        "Ultra",
        "Jeu",
        "Générique",
        "Défini par une variable d'environnement, qui prime sur settings.ini.",
        "Sans bordure remplit votre écran. Choisissez Fenêtré ou Plein écran pour définir une taille.",
        "Activez Jouer en arrière-plan pour contrôler le jeu quand une autre fenêtre a le focus.",
        "Le réglage de test CRAFTED_RENDER_SCALE contrôle la scène.",
        "Activez d'abord Caméra à la souris.",
        "La sortie audio est désactivée (CRAFTED_AUDIO=0 dans votre environnement ou settings.ini).",
        "Inutilisé : la mise à l'échelle est bilinéaire.",
        "Inutilisé : DLSS n'applique pas de netteté.",
        "Sans bordure : une fenêtre sur tout le moniteur. Plein écran : le moniteur est réservé au jeu, à la taille de la fenêtre. F11 change aussi de mode. Vous confirmez le nouveau mode dans les 15 secondes. S'applique avec Appliquer.",
        "Fenêtré utilise cette taille. Plein écran choisit le mode pris en charge le plus proche. Sans bordure utilise le bureau. Vous confirmez la nouvelle taille dans les 15 secondes. S'applique avec Appliquer.",
        "Ajuster : l'image garde sa forme, avec des bandes noires dans une fenêtre d'une autre forme. Étirer : elle remplit la fenêtre. S'applique avec Appliquer.",
        "La forme de la vue 3D et de l'interface. Auto suit la forme de la fenêtre. Les formats plus larges montrent plus sur les côtés ; le 16:10 garde la hauteur et coupe les côtés. S'applique au prochain lancement du jeu.",
        "Écran suit la fréquence de rafraîchissement du moniteur jusqu'à 240 FPS. Sans limite retire le plafond. D'autres limites peuvent être saisies dans settings.ini ou le lanceur. Au-delà de 60 FPS est expérimental et peut causer des défauts. S'applique avec Appliquer.",
        "Rapide : sans déchirure ni attente, les images en trop sont ignorées. Oui : attend le moniteur. Non : sans attente, peut déchirer l'image. S'applique avec Appliquer.",
        "Élargit ou réduit le champ horizontal de la caméra. 100% correspond à la vue 16:9 ; les valeurs plus hautes montrent plus sur les côtés et les plus basses moins. S'applique avec Appliquer.",
        "Définit ensemble l'échelle de rendu 3D, la mise à l'échelle, l'anti-aliasing, la profondeur de champ, les ombres, le halo et la résolution dynamique. Il affiche Personnalisé après modification manuelle de l'un de ces réglages. S'applique avec Appliquer.",
        "FSR 1 accentue la netteté. Le bilinéaire est plus doux. FSR 3.1 et DLSS sont expérimentaux et peuvent laisser des traînées. DLSS exige un GPU RTX et la bibliothèque DLSS de NVIDIA. En cas d'échec, FSR 1 prend le relais. S'applique avec Appliquer.",
        "Niveau de netteté appliqué par FSR à la scène 3D mise à l'échelle. 0 désactive sa passe de netteté. S'applique avec Appliquer.",
        "Expérimental. Met à l'échelle chaque côté de la scène 3D par rapport à la résolution du jeu, de 50% à 200%. La résolution dynamique l'utilise comme plafond. Le HUD garde sa résolution. S'applique avec Appliquer.",
        "Non garde la résolution 3D interne fixe pendant le jeu et désactive la résolution dynamique du moteur. Oui suit le comportement de la Switch. S'applique avec Appliquer.",
        "Garde les textures répétées plus nettes en angle. Les niveaux élevés peuvent coûter du temps GPU. Jeu garde le filtrage d'origine. Non désactive le filtrage ajouté. S'applique avec Appliquer.",
        "Ajuste l'image finale. 100% conserve la luminosité d'origine. S'applique avec Appliquer.",
        "Ajuste l'intensité des couleurs. 0% est gris, 100% conserve les couleurs d'origine. S'applique avec Appliquer.",
        "Non désactive la profondeur de champ pour une image plus nette et de meilleures performances. Native garde l'échelle de flou de la Switch. Complète adapte le flou de profondeur de champ à la résolution. S'applique avec Appliquer.",
        "SMAA 1x lisse les bords à faible coût. FXAA est moins coûteux et plus doux. Non désactive l'anti-aliasing. S'applique avec Appliquer.",
        "Active ou désactive les ombres dynamiques de la scène. S'applique avec Appliquer.",
        "Ajoute une lueur douce autour des lumières vives et des reflets. S'applique avec Appliquer.",
        "Accentue la netteté de l'image finale. Non garde l'image inchangée. Les valeurs plus hautes renforcent davantage les contours. S'applique avec Appliquer.",
        "Ajoute un assombrissement doux autour des bords de l'image finale. Non garde toute l'image à pleine luminosité. S'applique avec Appliquer.",
        "Ajuste tout l'audio du jeu. Muet coupe le son. Le volume de votre système ne change pas. S'applique avec Appliquer.",
        "Niveau global du jeu après Musique, Voix et Effets. Le volume général s'applique aussi. S'applique avec Appliquer.",
        "Musique acheminée par le bus musical du jeu. Les bandes-son des vidéos suivent Mixage des vidéos. S'applique avec Appliquer.",
        "Dialogues des personnages. Les cris et sons de créatures mêlés aux actions suivent Effets. S'applique avec Appliquer.",
        "Actions, environnement, cris de créatures et sons de l'interface. S'applique avec Appliquer.",
        "Le flux audio séparé des vidéos. Les sons que le jeu joue par-dessus une vidéo gardent leur niveau de mixage du jeu. S'applique avec Appliquer.",
        "Coupe le son du jeu quand une autre fenêtre a le focus. Le retour restaure votre volume. S'applique avec Appliquer.",
        "Auto suit la sortie de votre système. Un périphérique numéroté est utilisé s'il est présent, sinon Auto. S'applique au prochain lancement du jeu.",
        "Auto garde la manette actuelle. Un emplacement numéroté bascule vers cette manette connectée, ou une autre si elle manque. S'applique avec Appliquer.",
        "Intensité des vibrations de la manette quand le jeu fait vibrer le contrôleur. Non : jamais. S'applique avec Appliquer.",
        "Augmentez cette valeur si votre personnage bouge quand vous relâchez le stick. Les valeurs plus basses répondent à de plus petits mouvements. S'applique avec Appliquer.",
        "Augmentez cette valeur si la caméra dérive quand vous relâchez le stick. S'applique avec Appliquer.",
        "Inverse gauche et droite pour le stick droit et ses touches, menus compris. S'applique avec Appliquer.",
        "Inverse haut et bas pour le stick droit et ses touches, menus compris. S'applique avec Appliquer.",
        "Met à l'échelle le stick droit physique après sa zone morte. Les valeurs plus hautes atteignent plus vite la vitesse de rotation maximale. S'applique avec Appliquer.",
        "Maintenez le bouton droit de la souris et déplacez-la pour diriger le stick droit. Le jeu limite la vitesse de rotation. S'applique avec Appliquer.",
        "Amplitude du mouvement de la souris qui fait tourner la caméra pendant que le bouton droit est maintenu. S'applique avec Appliquer.",
        "Choisit les icônes de boutons affichées à l'écran. Auto suit la manette connectée ; Switch garde les icônes d'origine. S'applique avec Appliquer.",
        "Si le jeu fonctionne comme sur une console en dock ou portable. S'applique au prochain lancement du jeu.",
        "La langue du texte du jeu. Auto : la langue de votre système, ou Anglais (États-Unis) si le jeu ne la propose pas. S'applique au prochain lancement du jeu.",
        "La langue des menus et de la superposition de CraftedRecomp. Auto suit la langue du système, ou l'anglais si elle n'est pas prise en charge. S'applique avec Appliquer.",
        "Oui garde le jeu en marche quand vous changez de fenêtre. Non met en pause le jeu et le chargement jusqu'à votre retour. S'applique avec Appliquer.",
        "Oui : la manette continue de contrôler le jeu quand une autre fenêtre a le focus, avec Jouer en arrière-plan activé. Le clavier ne fonctionne que dans la fenêtre du jeu. S'applique avec Appliquer.",
        "Affiche la fréquence d'images et le temps d'image du jeu en haut à gauche, moyennés sur une demi-seconde. S'applique avec Appliquer.",
        "Signaler un problème",
        "Crée un zip de diagnostic dans profile/reports/ avec les détails du système, les paramètres et les journaux. Les fichiers du jeu, clés et sauvegardes ne sont pas inclus.",
        "Rapport de diagnostic enregistré : %s",
        "Impossible de créer le rapport de diagnostic. Vérifiez le dossier du profil.",
        "Précompilation des shaders",
        "Préparation des pipelines",
        "Précompilation des shaders %d/%d, ETA %ds",
        "Analyse des shaders %d/%d",
        "Ignorer la précompilation",
        "Précompilation des shaders ignorée. Le jeu traduira les shaders à la demande.",
        "Cache des shaders prêt.",
        "Installé et prêt à jouer. La précompilation des shaders a été ignorée ; le jeu traduit les shaders au besoin.",
        ", précompilation des shaders ignorée",
        "Entrée du joueur 2",
        "Manette",
        "Clavier",
        "Choisit comment le joueur 2 est contrôlé. Auto utilise une deuxième manette si elle est connectée, sinon le clavier. Manette utilise uniquement une deuxième manette. Clavier utilise le clavier. Non désactive l'entrée du joueur 2. S'applique avec Appliquer.",
        "Vibrations HD",
        "Utilise les vibrations HD du DualSense par USB ou Bluetooth quand elles sont disponibles, sinon les vibrations standard de la manette. S'applique avec Appliquer.",
        "Chargeur de mods",
        "Charge des remplacements facultatifs de fichiers romfs depuis profile/mods/ par ordre alphabétique. Désactivé par défaut. Prend effet au redémarrage.",
        "Espagnol",
        "Français",
        "Allemand",
        "Italien",
        "Portugais (BR)",
        "Étoile sur GitHub",
        "RecompLauncher le maintient à jour",
        "Géré",
    };
    return (unsigned)k < UI_KEY_COUNT ? fr[k] : NULL;
}

static inline const char *ui_de_text(UiKey k) {
    static const char *const de[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Launcher",
        "Einstellungen",
        "Ein",
        "Aus",
        "Auto",
        "Öffnen",
        "Abbrechen",
        "Übernehmen",
        "Verwerfen",
        "Weiter bearbeiten",
        "Herunterladen",
        "Installiert",
        "Installieren",
        "Spielen",
        "Benutzerdefiniert",
        "Standardwerte wiederherstellen",
        "Englisch",
        "Spanisch",
        "Läuft",
        "Läuft...",
        "Update bereit",
        "Bereit zum Spielen",
        "Einrichtung nötig",
        "Etwas ist schiefgelaufen",
        "Logs öffnen",
        "Schließen",
        "Schritt %d von %d",
        "Das Spiel läuft",
        "Läuft",
        "Läuft gerade",
        "Update verfügbar",
        "Bereit zum Spielen",
        "Einrichtung erforderlich",
        "Crafted",
        "Recomp",
        "Nativer PC-Port von Yoshi's Crafted World. Hohe Auflösung, unbegrenzte Bildrate, FSR-Upscaling und deine Spielstände sicher in profile/.",
        "Von Fans erstellte native PC-Recompilation von Yoshi's Crafted World. Wähle deinen eigenen Game-Dump und deine Keys, um unter Windows zu bauen und zu spielen.",
        "LÄUFT",
        "LÄUFT...",
        "ERST UPDATEN",
        "SPIELEN",
        "INSTALLIEREN",
        "EINRICHTEN",
        "EINSTELLUNGEN",
        "SPIELDATEIEN",
        "Installiere das Update, bevor du spielst.",
        "Ausstehend",
        "Update erforderlich",
        "Spiel einrichten",
        "Update 1.0.1",
        "Spieldateien",
        "PC-Optionen",
        "Grafik und Audio",
        "Versionen",
        "Update installieren",
        "Updates suchen",
        "Lokaler Ordner",
        "Spielstände und Logs",
        "EINSTELLUNGEN ÖFFNEN  >",
        "Spieldateien",
        "Baut Yoshi's Crafted World aus deinem eigenen Dump. Deine Dateien und Keys verlassen diesen PC nie.",
        "Basisspiel",
        "Keys",
        "NSP oder XCI, von deinem Modul oder aus dem eShop",
        "NSP, nicht nötig, wenn im Basisspiel enthalten",
        "prod.keys, von deiner eigenen Konsole gedumpt",
        "Nicht gewählt (optional)",
        "Nicht gewählt",
        "Wählen",
        "Etwa 20 GB freier Speicherplatz",
        "4 GB freier Arbeitsspeicher (8 GB bauen schneller)",
        "20 bis 30 Minuten beim ersten Mal",
        "Wähle deine Dateien",
        "Dein Dump und deine Keys",
        "Baut ein natives PC-Spiel",
        "Spielstände bleiben in profile/",
        "Neu bauen",
        "Neu bauen erstellt das Spiel erneut aus diesen Dateien und behält deine Spielstände und den Shader-Cache.",
        "Installieren lädt die Build-Werkzeuge herunter (etwa 190 MB), entpackt dein Spiel und kompiliert es.",
        "Wähle das Basisspiel und die Keys zum Installieren. Das Update ist nötig, außer es ist bereits enthalten.",
        "Schließe das Spiel, um hier Einstellungen zu ändern",
        "Warte, bis die Aufgabe beendet ist",
        "Änderungen gelten beim nächsten Spielen",
        "Q / E  oder  LB / RB  wechseln die Tabs",
        "Tasten- und Buttonbelegung findest du im Spiel: Optionen, PC-Einstellungen, Steuerung, Tastenbelegung.",
        "Die Standardwerte dieses Tabs sind vorbereitet: Übernehmen speichert sie.",
        "Übernehmen (%d Änderung%s)",
        "Alles gespeichert",
        "Gespeichert. Deine Einstellungen gelten beim nächsten Spielen.",
        "profile/settings.ini konnte nicht geschrieben werden. Prüfe, ob der Ordner beschreibbar ist.",
        "Diese wirken sofort. Drücke im Spiel F1, um das Overlay zu öffnen.",
        "Wird heruntergeladen...",
        "Wird heruntergeladen... %d%%",
        "Nicht verfügbar: Dieser PC hat keinen NVIDIA-Treiber mit DLSS-Unterstützung.",
        "Unter Linux noch nicht verfügbar: Das Spiel skaliert mit FSR.",
        "Installiert: game/nvngx_dlss.dll liegt bereit.",
        "Nicht heruntergeladen. Das Spiel nutzt AMD FSR, das eingebaut ist.",
        "NVIDIA DLSS (experimentell)",
        "Sichere Anzeige",
        "Ein: ein Fenster 1280 x 720 mit 60 FPS, VSync und einfacher Grafik. Aus stellt deine eigenen Anzeigeeinstellungen wieder her.",
        "Ein Fenster 1280 x 720 mit 60 FPS, VSync und einfacher Grafik, falls das Spiel nichts anzeigt.",
        "Alle Einstellungen zurücksetzen",
        "Alle PC-Einstellungen gehen auf ihre Standardwerte zurück, inklusive Tastenbelegung. Deine Spielstände bleiben erhalten.",
        "Profilordner",
        "Deine Spielstände und settings.ini.",
        "Lizenz",
        "Zurücksetzen...",
        "profile/settings.ini konnte nicht geschrieben werden.",
        "Sichere Anzeige ist ein: ein 720p-Fenster mit 60 FPS beim nächsten Spielen.",
        "Sichere Anzeige ist aus: Deine eigenen Anzeigeeinstellungen sind zurück.",
        "Alle Einstellungen zurücksetzen?",
        "Alle PC-Einstellungen gehen auf ihre Standardwerte zurück, einschließlich Fenster, Grafik, Audio und Tastenbelegung. Deine Spielstände bleiben unberührt. Das kann nicht rückgängig gemacht werden.",
        "Zurücksetzen",
        "NVIDIA DLSS herunterladen?",
        "Der Launcher lädt nvngx_dlss.dll %s (56 MB) aus NVIDIAs eigenem Repository github.com/NVIDIA/DLSS, prüft die SHA-256 und legt sie in game/ ab. Dieser Launcher liefert sie nicht mit; es gilt NVIDIAs RTX-SDK-Lizenz.",
        "Lizenz lesen",
        "Änderungen übernehmen?",
        "Du hast %d Einstellung%s geändert. Übernehmen speichert sie für das nächste Spiel.",
        "Beenden und schließen?",
        "Eine Aufgabe läuft. Schließen beendet sie; das vorherige Spiel bleibt, wie es war.",
        "Beenden und schließen",
        "Weitermachen",
        "Alle Einstellungen sind wieder auf ihren Standardwerten.",
        "Nichts zurückzusetzen: Alle Einstellungen sind bereits auf Standard.",
        "Zurücksetzen fehlgeschlagen. Prüfe die Berechtigungen von profile/settings.ini.",
        "profile/settings.ini konnte nicht geschrieben werden; deine Änderungen bleiben erhalten.",
        "Switch-Spiel (NSP, XCI)",
        "Alle Dateien",
        "Switch-Update (NSP)",
        "Keys (prod.keys)",
        "Benutzerdefiniert (%d%%)",
        "Benutzerdefiniert (%d FPS)",
        "Bildschirm (%d FPS)",
        "(nicht verbunden)",
        " Gib eine Zahl von 30 bis 240 für ein eigenes Limit ein.",
        "Prüfe Einstellungen und Speicherplatz",
        "Werkzeuge",
        "Prüfe die Spieldateien",
        "Entpacke die Spieldaten",
        "Erzeuge C aus dem Spielcode",
        "Kompiliere das Spiel",
        "Shader-Übersetzer",
        "Installation",
        "Lade NVIDIA DLSS herunter",
        "Suche nach Updates",
        "Herunterladen",
        "Entpacken",
        "Aktualisiere den Launcher",
        "Das Prüfen der Spieldateien",
        "Das Extrahieren",
        "Der Generator",
        "Die Kompilierung",
        "nicht gefunden: %s",
        "%s antwortete HTTP %d",
        "%s antwortete nicht mit JSON",
        "versions/%s/game.json fehlt oder ist beschädigt; entpacke die Version erneut",
        "kann %s nicht beiseitelegen (läuft das Spiel?)",
        "kann %s nicht nach %s verschieben",
        "kann current.txt nicht schreiben",
        "kann die Datei nicht auf den Datenträger schreiben",
        "Kein Speicherplatz beim Schreiben der Datei",
        "der Server antwortete HTTP %d",
        "die Verbindung ist fehlgeschlagen",
        "die heruntergeladene Datei konnte nicht überprüft werden",
        "die heruntergeladene Datei konnte nicht gespeichert werden",
        "die Datei konnte nach %d Versuchen nicht heruntergeladen werden (%s). Versuche es erneut.",
        "DLSS liegt bereit. Wähle es im Spiel: Optionen, PC-Einstellungen, Grafik.",
        "versions/%s/toolchain.json fehlt oder ist beschädigt; entpacke die Version erneut",
        "Version %s hat kein %s",
        "%s enthält eine andere Toolchain",
        "kann %s nicht umbenennen",
        "Nicht genügend Arbeitsspeicher. %s braucht etwa 1,5 GB pro Prozess und %.1f GB sind frei; schließe andere Programme und versuche es erneut (Log: logs/task.log)",
        "Kein Speicherplatz auf dem Laufwerk des Launchers: %.1f GB frei. Schaffe Platz und versuche es erneut",
        "die Keys-Datei ist nicht verwendbar: %s",
        "ein Titelschlüssel fehlt (Keys-Datei oder Ticket): %s",
        "die Spieldateien passen nicht zum bekannten guten Dump dieser Version (%s). Dumpe sie erneut",
        "%s ist fehlgeschlagen (Exit-Code %lld): %s",
        "keine Ausgabe",
        "kann %s nicht starten: %s",
        "die C-Bibliothek dieses Systems ist glibc %s, und die Build-Werkzeuge sowie das Spiel brauchen 2.38 oder neuer. Aktualisiere das System und versuche es erneut",
        "der Ordnerpfad des Launchers ist %zu Zeichen lang, und die Installation erlaubt höchstens %d, weil Windows keine Datei mit einem Pfad länger als %d öffnet. Verschiebe den Launcher-Ordner an einen kürzeren Pfad wie C:\\CraftedRecomp und versuche es erneut",
        "Wähle zuerst deine Basisspiel-Datei (NSP oder XCI)",
        "Wähle zuerst deine Keys-Datei",
        "die Basisspiel-Datei ist nicht vorhanden: %s",
        "die Keys-Datei ist nicht vorhanden: %s",
        "die Update-Datei ist nicht vorhanden: %s",
        "Kein Speicherplatz: Die Installation braucht etwa %.0f GB frei auf dem Laufwerk des Launchers und %.1f GB sind verfügbar",
        "Nicht genügend Arbeitsspeicher: Der Build braucht mindestens 2,5 GB freien Speicher und %.1f GB sind frei. Schließe andere Programme und versuche es erneut",
        "kann work/extract.toml nicht schreiben",
        "Nicht unterstützte Spielversion: Die Update-Dateien sind %s; nur %s (v%ld) wird unterstützt. Wähle das Update %s",
        "Nicht unterstützte Spielversion: exefs/main hat eine unbekannte Build ID. Nur Yoshi's Crafted World Version 1.0.1 wird unterstützt. Verwende die Dateien des Updates 1.0.1 und versuche es erneut.",
        "die Basisspiel-Datei enthält kein Yoshi's Crafted World (Titel %s)",
        "kein Yoshi's Crafted World-Update unter deinen Dateien; %s (v%ld) ist erforderlich: Wähle seine Datei als Update oder ein Basisspiel mit integriertem Update",
        "kann work/src nicht synchronisieren: %s",
        "versions/%s/xlate/ hat keinen Übersetzer; entpacke die Version erneut",
        "kann %s nicht kopieren (Speicherplatz voll?)",
        "kann %s nicht ausführbar machen",
        "kann update.journal nicht schreiben",
        "dieser Ordner hat kein versions/%s: Entpacke das komplette Versionsarchiv hier",
        "Installiert, ohne DLSS: Der Download ist fehlgeschlagen. Drücke auf Spielen.",
        "Installiert. Drücke auf Spielen.",
        "die neueste Version hat kein Tag",
        "Version %s ist verfügbar. Installiere sie vor dem Spielen.",
        "Aktuell (%s).",
        "kann %s nicht auflisten: %s",
        "%s enthält keine Launcher-Dateien",
        "Version %s hat keine release.json oder %s",
        "die release.json von %s beschreibt nicht %s",
        "%s enthält nicht Version %s",
        "kann versions/%s nicht platzieren",
        "Launcher auf %s aktualisiert. Drücke Installieren, um das Spiel einzurichten.",
        "Aktualisiert auf %s%s.",
        ", ohne DLSS: Der Download ist fehlgeschlagen",
        "Version %s ist verfügbar: Installiere das Update vor dem Spielen",
        "ein Update ist verfügbar: Installiere es vor dem Spielen",
        "das Spiel ist noch nicht installiert: Drücke auf Installieren",
        "DLSS konnte nicht heruntergeladen werden; FSR springt dafür ein.",
        "kann %s nicht starten",
        "das Spiel wurde mit Exit-Code %lld (0x%llx) beendet. Ende von game/logs/yoshi_game.log:\n%s",
        "Grafikgerät verloren",
        "Der Grafiktreiber hat nicht mehr geantwortet (VK_ERROR_DEVICE_LOST). Senke die Auflösung oder die Grafikvoreinstellung oder starte mit aktivierter Sicherer Anzeige. Diagnosedetails wurden ins Log geschrieben.",
        "(kein Log)",
        "Anzeige",
        "Grafik",
        "Audio",
        "Steuerung",
        "Allgemein",
        "Fenstermodus",
        "Fenstergröße",
        "Bildanpassung",
        "Spielformat",
        "Bildratenlimit",
        "VSync",
        "Kamerabreite",
        "Grafikvoreinstellung",
        "Upscaler",
        "FSR-Schärfe",
        "3D-Renderskalierung",
        "Dynamische Auflösung",
        "Anisotrope Filterung",
        "Helligkeit",
        "Sättigung",
        "Tiefenschärfe",
        "Anti-Aliasing",
        "Schatten",
        "Bloom",
        "Schärfung",
        "Vignette",
        "Gesamtlautstärke",
        "Spiel-Audio",
        "Musik",
        "Stimmen",
        "Effekte",
        "Video-Audio",
        "Im Hintergrund stumm",
        "Ausgabegerät",
        "Controller",
        "Vibration",
        "Linker Stick: Totzone",
        "Rechter Stick: Totzone",
        "Rechten Stick X umkehren",
        "Rechten Stick Y umkehren",
        "Geschwindigkeit rechter Stick",
        "Mauskamera",
        "Mausempfindlichkeit",
        "Button-Symbole",
        "Konsolenmodus",
        "Textsprache",
        "Oberflächensprache",
        "Im Hintergrund laufen",
        "Controller im Hintergrund",
        "FPS-Overlay",
        "Unbegrenzt",
        "Docked",
        "Handheld",
        "Englisch (USA)",
        "Englisch (UK)",
        "Japanisch",
        "Französisch",
        "Französisch (Kanada)",
        "Deutsch",
        "Spanisch (Lateinamerika)",
        "Italienisch",
        "Niederländisch",
        "Russisch",
        "Koreanisch",
        "Chinesisch (vereinfacht)",
        "Chinesisch (traditionell)",
        "Bilinear (Spiel)",
        "0 (aus)",
        "Nativ",
        "Voll",
        "Fenster",
        "Randlos",
        "Vollbild",
        "Schnell",
        "Anpassen",
        "Strecken",
        "Stumm",
        "Niedrig",
        "Normal",
        "Stark",
        "Ausgewogen",
        "Hoch",
        "Ultra",
        "Spiel",
        "Generisch",
        "Durch eine Umgebungsvariable gesetzt, die settings.ini überschreibt.",
        "Randlos füllt deinen Monitor. Wähle Fenster oder Vollbild, um eine Größe festzulegen.",
        "Aktiviere Im Hintergrund laufen, um das Spiel zu steuern, während ein anderes Fenster den Fokus hat.",
        "Die Test-Überschreibung CRAFTED_RENDER_SCALE steuert die Szene.",
        "Aktiviere zuerst Mauskamera.",
        "Die Audioausgabe ist aus (CRAFTED_AUDIO=0 in deiner Umgebung oder settings.ini).",
        "Nicht verwendet: Der Upscaler ist bilinear.",
        "Nicht verwendet: DLSS schärft nicht.",
        "Randlos: ein Fenster über den ganzen Monitor. Vollbild: Der Monitor gehört nur dem Spiel, in der Fenstergröße. F11 wechselt ebenfalls. Du bestätigst den neuen Modus innerhalb von 15 Sekunden. Wirkt nach Übernehmen.",
        "Fenster nutzt diese Größe. Vollbild wählt den nächstgelegenen unterstützten Modus. Randlos nutzt den Desktop. Du bestätigst die neue Größe innerhalb von 15 Sekunden. Wirkt nach Übernehmen.",
        "Anpassen: Das Bild behält seine Form, mit schwarzen Balken in einem anders geformten Fenster. Strecken: Es füllt das Fenster. Wirkt nach Übernehmen.",
        "Die Form der 3D-Ansicht und der Oberfläche. Auto folgt der Fensterform. Breitere Formate zeigen mehr an den Seiten; 16:10 behält die Höhe und beschneidet die Seiten. Gilt beim nächsten Start des Spiels.",
        "Bildschirm folgt der Bildwiederholrate des Monitors bis 240 FPS. Unbegrenzt hebt die Grenze auf. Andere Grenzen können in settings.ini oder im Launcher eingetragen werden. Über 60 FPS ist experimentell und kann Fehler verursachen. Wirkt nach Übernehmen.",
        "Schnell: kein Tearing oder Warten, überschüssige Bilder werden verworfen. Ein: wartet auf den Monitor. Aus: kein Warten, kann reißen. Wirkt nach Übernehmen.",
        "Erweitert oder verengt den horizontalen Kamerablick. 100% entspricht der 16:9-Ansicht; höhere Werte zeigen mehr an den Seiten, niedrigere weniger. Wirkt nach Übernehmen.",
        "Setzt 3D-Renderskalierung, Upscaler, Anti-Aliasing, Tiefenschärfe, Schatten, Bloom und dynamische Auflösung gemeinsam. Es zeigt Benutzerdefiniert, sobald du eine dieser Einstellungen selbst änderst. Wirkt nach Übernehmen.",
        "FSR 1 schärft. Bilinear ist weicher. FSR 3.1 und DLSS sind experimentell und können Schlieren hinterlassen. DLSS braucht eine RTX-GPU und NVIDIAs DLSS-Bibliothek. Wenn eines ausfällt, übernimmt FSR 1. Wirkt nach Übernehmen.",
        "Wie stark FSR die hochskalierte 3D-Szene schärft. 0 schaltet den Schärfungsschritt aus. Wirkt nach Übernehmen.",
        "Experimentell. Skaliert jede Seite der 3D-Szene relativ zur Spielauflösung, von 50% bis 200%. Die dynamische Auflösung nutzt dies als Obergrenze. Das HUD behält seine Auflösung. Wirkt nach Übernehmen.",
        "Aus hält die interne 3D-Auflösung während des Spiels fest und schaltet die dynamische Auflösung der Engine ab. Ein folgt dem Switch-Verhalten. Wirkt nach Übernehmen.",
        "Hält gekachelte Texturen im Winkel schärfer. Höhere Stufen können GPU-Zeit kosten. Spiel behält die originale Filterung. Aus deaktiviert die zusätzliche Filterung. Wirkt nach Übernehmen.",
        "Passt das endgültige Bild an. 100% behält die ursprüngliche Helligkeit. Wirkt nach Übernehmen.",
        "Passt die Farbintensität an. 0% ist grau, 100% behält die Originalfarben. Wirkt nach Übernehmen.",
        "Aus deaktiviert die Tiefenschärfe für ein schärferes Bild und bessere Leistung. Nativ behält den Unschärfemaßstab der Switch. Voll skaliert die Tiefenschärfe-Unschärfe mit der Auflösung. Wirkt nach Übernehmen.",
        "SMAA 1x glättet Kanten mit geringem Aufwand. FXAA ist günstiger und weicher. Aus deaktiviert Anti-Aliasing. Wirkt nach Übernehmen.",
        "Schaltet die dynamischen Schatten der Szene ein oder aus. Wirkt nach Übernehmen.",
        "Fügt einen weichen Schein um helle Lichter und Glanzlichter hinzu. Wirkt nach Übernehmen.",
        "Schärft das endgültige Bild. Aus lässt das Bild unverändert. Höhere Werte verstärken die Kanten mehr. Wirkt nach Übernehmen.",
        "Fügt eine weiche Abdunklung um die Ränder des endgültigen Bildes hinzu. Aus hält das ganze Bild bei voller Helligkeit. Wirkt nach Übernehmen.",
        "Passt das gesamte Spiel-Audio an. Stumm ist Lautlosigkeit. Deine Systemlautstärke bleibt gleich. Wirkt nach Übernehmen.",
        "Gesamtpegel des Spiels nach Musik, Stimmen und Effekten. Die Gesamtlautstärke gilt ebenfalls. Wirkt nach Übernehmen.",
        "Musik über den Musik-Bus des Spiels. Video-Soundtracks folgen Video-Audio. Wirkt nach Übernehmen.",
        "Dialoge der Figuren. Rufe und Geräusche von Kreaturen, die mit Aktionen gemischt sind, folgen Effekte. Wirkt nach Übernehmen.",
        "Aktionen, Umgebung, Rufe von Kreaturen und Oberflächengeräusche. Wirkt nach Übernehmen.",
        "Der separate Audiostream von Videos. Geräusche, die das Spiel über einem Video abspielt, behalten ihren Spiel-Audio-Pegel. Wirkt nach Übernehmen.",
        "Schaltet das Spiel stumm, während ein anderes Fenster den Fokus hat. Die Rückkehr stellt deine Lautstärke wieder her. Wirkt nach Übernehmen.",
        "Auto folgt der Systemausgabe. Ein nummeriertes Gerät wird genutzt, wenn es vorhanden ist, sonst Auto. Gilt beim nächsten Start des Spiels.",
        "Auto behält den aktuellen Controller. Ein nummerierter Platz wechselt zu diesem verbundenen Controller oder einem anderen, falls er fehlt. Wirkt nach Übernehmen.",
        "Wie stark der Controller vibriert, wenn das Spiel ihn vibrieren lässt. Aus: nie. Wirkt nach Übernehmen.",
        "Erhöhe diesen Wert, wenn sich deine Figur bewegt, sobald du den Stick loslässt. Niedrigere Werte reagieren auf kleinere Bewegungen. Wirkt nach Übernehmen.",
        "Erhöhe diesen Wert, wenn die Kamera driftet, sobald du den Stick loslässt. Wirkt nach Übernehmen.",
        "Kehrt links und rechts für den rechten Stick und seine Tastenbelegung um, Menüs eingeschlossen. Wirkt nach Übernehmen.",
        "Kehrt oben und unten für den rechten Stick und seine Tastenbelegung um, Menüs eingeschlossen. Wirkt nach Übernehmen.",
        "Skaliert den physischen rechten Stick nach seiner Totzone. Höhere Werte erreichen schneller die volle Drehgeschwindigkeit. Wirkt nach Übernehmen.",
        "Halte die rechte Maustaste gedrückt und bewege die Maus, um den rechten Stick zu steuern. Das Spiel begrenzt die Drehgeschwindigkeit. Wirkt nach Übernehmen.",
        "Wie stark Mausbewegungen die Kamera drehen, während die rechte Maustaste gehalten wird. Wirkt nach Übernehmen.",
        "Wählt die angezeigten Button-Symbole. Auto folgt dem verbundenen Controller; Switch behält die originalen Symbole. Wirkt nach Übernehmen.",
        "Ob das Spiel wie auf einer gedockten oder tragbaren Konsole läuft. Gilt beim nächsten Start des Spiels.",
        "Die Sprache des Spieltexts. Auto: die Sprache deines Systems oder Englisch (USA), wenn das Spiel sie nicht hat. Gilt beim nächsten Start des Spiels.",
        "Die Sprache der CraftedRecomp-Menüs und des Overlays. Auto folgt der Systemsprache oder Englisch, wenn sie nicht unterstützt wird. Wirkt nach Übernehmen.",
        "Ein lässt das Spiel weiterlaufen, wenn du das Fenster wechselst. Aus pausiert Spiel und Laden bis zu deiner Rückkehr. Wirkt nach Übernehmen.",
        "Ein: Der Controller steuert das Spiel weiter, während ein anderes Fenster den Fokus hat, mit Im Hintergrund laufen aktiv. Die Tastatur wirkt nur im Spielfenster. Wirkt nach Übernehmen.",
        "Zeigt Bildrate und Bildzeit des Spiels oben links an, gemittelt über eine halbe Sekunde. Wirkt nach Übernehmen.",
        "Problem melden",
        "Erstellt eine Diagnose-ZIP in profile/reports/ mit Systemdetails, Einstellungen und Logs. Spieldateien, Keys und Spielstände sind nicht enthalten.",
        "Diagnosebericht gespeichert: %s",
        "Der Diagnosebericht konnte nicht erstellt werden. Prüfe den Profilordner.",
        "Shader werden vorkompiliert",
        "Pipelines werden vorbereitet",
        "Shader werden vorkompiliert %d/%d, ETA %ds",
        "Shader werden gescannt %d/%d",
        "Vorkompilierung überspringen",
        "Shader-Vorkompilierung übersprungen. Das Spiel übersetzt Shader bei Bedarf.",
        "Shader-Cache bereit.",
        "Installiert und bereit zum Spielen. Die Shader-Vorkompilierung wurde übersprungen; das Spiel übersetzt Shader bei Bedarf.",
        ", Shader-Vorkompilierung übersprungen",
        "Spieler-2-Eingabe",
        "Gamepad",
        "Tastatur",
        "Wählt, wie Spieler 2 gesteuert wird. Auto nutzt einen zweiten Controller, wenn einer verbunden ist, sonst die Tastatur. Gamepad nutzt nur einen zweiten Controller. Tastatur nutzt die Tastatur. Aus schaltet die Spieler-2-Eingabe ab. Wirkt nach Übernehmen.",
        "HD-Vibration",
        "Nutzt HD-Vibration des DualSense über USB oder Bluetooth, wenn verfügbar, sonst die Standard-Controllervibration. Wirkt nach Übernehmen.",
        "Mod-Lader",
        "Lädt optionale Überschreibungen von romfs-Dateien aus profile/mods/ in alphabetischer Reihenfolge. Standardmäßig deaktiviert. Wirkt nach einem Neustart.",
        "Spanisch",
        "Französisch",
        "Deutsch",
        "Italienisch",
        "Portugiesisch (BR)",
        "Stern auf GitHub",
        "RecompLauncher hält dies aktuell",
        "Verwaltet",
    };
    return (unsigned)k < UI_KEY_COUNT ? de[k] : NULL;
}

static inline const char *ui_it_text(UiKey k) {
    static const char *const it[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Launcher",
        "Impostazioni",
        "Sì",
        "No",
        "Auto",
        "Apri",
        "Annulla",
        "Applica",
        "Scarta",
        "Continua a modificare",
        "Scarica",
        "Installato",
        "Installa",
        "Gioca",
        "Personalizzato",
        "Ripristina valori predefiniti",
        "Inglese",
        "Spagnolo",
        "In gioco",
        "Elaborazione...",
        "Aggiornamento pronto",
        "Pronto per giocare",
        "Configurazione necessaria",
        "Qualcosa è andato storto",
        "Apri log",
        "Chiudi",
        "Passo %d di %d",
        "Il gioco è in esecuzione",
        "Elaborazione",
        "In gioco ora",
        "Aggiornamento disponibile",
        "Pronto per giocare",
        "Configurazione richiesta",
        "Crafted",
        "Recomp",
        "Port nativo per PC di Yoshi's Crafted World. Alta risoluzione, frame rate sbloccato, upscaling FSR e salvataggi al sicuro in profile/.",
        "Ricompilazione nativa per PC amatoriale di Yoshi's Crafted World. Scegli il tuo dump del gioco e le tue chiavi per compilare e giocare su Windows.",
        "IN GIOCO",
        "ELABORAZIONE...",
        "AGGIORNA PRIMA",
        "GIOCA",
        "INSTALLA",
        "CONFIGURA",
        "IMPOSTAZIONI",
        "FILE DEL GIOCO",
        "Installa l'aggiornamento prima di giocare.",
        "In attesa",
        "Aggiornamento richiesto",
        "Configura gioco",
        "Aggiornamento 1.0.1",
        "File del gioco",
        "Opzioni PC",
        "Grafica e audio",
        "Versioni",
        "Installa aggiornamento",
        "Cerca aggiornamenti",
        "Cartella locale",
        "Salvataggi e log",
        "APRI IMPOSTAZIONI  >",
        "File del gioco",
        "Compila Yoshi's Crafted World dal tuo dump. I tuoi file e le tue chiavi non lasciano mai questo PC.",
        "Gioco base",
        "Chiavi",
        "NSP o XCI, dalla tua cartuccia o dall'eShop",
        "NSP, non serve se è incluso nel gioco base",
        "prod.keys, estratto dalla tua console",
        "Non scelto (facoltativo)",
        "Non scelto",
        "Scegli",
        "Circa 20 GB di spazio libero su disco",
        "4 GB di memoria libera (8 GB compilano più in fretta)",
        "20 a 30 minuti la prima volta",
        "Scegli i tuoi file",
        "Il tuo dump e le tue chiavi",
        "Compila un gioco nativo per PC",
        "I salvataggi restano in profile/",
        "Ricompila",
        "Ricompila ricrea il gioco da questi file, conservando i salvataggi e la cache degli shader.",
        "Installa scarica gli strumenti di compilazione (circa 190 MB), estrae il tuo gioco e lo compila.",
        "Scegli il gioco base e le chiavi da installare. L'aggiornamento serve, salvo se è già incluso.",
        "Chiudi il gioco per cambiare qui le impostazioni",
        "Attendi il termine dell'attività",
        "Le modifiche si applicano al prossimo avvio",
        "Q / E  o  LB / RB  cambiano scheda",
        "L'assegnazione di tasti e pulsanti è nel gioco: Opzioni, Impostazioni PC, Controlli, Assegna pulsanti.",
        "I valori predefiniti di questa scheda sono pronti: Applica li salva.",
        "Applica %d modific%s",
        "Tutto salvato",
        "Salvato. Le impostazioni si applicano al prossimo avvio.",
        "Impossibile scrivere profile/settings.ini. Verifica che la cartella sia scrivibile.",
        "Questi agiscono subito. Premi F1 nel gioco per aprire l'overlay.",
        "Download...",
        "Download... %d%%",
        "Non disponibile: questo PC non ha un driver NVIDIA con supporto DLSS.",
        "Non ancora disponibile su Linux: il gioco usa FSR per l'upscaling.",
        "Installato: game/nvngx_dlss.dll è al suo posto.",
        "Non scaricato. Il gioco usa AMD FSR, integrato.",
        "NVIDIA DLSS (sperimentale)",
        "Schermo sicuro",
        "Attivo: una finestra 1280 x 720 a 60 FPS con VSync e grafica semplice. Disattivo ripristina le tue impostazioni video.",
        "Una finestra 1280 x 720 a 60 FPS con VSync e grafica semplice, per quando il gioco non mostra nulla.",
        "Reimposta tutte le impostazioni",
        "Tutte le impostazioni PC tornano ai valori predefiniti, compresa l'assegnazione dei tasti. I salvataggi restano.",
        "Cartella del profilo",
        "I tuoi salvataggi e settings.ini.",
        "Licenza",
        "Reimposta...",
        "Impossibile scrivere profile/settings.ini.",
        "Lo schermo sicuro è attivo: una finestra 720p a 60 FPS al prossimo avvio.",
        "Lo schermo sicuro è disattivato: sono tornate le tue impostazioni video.",
        "Reimpostare tutte le impostazioni?",
        "Tutte le impostazioni PC tornano ai valori predefiniti, inclusi finestra, grafica, audio e assegnazione dei tasti. I salvataggi non vengono toccati. L'operazione non può essere annullata.",
        "Reimposta",
        "Scaricare NVIDIA DLSS?",
        "Il launcher scarica nvngx_dlss.dll %s (56 MB) dal repository ufficiale NVIDIA, github.com/NVIDIA/DLSS, ne verifica lo SHA-256 e lo mette in game/. Questo launcher non lo include; si applica la licenza dell'RTX SDK di NVIDIA.",
        "Leggi la licenza",
        "Applicare le modifiche?",
        "Hai cambiato %d impostazion%s. Applica le salva per la prossima volta che giochi.",
        "Arrestare e uscire?",
        "Un'attività è in corso. Uscire la interrompe; il gioco precedente resta com'era.",
        "Arresta ed esci",
        "Continua",
        "Tutte le impostazioni sono tornate ai valori predefiniti.",
        "Nulla da reimpostare: tutte le impostazioni sono già predefinite.",
        "Reimpostazione non riuscita. Controlla i permessi di profile/settings.ini.",
        "Impossibile scrivere profile/settings.ini; le modifiche restano.",
        "Gioco Switch (NSP, XCI)",
        "Tutti i file",
        "Aggiornamento Switch (NSP)",
        "Chiavi (prod.keys)",
        "Personalizzato (%d%%)",
        "Personalizzato (%d FPS)",
        "Schermo (%d FPS)",
        "(non connesso)",
        " Digita un numero da 30 a 240 per un limite personalizzato.",
        "Controllo impostazioni e spazio",
        "Strumenti",
        "Controllo dei file del gioco",
        "Estrazione dei dati del gioco",
        "Generazione di C dal codice del gioco",
        "Compilazione del gioco",
        "Traduttore di shader",
        "Installazione",
        "Download di NVIDIA DLSS",
        "Ricerca di aggiornamenti",
        "Download",
        "Estrazione",
        "Aggiornamento del launcher",
        "Il controllo dei file del gioco",
        "L'estrazione",
        "Il generatore",
        "La compilazione",
        "non trovato: %s",
        "%s ha risposto HTTP %d",
        "%s non ha risposto in JSON",
        "versions/%s/game.json manca o è danneggiato; estrai di nuovo la versione",
        "impossibile spostare %s da parte (il gioco è in esecuzione?)",
        "impossibile spostare %s in %s",
        "impossibile scrivere current.txt",
        "impossibile scrivere il file sul disco",
        "spazio su disco esaurito durante la scrittura del file",
        "il server ha risposto HTTP %d",
        "la connessione non è riuscita",
        "impossibile verificare il file scaricato",
        "impossibile salvare il file scaricato",
        "impossibile scaricare il file dopo %d tentativi (%s). Riprova.",
        "DLSS è al suo posto. Sceglilo nel gioco: Opzioni, Impostazioni PC, Grafica.",
        "versions/%s/toolchain.json manca o è danneggiato; estrai di nuovo la versione",
        "la versione %s non ha %s",
        "%s contiene un'altra toolchain",
        "impossibile rinominare %s",
        "memoria insufficiente. %s richiede circa 1,5 GB per processo e %.1f GB sono liberi; chiudi altri programmi e riprova (log: logs/task.log)",
        "spazio su disco insufficiente nell'unità del launcher: %.1f GB liberi. Libera spazio e riprova",
        "il file delle chiavi non è utilizzabile: %s",
        "manca una chiave di titolo (file delle chiavi o ticket): %s",
        "i file del gioco non corrispondono al dump verificato di questa versione (%s). Estraili di nuovo",
        "%s non è riuscito (codice di uscita %lld): %s",
        "nessun output",
        "impossibile avviare %s: %s",
        "la libreria C di questo sistema è glibc %s, mentre gli strumenti di compilazione e il gioco richiedono 2.38 o successiva. Aggiorna il sistema e riprova",
        "il percorso della cartella del launcher è lungo %zu caratteri e l'installazione ne accetta al massimo %d, perché Windows non apre file con percorsi più lunghi di %d. Sposta la cartella del launcher in un percorso più corto, come C:\\CraftedRecomp, e riprova",
        "scegli prima il file del gioco base (NSP o XCI)",
        "scegli prima il file delle chiavi",
        "il file del gioco base non c'è: %s",
        "il file delle chiavi non c'è: %s",
        "il file di aggiornamento non c'è: %s",
        "spazio su disco insufficiente: l'installazione richiede circa %.0f GB liberi nell'unità del launcher e %.1f GB sono disponibili",
        "memoria insufficiente: la compilazione richiede almeno 2,5 GB di memoria libera e %.1f GB sono liberi. Chiudi altri programmi e riprova",
        "impossibile scrivere work/extract.toml",
        "versione del gioco non supportata: i file di aggiornamento sono %s; è supportata solo %s (v%ld). Scegli l'aggiornamento %s",
        "Versione del gioco non supportata: exefs/main ha un Build ID sconosciuto. È supportata solo la versione 1.0.1 di Yoshi's Crafted World. Usa i file di aggiornamento 1.0.1 e riprova.",
        "il file del gioco base non contiene Yoshi's Crafted World (titolo %s)",
        "nessun aggiornamento di Yoshi's Crafted World tra i tuoi file; serve %s (v%ld): scegli il suo file come aggiornamento, o un gioco base che lo includa",
        "impossibile sincronizzare work/src: %s",
        "versions/%s/xlate/ non ha un traduttore; estrai di nuovo la versione",
        "impossibile copiare %s (spazio su disco esaurito?)",
        "impossibile rendere eseguibile %s",
        "impossibile scrivere update.journal",
        "questa cartella non ha versions/%s: estrai qui l'archivio completo della versione",
        "Installato, senza DLSS: il download non è riuscito. Premi Gioca.",
        "Installato. Premi Gioca.",
        "l'ultima versione non ha un tag",
        "La versione %s è disponibile. Installala prima di giocare.",
        "Aggiornato (%s).",
        "impossibile elencare %s: %s",
        "%s non contiene file del launcher",
        "la versione %s non ha release.json né %s",
        "il release.json di %s non descrive %s",
        "%s non contiene la versione %s",
        "impossibile collocare versions/%s",
        "Launcher aggiornato a %s. Premi Installa per configurare il gioco.",
        "Aggiornato a %s%s.",
        ", senza DLSS: il download non è riuscito",
        "la versione %s è disponibile: installa l'aggiornamento prima di giocare",
        "un aggiornamento è disponibile: installalo prima di giocare",
        "il gioco non è ancora installato: premi Installa",
        "DLSS non è stato scaricato; FSR lo sostituisce.",
        "impossibile avviare %s",
        "il gioco si è arrestato con codice di uscita %lld (0x%llx). Fine di game/logs/yoshi_game.log:\n%s",
        "Dispositivo grafico perso",
        "Il driver grafico non risponde più (VK_ERROR_DEVICE_LOST). Prova a ridurre la risoluzione o il preset grafico, oppure avvia con Schermo sicuro attivo. I dettagli diagnostici sono stati scritti nel log.",
        "(nessun log)",
        "Schermo",
        "Grafica",
        "Audio",
        "Controlli",
        "Generale",
        "Modalità finestra",
        "Dimensione finestra",
        "Adattamento immagine",
        "Formato del gioco",
        "Limite FPS",
        "VSync",
        "Ampiezza camera",
        "Preset grafico",
        "Upscaler",
        "Nitidezza FSR",
        "Scala di rendering 3D",
        "Risoluzione dinamica",
        "Filtro anisotropico",
        "Luminosità",
        "Saturazione",
        "Profondità di campo",
        "Anti-aliasing",
        "Ombre",
        "Bloom",
        "Nitidezza",
        "Vignettatura",
        "Volume generale",
        "Audio di gioco",
        "Musica",
        "Voci",
        "Effetti",
        "Audio dei video",
        "Muto in background",
        "Dispositivo di uscita",
        "Controller",
        "Vibrazione",
        "Zona morta stick sinistro",
        "Zona morta stick destro",
        "Inverti asse X stick destro",
        "Inverti asse Y stick destro",
        "Velocità stick destro",
        "Telecamera col mouse",
        "Sensibilità mouse",
        "Icone pulsanti",
        "Modalità console",
        "Lingua del testo",
        "Lingua dell'interfaccia",
        "Esegui in background",
        "Controller in background",
        "Overlay FPS",
        "Senza limite",
        "Dock",
        "Portatile",
        "Inglese (Stati Uniti)",
        "Inglese (Regno Unito)",
        "Giapponese",
        "Francese",
        "Francese (Canada)",
        "Tedesco",
        "Spagnolo (America Latina)",
        "Italiano",
        "Olandese",
        "Russo",
        "Coreano",
        "Cinese (semplificato)",
        "Cinese (tradizionale)",
        "Bilineare (gioco)",
        "0 (spento)",
        "Nativa",
        "Completa",
        "Finestra",
        "Senza bordi",
        "Schermo intero",
        "Rapida",
        "Adatta",
        "Allunga",
        "Muto",
        "Bassa",
        "Normale",
        "Forte",
        "Bilanciato",
        "Alta",
        "Ultra",
        "Gioco",
        "Generico",
        "Impostato da una variabile d'ambiente, che prevale su settings.ini.",
        "Senza bordi riempie il monitor. Scegli Finestra o Schermo intero per impostare una dimensione.",
        "Attiva Esegui in background per controllare il gioco mentre un'altra finestra ha il focus.",
        "L'override di test CRAFTED_RENDER_SCALE controlla la scena.",
        "Attiva prima Telecamera col mouse.",
        "L'uscita audio è disattivata (CRAFTED_AUDIO=0 nel tuo ambiente o in settings.ini).",
        "Non usato: l'upscaler è bilineare.",
        "Non usato: DLSS non applica nitidezza.",
        "Senza bordi: una finestra su tutto il monitor. Schermo intero: il monitor è solo del gioco, alla dimensione della finestra. Anche F11 cambia modalità. Confermi la nuova modalità entro 15 secondi. Ha effetto con Applica.",
        "Finestra usa questa dimensione. Schermo intero sceglie la modalità supportata più vicina. Senza bordi usa il desktop. Confermi la nuova dimensione entro 15 secondi. Ha effetto con Applica.",
        "Adatta: l'immagine mantiene la sua forma, con bande nere in una finestra di forma diversa. Allunga: riempie la finestra. Ha effetto con Applica.",
        "La forma della vista 3D e dell'interfaccia. Auto segue la forma della finestra. I formati più larghi mostrano di più ai lati; il 16:10 mantiene l'altezza e taglia i lati. Si applica al prossimo avvio del gioco.",
        "Schermo segue la frequenza del monitor fino a 240 FPS. Senza limite rimuove il tetto. Altri limiti si possono scrivere in settings.ini o nel launcher. Oltre 60 FPS è sperimentale e può causare difetti. Ha effetto con Applica.",
        "Rapida: senza tearing né attesa, i frame in eccesso vengono scartati. Sì: aspetta il monitor. No: nessuna attesa, può strappare. Ha effetto con Applica.",
        "Allarga o restringe la vista orizzontale della camera. 100% corrisponde alla vista 16:9; valori più alti mostrano di più ai lati e quelli più bassi meno. Ha effetto con Applica.",
        "Imposta insieme scala di rendering 3D, upscaler, anti-aliasing, profondità di campo, ombre, bloom e risoluzione dinamica. Mostra Personalizzato dopo che modifichi una di queste impostazioni. Ha effetto con Applica.",
        "FSR 1 aumenta la nitidezza. Il bilineare è più morbido. FSR 3.1 e DLSS sono sperimentali e possono lasciare scie. DLSS richiede una GPU RTX e la libreria DLSS di NVIDIA. Se uno dei due fallisce, subentra FSR 1. Ha effetto con Applica.",
        "Quanto FSR rende nitida la scena 3D ridimensionata. 0 disattiva la sua fase di nitidezza. Ha effetto con Applica.",
        "Sperimentale. Scala ogni lato della scena 3D rispetto alla risoluzione del gioco, dal 50% al 200%. La risoluzione dinamica lo usa come tetto. L'HUD mantiene la sua risoluzione. Ha effetto con Applica.",
        "No mantiene fissa la risoluzione 3D interna durante il gioco e disattiva la risoluzione dinamica del motore. Sì segue il comportamento di Switch. Ha effetto con Applica.",
        "Mantiene le texture ripetute più nitide in angolazione. Livelli più alti possono costare tempo GPU. Gioco mantiene il filtro originale. No disattiva il filtro aggiunto. Ha effetto con Applica.",
        "Regola l'immagine finale. 100% mantiene la luminosità originale. Ha effetto con Applica.",
        "Regola l'intensità dei colori. 0% è grigio, 100% mantiene i colori originali. Ha effetto con Applica.",
        "No disattiva la profondità di campo per un'immagine più nitida e prestazioni migliori. Nativa mantiene la scala di sfocatura di Switch. Completa scala la sfocatura della profondità di campo con la risoluzione. Ha effetto con Applica.",
        "SMAA 1x leviga i bordi con un costo ridotto. FXAA è più economico e morbido. No disattiva l'anti-aliasing. Ha effetto con Applica.",
        "Attiva o disattiva le ombre dinamiche della scena. Ha effetto con Applica.",
        "Aggiunge un bagliore morbido attorno a luci vivaci e riflessi. Ha effetto con Applica.",
        "Aumenta la nitidezza dell'immagine finale. No lascia l'immagine invariata. Valori più alti rafforzano di più i contorni. Ha effetto con Applica.",
        "Aggiunge un oscuramento morbido attorno ai bordi dell'immagine finale. No mantiene tutta l'immagine a piena luminosità. Ha effetto con Applica.",
        "Regola tutto l'audio del gioco. Muto è silenzio. Il volume di sistema resta uguale. Ha effetto con Applica.",
        "Livello generale del gioco dopo Musica, Voci ed Effetti. Si applica anche il volume generale. Ha effetto con Applica.",
        "Musica instradata nel bus musicale del gioco. Le colonne sonore dei video seguono Audio dei video. Ha effetto con Applica.",
        "Dialoghi dei personaggi. Versi e suoni delle creature mixati con le azioni seguono Effetti. Ha effetto con Applica.",
        "Azioni, ambiente, versi delle creature e suoni dell'interfaccia. Ha effetto con Applica.",
        "Il flusso audio separato dei video. I suoni che il gioco riproduce sopra un video mantengono il livello di audio di gioco. Ha effetto con Applica.",
        "Silenzia il gioco mentre un'altra finestra ha il focus. Il ritorno ripristina il volume. Ha effetto con Applica.",
        "Auto segue l'uscita del sistema. Un dispositivo numerato viene usato se presente, altrimenti Auto. Si applica al prossimo avvio del gioco.",
        "Auto mantiene il controller attuale. Uno slot numerato passa a quel controller collegato, o a un altro se manca. Ha effetto con Applica.",
        "Quanto forte vibra il controller quando il gioco lo fa vibrare. No: mai. Ha effetto con Applica.",
        "Alza questo valore se il personaggio si muove quando lasci lo stick. Valori più bassi rispondono a movimenti più piccoli. Ha effetto con Applica.",
        "Alza questo valore se la telecamera va alla deriva quando lasci lo stick. Ha effetto con Applica.",
        "Inverte sinistra e destra per lo stick destro e i suoi tasti, menu inclusi. Ha effetto con Applica.",
        "Inverte su e giù per lo stick destro e i suoi tasti, menu inclusi. Ha effetto con Applica.",
        "Scala lo stick destro fisico dopo la sua zona morta. Valori più alti raggiungono prima la massima velocità di rotazione. Ha effetto con Applica.",
        "Tieni premuto il tasto destro del mouse e muovilo per guidare lo stick destro. Il gioco limita la velocità di rotazione. Ha effetto con Applica.",
        "Quanto movimento del mouse fa ruotare la telecamera mentre il tasto destro è premuto. Ha effetto con Applica.",
        "Sceglie le icone dei pulsanti mostrate a schermo. Auto segue il controller collegato; Switch mantiene le icone originali. Ha effetto con Applica.",
        "Se il gioco funziona come su una console docked o portatile. Si applica al prossimo avvio del gioco.",
        "La lingua del testo del gioco. Auto: la lingua del sistema, o Inglese (Stati Uniti) se il gioco non la contiene. Si applica al prossimo avvio del gioco.",
        "La lingua dei menu e dell'overlay di CraftedRecomp. Auto segue la lingua del sistema, o l'inglese se non è supportata. Ha effetto con Applica.",
        "Sì mantiene il gioco in esecuzione quando cambi finestra. No mette in pausa gioco e caricamento fino al ritorno. Ha effetto con Applica.",
        "Sì: il controller continua a controllare il gioco mentre un'altra finestra ha il focus, con Esegui in background attivo. La tastiera funziona solo nella finestra del gioco. Ha effetto con Applica.",
        "Mostra frame rate e tempo per frame del gioco in alto a sinistra, mediati su mezzo secondo. Ha effetto con Applica.",
        "Segnala un problema",
        "Crea uno zip diagnostico in profile/reports/ con dettagli di sistema, impostazioni e log. File del gioco, chiavi e salvataggi non sono inclusi.",
        "Rapporto diagnostico salvato: %s",
        "Impossibile creare il rapporto diagnostico. Controlla la cartella del profilo.",
        "Precompilazione degli shader",
        "Preparazione delle pipeline",
        "Precompilazione shader %d/%d, ETA %ds",
        "Scansione shader %d/%d",
        "Salta precompilazione",
        "Precompilazione shader saltata. Il gioco tradurrà gli shader su richiesta.",
        "Cache shader pronto.",
        "Installato e pronto per giocare. La precompilazione shader è stata saltata; il gioco traduce gli shader all'occorrenza.",
        ", precompilazione shader saltata",
        "Ingresso giocatore 2",
        "Gamepad",
        "Tastiera",
        "Sceglie come viene controllato il giocatore 2. Auto usa un secondo controller se collegato, altrimenti la tastiera. Gamepad usa solo un secondo controller. Tastiera usa la tastiera. No disattiva l'ingresso del giocatore 2. Ha effetto con Applica.",
        "Vibrazione HD",
        "Usa la vibrazione HD del DualSense via USB o Bluetooth quando disponibile, altrimenti la vibrazione standard del controller. Ha effetto con Applica.",
        "Caricatore di mod",
        "Carica sovrascritture opzionali dei file romfs da profile/mods/ in ordine alfabetico. Disattivato per impostazione predefinita. Ha effetto dopo il riavvio.",
        "Spagnolo",
        "Francese",
        "Tedesco",
        "Italiano",
        "Portoghese (BR)",
        "Stella su GitHub",
        "RecompLauncher lo mantiene aggiornato",
        "Gestito",
    };
    return (unsigned)k < UI_KEY_COUNT ? it[k] : NULL;
}

static inline const char *ui_pt_br_text(UiKey k) {
    static const char *const pt_br[UI_KEY_COUNT] = {
        "Crafted Recomp",
        "Launcher",
        "Configurações",
        "Sim",
        "Não",
        "Automático",
        "Abrir",
        "Cancelar",
        "Aplicar",
        "Descartar",
        "Continuar editando",
        "Baixar",
        "Instalado",
        "Instalar",
        "Jogar",
        "Personalizado",
        "Restaurar padrões",
        "Inglês",
        "Espanhol",
        "Jogando",
        "Trabalhando...",
        "Atualização pronta",
        "Pronto para jogar",
        "Configuração necessária",
        "Algo deu errado",
        "Abrir registros",
        "Fechar",
        "Etapa %d de %d",
        "O jogo está em execução",
        "Trabalhando",
        "Em execução",
        "Atualização disponível",
        "Pronto para jogar",
        "Configuração necessária",
        "Crafted",
        "Recomp",
        "Port nativo para PC de Yoshi's Crafted World. Alta resolução, taxa de quadros liberada, upscaling FSR e seus saves guardados em profile/.",
        "Recompilação nativa para PC feita por fãs de Yoshi's Crafted World. Escolha seu próprio dump do jogo e suas chaves para compilar e jogar no Windows.",
        "JOGANDO",
        "TRABALHANDO...",
        "ATUALIZAR ANTES",
        "JOGAR",
        "INSTALAR",
        "CONFIGURAR",
        "CONFIGURAÇÕES",
        "ARQUIVOS DO JOGO",
        "Instale a atualização antes de jogar.",
        "Pendente",
        "Atualização necessária",
        "Configurar jogo",
        "Atualização 1.0.1",
        "Arquivos do jogo",
        "Opções do PC",
        "Gráficos e áudio",
        "Versões",
        "Instalar atualização",
        "Verificar atualizações",
        "Pasta local",
        "Saves e registros",
        "ABRIR CONFIGURAÇÕES  >",
        "Arquivos do jogo",
        "Compila Yoshi's Crafted World a partir do seu próprio dump. Seus arquivos e chaves nunca saem deste PC.",
        "Jogo base",
        "Chaves",
        "NSP ou XCI, do seu cartucho ou da eShop",
        "NSP, não é necessário se estiver integrado ao jogo base",
        "prod.keys, extraído do seu próprio console",
        "Não escolhido (opcional)",
        "Não escolhido",
        "Escolher",
        "Cerca de 20 GB de espaço livre em disco",
        "4 GB de memória livre (8 GB compilam mais rápido)",
        "20 a 30 minutos na primeira vez",
        "Escolha seus arquivos",
        "Seu dump e suas chaves",
        "Compila um jogo nativo para PC",
        "Os saves ficam em profile/",
        "Recompilar",
        "Recompilar recria o jogo a partir desses arquivos, mantendo seus saves e o cache de shaders.",
        "Instalar baixa as ferramentas de compilação (cerca de 190 MB), extrai seu jogo e o compila.",
        "Escolha o jogo base e as chaves para instalar. A atualização é necessária, a menos que já esteja integrada.",
        "Feche o jogo para alterar as configurações aqui",
        "Aguarde a tarefa terminar",
        "As alterações valem na próxima vez que jogar",
        "Q / E  ou  LB / RB  trocam de aba",
        "O mapeamento de teclas e botões fica no jogo: Opções, Configurações do PC, Controles, Mapear controles.",
        "Os padrões desta aba estão prontos: Aplicar os salva.",
        "Aplicar %d modificaç%s",
        "Tudo salvo",
        "Salvo. Suas configurações valem na próxima vez que jogar.",
        "Não foi possível gravar profile/settings.ini. Verifique se a pasta permite escrita.",
        "Estes agem na hora. Pressione F1 no jogo para abrir a sobreposição.",
        "Baixando...",
        "Baixando... %d%%",
        "Indisponível: este PC não tem driver NVIDIA com suporte a DLSS.",
        "Ainda não disponível no Linux: o jogo faz upscaling com FSR.",
        "Instalado: game/nvngx_dlss.dll está no lugar.",
        "Não baixado. O jogo usa AMD FSR, que é integrado.",
        "NVIDIA DLSS (experimental)",
        "Tela segura",
        "Ativado: uma janela 1280 x 720 a 60 FPS com VSync e gráficos simples. Desativado restaura suas configurações de exibição.",
        "Uma janela 1280 x 720 a 60 FPS com VSync e gráficos simples, para quando o jogo não mostra nada.",
        "Redefinir todas as configurações",
        "Todas as configurações do PC voltam ao padrão, inclusive o mapeamento de teclas. Seus saves são mantidos.",
        "Pasta do perfil",
        "Seus saves e settings.ini.",
        "Licença",
        "Redefinir...",
        "Não foi possível gravar profile/settings.ini.",
        "A tela segura está ativada: uma janela 720p a 60 FPS na próxima vez que jogar.",
        "A tela segura está desativada: suas configurações de exibição voltaram.",
        "Redefinir todas as configurações?",
        "Todas as configurações do PC voltam ao padrão, incluindo janela, gráficos, áudio e mapeamento de teclas. Seus saves não são afetados. Isso não pode ser desfeito.",
        "Redefinir",
        "Baixar NVIDIA DLSS?",
        "O launcher baixa nvngx_dlss.dll %s (56 MB) do repositório da própria NVIDIA, github.com/NVIDIA/DLSS, verifica o SHA-256 e coloca em game/. Este launcher não o distribui; aplica-se a licença do RTX SDK da NVIDIA.",
        "Ler a licença",
        "Aplicar suas alterações?",
        "Você alterou %d configuraç%s. Aplicar salva para a próxima vez que você jogar.",
        "Parar e sair?",
        "Uma tarefa está em execução. Sair a interrompe; o jogo que você tinha permanece como estava.",
        "Parar e sair",
        "Continuar",
        "Todas as configurações voltaram ao padrão.",
        "Nada para redefinir: todas as configurações já estão no padrão.",
        "Falha ao redefinir. Verifique as permissões de profile/settings.ini.",
        "Não foi possível gravar profile/settings.ini; suas alterações foram mantidas.",
        "Jogo do Switch (NSP, XCI)",
        "Todos os arquivos",
        "Atualização do Switch (NSP)",
        "Chaves (prod.keys)",
        "Personalizado (%d%%)",
        "Personalizado (%d FPS)",
        "Tela (%d FPS)",
        "(não conectado)",
        " Digite um número de 30 a 240 para um limite personalizado.",
        "Verificando configurações e espaço",
        "Ferramentas",
        "Verificando os arquivos do jogo",
        "Extraindo os dados do jogo",
        "Gerando C a partir do código do jogo",
        "Compilando o jogo",
        "Tradutor de shaders",
        "Instalando",
        "Baixando NVIDIA DLSS",
        "Verificando atualizações",
        "Baixando",
        "Descompactando",
        "Atualizando o launcher",
        "A verificação dos arquivos do jogo",
        "A extração",
        "O gerador",
        "A compilação",
        "não encontrado: %s",
        "%s respondeu HTTP %d",
        "%s não respondeu JSON",
        "versions/%s/game.json está ausente ou danificado; extraia a versão novamente",
        "não é possível mover %s para o lado (o jogo está em execução?)",
        "não é possível mover %s para %s",
        "não é possível gravar current.txt",
        "não é possível gravar o arquivo no disco",
        "sem espaço em disco para gravar o arquivo",
        "o servidor respondeu HTTP %d",
        "a conexão falhou",
        "não foi possível verificar o arquivo baixado",
        "não foi possível salvar o arquivo baixado",
        "não foi possível baixar o arquivo após %d tentativas (%s). Tente novamente.",
        "DLSS está no lugar. Escolha no jogo: Opções, Configurações do PC, Gráficos.",
        "versions/%s/toolchain.json está ausente ou danificado; extraia a versão novamente",
        "a versão %s não tem %s",
        "%s contém outra toolchain",
        "não é possível renomear %s",
        "memória insuficiente. %s precisa de cerca de 1,5 GB por processo e %.1f GB estão livres; feche outros programas e tente novamente (log: logs/task.log)",
        "sem espaço em disco na unidade do launcher: %.1f GB livres. Libere espaço e tente novamente",
        "o arquivo de chaves não é utilizável: %s",
        "falta uma chave de título (arquivo de chaves ou ticket): %s",
        "os arquivos do jogo não correspondem ao dump verificado desta versão (%s). Extraia-os novamente",
        "%s falhou (código de saída %lld): %s",
        "sem saída",
        "não é possível iniciar %s: %s",
        "a biblioteca C deste sistema é glibc %s, e as ferramentas de compilação e o jogo exigem 2.38 ou mais recente. Atualize o sistema e tente novamente",
        "o caminho da pasta do launcher tem %zu caracteres, e a instalação aceita no máximo %d, porque o Windows não abre arquivo com caminho maior que %d. Mova a pasta do launcher para um caminho mais curto, como C:\\CraftedRecomp, e tente novamente",
        "escolha primeiro o arquivo do jogo base (NSP ou XCI)",
        "escolha primeiro o arquivo de chaves",
        "o arquivo do jogo base não está lá: %s",
        "o arquivo de chaves não está lá: %s",
        "o arquivo de atualização não está lá: %s",
        "sem espaço em disco: a instalação precisa de cerca de %.0f GB livres na unidade do launcher e %.1f GB estão disponíveis",
        "memória insuficiente: a compilação precisa de pelo menos 2,5 GB de memória livre e %.1f GB estão livres. Feche outros programas e tente novamente",
        "não é possível gravar work/extract.toml",
        "versão do jogo não suportada: os arquivos de atualização são %s; apenas %s (v%ld) é suportada. Escolha a atualização %s",
        "Compilação do jogo não suportada: exefs/main tem um Build ID desconhecido. Apenas a versão 1.0.1 de Yoshi's Crafted World é suportada. Use os arquivos de atualização 1.0.1 e tente novamente.",
        "o arquivo do jogo base não contém Yoshi's Crafted World (título %s)",
        "nenhuma atualização de Yoshi's Crafted World entre seus arquivos; %s (v%ld) é necessária: escolha o arquivo dela como atualização, ou um jogo base com ela integrada",
        "não é possível sincronizar work/src: %s",
        "versions/%s/xlate/ não tem tradutor; extraia a versão novamente",
        "não é possível copiar %s (sem espaço em disco?)",
        "não é possível tornar %s executável",
        "não é possível gravar update.journal",
        "esta pasta não tem versions/%s: extraia aqui o arquivo completo da versão",
        "Instalado, sem DLSS: o download falhou. Pressione Jogar.",
        "Instalado. Pressione Jogar.",
        "a versão mais recente não tem tag",
        "A versão %s está disponível. Instale-a antes de jogar.",
        "Em dia (%s).",
        "não é possível listar %s: %s",
        "%s não contém arquivos do launcher",
        "a versão %s não tem release.json nem %s",
        "o release.json de %s não descreve %s",
        "%s não contém a versão %s",
        "não é possível colocar versions/%s no lugar",
        "Launcher atualizado para %s. Pressione Instalar para configurar o jogo.",
        "Atualizado para %s%s.",
        ", sem DLSS: o download falhou",
        "a versão %s está disponível: instale a atualização antes de jogar",
        "uma atualização está disponível: instale-a antes de jogar",
        "o jogo ainda não está instalado: pressione Instalar",
        "Não foi possível baixar o DLSS; o FSR o substitui.",
        "não é possível iniciar %s",
        "o jogo parou com código de saída %lld (0x%llx). Fim de game/logs/yoshi_game.log:\n%s",
        "Dispositivo gráfico perdido",
        "O driver gráfico parou de responder (VK_ERROR_DEVICE_LOST). Tente reduzir a resolução ou o preset gráfico, ou inicie com a Tela segura ativada. Os detalhes de diagnóstico foram gravados no log.",
        "(sem registro)",
        "Tela",
        "Gráficos",
        "Áudio",
        "Controles",
        "Geral",
        "Modo de janela",
        "Tamanho da janela",
        "Ajuste de imagem",
        "Proporção do jogo",
        "Limite de FPS",
        "VSync",
        "Largura da câmera",
        "Preset gráfico",
        "Upscaler",
        "Nitidez FSR",
        "Escala de renderização 3D",
        "Resolução dinâmica",
        "Filtragem anisotrópica",
        "Brilho",
        "Saturação",
        "Profundidade de campo",
        "Anti-aliasing",
        "Sombras",
        "Bloom",
        "Nitidez",
        "Vinheta",
        "Volume geral",
        "Áudio do jogo",
        "Música",
        "Vozes",
        "Efeitos",
        "Áudio dos vídeos",
        "Mudo em segundo plano",
        "Dispositivo de saída",
        "Controle",
        "Vibração",
        "Zona morta do analógico esquerdo",
        "Zona morta do analógico direito",
        "Inverter eixo X do analógico direito",
        "Inverter eixo Y do analógico direito",
        "Velocidade do analógico direito",
        "Câmera com mouse",
        "Sensibilidade do mouse",
        "Ícones de botões",
        "Modo console",
        "Idioma do texto",
        "Idioma da interface",
        "Executar em segundo plano",
        "Controle em segundo plano",
        "Sobreposição de FPS",
        "Sem limite",
        "Dock",
        "Portátil",
        "Inglês (EUA)",
        "Inglês (Reino Unido)",
        "Japonês",
        "Francês",
        "Francês (Canadá)",
        "Alemão",
        "Espanhol (América Latina)",
        "Italiano",
        "Holandês",
        "Russo",
        "Coreano",
        "Chinês (simplificado)",
        "Chinês (tradicional)",
        "Bilinear (jogo)",
        "0 (desligado)",
        "Nativo",
        "Completa",
        "Janela",
        "Sem bordas",
        "Tela cheia",
        "Rápido",
        "Ajustar",
        "Esticar",
        "Mudo",
        "Baixo",
        "Normal",
        "Forte",
        "Equilibrado",
        "Alto",
        "Ultra",
        "Jogo",
        "Genérico",
        "Definido por uma variável de ambiente, que tem prioridade sobre settings.ini.",
        "Sem bordas preenche o monitor. Escolha Janela ou Tela cheia para definir um tamanho.",
        "Ative Executar em segundo plano para controlar o jogo enquanto outra janela está em foco.",
        "A substituição de teste CRAFTED_RENDER_SCALE controla a cena.",
        "Ative primeiro Câmera com mouse.",
        "A saída de áudio está desligada (CRAFTED_AUDIO=0 no seu ambiente ou settings.ini).",
        "Não usado: o upscaler é bilinear.",
        "Não usado: o DLSS não aplica nitidez.",
        "Sem bordas: uma janela sobre todo o monitor. Tela cheia: o monitor é só do jogo, no tamanho da janela. F11 também alterna. Você confirma o novo modo em até 15 segundos. Tem efeito ao Aplicar.",
        "Janela usa este tamanho. Tela cheia escolhe o modo suportado mais próximo. Sem bordas usa a área de trabalho. Você confirma o novo tamanho em até 15 segundos. Tem efeito ao Aplicar.",
        "Ajustar: a imagem mantém a forma, com faixas pretas em uma janela de outra forma. Esticar: preenche a janela. Tem efeito ao Aplicar.",
        "A forma da visão 3D e da interface. Automático segue a forma da janela. Formatos mais largos mostram mais nas laterais; 16:10 mantém a altura e corta as laterais. Aplica-se na próxima vez que iniciar o jogo.",
        "Tela segue a taxa de atualização do monitor até 240 FPS. Sem limite remove o teto. Outros limites podem ser digitados em settings.ini ou no launcher. Acima de 60 FPS é experimental e pode causar falhas. Tem efeito ao Aplicar.",
        "Rápido: sem tearing nem espera, quadros extras são descartados. Sim: espera pelo monitor. Não: sem espera, pode rasgar. Tem efeito ao Aplicar.",
        "Alarga ou estreita a visão horizontal da câmera. 100% corresponde à visão 16:9; valores mais altos mostram mais nas laterais e os mais baixos menos. Tem efeito ao Aplicar.",
        "Define juntos a escala de renderização 3D, o upscaler, o anti-aliasing, a profundidade de campo, as sombras, o bloom e a resolução dinâmica. Mostra Personalizado depois que você altera uma dessas configurações. Tem efeito ao Aplicar.",
        "O FSR 1 aplica nitidez. O bilinear é mais suave. FSR 3.1 e DLSS são experimentais e podem deixar rastros. O DLSS exige uma GPU RTX e a biblioteca DLSS da NVIDIA. Se um deles falhar, o FSR 1 assume. Tem efeito ao Aplicar.",
        "Quanto o FSR aplica nitidez à cena 3D ampliada. 0 desliga sua etapa de nitidez. Tem efeito ao Aplicar.",
        "Experimental. Dimensiona cada lado da cena 3D em relação à resolução do jogo, de 50% a 200%. A resolução dinâmica usa isso como teto. O HUD mantém sua resolução. Tem efeito ao Aplicar.",
        "Não mantém a resolução 3D interna fixa durante o jogo e desliga a resolução dinâmica do motor. Sim segue o comportamento do Switch. Tem efeito ao Aplicar.",
        "Mantém texturas repetidas mais nítidas em ângulo. Níveis mais altos podem custar tempo de GPU. Jogo mantém a filtragem original. Não desliga a filtragem adicionada. Tem efeito ao Aplicar.",
        "Ajusta a imagem final. 100% mantém o brilho original. Tem efeito ao Aplicar.",
        "Ajusta a intensidade das cores. 0% é cinza, 100% mantém as cores originais. Tem efeito ao Aplicar.",
        "Não desliga a profundidade de campo para uma imagem mais nítida e melhor desempenho. Nativo mantém a escala de desfoque do Switch. Completa dimensiona o desfoque da profundidade de campo com a resolução. Tem efeito ao Aplicar.",
        "SMAA 1x suaviza as bordas com baixo custo. FXAA é mais barato e suave. Não desliga o anti-aliasing. Tem efeito ao Aplicar.",
        "Liga ou desliga as sombras dinâmicas da cena. Tem efeito ao Aplicar.",
        "Adiciona um brilho suave ao redor de luzes fortes e reflexos. Tem efeito ao Aplicar.",
        "Aplica nitidez à imagem final. Não mantém a imagem inalterada. Valores mais altos reforçam mais as bordas. Tem efeito ao Aplicar.",
        "Adiciona um escurecimento suave ao redor das bordas da imagem final. Não mantém toda a imagem com brilho total. Tem efeito ao Aplicar.",
        "Ajusta todo o áudio do jogo. Mudo é silêncio. O volume do sistema permanece igual. Tem efeito ao Aplicar.",
        "Nível geral do jogo após Música, Vozes e Efeitos. O volume geral também se aplica. Tem efeito ao Aplicar.",
        "Música roteada pelo barramento de música do jogo. As trilhas dos vídeos seguem Áudio dos vídeos. Tem efeito ao Aplicar.",
        "Diálogos dos personagens. Sons e chamados de criaturas misturados às ações seguem Efeitos. Tem efeito ao Aplicar.",
        "Ações, ambiente, chamados de criaturas e sons da interface. Tem efeito ao Aplicar.",
        "O fluxo de áudio separado dos vídeos. Os sons que o jogo reproduz sobre um vídeo mantêm o nível de áudio do jogo. Tem efeito ao Aplicar.",
        "Silencia o jogo enquanto outra janela está em foco. Ao voltar, seu volume é restaurado. Tem efeito ao Aplicar.",
        "Automático segue a saída do sistema. Um dispositivo numerado é usado se estiver presente, senão Automático. Aplica-se na próxima vez que iniciar o jogo.",
        "Automático mantém o controle atual. Um slot numerado muda para aquele controle conectado, ou outro se ele faltar. Tem efeito ao Aplicar.",
        "Intensidade da vibração do controle quando o jogo o faz vibrar. Não: nunca. Tem efeito ao Aplicar.",
        "Aumente este valor se o personagem se mover ao soltar o analógico. Valores mais baixos respondem a movimentos menores. Tem efeito ao Aplicar.",
        "Aumente este valor se a câmera se mover sozinha ao soltar o analógico. Tem efeito ao Aplicar.",
        "Inverte esquerda e direita para o analógico direito e suas teclas, incluindo menus. Tem efeito ao Aplicar.",
        "Inverte cima e baixo para o analógico direito e suas teclas, incluindo menus. Tem efeito ao Aplicar.",
        "Dimensiona o analógico direito físico após sua zona morta. Valores mais altos atingem mais rápido a velocidade máxima de giro. Tem efeito ao Aplicar.",
        "Segure o botão direito do mouse e mova-o para controlar o analógico direito. O jogo limita a velocidade de giro. Tem efeito ao Aplicar.",
        "Quanto o movimento do mouse gira a câmera enquanto o botão direito está pressionado. Tem efeito ao Aplicar.",
        "Escolhe os ícones de botões exibidos na tela. Automático segue o controle conectado; Switch mantém os ícones originais. Tem efeito ao Aplicar.",
        "Se o jogo roda como em um console no dock ou portátil. Aplica-se na próxima vez que iniciar o jogo.",
        "O idioma do texto do jogo. Automático: o idioma do sistema, ou Inglês (EUA) se o jogo não o tiver. Aplica-se na próxima vez que iniciar o jogo.",
        "O idioma dos menus e da sobreposição do CraftedRecomp. Automático segue o idioma do sistema, ou inglês se não for suportado. Tem efeito ao Aplicar.",
        "Sim mantém o jogo rodando quando você troca de janela. Não pausa o jogo e o carregamento até você voltar. Tem efeito ao Aplicar.",
        "Sim: o controle continua controlando o jogo enquanto outra janela está em foco, com Executar em segundo plano ativado. O teclado só funciona na janela do jogo. Tem efeito ao Aplicar.",
        "Mostra a taxa de quadros e o tempo de quadro do jogo no canto superior esquerdo, com média de meio segundo. Tem efeito ao Aplicar.",
        "Relatar um problema",
        "Cria um zip de diagnóstico em profile/reports/ com detalhes do sistema, configurações e registros. Arquivos do jogo, chaves e saves não são incluídos.",
        "Relatório de diagnóstico salvo: %s",
        "Não foi possível criar o relatório de diagnóstico. Verifique a pasta do perfil.",
        "Pré-compilando shaders",
        "Preparando pipelines",
        "Pré-compilando shaders %d/%d, ETA %ds",
        "Analisando shaders %d/%d",
        "Pular pré-compilação",
        "Pré-compilação de shaders ignorada. O jogo traduzirá shaders sob demanda.",
        "Cache de shaders pronto.",
        "Instalado e pronto para jogar. A pré-compilação de shaders foi ignorada; o jogo traduz shaders conforme necessário.",
        ", pré-compilação de shaders ignorada",
        "Entrada do jogador 2",
        "Controle",
        "Teclado",
        "Escolhe como o jogador 2 é controlado. Automático usa um segundo controle quando conectado, ou o teclado caso contrário. Controle usa apenas um segundo controle. Teclado usa o teclado. Não desliga a entrada do jogador 2. Tem efeito ao Aplicar.",
        "Vibração HD",
        "Usa a vibração HD do DualSense via USB ou Bluetooth quando disponível, com fallback para a vibração padrão do controle. Tem efeito ao Aplicar.",
        "Carregador de mods",
        "Carrega substituições opcionais de arquivos romfs de profile/mods/ em ordem alfabética. Desativado por padrão. Tem efeito após reiniciar.",
        "Espanhol",
        "Francês",
        "Alemão",
        "Italiano",
        "Português (BR)",
        "Estrela no GitHub",
        "O RecompLauncher mantém isto atualizado",
        "Gerenciado",
    };
    return (unsigned)k < UI_KEY_COUNT ? pt_br[k] : NULL;
}
// Picks es when lang is Spanish and es is non-empty, else en, else "": a missing translation falls back to English.
static inline const char *ui_pick(int lang, const char *en, const char *es) {
    if (lang == UI_LANG_ES && es && *es) return es;
    return en && *en ? en : "";
}

// The text of key k in lang, or NULL when k is out of range.
static inline const char *ui_lang_text(int lang, UiKey k) {
    switch (lang) {
    case UI_LANG_ES: return ui_es_text(k);
    case UI_LANG_FR: return ui_fr_text(k);
    case UI_LANG_DE: return ui_de_text(k);
    case UI_LANG_IT: return ui_it_text(k);
    case UI_LANG_PT_BR: return ui_pt_br_text(k);
    default: return ui_en_text(k);
    }
}

static inline const char *ui_lookup(int lang, UiKey k) {
    const char *s = ui_lang_text(lang, k);
    if (s && *s) return s;
    const char *en = ui_en_text(k);
    return en && *en ? en : "";
}

static inline const char *ui_text(UiKey k) {
    return ui_lookup(g_ui_lang, k);
}

// Translates an English literal from the settings table (or another caller) into the active launcher language.
// Unknown text is returned unchanged, so English-only values such as numbers and model names stay as they are.
static inline const char *ui_label(const char *en) {
    if (!en || !*en) return "";
    if (g_ui_lang == UI_LANG_EN) return en;
    for (int i = 0; i < UI_KEY_COUNT; i++) {
        const char *e = ui_en_text((UiKey)i);
        if (e && !strcmp(e, en)) return ui_lookup(g_ui_lang, (UiKey)i);
    }
    return en;
}

static inline int ui_is_spanish(void) { return g_ui_lang == UI_LANG_ES; }

// What follows the "%s" in UI_APPLY_CHANGES and UI_LEAVE_MODAL_TEXT for the active language and count n: an English,
// Spanish or French plural s, German en, the Italian endings (modifica/modifiche, impostazione/impostazioni) or the
// Portuguese endings (modificação/modificações, configuração/configurações).
static inline const char *ui_count_suffix(UiKey k, int n) {
    switch (g_ui_lang) {
    case UI_LANG_ES:
    case UI_LANG_FR: return n == 1 ? "" : "s";
    case UI_LANG_DE: return n == 1 ? "" : "en";
    case UI_LANG_IT: return k == UI_LEAVE_MODAL_TEXT ? (n == 1 ? "e" : "i") : (n == 1 ? "a" : "he");
    case UI_LANG_PT_BR: return n == 1 ? "ão" : "ões";
    default: return n == 1 ? "" : "s";
    }
}

// Case-insensitive whole-string equality and language tags ("es", "es-419", "es_MX", any case).
static inline int ui_ci_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    for (; *a && *b; a++, b++) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

// 1 when tag is a language tag for the two-letter code ("es", "es-419", "es_MX", any case).
static inline int ui_tag_matches(const char *tag, char c0, char c1) {
    if (!tag) return 0;
    char a = tag[0], b = tag[1];
    if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
    if (b >= 'A' && b <= 'Z') b = (char)(b + ('a' - 'A'));
    return a == c0 && b == c1 && (tag[2] == 0 || tag[2] == '-' || tag[2] == '_');
}

static inline int ui_is_spanish_tag(const char *tag) { return ui_tag_matches(tag, 'e', 's'); }
static inline int ui_is_english_tag(const char *tag) { return ui_tag_matches(tag, 'e', 'n'); }

// A CRAFTED_UI_LANG value or language tag normalized to its language, or -1 for auto, empty or unknown.
static inline int ui_lang_from_value(const char *v) {
    if (!v || !*v) return -1;
    while (*v == ' ' || *v == '\t') v++;
    size_t n = strlen(v);
    while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    if (!n || n >= 32) return -1;
    char s[32];
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c == '_') c = '-';
        s[i] = (char)c;
    }
    s[n] = 0;
    if (ui_tag_matches(s, 'e', 'n') || !strcmp(s, "english") || !strcmp(s, "eng")) return UI_LANG_EN;
    if (ui_tag_matches(s, 'e', 's') || !strcmp(s, "spanish") || !strcmp(s, "espanol") || !strcmp(s, "español") ||
        !strcmp(s, "castellano") || !strcmp(s, "esp"))
        return UI_LANG_ES;
    if (ui_tag_matches(s, 'f', 'r') || !strcmp(s, "french") || !strcmp(s, "francais") || !strcmp(s, "français") ||
        !strcmp(s, "fra") || !strcmp(s, "fre"))
        return UI_LANG_FR;
    if (ui_tag_matches(s, 'd', 'e') || !strcmp(s, "german") || !strcmp(s, "deutsch") || !strcmp(s, "deu") ||
        !strcmp(s, "ger"))
        return UI_LANG_DE;
    if (ui_tag_matches(s, 'i', 't') || !strcmp(s, "italian") || !strcmp(s, "italiano") || !strcmp(s, "ita"))
        return UI_LANG_IT;
    if (ui_tag_matches(s, 'p', 't') || !strcmp(s, "portuguese") || !strcmp(s, "portugues") ||
        !strcmp(s, "português") || !strcmp(s, "por") || !strcmp(s, "brazilian"))
        return UI_LANG_PT_BR;
    return -1;
}

// The pure language rule: an explicit CRAFTED_UI_LANG naming a language wins; otherwise an explicit CRAFTED_LANG maps
// es, fr, de, it and pt tags to their language and every other explicit language to English; auto follows the Windows
// UI language id (LANG_SPANISH, LANG_FRENCH, LANG_GERMAN, LANG_ITALIAN, LANG_PORTUGUESE, else English).
static inline int ui_lang_resolve(const char *ui_lang, const char *game_lang, unsigned short win_langid) {
    if (ui_lang && *ui_lang && !ui_ci_eq(ui_lang, "auto")) {
        int l = ui_lang_from_value(ui_lang);
        if (l >= 0) return l;
    }
    if (game_lang && *game_lang && !ui_ci_eq(game_lang, "auto")) {
        int l = ui_lang_from_value(game_lang);
        return l >= 0 ? l : UI_LANG_EN;
    }
    switch (win_langid & 0x3ffu) {
    case UI_LANGID_SPANISH: return UI_LANG_ES;
    case UI_LANGID_FRENCH: return UI_LANG_FR;
    case UI_LANGID_GERMAN: return UI_LANG_DE;
    case UI_LANGID_ITALIAN: return UI_LANG_IT;
    case UI_LANGID_PORTUGUESE: return UI_LANG_PT_BR;
    default: return UI_LANG_EN;
    }
}

// The Windows UI language as a LANGID; on other systems 0 (English).
static inline unsigned short ui_system_langid(void) {
#ifdef _WIN32
    return GetUserDefaultUILanguage();
#else
    return 0;
#endif
}

static inline unsigned short ui_current_langid(void) {
    return g_ui_test_langid ? g_ui_test_langid : ui_system_langid();
}

// Applies the settings values (CRAFTED_UI_LANG, CRAFTED_LANG) to the active launcher language.
static inline void ui_apply_languages(const char *ui_lang, const char *game_lang) {
    g_ui_lang = ui_lang_resolve(ui_lang, game_lang, ui_current_langid());
}

static inline void ui_apply_language(const char *game_lang) {
    ui_apply_languages("auto", game_lang);
}

// Canonical values for the settings rows, accepting the tags and plain names players write in settings.ini.
// ui_lang_value returns the CRAFTED_UI_LANG choice (auto, en, es, fr, de, it, pt-br); game_lang_value returns the
// CRAFTED_LANG choice of settings_schema.c (auto, en-US, en-GB, ja, fr, fr-CA, de, es, es-419, it, nl, ru, ko, zh-Hans,
// zh-Hant).
static inline const char *ui_lang_value(const char *v) {
    switch (ui_lang_from_value(v)) {
    case UI_LANG_EN: return "en";
    case UI_LANG_ES: return "es";
    case UI_LANG_FR: return "fr";
    case UI_LANG_DE: return "de";
    case UI_LANG_IT: return "it";
    case UI_LANG_PT_BR: return "pt-br";
    default: return "auto";
    }
}

static inline const char *ui_game_lang_value(const char *v) {
    if (!v || !*v) return "auto";
    while (*v == ' ' || *v == '\t') v++;
    size_t n = strlen(v);
    while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    if (!n) return "auto";
    char s[40];
    if (n >= sizeof s) return "en-US";
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c == '_') c = '-';
        s[i] = (char)c;
    }
    s[n] = 0;
    if (!strcmp(s, "auto") || !strcmp(s, "system") || !strcmp(s, "default")) return "auto";
    if (!strcmp(s, "zh") || !strcmp(s, "zh-cn") || !strcmp(s, "zh-sg") || !strcmp(s, "zh-hans")) return "zh-Hans";
    if (!strcmp(s, "zh-tw") || !strcmp(s, "zh-hk") || !strcmp(s, "zh-mo") || !strcmp(s, "zh-hant") ||
        !strcmp(s, "zh-cht"))
        return "zh-Hant";
    if (!strncmp(s, "zh-", 3))
        return strstr(s, "hant") || strstr(s, "-tw") || strstr(s, "-hk") || strstr(s, "-mo") ? "zh-Hant" : "zh-Hans";
    if (!strcmp(s, "ja") || !strncmp(s, "ja-", 3) || !strcmp(s, "jp") || !strcmp(s, "japanese")) return "ja";
    if (!strcmp(s, "fr-ca") || !strncmp(s, "fr-ca-", 6)) return "fr-CA";
    if (!strcmp(s, "fr") || !strncmp(s, "fr-", 3) || !strcmp(s, "french")) return "fr";
    if (!strcmp(s, "de") || !strncmp(s, "de-", 3) || !strcmp(s, "german")) return "de";
    if (!strcmp(s, "it") || !strncmp(s, "it-", 3) || !strcmp(s, "italian")) return "it";
    if (!strcmp(s, "nl") || !strncmp(s, "nl-", 3) || !strcmp(s, "dutch")) return "nl";
    if (!strcmp(s, "ru") || !strncmp(s, "ru-", 3) || !strcmp(s, "russian")) return "ru";
    if (!strcmp(s, "ko") || !strncmp(s, "ko-", 3) || !strcmp(s, "korean")) return "ko";
    if (!strcmp(s, "es") || !strcmp(s, "es-es") || !strcmp(s, "spanish") || !strcmp(s, "espanol") ||
        !strcmp(s, "español") || !strcmp(s, "castellano") || !strcmp(s, "esp"))
        return "es";
    if (!strncmp(s, "es-", 3)) {
        static const char *const latam[] = {"419", "mx", "ar", "bo", "cl", "co", "cr", "cu", "do", "ec",
                                            "gt",  "hn", "ni", "pa", "pe", "pr", "py", "sv", "uy", "ve", "us"};
        for (unsigned i = 0; i < sizeof latam / sizeof *latam; i++)
            if (!strcmp(s + 3, latam[i])) return "es-419";
        return "es";
    }
    if (!strcmp(s, "en-gb") || !strncmp(s, "en-gb-", 6)) return "en-GB";
    if (!strcmp(s, "en") || !strncmp(s, "en-", 3) || !strcmp(s, "english") || !strcmp(s, "eng")) return "en-US";
    return "en-US";
}
