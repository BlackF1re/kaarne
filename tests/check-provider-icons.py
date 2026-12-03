#!/usr/bin/env python3
"""Verify every shipped manifest menu icon resolves to a bundled symbolic SVG."""
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[1]
icons = root / "data/icons/KaarneUI/scalable/actions"
for name in sys.argv[1:] or [str(root / "data/builtin-settings.tsv")]:
    for n, line in enumerate(Path(name).read_text(encoding="utf-8").splitlines(), 1):
        row = line.split("\t")
        if row[0] in ("page", "section"):
            assert len(row) == 10 and (icons / (row[5] + "-symbolic.svg")).is_file(), f"{name}:{n}: missing icon: {row[5]}"
print("Provider icons: OK")
