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

The platform adapter receives an operation and optional argument: `frontlight PERCENT`, `light-level PERCENT`, `light-on`, `light-off`, `wifi-on`, `wifi-off`, `reboot`, `poweroff`. Independent light power uses the Linux backlight ABI; changing the level must not implicitly turn the light on. Adapters should preserve the configured level when the light is off. Commands execute as the session user. Exit status determines success. Provide system authorization through the distribution.

Locking uses `kaarne-lock` (XSecureLock) or KAARNE_LOCK_COMMAND. Open **Input and language → Screen lock** to enroll a PIN or pattern. The helper stores a salted yescrypt verifier and preferences in `lock.conf` (0600). Without enrollment, XSecureLock uses its default system authentication. Touch authentication is local to the session; it does not replace login or disk encryption.

Configuration: `$XDG_CONFIG_HOME/kaarne/desktop.conf` (default `~/.config/kaarne/desktop.conf`).

## Packaging

CI creates Debian 13 packages for seven architectures. Download the matching artifact and install with APT to resolve runtime dependencies.

## Hardware keys

Set `KAARNE_HARDWARE_KEYS=1` to reserve F9, F10 and F11 for applications, windows and quick settings. Map the device buttons through the existing input backend. Full refresh uses KAARNE_REFRESH_COMMAND.

The standalone session reads XDG autostart entries in user/system precedence order.

## Session idle policy

Kaarne uses the XSync IDLETIME counter and two alternating threshold alarms, without a polling loop or a resident power daemon. The initial idle-sleep timeout is disabled. Power & Battery configures an inactivity timeout (stored in the XDG user configuration). A blocked sleep is not retried until new activity. The default platform helper requests systemctl suspend with inhibitor checks; the adapter may enforce additional system restrictions. Set KAARNE_EXTERNAL_IDLE=1 in a session whose existing power manager still owns inactivity to prevent duplicate policies. The staged policy also supports blanking, optional temporary dimming and optional idle shutdown. AC/battery-specific thresholds and RTC continuation remain future work. The default helper checks logind CanSuspend when busctl is available, then requests suspend with inhibitor checks.

The default helper and shell select the lexically first usable backlight device; multiple-display selection is not yet exposed. KAARNE_SYSFS_ROOT is a read-only shell override for isolated tests; it does not change privileged command paths. The separate on/off switch is unavailable when the default backend cannot write bl_power. The existing platform adapter can provide authorized operations instead.

## Universal settings and optional extensions

Display settings reuse the same backlight controls as Quick settings. Network settings expose radio control and launch an installed network chooser on demand (KAARNE_NETWORK_COMMAND, iwgtk, or nm-connection-editor). No network daemon is bundled. KAARNE_TETHER_COMMAND is optional and device-neutral: executable receives exactly one argument, status/on/off, and returns exactly on, off, pending, or unknown followed by a newline with exit status zero. Nonzero means failure. No shell expansion is used. The adapter must enforce authorization, preserve other USB modes where possible, and report actual state rather than accepting a request as success. Pending is rechecked on the Network page at most once a second for up to 45 seconds after a request or opening the page. Afterwards the user can refresh explicitly. No periodic network helper runs when the page is closed. Native USB gadget configuration has no desktop-wide standard API, so the adapter is optional; Kaarne does not know gadget names or service units. KAARNE_SETTINGS_COMMAND is an optional board-settings app, not a duplicate general control centre. Renderer profile/waveform settings belong to an independent device utility exposed through a normal XDG desktop entry. No device-specific executable names are embedded in Kaarne.

## Session visuals

Kaarne owns screen-lock presentation. The XSecureLock saver paints a filtered snapshot (checkerboard lightening and fixed-point 3×3 Gaussian, based on the GPL PB626 implementation) and an original sleeping-book symbol. Authentication draws on the same backdrop. No raw screen capture is saved; the filtered snapshot is private and temporary. The filter is decorative, not privacy protection: set KAARNE_LOCK_BACKGROUND=white for sensitive content. Use `kaarne-lock --cold` for a white-background authentication at startup, optionally via KAARNE_LOCK_ON_START=1. The touch authentication remains opt-in pending qualification. XSecureLock itself owns grabs and authentication.

Appearance → Power-off image stores a user-owned PNG. `kaarne-poweroff-frame WIDTH HEIGHT` writes a bounded PGM to stdout, with a white default. A platform may invoke it as the session user and transfer the final frame to its scanout device before poweroff; Kaarne never opens device nodes or calls a board-specific helper. Pillow/Tk are optional on-demand dependencies. No stock proprietary artwork is redistributed.

`kaarne-lock --request` starts one locker per display in a valid XDG_RUNTIME_DIR and waits for both the secure-grab notification and saver painting. `kaarne-lock --wake` requests authentication without unlocking. These are unprivileged session hooks. A platform must still wait for its own scanout acknowledgement before suspend.

The generic `kaarne-session-event` entry point accepts `startup`, `toggle`, `sleep`, `idle`, `wake`, and `final-frame WIDTH HEIGHT`. Enable the experimental session lock only in a test session using `KAARNE_SESSION_LOCK=1` or, after enrollment, a `touch-lock-enabled` marker in the Kaarne configuration directory. A separate `lock-on-start` marker selects cold-start locking. Unconfigured sleep does not force authentication on a session with no usable login credentials.

## Sleep mode selection

The optional platform adapter may advertise `KAARNE_SLEEP_MODE_CONTROL=1`. Kaarne reads the kernel's `/sys/power/state` and `/sys/power/mem_sleep` and exposes only supported modes in Power & Battery. With no adapter capability the system default is used. An explicit preference is saved as `sleep_mode=0|1|2` (system default/s2idle/deep). For explicit selections the platform receives `suspend MODE` or `suspend-idle MODE`, with MODE exactly s2idle or deep. The adapter owns authorization and the atomic suspend transaction, including inhibitors and hardware restrictions. Unsupported saved selections never silently fall back. The preference applies to manual and automatic sleep initiated by Kaarne, not other clients or the legacy renderer's inactivity policy. The standard helper continues to request the system default without changing global kernel or systemd settings.

## Staged inactivity: temporary dimming

The optional `KAARNE_IDLE_LIGHT_CONTROL=1` capability extends the existing XSync inactivity policy with an independent dim stage. The adapter receives `light-dim REDUCTION_PERCENT` and `light-undim` (idempotent recovery). It must not change saved brightness/power preferences, must preserve the user's newer explicit changes, and must recover temporary overrides after an interrupted operation. The shell requests restore on input and at the next startup. Both stages use XSync alarms, no periodic inactivity timer or resident helper. Stale queued actions are checked against IDLETIME before dispatch. Dimming is disabled when its threshold is not strictly earlier than configured suspend. Both timeouts default to disabled. A platform selecting Kaarne as its idle owner must not run a competing renderer-side idle scheduler.

## Blank and power-off stages

The X11 blank stage uses an opaque white root-sized window, without an image allocation. It acquires both input grabs or does nothing if another client (e.g. the locker) owns a grab. A key or tap wakes on release; motion alone does not wake, avoiding accidental touch-through on E Ink. This is not authentication. If supported, the existing transient frontlight adapter dims by 100%, restoring on wake. Grabs are released before Kaarne requests sleep or power-off. Automatic power-off is only offered with the optional `KAARNE_IDLE_POWEROFF_CONTROL=1` capability, which requires `poweroff-idle` and a backend that checks system safety and inhibitors. All stages default to disabled; enabled stage times must increase. Overdue power-off takes priority over shallower actions. No RTC-based continuation across sleep is implemented yet. Do not advertise RTC continuation until it is qualified.

External system suspend or hardware-driven lock while the visual blank owns the X11 input grabs needs an explicit session lifecycle handoff on hardware. Do not enable the replacement policy by default until this is tested. The shell releases its own grabs before its own sleep/shutdown requests. RTC alarm wake capability must be established independently of successful manual deep-sleep wake.

## On-demand universal system settings

Kaarne ships kaarne-system-settings, a separate user-session Tk process (uses the already optional Python/Tk dependencies). CPU governor choices are the intersection of available Linux cpufreq policies. Time, NTP and hostname use timedatectl/hostnamectl; an opt-in KAARNE_SYSTEM_SETTINGS_CONTROL=1 platform adapter may authorize governor, timezone, ntp, set-time (one ISO local timestamp) and hostname operations. Removable media uses lsblk and an existing udisksctl if available; an optional KAARNE_STORAGE_COMMAND provides list (JSON array of path,label,size,mountpoints), mount PATH and unmount PATH. The backend must validate that the selected device is removable and authorized. No udisks or other daemon is installed by Kaarne. No new resident memory is required. The companion application still needs native design-system polish and localization.

## Wi-Fi management

The Kaarne Wi-Fi companion uses a short-lived GIO D-Bus client and credential agent for the existing iwd service, with station discovery, scan, connect and disconnect. No extra network daemon or Python D-Bus package is required. Passwords are sent through stdin, not process arguments, and only the pinned iwd service owner may request the selected network's credential. The UI does not retain passwords or configuration files; iwd owns network persistence. New enterprise and hidden-network provisioning are not yet supported; other backends can provide KAARNE_NETWORK_COMMAND. The network page and rfkill remain in the resident shell. The companion is not a full replacement for every network backend yet.

The session lifecycle hook now uses bounded X11 request/reply messages to release the visual blank's grabs before external lock or suspend, suspend inactivity dispatch during the transition, and restore state on resume. Without opt-in authentication the shell itself paints a visual-only sleep cover using the shared filter and sleeping-book artwork; with enrollment XSecureLock paints it. The DE acknowledges only after X11 has processed the frame. The display backend still owns physical scanout acknowledgement. No separate renderer-side sleep image is required.

Application DPI is a user-session preference in the Kaarne XDG configuration directory. The companion applies Xft.dpi via xrdb and restores it on session startup; it does not change display depth or E Ink profiles. An optional KAARNE_BATTERY_POLICY_CONTROL=1 provider exposes battery-status (two integers) and battery-settings WARNING CRITICAL. Kaarne validates and edits preferences; the OS always owns enforcement and rejects invalid thresholds. No battery supervisor is added to Kaarne.

The standalone kaarne-session owns launch and supervision of the WM, optional on-screen keyboard and shell. KAARNE_WM and KAARNE_KEYBOARD_DAEMON may name executable adapters; the distribution need only select and launch the session. The supervisor sleeps only on a client failure and backs off repeated failures. No polling of a healthy client is needed.

The optional KAARNE_POWER_KEY_CONTROL=1 capability receives validated physical power taps via kaarne-session-event power-tap 1|2. The DE selects single/double actions and timing using its own power-button.conf; the system adapter only executes authorized power operations. An off request is never deferred until an unrelated job completes. The sleep action uses the existing DE sleep mode. A blanked screen consumes the first tap. Other physical buttons use the normalized edge protocol below.

Physical-button support accepts normalized key edges on the root-window _LINUX_DESKTOP_BUTTON ClientMessage (index 0..3 = left/right/home/menu, edge 0..2 = release/press/repeat; -1 cancels pending gestures). Kaarne owns mappings and timers, saved in buttons.conf; changes apply next session. A foreign keyboard grab suppresses action dispatch. _LINUX_EINK_REQUEST requests a full refresh (1) or software pointer overlay (2, axis 1/2). The display provider owns only physical rendering. Pointer fallback is selected by KAARNE_POINTER_FALLBACK, not by the renderer. Keyboard focus policy is in the DE. No additional resident helper is required.

### Embedded reader integration

The window manager remains a replaceable X11 client. A distribution may select
its own WM through `KAARNE_WM`; Kaarne contains no board-specific implementation.
The standalone source revision is pinned by the image builder for reproducibility.
Touch authentication remains explicitly enabled by the user or qualified image
policy. An automated Xvfb test is not a substitute for physical lock, wake and
input-grab qualification.

### Reader UX preferences

Panels → Application tabs and Status labels configure optional tabs, edge, thickness, hold-to-close and battery/Wi-Fi metadata. Configuration keys `tabs`, `tabs_position` (0 bottom, 1 top, 2 left, 3 right), `tabs_height`, `tabs_hold`, `battery_label`, `wifi_label`. `position` accepts the same four edges. Physical bindings additionally accept `desktop-home` and `applications`, independent of the foreground client. Wi-Fi signal is shown only for a known dBm value; monitor mode is indicated when the Linux interface type reports radiotap. Internet connectivity is cached from NetworkManager's `nmcli networking connectivity` (no active check), or an optional executable `KAARNE_CONNECTIVITY_COMMAND` receiving the associated interface name and returning full, portal, limited, none or unknown on the first line, optionally followed by a signed signal strength in dBm. The external provider is sampled on association and at most every five minutes while connected; interaction cancels the pending check. Without a reliable provider the shell does not infer Internet reachability from association. iwd alone does not report captive portal status. Kaarne itself does not install a network probe or service; a distribution can supply a bounded, opt-out probe using its own policy.

An optional `KAARNE_TOUCH_POWER_STATE` readable file containing 0 or 1 and a platform `touch-toggle` command expose a hardware power switch, not XInput event suppression. Assign the action to a physical key gesture or the power key in System settings. It is not a default binding. Hardware autorepeat cannot toggle the state repeatedly. Re-enabling works even under a foreign keyboard grab without sending synthetic input or unlocking the session. Pending requests wait for existing platform jobs. A session with no provider does not advertise the action.

`status_visible=0` hides the status dock; old configuration defaults to visible. `kaarne-system-settings --bindings` opens only the capability-based physical and power-button pages, using the same code and files as System settings. The installed companion's failure is reported by the shell rather than silently swallowed. `python3-tk` is a package dependency because system settings is a first-class feature.

Companion windows identify themselves through stable ASCII `WM_CLASS` values (KaarneSystemSettings and KaarneKeyBindings), not the localized title or the PID of an inner Tk window. Integration tests independently verify direct installed launch and settings-menu launch and dump the actual X11 window tree on timeout.

When an installed settings companion exits and no other managed client has focus, Kaarne asks the WM to reactivate its desktop. It does not steal focus from a different application or bypass a foreign keyboard grab. Both companion close paths are regression-tested.

### UI v7 boundary

Kaarne UI does not identify the board. The USB page is offered only with the existing neutral tether provider; hardware gadget configuration remains external. Device-specific tools belong in the XDG application catalog (the old adapter contract remains available for compatibility). The public session name is Kaarne UI; executable names, configuration and XDG desktop identifiers remain compatible. Settings authorization and critical power policies remain with the OS. The named icon lookup uses the same helper and theme selection as application icons; no SVG engine is added to the resident shell.

The optional `KAARNE_ICON_THEME` environment override takes precedence over `$XDG_CONFIG_HOME/kaarne/icon-theme` and GTK's icon theme. Unresolved named UI icons fall back to the installed `KaarneUI` symbolic theme, then the native fallback. Assets are decoded only by the disposable helper.

The short-lived Wi-Fi helper supports `ssid IFACE` through the read-only NetworkManager and iwd D-Bus APIs. It does not activate a network daemon, scan, modify network state or read credentials. The shell only requests it when the Network section or shutter is visible; queries are bounded and preemptible by user input and hardware operations. Legacy WEXT identity is a best-effort fallback. No device-specific interface name is assumed.

The shared backdrop filter evaluates the same reflected checkerboard/3×3 integer kernel using cached horizontal rows and a palette; exact output is compared to the original scalar reference in tests/visual.c. X11 strips remain bounded; no renderer-specific code or new dependency.

Optional absolute executable paths `KAARNE_USB_SETTINGS_COMMAND`, `KAARNE_BATTERY_SETTINGS_COMMAND` and `KAARNE_APPLICATION_SETTINGS_COMMAND` expose distro-owned UIs in the relevant settings sections. No arguments or root execution are supplied by the shell. Existing tether/protection adapters remain transitional fallbacks until the distribution switches its session to the new apps. Package management is not simulated using desktop-entry deletion.

Application DPI preview changes only Xft.dpi and requires confirmation in 10 seconds. Cancellation restores the previous actual X resource (including an absent override) without touching unrelated resources. Custom UI fonts are imported from bounded local TTF/OTF files, validated by Fontconfig and stored per user. Native Xft clients load the selected file through Fontconfig; existing shell reloads its font on closing the settings window. Other already-running clients may need reopening. The About section uses the repository banner and `/etc/os-release`, not hard-coded distribution or hardware values. Storage reads all disks and partitions using lsblk, but mounts only validated removable devices via the installed authorized backend.
