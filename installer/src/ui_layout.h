// Pure layout geometry helpers for the launcher's Settings page (no SDL renderer dependency so unit tests can verify
// non-overlapping regions across notice heights and narrow/two-column Controls splits).
#pragma once

typedef struct {
    float area_x, area_y, area_w, area_h;
    float notice_y, notice_h;
    float footer_y, footer_h;
    float launcher_card_h, launcher_card_gap;
} UiSettingsLayout;

typedef struct {
    float left_x, left_w;
    float right_x, right_w;
    float top_y, bottom_y;
    float left_h, right_h;
    int stacked;
} UiControlsSplit;

#define UI_SETTINGS_ROW_H 50.0f
#define UI_SETTINGS_ROW_GAP 6.0f
#define UI_SETTINGS_ROW_PITCH (UI_SETTINGS_ROW_H + UI_SETTINGS_ROW_GAP)
#define UI_CONTROLS_NOTE_H 28.0f

static inline UiSettingsLayout ui_settings_layout(float card_x, float card_y, float card_w, float card_h,
                                                  int notice_lines) {
    UiSettingsLayout l;
    const float pad_x = 24.0f;
    const float header_end = card_y + 132.0f;   // tab rule at card_y + 80 + 52
    const float area_top_gap = 12.0f;
    const float footer_h = 44.0f;
    const float footer_pad_bot = 12.0f;
    const float notice_gap_footer = 10.0f;
    const float notice_gap_area = 8.0f;
    const float max_notice_h = 56.0f;

    l.area_x = card_x + pad_x;
    l.area_w = card_w - 2.0f * pad_x;
    l.area_y = header_end + area_top_gap;
    l.footer_h = footer_h;
    l.footer_y = card_y + card_h - footer_pad_bot - footer_h;

    // Reserve max_notice_h above the footer so list height stays stable when switching between 1-line and 2-line help.
    l.area_h = (l.footer_y - notice_gap_footer - max_notice_h - notice_gap_area) - l.area_y;
    if (l.area_h < 0.0f) l.area_h = 0.0f;

    if (notice_lines <= 0) {
        l.notice_h = 0.0f;
        l.notice_y = l.footer_y - notice_gap_footer;
    } else {
        l.notice_h = notice_lines == 1 ? 38.0f : max_notice_h;
        l.notice_y = l.footer_y - notice_gap_footer - l.notice_h;
    }

    // Fit 4 action cards inside area_h with clean gaps and zero overlap into the notice banner.
    l.launcher_card_gap = 8.0f;
    float ch = (l.area_h - 3.0f * l.launcher_card_gap) / 4.0f;
    if (ch > 78.0f) ch = 78.0f;
    if (ch < 56.0f) ch = 56.0f;
    l.launcher_card_h = ch;
    return l;
}

static inline UiControlsSplit ui_controls_split(float x, float y, float w, float h) {
    UiControlsSplit s;
    const float gutter = 18.0f;
    s.top_y = y;
    s.bottom_y = y + h;
    if (w >= 860.0f) {
        s.stacked = 0;
        s.left_x = x;
        s.left_w = (float)(int)((w - gutter) * 0.57f);
        s.right_x = x + s.left_w + gutter;
        s.right_w = x + w - s.right_x;
        s.left_h = h;
        s.right_h = h;
    } else {
        s.stacked = 1;
        s.left_x = x;
        s.left_w = w;
        s.right_x = x;
        s.right_w = w;
        s.left_h = (float)(int)((h - gutter) * 0.56f);
        s.right_h = h - gutter - s.left_h;
    }
    return s;
}
