"""Fail on chromatic pixels or a blank capture."""
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
assert len(data) == 758 * 1024 * 3, "Unexpected capture dimensions"
bad = [(r, g, b) for r, g, b in zip(data[0::3], data[1::3], data[2::3]) if r != g or g != b]
assert not bad, f"Chromatic pixels in UI: {len(bad)}, examples: {bad[:8]}"
assert min(data) < 32 and max(data) > 223, "Missing black/white contrast"
print("Achromatic screenshot: OK")
