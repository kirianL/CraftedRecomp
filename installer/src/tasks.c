// Install, update and play (docs/architecture.md, Launcher). Every task runs on a worker thread and reports through
// g_status; the window only draws it.
//
// Install: check the settings, the free disk and memory; make sure the toolchain is there; sync work/src/ from
// versions/<version>/; run tools/extract.py (ExeFS first, to check the game version, then the RomFS), recomp/gen.py and
// tools/build_game.py; put the release's prebuilt translator beside the game; stage the new files and commit them
// through update.journal. Update: the newest GitHub release, its release.json, the launcher zip checked against it,
// unpacked into versions/<new>/; then the install's steps from that version, with the new launcher in the journal.
#include "launcher.h"
#include "locale.h"
#include "../../runtime/game_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>
#else
#include <dirent.h>
#include <gnu/libc-version.h>
#include <signal.h>
#include <unistd.h>
#endif

Status g_status;
char g_dir[PATH_CAP];
Settings g_settings;
char g_settings_path[PATH_CAP];
char g_version[64];
const char *g_game_args[32];

static FILE *g_launcher_log, *g_task_log;   // opened shared, so they can be read while the launcher runs
static SDL_Thread *g_thread;

// Shader precompilation can be skipped from the window at any time. The worker polls g_precompile_skip in run_cmd
// and ends the helper process tree; the checkpoint it already wrote stays for the next run's --resume.
static SDL_AtomicInt g_precompile_running, g_precompile_skip;
#ifdef _WIN32
static DWORD g_child_pid;
#else
static pid_t g_child_pid;
#endif

int tasks_precompile_active(void) { return SDL_GetAtomicInt(&g_precompile_running) != 0; }

void tasks_skip_precompile(void) {
    if (SDL_GetAtomicInt(&g_precompile_running)) SDL_SetAtomicInt(&g_precompile_skip, 1);
}

#ifdef _WIN32
// Finds the direct child started by plat_run_piped (the toolchain's python.exe).
static DWORD find_piped_child(void) {
    DWORD me = GetCurrentProcessId(), found = 0, fallback = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W e;
    e.dwSize = sizeof e;
    if (Process32FirstW(snap, &e)) {
        do {
            if (e.th32ParentProcessID != me || e.th32ProcessID == me) continue;
            if (!_wcsicmp(e.szExeFile, L"python.exe") || !_wcsicmp(e.szExeFile, L"python3.exe")) {
                found = e.th32ProcessID;
                break;
            }
            if (!fallback) fallback = e.th32ProcessID;
        } while (Process32NextW(snap, &e));
    }
    CloseHandle(snap);
    return found ? found : fallback;
}

// Ends the helper and anything it started (the translator server), children first.
static void kill_child_tree(void) {
    DWORD root = g_child_pid;
    g_child_pid = 0;
    if (!root) return;
    DWORD pids[256];
    int n = 0;
    pids[n++] = root;
    for (int pass = 0; pass < 8; pass++) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) break;
        PROCESSENTRY32W e;
        e.dwSize = sizeof e;
        int added = 0;
        if (Process32FirstW(snap, &e)) {
            do {
                if (e.th32ProcessID == 0 || e.th32ProcessID == GetCurrentProcessId()) continue;
                int parent_in = 0, already = 0;
                for (int i = 0; i < n; i++) {
                    if (pids[i] == e.th32ParentProcessID) parent_in = 1;
                    if (pids[i] == e.th32ProcessID) already = 1;
                }
                if (parent_in && !already && n < 256) {
                    pids[n++] = e.th32ProcessID;
                    added = 1;
                }
            } while (Process32NextW(snap, &e));
        }
        CloseHandle(snap);
        if (!added) break;
    }
    for (int i = n - 1; i >= 0; i--) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pids[i]);
        if (!h) continue;
        TerminateProcess(h, 1);
        WaitForSingleObject(h, 500);
        CloseHandle(h);
    }
}
#else
// Finds the direct child started by plat_run_piped through /proc (the toolchain's python).
static pid_t find_piped_child(void) {
    pid_t me = getpid(), found = 0;
    DIR *d = opendir("/proc");
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        char *end;
        long pid = strtol(de->d_name, &end, 10);
        if (*de->d_name == 0 || *end != 0 || pid <= 0 || pid == (long)me) continue;
        char path[64];
        snprintf(path, sizeof path, "/proc/%ld/stat", pid);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char buf[512];
        size_t got = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[got] = 0;
        char *rp = strrchr(buf, ')');
        if (!rp) continue;
        char state = 0;
        long ppid = 0;
        if (sscanf(rp + 2, "%c %ld", &state, &ppid) == 2 && ppid == (long)me) {
            (void)state;
            found = (pid_t)pid;
            break;
        }
    }
    closedir(d);
    return found;
}

static void collect_tree(pid_t root, pid_t *out, int *count, int cap) {
    if (!root || *count >= cap) return;
    out[(*count)++] = root;
    DIR *d = opendir("/proc");
    if (!d) return;
    struct {
        pid_t pid, ppid;
    } list[1024];
    int nl = 0;
    struct dirent *de;
    while ((de = readdir(d)) && nl < 1024) {
        char *end;
        long pid = strtol(de->d_name, &end, 10);
        if (*de->d_name == 0 || *end != 0 || pid <= 0) continue;
        char path[64];
        snprintf(path, sizeof path, "/proc/%ld/stat", pid);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char buf[512];
        size_t got = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[got] = 0;
        char *rp = strrchr(buf, ')');
        long ppid = 0;
        char state = 0;
        if (rp && sscanf(rp + 2, "%c %ld", &state, &ppid) == 2) {
            (void)state;
            list[nl].pid = (pid_t)pid;
            list[nl].ppid = (pid_t)ppid;
            nl++;
        }
    }
    closedir(d);
    for (int i = 0; i < nl; i++) {
        if (list[i].ppid != root) continue;
        int seen = 0;
        for (int k = 0; k < *count; k++)
            if (out[k] == list[i].pid) seen = 1;
        if (!seen) collect_tree(list[i].pid, out, count, cap);
    }
}

static void signal_child_tree(int sig) {
    pid_t root = g_child_pid;
    if (!root) return;
    kill(-root, sig);   // plat_run_piped puts the child in its own process group
    pid_t pids[128];
    int n = 0;
    collect_tree(root, pids, &n, 128);
    for (int i = n - 1; i >= 0; i--) kill(pids[i], sig);
}

// Ends the helper and anything it started, first politely and then for good. The checkpoint already on disk stays.
static void kill_child_tree(void) {
    if (!g_child_pid) return;
    signal_child_tree(SIGTERM);
    SDL_Delay(150);
    signal_child_tree(SIGKILL);
    g_child_pid = 0;
}
#endif

#define GIB (1024.0 * 1024.0 * 1024.0)

// ---- paths and logs

// g_dir + "/" + rel, in one of a few rotating buffers. The buffers are per thread: the window thread calls P every
// frame (tasks_installed), and with shared buffers it overwrote paths a task was still using. In 0.1.0 that turned
// the src and dst of a slow sync_tree into game/yoshi_game.exe and failed the update with "Failed to enumerate
// directory: The directory name is invalid".
static const char *P(const char *fmt, ...) {
    static _Thread_local char bufs[12][PATH_CAP];
    static _Thread_local int next;
    char rel[PATH_CAP];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(rel, sizeof rel, fmt, ap);
    va_end(ap);
    char *out = bufs[next++ % 12];
    path_join(out, PATH_CAP, g_dir, rel);
    return out;
}

static void log_to(FILE *f, const char *line) {
    if (!f) return;
    fputs(line, f);
    fputc('\n', f);
    fflush(f);
}

void launcher_log(const char *fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (!g_launcher_log) {
        mkdirs(P("logs"));
        // When the old log cannot be moved (another launcher still has it open), append to it instead of truncating
        // it: it may hold the only record of an update that launcher ran.
        int kept = file_exists(P("logs/launcher.log")) && plat_rename(P("logs/launcher.log"), P("logs/launcher.1.log"));
        g_launcher_log = plat_fopen_shared(P("logs/launcher.log"), kept ? "a" : "w");
        if (kept) log_to(g_launcher_log, "---- launcher.log could not be moved to launcher.1.log: appending");
    }
    log_to(g_launcher_log, line);
}

static void push_line(const char *line) {
    SDL_LockMutex(g_status.mu);
    int i = (g_status.line_head + g_status.line_count) % LOG_LINES;
    if (g_status.line_count == LOG_LINES) g_status.line_head = (g_status.line_head + 1) % LOG_LINES;
    else g_status.line_count++;
    str_copy(g_status.lines[i], sizeof g_status.lines[i], line);
    SDL_UnlockMutex(g_status.mu);
}

void ui_log(const char *fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    push_line(line);
    log_to(g_task_log, line);
    launcher_log("%s", line);
}

// ---- RecompLauncher integration state

enum { FK_NONE = 0, FK_GAME = 1, FK_UPDATE = 2, FK_KEYS = 3 };
static int g_prepare_mode;
static int g_fail_kind;
static char g_fail_reason[1024];
static float g_prepare_last_p = -1.0f;
static int g_prepare_last_step = -1;
static char g_cli_game[PATH_CAP];
static char g_cli_updates[MAX_UPDATES][PATH_CAP];
static int g_cli_update_count;
static char g_cli_keys[PATH_CAP];
static int g_cli_has_game, g_cli_has_keys, g_cli_has_updates;

int is_recomp_launcher(void) {
    const char *v = SDL_getenv("RECOMPLAUNCHER");
    if (!v || !*v) return 0;
    if (!strcmp(v, "0") || !SDL_strcasecmp(v, "false") || !SDL_strcasecmp(v, "off") || !SDL_strcasecmp(v, "no"))
        return 0;
    return 1;
}

int input_needs_keys(const char *path) {
    if (!path || !*path) return 0;
    if (dir_exists(path)) return 0;
    size_t n = strlen(path);
    if (n >= 4 && SDL_strcasecmp(path + n - 4, ".nup") == 0) return 0;
    return 1;
}

void prepare_set_overrides(const char *game, const char *const *updates, int update_count, const char *keys) {
    g_cli_has_game = g_cli_has_keys = g_cli_has_updates = 0;
    g_cli_game[0] = g_cli_keys[0] = 0;
    g_cli_update_count = 0;
    if (game && *game) {
        str_copy(g_cli_game, sizeof g_cli_game, game);
        g_cli_has_game = 1;
    }
    if (updates && update_count > 0) {
        g_cli_has_updates = 1;
        for (int i = 0; i < update_count && i < MAX_UPDATES; i++) {
            if (updates[i] && updates[i][0])
                str_copy(g_cli_updates[g_cli_update_count++], PATH_CAP, updates[i]);
        }
    }
    if (keys && *keys) {
        str_copy(g_cli_keys, sizeof g_cli_keys, keys);
        g_cli_has_keys = 1;
    }
}

static void prepare_write_line(const char *line) {
    char buf[2200];
    int n = snprintf(buf, sizeof buf, "%s\n", line);
    if (n > 0) plat_write_stdout(buf, (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1);
}

static void prepare_progress(float p, const char *text) {
    if (!g_prepare_mode) return;
    if (p < 0.0f) p = 0.0f;
    if (p > 1.0f) p = 1.0f;
    if (p < g_prepare_last_p) p = g_prepare_last_p;
    int step_now = g_status.step_i;
    if (g_prepare_last_p >= 0.0f && p < 1.0f && step_now == g_prepare_last_step && (p - g_prepare_last_p) < 0.005f)
        return;
    g_prepare_last_p = p;
    g_prepare_last_step = step_now;
    char line[320];
    if (p >= 1.0f) snprintf(line, sizeof line, "progress 1 %s", text ? text : "Done");
    else snprintf(line, sizeof line, "progress %.3f %s", p, text ? text : "Working");
    prepare_write_line(line);
}

static void prepare_step_progress(int i, int n, float frac, const char *text) {
    if (!g_prepare_mode || n <= 0) return;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    float p = 0.02f + 0.96f * (((float)(i - 1) + frac) / (float)n);
    if (p > 0.98f) p = 0.98f;
    prepare_progress(p, text);
}

static void step(int i, int n, const char *name) {
    SDL_LockMutex(g_status.mu);
    g_status.step_i = i;
    g_status.step_n = n;
    str_copy(g_status.step, sizeof g_status.step, name);
    g_status.frac = -1;
    SDL_UnlockMutex(g_status.mu);
    ui_log("== %s", name);
    prepare_step_progress(i, n, 0.0f, name);
}

static void set_frac(float f) {
    float c = f < 0 ? 0 : f > 1 ? 1 : f;
    SDL_LockMutex(g_status.mu);
    g_status.frac = c;
    int si = g_status.step_i, sn = g_status.step_n;
    char stext[160];
    str_copy(stext, sizeof stext, g_status.step);
    SDL_UnlockMutex(g_status.mu);
    if (g_prepare_mode && sn > 0 && si >= 1) prepare_step_progress(si, sn, c, stext);
}

static int fail(const char *fmt, ...) {
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SDL_LockMutex(g_status.mu);
    if (!g_status.failed) {
        g_status.failed = 1;
        str_copy(g_fail_reason, sizeof g_fail_reason, msg);
        snprintf(g_status.error, sizeof g_status.error, "%s: %s", g_status.step[0] ? g_status.step : ui_text(UI_LAUNCHER), msg);
    }
    SDL_UnlockMutex(g_status.mu);
    ui_log("error: %s", msg);
    return -1;
}

static int fail_kind(int kind, const char *en_reason, const char *fmt, ...) {
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (g_fail_kind == FK_NONE) g_fail_kind = kind;
    if (g_prepare_mode && en_reason && *en_reason) {
        SDL_LockMutex(g_status.mu);
        if (!g_status.failed) {
            g_status.failed = 1;
            str_copy(g_fail_reason, sizeof g_fail_reason, en_reason);
            snprintf(g_status.error, sizeof g_status.error, "%s: %s",
                     g_status.step[0] ? g_status.step : "Setup", en_reason);
        }
        SDL_UnlockMutex(g_status.mu);
        ui_log("error: %s", en_reason);
        return -1;
    }
    return fail("%s", msg);
}

// CRAFTED_LAUNCHER_KILL=<point> (debug): end the process at once at that point, as a kill would. Points: step:<name>
// at the start of a step, journal:<n> after the nth move of a journal.
static void kill_point(const char *point) {
    const char *want = SDL_getenv("CRAFTED_LAUNCHER_KILL");
    if (want && !strcmp(want, point)) {
        launcher_log("CRAFTED_LAUNCHER_KILL=%s: ending the process here", point);
        _Exit(99);
    }
}

// ---- small files

typedef struct {
    char base_id[20], update_id[20], display[32];
    long version;
    double romfs_bytes;
} Game;

static int read_game(const char *ver, Game *g) {
    char *text = read_file(P("versions/%s/game.json", ver), NULL);
    Json *j = text ? json_parse(text) : NULL;
    free(text);
    memset(g, 0, sizeof *g);
    const char *b = json_str(j, "base_id"), *u = json_str(j, "update_id"), *d = json_str(j, "display");
    Json *v = json_get(j, "version"), *r = json_get(j, "romfs_bytes");
    if (!b || !u || !d || !v) {
        json_free(j);
        return fail(ui_text(UI_ERR_GAME_JSON), ver);
    }
    str_copy(g->base_id, sizeof g->base_id, b);
    str_copy(g->update_id, sizeof g->update_id, u);
    str_copy(g->display, sizeof g->display, d);
    g->version = (long)v->num;
    g->romfs_bytes = r ? r->num : 11.0 * GIB;
    json_free(j);
    return 0;
}

static void read_current(char *cur, size_t cap, char *prev, size_t pcap) {
    cur[0] = 0;
    if (prev) prev[0] = 0;
    char *text = read_file(P("current.txt"), NULL);
    if (!text) return;
    char *nl = strchr(text, '\n');
    if (nl) *nl = 0;
    str_copy(cur, cap, text);
    if (prev && nl) {
        char *p = nl + 1, *e = strchr(p, '\n');
        if (e) *e = 0;
        str_copy(prev, pcap, p);
    }
    for (char *c = cur; *c; c++)
        if (*c == '\r') *c = 0;
    if (prev)
        for (char *c = prev; *c; c++)
            if (*c == '\r') *c = 0;
    free(text);
}

static int write_current(const char *cur, const char *prev) {
    char text[160];
    int n = snprintf(text, sizeof text, "%s\n%s\n", cur, prev ? prev : "");
    return write_file_atomic(P("current.txt"), text, (size_t)n);
}

// ---- the journal: the commit of an install or update

static void old_name(const char *path, char *out, size_t cap, int n) {
    const char *slash = strrchr(path, '/'), *bs = strrchr(path, '\\');
    if (bs > slash) slash = bs;
    const char *dot = strrchr(path, '.');
    if (!dot || (slash && dot < slash)) dot = path + strlen(path);
    char num[8] = "";
    if (n) snprintf(num, sizeof num, "%d", n);
    snprintf(out, cap, "%.*s.old%s%s", (int)(dot - path), path, num, dot);
}

static int is_old_name(const char *name) {
    const char *p = strstr(name, ".old");
    if (!p) return 0;
    p += 4;
    while (*p >= '0' && *p <= '9') p++;
    return *p == '.' || !*p;
}

// Replays update.journal. Each move is skipped when its source is gone, so a journal half done before a kill is
// finished by running it again. Returns 1 when the launcher itself was replaced.
static int apply_journal(void) {
    char *text = read_file(P("update.journal"), NULL);
    if (!text) return 0;
    launcher_log("update.journal found: finishing it");
    char cur[64] = "", prev[64] = "";
    int moves = 0, replaced_launcher = 0, rc = 0;
    for (char *line = strtok(text, "\n"); line && !rc; line = strtok(NULL, "\n")) {
        char *a = strchr(line, '\t');
        if (!a) continue;
        *a++ = 0;
        char *b = strchr(a, '\t');
        if (b) *b++ = 0;
        if (!strcmp(line, "current")) str_copy(cur, sizeof cur, a);
        else if (!strcmp(line, "previous")) str_copy(prev, sizeof prev, a);
        else if (!strcmp(line, "move") && b) {
            char src[PATH_CAP], dst[PATH_CAP];
            str_copy(src, sizeof src, P("%s", a));
            str_copy(dst, sizeof dst, P("%s", b));
            if (!strcmp(b, LAUNCHER_EXE)) replaced_launcher = 1;
            if (file_exists(src)) {
                if (file_exists(dst)) {
                    // A running program or loaded DLL can be renamed, not overwritten.
                    int ok = 0;
                    for (int n = 0; n < 10 && !ok; n++) {
                        char old[PATH_CAP];
                        old_name(dst, old, sizeof old, n);
                        remove_tree(old);
                        ok = !file_exists(old) && !plat_rename(dst, old);
                    }
                    if (!ok) {
                        rc = fail(ui_text(UI_ERR_MOVE_ASIDE), dst);
                        break;
                    }
                }
                if (plat_rename(src, dst)) {
                    rc = fail(ui_text(UI_ERR_MOVE_TO), src, dst);
                    break;
                }
            }
            char point[32];
            snprintf(point, sizeof point, "journal:%d", ++moves);
            kill_point(point);
        }
    }
    free(text);
    if (rc) return -1;
    if (cur[0] && write_current(cur, prev)) return fail(ui_text(UI_ERR_WRITE_CURRENT));
    if (cur[0]) str_copy(g_version, sizeof g_version, cur);
    SDL_RemovePath(P("update.journal"));
    remove_tree(P("game/.stage"));
    remove_tree(P(".stage"));
    launcher_log("journal done: version %s", cur);
    return replaced_launcher;
}

static void remove_old_files(const char *dir) {
    int n = 0;
    char **list = SDL_GlobDirectory(dir, "*.old*", 0, &n);
    for (int i = 0; list && i < n; i++) {
        if (!is_old_name(list[i])) continue;
        char path[PATH_CAP];
        path_join(path, sizeof path, dir, list[i]);
        if (SDL_RemovePath(path)) launcher_log("removed %s", path);
    }
    SDL_free(list);
}

// The toolchain's folder is toolchain/<the first 16 characters of its id>, like the name of its zip. The whole id is
// 64 characters, and with it the toolchain's deepest file passed Windows' MAX_PATH from a 58-character launcher folder
// (issue 5); toolchain.id inside still holds the whole id, which ensure_toolchain checks.
#define TC_NAME_CAP 17

static void tc_name(char *out, const char *id) { str_copy(out, TC_NAME_CAP, id); }

// Keeps the current and previous versions and the toolchains they name: their folders by the short name, and by the
// whole id until ensure_toolchain renames them.
static void cleanup_versions(void) {
    char cur[64], prev[64];
    read_current(cur, sizeof cur, prev, sizeof prev);
    if (!cur[0]) return;
    int n = 0;
    char **list = SDL_GlobDirectory(P("versions"), "*", 0, &n);
    char keep_tc[2][80] = {"", ""};
    for (int i = 0; list && i < n; i++) {
        if (strchr(list[i], '/') || strchr(list[i], '\\')) continue;
        int keep = !strcmp(list[i], cur) || (prev[0] && !strcmp(list[i], prev)) ||
                   (g_version[0] && !strcmp(list[i], g_version));
        if (!keep) {
            launcher_log("removing versions/%s", list[i]);
            remove_tree(P("versions/%s", list[i]));
            continue;
        }
        char *tc = read_file(P("versions/%s/toolchain.json", list[i]), NULL);
        Json *j = tc ? json_parse(tc) : NULL;
        const char *id = json_str(j, "id");
        if (id) str_copy(keep_tc[!strcmp(list[i], cur) ? 0 : 1], 80, id);
        json_free(j);
        free(tc);
    }
    SDL_free(list);
    list = SDL_GlobDirectory(P("toolchain"), "*", 0, &n);
    for (int i = 0; list && keep_tc[0][0] && i < n; i++) {
        if (strchr(list[i], '/') || strchr(list[i], '\\')) continue;
        int keep = 0;
        for (int k = 0; k < 2 && !keep; k++) {
            char name[TC_NAME_CAP];
            tc_name(name, keep_tc[k]);
            keep = keep_tc[k][0] && (!strcmp(list[i], keep_tc[k]) || !strcmp(list[i], name));
        }
        if (keep) continue;
        launcher_log("removing toolchain/%s", list[i]);
        remove_tree(P("toolchain/%s", list[i]));
    }
    SDL_free(list);
}

void tasks_startup(void) {
    g_status.mu = SDL_CreateMutex();
    launcher_log(CRAFTED_GAME_TITLE " launcher %s in %s", CRAFTED_VERSION, g_dir);
    int rl = is_recomp_launcher();
    int replaced = 0;
    if (rl) {
        if (file_exists(P("update.journal"))) launcher_log("update.journal ignored under RecompLauncher");
    } else {
        replaced = apply_journal();
    }
    char cur[64];
    read_current(cur, sizeof cur, NULL, 0);
    if (rl && dir_exists(P("versions/%s", CRAFTED_VERSION))) {
        str_copy(g_version, sizeof g_version, CRAFTED_VERSION);
        if (strcmp(cur, g_version) != 0) write_current(g_version, cur[0] ? cur : NULL);
    } else if (cur[0] && dir_exists(P("versions/%s", cur))) {
        str_copy(g_version, sizeof g_version, cur);
    } else {
        str_copy(g_version, sizeof g_version, CRAFTED_VERSION);
        if (dir_exists(P("versions/%s", g_version))) write_current(g_version, NULL);
    }
    if (strcmp(g_version, CRAFTED_VERSION))
        launcher_log("note: this launcher is %s, the folder is on %s", CRAFTED_VERSION, g_version);
    remove_old_files(g_dir);
    remove_old_files(P("game"));
    cleanup_versions();
    if (replaced > 0) g_status.restart = 1;
    launcher_log("version in use: %s", g_version);
}

int tasks_installed(void) { return file_exists(P("game/" GAME_EXE)); }

// ---- downloads

typedef struct {
    Buf mem;
    SDL_IOStream *file;
    Sha256 sha;
    uint64_t got;
    int failed;
} Sink;

static int sink(void *ctx, const void *p, size_t n, uint64_t total) {
    Sink *s = ctx;
    if (s->file) {
        if (SDL_WriteIO(s->file, p, n) != n) {
            s->failed = 1;
            return 1;
        }
    } else buf_add(&s->mem, p, n);
    sha256_update(&s->sha, p, n);
    s->got += n;
    if (total) set_frac((float)((double)s->got / (double)total));
    return 0;
}

static Json *get_json_ex(const char *url, int quiet) {
    Sink s = {0};
    sha256_init(&s.sha);
    char err[512] = "";
    int status = plat_http_get(url, "application/vnd.github+json", sink, &s, err, sizeof err);
    if (status != 200) {
        if (quiet) {
            if (status > 0) launcher_log("update check: %s answered HTTP %d", url, status);
            else launcher_log("update check: %s (%s)", url, err);
        } else {
            if (status == 404) fail(ui_text(UI_ERR_NOT_FOUND), url);
            else if (status > 0) fail(ui_text(UI_ERR_HTTP_URL), url, status);
            else fail("%s", err);
        }
        buf_free(&s.mem);
        return NULL;
    }
    Json *j = s.mem.s ? json_parse(s.mem.s) : NULL;
    buf_free(&s.mem);
    if (!j) {
        if (quiet) launcher_log("update check: %s did not answer JSON", url);
        else fail(ui_text(UI_ERR_NOT_JSON), url);
    }
    return j;
}

static Json *get_json(const char *url) { return get_json_ex(url, 0); }

// One download attempt. Returns 0 on success, -1 when retrying may help (network, HTTP status, checksum) and -2 on a
// local error (cannot write the file, cannot rename it into place). why is a short user-facing reason; detail goes to
// the logs.
static int download_once(const char *url, const char *part, const char *dest, const char *sha256, uint64_t size,
                         char *hex_out, char *why, size_t whycap, char *detail, size_t detailcap) {
    why[0] = 0;
    detail[0] = 0;
    Sink s = {0};
    sha256_init(&s.sha);
    s.file = SDL_IOFromFile(part, "wb");
    if (!s.file) {
        snprintf(why, whycap, "%s", ui_text(UI_ERR_WRITE_DISK));
        snprintf(detail, detailcap, "cannot write %s: %s", part, SDL_GetError());
        return -2;
    }
    char err[512] = "";
    int status = plat_http_get(url, "application/octet-stream", sink, &s, err, sizeof err);
    int closed = SDL_CloseIO(s.file);
    if (s.failed || !closed) {
        SDL_RemovePath(part);
        snprintf(why, whycap, "%s", ui_text(UI_ERR_DISK_FULL_WRITE));
        snprintf(detail, detailcap, "out of disk space writing %s", part);
        return -2;
    }
    if (status != 200) {
        SDL_RemovePath(part);
        if (status > 0) {
            snprintf(why, whycap, ui_text(UI_ERR_HTTP), status);
            snprintf(detail, detailcap, "%s answered HTTP %d", url, status);
        } else {
            snprintf(why, whycap, "%s", ui_text(UI_ERR_CONNECTION));
            snprintf(detail, detailcap, "%s: %s", url, err[0] ? err : "download failed");
        }
        return -1;
    }
    char hex[65];
    sha256_hex(&s.sha, hex);
    if (strcmp(hex, sha256) || (size && s.got != size)) {
        SDL_RemovePath(part);
        snprintf(why, whycap, "%s", ui_text(UI_ERR_VERIFY));
        snprintf(detail, detailcap,
                 "the download of %s does not match its SHA-256 (got %s, %llu bytes; expected %s, %llu bytes)", url, hex,
                 (unsigned long long)s.got, sha256, (unsigned long long)size);
        return -1;
    }
    if (plat_rename(part, dest)) {
        SDL_RemovePath(part);
        snprintf(why, whycap, "%s", ui_text(UI_ERR_SAVE_DOWNLOAD));
        snprintf(detail, detailcap, "cannot rename %s", part);
        return -2;
    }
    memcpy(hex_out, hex, 65);
    return 0;
}

// Downloads url to dest (through dest.part), checks the SHA-256 and size, then renames it into place. A transient
// network or server failure is retried up to three times, with a short log line but no error in the window until all
// attempts fail.
static int download(const char *url, const char *dest, const char *sha256, uint64_t size) {
    enum { DOWNLOAD_TRIES = 3 };
    char part[PATH_CAP + 8];
    snprintf(part, sizeof part, "%s.part", dest);
    ui_log("downloading %s", url);
    char hex[65] = "", why[160] = "", detail[640] = "";
    for (int attempt = 1; attempt <= DOWNLOAD_TRIES; attempt++) {
        int rc = download_once(url, part, dest, sha256, size, hex, why, sizeof why, detail, sizeof detail);
        if (!rc) {
            ui_log("checked %s: sha256 %s", dest, hex);
            return 0;
        }
        launcher_log("download attempt %d of %d failed: %s", attempt, DOWNLOAD_TRIES, detail);
        if (rc == -2) {
            ui_log("download error: %s", detail);
            return fail("%s", why);
        }
        if (attempt < DOWNLOAD_TRIES) {
            ui_log("download attempt %d of %d failed: %s; retrying", attempt, DOWNLOAD_TRIES, why);
            SDL_Delay((Uint32)attempt * 1000);
        }
    }
    ui_log("download error: %s", detail);
    return fail(ui_text(UI_ERR_DOWNLOAD_ATTEMPTS), DOWNLOAD_TRIES, why);
}

static void repo_url(char *out, size_t cap, const char *fmt, const char *arg) {
    char tail[256];
    snprintf(tail, sizeof tail, fmt, arg);
    const char *api = g_settings.api;
    size_t n = strlen(api);
    snprintf(out, cap, "%.*s/repos/%s/%s", (int)(n && api[n - 1] == '/' ? n - 1 : n), api, g_settings.repo, tail);
}

static const char *asset_url(const Json *release, const char *name) {
    Json *assets = json_get(release, "assets");
    for (Json *a = assets ? assets->child : NULL; a; a = a->next) {
        const char *n = json_str(a, "name");
        if (n && !strcmp(n, name)) return json_str(a, "browser_download_url");
    }
    return NULL;
}

// ---- NVIDIA DLSS

int dlss_wanted(void) { return !strcmp(g_settings.dlss, "yes") && plat_ngx_core(); }

static int fetch_dlss(const char *dll) {
    mkdirs(P("game"));
    ui_log("NVIDIA DLSS %s: downloading nvngx_dlss.dll (%llu MB) from NVIDIA", DLSS_VERSION,
           (unsigned long long)(DLSS_SIZE >> 20));
    return download(g_settings.dlss_url[0] ? g_settings.dlss_url : DLSS_URL, dll, DLSS_SHA256, DLSS_SIZE);
}

// The settings panel's Download (main.c ask_dlss, after the player's yes): puts nvngx_dlss.dll into game/.
static int do_dlss(void) {
    step(1, 1, ui_text(UI_STEP_DOWNLOAD_DLSS));
    if (is_recomp_launcher()) {
        launcher_log("DLSS download disabled under RecompLauncher");
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, "%s", ui_text(UI_UPDATES_BY_RECOMPLAUNCHER));
        SDL_UnlockMutex(g_status.mu);
        return 0;
    }
    char dll[PATH_CAP];
    str_copy(dll, sizeof dll, P("game/nvngx_dlss.dll"));
    if (!file_exists(dll) && fetch_dlss(dll)) return -1;
    SDL_LockMutex(g_status.mu);
    snprintf(g_status.notice, sizeof g_status.notice, "%s", ui_text(UI_NOTICE_DLSS_PLACE));
    SDL_UnlockMutex(g_status.mu);
    return 0;
}

// After an install or update and before Play: once the player has said yes, a missing nvngx_dlss.dll is fetched again.
// Any nvngx_dlss.dll already there is kept, the launcher's or the player's own (a newer DLSS). The game runs without
// it (its DLSS falls back to FSR 1), so a failed download is logged, not a failed task: returns -1 then.
static int ensure_dlss(void) {
    char dll[PATH_CAP];
    str_copy(dll, sizeof dll, P("game/nvngx_dlss.dll"));
    if (!tasks_installed() || !dlss_wanted() || file_exists(dll)) return 0;
    float frac;
    SDL_LockMutex(g_status.mu);
    frac = g_status.frac;
    SDL_UnlockMutex(g_status.mu);
    int rc = fetch_dlss(dll);
    // A failure was reported as the task's by download(); the task itself goes on, and its log keeps the reason.
    SDL_LockMutex(g_status.mu);
    g_status.failed = 0;
    g_status.frac = frac;
    SDL_UnlockMutex(g_status.mu);
    return rc ? -1 : 0;
}

// ---- the toolchain

static void zip_progress(uint64_t done, uint64_t total) {
    if (total) set_frac((float)((double)done / (double)total));
}

// GitHub.com releases have a stable direct asset URL that needs no API request. Using it for the toolchain keeps the
// anonymous API quota (60 requests an hour per shared IP) and an API hiccup out of the install. Custom API endpoints
// (tests, mirrors) still look the asset up in the release JSON.
static int direct_github_asset_url(char *out, size_t cap, const char *ver, const char *asset) {
    static const char github_api[] = "https://api.github.com";
    const char *api = g_settings.api;
    size_t n = strlen(api);
    while (n && api[n - 1] == '/') n--;
    if (n != sizeof github_api - 1 || strncmp(api, github_api, n)) return 0;
    int w = snprintf(out, cap, "https://github.com/%s/releases/download/v%s/%s", g_settings.repo, ver, asset);
    return w > 0 && (size_t)w < cap;
}

static int ensure_toolchain(const char *ver, char *tc, size_t cap) {
    char *text = read_file(P("versions/%s/toolchain.json", ver), NULL);
    Json *j = text ? json_parse(text) : NULL;
    free(text);
    const char *id = json_str(j, "id"), *asset = json_str(j, "asset"), *sha = json_str(j, "sha256");
    Json *size = json_get(j, "size");
    if (!id || !asset || !sha) {
        json_free(j);
        return fail(ui_text(UI_ERR_TOOLCHAIN_JSON), ver);
    }
    char name[TC_NAME_CAP];
    tc_name(name, id);
    str_copy(tc, cap, P("toolchain/%s", name));
    // Launchers up to 0.1.7 named the folder by the whole id. Rename such a folder rather than unpack it again.
    if (strcmp(name, id) && !dir_exists(tc) && dir_exists(P("toolchain/%s", id))) {
        if (plat_rename(P("toolchain/%s", id), tc)) launcher_log("cannot rename toolchain/%s to %s", id, name);
        else launcher_log("renamed toolchain/%s to %s", id, name);
    }
    char *have = read_file(P("toolchain/%s/toolchain.id", name), NULL);
    int ok = have && !strncmp(have, id, strlen(id));
    free(have);
    if (ok) {
        ui_log("toolchain %.16s is there", id);
        json_free(j);
        return 0;
    }
    mkdirs(P("downloads"));
    char zip[PATH_CAP];
    str_copy(zip, sizeof zip, P("downloads/%s", asset));
    char hex[65] = "";
    int rc = 0;
    if (!(file_exists(zip) && !sha256_file(zip, hex) && !strcmp(hex, sha))) {
        // The toolchain belongs to the release of this version.
        char tag[80], url[1024], dl[1024];
        snprintf(tag, sizeof tag, "v%s", ver);
        if (direct_github_asset_url(dl, sizeof dl, ver, asset)) {
            ui_log("toolchain %.16s: downloading %s from release %s", id, asset, tag);
            rc = download(dl, zip, sha, size ? (uint64_t)size->num : 0);
        } else {
            repo_url(url, sizeof url, "releases/tags/%s", tag);
            ui_log("toolchain %.16s: looking for %s in release %s", id, asset, tag);
            Json *rel = get_json(url);
            const char *found = rel ? asset_url(rel, asset) : NULL;
            if (!rel) rc = -1;
            else if (!found) rc = fail(ui_text(UI_ERR_RELEASE_NO_ASSET), tag, asset);
            else {
                str_copy(dl, sizeof dl, found);
                rc = download(dl, zip, sha, size ? (uint64_t)size->num : 0);
            }
            json_free(rel);
        }
    }
    if (!rc) {
        char partial[PATH_CAP], err[512];
        snprintf(partial, sizeof partial, "%s.partial", tc);
        remove_tree(partial);
        ui_log("unpacking the toolchain");
        if (unzip(zip, partial, zip_progress, err, sizeof err)) rc = fail("%s", err);
        else {
            char *got = read_file(P("toolchain/%s.partial/toolchain.id", name), NULL);
            if (!got || strncmp(got, id, strlen(id))) rc = fail(ui_text(UI_ERR_OTHER_TOOLCHAIN), asset);
            else if (remove_tree(tc), plat_rename(partial, tc)) rc = fail(ui_text(UI_ERR_RENAME), partial);
            free(got);
        }
        if (!rc) SDL_RemovePath(zip);
    }
    json_free(j);
    return rc;
}

// ---- running the tools

typedef enum { PK_NONE, PK_EXTRACT, PK_GEN, PK_NINJA, PK_PRECOMPILE } Progress;

typedef struct {
    char tail[40][400];
    int n;
} Tail;

static void parse_progress(Progress pk, const char *line, double romfs_bytes) {
    if (pk == PK_EXTRACT) {
        double gib;
        int files;
        if (sscanf(line, " %d files, %lf GiB", &files, &gib) == 2) set_frac((float)(gib * GIB / romfs_bytes));
    } else if (pk == PK_GEN) {
        int a, b;
        if (sscanf(line, "emitted %d/%d chunks", &a, &b) == 2 && b) set_frac((float)a / (float)b);
        else if (sscanf(line, "reusing %d of %d chunks", &a, &b) == 2 && b) set_frac((float)a / (float)b);
    } else if (pk == PK_NINJA) {
        int a, b;
        if (sscanf(line, "[%d/%d]", &a, &b) == 2 && b) set_frac((float)a / (float)b);
    } else if (pk == PK_PRECOMPILE) {
        int done, total;
        double pct, eta;
        if (sscanf(line, "PRECOMPILE %d/%d %lf%% ETA %lf", &done, &total, &pct, &eta) == 4 && total > 0) {
            int secs = (int)(eta + 0.5);
            if (secs < 0) secs = 0;
            char msg[160];
            snprintf(msg, sizeof msg, ui_text(UI_PRECOMPILE_PROGRESS), done, total, secs);
            SDL_LockMutex(g_status.mu);
            g_status.frac = pct < 0 ? 0 : pct > 100 ? 1 : (float)pct / 100.0f;
            str_copy(g_status.step, sizeof g_status.step, msg);
            SDL_UnlockMutex(g_status.mu);
        } else if (sscanf(line, "SCAN %d/%d", &done, &total) == 2 && total > 0) {
            char msg[160];
            snprintf(msg, sizeof msg, ui_text(UI_PRECOMPILE_SCAN), done, total);
            SDL_LockMutex(g_status.mu);
            g_status.frac = (float)done / (float)total;
            str_copy(g_status.step, sizeof g_status.step, msg);
            SDL_UnlockMutex(g_status.mu);
        }
    }
}

// The last line holding needle, ignoring case (1-based; 0: none). The last, because a traceback ends with its message.
static int has(const Tail *t, const char *needle) {
    for (int i = t->n - 1; i >= 0; i--) {
        char low[400];
        size_t k = 0;
        for (const char *c = t->tail[i]; *c && k + 1 < sizeof low; c++) low[k++] = (char)SDL_tolower((unsigned char)*c);
        low[k] = 0;
        if (strstr(low, needle)) return i + 1;
    }
    return 0;
}

// A tool line that rejects the game's Build ID: it names the build id (or supported build) together with an
// unsupported note, whatever the exact wording of tools/game_profile.py or recomp/gen.py.
static int has_build_id_error(const Tail *t) {
    for (int i = t->n - 1; i >= 0; i--) {
        char low[400];
        size_t k = 0;
        for (const char *c = t->tail[i]; *c && k + 1 < sizeof low; c++) low[k++] = (char)SDL_tolower((unsigned char)*c);
        low[k] = 0;
        int names = strstr(low, "build id") || strstr(low, "build_id") || strstr(low, "supported build") ||
                    strstr(low, "build number");
        int bad = strstr(low, "unsupported") || strstr(low, "not supported") || strstr(low, "unknown") ||
                  strstr(low, "mismatch") || strstr(low, "does not match") || strstr(low, "not a supported") ||
                  strstr(low, "unrecognized");
        if (names && bad) return i + 1;
    }
    return 0;
}

// Says why a tool failed in words a player can act on, from its exit code and its last lines.
static int explain(const char *what, long long code, const Tail *t) {
    int i;
    unsigned long long c = (unsigned long long)code & 0xffffffffull;
    if (c == 0xC0000017ull || c == 0xC000012Dull || has(t, "memoryerror") || has(t, "out of memory") ||
        has(t, "bad_alloc") || has(t, "cannot allocate memory") || has(t, "not enough memory"))
        return fail(ui_text(UI_ERR_OOM_EXPLAIN), what, (double)plat_avail_memory() / GIB);
    if (has(t, "no space left") || has(t, "not enough space on the disk") || has(t, "errno 28") ||
        has(t, "winerror 112") || has(t, "disk full"))
        return fail(ui_text(UI_ERR_NO_DISK_EXPLAIN), (double)plat_free_disk(g_dir) / GIB);
    if ((i = has(t, "keys file is not usable")))
        return fail_kind(FK_KEYS, "The selected keys file is not usable. Choose a valid prod.keys dumped from your Switch.",
                         "%s", strstr(t->tail[i - 1], "the keys") ? strstr(t->tail[i - 1], "the keys") : t->tail[i - 1]);
    if ((i = has(t, "keys file")) || (i = has(t, "expected 'name = hex'")) || (i = has(t, "is not hex")))
        return fail_kind(FK_KEYS, "The selected keys file could not be read. Choose a valid prod.keys dumped from your Switch.",
                         ui_text(UI_ERR_KEYS_UNUSABLE), t->tail[i - 1]);
    if ((i = has(t, "title key")) || (i = has(t, "rights id")))
        return fail_kind(FK_KEYS, "The keys file is missing a required title key. Re-dump prod.keys from your Switch or use a .nup package.",
                         ui_text(UI_ERR_TITLE_KEY), t->tail[i - 1]);
    if (has(t, "expected nca3"))
        return fail_kind(FK_KEYS, "Could not decrypt the game file with the selected prod.keys. Re-dump prod.keys from your Switch.",
                         ui_text(UI_ERR_TOOL_FAILED), what, code, t->tail[has(t, "expected nca3") - 1]);
    if ((i = has(t, "decompress")))
        return fail_kind(FK_GAME, t->tail[i - 1], "%s", t->tail[i - 1]);
    if (has_build_id_error(t))
        return fail_kind(FK_GAME, "Unsupported game build. CraftedRecomp requires Yoshi's Crafted World Update 1.0.1 (v65536).",
                         ui_text(UI_ERR_UNSUPPORTED_BUILD));
    if (has(t, "does not contain exefs/main") || has(t, "does not contain romfs/") ||
        has(t, "nup:") || has(t, "base game"))
        return fail_kind(FK_GAME, t->n ? t->tail[t->n - 1] : "The selected game copy is invalid or incomplete.",
                         ui_text(UI_ERR_TOOL_FAILED), what, code, t->n ? t->tail[t->n - 1] : ui_text(UI_NO_OUTPUT));
    if ((i = has(t, "mismatch")))
        return fail(ui_text(UI_ERR_DUMP_MISMATCH), t->tail[i - 1]);
    if ((i = has(t, "error:")))
        return fail(ui_text(UI_ERR_TOOL_FAILED), what, code, t->tail[i - 1]);
    return fail(ui_text(UI_ERR_TOOL_FAILED), what, code, t->n ? t->tail[t->n - 1] : ui_text(UI_NO_OUTPUT));
}

static void tail_add(Tail *t, const char *line) {
    if (t->n == 40) {
        memmove(t->tail[0], t->tail[1], sizeof t->tail[0] * 39);
        t->n--;
    }
    str_copy(t->tail[t->n++], sizeof t->tail[0], line);
}

static SDL_EnumerationResult add_size(void *ud, const char *dir, const char *name) {
    char path[PATH_CAP];
    path_join(path, sizeof path, dir, name);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(path, &info)) {
        if (info.type == SDL_PATHTYPE_DIRECTORY) SDL_EnumerateDirectory(path, add_size, ud);
        else *(uint64_t *)ud += info.size;
    }
    return SDL_ENUM_CONTINUE;
}

static uint64_t dir_size(const char *dir) {
    uint64_t n = 0;
    SDL_EnumerateDirectory(dir, add_size, &n);
    return n;
}

// Runs a program with its output in the log, in work/src (cwd NULL) or cwd. Returns 0 once it ran, with its exit code
// in *code, or -1 (failed) when it could not start.
// watch: a folder whose size, against romfs_bytes, is the progress (the RomFS is a few large files, so extract.py's
// own count of files says little).
static int run_cmd(const char *tc, const char *const *argv, const char *cwd, Progress pk, double romfs_bytes, Tail *t,
                   const char *watch, long long *code) {
    Buf cmd = {0};
    for (int i = 0; argv[i]; i++) buf_printf(&cmd, "%s%s", i ? " " : "", argv[i]);
    ui_log("$ %s", cmd.s);
    buf_free(&cmd);

    char path[PATH_CAP * 4], bin[PATH_CAP], tcvar[PATH_CAP + 32], err[256];
    path_join(bin, sizeof bin, tc, "bin");
#ifdef _WIN32
    const char *sysroot = SDL_getenv("SystemRoot") ? SDL_getenv("SystemRoot") : "C:\\Windows";
    snprintf(path, sizeof path, "PATH=%s;%s\\System32;%s", bin, sysroot, sysroot);
    snprintf(tcvar, sizeof tcvar, "CRAFTED_TOOLCHAIN=%s", tc);
    const char *env[] = {path, tcvar, NULL};
#else
    // The toolchain is a sysroot of Ubuntu 24.04 packages (installer/toolchain_linux.py): its programs in usr/bin
    // and usr/lib/llvm-20/bin run on the host's glibc and find its other libraries through their own RPATH
    // (toolchain_linux.py set_rpaths). LD_LIBRARY_PATH stays as it was: the host programs the tools start, such as
    // the /bin/sh Ninja runs each command with, would load the toolchain's libraries in place of their own (Arch's bash
    // fails with Ubuntu's libreadline).
    // OPENSSL_MODULES names the toolchain's OpenSSL providers: its libcrypto looks in Ubuntu's
    // /usr/lib/x86_64-linux-gnu/ossl-modules, which SteamOS and other non-Debian systems lack, and cryptography
    // (tools/nx's AES) fails to load without the legacy provider.
    char ossl[PATH_CAP + 64];
    const char *sys = SDL_getenv("PATH");
    snprintf(path, sizeof path, "PATH=%s/usr/bin:%s/usr/lib/llvm-20/bin:%s", tc, tc,
             sys && *sys ? sys : "/usr/bin:/bin");
    snprintf(ossl, sizeof ossl, "OPENSSL_MODULES=%s/usr/lib/x86_64-linux-gnu/ossl-modules", tc);
    snprintf(tcvar, sizeof tcvar, "CRAFTED_TOOLCHAIN=%s", tc);
    (void)bin;
    const char *env[] = {path, ossl, tcvar, NULL};
#endif
    PlatProc *proc = plat_run_piped(argv, cwd ? cwd : P("work/src"), env, err, sizeof err);
    if (!proc) return fail(ui_text(UI_ERR_START_TOOL), argv[0], err);
    if (pk == PK_PRECOMPILE) g_child_pid = find_piped_child();
    char chunk[4096], line[4096];
    size_t ln = 0;
    Uint64 polled = 0;
    for (;;) {
        if (pk == PK_PRECOMPILE && SDL_GetAtomicInt(&g_precompile_skip)) {
            kill_child_tree();
            break;
        }
        if (watch && SDL_GetTicks() - polled > 1000) {
            polled = SDL_GetTicks();
            uint64_t got = dir_size(watch);
            if (got) set_frac((float)((double)got / romfs_bytes));
        }
        long got = plat_proc_read(proc, chunk, sizeof chunk);
        if (got < 0) break;
        if (!got) {
            SDL_Delay(10);
            continue;
        }
        for (long i = 0; i < got; i++) {
            char c = chunk[i];
            if (c == '\n' || c == '\r') {
                if (ln) {
                    line[ln] = 0;
                    ui_log("%s", line);
                    tail_add(t, line);
                    parse_progress(pk, line, romfs_bytes);
                }
                ln = 0;
            } else if (ln + 1 < sizeof line) line[ln++] = c;
        }
    }
    if (ln) {
        line[ln] = 0;
        ui_log("%s", line);
        tail_add(t, line);
    }
    *code = plat_proc_wait(proc);
    g_child_pid = 0;
    return 0;
}

#ifdef _WIN32
#define PY_REL "bin/python.exe"
#else
#define PY_REL "usr/bin/python3.12"   // Ubuntu's, which finds its library from where it is
#endif

// Runs the toolchain's Python on a script in work/src. -E -s: none of the player's own PYTHON* variables or user site
// packages; -u: lines as they come.
static int run_py(const char *tc, const char *what, const char *script, const char *const *args, Progress pk,
                  double romfs_bytes, Tail *t, const char *watch) {
    const char *argv[40];
    int n = 0;
    char python[PATH_CAP];
    path_join(python, sizeof python, tc, PY_REL);
    argv[n++] = python;
    argv[n++] = "-E";
    argv[n++] = "-s";
    argv[n++] = "-u";
    argv[n++] = "-X";
    argv[n++] = "utf8";
    argv[n++] = script;
    for (int i = 0; args[i] && n < 39; i++) argv[n++] = args[i];
    argv[n] = NULL;
    long long code = 0;
    if (run_cmd(tc, argv, NULL, pk, romfs_bytes, t, watch, &code)) return -1;
    return code ? explain(what, code, t) : 0;
}

// ---- shader precompilation at install time, and pipeline prewarm

enum { PRECOMPILE_OK, PRECOMPILE_SKIPPED, PRECOMPILE_FAILED };

static void clear_task_error(void) {
    SDL_LockMutex(g_status.mu);
    g_status.failed = 0;
    g_status.error[0] = 0;
    SDL_UnlockMutex(g_status.mu);
}

// Optional step after the game is installed: translate the game's shaders ahead of time into
// profile/shader-cache/shader-prebuilt.pack, resuming from the checkpoint left by an earlier run. The game plays fine
// without it (it translates shaders as they appear), so a skip, cancel or failure here never fails the install.
static int precompile_shaders(const char *tc, const Game *g, const char *romfs) {
    char python[PATH_CAP], xlate[PATH_CAP], pack[PATH_CAP];
    path_join(python, sizeof python, tc, PY_REL);
    str_copy(xlate, sizeof xlate, P("game/" XLATE_EXE));
    str_copy(pack, sizeof pack, P("profile/shader-cache/shader-prebuilt.pack"));
    mkdirs(P("profile/shader-cache"));
    const char *argv[32];
    int n = 0;
    argv[n++] = python;
    argv[n++] = "-E";
    argv[n++] = "-s";
    argv[n++] = "-u";
    argv[n++] = "-X";
    argv[n++] = "utf8";
    argv[n++] = "tools/precompile_shaders.py";
    argv[n++] = "--romfs";
    argv[n++] = romfs;
    argv[n++] = "--xlate";
    argv[n++] = xlate;
    argv[n++] = "--out";
    argv[n++] = pack;
    argv[n++] = "--resume";
    argv[n] = NULL;
    SDL_SetAtomicInt(&g_precompile_skip, 0);
    SDL_SetAtomicInt(&g_precompile_running, 1);
    g_child_pid = 0;
    Tail t = {0};
    long long code = 0;
    int rc = run_cmd(tc, argv, NULL, PK_PRECOMPILE, g->romfs_bytes, &t, NULL, &code);
    int skipped = SDL_GetAtomicInt(&g_precompile_skip) != 0;
    SDL_SetAtomicInt(&g_precompile_running, 0);
    SDL_SetAtomicInt(&g_precompile_skip, 0);
    if (rc) {
        clear_task_error();
        ui_log("shader precompilation could not start; the game translates shaders as needed");
        return PRECOMPILE_FAILED;
    }
    if (skipped) {
        ui_log("%s", ui_text(UI_NOTICE_PRECOMPILE_SKIPPED));
        return PRECOMPILE_SKIPPED;
    }
    if (code) {
        ui_log("shader precompilation ended with code %lld; the game translates shaders as needed", code);
        return PRECOMPILE_FAILED;
    }
    ui_log("%s", ui_text(UI_NOTICE_PRECOMPILE_DONE));
    return PRECOMPILE_OK;
}

// Headless pipeline prewarm from profile/pipeline-keys.bin and the shader cache. Non-fatal: a non-zero exit or a
// game build without the mode only leaves a line in the log.
static void prewarm_pipelines(const char *exefs, const char *romfs) {
    char exe[PATH_CAP], profile[PATH_CAP];
    str_copy(exe, sizeof exe, P("game/" GAME_EXE));
    str_copy(profile, sizeof profile, P("profile"));
    if (!file_exists(exe)) {
        ui_log("pipeline prewarm skipped: %s is not there", exe);
        return;
    }
    const char *args[] = {"--prewarm-pipelines", "--exefs", exefs, "--romfs", romfs, "--profile", profile, NULL};
    ui_log("$ %s --prewarm-pipelines --exefs %s --romfs %s --profile %s", exe, exefs, romfs, profile);
    long long code = 0;
    if (plat_spawn_detached(exe, args, P("game"), 1, &code)) {
        ui_log("pipeline prewarm could not start; continuing");
        return;
    }
    if (code) ui_log("pipeline prewarm exited with code %lld; continuing", code);
    else ui_log("pipelines prewarmed");
}

// ---- install

static int have_extracted_101(const Game *g) {
    return file_exists(P("work/extract/%s/v%ld/exefs/main", g->update_id, g->version)) &&
           dir_exists(P("work/extract/%s/v%ld/romfs", g->update_id, g->version)) &&
           file_exists(P("work/extract/%s/v%ld/manifest.json", g->update_id, g->version));
}

static void read_build_version(char *out, size_t cap) {
    out[0] = 0;
    char *text = read_file(P("game/build.version"), NULL);
    if (!text) return;
    str_copy(out, cap, text);
    out[strcspn(out, "\r\n")] = 0;
    free(text);
}

static int preflight(const Game *g, int skip_extract) {
    const Settings *s = &g_settings;
#ifndef _WIN32
    // The toolchain's programs are Ubuntu 24.04's and run on the host's glibc. The newest symbol version they and
    // their libraries ask for is GLIBC_2.38, the same as the game's (docs/building.md, What the binary needs).
    if (version_cmp(gnu_get_libc_version(), "2.38") < 0)
        return fail(ui_text(UI_ERR_GLIBC), gnu_get_libc_version());
#endif
#ifdef _WIN32
    size_t dir_len = utf16_len(g_dir);
    if (dir_len > INSTALL_DIR_MAX) {
        char long_msg[256];
        snprintf(long_msg, sizeof long_msg,
                 "The filename or extension is too long: install folder path is %zu characters (maximum %d).",
                 dir_len, INSTALL_DIR_MAX);
        return fail_kind(FK_NONE, long_msg, ui_text(UI_ERR_PATH_LONG), dir_len, INSTALL_DIR_MAX, WIN_PATH_MAX);
    }
#endif
    if (!skip_extract) {
        if (!s->base[0])
            return fail_kind(FK_GAME, "No game file or extracted copy was selected. Choose Yoshi's Crafted World (.nup, extracted folder, or .xci/.nsp).",
                             ui_text(UI_ERR_CHOOSE_BASE));
        if (!file_exists(s->base) && !dir_exists(s->base))
            return fail_kind(FK_GAME, "The selected game file or folder does not exist. Choose it again.",
                             ui_text(UI_ERR_BASE_MISSING), s->base);
        int need_keys = input_needs_keys(s->base);
        for (int i = 0; i < s->update_count; i++) {
            if (!file_exists(s->updates[i]))
                return fail_kind(FK_UPDATE, "The selected update file does not exist. Choose Update 1.0.1 (.nsp) again.",
                                 ui_text(UI_ERR_UPDATE_MISSING), s->updates[i]);
            if (input_needs_keys(s->updates[i])) need_keys = 1;
        }
        if (need_keys) {
            if (!s->keys[0])
                return fail_kind(FK_KEYS, "prod.keys is required for encrypted .xci or .nsp files. Choose your prod.keys or use a .nup package.",
                                 ui_text(UI_ERR_CHOOSE_KEYS));
            if (!file_exists(s->keys))
                return fail_kind(FK_KEYS, "The selected prod.keys file does not exist. Choose it again.",
                                 ui_text(UI_ERR_KEYS_MISSING), s->keys);
        }
    }
    // 20 GB on a first install (RomFS, generated C, objects, game, toolchain), less once the RomFS is out.
    int romfs = dir_exists(P("work/extract/%s/v%ld/romfs", g->update_id, g->version));
    double need = romfs ? 6.0 : 20.0, free_gb = (double)plat_free_disk(g_dir) / GIB;
    ui_log("free disk %.1f GB (need %.0f), memory %.1f of %.1f GB free", free_gb, need,
           (double)plat_avail_memory() / GIB, (double)plat_total_memory() / GIB);
    if (free_gb < need)
        return fail(ui_text(UI_ERR_DISK_INSTALL), need, free_gb);
    if ((double)plat_avail_memory() / GIB < 2.5)
        return fail(ui_text(UI_ERR_MEM_INSTALL), (double)plat_avail_memory() / GIB);
    return 0;
}

static void toml_str(Buf *b, const char *v) {
    buf_add(b, "\"", 1);
    for (; *v; v++) {
        if (*v == '"' || *v == '\\') buf_add(b, "\\", 1);
        buf_add(b, v, 1);
    }
    buf_add(b, "\"", 1);
}

// tools/extract.py reads its inputs from a config file; this one is written for each run from launcher.toml.
static int write_extract_config(void) {
    Buf b = {0};
    buf_printf(&b, "# Written by the launcher from launcher.toml for tools/extract.py.\n[input]\nbase = ");
    toml_str(&b, g_settings.base);
    buf_printf(&b, "\nupdates = [");
    for (int i = 0; i < g_settings.update_count; i++) {
        if (i) buf_add(&b, ", ", 2);
        toml_str(&b, g_settings.updates[i]);
    }
    buf_printf(&b, "]\nkeys = ");
    toml_str(&b, g_settings.keys);
    buf_printf(&b, "\n\n[work]\ndir = ");
    toml_str(&b, P("work"));
    buf_printf(&b, "\n");
    int rc = write_file(P("work/extract.toml"), b.s, b.n);
    buf_free(&b);
    return rc ? fail(ui_text(UI_ERR_WRITE_EXTRACT)) : 0;
}

static int check_version(const Game *g) {
    char dir[PATH_CAP];
    str_copy(dir, sizeof dir, P("work/extract/%s/v%ld/manifest.json", g->update_id, g->version));
    if (file_exists(dir)) return 0;
    int n = 0;
    char **list = SDL_GlobDirectory(P("work/extract/%s", g->update_id), "v*", 0, &n);
    char found[256] = "";
    for (int i = 0; list && i < n; i++) {
        if (strchr(list[i], '/') || strchr(list[i], '\\')) continue;
        size_t k = strlen(found);
        snprintf(found + k, sizeof found - k, "%s%s", k ? ", " : "", list[i]);
    }
    SDL_free(list);
    if (found[0]) {
        // Another update version was extracted: the build is not the one this release supports. The log keeps the
        // versions found for diagnostics; the player gets the localized unsupported build message.
        ui_log("unsupported update version(s) extracted: %s (need %s, v%ld)", found, g->display, g->version);
        return fail_kind(FK_GAME,
                         "Unsupported update version found. CraftedRecomp requires Yoshi's Crafted World Update 1.0.1 (v65536).",
                         ui_text(UI_ERR_UNSUPPORTED_BUILD));
    }
    if (!dir_exists(P("work/extract/%s", g->base_id)))
        return fail_kind(FK_GAME,
                         "This copy does not contain Yoshi's Crafted World (01006000040C2000). Choose the correct game file.",
                         ui_text(UI_ERR_BASE_NO_GAME), g->base_id);
    if (!input_needs_keys(g_settings.base))
        return fail_kind(FK_GAME,
                         "Update 1.0.1 (v65536) was not found in this package or folder. Include Update 1.0.1 and try again.",
                         ui_text(UI_ERR_NO_UPDATE_FOUND), g->display, g->version);
    return fail_kind(FK_UPDATE,
                     "Update 1.0.1 (01006000040C2800, v65536) was not found. Select your Update 1.0.1 NSP or a merged dump.",
                     ui_text(UI_ERR_NO_UPDATE_FOUND), g->display, g->version);
}

// NSO Build ID (header offset 0x40) of main for Yoshi's Crafted World 1.0.1 (v65536), the only build the generated
// code, patch offsets and runtime tables match. An exefs/main with another Build ID is refused with the localized
// unsupported build error before the slow generate and compile steps. The full message is in the locale table
// (UI_ERR_UNSUPPORTED_BUILD / err.unsupported_build in runtime/ui_locale.h).
static const unsigned char SUPPORTED_MAIN_BUILD_ID[16] = {
    0x44, 0xae, 0x9f, 0xd1, 0x28, 0x97, 0xc7, 0x02, 0x8b, 0xdc, 0x39, 0x3b, 0xb0, 0xd8, 0x33, 0xd3};

static int check_build_id(const Game *g) {
    const char *path = P("work/extract/%s/v%ld/exefs/main", g->update_id, g->version);
    unsigned char head[0x50];
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    size_t got = io ? SDL_ReadIO(io, head, sizeof head) : 0;
    if (io) SDL_CloseIO(io);
    if (got == sizeof head && !memcmp(head, "NSO0", 4) &&
        !memcmp(head + 0x40, SUPPORTED_MAIN_BUILD_ID, sizeof SUPPORTED_MAIN_BUILD_ID))
        return 0;
    char hex[33] = "";
    if (got == sizeof head)
        for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", head[0x40 + i]);
    ui_log("exefs/main Build ID %s is not supported", hex[0] ? hex : "(unreadable)");
    return fail_kind(FK_GAME,
                     "Unsupported game build ID. CraftedRecomp requires Yoshi's Crafted World Update 1.0.1 (v65536).",
                     ui_text(UI_ERR_UNSUPPORTED_BUILD));
}

// What an install puts into game/ from the build, and what an update takes of the new launcher. On Linux the game
// carries SDL3, libvpx and Opus with their licences (tools/build_game.py BUNDLED_SOS, BUNDLED_LICENSES), and the
// launcher its SDL3 (installer/build_launcher.py).
#ifdef _WIN32
static const char *const GAME_FILES[] = {GAME_EXE, "SDL3.dll", "libiconv-2.dll", NULL};
static const char *const LAUNCHER_FILES[] = {LAUNCHER_EXE, "SDL3.dll", "libiconv-2.dll", "README.txt", NULL};
#else
static const char *const GAME_FILES[] = {GAME_EXE,           "libSDL3.so.0",        "libvpx.so.9",
                                         "libopus.so.0",     "licenses/SDL3.txt",   "licenses/libvpx.txt",
                                         "licenses/opus.txt", NULL};
static const char *const LAUNCHER_FILES[] = {LAUNCHER_EXE, "libSDL3.so.0", "README.txt", NULL};
#endif

// The instruction set to build the game for, from what this CPU can run, not from how the launcher itself was
// compiled: AVX2, FMA and BMI2 for the x86-64-v3 target, else SSE4.2 and POPCNT for x86-64-v2, else plain x86-64.
// The compiler's CPU model asks CPUID at run time (the same builtins as runtime/main.c check_cpu), so an older CPU
// is never handed a -march it would fault on.
static const char *build_arch(void) {
#if defined(__x86_64__) || defined(_M_X64)
#if defined(__clang__) || defined(__GNUC__)
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") && __builtin_cpu_supports("bmi2"))
        return "x86-64-v3";
    if (__builtin_cpu_supports("sse4.2") && __builtin_cpu_supports("popcnt"))
        return "x86-64-v2";
    return "x86-64";
#else
    // A compiler without the CPU model builtins (MSVC): the x86-64 baseline runs everywhere.
    return "x86-64";
#endif
#else
    // Not x86-64: let the compiler pick this machine's instruction set.
    return "native";
#endif
}

// Builds the game from versions/<ver>/ into work/, then commits it into game/ (and, with stage, a new launcher).
static int build_and_install(const char *ver, int first, int total, const char *launcher_stage, const char *prev,
                             int *precompile_out, int skip_extract) {
    Game g;
    if (read_game(ver, &g)) return -1;
    // Clean up leftovers from a previously cancelled run before starting.
    remove_tree(P("game/.stage"));
    remove_tree(P(".stage"));
    remove_tree(P("work/extract/%s/v%ld.partial", g.update_id, g.version));
    int i = first;
    step(i++, total, ui_text(UI_STEP_CHECK_SPACE));
    kill_point("step:check");
    if (preflight(&g, skip_extract)) return -1;
    // Remove build.version only once preflight passes so a cancelled build never looks complete.
    SDL_RemovePath(P("game/build.version"));

    step(i++, total, ui_text(UI_STEP_TOOLCHAIN));
    kill_point("step:toolchain");
    char tc[PATH_CAP];
    if (ensure_toolchain(ver, tc, sizeof tc)) return -1;
    int changed = 0;
    mkdirs(P("work"));
    if (sync_tree(P("versions/%s", ver), P("work/src"), &changed)) return fail(ui_text(UI_ERR_SYNC), SDL_GetError());
    ui_log("work/src synced from versions/%s: %d files changed", ver, changed);
    if (!skip_extract && write_extract_config()) return -1;

    char exefs[PATH_CAP], romfs[PATH_CAP], gen[PATH_CAP], out[PATH_CAP], cfg[PATH_CAP];
    str_copy(exefs, sizeof exefs, P("work/extract/%s/v%ld/exefs", g.update_id, g.version));
    str_copy(romfs, sizeof romfs, P("work/extract/%s/v%ld/romfs", g.update_id, g.version));
    str_copy(gen, sizeof gen, P("work/generated/%s-v%ld", g.update_id, g.version));
    str_copy(out, sizeof out, P("work/build/%s-v%ld", g.update_id, g.version));
    str_copy(cfg, sizeof cfg, P("work/extract.toml"));
    Tail t = {0};

    step(i++, total, ui_text(UI_STEP_CHECK_FILES));
    kill_point("step:exefs");
    if (!skip_extract) {
        int failed = run_py(tc, ui_text(UI_WHAT_CHECK_FILES), "tools/extract.py",
                            (const char *[]){"--config", cfg, "--no-romfs", NULL}, PK_NONE, g.romfs_bytes, &t, NULL);
        if (failed && !dir_exists(P("work/extract/%s/v%ld", g.update_id, g.version)) &&
            dir_exists(P("work/extract/%s", g.update_id))) {
            // Another version of the update also fails the hash check; the version is what the player needs to hear.
            SDL_LockMutex(g_status.mu);
            g_status.failed = 0;
            SDL_UnlockMutex(g_status.mu);
            g_fail_kind = FK_NONE;
            return check_version(&g);
        }
        if (failed) return -1;
    } else {
        ui_log("reusing extracted 1.0.1 files in work/extract/%s/v%ld", g.update_id, g.version);
    }
    if (check_version(&g)) return -1;
    if (check_build_id(&g)) return -1;

    step(i++, total, ui_text(UI_STEP_EXTRACT));
    kill_point("step:extract");
    if (!skip_extract) {
        t.n = 0;
        char partial[PATH_CAP];
        str_copy(partial, sizeof partial, P("work/extract/%s/v%ld.partial/romfs", g.update_id, g.version));
        if (run_py(tc, ui_text(UI_WHAT_EXTRACT), "tools/extract.py", (const char *[]){"--config", cfg, NULL}, PK_EXTRACT,
                   g.romfs_bytes, &t, partial))
            return -1;
    } else {
        ui_log("extraction skipped: using existing RomFS");
    }

    step(i++, total, ui_text(UI_STEP_GENERATE));
    kill_point("step:generate");
    t.n = 0;
    if (run_py(tc, ui_text(UI_WHAT_GENERATOR), "recomp/gen.py",
               (const char *[]){"--exefs", exefs, "--out", gen, "--fpnative", "--v-trust", NULL}, PK_GEN,
               g.romfs_bytes, &t, NULL))
        return -1;

    step(i++, total, ui_text(UI_STEP_COMPILE));
    kill_point("step:compile");
    const char *arch = build_arch();
    ui_log("build target architecture: %s (from this CPU's features)", arch);
    t.n = 0;
    if (run_py(tc, ui_text(UI_WHAT_COMPILE), "tools/build_game.py",
               (const char *[]){"--gen", gen, "--out", out, "--exefs", exefs, "--romfs", romfs, "--arch", arch, NULL},
               PK_NINJA, g.romfs_bytes, &t, NULL))
        return -1;

    step(i++, total, ui_text(UI_STEP_TRANSLATOR));
    kill_point("step:translator");
    // Prebuilt in the release: building it takes the .NET SDK and MSVC (docs/architecture.md, Launcher).
    const char *xl = P("versions/%s/xlate/" XLATE_EXE, ver), *xid = P("versions/%s/xlate/CraftedRecomp_xlate.id", ver);
    if (!file_exists(xl) || !file_exists(xid)) return fail(ui_text(UI_ERR_NO_TRANSLATOR), ver);
    ui_log("translator from versions/%s/xlate", ver);

    step(i++, total, ui_text(UI_STEP_INSTALLING));
    kill_point("step:install");
    remove_tree(P("game/.stage"));
    remove_tree(P(".stage"));
    mkdirs(P("game/.stage"));
    struct {
        char from[PATH_CAP], to[PATH_CAP];
    } files[16];
    int nf = 0;
    for (int k = 0; GAME_FILES[k]; k++) {
        path_join(files[nf].from, PATH_CAP, out, GAME_FILES[k]);
        snprintf(files[nf++].to, PATH_CAP, "game/%s", GAME_FILES[k]);
    }
    str_copy(files[nf].from, PATH_CAP, xl);
    str_copy(files[nf++].to, PATH_CAP, "game/" XLATE_EXE);
    str_copy(files[nf].from, PATH_CAP, xid);
    str_copy(files[nf++].to, PATH_CAP, "game/CraftedRecomp_xlate.id");
    if (launcher_stage) {
        for (int k = 0; LAUNCHER_FILES[k]; k++) {
            path_join(files[nf].from, PATH_CAP, launcher_stage, LAUNCHER_FILES[k]);
            if (!file_exists(files[nf].from)) continue;
            str_copy(files[nf++].to, PATH_CAP, LAUNCHER_FILES[k]);
        }
    }
    Buf j = {0};
    buf_printf(&j, "# Written by the launcher: the moves that install version %s. Finished on the next start if "
                   "they were stopped.\n",
               ver);
    for (int k = 0; k < nf; k++) {
        char staged[PATH_CAP];
        const char *name = strrchr(files[k].to, '/') ? strrchr(files[k].to, '/') + 1 : files[k].to;
        snprintf(staged, sizeof staged, "%s/%s", strncmp(files[k].to, "game/", 5) ? ".stage" : "game/.stage", name);
        if (copy_file(files[k].from, P("%s", staged))) {
            buf_free(&j);
            return fail(ui_text(UI_ERR_COPY), files[k].from);
        }
        // A copy is not executable on Linux: the programs get their mode back before they are moved into place.
        if ((!strcmp(name, GAME_EXE) || !strcmp(name, XLATE_EXE) || !strcmp(name, LAUNCHER_EXE)) &&
            plat_make_executable(P("%s", staged))) {
            buf_free(&j);
            return fail(ui_text(UI_ERR_CHMOD), staged);
        }
        // The folder a move goes into (game/licenses/ on Linux) must be there before the journal runs.
        char parent[PATH_CAP];
        str_copy(parent, sizeof parent, P("%s", files[k].to));
        *strrchr(parent, '/') = 0;
        mkdirs(parent);
        buf_printf(&j, "move\t%s\t%s\n", staged, files[k].to);
    }
    buf_printf(&j, "current\t%s\n", ver);
    if (prev && prev[0]) buf_printf(&j, "previous\t%s\n", prev);
    kill_point("step:commit");
    int rc = write_file_atomic(P("update.journal"), j.s, j.n);   // the commit point
    buf_free(&j);
    if (rc) return fail(ui_text(UI_ERR_WRITE_JOURNAL));
    ui_log("committed version %s", ver);
    if (apply_journal() < 0) return -1;
    mkdirs(P("profile"));

    // Optional shader precompilation, then the pipeline prewarm (only when there is something to prewarm from: a
    // finished precompilation or an existing profile/pipeline-keys.bin).
    step(i++, total, ui_text(UI_STEP_PRECOMPILE));
    kill_point("step:precompile");
    int pre = precompile_shaders(tc, &g, romfs);
    if (precompile_out) *precompile_out = pre;

    step(i++, total, ui_text(UI_STEP_PREWARM));
    kill_point("step:prewarm");
    if (pre == PRECOMPILE_OK || file_exists(P("profile/pipeline-keys.bin")))
        prewarm_pipelines(exefs, romfs);
    else
        ui_log("pipeline prewarm skipped: no pipeline-keys.bin yet");
    char bv[80];
    int bvn = snprintf(bv, sizeof bv, "%s\n", ver);
    if (bvn > 0 && write_file_atomic(P("game/build.version"), bv, (size_t)bvn))
        return fail("cannot write game/build.version");
    return 0;
}

static int do_install(void) {
    char prev[64];
    read_current(prev, sizeof prev, NULL, 0);
    if (!dir_exists(P("versions/%s", g_version)))
        return fail(ui_text(UI_ERR_NO_VERSIONS), g_version);
    int pre = PRECOMPILE_FAILED;
    if (build_and_install(g_version, 1, 10, NULL, NULL, &pre, 0)) return -1;
    int dlss = is_recomp_launcher() ? 0 : ensure_dlss();
    SDL_LockMutex(g_status.mu);
    snprintf(g_status.notice, sizeof g_status.notice, "%s",
             ui_text(pre == PRECOMPILE_SKIPPED ? UI_NOTICE_INSTALLED_SKIPPED
                     : dlss ? UI_NOTICE_INSTALLED_NO_DLSS : UI_NOTICE_INSTALLED));
    SDL_UnlockMutex(g_status.mu);
    return 0;
}

// ---- update

static int check_latest_url(const char *url, char *ver, size_t cap, Json **release, int quiet) {
    if (!quiet) ui_log("checking %s", url);
    Json *rel = get_json_ex(url, quiet);
    if (!rel) return -1;
    const char *tag = json_str(rel, "tag_name");
    if (!tag) {
        json_free(rel);
        if (quiet) {
            launcher_log("update check: latest release has no tag");
            return -1;
        }
        return fail(ui_text(UI_ERR_LATEST_NO_TAG));
    }
    str_copy(ver, cap, tag[0] == 'v' ? tag + 1 : tag);
    SDL_LockMutex(g_status.mu);
    str_copy(g_status.latest, sizeof g_status.latest, ver);
    int available = version_cmp(ver, g_version) > 0;
    g_status.update_available = available;
    // Startup check: show the notice only if the player has not started anything and there is no notice yet.
    if (quiet && available && g_status.running == TASK_NONE && !g_status.failed && !g_status.notice[0])
        snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_VERSION_AVAILABLE), ver);
    SDL_UnlockMutex(g_status.mu);
    if (quiet) {
        if (available) launcher_log("update check: version %s is available (using %s)", ver, g_version);
        else launcher_log("update check: up to date (%s)", g_version);
    } else {
        ui_log("latest release %s, this folder %s", ver, g_version);
    }
    *release = rel;
    return 0;
}

static int check_latest(char *ver, size_t cap, Json **release) {
    char url[1024];
    repo_url(url, sizeof url, "releases/latest%s", "");
    return check_latest_url(url, ver, cap, release, 0);
}

static int SDLCALL auto_check_thread(void *arg) {
    char *url = arg;
    char ver[64];
    Json *rel = NULL;
    if (!check_latest_url(url, ver, sizeof ver, &rel, 1)) json_free(rel);
    SDL_free(url);
    return 0;
}

// Called from the window once at startup: asks GitHub for the latest release without showing a task, progress or
// error. Offline or an API failure only writes a line to logs/launcher.log; a newer tag lights up the usual
// Update Available badge, Install Update card and "Version X is available. Install it before playing." notice, and
// blocks Play until the update is installed.
void task_check_auto(void) {
    static int started;
    if (started) return;
    started = 1;
    if (is_recomp_launcher()) {
        launcher_log("update check: disabled under RecompLauncher");
        return;
    }
    char url[1024];
    repo_url(url, sizeof url, "releases/latest%s", "");
    char *arg = SDL_strdup(url);
    if (!arg) return;
    SDL_Thread *t = SDL_CreateThread(auto_check_thread, "update-check", arg);
    if (!t) {
        launcher_log("update check: could not start the background check");
        SDL_free(arg);
        return;
    }
    SDL_DetachThread(t);
}

static int do_check(void) {
    step(1, 1, ui_text(UI_STEP_CHECK_UPDATES));
    if (is_recomp_launcher()) {
        launcher_log("self-update disabled under RecompLauncher");
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, "%s", ui_text(UI_UPDATES_BY_RECOMPLAUNCHER));
        SDL_UnlockMutex(g_status.mu);
        return 0;
    }
    char ver[64];
    Json *rel = NULL;
    if (check_latest(ver, sizeof ver, &rel)) return -1;
    json_free(rel);
    SDL_LockMutex(g_status.mu);
    if (g_status.update_available)
        snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_VERSION_AVAILABLE), ver);
    else snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_UP_TO_DATE), g_version);
    SDL_UnlockMutex(g_status.mu);
    return 0;
}

// A user who has not installed the game yet can still move to a newer launcher before installing: the release zip's
// top-level launcher files and versions/<ver> are already unpacked, so a journal swaps the launcher in place and the
// new version starts ready to install with its own toolchain. The game, profile and launcher.toml are untouched.
static int install_launcher_only(const char *ver, const char *stage) {
    step(4, 4, ui_text(UI_STEP_UPDATE_LAUNCHER));
    kill_point("step:launcher");
    remove_tree(P(".stage"));
    mkdirs(P(".stage"));
    int n = 0;
    char **list = SDL_GlobDirectory(stage, "*", 0, &n);
    if (!list) return fail(ui_text(UI_ERR_CANNOT_LIST), stage, SDL_GetError());
    Buf j = {0};
    buf_printf(&j, "# Written by the launcher: the moves that update the launcher to %s before its first install.\n", ver);
    int moved = 0;
    for (int i = 0; i < n; i++) {
        char from[PATH_CAP];
        path_join(from, sizeof from, stage, list[i]);
        if (file_exists(from)) {
            char staged[PATH_CAP], to[PATH_CAP];
            snprintf(staged, sizeof staged, ".stage/%s", list[i]);
            snprintf(to, sizeof to, "%s", list[i]);
            if (copy_file(from, P("%s", staged))) {
                SDL_free(list);
                buf_free(&j);
                return fail(ui_text(UI_ERR_COPY), from);
            }
            if ((!strcmp(list[i], LAUNCHER_EXE) || !strcmp(list[i], XLATE_EXE)) &&
                plat_make_executable(P("%s", staged))) {
                SDL_free(list);
                buf_free(&j);
                return fail(ui_text(UI_ERR_CHMOD), staged);
            }
            buf_printf(&j, "move\t%s\t%s\n", staged, to);
            moved++;
        }
    }
    SDL_free(list);
    if (!moved) {
        buf_free(&j);
        return fail(ui_text(UI_ERR_NO_LAUNCHER_FILES), stage);
    }
    buf_printf(&j, "current\t%s\nprevious\t%s\n", ver, g_version);
    int rc = write_file_atomic(P("update.journal"), j.s, j.n);
    buf_free(&j);
    if (rc) return fail(ui_text(UI_ERR_WRITE_JOURNAL));
    if (apply_journal() < 0) return -1;
    return 0;
}

static int do_update(void) {
    if (is_recomp_launcher()) {
        launcher_log("self-update disabled under RecompLauncher");
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, "%s", ui_text(UI_UPDATES_BY_RECOMPLAUNCHER));
        SDL_UnlockMutex(g_status.mu);
        return 0;
    }
    const int total = 13;
    step(1, total, ui_text(UI_STEP_CHECK_UPDATES));
    kill_point("step:update-check");
    char ver[64];
    Json *rel = NULL;
    if (check_latest(ver, sizeof ver, &rel)) return -1;
    if (version_cmp(ver, g_version) <= 0) {
        json_free(rel);
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_UP_TO_DATE), g_version);
        SDL_UnlockMutex(g_status.mu);
        return 0;
    }
    // release.json names each asset's SHA-256; nothing downloaded is used before it matches.
    const char *manifest_url = asset_url(rel, "release.json");
    char zipname[160];
    snprintf(zipname, sizeof zipname, RELEASE_ZIP_PREFIX "-%s-" PLAT_NAME ".zip", ver);
    const char *zip_url = asset_url(rel, zipname);
    if (!manifest_url || !zip_url) {
        json_free(rel);
        return fail(ui_text(UI_ERR_RELEASE_ASSETS), ver, zipname);
    }
    char murl[1024], zurl[1024];
    str_copy(murl, sizeof murl, manifest_url);
    str_copy(zurl, sizeof zurl, zip_url);
    json_free(rel);
    Json *man = get_json(murl);
    if (!man) return -1;
    const char *mver = json_str(man, "version");
    Json *asset = json_get(json_get(man, "assets"), zipname);
    const char *sha = json_str(asset, "sha256");
    Json *size = json_get(asset, "size");
    if (!mver || strcmp(mver, ver) || !sha) {
        json_free(man);
        return fail(ui_text(UI_ERR_RELEASE_MISMATCH), ver, zipname);
    }
    char sha_copy[80];
    str_copy(sha_copy, sizeof sha_copy, sha);
    uint64_t zsize = size ? (uint64_t)size->num : 0;
    json_free(man);

    step(2, total, ui_text(UI_STEP_DOWNLOADING));
    kill_point("step:download");
    mkdirs(P("downloads"));
    char zip[PATH_CAP];
    str_copy(zip, sizeof zip, P("downloads/%s", zipname));
    char hex[65] = "";
    if (!(file_exists(zip) && !sha256_file(zip, hex) && !strcmp(hex, sha_copy)))
        if (download(zurl, zip, sha_copy, zsize)) return -1;

    step(3, total, ui_text(UI_STEP_UNPACKING));
    kill_point("step:unpack");
    char stage[PATH_CAP], err[512];
    str_copy(stage, sizeof stage, P("downloads/stage-%s", ver));
    remove_tree(stage);
    if (unzip(zip, stage, zip_progress, err, sizeof err)) return fail("%s", err);
    char staged_ver[PATH_CAP], launcher[PATH_CAP];
    snprintf(staged_ver, sizeof staged_ver, "%s/versions/%s", stage, ver);
    snprintf(launcher, sizeof launcher, "%s/" LAUNCHER_EXE, stage);
    if (!dir_exists(staged_ver) || !file_exists(launcher)) return fail(ui_text(UI_ERR_ZIP_CONTENT), zipname, ver);
    remove_tree(P("versions/%s", ver));
    mkdirs(P("versions"));
    if (plat_rename(staged_ver, P("versions/%s", ver))) {
        // Different drives or a folder rename refused: copy instead.
        if (copy_tree(staged_ver, P("versions/%s", ver))) return fail(ui_text(UI_ERR_PUT_VERSIONS), ver);
    }
    if (!tasks_installed()) {
        if (install_launcher_only(ver, stage)) return -1;
        remove_tree(stage);
        SDL_RemovePath(zip);
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_LAUNCHER_UPDATED), ver);
        g_status.restart = 1;
        g_status.update_available = 0;
        SDL_UnlockMutex(g_status.mu);
        return 0;
    }
    char prev[64];
    str_copy(prev, sizeof prev, g_version);
    int pre = PRECOMPILE_FAILED;
    if (build_and_install(ver, 4, total, stage, prev, &pre, 0)) return -1;
    remove_tree(stage);
    SDL_RemovePath(zip);
    int dlss = ensure_dlss();
    SDL_LockMutex(g_status.mu);
    snprintf(g_status.notice, sizeof g_status.notice, ui_text(UI_NOTICE_UPDATED), ver,
             pre == PRECOMPILE_SKIPPED ? ui_text(UI_UPDATED_SKIPPED)
             : dlss                    ? ui_text(UI_UPDATED_NO_DLSS)
                                       : "");
    g_status.restart = 1;
    g_status.update_available = 0;
    SDL_UnlockMutex(g_status.mu);
    return 0;
}

// ---- play

static int do_play(void) {
    step(1, 1, ui_text(UI_STATUS_PLAYING));
    SDL_LockMutex(g_status.mu);
    int pending = g_status.update_available;
    char latest[64];
    str_copy(latest, sizeof latest, g_status.latest);
    SDL_UnlockMutex(g_status.mu);
    if (pending && !is_recomp_launcher()) {
        if (latest[0]) return fail(ui_text(UI_ERR_NO_UPDATE_BEFORE_PLAY_VER), latest);
        return fail(ui_text(UI_ERR_NO_UPDATE_BEFORE_PLAY));
    }
    Game g;
    if (read_game(g_version, &g)) return -1;
    if (!tasks_installed()) return fail(ui_text(UI_ERR_NOT_INSTALLED));
    const char *args[48];
    int n = 0;
    char exefs[PATH_CAP], romfs[PATH_CAP], profile[PATH_CAP];
    str_copy(exefs, sizeof exefs, P("work/extract/%s/v%ld/exefs", g.update_id, g.version));
    str_copy(romfs, sizeof romfs, P("work/extract/%s/v%ld/romfs", g.update_id, g.version));
    str_copy(profile, sizeof profile, P("profile"));
    mkdirs(profile);
    args[n++] = "--exefs", args[n++] = exefs, args[n++] = "--romfs", args[n++] = romfs;
    args[n++] = "--profile", args[n++] = profile;
    for (int i = 0; g_game_args[i] && n < 47; i++) args[n++] = g_game_args[i];
    args[n] = NULL;
    if (!is_recomp_launcher() && ensure_dlss()) {
        SDL_LockMutex(g_status.mu);
        snprintf(g_status.notice, sizeof g_status.notice, "%s", ui_text(UI_NOTICE_DLSS_DL_FAILED));
        SDL_UnlockMutex(g_status.mu);
    }
    char exe[PATH_CAP];
    str_copy(exe, sizeof exe, P("game/" GAME_EXE));
    ui_log("starting %s", exe);
    long long code = 0;
    int spawn_rc = is_recomp_launcher() ? plat_spawn_attached(exe, args, P("game"), &code)
                                        : plat_spawn_detached(exe, args, P("game"), 1, &code);
    if (spawn_rc) return fail(ui_text(UI_ERR_START_GAME), exe);
    ui_log("the game exited with code %lld", code);
    if (code == 0) return 0;
    // The game's own log says why; show its last lines.
    size_t len = 0;
    char *log = read_file(P("game/logs/yoshi_game.log"), &len);
    const char *from = log ? log + len : NULL;
    for (int lines = 0; log && from > log && lines < 13;)
        if (*--from == '\n') lines++;
    if (from && *from == '\n') from++;
    char msg[1600];
    snprintf(msg, sizeof msg, ui_text(UI_ERR_GAME_EXIT), code, (unsigned long long)code & 0xffffffffull,
             from ? from : ui_text(UI_NO_LOG));
    free(log);
    return fail("%s", msg);
}

int task_prepare(void) {
    g_prepare_mode = 1;
    g_fail_kind = FK_NONE;
    g_fail_reason[0] = 0;
    g_prepare_last_p = -1.0f;
    g_prepare_last_step = -1;
    settings_load(&g_settings, g_settings_path);
    if (g_cli_has_game) str_copy(g_settings.base, sizeof g_settings.base, g_cli_game);
    if (g_cli_has_updates) {
        g_settings.update_count = g_cli_update_count;
        for (int i = 0; i < g_cli_update_count; i++)
            str_copy(g_settings.updates[i], PATH_CAP, g_cli_updates[i]);
    }
    if (g_cli_has_keys) str_copy(g_settings.keys, sizeof g_settings.keys, g_cli_keys);
    mkdirs(P("logs"));
    g_task_log = plat_fopen_shared(P("logs/task.log"), "w");
    launcher_log("task prepare started (version %s)", g_version);
    prepare_progress(0.01f, "Checking installation");

    Game g;
    if (read_game(g_version, &g)) {
        char line[1200];
        snprintf(line, sizeof line, "Missing or unreadable game metadata for version %s.", g_version);
        prepare_write_line(line);
        if (g_task_log) fclose(g_task_log);
        g_task_log = NULL;
        g_prepare_mode = 0;
        return 1;
    }

    char built_ver[64];
    read_build_version(built_ver, sizeof built_ver);
    int have_ext = have_extracted_101(&g);
    if (file_exists(P("game/" GAME_EXE)) && file_exists(P("game/" XLATE_EXE)) && have_ext &&
        !strcmp(built_ver, g_version)) {
        ui_log("prepare: version %s is already built", g_version);
        prepare_progress(1.0f, "Already built");
        if (g_task_log) fclose(g_task_log);
        g_task_log = NULL;
        g_prepare_mode = 0;
        return 0;
    }

    int skip_extract = !g_settings.base[0] && have_ext;
    if (!g_settings.base[0] && !have_ext) {
        const char *msg = "No game file or extracted copy was provided. Select your copy of Yoshi's Crafted World.";
        ui_log("wrong-input game %s", msg);
        char line[512];
        snprintf(line, sizeof line, "wrong-input game %s", msg);
        prepare_write_line(line);
        if (g_task_log) fclose(g_task_log);
        g_task_log = NULL;
        g_prepare_mode = 0;
        return 1;
    }

    int pre = PRECOMPILE_FAILED;
    int rc = build_and_install(g_version, 1, 10, NULL, NULL, &pre, skip_extract);
    if (rc) {
        const char *reason = g_fail_reason[0] ? g_fail_reason : g_status.error;
        if (!reason[0]) reason = "Setup failed. Check logs/task.log for details.";
        char line[1200];
        if (g_fail_kind == FK_GAME) snprintf(line, sizeof line, "wrong-input game %s", reason);
        else if (g_fail_kind == FK_UPDATE) snprintf(line, sizeof line, "wrong-input update %s", reason);
        else if (g_fail_kind == FK_KEYS) snprintf(line, sizeof line, "wrong-input keys %s", reason);
        else snprintf(line, sizeof line, "%s", reason);
        prepare_write_line(line);
        if (g_task_log) fclose(g_task_log);
        g_task_log = NULL;
        g_prepare_mode = 0;
        return 1;
    }
    prepare_progress(1.0f, "Ready to play");
    launcher_log("task prepare done");
    if (g_task_log) fclose(g_task_log);
    g_task_log = NULL;
    g_prepare_mode = 0;
    return 0;
}

int task_play_direct(void) {
    if (!tasks_installed()) {
        const char *msg = "The game has not been built yet. Run Easy Setup first.";
        launcher_log("play direct: %s", msg);
        prepare_write_line(msg);
        return 20;
    }
    Game g;
    if (read_game(g_version, &g)) {
        prepare_write_line("Missing or unreadable versions/<version>/game.json.");
        return 1;
    }
    char exefs[PATH_CAP], romfs[PATH_CAP], profile[PATH_CAP];
    str_copy(exefs, sizeof exefs, P("work/extract/%s/v%ld/exefs", g.update_id, g.version));
    str_copy(romfs, sizeof romfs, P("work/extract/%s/v%ld/romfs", g.update_id, g.version));
    str_copy(profile, sizeof profile, P("profile"));
    mkdirs(profile);
    const char *args[48];
    int n = 0;
    args[n++] = "--exefs", args[n++] = exefs;
    args[n++] = "--romfs", args[n++] = romfs;
    args[n++] = "--profile", args[n++] = profile;
    for (int i = 0; g_game_args[i] && n < 47; i++) args[n++] = g_game_args[i];
    args[n] = NULL;
    char exe[PATH_CAP];
    str_copy(exe, sizeof exe, P("game/" GAME_EXE));
    launcher_log("play direct: starting %s", exe);
    long long code = 0;
    int spawn_rc = is_recomp_launcher() ? plat_spawn_attached(exe, args, P("game"), &code)
                                        : plat_spawn_detached(exe, args, P("game"), 1, &code);
    if (spawn_rc) {
        prepare_write_line("Could not start game/yoshi_game.exe.");
        return 1;
    }
    launcher_log("play direct: exited with code %lld", code);
    return (int)code;
}

// ---- task plumbing

static const char *task_name(TaskKind k) {
    return k == TASK_INSTALL ? "install" : k == TASK_UPDATE ? "update" : k == TASK_CHECK ? "check"
           : k == TASK_DLSS  ? "dlss"
                             : "play";
}

int task_run(TaskKind kind) {
    SDL_LockMutex(g_status.mu);
    g_status.running = kind;
    g_status.failed = 0;
    g_status.error[0] = g_status.notice[0] = g_status.step[0] = 0;
    g_status.step_i = g_status.step_n = 0;
    g_status.frac = -1;
    SDL_UnlockMutex(g_status.mu);
    settings_load(&g_settings, g_settings_path);
    if (kind == TASK_INSTALL || kind == TASK_UPDATE) {
        mkdirs(P("logs"));
        g_task_log = plat_fopen_shared(P("logs/task.log"), "w");
    }
    launcher_log("task %s started (version %s)", task_name(kind), g_version);
    int rc = kind == TASK_INSTALL ? do_install()
             : kind == TASK_UPDATE ? do_update()
             : kind == TASK_CHECK  ? do_check()
             : kind == TASK_DLSS   ? do_dlss()
                                   : do_play();
    launcher_log("task %s %s", task_name(kind), rc ? "failed" : "done");
    if (rc) launcher_log("%s", g_status.error);
    if (g_task_log) fclose(g_task_log);
    g_task_log = NULL;
    SDL_LockMutex(g_status.mu);
    g_status.running = TASK_NONE;
    SDL_UnlockMutex(g_status.mu);
    return rc;
}

static int SDLCALL thread_main(void *kind) {
    task_run((TaskKind)(intptr_t)kind);
    return 0;
}

int task_start(TaskKind kind) {
    if (g_status.running) return -1;
    task_wait();
    g_status.running = kind;   // before the thread runs, so a second click does nothing
    g_thread = SDL_CreateThread(thread_main, "task", (void *)(intptr_t)kind);
    return g_thread ? 0 : -1;
}

void task_wait(void) {
    if (g_thread) SDL_WaitThread(g_thread, NULL);
    g_thread = NULL;
}

int relaunch(void) {
    char exe[PATH_CAP];
    path_join(exe, sizeof exe, g_dir, LAUNCHER_EXE);
    // The new launcher waits for us to end (main, --after): while we run, our log is open, so it could not rotate it,
    // and our exe and DLLs are loaded, so its cleanup could not remove them as *.old.
    char pid[24];
    SDL_snprintf(pid, sizeof pid, "%lu", plat_pid());
    const char *args[] = {"--after", pid, NULL};
    return plat_spawn_detached(exe, args, g_dir, 0, NULL);
}
