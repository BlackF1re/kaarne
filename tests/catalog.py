import os
import pathlib
import subprocess
import sys
import tempfile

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
    (icon / "48x48/apps/sample.xpm").write_text('/* XPM */\nstatic char *x[]={"2 2 2 1","a c #000000","b c #ffffff","ab","ba"};\n')
    env = dict(os.environ, XDG_DATA_HOME=str(user), XDG_DATA_DIRS=str(system),
               XDG_CURRENT_DESKTOP="Kaarne", KAARNE_ICON_THEME="hicolor", LC_ALL="C.UTF-8")
    out = subprocess.check_output([helper, "catalog"], env=env, text=True)
    rows = {row.split("\t")[0]: row.split("\t")[1] for row in out.splitlines()}
    assert rows == {"sample.desktop": "User override", "nested-item.desktop": "Nested"}, rows
    pixels = subprocess.check_output([helper, "icons", "sample.desktop", "missing.desktop"], env=env)
    assert len(pixels) == 2 * 2305
    assert pixels[0] == 1 and pixels[2305] == 0
    assert min(pixels[1:2305]) == 0 and max(pixels[1:2305]) == 15
    subprocess.run([helper, "launch", "sample.desktop"], env=env, check=True)
    assert subprocess.run([helper, "launch", "missing.desktop"], env=env).returncode != 0
print("XDG discovery, override, visibility, themed icons and launch: OK")
