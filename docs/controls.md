# Control API

Include `<kaarne/ui.h>` and link `libkaarne-ui.a` with pkg-config libraries for x11, xft and fontconfig.

## Canvas

```c
KuCanvas ui = {0};
if (!ku_open(&ui, display, window, visual, colormap))
    return 1;
KuRect region = {24, 24, 300, 64};
ku_clip(&ui, region);
ku_clear(&ui, region);
ku_button(&ui, region, "Open", KU_PRIMARY, 0);
ku_unclip(&ui);
ku_close(&ui);
```

Use a drawable with the matching visual, depth and colormap. Call `ku_target` only for compatible drawables. Close the canvas before closing the display. Rectangles use screen pixels; callers supply valid geometry (maximum dimension 8192). No implicit flush or refresh.

## Controls

| API | Function |
|---|---|
| ku_surface, ku_text, ku_icon | Shared primitives |
| ku_button, ku_icon_button | Primary, secondary, quiet, focus, disabled |
| ku_checkbox, ku_radio, ku_switch | Selection, mixed checkbox, state |
| ku_field, ku_edit_field | Text field, static caret, error |
| ku_dropdown, ku_option | Selector and option rows |
| ku_segment, ku_row | Segmented selection and list rows |
| ku_slider, ku_progress | Range and progress |
| ku_scrollbar, ku_pagination | Discrete navigation |
| ku_status, ku_dialog | Feedback and opaque dialog |

Draw functions do not allocate widget objects or mutate application state. Supply flags explicitly. Clear the damaged background before repainting controls whose bounds or state changed. Compose dialogs and dropdowns with caller-owned options and actions; do not paint a dimming layer.

## Input

Route press/release to `ku_action` using stable nonzero IDs. Activate only on release inside the same enabled target, or keyboard activation of the focused ID. Cancel capture on focus loss or view change. Use `ku_focus_next` with enabled IDs in navigation order. The caller prevents key autorepeat for activation and excludes hidden/modal-background targets.

Use `ku_slider_input` and `ku_scroll_input` with one caller-owned drag state per active target. Commit values only on release. Cancel if disabled or hidden. Compose +/- and page arrows using normal action targets. The library does not update the system setting itself.

`KuEdit` edits a bounded caller-owned UTF-8 buffer. Insert committed text from XIM or another input method; handle key commands separately. Text editing is by Unicode code point, not grapheme. No clipboard, selection, bidi, shaping or XIM event integration yet. Rendering uses a bounded single-line path with fallback and ellipsis. External string inputs must be NUL-terminated. Insert sources must not overlap the edit buffer.

## Validation

`make check` tests input logic and X11 rendering under Xvfb at 16 and 24 bits. CI cross-compiles the library and test executables for armhf. Neither proves physical E-Ink quality or memory budgets.

The API is experimental. The shell, layout engine, theme switching, dropdown modality and window manager integration are not part of this milestone.
