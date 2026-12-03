#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p experiments/out
${CC:-cc} -std=c11 -Os -Wall -Wextra -Wpedantic -Werror -ffunction-sections -fdata-sections -Iinclude $(pkg-config --cflags x11 xft fontconfig) experiments/form.c src/canvas.c src/controls.c src/input.c -Wl,--gc-sections $(pkg-config --libs x11 xft fontconfig) -o experiments/out/form
${STRIP:-strip} experiments/out/form
