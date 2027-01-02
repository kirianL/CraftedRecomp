// Pure Windows extended-length path normalization helpers, shared by win32.c and unit tests.
#pragma once
#include <stddef.h>
#include <wchar.h>

// True if p already begins with the Win32 extended-length prefix \\?\ or device prefix \\.\.
static inline int plat_win32_is_ext_or_dev(const wchar_t *p) {
    return p && p[0] == L'\\' && p[1] == L'\\' && (p[2] == L'?' || p[2] == L'.') && p[3] == L'\\';
}

static inline int plat_win32_is_drive_abs(const wchar_t *p) {
    if (!p) return 0;
    wchar_t d = p[0];
    int alpha = (d >= L'A' && d <= L'Z') || (d >= L'a' && d <= L'z');
    return alpha && p[1] == L':' && p[2] == L'\\';
}

// Formats a canonical full path (backslashes already normalized) into out, adding \\?\ or \\?\UNC\
// when its length >= 240 chars so legacy MAX_PATH limits do not reject it. Never double-prefixes.
// Returns required wide chars including NUL, or 0 on invalid input / overflow.
static inline int plat_win32_format_ext_path(const wchar_t *full, wchar_t *out, int cap) {
    if (!full || !*full || !out || cap <= 1) return 0;
    size_t len = wcslen(full);
    if (plat_win32_is_ext_or_dev(full) || len < 240) {
        if (len + 1 > (size_t)cap) { out[0] = 0; return 0; }
        wmemcpy(out, full, len + 1);
        return (int)(len + 1);
    }
    if (full[0] == L'\\' && full[1] == L'\\') {
        const wchar_t *pref = L"\\\\?\\UNC\\";
        size_t plen = 8;
        size_t rest = len - 2;
        if (plen + rest + 1 > (size_t)cap) { out[0] = 0; return 0; }
        wmemcpy(out, pref, plen);
        wmemcpy(out + plen, full + 2, rest + 1);
        return (int)(plen + rest + 1);
    }
    if (plat_win32_is_drive_abs(full)) {
        const wchar_t *pref = L"\\\\?\\";
        size_t plen = 4;
        if (plen + len + 1 > (size_t)cap) { out[0] = 0; return 0; }
        wmemcpy(out, pref, plen);
        wmemcpy(out + plen, full, len + 1);
        return (int)(plen + len + 1);
    }
    if (len + 1 > (size_t)cap) { out[0] = 0; return 0; }
    wmemcpy(out, full, len + 1);
    return (int)(len + 1);
}

// Starting index after the root prefix so mkdir_p and trailing-slash stripping never touch
// \\?\UNC\server\share\, \\?\X:\, \\server\share\, or X:\.
static inline size_t plat_win32_root_prefix_len(const wchar_t *p) {
    if (!p || !*p) return 0;
    if (plat_win32_is_ext_or_dev(p)) {
        if ((p[4] == L'U' || p[4] == L'u') && (p[5] == L'N' || p[5] == L'n') &&
            (p[6] == L'C' || p[6] == L'c') && p[7] == L'\\') {
            size_t i = 8;
            int parts = 0;
            while (p[i] && parts < 2) {
                if (p[i] == L'\\') parts++;
                i++;
            }
            return i;
        }
        if (plat_win32_is_drive_abs(p + 4)) return 7;
        return 4;
    }
    if (p[0] == L'\\' && p[1] == L'\\') {
        size_t i = 2;
        int parts = 0;
        while (p[i] && parts < 2) {
            if (p[i] == L'\\') parts++;
            i++;
        }
        return i;
    }
    if (plat_win32_is_drive_abs(p)) return 3;
    return 1;
}
