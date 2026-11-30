# Design system

Based on the v4 design boards and v0.2 shell requirements.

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

Roboto preferred; DejaVu Sans fallback via Fontconfig. Grayscale antialiasing. Fixed-width numeric alignment and complex text shaping need further verification.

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

The full design is not yet hardware-qualified. Dark and strict monochrome themes are future work; dark mode is not an E-Ink power-saving guarantee.
