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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GROUP = 1, SHIFT, LEVEL3, NUMBERS, HIDE, SEND };
typedef struct {
    KuRect rect;
    int action;
    KeyCode code;
} Key;

typedef struct {
    Display *display;
    Window root, window, owner, focus_window;
    Atom command, strut, partial, active;
    guint pending_source;
    KuCanvas canvas;
    KuRect bounds;
    Key keys[64];
    size_t count;
    KuInput touch;
    struct { gunichar codepoint; XftFont *font; } label_fonts[64];
    size_t next_font;
    XkbDescPtr map;
    XkbStateRec state;
    KeyCode shift_code, level3_code;
    unsigned level3_mask;
    int xkb_event, xi_opcode;
    bool visible, shift, level3, numbers;
    AtspiAccessible *field;
    guint hide_timer;
    GMainLoop *loop;
} Keyboard;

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
    int bottom = 0;
    unsigned long *clients = property(k, k->root, atom(k, "_NET_CLIENT_LIST"),
                                      XA_WINDOW, 4096, &count);
    for (unsigned long i = 0; i < count; i++) {
        XWindowAttributes attrs;
        if (clients[i] == k->window || !XGetWindowAttributes(k->display, clients[i], &attrs) ||
            attrs.map_state != IsViewable) continue;
        unsigned long n;
        unsigned long *reserved = property(k, clients[i], k->strut, XA_CARDINAL, 4, &n);
        if (n == 4 && reserved[3] < (unsigned long)(screen.height / 3) &&
            reserved[3] > (unsigned long)bottom) bottom = (int)reserved[3];
        if (reserved) XFree(reserved);
    }
    if (clients) XFree(clients);
    int height = MIN(285, screen.height / 3);
    k->bounds = (KuRect){0, screen.height - bottom - height, screen.width, height};
    XSizeHints hints = {.flags = USPosition | PPosition | PSize | PWinGravity,
        .x = 0, .y = k->bounds.y, .width = screen.width, .height = height,
        .win_gravity = NorthWestGravity};
    XSetWMNormalHints(k->display, k->window, &hints);
    unsigned long space[12] = {0};
    space[3] = (unsigned long)(bottom + height);
    space[11] = (unsigned long)(screen.width - 1);
    XChangeProperty(k->display, k->window, k->strut, XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)space, 4);
    XChangeProperty(k->display, k->window, k->partial, XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)space, 12);
    XMoveResizeWindow(k->display, k->window, 0, k->bounds.y,
                      (unsigned)screen.width, (unsigned)height);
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
    if (!k->level3_mask) k->level3 = false;
}

static const char *key_label(Keyboard *k, KeyCode code, char label[32]) {
    KeySym sym;
    unsigned consumed;
    unsigned mods = k->state.mods | (k->shift ? ShiftMask : 0) |
        (k->level3 ? k->level3_mask : 0);
    if (!code || !XkbLookupKeySym(k->display, code, XkbBuildCoreState(mods, k->state.group),
                                 &consumed, &sym)) return "";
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

static void key(Keyboard *k, int row, int start, int units, int total,
                int action, KeyCode code, const char *label, bool selected) {
    const int rows = k->numbers ? 5 : 4;
    int width = k->bounds.w - 8;
    int height = k->bounds.h - 8;
    KuRect r = {4 + start * width / total, 4 + row * height / rows,
        (start + units) * width / total - start * width / total - 4,
        (row + 1) * height / rows - row * height / rows - 4};
    if (action == SEND && (!code || !*label)) return;
    k->keys[k->count++] = (Key){r, action, code};
    XftFont *font = NULL;
    if (*label && !*g_utf8_next_char(label)) {
        gunichar codepoint = g_utf8_get_char(label);
        ku_text_width(&k->canvas, KU_BODY, label);
        XftFont *primary = k->canvas.fonts[KU_BODY], *fallback = k->canvas.fallback[KU_BODY];
        if ((!primary || !XftCharExists(k->display, primary, codepoint)) &&
            (!fallback || !XftCharExists(k->display, fallback, codepoint)))
            font = label_font(k, codepoint);
    }
    ku_button(&k->canvas, r, font ? "" : label, KU_SECONDARY_BUTTON, selected ? KU_SELECTED : 0);
    if (font) {
        int length = (int)strlen(label);
        XGlyphInfo extent;
        XftTextExtentsUtf8(k->display, font, (const FcChar8 *)label, length, &extent);
        ku_clip(&k->canvas, r);
        XftDrawStringUtf8(k->canvas.draw, &k->canvas.colors[KU_INK], font,
                          r.x + (r.w - extent.xOff) / 2,
                          r.y + (r.h + font->ascent - font->descent) / 2,
                          (const FcChar8 *)label, length);
        ku_unclip(&k->canvas);
    }
}

static int group_count(Keyboard *k) {
    if (k->map && k->map->ctrls && k->map->ctrls->num_groups)
        return k->map->ctrls->num_groups;
    int groups = 1;
    if (k->map && k->map->map)
        for (int i = k->map->min_key_code; i <= k->map->max_key_code; i++)
            groups = MAX(groups, XkbKeyNumGroups(k->map, i));
    return groups;
}

static void draw(Keyboard *k) {
    if (!k->visible) return;
    static const char *const rows[][13] = {
        {"TLDE","AE01","AE02","AE03","AE04","AE05","AE06","AE07","AE08","AE09","AE10","AE11","AE12"},
        {"AD01","AD02","AD03","AD04","AD05","AD06","AD07","AD08","AD09","AD10","AD11","AD12","BKSL"},
        {"AC01","AC02","AC03","AC04","AC05","AC06","AC07","AC08","AC09","AC10","AC11"},
        {"LSGT","AB01","AB02","AB03","AB04","AB05","AB06","AB07","AB08","AB09","AB10"}
    };
    XkbGetState(k->display, XkbUseCoreKbd, &k->state);
    k->count = 0;
    ku_surface(&k->canvas, (KuRect){0,0,k->bounds.w,k->bounds.h}, 0, KU_SURFACE, KU_SURFACE, 0);
    for (int row = !k->numbers; row < 4; row++) {
        int offset = row == 3 && !physical_key(k, "LSGT") ? 1 : 0;
        int cols = (row < 2 ? 13 : 11) - offset;
        for (int col = 0; col < cols; col++) {
            KeyCode code = physical_key(k, rows[row][col + offset]);
            char label[32];
            key(k, row - !k->numbers, col, 1, cols, SEND, code, key_label(k, code, label), false);
        }
    }
    int last = k->numbers ? 4 : 3;
    char group[24];
    snprintf(group, sizeof group, "%u/%d", (unsigned)k->state.group + 1, group_count(k));
    Atom type;
    int format;
    unsigned long count, remaining;
    unsigned char *rules = NULL;
    if (XGetWindowProperty(k->display, k->root, atom(k, "_XKB_RULES_NAMES"), 0, 256,
                           False, XA_STRING, &type, &format, &count, &remaining, &rules) == Success &&
        type == XA_STRING && format == 8 && rules) {
        const char *name = (const char *)rules;
        const char *end = name + count;
        for (int i = 0; i < 2 && name < end; i++) name += strlen(name) + 1;
        for (unsigned i = 0; i < k->state.group && name < end; i++) {
            const char *next = strchr(name, ',');
            name = next ? next + 1 : end;
        }
        if (name < end && *name) snprintf(group, sizeof group, "%.*s", (int)MIN(strcspn(name, ","), 10u), name);
    }
    if (rules) XFree(rules);
    key(k, last, 0, 2, 16, GROUP, 0, group, false);
    key(k, last, 2, 2, 16, NUMBERS, 0, "123", k->numbers);
    key(k, last, 4, 2, 16, SHIFT, 0, "⇧", k->shift);
    key(k, last, 6, 2, 16, LEVEL3, 0, "AltGr", k->level3);
    key(k, last, 8, 3, 16, SEND, XKeysymToKeycode(k->display, XK_space), "␣", false);
    key(k, last, 11, 2, 16, SEND, XKeysymToKeycode(k->display, XK_BackSpace), "⌫", false);
    key(k, last, 13, 2, 16, SEND, XKeysymToKeycode(k->display, XK_Return), "↵", false);
    key(k, last, 15, 1, 16, HIDE, 0, "⌄", false);
    XFlush(k->display);
}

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
        k->shift = k->level3 = k->numbers = false;
        ku_cancel(&k->touch);
    }
    if (k->visible != show) {
        k->visible = show;
        if (show) {
            place(k);
            XMapRaised(k->display, k->window);
            draw(k);
        } else XUnmapWindow(k->display, k->window);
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
    if (event->detail1) {
        AtspiStateSet *states = atspi_accessible_get_state_set(event->source);
        bool editable = states && atspi_state_set_contains(states, ATSPI_STATE_EDITABLE);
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
    schedule_hide(k);
}

static void activate(Keyboard *k, Key selected) {
    if (selected.action == HIDE) {
        visibility(k, false);
        return;
    }
    if (selected.action == GROUP)
        XkbLockGroup(k->display, XkbUseCoreKbd, (k->state.group + 1u) % (unsigned)group_count(k));
    else if (selected.action == SHIFT && k->shift_code) k->shift = !k->shift;
    else if (selected.action == LEVEL3 && k->level3_mask) k->level3 = !k->level3;
    else if (selected.action == NUMBERS) k->numbers = !k->numbers;
    else if (selected.action == SEND) {
        XkbGetState(k->display, XkbUseCoreKbd, &k->state);
        bool shift = k->shift && !(k->state.mods & ShiftMask);
        bool level3 = k->level3 && !(k->state.mods & k->level3_mask);
        if (shift) XTestFakeKeyEvent(k->display, k->shift_code, True, CurrentTime);
        if (level3) XTestFakeKeyEvent(k->display, k->level3_code, True, CurrentTime);
        XTestFakeKeyEvent(k->display, selected.code, True, CurrentTime);
        XTestFakeKeyEvent(k->display, selected.code, False, CurrentTime);
        if (level3) XTestFakeKeyEvent(k->display, k->level3_code, False, CurrentTime);
        if (shift) XTestFakeKeyEvent(k->display, k->shift_code, False, CurrentTime);
        k->shift = k->level3 = false;
    }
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
        if (!k->field || focus != k->focus_window) schedule_hide(k);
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
        if (e->xcookie.evtype == XI_RawButtonRelease && ((XIRawEvent *)e->xcookie.data)->detail == Button1)
            pointer_released(k);
        XFreeEventData(k->display, &e->xcookie);
    } else if (e->type == ClientMessage && e->xclient.window == k->root && e->xclient.message_type == k->command &&
               e->xclient.format == 32) {
        long request = e->xclient.data.l[0];
        Window owner = (Window)e->xclient.data.l[1];
        if (request == 1) {
            visibility(k, !k->visible);
        } else if (request == 2 && owner) {
            g_clear_object(&k->field);
            k->owner = owner;
            visibility(k, true);
        } else if (request == 3 && owner && owner == k->owner) schedule_hide(k);
    } else if ((e->type == ButtonPress || e->type == ButtonRelease) &&
               e->xbutton.window == k->window && e->xbutton.button == Button1) {
        KuEvent click = {e->type == ButtonPress ? KU_PRESS : KU_RELEASE,
                         e->xbutton.x, e->xbutton.y};
        for (size_t i = 0; i < k->count; i++)
            if (ku_action(&k->touch, (uint32_t)i + 1, k->keys[i].rect, true, click)) {
                activate(k, k->keys[i]);
                break;
            }
        if (e->type == ButtonRelease) ku_cancel(&k->touch);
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
        g_main_loop_quit(k->loop);
        return G_SOURCE_REMOVE;
    }
    if (k->pending_source) g_source_remove(k->pending_source);
    pending(k);
    return G_SOURCE_CONTINUE;
}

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
        if (argc != 3 || (strcmp(argv[1], "--show-for") && strcmp(argv[1], "--hide-for"))) return EXIT_FAILURE;
        char *end;
        unsigned long owner = strtoul(argv[2], &end, 0);
        if (!owner || *end || owner > UINT32_MAX) return EXIT_FAILURE;
        XEvent request = {0};
        request.xclient.type = ClientMessage;
        request.xclient.window = k.root;
        request.xclient.message_type = k.command;
        request.xclient.format = 32;
        request.xclient.data.l[0] = !strcmp(argv[1], "--show-for") ? 2 : 3;
        request.xclient.data.l[1] = (long)owner;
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
    XSelectInput(k.display, k.window, ExposureMask | ButtonPressMask | ButtonReleaseMask);
    XSelectInput(k.display, k.root, StructureNotifyMask | SubstructureNotifyMask | PropertyChangeMask);
    if (XQueryExtension(k.display, "XInputExtension", &k.xi_opcode, &event, &error)) {
        major = 2;
        minor = 1;
        if (XIQueryVersion(k.display, &major, &minor) == Success) {
            unsigned char bits[XIMaskLen(XI_RawButtonRelease)] = {0};
            XISetMask(bits, XI_RawButtonRelease);
            XIEventMask mask = {XIAllMasterDevices, sizeof bits, bits};
            XISelectEvents(k.display, k.root, &mask, 1);
        }
    }
    if (!ku_open(&k.canvas, k.display, k.window, DefaultVisual(k.display, screen),
                 DefaultColormap(k.display, screen))) return EXIT_FAILURE;
    reload_map(&k);
    atspi_set_timeout(200, 300);
    if (atspi_init() == 0) {
        AtspiEventListener *listener = atspi_event_listener_new(focus_changed, &k, NULL);
        if (!atspi_event_listener_register(listener, "object:state-changed:focused", NULL))
            g_clear_object(&listener);
    }
    k.loop = g_main_loop_new(NULL, FALSE);
    g_unix_fd_add(ConnectionNumber(k.display), G_IO_IN | G_IO_HUP | G_IO_ERR, connection, &k);
    k.pending_source = g_idle_add(pending, &k);
    g_main_loop_run(k.loop);
    return EXIT_SUCCESS;
}
