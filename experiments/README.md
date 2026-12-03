# Native control benchmark

Standalone native Kaarne UI form; no installation or hardware actions.
Run `sh experiments/build.sh` and `sh experiments/measure.sh`.
Measure Xvfb client/server PSS, idle CPU ticks and original RGB screenshot
achromaticity. ARMhf QEMU checks ABI, not physical panel performance.
Original native baseline: f4ffe104d7eed317054d7169aa41922cb012ccc8, run 47035113777.
This is a benchmark of the current UI library, not a separate desktop.
