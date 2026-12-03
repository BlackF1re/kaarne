# Kaarne controls experiment

An isolated C/X11 form, not a replacement desktop. It exercises a dropdown,
a live slider, a checkbox/switch, Cyrillic text, an editable field, conditional
availability and an Apply button. All values are local mock data: no real
hardware commands run. Dimensions: 758x1024, strictly achromatic (R=G=B, including focus and disabled controls), no GPU.

Run `sh experiments/build.sh` and `sh experiments/measure.sh`. Dependencies
are development tools only; nothing is installed into the Kaarne package.
The benchmark uses a fresh Xvfb process and reports incremental X-server PSS,
client PSS, binary size and idle CPU ticks over five seconds. Compare results
under the same X server, font, depth, compiler and hardware. For final adoption,
repeat on the PocketBook and measure real input-to-panel latency and damage,
including the rest of the shell. A standalone test is not the 6 MiB shell budget.

Do not merge this branch until the integration cost and actual damage pattern
have been measured. The upstream renderer is intentionally used as supplied,
so its limitations are part of the result.

Backend: libkaarne-ui (native baseline).

CI checks the original RGB screenshot and publishes only the executable, metrics and PNG previews. A separate armhf job builds under QEMU; it is not a physical-device performance measurement.
