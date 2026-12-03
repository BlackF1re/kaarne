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
if dpkg -L kaarne | grep -Eq '\.py$|/tk-theme|/system-settings$|/wifi-settings$|/poweroff-picker$'; then exit 1; fi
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
touch "$tmp/font.ttf" "$tmp/ignored.txt"
"$backend" --list-files "$tmp" ttf >"$tmp/files"
grep -Fq 'font.ttf' "$tmp/files"
! grep -Fq 'ignored.txt' "$tmp/files"
"$backend" settings-read kaarne.profiles | grep -q '^value[[:space:]]profile'
if "$backend" settings-write kaarne.profiles profile none operation configure method manual address invalid gateway 1.2.3.4 dns '' mac default; then exit 1; fi
cat >"$tmp/platform" <<'EOF'
#!/bin/sh
exit 3
EOF
chmod +x "$tmp/platform"
status=0
KAARNE_PLATFORM="$tmp/platform" KAARNE_PLATFORM_OPERATIONS=hostname "$backend" settings-write kaarne.identity hostname fixture || status=$?
test "$status" = 3
test -x /usr/bin/kaarne-file-picker
"$backend" settings-read kaarne.profiles profile none | grep -q "^value[[:space:]]profile[[:space:]]none"
if kaarne-file-picker relative pdf; then exit 1; fi
mkdir "$tmp/books"
touch "$tmp/books/book.pdf"
timeout 15 kaarne-file-picker "$tmp/books" pdf >"$tmp/picked" & picker=$!
win=$(timeout 10 xdotool search --sync --onlyvisible --name '^Kaarne file picker$' | head -1)
xdotool windowfocus "$win" key Down Down Return
wait "$picker"
test "$(cat "$tmp/picked")" = "$tmp/books/book.pdf"
echo 'Native C settings backend and poweroff frame: OK'
