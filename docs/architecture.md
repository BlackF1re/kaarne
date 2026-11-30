# Architecture

| Component | Responsibility |
|---|---|
| Kaarne | Workspace, navigation, panels, window requests, settings |
| libkaarne-ui | Xlib/Xft controls, focus, input and clipped rendering |
| Desktop helper | XDG entries, GIO launching, themed icon decoding |
| Window manager | X11 window placement, focus and fullscreen |
| Display backend | Physical refresh, waveforms and ghosting |
| Platform adapter | Device-specific settings and power operations |

The resident shell uses C11, Xlib, Xft, Fontconfig and Xext (XSync idle alarms). Short-lived desktop helpers use GIO and GdkPixbuf. The shell owns one event loop, one canvas and one 48 × 48 staging image. The cache holds up to 64 grayscale icons. Applications remain separate X11 clients.

The catalog updates on filesystem events. Configuration uses atomic replacement under XDG_CONFIG_HOME.

## Resource budgets

| Metric | Target |
|---|---|
| Idle shell PSS | 2–4 MiB initially; ≤6 MiB with panels |
| Stripped shell | ≤512 KiB |
| Input to X11 | ≤20 ms |
| Page preparation p95 | ≤50 ms |
| Idle CPU | Event-driven, near zero |

Measure PSS, helper peak PSS, X11 resources, CPU and physical update latency independently. CI enforces a 6 MiB resident shell PSS budget and a 1% CPU limit over 65 seconds with 1000 catalog entries. ARM builds execute input and render tests under QEMU.

## Ownership

The desktop owns generic UI and user-session policy; the OS owns authorization, kernel interfaces, hardware adaptation and system-wide safeguards. Use standard Linux APIs first and optional narrowly scoped adapters where no portable interface exists. The renderer is not a desktop component. Board-specific display and maintenance tools run on demand as normal applications. The migration is staged: system clock, storage, full idle policy, network selection UI and battery-protection configuration still need further work; a fallback settings application must remain available until replacement coverage is complete.
