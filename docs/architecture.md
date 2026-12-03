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

The desktop owns generic UI and user-session policy; the OS owns authorization, kernel interfaces, hardware adaptation and system-wide safeguards. Use standard Linux APIs first and optional narrowly scoped adapters where no portable interface exists. The renderer is not a desktop component. Settings are rendered in the resident C shell from builtin and independently discovered provider manifests; read/write jobs run in short-lived headless backends. No device-specific graphical settings applications or Python runtime are required by Kaarne.

Battery monitoring uses a nonblocking Linux power_supply uevent socket in the existing poll loop and a periodic verification fallback. The selected system battery is sampled from a single sysfs device; peripheral batteries and absent devices are excluded. Modal backdrops are temporary X11 pixmaps with a bounded grayscale conversion buffer; unsupported visuals, allocation/capture failure, or screens over four million pixels use an opaque gray fallback. The filter is a generic implementation of the GPL-2.0-or-later pb626-linux sleep transform, with no board or runtime dependency.

The lock/sleep and dialog backdrops now use the same visual.h filter and striped X11 capture code. There is no second copy of the algorithm. A modal capture uses one byte per logical screen pixel and one 32-row XImage at a time, plus the X-server pixmap during the dialog.

Power lifecycle requests have a dedicated process slot, independent of catalog, settings reads and brightness. Unattended sleep/shutdown defer during settings writes; explicit power requests remain available, with actual hardware arbitration and inhibitors owned by the OS.
