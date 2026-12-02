#!/bin/bash
set -euo pipefail
make -j2 all
make install
out="$(pwd)/build/layout"
mkdir -p "$out"
python3 tests/instrument-canvas.py src/canvas.c build/export-canvas.c
flags=(-D_GNU_SOURCE -Iinclude -Isrc -Itests -O2 '-DLOCALEDIR="/usr/share/locale"' '-DKAARNE_HELPER="/usr/libexec/kaarne/desktop"')
read -ra cflags <<< "$(pkg-config --cflags x11 xft fontconfig xext xtst xrender)"
read -ra libs <<< "$(pkg-config --libs x11 xft fontconfig xext xtst xrender)"
common=(build/export-canvas.c src/controls.c src/input.c tests/export-trace.c src/visual.c)
gcc "${flags[@]}" "${cflags[@]}" tests/export-shell.c src/catalog.c src/config.c src/battery.c src/settings-provider.c "${common[@]}" "${libs[@]}" -o build/export-shell
gcc "${flags[@]}" "${cflags[@]}" tests/export-lock.c "${common[@]}" "${libs[@]}" -lcrypt -o build/export-lock
gcc "${flags[@]}" "${cflags[@]}" tests/export-saver.c "${common[@]}" "${libs[@]}" -o build/export-saver
export LC_ALL=ru_RU.UTF-8
export XDG_CONFIG_HOME="$(mktemp -d)"
trap 'rm -rf "$XDG_CONFIG_HOME"' EXIT
for size in 758x1024 1024x758; do
  xvfb-run -a -s "-screen 0 ${size}x16 -extension Composite -nolisten tcp" bash -ec '
    build/export-shell "$1" "$2-shell"
    build/export-lock "$1" "$2-lock" "$1/$2-shell-backdrop.pgm"
    build/export-saver "$1" "$2-saver" "$1/$2-shell-backdrop.pgm"
  ' bash "$out" "$size"
done
revision=${GITHUB_SHA:-}
if [[ -z "$revision" ]]; then revision=$(git rev-parse HEAD); fi
[[ "$revision" =~ ^[0-9a-f]{40}$ ]]
python3 tests/export-drawio.py "$out" "$revision"
