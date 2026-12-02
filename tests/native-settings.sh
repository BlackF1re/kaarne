#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
export XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data"
mkdir -p "$XDG_CONFIG_HOME/kaarne" "$XDG_DATA_HOME/icons/Fixture"
printf '[Icon Theme]\nName=Fixture\nDirectories=\n' >"$XDG_DATA_HOME/icons/Fixture/index.theme"
backend=/usr/libexec/kaarne/settings-backend
for removed in kaarne-system-settings kaarne-wifi-settings kaarne-poweroff-picker; do
    if command -v "$removed" >/dev/null; then exit 1; fi
done
test ! -e /usr/libexec/kaarne/tk-theme.py
if dpkg-query -W -f='${Depends} ${Recommends}' kaarne | grep -Eqi 'python|(^|[, ])tk([, ]|$)|pillow'; then exit 1; fi
if dpkg -L kaarne | grep -Eq '\.py$|/tk-theme|/system-settings$|/wifi-settings$|/poweroff-picker
"$backend" settings-read kaarne.about | grep -q '^value[[:space:]]kernel'
"$backend" settings-read kaarne.icons | grep -q '^option[[:space:]]theme[[:space:]]Fixture'
"$backend" settings-write kaarne.icons theme Fixture
test "$(cat "$XDG_CONFIG_HOME/kaarne/icon-theme")" = Fixture
if "$backend" settings-write kaarne.icons theme ../invalid; then exit 1; fi
"$backend" settings-read kaarne.keyboard | grep -q '^value[[:space:]]hold'
"$backend" settings-write kaarne.dpi dpi 120
xrdb -query | grep -Eq '^Xft.dpi:[[:space:]]+120$'
"$backend" settings-write kaarne.dpi dpi auto
if xrdb -query | grep -q '^Xft.dpi:'; then exit 1; fi
kaarne-poweroff-frame 16 16 >"$tmp/frame"
test "$(wc -c <"$tmp/frame")" -eq 269
echo 'Native C settings backend and poweroff frame: OK'
; then exit 1; fi
"$backend" settings-read kaarne.about | grep -q '^value[[:space:]]kernel'
"$backend" settings-read kaarne.icons | grep -q '^option[[:space:]]theme[[:space:]]Fixture'
"$backend" settings-write kaarne.icons theme Fixture
test "$(cat "$XDG_CONFIG_HOME/kaarne/icon-theme")" = Fixture
if "$backend" settings-write kaarne.icons theme ../invalid; then exit 1; fi
"$backend" settings-read kaarne.keyboard | grep -q '^value[[:space:]]hold'
"$backend" settings-write kaarne.dpi dpi 120
xrdb -query | grep -Eq '^Xft.dpi:[[:space:]]+120$'
"$backend" settings-write kaarne.dpi dpi auto
if xrdb -query | grep -q '^Xft.dpi:'; then exit 1; fi
kaarne-poweroff-frame 16 16 >"$tmp/frame"
test "$(wc -c <"$tmp/frame")" -eq 269
echo 'Native C settings backend and poweroff frame: OK'
