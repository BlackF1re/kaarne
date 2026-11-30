# Integration

Run `kaarne` inside an X11 session with an EWMH window manager. Use `kaarne-session` for a standalone session.

| Shortcut | Action |
|---|---|
| Super+Home | Home |
| Super+F1 | Applications |
| Super+F2 | Windows |
| Super+F3 | Quick settings |
| Tab / Shift+Tab | Focus navigation |
| Enter | Activate |
| Left / Right | Page navigation |
| Escape | Back |

Use `kaarne --external-panels` with an existing panel.

## Platform commands

| Environment variable | Purpose |
|---|---|
| KAARNE_PLATFORM | Distribution adapter executable |
| KAARNE_WM | Window manager executable for the standalone session |
| KAARNE_SETTINGS_COMMAND | System settings executable |
| KAARNE_KEYBOARD_COMMAND | On-screen keyboard executable |
| KAARNE_REFRESH_COMMAND | Full display refresh executable |
| KAARNE_LOCK_COMMAND | Session locker executable |
| KAARNE_ICON_THEME | Icon theme override |

The platform adapter receives an operation and optional argument: `frontlight PERCENT`, `wifi-on`, `wifi-off`, `reboot`, `poweroff`. Commands execute as the session user. Exit status determines success. Provide system authorization through the distribution.

Locking uses `kaarne-lock` (XSecureLock) or KAARNE_LOCK_COMMAND. Open **Input and language → Screen lock** to enroll a PIN or pattern. The helper stores a salted yescrypt verifier and preferences in `lock.conf` (0600). Without enrollment, XSecureLock uses its default system authentication. Touch authentication is local to the session; it does not replace login or disk encryption.

Configuration: `$XDG_CONFIG_HOME/kaarne/desktop.conf` (default `~/.config/kaarne/desktop.conf`).

## Packaging

CI creates Debian 13 packages for seven architectures. Download the matching artifact and install with APT to resolve runtime dependencies.

## Hardware keys

Set `KAARNE_HARDWARE_KEYS=1` to reserve F9, F10 and F11 for applications, windows and quick settings. Map the device buttons through the existing input backend. Full refresh uses KAARNE_REFRESH_COMMAND.

The standalone session reads XDG autostart entries in user/system precedence order.

## Session visuals

Kaarne owns screen-lock presentation. The XSecureLock saver paints a filtered snapshot (checkerboard lightening and fixed-point 3×3 Gaussian, based on the GPL PB626 implementation) and an original sleeping-book symbol. Authentication draws on the same backdrop. No raw screen capture is saved; the filtered snapshot is private and temporary. The filter is decorative, not privacy protection: set KAARNE_LOCK_BACKGROUND=white for sensitive content. Use `kaarne-lock --cold` for a white-background authentication at startup, optionally via KAARNE_LOCK_ON_START=1. The touch authentication remains opt-in pending qualification. XSecureLock itself owns grabs and authentication.

Appearance → Power-off image stores a user-owned PNG. `kaarne-poweroff-frame WIDTH HEIGHT` writes a bounded PGM to stdout, with a white default. A platform may invoke it as the session user and transfer the final frame to its scanout device before poweroff; Kaarne never opens device nodes or calls a board-specific helper. Pillow/Tk are optional on-demand dependencies. No stock proprietary artwork is redistributed.

`kaarne-lock --request` starts one locker per display in a valid XDG_RUNTIME_DIR and waits for both the secure-grab notification and saver painting. `kaarne-lock --wake` requests authentication without unlocking. These are unprivileged session hooks. A platform must still wait for its own scanout acknowledgement before suspend.

The generic `kaarne-session-event` entry point accepts `startup`, `toggle`, `sleep`, `idle`, `wake`, and `final-frame WIDTH HEIGHT`. Enable the experimental session lock only in a test session using `KAARNE_SESSION_LOCK=1` or, after enrollment, a `touch-lock-enabled` marker in the Kaarne configuration directory. A separate `lock-on-start` marker selects cold-start locking. Unconfigured sleep does not force authentication on a session with no usable login credentials.
