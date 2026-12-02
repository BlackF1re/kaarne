/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_UI_H
#define KAARNE_UI_H

#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KU_TEXT_LIMIT 4096
#define KU_MIN_TARGET 64
#define KU_GAP 8
#define KU_MARGIN 24
#define KU_MAX_DIM 8192

typedef struct { int x, y, w, h; } KuRect;
typedef enum { KU_PAPER, KU_SURFACE, KU_LINE, KU_CONTROL, KU_MUTED,
    KU_DISABLED, KU_ACTION, KU_INK, KU_COLOR_COUNT } KuColor;
typedef enum { KU_META, KU_SECONDARY, KU_BODY, KU_TITLE, KU_FONT_COUNT } KuFont;
typedef enum { KU_NORMAL=0, KU_FOCUSED=1, KU_UNAVAILABLE=2,
    KU_SELECTED=4, KU_MIXED=8, KU_ERROR=16 } KuFlags;
typedef enum { KU_PRIMARY, KU_SECONDARY_BUTTON, KU_QUIET } KuButton;
typedef enum { KU_UNKNOWN, KU_PENDING, KU_CONFIRMED, KU_STALE,
    KU_FAILED, KU_NOT_AVAILABLE } KuStatus;
typedef enum { KU_HORIZONTAL, KU_VERTICAL } KuAxis;
typedef enum { KU_HOME, KU_GRID, KU_WINDOWS, KU_SETTINGS, KU_WIFI,
    KU_BATTERY, KU_SUN, KU_KEYBOARD, KU_REFRESH, KU_POWER, KU_FOLDER,
    KU_TERMINAL, KU_LEFT, KU_RIGHT, KU_DOWN, KU_CLOSE, KU_CHECK,
    KU_PLUS, KU_MINUS, KU_SEARCH, KU_MOON, KU_LOCK, KU_WIFI_OFF, KU_UP } KuIcon;

typedef struct {
    Display *display;
    Drawable drawable;
    Visual *visual;
    Colormap colormap;
    GC gc;
    XftDraw *draw;
    XftColor colors[KU_COLOR_COUNT];
    XftFont *fonts[KU_FONT_COUNT], *fallback[KU_FONT_COUNT];
    unsigned allocated; int font_percent; char font_family[128];
    KuRect clip;
    bool clipped;
    bool (*icon_renderer)(void *, KuRect, KuIcon, KuColor);
    void *icon_context;
} KuCanvas;

/* Caller owns the display, drawable and event loop. Zero-init before open. */
bool ku_open(KuCanvas *, Display *, Drawable, Visual *, Colormap);
void ku_close(KuCanvas *);
void ku_target(KuCanvas *, Drawable);
void ku_font_scale(KuCanvas *, int percent);
void ku_theme(KuCanvas *, int theme);
void ku_reload_font(KuCanvas *);
void ku_clip(KuCanvas *, KuRect);
void ku_unclip(KuCanvas *);
void ku_clear(KuCanvas *, KuRect);
void ku_surface(KuCanvas *, KuRect, int radius, KuColor fill, KuColor border, int stroke);
int ku_text_width(KuCanvas *, KuFont, const char *);
void ku_text(KuCanvas *, KuRect, KuFont, KuColor, const char *, bool center);
void ku_icon(KuCanvas *, KuRect, KuIcon, KuColor);
void ku_icon_native(KuCanvas *, KuRect, KuIcon, KuColor);
void ku_wifi_status(KuCanvas *, KuRect, int bars, int state);
void ku_light_status(KuCanvas *, KuRect, bool on, KuColor);
void ku_round_control(KuCanvas *, KuRect, int kind, unsigned flags);
/* 74 x 62 status indicator. Label and fill are independent; unknown=-1. */
void ku_battery(KuCanvas *, int x, int y, int percent, bool charging, bool full, const char *label);
void ku_button(KuCanvas *, KuRect, const char *, KuButton, unsigned flags);
void ku_icon_button(KuCanvas *, KuRect, KuIcon, unsigned flags);
void ku_checkbox(KuCanvas *, KuRect, const char *, unsigned flags);
void ku_radio(KuCanvas *, KuRect, const char *, unsigned flags);
void ku_switch(KuCanvas *, KuRect, const char *, unsigned flags);
void ku_field(KuCanvas *, KuRect, const char *, unsigned flags);
size_t ku_field_cursor(KuCanvas *, KuRect, const char *, size_t, bool, int);
void ku_edit_field(KuCanvas *, KuRect, const char *, size_t cursor, unsigned flags);
void ku_dropdown(KuCanvas *, KuRect, const char *, bool expanded, unsigned flags);
void ku_option(KuCanvas *, KuRect, const char *, unsigned flags);
void ku_segment(KuCanvas *, KuRect, const char *, unsigned flags);
void ku_row(KuCanvas *, KuRect, const char *, const char *, unsigned flags);
void ku_progress(KuCanvas *, KuRect, int value, int max);
void ku_slider(KuCanvas *, KuRect, int value, int max, unsigned flags);
void ku_scrollbar(KuCanvas *, KuRect, KuAxis, int position, int page, int total, unsigned flags);
void ku_pagination(KuCanvas *, KuRect, int index, int count, unsigned flags);
void ku_status(KuCanvas *, KuRect, KuStatus, const char *, const char *);
void ku_dialog(KuCanvas *, KuRect, const char *, const char *);
bool ku_contains(KuRect, int x, int y);
KuRect ku_intersect(KuRect, KuRect);
int ku_range_value(KuRect, KuAxis, int x, int y, int max);
KuRect ku_scroll_thumb(KuRect, KuAxis, int position, int page, int total);
int ku_scroll_value(KuRect, KuAxis, int coordinate, int offset, int page, int total);

/* Stable, nonzero IDs. No allocation, timers or callbacks. */
typedef struct { uint32_t focus, capture; } KuInput;
typedef enum { KU_PRESS, KU_RELEASE, KU_CANCEL, KU_ACTIVATE, KU_MOTION } KuEventKind;
typedef struct { KuEventKind kind; int x, y; } KuEvent;
bool ku_action(KuInput *, uint32_t id, KuRect, bool enabled, KuEvent);
uint32_t ku_focus_next(uint32_t current, const uint32_t *enabled, size_t count, bool reverse);
void ku_cancel(KuInput *);

typedef struct { bool active; int offset; } KuScrollDrag;
bool ku_scroll_input(KuScrollDrag *, KuRect, KuAxis, int position,
                     int page, int total, KuEvent, int *next);
typedef struct { bool active; int offset; } KuRangeDrag;
/* Returns a preview on press/motion/release; only release commits. */
bool ku_slider_input(KuRangeDrag *, KuRect, int max, int current, KuEvent, int *next);

/* Caller-owned UTF-8 buffer; capacity includes NUL. Code point editing, not grapheme editing. */
typedef struct { char *text; size_t capacity, cursor; } KuEdit;
bool ku_edit_init(KuEdit *, char *, size_t);
bool ku_edit_insert(KuEdit *, const char *, size_t);
bool ku_edit_backspace(KuEdit *);
bool ku_edit_delete(KuEdit *);
void ku_edit_move(KuEdit *, bool right);
void ku_edit_edge(KuEdit *, bool end);
#endif
