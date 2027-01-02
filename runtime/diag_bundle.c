// Diagnostic report bundle ("Report a problem"): a small ZIP with system info, sanitized settings and redacted logs.
//
// Strict whitelist inside the archive:
//   system_info.txt          version, OS, CPU, RAM, GPU, Vulkan driver, VRAM, display and active graphics settings
//   settings.ini             sanitized copy of <profile>/settings.ini (path and key lines dropped, user names redacted)
//   logs/<filename>          recent .log and .txt files (tail capped to 512 KiB each, at most 8, user names redacted)
//   README_ATTACH.txt        English and Spanish instructions for attaching the archive to a GitHub issue
// Game files (romfs, exefs, .nsp, .xci, game executables), saves, prod.keys and binary caches are never read or added.
//
// The archive is written as a standard ZIP with stored entries (APPNOTE 6.3, method 0) and CRC-32 from zlib. Stored
// entries need no compression code and keep the writer small; the whole archive (a few MiB at most) is built in memory
// and written atomically.
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif
#else
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <cpuid.h>
#endif

#include "audio.h"
#include "cfg.h"
#include "cfg_defaults.h"
#include "diag_bundle.h"
#include "frame_pace.h"
#include "game_profile.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "mod_loader.h"
#include "ov.h"
#include "platform/platform.h"
#include "vk.h"

#ifndef RT_CPU_LEVEL
#define RT_CPU_LEVEL 0
#endif

#if defined(__x86_64__) || defined(_M_X64)
#define DIAG_ARCH "x86-64"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define DIAG_ARCH "arm64"
#else
#define DIAG_ARCH "unknown"
#endif

#define DIAG_ZIP_MAX_ENTRIES 16
#define DIAG_LOG_MAX_FILES 8
#define DIAG_LOG_MAX_BYTES (512u * 1024u)
#define DIAG_LOG_NAME_MAX 192
#define DIAG_LOG_CAND_MAX 48

// tests/diag_bundle_test.py links diag_bundle.c without mod_loader.c: weak references let that build report
// mods: off when the loader is absent, while the game links the real loader (mod_loader.c) and reports its state.
extern int mod_loader_enabled(void) __attribute__((weak));
extern int mod_loader_count(void) __attribute__((weak));
extern const char *mod_loader_name(int index) __attribute__((weak));
extern void audio_sdl_health(AudioHealth *out) __attribute__((weak));
extern void audio_mixer_health(AudioHealth *out) __attribute__((weak));
extern void audout_health(AudioHealth *out) __attribute__((weak));
extern const char *vk_mem_low_vram_reason(void) __attribute__((weak));

// ---------------------------------------------------------------- growable byte buffer

typedef struct {
    uint8_t *p;
    size_t n, cap;
} Buf;

static void buf_free(Buf *b) {
    free(b->p);
    b->p = NULL;
    b->n = b->cap = 0;
}

static int buf_reserve(Buf *b, size_t extra) {
    if (extra > SIZE_MAX - b->n) return 0;
    size_t need = b->n + extra;
    if (need <= b->cap) return 1;
    size_t cap = b->cap ? b->cap : 4096;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    uint8_t *q = realloc(b->p, cap);
    if (!q) return 0;
    b->p = q;
    b->cap = cap;
    return 1;
}

static int buf_add(Buf *b, const void *data, size_t n) {
    if (!buf_reserve(b, n)) return 0;
    if (n) memcpy(b->p + b->n, data, n);
    b->n += n;
    return 1;
}

static int buf_str(Buf *b, const char *s) { return buf_add(b, s, strlen(s)); }

static int buf_putc(Buf *b, char c) { return buf_add(b, &c, 1); }

static int buf_fmt(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int buf_fmt(Buf *b, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    if ((size_t)n >= sizeof tmp) n = (int)sizeof tmp - 1;
    return buf_add(b, tmp, (size_t)n);
}

// ---------------------------------------------------------------- text redaction

static int ascii_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int ascii_upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static int ci_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (ascii_lower((unsigned char)*a) != ascii_lower((unsigned char)*b)) return 0;
    return *a == 0 && *b == 0;
}

// Length of lit when it matches s[0..rem) without ASCII case, else 0.
static int ci_match(const uint8_t *s, size_t rem, const char *lit) {
    size_t k = 0;
    for (; lit[k]; k++) {
        if (k >= rem) return 0;
        if (ascii_lower(s[k]) != ascii_lower((unsigned char)lit[k])) return 0;
    }
    return (int)k;
}

static int ascii_alnum(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int username_char(unsigned char c) {
    return ascii_alnum(c) || c == '_' || c == '-' || c == '.';
}

static int username_delim(unsigned char c) {
    return c == '/' || c == '\\' || c == '"' || c == '\'' || c == '<' || c == '>' || c == '|' || c == '?' || c == '*' ||
           c == ':' || c == ' ' || c == '\t' || c == '\r' || c == '\n' || c < 0x20;
}

// Appends in[0..n) to out with Windows user folders replaced by %USERPROFILE%:
//   C:\Users\<name>... / C:/Users/<name>... / C:\Documents and Settings\<name>...
// plus an exact, case-insensitive match of the USERPROFILE environment variable (which also covers user names with
// spaces). Only the folder prefix is replaced; the separator after the user name stays.
static int redact_add(Buf *out, const uint8_t *in, size_t n) {
    char home[PLAT_PATH_MAX];
    size_t home_n = plat_getenv("USERPROFILE", home, sizeof home);
    while (home_n && (home[home_n - 1] == '\\' || home[home_n - 1] == '/')) home_n--;
    size_t last = 0;
    for (size_t i = 0; i < n;) {
        size_t adv = 0;
        if (home_n >= 4 && i + home_n <= n && ci_match(in + i, n - i, home) == (int)home_n) {
            size_t after = i + home_n;
            if (after >= n || !username_char(in[after])) adv = home_n;
        }
        if (!adv && i + 2 < n && ((in[i] >= 'a' && in[i] <= 'z') || (in[i] >= 'A' && in[i] <= 'Z')) &&
            in[i + 1] == ':' && (in[i + 2] == '\\' || in[i + 2] == '/')) {
            size_t j = i + 2;
            while (j < n && (in[j] == '\\' || in[j] == '/')) j++;
            int k = ci_match(in + j, n - j, "Users");
            if (k > 0 && j + (size_t)k < n && (in[j + k] == '\\' || in[j + k] == '/')) {
                j += (size_t)k;
            } else {
                k = ci_match(in + j, n - j, "Documents and Settings");
                if (k > 0 && j + (size_t)k < n && (in[j + k] == '\\' || in[j + k] == '/')) j += (size_t)k;
                else k = 0;
            }
            if (k > 0) {
                while (j < n && (in[j] == '\\' || in[j] == '/')) j++;
                size_t u = j;
                while (j < n && !username_delim(in[j])) j++;
                if (j > u) adv = j - i;
            }
        }
        if (adv) {
            if (!buf_add(out, in + last, i - last) || !buf_str(out, "%USERPROFILE%")) return 0;
            i += adv;
            last = i;
        } else {
            i++;
        }
    }
    return last < n ? buf_add(out, in + last, n - last) : 1;
}

// ---------------------------------------------------------------- ZIP writer (stored entries, CRC-32)

typedef struct {
    char name[256];
    uint32_t crc, size;
    uint32_t offset;
} ZipEnt;

typedef struct {
    Buf out;
    ZipEnt ent[DIAG_ZIP_MAX_ENTRIES];
    int n;
    uint16_t time, date;
} Zip;

static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)((v >> 8) & 0xff);
    p[2] = (uint8_t)((v >> 16) & 0xff);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t dos_date(const struct tm *tm) {
    int y = tm->tm_year + 1900;
    if (y < 1980) y = 1980;
    if (y > 2107) y = 2107;
    int m = tm->tm_mon + 1;
    if (m < 1) m = 1;
    if (m > 12) m = 12;
    int d = tm->tm_mday;
    if (d < 1) d = 1;
    if (d > 31) d = 31;
    return (uint16_t)(((y - 1980) << 9) | (m << 5) | d);
}

static uint16_t dos_time(const struct tm *tm) {
    int h = tm->tm_hour < 0 ? 0 : tm->tm_hour > 23 ? 23 : tm->tm_hour;
    int mi = tm->tm_min < 0 ? 0 : tm->tm_min > 59 ? 59 : tm->tm_min;
    int s = tm->tm_sec < 0 ? 0 : tm->tm_sec > 59 ? 59 : tm->tm_sec;
    return (uint16_t)((h << 11) | (mi << 5) | (s / 2));
}

static int zip_add(Zip *z, const char *name, const uint8_t *data, size_t len) {
    if (z->n >= DIAG_ZIP_MAX_ENTRIES) return 0;
    size_t nl = strlen(name);
    if (!nl || nl >= sizeof z->ent[0].name) return 0;
    if (len > 0xffffffffu || z->out.n > 0xffffffffu) return 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    if (len) crc = crc32(crc, data, (uInt)len);
    uint32_t off = (uint32_t)z->out.n;
    uint8_t h[30];
    put32(h + 0, 0x04034b50u);   // local file header
    put16(h + 4, 20);            // version needed
    put16(h + 6, 0x0800);        // UTF-8 names
    put16(h + 8, 0);             // stored
    put16(h + 10, z->time);
    put16(h + 12, z->date);
    put32(h + 14, (uint32_t)crc);
    put32(h + 18, (uint32_t)len);
    put32(h + 22, (uint32_t)len);
    put16(h + 26, (uint16_t)nl);
    put16(h + 28, 0);
    if (!buf_add(&z->out, h, sizeof h) || !buf_add(&z->out, name, nl) || !buf_add(&z->out, data, len)) return 0;
    ZipEnt *e = &z->ent[z->n++];
    snprintf(e->name, sizeof e->name, "%s", name);
    e->crc = (uint32_t)crc;
    e->size = (uint32_t)len;
    e->offset = off;
    return 1;
}

static int zip_finish(Zip *z) {
    if (z->n > 0xffff || z->out.n > 0xffffffffu) return 0;
    uint32_t cd_off = (uint32_t)z->out.n;
    for (int i = 0; i < z->n; i++) {
        ZipEnt *e = &z->ent[i];
        size_t nl = strlen(e->name);
        uint8_t h[46];
        put32(h + 0, 0x02014b50u);   // central directory header
        put16(h + 4, 20);            // version made by (MS-DOS, 2.0)
        put16(h + 6, 20);            // version needed
        put16(h + 8, 0x0800);
        put16(h + 10, 0);
        put16(h + 12, z->time);
        put16(h + 14, z->date);
        put32(h + 16, e->crc);
        put32(h + 20, e->size);
        put32(h + 24, e->size);
        put16(h + 28, (uint16_t)nl);
        put16(h + 30, 0);            // extra length
        put16(h + 32, 0);            // comment length
        put16(h + 34, 0);            // disk start
        put16(h + 36, 0);            // internal attributes
        put32(h + 38, 0);            // external attributes
        put32(h + 42, e->offset);
        if (!buf_add(&z->out, h, sizeof h) || !buf_add(&z->out, e->name, nl)) return 0;
    }
    if (z->out.n > 0xffffffffu) return 0;
    uint32_t cd_size = (uint32_t)z->out.n - cd_off;
    uint8_t eocd[22];
    put32(eocd + 0, 0x06054b50u);   // end of central directory
    put16(eocd + 4, 0);
    put16(eocd + 6, 0);
    put16(eocd + 8, (uint16_t)z->n);
    put16(eocd + 10, (uint16_t)z->n);
    put32(eocd + 12, cd_size);
    put32(eocd + 16, cd_off);
    put16(eocd + 20, 0);
    return buf_add(&z->out, eocd, sizeof eocd);
}

// ---------------------------------------------------------------- system_info.txt

static void cpu_brand(char *out, size_t cap) {
    if (cap) out[0] = 0;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    unsigned int max = __get_cpuid_max(0x80000000u, NULL);
    if (max >= 0x80000004u) {
        unsigned int r[12];
        for (unsigned int i = 0; i < 3; i++)
            __cpuid(0x80000002u + i, r[i * 4], r[i * 4 + 1], r[i * 4 + 2], r[i * 4 + 3]);
        char buf[49];
        memcpy(buf, r, 48);
        buf[48] = 0;
        char *p = buf;
        while (*p == ' ') p++;
        size_t len = strlen(p);
        while (len && p[len - 1] == ' ') p[--len] = 0;
        size_t o = 0;
        for (size_t i = 0; i < len && o + 1 < cap; i++) {
            if (p[i] == ' ' && o > 0 && out[o - 1] == ' ') continue;
            out[o++] = p[i];
        }
        if (cap) out[o < cap ? o : cap - 1] = 0;
        if (out[0]) return;
    }
#endif
    if (cap) snprintf(out, cap, "unknown");
}

static const char *device_type_name(VkPhysicalDeviceType t) {
    switch (t) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "discrete GPU";
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated GPU";
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual GPU";
    case VK_PHYSICAL_DEVICE_TYPE_CPU: return "software renderer";
    default: return "other";
    }
}

static void fmt_vk_version(uint32_t v, char *out, size_t cap) {
    snprintf(out, cap, "%u.%u.%u", (v >> 22) & 0x7fu, (v >> 12) & 0x3ffu, v & 0xfffu);
}

static void fmt_driver_version(uint32_t vendor, uint32_t v, char *out, size_t cap) {
    if (vendor == 0x10de) {   // NVIDIA: major, minor, patch, build fields
        snprintf(out, cap, "%u.%02u.%02u.%02u (0x%08x)", (v >> 22) & 0x3ffu, (v >> 14) & 0xffu, (v >> 6) & 0xffu,
                 v & 0x3fu, v);
    } else if (vendor == 0x8086) {   // Intel: combined build number
        snprintf(out, cap, "%u.%u.%u (0x%08x)", (v >> 14) & 0x3ffffu, (v >> 4) & 0x3ffu, v & 0xfu, v);
    } else {   // Vulkan standard encoding: variant, major, minor, patch
        snprintf(out, cap, "%u.%u.%u, variant %u (0x%08x)", (v >> 22) & 0x7fu, (v >> 12) & 0x3ffu, v & 0xfffu,
                 (v >> 29) & 7u, v);
    }
}

// ---------------------------------------------------------------- logs

typedef struct {
    char path[PLAT_PATH_MAX * 2];
    char name[DIAG_LOG_NAME_MAX];
    uint64_t mtime;   // OS write time when the file can be opened for metadata, 0 otherwise
    int prio;
} LogCand;

typedef struct {
    LogCand c[DIAG_LOG_CAND_MAX];
    int n;
} LogList;

typedef struct {
    char name[DIAG_LOG_NAME_MAX];
    Buf data;
} LogItem;

static int log_name_ok(const char *name) {
    size_t n = strlen(name);
    if (!n || n >= DIAG_LOG_NAME_MAX || name[0] == '.') return 0;
    if (strstr(name, "..")) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(ascii_alnum(c) || c == '.' || c == '_' || c == '-' || c == ' ')) return 0;
    }
    if (n < 4) return 0;
    return ci_eq(name + n - 4, ".log") || ci_eq(name + n - 4, ".txt");
}

static int log_prio(const char *name) {
    if (ci_eq(name, "yoshi_game.log")) return 0;
    if (ci_eq(name, "launcher.log") || ci_eq(name, "task.log")) return 1;
    if (ci_eq(name, "craftedrecomp.1.log")) return 2;
    if (ci_eq(name, "craftedrecomp.2.log")) return 3;
    if (ci_eq(name, "craftedrecomp.3.log")) return 4;
    if (ci_eq(name, "craftedrecomp.4.log")) return 5;
    return 8;
}

static int log_find(const LogList *l, const char *name) {
    for (int i = 0; i < l->n; i++)
        if (ci_eq(l->c[i].name, name)) return 1;
    return 0;
}

static int log_add_cand(LogList *l, const char *path, const char *name, int prio) {
    if (l->n >= DIAG_LOG_CAND_MAX || !log_name_ok(name) || log_find(l, name)) return 0;
    LogCand *c = &l->c[l->n];
    int k = snprintf(c->path, sizeof c->path, "%s", path);
    if (k < 0 || (size_t)k >= sizeof c->path) return 0;
    snprintf(c->name, sizeof c->name, "%s", name);
    c->prio = prio < 0 ? -1 : log_prio(name);
    c->mtime = 0;
    PlatFile *f = plat_file_open(path);   // metadata only; fails harmlessly for the log this process holds open
    if (f) {
        PlatFileId id;
        if (plat_file_id(f, &id)) c->mtime = id.write_time;
        plat_file_close(f);
    }
    l->n++;
    return 1;
}

typedef struct {
    const char *dir;
    LogList *list;
} LogDirCtx;

static int log_dir_cb(const char *name, void *arg) {
    LogDirCtx *ctx = arg;
    if (!log_name_ok(name) || log_find(ctx->list, name)) return 1;
    char full[PLAT_PATH_MAX * 2];
    int k = snprintf(full, sizeof full, "%s/%s", ctx->dir, name);
    if (k < 0 || (size_t)k >= sizeof full) return 1;
    if (!plat_file_exists(full)) return 1;   // regular file only, never a directory
    if (plat_file_size(full) <= 0) return 1;
    log_add_cand(ctx->list, full, name, 8);
    return 1;
}

static void log_scan_dir(LogList *l, const char *dir) {
    if (!dir || !*dir || !plat_dir_exists(dir)) return;
    LogDirCtx ctx = {dir, l};
    plat_file_list(dir, ".log", log_dir_cb, &ctx);
    plat_file_list(dir, ".txt", log_dir_cb, &ctx);
}

static void log_sort(LogList *l) {
    for (int i = 1; i < l->n; i++) {
        LogCand key = l->c[i];
        int j = i - 1;
        while (j >= 0 && (l->c[j].prio > key.prio || (l->c[j].prio == key.prio && l->c[j].mtime < key.mtime) ||
                          (l->c[j].prio == key.prio && l->c[j].mtime == key.mtime &&
                           strcmp(l->c[j].name, key.name) > 0))) {
            l->c[j + 1] = l->c[j];
            j--;
        }
        l->c[j + 1] = key;
    }
}

// Reads the last DIAG_LOG_MAX_BYTES of path and redacts it. When the file is longer, the partial first line is dropped.
static int log_read_redacted(const char *path, Buf *out) {
    uint64_t size = 0;
    uint8_t *data = plat_file_read(path, &size);
    if (!data || !size) {
        free(data);
        return 0;
    }
    uint64_t start = 0;
    if (size > DIAG_LOG_MAX_BYTES) {
        start = size - DIAG_LOG_MAX_BYTES;
        const uint8_t *nl = memchr(data + start, '\n', DIAG_LOG_MAX_BYTES);
        if (nl) start = (uint64_t)(nl - data) + 1;
    }
    int ok = redact_add(out, data + start, (size_t)(size - start));
    free(data);
    return ok;
}

// ---------------------------------------------------------------- settings.ini sanitizer

static int key_sensitive(const char *key, size_t n) {
    char k[80];
    size_t o = 0;
    while (n && (*key == ' ' || *key == '\t')) key++, n--;
    while (n && (key[n - 1] == ' ' || key[n - 1] == '\t' || key[n - 1] == '\r')) n--;
    if (n >= 8 && ci_match((const uint8_t *)key, n, "CRAFTED_") == 8) key += 8, n -= 8;
    for (size_t i = 0; i < n && o + 1 < sizeof k; i++) k[o++] = (char)ascii_upper((unsigned char)key[i]);
    k[o] = 0;
    static const char *const bad[] = {"PATH", "DIR", "KEY", "TOKEN", "SECRET", "PASS", "ROMFS",
                                      "EXEFS", "PROFILE", "SAVE", "ACCOUNT", "UID"};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++)
        if (strstr(k, bad[i])) return 1;
    return 0;
}

// Copies settings.ini line by line: comments and `name = value` lines are kept and redacted, lines that are not settings
// and lines whose name looks like a path or key setting are dropped.
static int build_settings(Buf *out, const char *profile) {
    char path[PLAT_PATH_MAX + 32];
    int k = snprintf(path, sizeof path, "%s/settings.ini", profile);
    if (k < 0 || (size_t)k >= sizeof path) return 0;
    uint64_t size = 0;
    uint8_t *text = plat_file_read(path, &size);
    if (!text) return buf_str(out, "# settings.ini was not found in the profile folder\n");
    const uint8_t *p = text, *end = text + size;
    if (size >= 3 && p[0] == 0xef && p[1] == 0xbb && p[2] == 0xbf) p += 3;
    int kept = 0;
    while (p < end) {
        const uint8_t *nl = memchr(p, '\n', (size_t)(end - p));
        const uint8_t *le = nl ? nl : end;
        const uint8_t *next = nl ? nl + 1 : end;
        const uint8_t *e = le;
        if (e > p && e[-1] == '\r') e--;
        const uint8_t *s = p;
        while (s < e && (*s == ' ' || *s == '\t')) s++;
        int keep = 1;
        if (s < e && *s != '#' && *s != ';') {
            const uint8_t *eq = memchr(s, '=', (size_t)(e - s));
            if (!eq) keep = 0;
            else if (key_sensitive((const char *)s, (size_t)(eq - s))) keep = 0;
        }
        if (keep) {
            if ((e > p && !redact_add(out, p, (size_t)(e - p))) || !buf_putc(out, '\n')) {
                free(text);
                return 0;
            }
            kept++;
        }
        p = next;
    }
    free(text);
    return kept ? 1 : buf_str(out, "# settings.ini has no settings to include\n");
}

// ---------------------------------------------------------------- README_ATTACH.txt

static const char diag_readme[] =
    "CraftedRecomp diagnostic report\n"
    "===============================\n"
    "\n"
    "ENGLISH\n"
    "\n"
    "This archive was created by the \"Report a problem\" option in CraftedRecomp.\n"
    "It contains only:\n"
    "1) system_info.txt: version, operating system, CPU, memory, GPU, Vulkan driver, VRAM, display, and graphics\n"
    "   settings in use.\n"
    "2) settings.ini: a sanitized copy of your CraftedRecomp profile settings. Local paths that identify your\n"
    "   Windows user are replaced with %USERPROFILE%, and path or key settings are left out.\n"
    "3) logs/: the most recent CraftedRecomp log files, capped to the last 512 KiB of each file and at most 8\n"
    "   files, with Windows user names replaced with %USERPROFILE%.\n"
    "4) README_ATTACH.txt: this file.\n"
    "\n"
    "No game files, ROMs, encryption keys, saves, or screenshots are included. The archive contains nothing\n"
    "needed to run the game.\n"
    "\n"
    "How to attach it to a GitHub issue:\n"
    "1) Open the CraftedRecomp repository on GitHub and go to Issues.\n"
    "2) Choose New issue and describe what happened: what you were doing, what you expected, and what you saw.\n"
    "3) Drag this .zip file into the issue text box, or click \"Paste, drop, or click to add files\" and select it.\n"
    "4) Add the issue title and submit the issue.\n"
    "\n"
    "ESPANOL\n"
    "\n"
    "Este archivo fue creado por la opcion \"Informar de un problema\" de CraftedRecomp.\n"
    "Contiene unicamente:\n"
    "1) system_info.txt: version, sistema operativo, CPU, memoria, GPU, controlador de Vulkan, VRAM, pantalla y\n"
    "   ajustes graficos en uso.\n"
    "2) settings.ini: una copia saneada de los ajustes de tu perfil de CraftedRecomp. Las rutas locales que\n"
    "   identifican a tu usuario de Windows se sustituyen por %USERPROFILE%, y los ajustes de rutas o claves no\n"
    "   se incluyen.\n"
    "3) logs/: los archivos de registro mas recientes de CraftedRecomp, limitados a los ultimos 512 KiB de cada\n"
    "   archivo y como maximo 8 archivos, con los nombres de usuario de Windows sustituidos por %USERPROFILE%.\n"
    "4) README_ATTACH.txt: este archivo.\n"
    "\n"
    "No se incluyen archivos del juego, ROMs, claves de cifrado, partidas guardadas ni capturas de pantalla. El\n"
    "archivo no contiene nada necesario para ejecutar el juego.\n"
    "\n"
    "Como adjuntarlo a un issue de GitHub:\n"
    "1) Abre el repositorio de CraftedRecomp en GitHub y entra en Issues.\n"
    "2) Elige New issue y describe lo que ocurrio: que estabas haciendo, que esperabas y que viste.\n"
    "3) Arrastra este archivo .zip al cuadro de texto del issue, o haz clic en \"Paste, drop, or click to add\n"
    "   files\" y seleccionalo.\n"
    "4) Escribe el titulo del issue y envialo.\n";

// ---------------------------------------------------------------- session marker & Windows event log

#define DIAG_WEVT_MAX_EVENTS 6
#define DIAG_WEVT_MAX_SCAN 400
#define DIAG_WEVT_WINDOW_MS "604800000"   // 7 days

static char g_session_marker[PLAT_PATH_MAX + 32];
static volatile int32_t g_session_active;

typedef struct {
    int unclean;
    unsigned long pid;
    char log_path[PLAT_PATH_MAX * 2];
    char start_ts[64];
} PrevSession;

static PrevSession g_prev_session;

static const char *path_basename(const char *path) {
    if (!path) return "";
    const char *sep = plat_last_sep(path);
    return sep ? sep + 1 : path;
}

static int ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               ascii_lower((unsigned char)p[i]) == ascii_lower((unsigned char)needle[i]))
            i++;
        if (i == nlen) return 1;
    }
    return 0;
}

#ifdef _WIN32
static int utf8_to_wide(const char *s, wchar_t *out, size_t cap) {
    if (!s || !out || !cap) return 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)cap);
    return n > 0 && (size_t)n <= cap;
}

static void win_set_file_attr(const char *path, DWORD attr) {
    wchar_t w[PLAT_PATH_MAX * 2];
    if (utf8_to_wide(path, w, sizeof w / sizeof *w))
        SetFileAttributesW(w, attr);
}

static void session_remove_file(const char *path) {
    if (!path || !*path) return;
    wchar_t w[PLAT_PATH_MAX * 2];
    if (utf8_to_wide(path, w, sizeof w / sizeof *w)) {
        SetFileAttributesW(w, FILE_ATTRIBUTE_NORMAL);
        if (!DeleteFileW(w) && GetLastError() != ERROR_FILE_NOT_FOUND)
            plat_file_delete(path);
    } else {
        plat_file_delete(path);
    }
}
#else
static void session_remove_file(const char *path) {
    if (!path || !*path) return;
    remove(path);
}
#endif

static int session_marker_path(const char *profile, char *out, size_t cap) {
    if (!profile || !*profile || !out || !cap) return 0;
    int k = snprintf(out, cap, "%s/reports/.session", profile);
    return k > 0 && (size_t)k < cap;
}

static int session_pid_alive_same_exe(unsigned long pid) {
    if (pid == 0) return 0;
#ifdef _WIN32
    if (pid == (unsigned long)GetCurrentProcessId()) return 1;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h) {
        // Access denied means a real process exists under another token; do not falsely flag unclean exit.
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    DWORD code = 0;
    int alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    if (alive) {
        char my_exe[PLAT_PATH_MAX] = "";
        wchar_t other_w[PLAT_PATH_MAX] = {0};
        DWORD sz = (DWORD)(sizeof other_w / sizeof *other_w);
        if (plat_exe_path(my_exe, sizeof my_exe) && my_exe[0] &&
            QueryFullProcessImageNameW(h, 0, other_w, &sz)) {
            char other_exe[PLAT_PATH_MAX * 2] = "";
            int n = WideCharToMultiByte(CP_UTF8, 0, other_w, -1, other_exe, (int)sizeof other_exe, NULL, NULL);
            if (n > 0 && !ci_eq(path_basename(my_exe), path_basename(other_exe)))
                alive = 0;   // PID was recycled by a different executable
        }
    }
    CloseHandle(h);
    return alive;
#else
    if ((pid_t)pid == getpid()) return 1;
    return kill((pid_t)pid, 0) == 0 || errno == EPERM;
#endif
}

static void session_rotated_in_dir(const char *dir, char *out, size_t cap) {
    if (!dir || !*dir || !out || !cap) return;
    char cand[PLAT_PATH_MAX * 2];
    int k = snprintf(cand, sizeof cand, "%s/craftedrecomp.1.log", dir);
    if (k > 0 && (size_t)k < sizeof cand && plat_file_exists(cand))
        snprintf(out, cap, "%s", cand);
}

static void session_resolve_prev_log(const char *recorded, const char *profile, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    const char *active = rt_log_path();
    if (recorded && *recorded) {
        int is_active = active && *active && ci_eq(recorded, active);
        const char *sep = plat_last_sep(recorded);
        if (is_active && sep) {
            char dir[PLAT_PATH_MAX * 2];
            size_t dn = (size_t)(sep - recorded);
            if (dn < sizeof dir) {
                memcpy(dir, recorded, dn);
                dir[dn] = 0;
                session_rotated_in_dir(dir, out, cap);
                if (out[0]) return;
            }
        }
        if (!is_active && plat_file_exists(recorded)) {
            snprintf(out, cap, "%s", recorded);
            return;
        }
        if (sep) {
            char dir[PLAT_PATH_MAX * 2];
            size_t dn = (size_t)(sep - recorded);
            if (dn < sizeof dir) {
                memcpy(dir, recorded, dn);
                dir[dn] = 0;
                session_rotated_in_dir(dir, out, cap);
                if (out[0]) return;
            }
        }
    }
    if (active && *active) {
        const char *sep = plat_last_sep(active);
        if (sep) {
            char dir[PLAT_PATH_MAX * 2];
            size_t dn = (size_t)(sep - active);
            if (dn < sizeof dir) {
                memcpy(dir, active, dn);
                dir[dn] = 0;
                session_rotated_in_dir(dir, out, cap);
                if (out[0]) return;
            }
        }
    }
    if (profile && *profile) {
        char pdir[PLAT_PATH_MAX + 16];
        int k = snprintf(pdir, sizeof pdir, "%s/logs", profile);
        if (k > 0 && (size_t)k < sizeof pdir)
            session_rotated_in_dir(pdir, out, cap);
    }
}

static size_t copy_line_trimmed(const uint8_t *p, const uint8_t *end, char *out, size_t cap, const uint8_t **next_out) {
    const uint8_t *nl = memchr(p, '\n', (size_t)(end - p));
    const uint8_t *le = nl ? nl : end;
    *next_out = nl ? nl + 1 : end;
    while (le > p && (le[-1] == '\r' || le[-1] == ' ' || le[-1] == '\t')) le--;
    size_t len = (size_t)(le - p);
    if (out && cap) {
        if (len >= cap) len = cap - 1;
        if (len) memcpy(out, p, len);
        out[len] = 0;
    }
    return len;
}

static int session_parse_marker(const char *marker_path, const char *profile, PrevSession *out) {
    memset(out, 0, sizeof *out);
    uint64_t size = 0;
    uint8_t *data = plat_file_read(marker_path, &size);
    if (!data || !size) {
        free(data);
        return 0;
    }
    const uint8_t *p = data, *end = data + size;
    char pid_str[64] = "", rec_log[PLAT_PATH_MAX * 2] = "", ts[64] = "";
    copy_line_trimmed(p, end, pid_str, sizeof pid_str, &p);
    if (p < end) copy_line_trimmed(p, end, rec_log, sizeof rec_log, &p);
    if (p < end) copy_line_trimmed(p, end, ts, sizeof ts, &p);
    free(data);

    char *num_end = NULL;
    unsigned long pid = strtoul(pid_str, &num_end, 10);
    if (num_end == pid_str || (*num_end != 0) || pid == 0) return 0;
    if (session_pid_alive_same_exe(pid)) return 0;

    out->unclean = 1;
    out->pid = pid;
    snprintf(out->start_ts, sizeof out->start_ts, "%s", ts);
    session_resolve_prev_log(rec_log, profile, out->log_path, sizeof out->log_path);
    return 1;
}

void diag_session_check(const char *profile_dir) {
    const RtConfig *rc = rt_config();
    const char *profile = (profile_dir && *profile_dir) ? profile_dir
                        : (rc && rc->profile && *rc->profile) ? rc->profile : NULL;
    if (!profile) return;
    char marker[PLAT_PATH_MAX + 32];
    if (!session_marker_path(profile, marker, sizeof marker) || !plat_file_exists(marker)) return;

    PrevSession prev;
    if (session_parse_marker(marker, profile, &prev)) {
        g_prev_session = prev;
        rt_log("report: previous session (pid %lu) did not exit cleanly", prev.pid);
        session_remove_file(marker);
    }
}

void diag_session_begin(const char *profile_dir) {
    const RtConfig *rc = rt_config();
    const char *profile = (profile_dir && *profile_dir) ? profile_dir
                        : (rc && rc->profile && *rc->profile) ? rc->profile : NULL;
    if (!profile) return;
    char reports[PLAT_PATH_MAX + 32];
    int k = snprintf(reports, sizeof reports, "%s/reports", profile);
    if (k < 0 || (size_t)k >= sizeof reports) return;
    plat_file_mkdir_p(reports);
    if (!plat_dir_exists(reports)) return;

    char marker[PLAT_PATH_MAX + 32];
    if (!session_marker_path(profile, marker, sizeof marker)) return;

    unsigned long pid = (unsigned long)plat_process_id();
    const char *logp = rt_log_path();
    struct tm tm;
    plat_local_time(&tm);
    char ts[32];
    snprintf(ts, sizeof ts, "%04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
             tm.tm_hour, tm.tm_min, tm.tm_sec);
    char buf[PLAT_PATH_MAX * 2 + 128];
    int n = snprintf(buf, sizeof buf, "%lu\n%s\n%s\n", pid, logp ? logp : "", ts);
    if (n <= 0 || (size_t)n >= sizeof buf) return;

#ifdef _WIN32
    // Clear HIDDEN before replacing/truncating: CreateFileW(CREATE_ALWAYS) fails with ACCESS_DENIED on hidden files.
    win_set_file_attr(marker, FILE_ATTRIBUTE_NORMAL);
#endif
    if (!plat_file_write_atomic(marker, buf, (size_t)n)) return;
#ifdef _WIN32
    win_set_file_attr(marker, FILE_ATTRIBUTE_HIDDEN);
#endif
    snprintf(g_session_marker, sizeof g_session_marker, "%s", marker);
    plat_xchg32(&g_session_active, 1);
}

void diag_session_end(void) {
    if (!plat_xchg32(&g_session_active, 0)) return;
    if (!g_session_marker[0]) return;
    session_remove_file(g_session_marker);
    g_session_marker[0] = 0;
}

#ifdef _WIN32
typedef HANDLE DIAG_EVT_HANDLE;
#define DIAG_EVT_QUERY_CHANNEL_PATH      0x1u
#define DIAG_EVT_QUERY_REVERSE_DIRECTION 0x200u
#define DIAG_EVT_RENDER_EVENT_XML        1u
#ifndef ERROR_NO_MORE_ITEMS
#define ERROR_NO_MORE_ITEMS 259L
#endif
#ifndef ERROR_INSUFFICIENT_BUFFER
#define ERROR_INSUFFICIENT_BUFFER 122L
#endif

typedef DIAG_EVT_HANDLE (WINAPI *PFN_EvtQuery)(DIAG_EVT_HANDLE, LPCWSTR, LPCWSTR, DWORD);
typedef BOOL (WINAPI *PFN_EvtNext)(DIAG_EVT_HANDLE, DWORD, DIAG_EVT_HANDLE *, DWORD, DWORD, PDWORD);
typedef BOOL (WINAPI *PFN_EvtRender)(DIAG_EVT_HANDLE, DIAG_EVT_HANDLE, DWORD, DWORD, PVOID, PDWORD, PDWORD);
typedef BOOL (WINAPI *PFN_EvtClose)(DIAG_EVT_HANDLE);

static int xml_attr_in_tag(const char *xml, const char *tag, const char *attr, char *out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    const char *t = strstr(xml, tag);
    if (!t) return 0;
    const char *gt = strchr(t, '>');
    if (!gt) return 0;
    const char *a = strstr(t, attr);
    if (!a || a >= gt) return 0;
    a += strlen(attr);
    char q = *a;
    if (q != '\'' && q != '"') return 0;
    a++;
    const char *e = strchr(a, q);
    if (!e || e > gt) return 0;
    size_t len = (size_t)(e - a);
    if (len >= cap) len = cap - 1;
    memcpy(out, a, len);
    out[len] = 0;
    return len > 0;
}

static void xml_collect_data(const char *xml, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    size_t pos = 0;
    int fields = 0;
    const char *p = xml;
    while (fields < 8 && pos + 8 < cap) {
        const char *tag = strstr(p, "<Data");
        if (!tag) break;
        char after = tag[5];
        if (after != '>' && after != ' ' && after != '\t' && after != '\r' && after != '\n') {
            p = tag + 5;
            continue;
        }
        const char *gt = strchr(tag, '>');
        if (!gt) break;
        if (gt > tag && gt[-1] == '/') {   // self-closing <Data .../>
            p = gt + 1;
            continue;
        }
        char fname[64] = "";
        const char *na = strstr(tag, "Name=");
        if (na && na < gt) {
            na += 5;
            char q = *na;
            if (q == '\'' || q == '"') {
                na++;
                const char *ne = strchr(na, q);
                if (ne && ne < gt) {
                    size_t nl = (size_t)(ne - na);
                    if (nl >= sizeof fname) nl = sizeof fname - 1;
                    memcpy(fname, na, nl);
                    fname[nl] = 0;
                }
            }
        }
        const char *val = gt + 1;
        const char *end = strstr(val, "</Data>");
        if (!end) break;
        while (val < end && (*val == ' ' || *val == '\t' || *val == '\r' || *val == '\n')) val++;
        const char *vend = end;
        while (vend > val && (vend[-1] == ' ' || vend[-1] == '\t' || vend[-1] == '\r' || vend[-1] == '\n')) vend--;
        if (vend > val) {
            char vbuf[128];
            size_t vl = (size_t)(vend - val);
            if (vl >= sizeof vbuf) vl = sizeof vbuf - 1;
            size_t o = 0;
            for (size_t i = 0; i < vl && o + 1 < sizeof vbuf; i++) {
                char ch = val[i];
                vbuf[o++] = (ch == '\r' || ch == '\n' || ch == '\t') ? ' ' : ch;
            }
            vbuf[o] = 0;
            int w = 0;
            if (fields > 0)
                w = snprintf(out + pos, cap - pos, "; %s%s%s", fname, fname[0] ? "=" : "", vbuf);
            else
                w = snprintf(out + pos, cap - pos, "%s%s%s", fname, fname[0] ? "=" : "", vbuf);
            if (w <= 0 || (size_t)w >= cap - pos) break;
            pos += (size_t)w;
            fields++;
        }
        p = end + 7;
    }
}

static int xml_tag_text(const char *xml, const char *open_prefix, const char *close_tag, char *out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    const char *t = strstr(xml, open_prefix);
    if (!t) return 0;
    const char *gt = strchr(t, '>');
    if (!gt) return 0;
    const char *val = gt + 1;
    const char *end = strstr(val, close_tag);
    if (!end || end < val) return 0;
    size_t len = (size_t)(end - val);
    if (len >= cap) len = cap - 1;
    memcpy(out, val, len);
    out[len] = 0;
    return len > 0;
}

#define DIAG_WEVT_BUDGET_MS 1000u
#define DIAG_WEVT_NEXT_TIMEOUT_MS 250u

static int query_channel_events(Buf *b, PFN_EvtQuery pQuery, PFN_EvtNext pNext, PFN_EvtRender pRender,
                                PFN_EvtClose pClose, const wchar_t *channel, const wchar_t *xpath,
                                const char *target, int require_match, uint64_t deadline_ms,
                                int *found_total, int *query_failed) {
    DIAG_EVT_HANDLE results = pQuery(NULL, channel, xpath,
                                     DIAG_EVT_QUERY_CHANNEL_PATH | DIAG_EVT_QUERY_REVERSE_DIRECTION);
    if (!results) {
        *query_failed = 1;
        return 1;
    }
    DWORD xml_cap = 32u * 1024u;
    wchar_t *xml_w = malloc(xml_cap);
    int scanned = 0, found = 0;
    int ok_buf = 1;
    if (xml_w) {
        while (scanned < DIAG_WEVT_MAX_SCAN && found < DIAG_WEVT_MAX_EVENTS && plat_now_ms() < deadline_ms) {
            DIAG_EVT_HANDLE batch[16];
            DWORD got = 0;
            if (!pNext(results, 16, batch, DIAG_WEVT_NEXT_TIMEOUT_MS, 0, &got)) break;
            if (!got) break;
            for (DWORD i = 0; i < got; i++) {
                if (ok_buf && scanned < DIAG_WEVT_MAX_SCAN && found < DIAG_WEVT_MAX_EVENTS &&
                    plat_now_ms() < deadline_ms) {
                    scanned++;
                    DWORD used = 0, prop_count = 0;
                    BOOL ok = pRender(NULL, batch[i], DIAG_EVT_RENDER_EVENT_XML, xml_cap, xml_w, &used, &prop_count);
                    if (!ok && GetLastError() == ERROR_INSUFFICIENT_BUFFER && used <= 256u * 1024u) {
                        wchar_t *bigger = realloc(xml_w, used);
                        if (bigger) {
                            xml_w = bigger;
                            xml_cap = used;
                            ok = pRender(NULL, batch[i], DIAG_EVT_RENDER_EVENT_XML, xml_cap, xml_w, &used, &prop_count);
                        }
                    }
                    if (ok && used >= sizeof(wchar_t)) {
                        int chars = (int)(used / sizeof(wchar_t));
                        int utf8_n = WideCharToMultiByte(CP_UTF8, 0, xml_w, chars, NULL, 0, NULL, NULL);
                        if (utf8_n > 0 && utf8_n <= 256 * 1024) {
                            char *xml = malloc((size_t)utf8_n + 1);
                            if (xml) {
                                WideCharToMultiByte(CP_UTF8, 0, xml_w, chars, xml, utf8_n, NULL, NULL);
                                xml[utf8_n] = 0;
                                char ev_time[64] = "unknown", provider[64] = "unknown", ev_id[16] = "?", data[512] = "";
                                xml_attr_in_tag(xml, "<TimeCreated", "SystemTime=", ev_time, sizeof ev_time);
                                xml_attr_in_tag(xml, "<Provider", "Name=", provider, sizeof provider);
                                xml_tag_text(xml, "<EventID", "</EventID>", ev_id, sizeof ev_id);
                                int match = 1;
                                if (require_match) {
                                    int is_exe = (target && *target)
                                                     ? ci_contains(xml, target)
                                                     : (ci_contains(xml, "yoshi_game.exe") || ci_contains(xml, "CraftedRecomp"));
                                    int is_wer = ci_contains(provider, "Windows Error Reporting");
                                    int is_lke = is_wer && (ci_contains(xml, "LiveKernelEvent") ||
                                                            ci_contains(xml, "141") || ci_contains(xml, "117"));
                                    match = is_wer ? (is_lke || is_exe) : is_exe;
                                }
                                if (match) {
                                    xml_collect_data(xml, data, sizeof data);
                                    found++;
                                    (*found_total)++;
                                    ok_buf = buf_fmt(b, "event[%d] = %s | %s | id=%s | %s\n", *found_total,
                                                     ev_time, provider, ev_id[0] ? ev_id : "?",
                                                     data[0] ? data : "(no data)");
                                }
                                free(xml);
                            }
                        }
                    }
                }
                pClose(batch[i]);
            }
            if (!ok_buf) break;
        }
        free(xml_w);
    }
    pClose(results);
    return ok_buf;
}

static int append_windows_crash_events(Buf *b) {
    if (!buf_str(b, "\n[windows_events]\n")) return 0;
    HMODULE mod = LoadLibraryExA("wevtapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mod) return buf_str(b, "events = not available (wevtapi.dll load failed)\n");

    PFN_EvtQuery pQuery = (PFN_EvtQuery)(void *)GetProcAddress(mod, "EvtQuery");
    PFN_EvtNext pNext = (PFN_EvtNext)(void *)GetProcAddress(mod, "EvtNext");
    PFN_EvtRender pRender = (PFN_EvtRender)(void *)GetProcAddress(mod, "EvtRender");
    PFN_EvtClose pClose = (PFN_EvtClose)(void *)GetProcAddress(mod, "EvtClose");
    if (!pQuery || !pNext || !pRender || !pClose) {
        FreeLibrary(mod);
        return buf_str(b, "events = not available (missing event log exports)\n");
    }

    char exe_path[PLAT_PATH_MAX] = "";
    const char *target = NULL;
    if (plat_exe_path(exe_path, sizeof exe_path) && exe_path[0])
        target = path_basename(exe_path);

    static const wchar_t kAppQuery[] =
        L"*[System[((Provider[@Name='Application Error'] or Provider[@Name='Application Hang']) "
        L"or (Provider[@Name='Windows Error Reporting'] and EventID=1001)) "
        L"and TimeCreated[timediff(@SystemTime) <= " L"" DIAG_WEVT_WINDOW_MS L"]]]";
    static const wchar_t kSysQuery[] =
        L"*[System[((Provider[@Name='Display'] and (EventID=4101 or EventID=4102)) "
        L"or Provider[@Name='nvlddmkm'] or Provider[@Name='amdkmdag'] or Provider[@Name='igfx'] "
        L"or Provider[@Name='BasicDisplay'] "
        L"or (Provider[@Name='Microsoft-Windows-WER-SystemErrorReporting'] and EventID=1001)) "
        L"and TimeCreated[timediff(@SystemTime) <= " L"" DIAG_WEVT_WINDOW_MS L"]]]";

    uint64_t deadline_ms = plat_now_ms() + DIAG_WEVT_BUDGET_MS;
    int found_total = 0, app_failed = 0, sys_failed = 0;
    int ok = query_channel_events(b, pQuery, pNext, pRender, pClose, L"Application", kAppQuery, target, 1,
                                  deadline_ms, &found_total, &app_failed);
    if (ok && plat_now_ms() < deadline_ms)
        ok = query_channel_events(b, pQuery, pNext, pRender, pClose, L"System", kSysQuery, target, 0,
                                  deadline_ms, &found_total, &sys_failed);
    FreeLibrary(mod);
    if (!ok) return 0;
    if (app_failed) {
        if (!buf_str(b, "application_events = unavailable\n")) return 0;
    }
    if (sys_failed) {
        if (!buf_str(b, "system_gpu_events = unavailable\n")) return 0;
    }
    if (!found_total && !app_failed && !sys_failed) return buf_str(b, "events = none\n");
    return 1;
}
#else
static int append_windows_crash_events(Buf *b) {
    (void)b;
    return 1;
}
#endif

// ---------------------------------------------------------------- report assembly

static const char *pick(const char *s, const char *fallback) { return s && *s ? s : fallback; }

// Names only: mod files themselves are never read or copied into the report archive.
static int build_mods_line(Buf *b) {
    if (!mod_loader_enabled || !mod_loader_enabled()) return buf_str(b, "mods: off\n");
    int n = mod_loader_count ? mod_loader_count() : 0;
    if (n <= 0) return buf_str(b, "mods: on (0)\n");
    if (!buf_fmt(b, "mods: on (%d:", n)) return 0;
    int shown = 0;
    for (int i = 0; i < n; i++) {
        const char *name = mod_loader_name ? mod_loader_name(i) : NULL;
        if (!name || !*name) continue;
        if (!buf_fmt(b, "%s%s", shown ? ", " : " ", name)) return 0;
        shown++;
    }
    return buf_str(b, ")\n");
}

static int build_system_info(Buf *b, const struct tm *tm, const LogItem *logs, int nlogs, const PrevSession *prev) {
    char ts[32];
    snprintf(ts, sizeof ts, "%04d-%02d-%02d %02d:%02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour,
             tm->tm_min, tm->tm_sec);
    if (!buf_fmt(b, "CraftedRecomp diagnostic report\nGenerated = %s (local time)\n\n", ts)) return 0;

    const RtConfig *rc = rt_config();
    const char *mode = "game";
    char mode_buf[64];
    if (rc && rc->null_gfx) {
        mode = "null graphics back end";
    } else if (rc && rc->frames) {
        snprintf(mode_buf, sizeof mode_buf, "frames run (--frames %llu)", (unsigned long long)rc->frames);
        mode = mode_buf;
    }
    // Version numbers only: the full compiler banner can carry distribution names and URLs.
#if defined(__clang__)
    char compiler[48];
    snprintf(compiler, sizeof compiler, "clang %d.%d.%d", __clang_major__, __clang_minor__, __clang_patchlevel__);
#else
    char compiler[48];
    snprintf(compiler, sizeof compiler, "%.47s", __VERSION__);
#endif
    if (!buf_str(b, "[version]\n")) return 0;
    if (!buf_fmt(b, "CraftedRecomp = %s\n", rt_port_version)) return 0;
    if (!buf_fmt(b, "Game = %s (%s)\n", CRAFTED_GAME_NAME, CRAFTED_GAME_TITLE)) return 0;
    if (!buf_fmt(b, "Application ID = %016llX\n", (unsigned long long)CRAFTED_APPLICATION_ID)) return 0;
    if (!buf_fmt(b, "Runtime target = %s, RT_CPU_LEVEL=%d\n", DIAG_ARCH, RT_CPU_LEVEL)) return 0;
    if (!buf_fmt(b, "Compiler = %s\n", compiler)) return 0;
    if (!buf_fmt(b, "Runtime build = %s %s\n", __DATE__, __TIME__)) return 0;
    if (!buf_fmt(b, "Run mode = %s\n", mode)) return 0;
    if (!build_mods_line(b)) return 0;

    char os[160] = "unknown";
    plat_os_version(os, sizeof os);
    char cpu[128];
    cpu_brand(cpu, sizeof cpu);
    uint32_t logical = plat_cpu_count(), usable = plat_cpu_usable();
    uint64_t core_all = 0, core_first = 0;
    int phys = plat_cpu_cores(&core_all, &core_first);
    float ram_used = -1, ram_total = -1, proc_mb = -1;
    plat_mem_info(&ram_used, &ram_total, &proc_mb);
    uint64_t resident = 0, private_bytes = 0;
    plat_process_memory(&resident, &private_bytes);
    if (!buf_str(b, "\n[system]\n")) return 0;
    if (!buf_fmt(b, "OS = %s\n", os)) return 0;
    if (!buf_fmt(b, "Architecture = %s (%u-bit)\n", DIAG_ARCH, (unsigned)(sizeof(void *) * 8))) return 0;
    if (!buf_fmt(b, "Wine = %s\n", plat_is_wine() ? "yes" : "no")) return 0;
    if (!buf_fmt(b, "CPU = %s\n", cpu)) return 0;
    if (!buf_fmt(b, "CPU logical processors = %u (%u usable by this process)\n", logical, usable)) return 0;
    if (phys > 0 && !buf_fmt(b, "CPU physical cores = %d\n", phys)) return 0;
    if (ram_total > 0) {
        if (!buf_fmt(b, "RAM = %.0f MiB used of %.0f MiB total (%.2f GiB installed)\n", ram_used, ram_total,
                     ram_total / 1024.0))
            return 0;
    } else if (!buf_str(b, "RAM = unknown\n")) {
        return 0;
    }
    if ((resident || private_bytes) &&
        !buf_fmt(b, "Process memory = %.1f MiB resident, %.1f MiB private\n", resident / 1048576.0, private_bytes / 1048576.0))
        return 0;

    VkCtx *c = vk_ctx();
    uint64_t vram_used = 0, vram_budget = 0, vram_peak = 0, vram_peak_budget = 0, heap_total = 0;
    int vram_exact = 0, have_vram = 0;
    unsigned local_heaps = 0;
    if (c) {
        for (uint32_t h = 0; h < c->mem_props.memoryHeapCount && h < VK_MAX_MEMORY_HEAPS; h++) {
            if (c->mem_props.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                heap_total += c->mem_props.memoryHeaps[h].size;
                local_heaps++;
            }
        }
        have_vram = vk_mem_vram(&vram_used, &vram_budget, &vram_exact);
        vk_mem_vram_peaks(&vram_peak, &vram_peak_budget);
    }
    if (!buf_str(b, "\n[gpu]\n")) return 0;
    if (c) {
        const VkPhysicalDeviceProperties *p = &c->props;
        char api[32], loader[32], driver[96];
        fmt_vk_version(p->apiVersion, api, sizeof api);
        fmt_driver_version(p->vendorID, p->driverVersion, driver, sizeof driver);
        uint32_t lv = 0;
        if (vkEnumerateInstanceVersion(&lv) == VK_SUCCESS) fmt_vk_version(lv, loader, sizeof loader);
        else snprintf(loader, sizeof loader, "unknown");
        if (!buf_fmt(b, "Vulkan device = %s\n", p->deviceName)) return 0;
        if (!buf_fmt(b, "Device type = %s\n", device_type_name(p->deviceType))) return 0;
        if (!buf_fmt(b, "Vendor ID = 0x%04x, Device ID = 0x%04x\n", p->vendorID, p->deviceID)) return 0;
        if (!buf_fmt(b, "Vulkan API version = %s, loader %s\n", api, loader)) return 0;
        if (!buf_fmt(b, "Vulkan driver version = %s\n", driver)) return 0;
        if (!buf_fmt(b, "Memory budget extension = %s\n", c->has_memory_budget ? "yes" : "no")) return 0;
        if (!buf_fmt(b, "Validation layers = %s (%d validation errors)\n", c->validation ? "on" : "off",
                     (int)c->validation_errors))
            return 0;
        if (!buf_fmt(b, "VRAM heap total = %.0f MiB (%.2f GiB, %u device-local heaps)\n", heap_total / 1048576.0,
                     heap_total / 1073741824.0, local_heaps))
            return 0;
        if (have_vram) {
            if (!buf_fmt(b, "VRAM used = %.0f MiB (%s)\n", vram_used / 1048576.0,
                         vram_exact ? "driver budget query" : "allocator estimate"))
                return 0;
        } else if (!buf_str(b, "VRAM used = unknown\n")) {
            return 0;
        }
        if (vram_budget && !buf_fmt(b, "VRAM budget = %.0f MiB\n", vram_budget / 1048576.0)) return 0;
        if (vram_peak && !buf_fmt(b, "VRAM peak used = %.0f MiB\n", vram_peak / 1048576.0)) return 0;
        if (vram_peak_budget && !buf_fmt(b, "VRAM peak budget = %.0f MiB\n", vram_peak_budget / 1048576.0)) return 0;
        const char *lv_why = vk_mem_low_vram_reason ? vk_mem_low_vram_reason() : NULL;
        if (vk_mem_low_vram_profile()) {
            if (!buf_fmt(b, "Low VRAM profile = active%s%s%s\n", lv_why && *lv_why ? " (" : "",
                         lv_why && *lv_why ? lv_why : "", lv_why && *lv_why ? ")" : ""))
                return 0;
        } else {
            if (!buf_fmt(b, "Low VRAM profile = no%s%s%s\n", lv_why && *lv_why ? " (" : "",
                         lv_why && *lv_why ? lv_why : "", lv_why && *lv_why ? ")" : ""))
                return 0;
        }
        if (!buf_fmt(b, "Unified memory (UMA) = %s\n", vk_mem_uma() ? "yes" : "no")) return 0;
    } else {
        if (!buf_fmt(b, "Vulkan device = not initialized%s\n", (rc && rc->null_gfx) ? " (null graphics back end)" : ""))
            return 0;
        if (!buf_str(b, "VRAM = unavailable\n")) return 0;
    }
    if (!buf_fmt(b, "Device lost = %s\n", vk_device_lost() ? "yes" : "no")) return 0;
    if (!buf_fmt(b, "Last graphics step = %s\n", pick(vk_device_last_step(), "unknown"))) return 0;

    if (!buf_str(b, "\n[audio]\n")) return 0;
    if (audio_sdl_health || audio_mixer_health || audout_health) {
        AudioHealth ah;
        memset(&ah, 0, sizeof ah);
        if (audio_sdl_health) audio_sdl_health(&ah);
        if (audio_mixer_health) audio_mixer_health(&ah);
        if (audout_health) audout_health(&ah);
        uint64_t now_ns = plat_now_ns();
        uint64_t cb_age_ms = (ah.last_cb_ns && now_ns > ah.last_cb_ns) ? (now_ns - ah.last_cb_ns) / 1000000ull : 0;
        uint64_t pull_age_ms = (ah.mixer_last_pull_ns && now_ns > ah.mixer_last_pull_ns)
                                   ? (now_ns - ah.mixer_last_pull_ns) / 1000000ull : 0;
        const char *sdl_st = ah.sdl_state > 0 ? "ok" : ah.sdl_state < 0 ? "failed" : "uninitialised";
        const char *dev_st = ah.device_open ? "open" : (ah.callbacks || ah.reopens || ah.api_errors ? "lost" : "closed");
        if (!buf_fmt(b, "SDL state = %s\n", sdl_st)) return 0;
        if (!buf_fmt(b, "Device = %s\n", dev_st)) return 0;
        if (!buf_fmt(b, "Sample rate = %u Hz, buffer frames = %u\n", (unsigned)ah.sample_rate, (unsigned)ah.buffer_frames))
            return 0;
        if (!buf_fmt(b, "Active streams = %llu\n", (unsigned long long)ah.active_streams)) return 0;
        if (!buf_fmt(b, "Callbacks = %llu (last %llu ms ago)\n", (unsigned long long)ah.callbacks,
                     (unsigned long long)cb_age_ms))
            return 0;
        if (!buf_fmt(b, "Reopens = %llu, API errors = %llu\n", (unsigned long long)ah.reopens,
                     (unsigned long long)ah.api_errors))
            return 0;
        if (!buf_fmt(b, "Stream underruns = %llu (%llu bytes)\n", (unsigned long long)ah.stream_underruns,
                     (unsigned long long)ah.stream_underrun_bytes))
            return 0;
        if (!buf_fmt(b, "Mixers active = %llu, playing = %llu\n", (unsigned long long)ah.mixers_active,
                     (unsigned long long)ah.mixer_playing))
            return 0;
        if (!buf_fmt(b, "Mixer underruns = %llu, silence frames = %llu, skipped frames = %llu, overruns = %llu\n",
                     (unsigned long long)ah.mixer_underruns, (unsigned long long)ah.mixer_missing_frames,
                     (unsigned long long)ah.mixer_skipped_frames, (unsigned long long)ah.mixer_overruns))
            return 0;
        if (!buf_fmt(b, "Mixer callback frames = %llu (nonzero %llu), last pull %llu ms ago, queued frames = %llu\n",
                     (unsigned long long)ah.mixer_callback_frames, (unsigned long long)ah.mixer_callback_nonzero,
                     (unsigned long long)pull_age_ms, (unsigned long long)ah.mixer_queued_frames))
            return 0;
        if (!buf_fmt(b, "AudioOut active = %llu, played samples = %llu, stalls = %llu, stuck = %llu\n",
                     (unsigned long long)ah.audout_active, (unsigned long long)ah.audout_played_samples,
                     (unsigned long long)ah.audout_stalls, (unsigned long long)ah.audout_stuck))
            return 0;
        if (!buf_fmt(b, "Stall summary = %s\n", pick(ah.stall, "n/a"))) return 0;
    } else if (!buf_str(b, "Telemetry = unavailable\n")) {
        return 0;
    }

    int ww = 0, wh = 0, cw = 0, ch = 0;
    wsys_client_size(&ww, &wh);
    gfx_cfg_window_size(&cw, &ch);
    int have_window = ww > 0 && wh > 0;
    if (!have_window) ww = cw, wh = ch;
    const char *fps_set = cfg_value("CRAFTED_FPS_LIMIT");
    double fps_hz = frame_limit_hz();
    char fps_eff[96];
    if (isinf(fps_hz)) snprintf(fps_eff, sizeof fps_eff, "unlimited");
    else if (fps_hz == 0.0)
        snprintf(fps_eff, sizeof fps_eff,
                 fr_parse_respect_interval(cfg_get("CRAFTED_FR_RESPECT_INTERVAL"))
                     ? "native %d Hz gameplay (30 Hz on title and map screens)"
                     : "native %d Hz (title, map and gameplay)",
                 game_native_hz());
    else snprintf(fps_eff, sizeof fps_eff, "%.4g Hz fixed step", fps_hz);
    double refresh = gfx_window_refresh_hz();
    if (!buf_str(b, "\n[display]\n")) return 0;
    if (!buf_fmt(b, "Output resolution = %dx%d (%s)\n", ww, wh,
                 have_window ? "current window client area" : "configured, window not open yet"))
        return 0;
    if (!buf_fmt(b, "Configured window size = %dx%d\n", cw, ch)) return 0;
    if (!buf_fmt(b, "Window mode = %s\n", gfx_window_mode_name(gfx_cfg_window_mode()))) return 0;
    if (refresh >= 20.0) {
        if (!buf_fmt(b, "Monitor refresh rate = %.3f Hz\n", refresh)) return 0;
    } else if (!buf_str(b, "Monitor refresh rate = unknown\n")) {
        return 0;
    }
    if (!buf_fmt(b, "FPS limit setting = %s (effective: %s)\n", fps_set, fps_eff)) return 0;
    const char *show_mode = gfx_window_present_mode();
    if (!buf_fmt(b, "Present mode setting = %s, active = %s\n", cfg_value("CRAFTED_VK_PRESENT"),
                 pick(show_mode, "unknown")))
        return 0;
    if (!buf_fmt(b, "Picture fit (CRAFTED_ASPECT) = %s\n", cfg_value("CRAFTED_ASPECT"))) return 0;
    if (!buf_fmt(b, "Game aspect setting = %s\n", cfg_start_value("CRAFTED_GAME_ASPECT"))) return 0;
    double game_aspect = gfx_game_aspect();
    if (!buf_fmt(b, "Effective game aspect = %.4f (%.2f:1)\n", game_aspect, game_aspect)) return 0;
    float shape = gfx_game_shape();
    int handheld = ov_handheld();
    int game_h = handheld ? 720 : 1080;
    int game_w = (int)((double)game_h * shape / 8.0 + 0.5) * 8;
    if (game_w < 8) game_w = 8;
    if (!buf_fmt(b, "Game resolution = %dx%d (console mode %s, shape %.4f)\n", game_w, game_h,
                 handheld ? "handheld" : "docked", shape))
        return 0;
    if (c) {
        float vw = 0, vh = 0;
        if (vk_scene_view_rect(&vw, &vh) && !buf_fmt(b, "Scene view size = %.0fx%.0f\n", vw, vh)) return 0;
    }

    int preset = cfg_preset_match(cfg_value("CRAFTED_SCENE_SCALE"), cfg_value("CRAFTED_UPSCALER"),
                                  cfg_value("CRAFTED_AA"), cfg_value("CRAFTED_DOF"), cfg_value("CRAFTED_SHADOWS"),
                                  cfg_value("CRAFTED_BLOOM"), cfg_value("CRAFTED_DYNAMIC_RES"));
    const char *preset_name = preset >= 0 && preset < CFG_PRESET_COUNT ? cfg_presets[preset].name : "custom";
    float active_scene = gfx_res_scene_scale();
    if (!buf_str(b, "\n[graphics]\n")) return 0;
    if (!buf_fmt(b, "Active preset = %s\n", preset_name)) return 0;
    if (!buf_fmt(b, "3D scene scale configured = %d%%\n", cfg_scene_scale())) return 0;
    if (!buf_fmt(b, "3D scene scale active = %.1f%% (multiplier %.3f, dynamic resolution %s)\n",
                 active_scene / CRAFTED_SCENE_BASE * 100.0f, (double)active_scene,
                 cfg_bool("CRAFTED_DYNAMIC_RES") ? "on" : "off"))
        return 0;
    if (c) {
        float out_scale = 0, scene_scale = 0;
        vk_texture_render_scale(&out_scale, &scene_scale);
        if (!buf_fmt(b, "Render scale = output %.3f, scene %.3f\n", (double)out_scale, (double)scene_scale)) return 0;
    }
    if (!buf_fmt(b, "Upscaler = %s\n", cfg_value("CRAFTED_UPSCALER"))) return 0;
    if (!buf_fmt(b, "Anti-aliasing = %s\n", cfg_aa_canonical(cfg_value("CRAFTED_AA")))) return 0;
    if (!buf_fmt(b, "Depth of field = %s\n", cfg_dof_canonical(cfg_value("CRAFTED_DOF")))) return 0;
    if (!buf_fmt(b, "Shadows = %s\n", cfg_onoff_canonical(cfg_value("CRAFTED_SHADOWS")))) return 0;
    if (!buf_fmt(b, "Bloom = %s\n", cfg_onoff_canonical(cfg_value("CRAFTED_BLOOM")))) return 0;
    if (!buf_fmt(b, "Dynamic resolution = %s\n", cfg_flag_canonical(cfg_value("CRAFTED_DYNAMIC_RES")))) return 0;
    if (!buf_fmt(b, "FSR sharpness = %s\n", cfg_value("CRAFTED_FSR_SHARPNESS"))) return 0;
    if (!buf_fmt(b, "DLSS preset = %s\n", cfg_value("CRAFTED_DLSS_PRESET"))) return 0;
    if (!buf_fmt(b, "Camera width = %s%%\n", cfg_value("CRAFTED_CAMERA_WIDTH"))) return 0;

    if (prev && prev->unclean) {
        if (!buf_str(b, "\n[previous_session]\n")) return 0;
        if (!buf_str(b, "unclean_exit = yes\n")) return 0;
        if (!buf_fmt(b, "previous_pid = %lu\n", prev->pid)) return 0;
        if (prev->start_ts[0] && !buf_fmt(b, "started = %s\n", prev->start_ts)) return 0;
        if (prev->log_path[0]) {
            if (!buf_fmt(b, "previous_log = %s\n", path_basename(prev->log_path))) return 0;
        } else {
            if (!buf_str(b, "previous_log = not found\n")) return 0;
        }
    }

    if (!append_windows_crash_events(b)) return 0;

    if (!buf_str(b, "\n[report]\n")) return 0;
    if (!buf_fmt(b, "Log files included = %d (at most %d, last %u KiB of each)\n", nlogs, DIAG_LOG_MAX_FILES,
                 DIAG_LOG_MAX_BYTES / 1024u))
        return 0;
    for (int i = 0; i < nlogs; i++)
        if (!buf_fmt(b, "  logs/%s (%zu bytes)\n", logs[i].name, logs[i].data.n)) return 0;
    return 1;
}

int diag_create_bundle(char *out_path, size_t out_cap) {
    if (out_path && out_cap == 0) return 1;
    if (out_path && out_cap) out_path[0] = 0;

    const RtConfig *rc = rt_config();
    const char *profile = rc && rc->profile && *rc->profile ? rc->profile : "profile";

    struct tm tm;
    plat_local_time(&tm);
    char fname[80];
    int k = snprintf(fname, sizeof fname, "craftedrecomp-report-%04d%02d%02d-%02d%02d%02d.zip", tm.tm_year + 1900,
                     tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    if (k < 0 || (size_t)k >= sizeof fname) return 1;
    char reports[PLAT_PATH_MAX + 32];
    k = snprintf(reports, sizeof reports, "%s/reports", profile);
    if (k < 0 || (size_t)k >= sizeof reports) return 1;
    char zpath[PLAT_PATH_MAX + 128];
    k = snprintf(zpath, sizeof zpath, "%s/%s", reports, fname);
    if (k < 0 || (size_t)k >= sizeof zpath) return 1;
    if (out_path) {
        k = snprintf(out_path, out_cap, "%s", zpath);
        if (k < 0 || (size_t)k >= out_cap) {
            if (out_cap) out_path[0] = 0;
            return 1;
        }
    }

    // Detect a previous unclean session if diag_session_check() has not run yet (e.g., standalone tool/tests).
    PrevSession prev = g_prev_session;
    if (!prev.unclean) {
        char marker[PLAT_PATH_MAX + 32];
        if (session_marker_path(profile, marker, sizeof marker) && plat_file_exists(marker))
            session_parse_marker(marker, profile, &prev);
    }

    // Log candidates, most relevant first: the active game log, the previous unclean session log, the logs next to it,
    // then profile logs.
    LogList cand = {0};
    const char *active = rt_log_path();
    if (active && *active) {
        const char *sep = plat_last_sep(active);
        if (sep) {
            char dir[PLAT_PATH_MAX * 2];
            size_t dn = (size_t)(sep - active);
            if (dn < sizeof dir) {
                memcpy(dir, active, dn);
                dir[dn] = 0;
                log_add_cand(&cand, active, sep + 1, -1);
                if (prev.unclean && prev.log_path[0] && plat_file_exists(prev.log_path))
                    log_add_cand(&cand, prev.log_path, path_basename(prev.log_path), -1);
                log_scan_dir(&cand, dir);
            }
        }
    }
    if (prev.unclean && prev.log_path[0] && plat_file_exists(prev.log_path))
        log_add_cand(&cand, prev.log_path, path_basename(prev.log_path), -1);
    log_scan_dir(&cand, profile);
    char plogs[PLAT_PATH_MAX + 16];
    k = snprintf(plogs, sizeof plogs, "%s/logs", profile);
    if (k >= 0 && (size_t)k < sizeof plogs) log_scan_dir(&cand, plogs);
    log_sort(&cand);

    LogItem logs[DIAG_LOG_MAX_FILES];
    memset(logs, 0, sizeof logs);
    int nlogs = 0;
    for (int i = 0; i < cand.n && nlogs < DIAG_LOG_MAX_FILES; i++) {
        Buf red = {0};
        if (!log_read_redacted(cand.c[i].path, &red)) {
            buf_free(&red);
            continue;
        }
        snprintf(logs[nlogs].name, sizeof logs[nlogs].name, "%s", cand.c[i].name);
        logs[nlogs].data = red;
        nlogs++;
    }

    int ret = 1;
    Buf sys = {0}, sys_red = {0}, settings = {0}, readme = {0}, zipbuf = {0};
    Zip zip;
    memset(&zip, 0, sizeof zip);
    zip.time = dos_time(&tm);
    zip.date = dos_date(&tm);

    if (!build_system_info(&sys, &tm, logs, nlogs, &prev)) goto done;
    if (!redact_add(&sys_red, sys.p, sys.n)) goto done;
    if (!build_settings(&settings, profile)) goto done;
    if (!buf_add(&readme, diag_readme, sizeof diag_readme - 1)) goto done;

    if (!zip_add(&zip, "system_info.txt", sys_red.p, sys_red.n)) goto done;
    if (!zip_add(&zip, "settings.ini", settings.p, settings.n)) goto done;
    for (int i = 0; i < nlogs; i++) {
        char ename[DIAG_LOG_NAME_MAX + 8];
        snprintf(ename, sizeof ename, "logs/%s", logs[i].name);
        if (!zip_add(&zip, ename, logs[i].data.p, logs[i].data.n)) goto done;
    }
    if (!zip_add(&zip, "README_ATTACH.txt", readme.p, readme.n)) goto done;
    if (!zip_finish(&zip)) goto done;

    plat_file_mkdir_p(reports);
    if (!plat_dir_exists(reports)) {
        rt_log("report: could not create the reports folder %s", reports);
        goto done;
    }
    if (!plat_file_write_atomic(zpath, zip.out.p, zip.out.n)) {
        rt_log("report: could not write %s", zpath);
        goto done;
    }
    zipbuf = zip.out;
    zip.out = (Buf){0};
    ret = 0;
    rt_log("report: saved diagnostic bundle %s (%d entries, %zu bytes, %d log files)", zpath, zip.n, zipbuf.n, nlogs);

done:
    if (ret && out_path && out_cap) out_path[0] = 0;
    buf_free(&sys);
    buf_free(&sys_red);
    buf_free(&settings);
    buf_free(&readme);
    buf_free(&zipbuf);
    buf_free(&zip.out);
    for (int i = 0; i < nlogs; i++) buf_free(&logs[i].data);
    return ret;
}
