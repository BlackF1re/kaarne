#!/usr/bin/env python3
"""Check fixed C settings page icons against the bundled symbolic SVGs."""
from pathlib import Path
import re
import sys
root = Path(__file__).resolve().parents[1]
icons = root / "data/icons/KaarneUI/scalable/actions"
for name in sys.argv[1:] or [str(root / "src/settings-pages.inc")]:
    page_icons = re.findall(r'\.icon="([^"]+)"', Path(name).read_text(encoding="utf-8"))
    assert page_icons, name
    for icon in page_icons:
        assert (icons / (icon + "-symbolic.svg")).is_file(), f"{name}: missing icon: {icon}"
print("Compiled settings icons: OK")
