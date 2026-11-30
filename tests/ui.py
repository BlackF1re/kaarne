import hashlib
import os
import pathlib
import re
import subprocess
import tempfile
import time

PREVIEWS = pathlib.Path("build/previews").resolve()
PREVIEWS.mkdir(parents=True, exist_ok=True)

def check_ui(size, display, language):
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        apps = root / "data/applications"
        apps.mkdir(parents=True)
        for name in ("Reader", "Terminal", "Files", "Notes", "Settings", "Calculator"):
            (apps / (name.lower() + ".desktop")).write_text(
                "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=/bin/true\nCategories=Utility;\n")
        power = root / "power/BAT0"
        power.mkdir(parents=True)
        (power / "type").write_text("Battery\n")
        (power / "capacity").write_text("87\n")
        (power / "status").write_text("Charging\n")
        env = dict(os.environ, DISPLAY=display, XDG_DATA_HOME=str(root / "data"),
                   KAARNE_POWER_SUPPLY_ROOT=str(power.parent), KAARNE_LOCK_COMMAND="/bin/true",
                   XDG_DATA_DIRS=str(root / "empty"), XDG_CONFIG_HOME=str(root / "config"),
                   LC_ALL=language)
        def run(*args):
            return subprocess.check_output(args, env=dict(env, LC_ALL="C.UTF-8"), text=True, stderr=subprocess.DEVNULL, timeout=10).strip()
        def wait(predicate, label):
            for _ in range(100):
                try:
                    if predicate():
                        return
                except subprocess.CalledProcessError:
                    pass
                time.sleep(.05)
            raise AssertionError(label)
        def geometry(wid):
            info = run("xwininfo", "-id", wid)
            return tuple(int(re.search(r"^\s*" + label + r":\s*(-?\d+)", info, re.M).group(1))
                         for label in ("Absolute upper-left X", "Absolute upper-left Y", "Width", "Height"))
        def capture(name):
            time.sleep(.15)
            subprocess.run(["import", "-window", "root", str(PREVIEWS / (size + "-" + name + ".png"))],
                           env=env, check=True, timeout=15)
        def signature(name, crop):
            pixels = subprocess.check_output(["convert", str(PREVIEWS / (size + "-" + name + ".png")),
                       "-crop", crop, "+repage", "-depth", "8", "rgb:-"], env=env, timeout=10)
            assert pixels, "Empty image crop"
            return hashlib.sha256(pixels).hexdigest()
        def visible(name):
            return bool(run("xdotool", "search", "--onlyvisible", "--name", "^" + name + "$"))
        def active(wid):
            return run("xdotool", "getactivewindow") == wid
        def key(k):
            run("xdotool", "key", "--clearmodifiers", k)
            time.sleep(.2)
        x = subprocess.Popen(["Xvfb", display, "-screen", "0", size + "x16", "-nolisten", "tcp"])
        children = [x]
        try:
            wait(lambda: run("xdpyinfo"), "Xvfb")
            wm_env = dict(env, XDG_DATA_DIRS="/usr/local/share:/usr/share", LC_ALL="C.UTF-8")
            rc = root / "openbox.xml"
            rc.write_text('<openbox_config xmlns="http://openbox.org/3.4/rc"><focus><focusNew>yes</focusNew><followMouse>no</followMouse></focus><keyboard></keyboard></openbox_config>')
            wm = subprocess.Popen(["openbox", "--config-file", str(rc)], env=wm_env)
            children.append(wm)
            wait(lambda: "(WINDOW)" in run("xprop", "-root", "_NET_SUPPORTING_WM_CHECK"), "EWMH window manager")
            shell = subprocess.Popen(["kaarne"], env=env)
            children.append(shell)
            wait(lambda: visible("Kaarne"), "Shell window")
            wid = run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne$").splitlines()[0]
            assert "_NET_WM_WINDOW_TYPE_NORMAL" in run("xprop", "-id", wid, "_NET_WM_WINDOW_TYPE")
            run("xdotool", "windowactivate", "--sync", wid)
            wait(lambda: active(wid), "Shell focus")
            config = root / "config/kaarne/desktop.conf"
            wait(lambda: config.exists() and config.read_text().count("slot=") == 6, "Catalog ready")
            width, height = map(int, size.split("x"))
            status = run("xdotool", "search", "--name", "^Kaarne Status$").splitlines()[0]
            nav = run("xdotool", "search", "--name", "^Kaarne Navigation$").splitlines()[0]
            def placed():
                return (geometry(status) == (0, 0, width, 64)
                        and geometry(nav) == (0, height-72, width, 72)
                        and geometry(wid) == (0, 64, width, height-136))
            wait(placed, "Initial panel and workspace geometry")
            print("Initial geometry:", geometry(status), geometry(wid), geometry(nav))
            capture("home")
            # Changing the system state, not the percentage alone, selects FULL.
            (power / "capacity").write_text("100\n")
            (power / "status").write_text("Full\n")
            key("Super+F3")
            wait(lambda: visible("Kaarne Quick Settings"), "Quick settings open")
            key("Escape")
            battery_crop = "74x62+%d+0" % (width-98)
            before = signature("home", battery_crop)
            def battery_updated():
                capture("battery-full")
                return signature("battery-full", battery_crop) != before
            # Test actual displayed pixels. The mock sysfs emits no uevent,
            # so allow the production 15-second fallback deadline.
            deadline = time.monotonic()+20
            while not battery_updated():
                assert time.monotonic()<deadline, "Battery change not painted"
                time.sleep(.5)
            key("Super+F3")
            wait(lambda: visible("Kaarne Quick Settings"), "Quick settings open again")
            key("Shift+Tab")
            key("Return")
            wait(lambda: active(wid), "Power view focus")
            x0, y0, w0, h0 = geometry(wid)
            capture("power")
            run("xdotool", "mousemove", str(x0+w0//2), str(y0+216), "click", "1")
            wait(lambda: visible("Kaarne Dialog"), "Modal shown")
            dialog = run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Dialog$").splitlines()[0]
            assert geometry(dialog) == (0, 0, width, height)
            capture("modal")
            key("Super+F1")
            assert visible("Kaarne Dialog"), "Modal blocks navigation"
            key("Tab")
            capture("modal-focus")
            key("Escape")
            wait(lambda: subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "^Kaarne Dialog$"], env=env, stdout=subprocess.DEVNULL).returncode != 0, "Modal dismissed")
            capture("modal-restored")
            nav_crop = "%dx72+0+%d" % (width, height-72)
            assert signature("power", nav_crop) != signature("modal", nav_crop), "Backdrop includes navigation panel"
            assert signature("modal", nav_crop) == signature("modal-focus", nav_crop), "Focus must not re-filter backdrop"
            assert signature("power", nav_crop) == signature("modal-restored", nav_crop), "Backdrop released on close"
            key("Super+F1")
            capture("applications")
            key("Tab")
            key("Return")
            capture("search-keyboard")
            key("Escape")
            key("Menu")
            capture("settings")
            key("Super+F3")
            wait(lambda: visible("Kaarne Quick Settings"), "Quick settings open")
            capture("quick-settings")
            key("Escape")
            wait(lambda: not subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "^Kaarne Quick Settings$"], env=env, stdout=subprocess.DEVNULL).returncode == 0, "Quick settings closed")
            terminal = subprocess.Popen(["xterm", "-title", "Kaarne Test Window"], env=env)
            children.append(terminal)
            wait(lambda: visible("Kaarne Test Window"), "External application")
            app = run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Test Window$").splitlines()[0]
            run("xdotool", "windowactivate", "--sync", app)
            wait(lambda: active(app), "Application focus")
            run("wmctrl", "-ir", hex(int(app)), "-b", "add,fullscreen")
            wait(lambda: "_NET_WM_STATE_FULLSCREEN" in run("xprop", "-id", app, "_NET_WM_STATE"), "Fullscreen property")
            nav = run("xdotool", "search", "--name", "^Kaarne Navigation$").splitlines()[0]
            wait(lambda: "IsUnMapped" in run("xwininfo", "-id", nav), "Fullscreen navigation hidden")
            capture("fullscreen")
            key("Super+F2")
            wait(lambda: active(wid), "Global window switcher")
            wait(lambda: "IsViewable" in run("xwininfo", "-id", nav), "Navigation restored")
            wait(placed, "Restored panel and workspace geometry")
            capture("windows")
            assert shell.poll() is None
            print("EWMH, fullscreen, quick settings and screenshots:", size, language)
        finally:
            for p in reversed(children):
                if p.poll() is None:
                    p.terminate()
                    try:
                        p.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        p.kill()
                        p.wait()

check_ui("758x1024", ":92", "C.UTF-8")
check_ui("1024x758", ":93", "ru_RU.UTF-8")
