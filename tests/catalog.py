import os
import pathlib
import subprocess
import sys
import tempfile
import struct
import zlib

helper = str(pathlib.Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    user, system = root / "user", root / "system"
    for base in (user, system):
        (base / "applications").mkdir(parents=True)
    def entry(base, filename, body):
        p = base / "applications" / filename
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("[Desktop Entry]\nType=Application\n" + body, encoding="utf-8")
    entry(system, "sample.desktop", "Name=System\nExec=/bin/true\n")
    entry(user, "sample.desktop", "Name=User override\nName[ru]=Пример\nExec=/bin/true\nIcon=sample\nCategories=Utility;\n")
    entry(system, "hidden.desktop", "Name=Hidden\nExec=/bin/true\n")
    entry(user, "hidden.desktop", "Name=Hidden\nExec=/bin/true\nHidden=true\n")
    entry(user, "no-display.desktop", "Name=Invisible\nExec=/bin/true\nNoDisplay=true\n")
    entry(user, "no-exec.desktop", "Name=Missing\nExec=/bin/true\nTryExec=/nonexistent/kaarne-test\n")
    entry(user, "other.desktop", "Name=Other\nExec=/bin/true\nOnlyShowIn=Other;\n")
    entry(user, "nested/item.desktop", "Name=Nested\nExec=/bin/true\n")
    icon = user / "icons" / "hicolor"
    (icon / "48x48/apps").mkdir(parents=True)
    (icon / "index.theme").write_text("[Icon Theme]\nName=Test\nDirectories=48x48/apps\n[48x48/apps]\nSize=48\nType=Fixed\n")
    # Use a standards-compliant, multiline XPM fixture.
    xpm = icon / "48x48/apps/sample.xpm"
    xpm.write_text('/* XPM */\nstatic char *sample[] = {\n"2 2 2 1",\n"a c #000000",\n"b c #ffffff",\n"ab",\n"ba"\n};\n')
    png = root / "absolute.png"
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", 2, 2, 8, 0, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(b"\x00\x00\xff\x00\xff\x00")) + chunk(b"IEND", b""))
    entry(user, "absolute.desktop", f"Name=Absolute\nExec=/bin/true\nIcon={png}\n")
    svg = icon / "48x48/apps/vector.svg"
    svg.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><rect width="24" height="48" fill="black"/></svg>')
    entry(user, "vector.desktop", "Name=Vector\nExec=/bin/true\nIcon=vector\n")
    env = dict(os.environ, XDG_DATA_HOME=str(user), XDG_DATA_DIRS=str(system),
               XDG_CURRENT_DESKTOP="Kaarne", KAARNE_ICON_THEME="hicolor", KAARNE_DEBUG_ICONS="1", LC_ALL="C.UTF-8")
    out = subprocess.check_output([helper, "catalog"], env=env, text=True)
    rows = {row.split("\t")[0]: row.split("\t")[1] for row in out.splitlines()}
    assert rows == {"sample.desktop": "User override", "nested-item.desktop": "Nested", "absolute.desktop": "Absolute", "vector.desktop": "Vector"}, rows
    pixels = subprocess.check_output([helper, "icons", "sample.desktop", "absolute.desktop", "vector.desktop", "missing.desktop"], env=env)
    assert len(pixels) == 4 * 2305
    assert [pixels[i*2305] for i in range(4)] == [1, 1, 1, 0], [pixels[i*2305] for i in range(4)]
    for i in range(3):
        image = pixels[i*2305+1:(i+1)*2305]
        composited = [((value & 15) * (value >> 4) + 15 * (15 - (value >> 4)) + 7) // 15 for value in image]
        assert min(composited) == 0 and max(composited) == 15
        assert any(value >> 4 == 15 for value in image)
    # Inheritance and locale keys must work independently of the default theme.
    child = user / "icons" / "child"
    child.mkdir()
    (child / "index.theme").write_text("[Icon Theme]\nName=Child\nDirectories=\nInherits=hicolor\n")
    inherited = subprocess.check_output([helper, "icons", "sample.desktop"], env=dict(env, KAARNE_ICON_THEME="child"))
    assert inherited == pixels[:2305]
    # UI semantic names use the same theme lookup, preferring symbolic assets.
    symbolic = icon / "48x48/apps/sample-symbolic.svg"
    symbolic.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><rect width="24" height="48" fill="black"/></svg>')
    named = subprocess.check_output([helper, "icons", "@sample", "@kaarne-test-nonexistent"], env=dict(env, KAARNE_ICON_THEME="child"))
    assert len(named) == 2 * 2305
    assert named[0] == 1 and named[2305] == 0
    coverage = [value >> 4 for value in named[1:2305]]
    assert min(coverage) == 0 and max(coverage) == 15
    assert sum(value == 15 for value in coverage) == 48 * 24
    bulbs = subprocess.check_output([helper,"icons","@kaarne-frontlight-on","@kaarne-frontlight-off"],env=env)
    assert len(bulbs)==2*2305 and bulbs[0]==bulbs[2305]==1
    assert bulbs[1:2305]!=bulbs[2306:]
    banner = subprocess.check_output([helper,"banner-gray","/usr/share/kaarne/banner.svg"],env=env)
    assert len(banner)==384*120 and min(banner)==0 and max(banner)==15
    localized = subprocess.check_output([helper, "catalog"], env=dict(env, LANGUAGE="ru", LC_ALL="C.UTF-8"), text=True)
    assert "sample.desktop\tПример\t" in localized, localized
    subprocess.run([helper, "launch", "sample.desktop"], env=env, check=True)
    assert subprocess.run([helper, "launch", "missing.desktop"], env=env).returncode != 0
    # Verify user-created entries and autostart precedence without a desktop.
    subprocess.run([helper, "shortcut", "kaarne-custom-test.desktop", "Custom", "/bin/true", "", "sample", "false"], env=env, check=True)
    assert (user / "applications/kaarne-custom-test.desktop").exists()
    assert subprocess.check_output([helper, "details", "kaarne-custom-test.desktop"], env=env, text=True).startswith("Custom\t/bin/true\t")
    user_config, system_config = root / "config", root / "etc"
    for p in (user_config, system_config):
        (p / "autostart").mkdir(parents=True)
    marker = root / "started"
    blocked = root / "blocked"
    (system_config / "autostart/run.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Start\nExec=/usr/bin/touch {marker}\nOnlyShowIn=Kaarne;\n")
    (system_config / "autostart/skip.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Skip\nExec=/usr/bin/touch {blocked}\n")
    (user_config / "autostart/skip.desktop").write_text("[Desktop Entry]\nType=Application\nName=Skip\nHidden=true\nExec=/bin/true\n")
    subprocess.run([helper, "autostart"], env=dict(env, XDG_CONFIG_HOME=str(user_config), XDG_CONFIG_DIRS=str(system_config)), check=True)
    import time
    for _ in range(100):
        if marker.exists():
            break
        time.sleep(.02)
    assert marker.exists() and not blocked.exists()
print("XDG discovery, localization, icon inheritance, shortcut and autostart: OK")
