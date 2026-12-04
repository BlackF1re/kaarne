# Design system

Based on the v4 design boards and v0.2 shell requirements.

[Download the editable Penpot design](kaarne.penpot) and import it as a file in Penpot. It contains the PocketBook 626 Plus layouts in both orientations and a catalog of core controls.

| Token | RGB |
|---|---|
| Paper | #FFFFFF |
| Surface | #EEEEEE |
| Line | #CCCCCC |
| Control | #777777 |
| Muted | #555555 |
| Disabled | #999999 |
| Action | #222222 |
| Ink | #000000 |

Values align with 16-level grayscale. Actual panel output depends on the display pipeline.

| Typography | Size / line height |
|---|---|
| Title, bold | 32 / 40 px |
| Body | 24 / 32 px |
| Secondary | 20 / 28 px |
| Metadata | 18 / 24 px |

Roboto preferred; DejaVu Sans fallback via Fontconfig. Grayscale antialiasing. Text scale: 85–120%.

- Grid: 8 px. Outer margin: 24 px.
- Target: at least 64 × 64 px; full rows are interactive.
- Target gap: at least 8 px; on-screen keyboard exception: 4 px.
- Corner radii: 8, 16, 20, 24 px.
- Borders: 2 px. Focus: 3 px.
- Icons: 24, 32, 40 px, rounded line ends and joins, 2 px stroke. Native vector paths avoid an SVG runtime.

## Interaction

- White background; no shadows, gradients, translucent overlays or decorative headings.
- No hover, animation, blinking cursor, spinner or inertial scrolling.
- Redraw the changed region; preserve the surrounding image.
- Apply slider changes on release; support explicit increment/decrement.
- Scrollbars and pagination use discrete page steps. Drag commits on release.
- Focus is visible; keyboard activation and pointer/touch activation share semantics.
- State is explicit: confirmed, pending, unavailable, unknown, stale, failed.
- Display last known values with timestamps; never invent a successful state.
- Dialogs use opaque local surfaces. Confirm destructive actions and explain consequences.
- The shell does not choose physical waveforms.

Themes: light, dark and monochrome. Light is the default.

### Status battery and modal backdrop

The status battery is 74 × 62 px including its centered metadata label. It uses an elongated rounded outline, proportional fill with a grayscale fractional-pixel edge, and a rounded lightning silhouette during Charging. Full is shown only when the battery reports Full, using the same font and placement; no animation. Modal dialogs keep their original solid panel and use a frozen, 16-gray, white-dimmed 3 × 3 fixed-point Gaussian backdrop, including the status and navigation bars. Only the modal accepts input. The backdrop is calculated once per open or geometry change, then released on close. No compositor or persistent framebuffer is required.

### Reader controls and edge docks

The battery uses Action gray, with an optional metadata label. The Wi-Fi indicator uses the supplied 40-pixel silhouettes with Action and Line tokens for filled and empty arcs, and optional dBm metadata when the driver reports it. The power and light buttons are 64-pixel circular targets with traced 40-pixel masks from the supplied references. The navigation dock and optional running-window tabs can be placed on any edge; the selected tab has no line on the application-facing side. Horizontal tab widths use measured title text and overflow cycles through the window list. Hold duration is configurable. Vertical tabs wrap at UTF-8 boundaries and grow along the edge. Titles larger than available space are elided. No compositor or extra resident service.

Status customization: show or hide clock, date, frontlight, Wi-Fi and battery independently; battery and Wi-Fi labels remain separate preferences. Status can be placed above or below the work area or follow navigation automatically. Unsupported sensors are omitted, and the remaining right-aligned indicators close the gaps. The frontlight uses the existing on/off bulb glyph without its circular button background. If all items are hidden, the bar retains its Quick settings entry point. Native sliders preserve the grab offset, preview only changed local regions during motion, clamp beyond their endpoints, and commit on release; arrow keys adjust a focused slider and Home/End select endpoints. No additional resident service.

UX invariants: overflow tabs reserve a disjoint 64px target, including a return from the last page. A tab changes or closes only the window captured at press time. Window rows carry the XID rather than a mutable index. Compact settings grids preserve touch targets in reduced work areas. With navigation hidden, Quick settings contains Home, Applications and Windows. Explicit logout exits session supervision rather than restarting the shell.



Short work areas use compact columns on the fixed settings screens; the shortcut editor suppresses its duplicate footer when the keyboard needs the space. Error dialogs wrap messages and expose a single Close action. Hardware button assignments are read at the next idle gesture, with no extra polling service or session restart.

Layout export additionally audits real target geometry at 120% text scale in conservatively reduced work areas, including all settings pages, keyboard forms, hidden navigation and full hardware network settings. Targets must be inside the active work area and must not overlap.

Physical power actions preempt disposable catalog/icon/connectivity jobs, with catalog reload preserved. Lock requests do not depend on the application helper. Queued touchscreen power operations re-check the foreign keyboard grab before cutting power. Right-click is reserved for application context actions, not destructive primary actions.

Panel overview uses one independent checkbox and one configuration row for each of Status bar, Navigation panel and Application tabs. Horizontal panels own both corners; same-edge docks stack from the outside (status, navigation, tabs), and side docks use the remaining height. A hidden panel has no reservation. Status visibility is independent of its individual indicators. The keyboard shortcut Super+F3 remains available even when all panels are hidden.

Wi-Fi status glyphs use a single 5px stroke on the native 40px grid: all concentric arcs, filled or empty, have identical thickness and rounded ends. The disconnected slash and monitor dashes use the same stroke; three inner monitor dashes preserve separation at this size. The no-internet badge retains a smaller negative-space exclamation mark for legibility. Signal thresholds, palette tokens, labels and radio-off visibility are unchanged. Raster tests cover all five signal levels and three exceptional states.

![Wi-Fi status glyphs: all signal levels and exceptional states](wifi-status.svg)

The illustration uses the actual 40 × 40 pixel masks from `src/canvas.c`, enlarged 3× without interpolation in the default light palette. It is a documentation asset, not a runtime dependency.

## Kaarne UI redesign (v7, first implementation)

The root settings view uses semantic named icons, 64px rows and four capability-filtered groups. USB tethering is no longer a network-page control. The existing on-demand companion opens at a requested section; its backend and authorization are unchanged. Quick settings attach to the status edge, use circular stateful controls, and dispatch a 500ms hold on release to the canonical page instead of the short action. The Wi-Fi SSID is a best-effort standard kernel query; unknown or invalid names retain the Wi-Fi label. The existing icon helper loads only requested semantic names (symbolic first), using the bounded application cache. Native line icons remain the fallback; status Wi-Fi and battery rendering remain unchanged. No new runtime service or dependency is introduced. Further work: themed icons throughout the control library, complete native settings detail layouts, theme picker, modern SSID backend, and physical/CI qualification.

The symbolic fallback theme is a small, licensed Tabler subset. Shell controls share the same semantic lookup and cache; native arrows and the status battery/Wi-Fi masks are retained. The Xft target is used for four-bit coverage blending via XRender (already an Xft dependency). No icon pixmaps are kept on the X server. The on-demand icon theme picker stores only the selected theme name in the user configuration; caches are invalidated on closing it.

### Focused settings sections

Deep links from the shell open an on-demand companion at exactly one section, without a second navigation selector. The standalone command retains the section selector for recovery and administration. An unavailable deep link is reported rather than redirected to an unrelated page. An existing companion with potentially unsaved input is not silently replaced. Battery protection is independently accessible from Power & Battery whenever the system advertises its policy capability, even when idle handling belongs to the OS. Read-only system locale is displayed as information, not a fake navigation target.

Quick settings distinguish selected states by inverted foreground and background even in monochrome mode, paginate independently of the underlying workspace if the available edge is short, and keep controls reachable in fullscreen. The normal layout retains the same touch geometry. All four attachment edges are covered by target-boundary and target-count checks in the exported-layout fixture.

SSID display uses the asynchronous standard NetworkManager/iwd query with the kernel fallback. Unknown or invalid names remain a generic Wi-Fi label; absence of a service does not show a modal failure.

The power-off picker uses the shared companion theme, a two-column action area on tall displays and a side action area on wide displays. Preview scaling preserves the actual display aspect ratio; saving and crop calculations retain the existing bounded decoder and atomic replacement. Feedback is inline; clearing an existing saved image requires confirmation. The editable-layout exporter follows the nested widget hierarchy and tests actual slider drag.

### Transient backdrops

The shutter reuses the existing four-bit reflected filter used by dialogs and sleep covers. A filtered root snapshot is captured once before mapping the overlay, with a Shape bounding cutout for the live status bar. On systems without Shape the status dock is raised instead. A separate full-screen backdrop consumes outside taps through release; it is destroyed on dismissal, external focus loss, rotation, idle blank or sleep preparation. The status bar and shutter meet at a single-pixel separator. Active circles use the surface token (inverted only for strict monochrome). Idle blank remains a genuinely blank screen, not a sleep artwork screen. No compositor or additional daemon is required.

### Application tabs

Horizontal tabs put a 28px application icon before the window label; narrow vertical tabs stack a 24px icon above wrapped text rather than squeezing both into an unreadable row. The live `_NET_WM_ICON` is preferred with a bounded property read, followed by the desktop-entry theme icon and a generic window icon. Existing image storage is reused. Active tabs use a subtle surface and a short content-edge marker (also visible in monochrome). Holding a tab dispatches exactly one ordinary window-close request at the configured monotonic deadline while the primary button is still down. Leaving the target, hiding the dock or opening a modal cancels the gesture; release after a successful hold cannot activate another tab. Applications retain their own unsaved-document confirmation.

### Dropdowns and back navigation

Native dropdowns use a flat chevron, one quiet outline around the option group, 64px targets and a checkmark on the current value. Tapping outside the expanded group or pressing Escape/Back dismisses the group before leaving the page; keyboard traversal remains available. Tk comboboxes share the palette, focus border and larger touch-oriented popup rows, limited to six visible choices. Successful edits and cancellation return to the actual parent rather than adding a reverse edge to the history. Ancestor navigation unwinds the stack, while global workspace entry points reset it. Shortcut writes cannot be abandoned midway through their helper transaction.

The backdrop is a visual filter, not a privacy or authentication boundary. Its full-screen pixmap is transient X-server memory (about 1.48 MiB at 758×1024 and 16 bits/pixel), plus the existing capture's temporary one-byte-per-pixel buffer. No such pixmap survives shutter dismissal. The existing secure-lock and system sleep lifecycle are unchanged. The native X11 test validates actual pixels, input isolation, focus restoration and malformed icon data.

### Companion settings controls

On-demand settings use the same 24px body / 32px title, 24px margins, 64px touch targets, 16px button radius, 12px dropdown radius and grayscale tokens as native settings. The Tk widget engine retains text editing, focus and state but uses Kaarne nine-slice surfaces, check/radio indicators, flat chevrons, paginated options with selection marks and numeric minus/plus steppers. Long settings sections and device/network lists use discrete pages with edge arrows and a page counter; no scrollbar is present. The back chevron closes a focused companion and returns to the native settings center. Widget variables and pending operation state persist across page turns. No resident process or runtime library was added.

Wi-Fi credentials and power-off image selection use the shared companion dialogs instead of toolkit dialogs. The image editor uses a native-style slider with a 64px interaction band, and only decodes the final crop on release. Native companion tests cover dark/120% form pagination and selecting from long option lists in portrait and landscape. Image-file listing is paginated and uses the current user's permissions; no additional backend dependency.

The companion integration fixture visits every section and page in both orientations, checks visibility and hit-target bounds, and exports actual screenshots under the CI artifact `kaarne-settings-previews`. Focused deep links are laid out before input is accepted. Modal dialogs restore parent focus and close handling when dismissed.

Settings use the shell's libkaarne-ui controls, palette, typography, symbolic icons and native pagination. Providers are asynchronous bounded one-shot processes with authoritative readback.

### Home, symbolic icons and About

Home uses the configured grid for both application tiles and two-cell horizontal widgets, without permanent action buttons or a separate widget band. Widget preferences default to off. The built-in symbolic UI pack takes precedence over external themes for matching shell glyphs; application icon theming is unchanged. Semantic controls never flash legacy drawings during asynchronous loading. Structural arrows, focus indicators, and measured battery/Wi-Fi status graphics remain native. Frontlight controls use the original Tabler bulb/bulb-off pair. The status bar allocates space only to a lit frontlight. About starts with the installed GitHub banner, rasterized by the existing disposable helper and released on leaving the page.

Panels support a 24px minimum; compact paint scales text and icons without shrinking the regular settings forms. Wi-Fi uses a direct network list, scan and disconnect controls; advanced profile settings remain available. Configured PIN/pattern is selected directly by the lock wrapper.
