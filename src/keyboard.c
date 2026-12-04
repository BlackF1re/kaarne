/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XTest.h>
#include <atspi/atspi.h>
#include <glib-unix.h>
#include <xkbcommon/xkbcommon.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SEND = 1, SHIFT, SPACE, SYMBOLS, ENTER, DELETE, GROUP, ALTERNATE };
enum { LOWER, UPPER_ONCE, CAPS };
enum { NO_POPUP, CHARACTERS, LANGUAGES };
typedef struct {
    KuRect rect;
    int action;
    KeySym sym;
    char label[64];
    KeySym alternatives[3];
} Key;

typedef struct {
    Display *display;
    Window root, window, owner, focus_window;
    Atom command, strut, partial, active;
    guint pending_source;
    KuCanvas canvas;
    Pixmap buffer;
    int buffer_width, buffer_height;
    KuRect bounds;
    Key keys[64], choices[4], pressed;
    size_t count, choice_count;
    KuRect popup_bounds;
    struct { gunichar codepoint; XftFont *font; } label_fonts[64];
    size_t next_font;
    XkbDescPtr map;
    XkbStateRec state;
    KeyCode shift_code, level3_code;
    unsigned level3_mask;
    int xkb_event, xi_opcode;
    bool visible, preview, numbers, symbols, held;
    int repeat_ms;
    int shift, popup, hold_ms, double_ms, height, preview_height;
    bool preview_numbers;
    int key_gap, preview_key_gap;
    gint64 last_shift;
    guint hold_timer;
    AtspiAccessible *field;
    guint hide_timer, spare_timer;
    KeySym spare_symbols[256]; /* Leases of previously empty keycodes. */
    bool disconnected;
    GMainLoop *loop;
} Keyboard;

enum { MIN_KEY_GAP = 2, MAX_KEY_GAP = 14, DEFAULT_KEY_GAP = 6 };

static void preferences(Keyboard *k) {
    k->hold_ms = 450;
    k->repeat_ms = 100;
    k->double_ms = 320;
    k->height = 32;
    k->numbers = true;
    k->key_gap = DEFAULT_KEY_GAP;
    char *path = g_build_filename(g_get_user_config_dir(), "kaarne", "keyboard.conf", NULL);
    FILE *file = fopen(path, "r");
    g_free(path);
    if (!file) return;
    int hold, twice, height, numbers, gap = DEFAULT_KEY_GAP, repeat = 100;
    if (fscanf(file, "%d %d %d %d %d %d", &hold, &twice, &height, &numbers, &gap, &repeat) >= 4) {
        k->hold_ms = CLAMP(hold, 200, 1200);
        k->double_ms = CLAMP(twice, 150, 700);
        k->height = CLAMP(height, 22, 42);
        k->numbers = numbers != 0;
        k->key_gap = CLAMP(gap, MIN_KEY_GAP, MAX_KEY_GAP);
        k->repeat_ms = CLAMP(repeat, 50, 500);
    }
    fclose(file);
}

static bool has_number_row(Keyboard *k) {
    return k->preview ? k->preview_numbers : k->numbers;
}

static gboolean pending(gpointer data);

static Atom atom(Keyboard *k, const char *name) {
    return XInternAtom(k->display, name, False);
}

static unsigned long *property(Keyboard *k, Window w, Atom name, Atom type,
                               long limit, unsigned long *count) {
    Atom actual;
    int format;
    unsigned long remaining;
    unsigned char *data = NULL;
    *count = 0;
    if (XGetWindowProperty(k->display, w, name, 0, limit, False, type,
                           &actual, &format, count, &remaining, &data) == Success &&
        actual == type && format == 32) return (unsigned long *)data;
    if (data) XFree(data);
    *count = 0;
    return NULL;
}

static void place(Keyboard *k) {
    XWindowAttributes screen;
    if (!XGetWindowAttributes(k->display, k->root, &screen)) return;
    unsigned long count;
    int left = 0, right = 0, top = 0, bottom = 0;
    unsigned long *clients = property(k, k->root, atom(k, "_NET_CLIENT_LIST"),
                                      XA_WINDOW, 4096, &count);
    for (unsigned long i = 0; i < count; i++) {
        XWindowAttributes attrs;
        if (clients[i] == k->window || !XGetWindowAttributes(k->display, clients[i], &attrs) ||
            attrs.map_state != IsViewable) continue;
        unsigned long n;
        unsigned long *reserved = property(k, clients[i], k->strut, XA_CARDINAL, 4, &n);
        if (n == 4) {
            if (reserved[0] < (unsigned long)(screen.width / 2)) left = MAX(left, (int)reserved[0]);
            if (reserved[1] < (unsigned long)(screen.width / 2)) right = MAX(right, (int)reserved[1]);
            if (reserved[2] < (unsigned long)(screen.height / 2)) top = MAX(top, (int)reserved[2]);
            if (reserved[3] < (unsigned long)(screen.height / 2)) bottom = MAX(bottom, (int)reserved[3]);
        }
        if (reserved) XFree(reserved);
    }
    if (clients) XFree(clients);
    int height = screen.height * (k->preview ? k->preview_height : k->height) / 100;
    height = MIN(height, MAX(1, screen.height - top - bottom));
    k->bounds = (KuRect){left, screen.height - bottom - height, MAX(1, screen.width-left-right), height};
    XSizeHints hints = {.flags = USPosition | PPosition | PSize | PWinGravity,
        .x = left, .y = k->bounds.y, .width = k->bounds.w, .height = height,
        .win_gravity = NorthWestGravity};
    XSetWMNormalHints(k->display, k->window, &hints);
    unsigned long space[12] = {0};
    space[3] = (unsigned long)(bottom + height);
    space[10] = (unsigned long)left;
    space[11] = (unsigned long)(left + k->bounds.w - 1);
    XChangeProperty(k->display, k->window, k->strut, XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)space, 4);
    XChangeProperty(k->display, k->window, k->partial, XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)space, 12);
    XMoveResizeWindow(k->display, k->window, left, k->bounds.y,
                      (unsigned)k->bounds.w, (unsigned)height);
}

static KeyCode physical_key(Keyboard *k, const char *name) {
    if (!k->map || !k->map->names || !k->map->names->keys) return 0;
    for (int i = k->map->min_key_code; i <= k->map->max_key_code; i++)
        if (!strncmp(k->map->names->keys[i].name, name, XkbKeyNameLength)) return (KeyCode)i;
    return 0;
}

static void reload_map(Keyboard *k) {
    if (k->map) XkbFreeKeyboard(k->map, XkbAllComponentsMask, True);
    k->map = XkbGetKeyboard(k->display, XkbAllComponentsMask, XkbUseCoreKbd);
    k->shift_code = XKeysymToKeycode(k->display, XK_Shift_L);
    k->level3_code = XKeysymToKeycode(k->display, XK_ISO_Level3_Shift);
    k->level3_mask = 0;
    XModifierKeymap *modifiers = XGetModifierMapping(k->display);
    if (modifiers) {
        for (int i = 0; k->level3_code && i < 8 * modifiers->max_keypermod; i++)
            if (modifiers->modifiermap[i] == k->level3_code)
                k->level3_mask |= 1u << (i / modifiers->max_keypermod);
        XFreeModifiermap(modifiers);
    }
    if (k->map) XkbGetControls(k->display, XkbAllControlsMask, k->map);
}

static KeySym lookup(Keyboard *k, KeyCode code, unsigned mods) {
    KeySym sym = NoSymbol;
    unsigned consumed;
    if (code) XkbLookupKeySym(k->display, code, XkbBuildCoreState(mods, k->state.group), &consumed, &sym);
    return sym;
}

static const char *symbol_label(KeySym sym, char label[32]) {
    if (xkb_keysym_to_utf8((xkb_keysym_t)sym, label, 32) > 1 &&
        (unsigned char)label[0] >= 32 && label[0] != 127) return label;
    switch (sym) {
    case XK_dead_acute: return "´";
    case XK_dead_grave: return "\x60";
    case XK_dead_circumflex: return "^";
    case XK_dead_tilde: return "~";
    case XK_dead_diaeresis: return "¨";
    case XK_dead_cedilla: return "¸";
    case XK_dead_macron: return "\u00af";
    case XK_dead_breve: return "\u02d8";
    case XK_dead_abovedot: return "\u02d9";
    case XK_dead_abovering: return "\u02da";
    case XK_dead_doubleacute: return "\u02dd";
    case XK_dead_caron: return "\u02c7";
    case XK_dead_ogonek: return "\u02db";
    case XK_dead_iota: return "\u037a";
    case XK_Multi_key: return "Compose";
    default: return "";
    }
}

static XftFont *label_font(Keyboard *k, gunichar codepoint) {
    for (size_t i = 0; i < G_N_ELEMENTS(k->label_fonts); i++)
        if (k->label_fonts[i].codepoint == codepoint) return k->label_fonts[i].font;

    FcCharSet *characters = FcCharSetCreate();
    FcPattern *request = FcPatternCreate();
    XftFont *font = NULL;
    if (request && characters && FcCharSetAddChar(characters, codepoint)) {
        FcPatternAddCharSet(request, FC_CHARSET, characters);
        FcPatternAddDouble(request, FC_PIXEL_SIZE, 24);
        FcResult result;
        FcPattern *match = XftFontMatch(k->display, DefaultScreen(k->display), request, &result);
        if (match) font = XftFontOpenPattern(k->display, match);
    }
    if (request) FcPatternDestroy(request);
    if (characters) FcCharSetDestroy(characters);

    size_t index = k->next_font++ % G_N_ELEMENTS(k->label_fonts);
    if (k->label_fonts[index].font) XftFontClose(k->display, k->label_fonts[index].font);
    k->label_fonts[index].codepoint = codepoint;
    k->label_fonts[index].font = font;
    return font;
}

static int group_count(Keyboard *k) {
    if (k->map && k->map->ctrls && k->map->ctrls->num_groups)
        return CLAMP(k->map->ctrls->num_groups, 1, XkbNumKbdGroups);
    int groups = 1;
    if (k->map && k->map->map)
        for (int i = k->map->min_key_code; i <= k->map->max_key_code; i++)
            groups = MAX(groups, XkbKeyNumGroups(k->map, i));
    return MIN(groups, XkbNumKbdGroups);
}

static void group_name(Keyboard *k, unsigned group, char name[64]) {
    Atom group_atom = k->map && k->map->names ? k->map->names->groups[group] : None;
    char *xkb_name = group_atom ? XGetAtomName(k->display, group_atom) : NULL;
    if (xkb_name) {
        const char *label = xkb_name;
        if (!strcmp(label, "Russian")) label = "Русский";
        else if (!strcmp(label, "English (US)") || !strcmp(label, "English (UK)")) label = "English";
        g_strlcpy(name, label, 64);
        if (!g_utf8_validate(name, -1, NULL)) g_snprintf(name, 64, "%u", group + 1);
        XFree(xkb_name);
    } else g_snprintf(name, 64, "%u", group + 1);
}

static KeySym unicode(gunichar ch) {
    return (KeySym)xkb_utf32_to_keysym(ch);
}

static void add_character(Key *key, KeySym sym) {
    if (sym == NoSymbol || sym == key->sym) return;
    char label[32];
    if (!*symbol_label(sym, label)) return;
    for (size_t i = 0; i < G_N_ELEMENTS(key->alternatives); i++) {
        if (key->alternatives[i] == sym) return;
        if (key->alternatives[i] == NoSymbol) {
            key->alternatives[i] = sym;
            return;
        }
    }
}

static void text_label(Keyboard *k, KuRect r, KuFont size, const char *label, bool center) {
    if (*label && !*g_utf8_next_char(label)) {
        gunichar cp = g_utf8_get_char(label);
        ku_text_width(&k->canvas, size, label);
        XftFont *primary = k->canvas.fonts[size], *fallback = k->canvas.fallback[size];
        if ((!primary || !XftCharExists(k->display, primary, cp)) &&
            (!fallback || !XftCharExists(k->display, fallback, cp))) {
            XftFont *font = label_font(k, cp);
            if (font) {
                XGlyphInfo extent;
                int length = (int)strlen(label);
                XftTextExtentsUtf8(k->display, font, (const FcChar8 *)label, length, &extent);
                ku_clip(&k->canvas, r);
                XftDrawStringUtf8(k->canvas.draw, &k->canvas.colors[KU_INK], font,
                    r.x + (center ? (r.w - extent.xOff) / 2 : 0),
                    r.y + (r.h + font->ascent - font->descent) / 2, (const FcChar8 *)label, length);
                ku_unclip(&k->canvas);
                return;
            }
        }
    }
    ku_text(&k->canvas, r, size, KU_INK, label, center);
}

static void shift_icon(Keyboard *k, KuRect r) {
    KuCanvas *c = &k->canvas;
    int x = r.x + r.w / 2, y = r.y + r.h / 2;
    int d = MIN(11, MIN(r.w, r.h) / 4), s = d / 2;
    XPoint points[] = {{x,y-d},{x+d,y},{x+s,y},{x+s,y+d},
                      {x-s,y+d},{x-s,y},{x-d,y},{x,y-d}};
    XSetForeground(c->display, c->gc, c->colors[KU_INK].pixel);
    if (k->shift == LOWER) {
        XSetLineAttributes(c->display, c->gc, 2, LineSolid, CapRound, JoinRound);
        XDrawLines(c->display, c->drawable, c->gc, points, G_N_ELEMENTS(points), CoordModeOrigin);
        XSetLineAttributes(c->display, c->gc, 0, LineSolid, CapButt, JoinMiter);
    } else {
        int raise = k->shift == CAPS ? 3 : 0;
        for (size_t i = 0; i < G_N_ELEMENTS(points); i++) points[i].y -= raise;
        XFillPolygon(c->display, c->drawable, c->gc, points, G_N_ELEMENTS(points), Complex, CoordModeOrigin);
        if (raise) XFillRectangle(c->display, c->drawable, c->gc, x-s, y+d+1, 2*s+1, 2);
    }
}

static void paint_key(Keyboard *k, const Key *key) {
    KuRect r = key->rect;
    bool pressed = k->pressed.action && r.x == k->pressed.rect.x && r.y == k->pressed.rect.y;
    ku_surface(&k->canvas, r, 10, KU_PAPER, KU_INK, pressed ? 3 : 1);
    if (key->action == SHIFT) {
        shift_icon(k, r);
        return;
    }
    if (key->alternatives[0]) {
        char hint[32];
        const char *label = symbol_label(key->alternatives[0], hint);
        int w = ku_text_width(&k->canvas, KU_META, label) + 2;
        text_label(k, (KuRect){r.x+r.w-w-3,r.y+1,w,18}, KU_META, label, true);
        r.y += 4;
        r.h -= 4;
    }
    text_label(k, r, key->action == SPACE || key->action == SYMBOLS ? KU_SECONDARY : KU_BODY,
               key->label, true);
}

static Key *key(Keyboard *k, int row, int rows, int start, int units, int total,
                int action, KeySym sym, const char *label) {
    int width = k->bounds.w - 12, height = k->bounds.h - 8;
    int gap = k->preview ? k->preview_key_gap : k->key_gap;
    int x = 6 + start * width / total;
    int y = 4 + row * height / rows;
    int column_width = 6 + (start + units) * width / total - x;
    int row_height = 4 + (row + 1) * height / rows - y;
    int horizontal_gap = MIN(gap, MAX(0, column_width - 8));
    int vertical_gap = MIN(gap, MAX(0, row_height - 8));
    Key *result = &k->keys[k->count++];
    *result = (Key){.rect = {x + horizontal_gap/2, y + vertical_gap/2,
        column_width - horizontal_gap, row_height - vertical_gap}, .action = action, .sym = sym};
    g_strlcpy(result->label, label, sizeof result->label);
    return result;
}

static Key *symbol_key(Keyboard *k, int row, int rows, int start, int units, int total, KeySym sym) {
    char label[32];
    return key(k, row, rows, start, units, total, SEND, sym, symbol_label(sym, label));
}

static void letters(Keyboard *k, int row, int rows, bool russian) {
    static const char *const physical[][13] = {
        {"AD01","AD02","AD03","AD04","AD05","AD06","AD07","AD08","AD09","AD10","AD11","AD12","BKSL"},
        {"AC01","AC02","AC03","AC04","AC05","AC06","AC07","AC08","AC09","AC10","AC11"},
        {"LSGT","AB01","AB02","AB03","AB04","AB05","AB06","AB07","AB08","AB09","AB10"}
    };
    static const gunichar ru[][11] = {
        {U'й',U'ц',U'у',U'к',U'е',U'н',U'г',U'ш',U'щ',U'з',U'х'},
        {U'ф',U'ы',U'в',U'а',U'п',U'р',U'о',U'л',U'д',U'ж',U'э'},
        {U'я',U'ч',U'с',U'м',U'и',U'т',U'ь',U'б',U'ю'}
    };
    static const gunichar hints[][11] = {
        {'%','\\','|','=','[',']','<','>','{','}',U'°'},
        {'@','#',U'₽','_','&','-','+','(',')','/','~'},
        {'*','"','\'',':',';','!','?','\\','%'}
    };
    static const char *const english_hints[] = {"1234567890{}|", "@#$%&-+():\"", "<*\"\':;!?[]>"};
    for (int line = 0; line < 3; line++) {
        int columns = russian ? (line == 2 ? 9 : 11) : (line == 0 ? 13 : 11);
        int total = 4 * columns + (line == 2 ? 10 : 0);
        if (line == 2) key(k, row+line, rows, 0, 5, total, SHIFT, NoSymbol, "");
        for (int i = 0; i < columns; i++) {
            int start = 4*i + (line == 2 ? 5 : 0);
            unsigned mods = k->state.mods & (ShiftMask | LockMask | k->level3_mask);
            KeyCode code = russian ? 0 : physical_key(k, physical[line][i]);
            KeySym lower = lookup(k, code, mods);
            bool caps_letter = g_unichar_isalpha(xkb_keysym_to_utf32((xkb_keysym_t)lower));
            if (k->shift == UPPER_ONCE || (k->shift == CAPS && caps_letter)) mods |= ShiftMask;
            gunichar cp = ru[line][MIN(i, 10)];
            bool upper = (k->shift != LOWER || (mods & ShiftMask)) != ((mods & LockMask) != 0);
            KeySym sym = russian ? unicode(upper ? g_unichar_toupper(cp) : cp) : lookup(k, code, mods);
            Key *letter = symbol_key(k, row+line, rows, start, 4, total, sym);
            if (russian) {
                add_character(letter, unicode(hints[line][i]));
                if (cp == U'е') add_character(letter, unicode(upper ? U'Ё' : U'ё'));
                if (cp == U'х') add_character(letter, unicode(upper ? U'Ъ' : U'ъ'));
            } else {
                if (caps_letter) add_character(letter, unicode(english_hints[line][i]));
                if (k->level3_mask) {
                    add_character(letter, lookup(k, code, mods | k->level3_mask));
                    add_character(letter, lookup(k, code, mods | ShiftMask | k->level3_mask));
                }
                if (!caps_letter) add_character(letter, lookup(k, code, mods ^ ShiftMask));
            }
        }
        if (line == 2) key(k, row+line, rows, total-5, 5, total, DELETE, XK_BackSpace, "⌫");
    }
}

static void number_row(Keyboard *k, int rows, bool russian) {
    static const char *const physical[] = {"AE01","AE02","AE03","AE04","AE05",
        "AE06","AE07","AE08","AE09","AE10"};
    bool shifted = k->shift == UPPER_ONCE && !k->symbols;
    const char *labels = shifted ? "!@#$%^&*()" : "1234567890";
    const char *other = shifted ? "1234567890" : "!@#$%^&*()";
    for (int i = 0; i < 10; i++) {
        Key *number = symbol_key(k, 0, rows, i, 1, 10, unicode((unsigned char)labels[i]));
        if (!russian) {
            KeyCode code = physical_key(k, physical[i]);
            add_character(number, lookup(k, code, 0));
            add_character(number, lookup(k, code, ShiftMask));
            if (k->level3_mask) add_character(number, lookup(k, code, k->level3_mask));
        }
        add_character(number, unicode((unsigned char)other[i]));
    }
    if (!russian) {
        static const char *const extra[] = {"TLDE","AE11","AE12"};
        for (int i = 0; i < 3; i++) {
            Key *key = &k->keys[i * 4];
            KeyCode code = physical_key(k, extra[i]);
            add_character(key, lookup(k, code, 0));
            add_character(key, lookup(k, code, ShiftMask));
        }
    }
}

static void build_keys(Keyboard *k) {
    char language[64];
    group_name(k, k->state.group, language);
    bool russian = !strcmp(language, "Русский");
    k->count = 0;
    int row = 0, rows = 4 + (has_number_row(k) || k->symbols);
    if (has_number_row(k) || k->symbols) {
        number_row(k, rows, russian);
        row++;
    }
    if (!k->symbols) letters(k, row, rows, russian);
    else {
        static const char *const symbols[] = {"@#$%&-+()/", "*\"':;!?_=", "\\|~<>[]{}"};
        for (int line = 0; line < 3; line++) {
            int length = (int)strlen(symbols[line]);
            int total = line == 2 ? length+1 : length;
            for (int i = 0; i < length; i++)
                symbol_key(k, row+line, rows, i, 1, total, unicode((unsigned char)symbols[line][i]));
            if (line == 2) key(k, row+line, rows, length, 1, total, DELETE, XK_BackSpace, "⌫");
        }
    }
    int last = rows - 1, total = 100;
    key(k, last, rows, 0, 14, total, SYMBOLS, NoSymbol, k->symbols ? "ABC" : "?123");
    Key *comma = symbol_key(k, last, rows, 14, 9, total, XK_comma);
    add_character(comma, unicode(U'☺'));
    add_character(comma, unicode(':'));
    add_character(comma, unicode(';'));
    key(k, last, rows, 23, 54, total, SPACE, XK_space, language);

    Key *period = symbol_key(k, last, rows, 77, 9, total, XK_period);
    add_character(period, unicode('!'));
    add_character(period, unicode('?'));
    key(k, last, rows, 86, 14, total, ENTER, XK_Return, "↵");
}

/* Xft may retain a Picture referencing the old Pixmap. Retarget before
 * releasing it, and invalidate geometry so the next show redraws fully. */
static void release_buffer(Keyboard *k) {
    if (!k->buffer) return;
    ku_target(&k->canvas, k->window);
    XFreePixmap(k->display, k->buffer);
    k->buffer = None;
    k->buffer_width = k->buffer_height = 0;
}

static void draw(Keyboard *k) {
    if (!k->visible) return;
    if (!k->buffer || k->buffer_width != k->bounds.w || k->buffer_height != k->bounds.h) {
        Pixmap next = XCreatePixmap(k->display, k->window, k->bounds.w, k->bounds.h,
                                    DefaultDepth(k->display, DefaultScreen(k->display)));
        ku_target(&k->canvas, next);
        if (k->buffer) XFreePixmap(k->display, k->buffer);
        k->buffer = next;
        k->buffer_width = k->bounds.w;
        k->buffer_height = k->bounds.h;
    }
    XkbGetState(k->display, XkbUseCoreKbd, &k->state);
    build_keys(k);
    ku_clear(&k->canvas, (KuRect){0,0,k->bounds.w,k->bounds.h});
    for (size_t i = 0; i < k->count; i++)
        if (*k->keys[i].label || k->keys[i].action == SHIFT) paint_key(k, &k->keys[i]);
    if (k->popup) {
        ku_surface(&k->canvas, k->popup_bounds, 9, KU_PAPER, KU_INK, 2);
        for (size_t i = 0; i < k->choice_count; i++) {
            const Key *choice = &k->choices[i];
            if (k->pressed.action == choice->action && k->pressed.rect.x == choice->rect.x &&
                k->pressed.rect.y == choice->rect.y)
                ku_surface(&k->canvas, choice->rect, 7, KU_PAPER, KU_INK, 2);
            if (k->popup == LANGUAGES)
                ku_radio(&k->canvas, choice->rect, choice->label, i == k->state.group ? KU_SELECTED : 0);
            else text_label(k, choice->rect, KU_BODY, choice->label, true);
        }
    }
    XCopyArea(k->display, k->buffer, k->window, k->canvas.gc, 0, 0,
              k->bounds.w, k->bounds.h, 0, 0);
    XFlush(k->display);
}

static void clear_press(Keyboard *k);

static void cancel_hide(Keyboard *k) {
    if (k->hide_timer) g_source_remove(k->hide_timer);
    k->hide_timer = 0;
}

static void visibility(Keyboard *k, bool show) {
    cancel_hide(k);
    if (!show) {
        if (k->owner) {
            XEvent e = {0};
            e.xclient.type = ClientMessage;
            e.xclient.window = k->owner;
            e.xclient.message_type = k->command;
            e.xclient.format = 32;
            e.xclient.data.l[0] = 3;
            XSendEvent(k->display, k->owner, False, NoEventMask, &e);
        }
        k->owner = None;
        k->shift = LOWER;
        k->preview = k->symbols = k->held = false;
        k->popup = NO_POPUP;
        clear_press(k);
    }
    if (k->visible != show) {
        k->visible = show;
        if (show) {
            preferences(k);
            place(k);
            XMapRaised(k->display, k->window);
            draw(k);
        } else {
            XUnmapWindow(k->display, k->window);
            release_buffer(k);
        }
    }
    XFlush(k->display);
    if (!k->pending_source) k->pending_source = g_idle_add(pending, k);
}

static gboolean hide_later(gpointer data) {
    Keyboard *k = data;
    k->hide_timer = 0;
    visibility(k, false);
    return G_SOURCE_REMOVE;
}

static void schedule_hide(Keyboard *k) {
    if (k->visible && !k->hide_timer) k->hide_timer = g_timeout_add(180, hide_later, k);
}

static void focus_changed(AtspiEvent *event, void *data) {
    Keyboard *k = data;
    if (!event->source) {
        g_boxed_free(ATSPI_TYPE_EVENT, event);
        return;
    }
    if (event->detail1 && !k->preview) {
        AtspiStateSet *states = atspi_accessible_get_state_set(event->source);
        AtspiRole role=atspi_accessible_get_role(event->source,NULL);
        bool editable = role==ATSPI_ROLE_TERMINAL || role==ATSPI_ROLE_PASSWORD_TEXT ||
            (states && atspi_state_set_contains(states, ATSPI_STATE_EDITABLE));
        if (states) g_object_unref(states);
        if (editable) {
            int revert;
            XGetInputFocus(k->display, &k->focus_window, &revert);
            g_set_object(&k->field, event->source);
            k->owner = None;
            visibility(k, true);
        } else if (!k->owner) {
            g_clear_object(&k->field);
            schedule_hide(k);
        }
    } else if (k->field == event->source) {
        g_clear_object(&k->field);
        if (!k->owner) schedule_hide(k);
    }
    g_boxed_free(ATSPI_TYPE_EVENT, event);
}

static bool is_xterm(Keyboard *k, Window window) {
    while (window && window != k->root) {
        XClassHint hint = {0};
        if (XGetClassHint(k->display, window, &hint)) {
            const char *classes[]={"XTerm","UXTerm","URxvt","Rxvt","st","Alacritty","kitty","Konsole","Gnome-terminal","xfce4-terminal","LXTerminal","Tilix","Terminator"};
            bool terminal=false;
            for(unsigned i=0;i<sizeof classes/sizeof classes[0];i++)
                if((hint.res_class&&!g_ascii_strcasecmp(hint.res_class,classes[i]))||(hint.res_name&&!g_ascii_strcasecmp(hint.res_name,classes[i])))terminal=true;
            if (hint.res_name) XFree(hint.res_name);
            if (hint.res_class) XFree(hint.res_class);
            if (terminal) {
                XWindowAttributes bounds;
                Window root, child;
                int x, y, local_x, local_y;
                unsigned mask;
                return XGetWindowAttributes(k->display, window, &bounds) &&
                    XQueryPointer(k->display, window, &root, &child, &x, &y, &local_x, &local_y, &mask) &&
                    ku_contains((KuRect){0, 0, bounds.width, bounds.height}, local_x, local_y);
            }
        }
        Window root, parent, *children = NULL;
        unsigned count;
        if (!XQueryTree(k->display, window, &root, &parent, &children, &count)) return false;
        if (children) XFree(children);
        window = parent;
    }
    return false;
}

static void pointer_released(Keyboard *k) {
    Window root, child;
    int x, y, local_x, local_y;
    unsigned mask;
    if (!XQueryPointer(k->display, k->root, &root, &child, &x, &y, &local_x, &local_y, &mask)) return;
    if (k->visible && ku_contains(k->bounds, x, y)) return;
    if (k->owner && child) {
        /* The owner reports its own field clicks. Only clicks outside its
           top-level window are handled here, including reparenting WMs. */
        XWindowAttributes a;
        Window ignored;
        int ox, oy;
        if (XGetWindowAttributes(k->display, k->owner, &a) &&
            XTranslateCoordinates(k->display, k->owner, k->root, 0, 0, &ox, &oy, &ignored) &&
            ku_contains((KuRect){ox, oy, a.width, a.height}, x, y)) return;
    }
    if (k->field) {
        AtspiComponent *component = atspi_accessible_get_component_iface(k->field);
        if (component) {
            gboolean hit = atspi_component_contains(component, x, y, ATSPI_COORD_TYPE_SCREEN, NULL);
            g_object_unref(component);
            if (hit) {
                visibility(k, true);
                return;
            }
        }
    }
    Window focus;
    int revert;
    XGetInputFocus(k->display, &focus, &revert);
    if (!k->preview && focus > PointerRoot && is_xterm(k, focus)) {
        k->focus_window = focus;
        k->owner = None;
        g_clear_object(&k->field);
        visibility(k, true);
        return;
    }
    schedule_hide(k);
}

static gboolean delayed_pointer(gpointer data){pointer_released(data);return G_SOURCE_REMOVE;}
static bool same_symbol(KeySym a, KeySym b) {
    if (a == b) return true;
    uint32_t cp = xkb_keysym_to_utf32((xkb_keysym_t)b);
    return cp && cp == xkb_keysym_to_utf32((xkb_keysym_t)a);
}

/* Keep a lease until the input burst has settled: immediate remapping can
 * corrupt events still queued in other X11 clients. Never restore a key
 * whose binding was changed by another client or by a new XKB layout. */
static void release_spares(Keyboard *k) {
    int min,max,width;
    XGrabServer(k->display);
    XDisplayKeycodes(k->display,&min,&max);
    KeySym *map=XGetKeyboardMapping(k->display,min,max-min+1,&width);
    XModifierKeymap *mods=XGetModifierMapping(k->display);
    if(map&&mods)for(int i=min;i<=max;i++)if(k->spare_symbols[i]){
        bool ours=true,found=false;
        for(int j=0;j<width;j++){
            KeySym sym=map[(i-min)*width+j];
            if(sym==k->spare_symbols[i])found=true;
            else if(sym!=NoSymbol)ours=false;
        }
        for(int j=0;j<8*mods->max_keypermod;j++)if(mods->modifiermap[j]==i)ours=false;
        if(ours&&found){KeySym empty=NoSymbol;XChangeKeyboardMapping(k->display,i,1,&empty,1);}
        k->spare_symbols[i]=NoSymbol;
    }
    if(map)XFree(map);
    if(mods)XFreeModifiermap(mods);
    XUngrabServer(k->display);XSync(k->display,False);
    if(!k->pending_source)k->pending_source=g_idle_add(pending,k);
}
static gboolean spare_expire(gpointer data){
    Keyboard *k=data;k->spare_timer=0;release_spares(k);return G_SOURCE_REMOVE;
}
static void spare_touch(Keyboard *k){
    if(k->spare_timer)g_source_remove(k->spare_timer);
    k->spare_timer=g_timeout_add(2000,spare_expire,k);
}
static KeyCode spare_key(Keyboard *k, KeySym sym) {
    int min, max, width;
    XGrabServer(k->display);
    XDisplayKeycodes(k->display, &min, &max);
    KeySym *map = XGetKeyboardMapping(k->display, min, max-min+1, &width);
    XModifierKeymap *modifiers=XGetModifierMapping(k->display);
    if (!map||!modifiers) {
        if(map)XFree(map);
        if(modifiers)XFreeModifiermap(modifiers);
        XUngrabServer(k->display);XFlush(k->display);return 0;
    }
    KeyCode spare = 0;
    for (int i = max; i >= min; i--) {
        bool used = false;
        for(int j=0;j<8*modifiers->max_keypermod;j++)used|=modifiers->modifiermap[j]==i;
        for (int j = 0; j < width; j++) used |= map[(i-min)*width+j] != NoSymbol;
        if (!used) {
            spare = (KeyCode)i;
            break;
        }
    }
    XFree(map);XFreeModifiermap(modifiers);
    if (spare) {
        XChangeKeyboardMapping(k->display, spare, 1, &sym, 1);
        k->spare_symbols[spare]=sym;
    }
    XUngrabServer(k->display);XSync(k->display,False);
    return spare;
}

static void type_symbol(Keyboard *k, KeySym sym) {
    if (!sym || k->preview) return;
    XkbGetState(k->display, XkbUseCoreKbd, &k->state);
    unsigned mods = k->state.mods & (ShiftMask | LockMask | k->level3_mask);
    unsigned levels[] = {0, ShiftMask, k->level3_mask, ShiftMask | k->level3_mask};
    KeyCode code = 0;
    unsigned add = 0;
    int min, max;
    XDisplayKeycodes(k->display, &min, &max);
    for (size_t i = 0; i < G_N_ELEMENTS(levels) && !code; i++) {
        if ((i == 1 && !k->shift_code) || (i >= 2 && !k->level3_mask)) continue;
        for (int j = min; j <= max; j++) {
            if (same_symbol(lookup(k, (KeyCode)j, mods | levels[i]), sym)) {
                code = (KeyCode)j;
                add = levels[i] & ~mods;
                break;
            }
        }
    }
    if (!code) code = spare_key(k, sym);
    if (!code) return;
    if(k->spare_symbols[code])spare_touch(k);
    if (add & ShiftMask) XTestFakeKeyEvent(k->display, k->shift_code, True, CurrentTime);
    if (add & k->level3_mask) XTestFakeKeyEvent(k->display, k->level3_code, True, CurrentTime);
    XTestFakeKeyEvent(k->display, code, True, CurrentTime);
    XTestFakeKeyEvent(k->display, code, False, CurrentTime);
    if (add & k->level3_mask) XTestFakeKeyEvent(k->display, k->level3_code, False, CurrentTime);
    if (add & ShiftMask) XTestFakeKeyEvent(k->display, k->shift_code, False, CurrentTime);
}

static void select_group(Keyboard *k, unsigned group) {
    if (!k->preview) XkbLockGroup(k->display, XkbUseCoreKbd, group);
    k->shift = LOWER;
    k->last_shift = 0;
    k->symbols = false;
}

static void activate(Keyboard *k, Key key) {
    if (key.action == SHIFT) {
        gint64 now = g_get_monotonic_time();
        if (k->shift == LOWER) {
            k->shift = UPPER_ONCE;
            k->last_shift = now;
        } else if (k->shift == UPPER_ONCE && now - k->last_shift <= k->double_ms * 1000) {
            k->shift = CAPS;
        } else k->shift = LOWER;
    } else if (key.action == SYMBOLS) {
        k->symbols = !k->symbols;
        if (k->shift == UPPER_ONCE) k->shift = LOWER;
    } else if (key.action != GROUP) {
        type_symbol(k, key.sym);
        if (k->shift == UPPER_ONCE && key.action != DELETE) k->shift = LOWER;
    }
}

static gboolean repeat_delete(gpointer data) {
    Keyboard *k = data;
    type_symbol(k, XK_BackSpace);
    return G_SOURCE_CONTINUE;
}

static gboolean hold(gpointer data) {
    Keyboard *k = data;
    k->hold_timer = 0;
    Key *key = &k->pressed;
    if (!key->action) return G_SOURCE_REMOVE;
    if (key->action == DELETE) {
        k->held = true;
        repeat_delete(k);
        k->hold_timer = g_timeout_add(k->repeat_ms, repeat_delete, k);
        return G_SOURCE_REMOVE;
    }
    if (key->action == SPACE) {
        int groups = group_count(k);
        if (groups == 2) {
            select_group(k, (k->state.group+1) % groups);
            k->held = true;
        } else if (groups > 2) {
            k->held = true;
            k->popup = LANGUAGES;
            int width = MIN(370, k->bounds.w-16);
            int height = MIN(54, (k->bounds.h-18)/groups);
            k->popup_bounds = (KuRect){(k->bounds.w-width)/2, 4, width, height*groups+12};
            for (int i = 0; i < groups; i++) {
                Key *choice = &k->choices[i];
                *choice = (Key){.rect = {k->popup_bounds.x+7,10+i*height,width-14,height},
                    .action = GROUP, .sym = (KeySym)i};
                group_name(k, i, choice->label);
            }
            k->choice_count = groups;
        }
    } else if (key->alternatives[0]) {
        k->held = true;
        k->popup = CHARACTERS;
        k->choice_count = 0;
        while (k->choice_count < G_N_ELEMENTS(key->alternatives) &&
               key->alternatives[k->choice_count]) k->choice_count++;
        int width = 50, height = 43;
        int total = (int)k->choice_count * width;
        int x = CLAMP(key->rect.x+(key->rect.w-total)/2, 4, k->bounds.w-total-4);
        int y = MAX(4,key->rect.y-height-3);
        k->popup_bounds = (KuRect){x,y,total,height};
        for (size_t i = 0; i < k->choice_count; i++) {
            Key *choice = &k->choices[i];
            *choice = (Key){.rect = {x+(int)i*width,y,width,height},
                .action = ALTERNATE, .sym = key->alternatives[i]};
            char label[32];
            g_strlcpy(choice->label, symbol_label(choice->sym, label), sizeof choice->label);
        }
    }
    draw(k);
    return G_SOURCE_REMOVE;
}

static Key *key_at(Key *keys, size_t count, int x, int y) {
    for (size_t i = 0; i < count; i++)
        if (ku_contains(keys[i].rect, x, y)) return &keys[i];
    return NULL;
}

static void clear_press(Keyboard *k) {
    if (k->hold_timer) g_source_remove(k->hold_timer);
    k->hold_timer = 0;
    k->pressed.action = 0;
}

static void release(Keyboard *k, int x, int y) {
    Key pressed = k->pressed;
    clear_press(k);
    bool inside = pressed.action && ku_contains(pressed.rect, x, y);
    if (k->popup == LANGUAGES && k->held) {
        k->held = false;
        draw(k);
        return;
    }
    if (k->popup) {
        Key *choice = key_at(k->choices, k->choice_count, x, y);
        if (k->popup == CHARACTERS && !choice && inside && k->choice_count == 1)
            choice = &k->choices[0];
        if (choice) {
            k->popup = NO_POPUP;
            if (choice->action == GROUP) select_group(k, (unsigned)choice->sym);
            else activate(k, *choice);
        } else if (!inside) k->popup = NO_POPUP;
    } else if (!k->held && inside) activate(k, pressed);
    k->held = false;
    draw(k);
}

static void process(Keyboard *k, XEvent *e) {
    if (e->type == Expose && e->xexpose.count == 0) draw(k);
    else if (e->type == ConfigureNotify && e->xconfigure.window == k->root && k->visible) {
        place(k);
        draw(k);
    } else if (e->type == PropertyNotify && e->xproperty.atom == k->active) {
        Window focus;
        int revert;
        XGetInputFocus(k->display, &focus, &revert);
        if (!k->preview && focus != k->focus_window && (!k->owner || focus != k->owner)) schedule_hide(k);
    } else if (e->type == MappingNotify) {
        XRefreshKeyboardMapping(&e->xmapping);
        reload_map(k);
        draw(k);
    } else if (e->type == k->xkb_event) {
        XkbEvent *event = (XkbEvent *)e;
        if (event->any.xkb_type == XkbMapNotify) XkbRefreshKeyboardMapping(&event->map);
        if (event->any.xkb_type != XkbStateNotify) reload_map(k);
        draw(k);
    } else if (e->type == GenericEvent && e->xcookie.extension == k->xi_opcode &&
               XGetEventData(k->display, &e->xcookie)) {
        if ((e->xcookie.evtype == XI_RawButtonRelease && ((XIRawEvent *)e->xcookie.data)->detail == Button1) ||
            e->xcookie.evtype==XI_RawTouchEnd)
            g_timeout_add(70,delayed_pointer,k);
        XFreeEventData(k->display, &e->xcookie);
    } else if (e->type == ClientMessage && e->xclient.window == k->root && e->xclient.message_type == k->command &&
               e->xclient.format == 32) {
        long request = e->xclient.data.l[0];
        Window owner = (Window)e->xclient.data.l[1];
        if (request == 1) {
            visibility(k, !k->visible);
        } else if ((request == 2 || request == 4) && owner) {
            g_clear_object(&k->field);
            k->owner = owner;
            k->preview = request == 4;
            if (k->preview) {
                k->preview_height = CLAMP(e->xclient.data.l[2],22,42);
                k->preview_numbers = e->xclient.data.l[3] != 0;
                long gap = e->xclient.data.l[4];
                k->preview_key_gap = gap ? CLAMP(gap, MIN_KEY_GAP, MAX_KEY_GAP) : k->key_gap;
                k->shift = LOWER;
                k->popup = NO_POPUP;
                k->symbols = k->held = false;
                clear_press(k);
            }
            visibility(k, true);
            place(k);
            draw(k);
        } else if (request == 3 && owner && owner == k->owner) schedule_hide(k);
        else if (request == 5) {
            preferences(k);
            if (k->visible) {
                place(k);
                draw(k);
            }
        }
    } else if (e->type == ButtonPress && e->xbutton.window == k->window && e->xbutton.button == Button1) {
        clear_press(k);
        k->held = false;
        Key *key = k->popup ? key_at(k->choices, k->choice_count, e->xbutton.x, e->xbutton.y) :
            key_at(k->keys, k->count, e->xbutton.x, e->xbutton.y);
        if (key && (key->sym || key->action != SEND)) {
            k->pressed = *key;
            if (key->alternatives[0] || key->action == SPACE || key->action == DELETE)
                k->hold_timer = g_timeout_add(k->hold_ms, hold, k);
        }
        draw(k);
    } else if (e->type == MotionNotify && e->xmotion.window == k->window && k->pressed.action &&
               (!k->held || k->pressed.action == DELETE) && !ku_contains(k->pressed.rect,e->xmotion.x,e->xmotion.y)) {
        clear_press(k);
        draw(k);
    } else if (e->type == ButtonRelease && e->xbutton.window == k->window && e->xbutton.button == Button1) {
        release(k, e->xbutton.x, e->xbutton.y);
    }
}

static gboolean pending(gpointer data) {
    Keyboard *k = data;
    k->pending_source = 0;
    while (XPending(k->display)) {
        XEvent event;
        XNextEvent(k->display, &event);
        process(k, &event);
    }
    return G_SOURCE_REMOVE;
}

static gboolean connection(gint fd, GIOCondition condition, gpointer data) {
    Keyboard *k = data;
    (void)fd;
    if (condition & (G_IO_HUP | G_IO_ERR)) {
        k->disconnected=true;g_main_loop_quit(k->loop);
        return G_SOURCE_REMOVE;
    }
    if (k->pending_source) g_source_remove(k->pending_source);
    pending(k);
    return G_SOURCE_CONTINUE;
}

static gboolean stop_keyboard(gpointer data){Keyboard *k=data;g_main_loop_quit(k->loop);return G_SOURCE_REMOVE;}

static int window_error(Display *display, XErrorEvent *event) {
    (void)display;
    if (event->error_code == BadWindow || event->error_code == BadDrawable) return 0;
    char message[160];
    XGetErrorText(display, event->error_code, message, sizeof message);
    fprintf(stderr, "kaarne-keyboard: %s (request %u)\n", message, event->request_code);
    return 0;
}

int main(int argc, char **argv) {
    setlocale(LC_ALL, "");
    Keyboard k = {0};
    k.display = XOpenDisplay(NULL);
    if (!k.display) return EXIT_FAILURE;
    XSetErrorHandler(window_error);
    int screen = DefaultScreen(k.display), opcode, error, event;
    int major = XkbMajorVersion, minor = XkbMinorVersion;
    if (!XkbQueryExtension(k.display, &opcode, &k.xkb_event, &error, &major, &minor) ||
        !XTestQueryExtension(k.display, &event, &error, &major, &minor)) return EXIT_FAILURE;
    unsigned xkb_events = XkbNewKeyboardNotifyMask | XkbMapNotifyMask | XkbStateNotifyMask;
    XkbSelectEvents(k.display, XkbUseCoreKbd, xkb_events, xkb_events);
    k.root = RootWindow(k.display, screen);
    k.command = atom(&k, "_KAARNE_KEYBOARD");
    k.active = atom(&k, "_NET_ACTIVE_WINDOW");
    if (argc != 1) {
        long operation = 0, height = 0, numbers = 0, gap = 0;
        if (argc == 3 && !strcmp(argv[1], "--show-for")) operation = 2;
        else if (argc == 3 && !strcmp(argv[1], "--hide-for")) operation = 3;
        else if ((argc == 5 || argc == 6) && !strcmp(argv[1], "--preview-for")) {
            operation = 4;
            char *end;
            height = strtol(argv[3], &end, 10);
            if (*end || height < 22 || height > 42) return EXIT_FAILURE;
            if (strcmp(argv[4], "0") && strcmp(argv[4], "1")) return EXIT_FAILURE;
            numbers = argv[4][0] == '1';
            if (argc == 6) {
                gap = strtol(argv[5], &end, 10);
                if (*end || gap < MIN_KEY_GAP || gap > MAX_KEY_GAP) return EXIT_FAILURE;
            }
        } else if (argc == 2 && !strcmp(argv[1], "--reload")) operation = 5;
        else return EXIT_FAILURE;
        unsigned long owner = 0;
        if (operation != 5) {
            char *end;
            owner = strtoul(argv[2], &end, 0);
            if (!owner || *end || owner > UINT32_MAX) return EXIT_FAILURE;
        }
        XEvent request = {0};
        request.xclient.type = ClientMessage;
        request.xclient.window = k.root;
        request.xclient.message_type = k.command;
        request.xclient.format = 32;
        request.xclient.data.l[0] = operation;
        request.xclient.data.l[1] = (long)owner;
        request.xclient.data.l[2] = height;
        request.xclient.data.l[3] = numbers;
        request.xclient.data.l[4] = gap;
        Status sent = XSendEvent(k.display, k.root, False, SubstructureNotifyMask, &request);
        XCloseDisplay(k.display);
        return sent ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    k.window = XCreateSimpleWindow(k.display, k.root, 0, 0, 1, 1, 0, 0, WhitePixel(k.display, screen));
    k.strut = atom(&k, "_NET_WM_STRUT");
    k.partial = atom(&k, "_NET_WM_STRUT_PARTIAL");
    Atom dock = atom(&k, "_NET_WM_WINDOW_TYPE_DOCK");
    XChangeProperty(k.display, k.window, atom(&k, "_NET_WM_WINDOW_TYPE"), XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)&dock, 1);
    XWMHints hints = {.flags = InputHint, .input = False};
    XSetWMHints(k.display, k.window, &hints);
    XStoreName(k.display, k.window, "Kaarne Keyboard");
    XSelectInput(k.display, k.window, ExposureMask | ButtonPressMask | ButtonReleaseMask | Button1MotionMask);
    XSelectInput(k.display, k.root, StructureNotifyMask | SubstructureNotifyMask | PropertyChangeMask);
    if (XQueryExtension(k.display, "XInputExtension", &k.xi_opcode, &event, &error)) {
        major = 2;
        minor = 2;
        if (XIQueryVersion(k.display, &major, &minor) == Success) {
            unsigned char bits[XIMaskLen(XI_RawTouchEnd)] = {0};
            XISetMask(bits, XI_RawButtonRelease);
            if(major>2||(major==2&&minor>=2))XISetMask(bits,XI_RawTouchEnd);
            XIEventMask mask = {XIAllMasterDevices, sizeof bits, bits};
            XISelectEvents(k.display, k.root, &mask, 1);
        }
    }
    if (!ku_open(&k.canvas, k.display, k.window, DefaultVisual(k.display, screen),
                 DefaultColormap(k.display, screen))) return EXIT_FAILURE;
    reload_map(&k);
    preferences(&k);
    atspi_set_timeout(200, 300);
    int a11y=atspi_init();
    if (a11y == 0 || a11y == 1) {
        AtspiEventListener *listener = atspi_event_listener_new(focus_changed, &k, NULL);
        if (!atspi_event_listener_register(listener, "object:state-changed:focused", NULL)){
            fprintf(stderr,"Kaarne keyboard: unable to subscribe to accessibility focus events\n");
            g_clear_object(&listener);
        }
    } else {
        fprintf(stderr,"Kaarne keyboard: accessibility bus unavailable (%d)\n",a11y);
    }
    k.loop = g_main_loop_new(NULL, FALSE);
    g_unix_fd_add(ConnectionNumber(k.display), G_IO_IN | G_IO_HUP | G_IO_ERR, connection, &k);
    k.pending_source = g_idle_add(pending, &k);
    g_unix_signal_add(SIGTERM,stop_keyboard,&k);
    g_unix_signal_add(SIGINT,stop_keyboard,&k);
    g_main_loop_run(k.loop);
    if(!k.disconnected){release_spares(&k);XCloseDisplay(k.display);}
    return EXIT_SUCCESS;
}
