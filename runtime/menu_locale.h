// Compatibility layer over the unified string table (runtime/locale.h) for the Spanish text of the pages that follow
// the game's language (ov_language): Spanish for es and es-419, English otherwise. New interface code uses locale.h
// directly (CRAFTED_UI_LANG, live language switching); these helpers keep the older callers and tests working on top
// of the same table, so every string has one source. The strings are UTF-8 with their accents for the game's font;
// the quit panel's font is ASCII, so menu.c draws them through menu_ascii. Profile keys, input names and screenshot
// names stay as they are; a missing string falls back to English.
#pragma once
#include <stdio.h>
#include <string.h>

#include "game_profile.h"
#include "ui_locale.h"
#include "ov.h"

static inline int menu_spanish(void) { return !strncmp(ov_language(), "es", 2); }

static inline const char *menu_label(const char *name) {
    return locale_en_in(menu_spanish() ? LOCALE_ES : LOCALE_EN, name);
}

// s with its accented letters as plain ones and ¿ ¡ left out, for the quit panel's ASCII font (a few buffers in turn,
// for the window thread only).
static inline const char *menu_ascii(const char *s) {
    static char buf[4][512];
    static int next;
    char *o = buf[next++ & 3];
    size_t k = 0;
    for (const unsigned char *q = (const unsigned char *)s; *q && k + 1 < sizeof buf[0]; q++) {
        if (*q == 0xc2 && (q[1] == 0xbf || q[1] == 0xa1)) { q++; continue; }   // ¿ ¡
        if (*q == 0xc3 && q[1]) {
            static const char from[] = "\xa1\xa9\xad\xb3\xba\xb1\xbc\x81\x89\x8d\x93\x9a\x91\x9c", to[] = "aeiounuAEIOUNU";
            const char *f = strchr(from, (char)q[1]);
            o[k++] = f ? to[f - from] : '?';
            q++;
            continue;
        }
        o[k++] = (char)*q;
    }
    o[k] = 0;
    return o;
}

// A row's value as settings_model.c settings_row_text builds it, which may add live state to a choice's name ("On, now
// 75%", "Custom (117 FPS)", "FSR 3.1 (using FSR 1)"): the name and the added words in the requested language, in buf.
static inline const char *menu_value(const char *v, char *buf, size_t cap) {
    return locale_value_in(v, buf, cap, menu_spanish() ? LOCALE_ES : LOCALE_EN);
}

static inline const char *menu_help(const char *key, const char *fallback) {
    if (!menu_spanish()) return fallback;
    const char *es = locale_help_in(LOCALE_ES, key, NULL);
    return es ? es : fallback;
}
