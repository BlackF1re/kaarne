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

### Optional capability discovery

The adapter may implement `capabilities` (one identifier per line, successful exit).
Recognized identifiers: `suspend`, `light-level`, `light-switch`.
The shell probes asynchronously on opening settings, not in a resident service.
If a capability is absent, the corresponding new control is hidden.
`light-level PERCENT` changes the stored brightness, while `light-on` and
`light-off` change the power state independently. The standard adapter uses
logind and Linux backlight interfaces. Multiple backlight devices are not
selected implicitly. Older adapters retain their quick-setting operations.

On Debian, brightnessctl and rfkill are recommended command-line packages,
not resident services. An unsupported or unqualified suspend is not offered.
