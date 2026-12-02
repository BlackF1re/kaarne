"""Expected locations in the grouped settings menu, for synthetic capability fixtures."""
def settings_location(groups, width, height, name):
    cols = 2 if width >= 920 else 1
    cw = (width - 48 - (cols - 1) * 8) // cols
    available = max(0, height - 88 - 76)
    page = dy = 0
    for group in groups:
        i = 0
        while i < len(group):
            if dy + 104 > available and dy:
                page += 1
                dy = 0
            dy += 32
            while True:
                for j in range(min(cols, len(group) - i)):
                    if group[i] == name:
                        return page, 24 + j * (cw + 8) + cw // 2, 88 + dy + 32
                    i += 1
                dy += 72
                if not (i < len(group) and dy + 72 <= available):
                    break
            if i < len(group):
                page += 1
                dy = 0
            else:
                dy += 8
    raise AssertionError("Missing expected settings section: " + name)
