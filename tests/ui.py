import hashlib
import os
import pathlib
import re
import subprocess
import tempfile
import time
from settings_geometry import settings_location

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
        fake = root / "sys/class/backlight/test"
        fake.mkdir(parents=True)
        (fake / "max_brightness").write_text("100\n")
        (fake / "brightness").write_text("37\n")
        (fake / "bl_power").write_text("4\n")
        sleep = root / "sys/power"
        sleep.mkdir()
        (sleep / "state").write_text("freeze mem\n")
        (sleep / "mem_sleep").write_text("[s2idle] deep\n")
        power = root / "sys/class/power_supply/BAT0"
        power.mkdir(parents=True)
        (power / "type").write_text("Battery\n")
        (power / "capacity").write_text("87\n")
        (power / "status").write_text("Charging\n")
        log = root / "platform.log"
        helper = root / "platform"
        helper.write_text("#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$KAARNE_TEST_LOG\"\nsleep 1\n"
                          "case \"$1\" in light-on) echo 0 > \"$KAARNE_SYSFS_ROOT/class/backlight/test/bl_power\";; "
                          "light-off) echo 4 > \"$KAARNE_SYSFS_ROOT/class/backlight/test/bl_power\";; "
                          "light-level) echo \"$2\" > \"$KAARNE_SYSFS_ROOT/class/backlight/test/brightness\";; esac\n")
        helper.chmod(0o755)
        tether = root / "tether"
        tether_log = root / "tether.log"
        tether_state = root / "tether.state"
        tether_state.write_text("off\n")
        tether.write_text("#!/bin/sh\nset -eu\nprintf '%s\\n' \"$1\" >> \"$KAARNE_TETHER_LOG\"\n"
                          "case \"$1\" in status) cat \"$KAARNE_TETHER_STATE\";; "
                          "on|off) echo \"$1\" > \"$KAARNE_TETHER_STATE\"; echo pending;; *) exit 2;; esac\n")
        tether.chmod(0o755)
        runtime = root / "runtime"
        runtime.mkdir(mode=0o700)
        env = dict(os.environ, DISPLAY=display, HOME=tmp, XDG_RUNTIME_DIR=str(runtime),
                   XDG_DATA_HOME=str(root / "data"), XDG_CACHE_HOME=str(root / "cache"),
                   KAARNE_TETHER_COMMAND=str(tether), KAARNE_TETHER_LOG=str(tether_log), KAARNE_TETHER_STATE=str(tether_state),
                   KAARNE_SYSFS_ROOT=str(root / "sys"), KAARNE_PLATFORM=str(helper), KAARNE_TEST_LOG=str(log), KAARNE_SLEEP_MODE_CONTROL="1", KAARNE_IDLE_LIGHT_CONTROL="1",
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
            try:return bool(run("xdotool", "search", "--onlyvisible", "--name", "^" + name + "$"))
            except subprocess.CalledProcessError:return False
        def active(wid):
            return run("xdotool", "getactivewindow") == wid
        def key(k):
            run("xdotool", "key", "--clearmodifiers", k)
            time.sleep(.2)
        x = subprocess.Popen(["Xvfb","-noreset", display, "-screen", "0", size + "x16", "-nolisten", "tcp"])
        children = [x]
        try:
            wait(lambda: run("xdpyinfo"), "Xvfb")
            wm_env = dict(env, XDG_DATA_DIRS="/usr/local/share:/usr/share", LC_ALL="C.UTF-8")
            rc = root / "openbox.xml"
            rc.write_text('<openbox_config xmlns="http://openbox.org/3.4/rc"><focus><focusNew>yes</focusNew><followMouse>no</followMouse></focus><keyboard></keyboard></openbox_config>')
            wm = subprocess.Popen(["openbox", "--config-file", str(rc)], env=wm_env)
            children.append(wm)
            def wm_ready():
                if wm.poll() is not None:
                    raise RuntimeError(f"Openbox exited during startup on {display}: {wm.returncode}")
                return "(WINDOW)" in run("xprop", "-root", "_NET_SUPPORTING_WM_CHECK")
            wait(wm_ready, "EWMH window manager")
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
            assert visible("Kaarne Quick Backdrop"), "Missing backdrop"
            # A tap in the blurred area closes only the shutter, not the
            # underlying settings row. Both the backdrop and panel disappear.
            outside_y=height-100
            run("xdotool","mousemove",str(width//2),str(outside_y),"click","1")
            wait(lambda:not visible("Kaarne Quick Settings"),"Outside tap closes shutter")
            assert not visible("Kaarne Quick Backdrop"),"Backdrop was retained"
            capture("settings-after-outside-tap")
            key("Super+F3")
            wait(lambda:visible("Kaarne Quick Settings"),"Reopen shutter")
            capture("quick-settings")
            wait(lambda: log.exists() and log.read_text().splitlines()==["light-undim"], "Transient light recovery")
            log.unlink()
            quick = run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Quick Settings$").splitlines()[0]
            qx, qy, qw, qh = geometry(quick)
            qcell=(qw-48)//4
            light_x=qx+24+qcell//2;power_x=qx+24+2*qcell+qcell//2
            assert qy==64, "Shutter must attach to status bar"
            # The same disabled target must reject repeated pointer and keyboard activation.
            run("xdotool", "mousemove", str(light_x), str(qy + 52), "click", "1")
            wait(log.exists, "Independent light power command")
            time.sleep(.15)
            run("xdotool", "mousemove", str(light_x), str(qy + 52), "click", "1")
            key("Return")
            wait(lambda: (fake / "bl_power").read_text().strip() == "0", "Light enabled")
            assert log.read_text().splitlines() == ["light-on"], log.read_text()
            assert (fake / "brightness").read_text().strip() == "37"
            time.sleep(.4)
            # Both the handle and hardware follow pointer motion before release,
            # even outside the track.
            capture("light-drag-before")
            bulb_crop=f"56x60+{width-162}+0"
            off_pixels=subprocess.check_output(["convert",str(PREVIEWS/(size+"-quick-settings.png")),"-crop",bulb_crop,"+repage","-depth","8","gray:-"],env=env)
            assert off_pixels and all(value==255 for value in off_pixels), "Off frontlight must not paint a status icon"
            assert signature("quick-settings",bulb_crop)!=signature("light-drag-before",bulb_crop),"Frontlight icon did not follow power state"
            track_x=qx+24;track_w=qw-48;track_y=qy+200
            center=track_x+16+round((track_w-33)*.37)
            run("xdotool","mousemove",str(center+5),str(track_y),"mousedown","1")
            run("xdotool","mousemove",str(track_x+track_w+12),str(track_y+90))
            capture("light-drag-preview")
            crop=f"{track_w}x64+{track_x}+{track_y-32}"
            assert signature("light-drag-before",crop)!=signature("light-drag-preview",crop),"Handle did not follow motion"
            wait(lambda:(fake/"brightness").read_text().strip()=="100","Hardware brightness follows held slider")
            assert log.read_text().splitlines()==["light-on","light-level 100"],log.read_text()
            run("xdotool","mouseup","1")
            time.sleep(.4)
            assert (fake/"brightness").read_text().strip()=="100"
            assert log.read_text().splitlines()==["light-on","light-level 100"],log.read_text()
            time.sleep(.4)
            # A hold opens Display without dispatching the short light toggle.
            run("xdotool","mousemove",str(light_x),str(qy+52),"mousedown","1")
            wait(lambda:not visible("Kaarne Quick Settings"),"Hold opens Display before release")
            run("xdotool","mouseup","1")
            time.sleep(.3)
            assert log.read_text().splitlines()==["light-on","light-level 100"]
            assert not subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne Quick Settings$"],env=env,stdout=subprocess.DEVNULL).returncode==0
            key("Escape")
            wait(lambda: not subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "^Kaarne Quick Settings$"], env=env, stdout=subprocess.DEVNULL).returncode == 0, "Quick settings closed")
            key("Super+F3")
            wait(lambda: visible("Kaarne Quick Settings"), "Quick settings open for power")
            run("xdotool","mousemove",str(power_x),str(qy+52),"click","1")
            wait(lambda: active(wid), "Power view focus")
            x0, y0, w0, h0 = geometry(wid)
            capture("power")
            run("xdotool", "mousemove", str(x0+w0//2), str(y0+304), "click", "1")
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
            wait(lambda: active(wid), "Power view restored")
            # A board-neutral optional USB provider owns the tether operation.
            groups=[["power","display","usb"],["appearance","lock","home","panels"],["input"]]
            def open_settings(name):
                key("Menu")
                key("Page_Up");key("Page_Up")
                x,y,w,h=geometry(wid)
                page,cx,cy=settings_location(groups,w,h,name)
                for _ in range(page):key("Page_Down")
                run("xdotool","mousemove",str(x+cx),str(y+cy),"click","1")
            x0,y0,w0,h0=geometry(wid)
            open_settings("usb")
            wait(lambda: tether_log.exists() and "status" in tether_log.read_text(), "Tether capability query")
            time.sleep(.3)
            capture("usb-settings")
            # No Wi-Fi sysfs fixture is provided, so the USB switch follows
            # the heading and two text rows at y=176.
            run("xdotool", "mousemove", str(x0+w0-60), str(y0+200), "click", "1")
            wait(lambda: tether_state.read_text().strip()=="on", "Tether requested")
            wait(lambda: tether_log.read_text().splitlines().count("status")>=2, "Confirmed tether recheck")
            capture("usb-tether-on")
            open_settings("power")
            # The compact battery header is 72px; the first row follows it.
            run("xdotool","mousemove",str(x0+w0//2),str(y0+192),"click","1")
            time.sleep(.2)
            capture("sleep-settings-before")
            mode_width=(w0-64)//3
            run("xdotool", "mousemove", str(x0+24+2*(mode_width+8)+mode_width//2),
                str(y0+168), "click", "1")
            try:
                wait(lambda: "sleep_mode=2\n" in config.read_text(), "Deep sleep preference")
            except AssertionError:
                capture("sleep-settings-failed")
                print(config.read_text(), flush=True)
                raise
            capture("sleep-settings")
            run("xdotool", "mousemove", str(x0+w0//2), str(y0+248), "click", "1")
            time.sleep(.3)
            # Select the 2-minute dim stage on the three-column page.
            run("xdotool", "mousemove", str(x0+24+2*(mode_width+8)+mode_width//2),
                str(y0+120), "click", "1")
            wait(lambda: "idle_dim_minutes=2\n" in config.read_text(), "Dim timeout preference")
            # Four reduction buttons; select 75%.
            pct_width=(w0-72)//4
            run("xdotool", "mousemove", str(x0+24+2*(pct_width+8)+pct_width//2),
                str(y0+392), "click", "1")
            wait(lambda: "idle_dim_percent=75\n" in config.read_text(), "Dim reduction preference")
            capture("dim-settings")
            key("Super+F3")
            wait(lambda: visible("Kaarne Quick Settings"), "Quick power")
            run("xdotool","mousemove",str(power_x),str(qy+52),"click","1")
            wait(lambda: active(wid), "Power view focus")
            run("xdotool", "mousemove", str(x0+w0//2), str(y0+216), "click", "1")
            wait(lambda: "suspend deep" in log.read_text().splitlines(), "Selected mode dispatched")
            time.sleep(1.2)
            key("Escape")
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
            # Restore the settings view and exercise the native font slider.
            x0,y0,w0,h0=geometry(wid)
            open_settings("appearance")
            time.sleep(.2)
            fx=x0+96;fw=w0-192;fy=y0+388
            capture("font-drag-before")
            run("xdotool","mousemove",str(fx+16+round((fw-33)*15/35)),str(fy),"mousedown","1")
            run("xdotool","mousemove",str(fx+fw+8),str(fy))
            capture("font-drag-preview")
            assert signature("font-drag-before",f"{fw}x64+{fx}+{fy-32}")!=signature("font-drag-preview",f"{fw}x64+{fx}+{fy-32}")
            assert "font=100\n" in config.read_text()
            run("xdotool","mouseup","1")
            wait(lambda:"font=120\n" in config.read_text(),"Font committed at release")
            # Status preferences are reachable in both screen orientations.
            open_settings("panels")
            run("xdotool","mousemove",str(x0+w0//2),str(y0+192),"click","1")
            time.sleep(.2)
            capture("status-preferences")
            run("xdotool","mousemove",str(x0+80),str(y0+264),"click","1")
            wait(lambda:"status_mask=30\n" in config.read_text(),"Clock visibility preference")
            run("xdotool","mousemove",str(x0+80),str(y0+264),"click","1")
            wait(lambda:"status_mask=31\n" in config.read_text(),"Clock visibility restored")
            open_settings("display")
            time.sleep(.2)
            # Ordinary Display settings use the same capture/release control.
            dx=x0+168;dw=w0-264;dy=y0+164
            before=log.read_text().splitlines()
            capture("display-drag-before")
            run("xdotool","mousemove",str(dx+dw-17),str(dy),"mousedown","1")
            run("xdotool","mousemove",str(dx-10),str(dy))
            capture("display-drag-preview")
            assert signature("display-drag-before",f"{dw}x64+{dx}+{dy-32}")!=signature("display-drag-preview",f"{dw}x64+{dx}+{dy-32}")
            wait(lambda:(fake/"brightness").read_text().strip()=="1","Display brightness follows held slider")
            assert log.read_text().splitlines()==before+["light-level 1"],log.read_text()
            run("xdotool","mouseup","1")
            time.sleep(.4)
            assert log.read_text().splitlines()==before+["light-level 1"],log.read_text()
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

if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument("orientation",nargs="?",default="both",choices=("both","portrait","landscape"))
    orientation=parser.parse_args().orientation
    if orientation in ("both","portrait"):check_ui("758x1024", ":92", "C.UTF-8")
    if orientation in ("both","landscape"):check_ui("1024x758", ":93", "ru_RU.UTF-8")
