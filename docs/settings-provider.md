# Native settings provider v1 (experimental)

This is a bounded, declarative extension to the existing Xlib/Xft settings
surface. No UI executable, Python, shell expression or plugin shared object
is loaded by Kaarne. The distribution's non-GUI adapter remains responsible
for operations and authorization. Existing built-in Linux settings are retained
during migration.

A platform's existing unprivileged discover command may return a
settings-manifest record with an absolute path, alongside version 1. The
session passes it as KAARNE_SETTINGS_MANIFEST. The shell parses once per start;
invalid descriptions fail closed without removing built-in settings. The
adapter is the existing KAARNE_PLATFORM. No root access is needed to parse
descriptions. Files are package-owned and not authoritative for permissions.

## Manifest

UTF-8, tab-separated, newline-terminated. Blank lines and # comments are
ignored. No escapes, commands or executable code. First record version<TAB>1.

* page <id> <group> <slot> <English label> <Russian label> <English confirmation> <Russian confirmation>
* field <id> choice|choices|switch|status|action|text|secret <English label> <Russian label>
* field <id> number <English label> <Russian label> <min> <max> <step>
* option <stable value> <English label> <Russian label> (following a choice)
* end

Groups 0–3 match the existing settings groups. Slot - inserts a new root row;
usb replaces the built-in USB entry; battery replaces the battery-protection
entry inside Power & Battery; other documented slots attach pages to existing menus. The confirmation fields may both be empty.
Identifiers are stable ASCII alphanumeric, underscore, dot or hyphen, at
most 63 bytes. Bounds: 48 pages, 98 controls per page, 1024 choices per control,
64 KiB manifest. Duplicate IDs and unknown records invalidate the manifest.

## Provider protocol

All arguments are passed without shell interpolation to the platform adapter:
settings-read PAGE; settings-write PAGE FIELD VALUE [FIELD VALUE ...];
settings-invoke PAGE FIELD. A write submits every writable field in declaration
order as a form. The adapter must validate page, names, count, value types,
authorization and cross-field constraints. Read and write operations are
asynchronous; writes are followed by a fresh authoritative read.

Read stdout consists of value<TAB>FIELD<TAB>VALUE records, one for each
non-action field; optional disabled<TAB>FIELD<TAB>OPTION records disallow
currently unavailable choices. A switch is 0 or 1; numbers are nonnegative
decimal integers; choices use stable identifiers. Status is display-only.
Exit 0 indicates success; nonzero indicates failure. No arbitrary executable
path or root authorization is derived from the manifest. A confirmation
is protection against accidents, not a permission check.

The renderer supports choice, searchable dynamic choice, integer input, switch, status, text, secret and action, with form-level confirmation. General nested sections and structured multi-stage transactions are not part of v1. The read model is bounded; no persistent daemon or polling.

Dynamic `choices` fields accept `option<TAB>FIELD<TAB>ID<TAB>LABEL` records before the corresponding value; IDs and labels are bounded non-control UTF-8 strings. `text` fields accept text values. At most one `secret` field per page is allowed; it has no read value and its write argument is a placeholder `-`, with the actual value delivered over stdin followed by a newline, never argv. The shell wipes secret fields after dispatch and on navigation. Builtin pages have their own unprivileged C backend, separate from the external provider.

The built-in manifest is shipped with Kaarne and is serviced by a native, short-lived C backend. It uses standard Linux/X11 interfaces and only delegates privileged operations to the selected platform when the operation is explicitly advertised. Existing preference files are retained.

Built-in sections use the same provider model, with the trusted builtin manifest installed under /usr/share/kaarne. Native pages use text/choice entry instead of the old Tk widgets. The headless C helper restores legacy XKB/DPI preferences at session startup; `kaarne-poweroff-frame` is a symlink to the C helper, retaining the PGM output contract.

The physical-button catalogue supports IDs 0–31 with optional press/release semantics. The native bindings screen creates its rows from the discovered catalogue and stores v2 bindings by ID, reading positional legacy files as a migration fallback.

The native Wi-Fi backend supports direct iwd and an already running NetworkManager through system D-Bus. NetworkManager supports scanning, disconnecting, connecting to saved profiles, and creating open or personal WPA-PSK/SAE profiles; enterprise authentication is not implemented. Credentials use stdin rather than process arguments.
