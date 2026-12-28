// The CraftedRecomp launcher's interface strings in English (en) and Spanish (es), in UTF-8 for the
// TrueType text renderer (installer/src/draw.c decodes UTF-8; Windows message boxes receive UTF-8 through SDL).
// Every key has a non-empty English and Spanish string; ui_lookup falls back to English when a Spanish entry is
// missing or empty, and ui_label falls back to the English text passed in when no entry matches it. The table is
// header-only so the launcher build and tests/launcher/prefs_test.c both pick it up without another source file.
//
// Language selection reads CRAFTED_UI_LANG when it is an explicit en or es, then CRAFTED_LANG (es and es-419 or any
// other es tag show Spanish, en and every other explicit game language show English), and with both set to auto it
// asks Windows for the user's UI language with GetUserDefaultUILanguage (LANG_SPANISH shows Spanish, anything else
// English). The values come from the environment first and settings.ini second, like the game's cfg_value.
#pragma once
#include <stddef.h>
#include <string.h>

#ifdef _WIN32
// Declared here instead of including windows.h in every launcher source; the signature is the Win32 one.
__declspec(dllimport) unsigned short __stdcall GetUserDefaultUILanguage(void);
#endif

enum { UI_LANG_EN = 0, UI_LANG_ES = 1 };
#define UI_LANGID_SPANISH 0x0au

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
        "the launcher's folder path is %zu characters long, and the install takes at most %d, because Windows opens no file whose path is longer than %d. Move the launcher's folder to a shorter path, such as C:\\CraftedRecomp, and try again",
        "choose your base game file (NSP or XCI) first",
        "choose your keys file first",
        "the base game file is not there: %s",
        "the keys file is not there: %s",
        "the update file is not there: %s",
        "out of disk space: the install needs about %.0f GB free on the launcher's drive and %.1f GB are",
        "out of memory: building needs at least 2.5 GB of free memory and %.1f GB are free. Close other programs and try again",
        "cannot write work/extract.toml",
        "unsupported game version: the update files are %s; only %s (v%ld) is supported. Choose the %s update",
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
        "the game stopped with exit code %lld (0x%llx). The end of game/logs/yoshi_game.log:\n%s",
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
        "The language of the CraftedRecomp menus and overlay. Auto uses Spanish when the system is in Spanish and English otherwise. Takes effect on Apply.",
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
        "la ruta de la carpeta del lanzador tiene %zu caracteres y la instalación admite como máximo %d, porque Windows no abre ningún archivo con una ruta de más de %d caracteres. Mueve la carpeta del lanzador a una ruta más corta, como C:\\CraftedRecomp, e inténtalo de nuevo",
        "elige primero tu archivo de juego base (NSP o XCI)",
        "elige primero tu archivo de claves",
        "el archivo de juego base no está ahí: %s",
        "el archivo de claves no está ahí: %s",
        "el archivo de actualización no está ahí: %s",
        "No hay espacio en disco: la instalación necesita unos %.0f GB libres en la unidad del lanzador y hay %.1f GB",
        "Sin memoria: la compilación necesita al menos 2.5 GB de memoria libre y hay %.1f GB libres. Cierra otros programas e inténtalo de nuevo",
        "no se puede escribir work/extract.toml",
        "versión del juego no compatible: los archivos de actualización son %s; solo se admite %s (v%ld). Elige la actualización %s",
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
        "el juego se detuvo con código de salida %lld (0x%llx). Final de game/logs/yoshi_game.log:\n%s",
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
        "El idioma de los menús y la superposición de CraftedRecomp. Automático usa español si el sistema está en español y inglés en caso contrario. Se aplica con Aplicar.",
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
    };
    return (unsigned)k < UI_KEY_COUNT ? es[k] : NULL;
}

// Picks es when lang is Spanish and es is non-empty, else en, else "": a missing translation falls back to English.
static inline const char *ui_pick(int lang, const char *en, const char *es) {
    if (lang == UI_LANG_ES && es && *es) return es;
    return en && *en ? en : "";
}

static inline const char *ui_lookup(int lang, UiKey k) {
    return ui_pick(lang, ui_en_text(k), ui_es_text(k));
}

static inline const char *ui_text(UiKey k) {
    return ui_lookup(g_ui_lang, k);
}

// Translates an English literal from the settings table (or another caller) into the active launcher language.
// Unknown text is returned unchanged, so English-only values such as numbers and model names stay as they are.
static inline const char *ui_label(const char *en) {
    if (!en || !*en) return "";
    if (g_ui_lang != UI_LANG_ES) return en;
    for (int i = 0; i < UI_KEY_COUNT; i++) {
        const char *e = ui_en_text((UiKey)i);
        if (e && !strcmp(e, en)) return ui_pick(UI_LANG_ES, e, ui_es_text((UiKey)i));
    }
    return en;
}

static inline int ui_is_spanish(void) { return g_ui_lang == UI_LANG_ES; }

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

static inline int ui_is_spanish_tag(const char *tag) {
    if (!tag) return 0;
    return (tag[0] == 'e' || tag[0] == 'E') && (tag[1] == 's' || tag[1] == 'S') &&
           (tag[2] == 0 || tag[2] == '-' || tag[2] == '_');
}

static inline int ui_is_english_tag(const char *tag) {
    if (!tag) return 0;
    return (tag[0] == 'e' || tag[0] == 'E') && (tag[1] == 'n' || tag[1] == 'N') &&
           (tag[2] == 0 || tag[2] == '-' || tag[2] == '_');
}

// The pure language rule: an explicit CRAFTED_UI_LANG en/es wins; otherwise an explicit CRAFTED_LANG shows Spanish
// for es tags and English for every other language; auto follows the Windows UI language id (LANG_SPANISH).
static inline int ui_is_spanish_value(const char *v) {
    return ui_is_spanish_tag(v) || ui_ci_eq(v, "spanish") || ui_ci_eq(v, "espanol") || ui_ci_eq(v, "español") ||
           ui_ci_eq(v, "castellano") || ui_ci_eq(v, "esp");
}

static inline int ui_is_english_value(const char *v) {
    return ui_is_english_tag(v) || ui_ci_eq(v, "english") || ui_ci_eq(v, "eng");
}

static inline int ui_lang_resolve(const char *ui_lang, const char *game_lang, unsigned short win_langid) {
    if (ui_lang && *ui_lang && !ui_ci_eq(ui_lang, "auto")) {
        if (ui_is_spanish_value(ui_lang)) return UI_LANG_ES;
        if (ui_is_english_value(ui_lang)) return UI_LANG_EN;
    }
    if (game_lang && *game_lang && !ui_ci_eq(game_lang, "auto"))
        return ui_is_spanish_value(game_lang) ? UI_LANG_ES : UI_LANG_EN;
    return (win_langid & 0x3ffu) == UI_LANGID_SPANISH ? UI_LANG_ES : UI_LANG_EN;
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
// ui_lang_value returns the CRAFTED_UI_LANG choice (auto, en, es); game_lang_value returns the CRAFTED_LANG choice
// of settings_schema.c (auto, en-US, en-GB, ja, fr, fr-CA, de, es, es-419, it, nl, ru, ko, zh-Hans, zh-Hant).
static inline const char *ui_lang_value(const char *v) {
    if (!v || !*v) return "auto";
    while (*v == ' ' || *v == '\t') v++;
    size_t n = strlen(v);
    while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    if (!n) return "auto";
    char s[32];
    if (n >= sizeof s) return "auto";
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c == '_') c = '-';
        s[i] = (char)c;
    }
    s[n] = 0;
    if (!strcmp(s, "auto") || !strcmp(s, "system") || !strcmp(s, "default")) return "auto";
    if (ui_is_spanish_tag(s) || !strcmp(s, "spanish") || !strcmp(s, "espanol") || !strcmp(s, "español") ||
        !strcmp(s, "castellano") || !strcmp(s, "esp"))
        return "es";
    if (ui_is_english_tag(s) || !strcmp(s, "english") || !strcmp(s, "eng")) return "en";
    return "auto";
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
