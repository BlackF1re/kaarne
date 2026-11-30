# Architecture

## Scope

The current deliverable is a small static control library, not a desktop shell.

| Layer | Owner |
|---|---|
| UI primitives and input state | libkaarne-ui |
| Layout, navigation, application state | Future Kaarne shell |
| Window management | Existing X11 window manager |
| Waveforms, ghosting, physical refresh | Display backend |
| Privileged system operations | Platform services |

## Stack

C11 + Xlib + Xft + Fontconfig (FreeType through Xft). GNU make and pkg-config are build-only dependencies.

The library draws directly to a caller-owned X11 drawable using one GC and one XftDraw. Colors and four font sizes are initialized once per canvas. No mandatory pixmaps, retained widget tree, compositor, event thread, timers, background process or image decoder.

The caller owns the event loop, layout, control IDs, application state, focus routing, XIM and dirty rectangles. Input primitives return results; they never perform system operations.

No PB626-specific driver access. The existing PB626 XDamage bridge remains responsible for display updates.

## Resource targets

These are shell targets, not measured library results.

- Idle PSS: 2–4 MiB initially; at most 6 MiB with panels and basic widgets.
- Stripped executable: at most 512 KiB, excluding libraries and assets.
- Input to X11 update: at most 20 ms.
- Page preparation: at most 50 ms p95.
- No periodic UI wakeups while hidden.

Measure on the target, including server-side resources and physical display latency separately.

## Roadmap

1. Control library and native/armhf CI.
2. Desktop, XDG application catalog and window switching.
3. Panels, widgets, settings and platform integration.
4. Hardware qualification and resource measurements.

No desktop screens are included in the current milestone.
