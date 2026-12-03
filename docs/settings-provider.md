# Settings provider (v2)

Kaarne draws the entire interface. A **provider** is an unprivileged executable that describes pages and reads/writes state. A **root helper**, if needed, is a separate privileged executable that validates and performs a limited operation.

1. Install an executable and a package-owned UTF-8 TSV manifest.
2. Install /usr/share/kaarne/providers.d/vendor.conf (real tabs):

```tsv
version	1
manifest	/usr/share/vendor/settings.tsv
exec	/usr/libexec/vendor/settings-provider
```

Kaarne discovers descriptors in filename order at session start. Each page is bound to its own executable; a malformed or colliding module is rejected independently and reported on stderr. No global platform adapter is needed for settings. KAARNE_PROVIDER_DIR overrides the descriptor directory for development and tests. State is read only when a page opens; text buffers and dynamic choices are released when it closes. File browsing uses a cancellable headless worker, never a blocking directory scan in the UI.

## Manifest

Real tabs; every record ends with a newline. No shell code, escaping or arbitrary executable paths.

```tsv
version	2
section	vendor.device	0	-	display	video-display	Device	Устройство		
end
page	vendor.led	0	-	vendor.device	battery	Power LED	Индикатор питания		
field	mode	choice	Mode	Режим
option	off	Off	Выключен
option	on	On	Включён
end
```

Page/section columns: record, unique ID, group (0 connection/device, 1 interface, 2 input, 3 system), slot (`-` normally; `usb` replaces built-in USB), parent (`root`, `display`, `power`, `network`, `personalization`, `input` or an ID of a declared section), icon tag (Freedesktop symbolic name without @, suffix or extension), English label, Russian label, English/Russian confirmation (both empty for no confirmation). Sections contain no fields and only group children. All IDs/tags are ASCII letters, digits, dot, underscore, hyphen; max 63 bytes. Duplicate IDs/slots and cyclic/missing parents reject the manifest.

Field columns: `field ID TYPE EN RU`; for `number` or `slider` append minimum, maximum, step. Types: `choice` + following `option ID EN RU` records; `choices` (dynamic), `number`, `slider` (drag or arrow keys), `switch` (0/1), `text`, `file` (append comma-separated lowercase extensions, e.g. `ttf,otf`), `secret` (one per page), `status` (read-only), `action`.

For independent preferences, add `autosave` (one record, no arguments) after the fields. Changes are written when a choice, switch, stepper or slider is committed; text is written on Done/Enter, not per keystroke. Short lists are displayed directly on the form. The page's optional confirmation still precedes a write, and cancellation restores actual state. Keep staged multi-field operations on conventional pages unless each intermediate state is valid. For preferences that take effect after restarting the desktop, declare an action field and `restart-after ACTION_ID`. This hides that action from the form and offers Restart or Cancel only after a successful write and readback. Cancel keeps saved values. The provider executes the action through `settings-invoke`, never through an arbitrary shell command.

After all field/option records, optionally declare `visible-if FIELD SOURCE VALUE` or `enabled-if FIELD SOURCE VALUE` (real tabs). The source must be a switch (`0`/`1`) or choice in the same page. Conditions compare draft values; hidden rows do not reserve space. Hidden/disabled fields keep their draft values and are still sent on Apply; secret drafts are erased when unavailable. Backend validation remains authoritative.

A page may declare one `refresh-on FIELD` for a choice field. Selecting a different value causes a fresh read with that field ID and selected value appended to argv. The provider returns the entire page, including the chosen context as its actual value (or a safe fallback if it disappeared). Unapplied edits block context switching; no write happens merely by selecting a context.

## Calls

- `settings-read vendor.led` → stdout `value<TAB>mode<TAB>on`. If `refresh-on` is declared, a context read is `settings-read PAGE FIELD VALUE`. Return one value per non-action/non-secret field. Dynamic choices precede value: `option<TAB>FIELD<TAB>ID<TAB>LABEL`; optional `disabled<TAB>FIELD<TAB>ID`. Numeric controls may receive `range<TAB>FIELD<TAB>MIN<TAB>MAX<TAB>STEP` before their value, narrowing the declared range and increasing its step by an integer multiple.
- `settings-write vendor.led mode off` → apply all writable fields in declared order. Secret value is `-` in argv; actual secret is one line on stdin.
- `settings-invoke PAGE FIELD` → invoke an action field.

Exit 0 on success, 3 for partial application or an uncertain outcome, other nonzero on failure. Kaarne re-reads actual state after every write, including failed writes; a provider must not claim success after partial application. Signed numbers are supported within ±1,000,000. Validate every argument, cross-field constraint, permission and actual device state in the backend; never execute user-supplied commands. Confirmation is not authorization. Privileged operations must be explicitly allowlisted by the root helper. Bounds: 48 pages, 98 fields/page, 1024 options/field, 64 KiB manifest, 512 KiB read response.

Use the built-in symbolic icons in `data/icons/KaarneUI/scalable/actions/` or install additional correctly named symbolic icons in an icon theme. Use standard system APIs where available; no Python or graphical program is needed.

## Network backends

Saved Wi-Fi profiles use NetworkManager or iwd. Forget/autoconnect and explicit IPv4/DNS/MAC configuration are separate from connecting to a scanned access point. Configuration is exposed only if the OS supports the relevant operation (`nmcli` or a platform `wifi-profile` operation). Profile edits apply on reconnect; the helper must preserve unrelated settings and credentials. No credentials are returned by settings-read.

## Minimal provider

Install the manifest above as /usr/share/vendor/settings.tsv. A test provider without privileged operations:

```sh
#!/bin/sh
set -eu
state="${XDG_CONFIG_HOME:-$HOME/.config}/vendor/led"
case "$*" in
  'settings-read vendor.led')
    mode=off; if [ -f "$state" ]; then read -r mode < "$state"; fi
    printf 'value\tmode\t%s\n' "$mode" ;;
  'settings-write vendor.led mode on'|'settings-write vendor.led mode off')
    mkdir -p "${state%/*}"; printf '%s\n' "$4" > "$state" ;;
  *) exit 1 ;;
esac
```

This example stores a preference, not actual hardware state. For device operations use the actual hardware readback and a narrowly scoped authorized helper.

The optional `kaarne-file-picker DIRECTORY EXTENSIONS` standalone chooser draws with libkaarne-ui, returns the selected path on stdout, and exits nonzero on cancellation. It is not a resident process.
