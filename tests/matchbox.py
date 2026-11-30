"""Regression: a launched X11 client must receive focus under Matchbox."""
import os
import pathlib
import subprocess
import tempfile
import time

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    apps = root / "data/applications"
    apps.mkdir(parents=True)
    (apps / "launch.desktop").write_text("[Desktop Entry]\nType=Application\nName=Launch\nExec=xterm -title KaarneLaunchTest\n")
    env = dict(os.environ, DISPLAY=":94", XDG_DATA_HOME=str(root / "data"),
               XDG_DATA_DIRS=str(root / "empty"), XDG_CONFIG_HOME=str(root / "config"),
               LC_ALL="C.UTF-8")
    children = []
    def run(*args):
        return subprocess.check_output(args, env=env, text=True, stderr=subprocess.DEVNULL, timeout=5).strip()
    def wait(fn, label):
        for _ in range(100):
            try:
                if fn():
                    return
            except subprocess.CalledProcessError:
                pass
            time.sleep(.05)
        raise AssertionError(label)
    def start(*args, **kwargs):
        p = subprocess.Popen(args, env=env, **kwargs)
        children.append(p)
        return p
    try:
        start("Xvfb", ":94", "-screen", "0", "760x1024x16", "-nolisten", "tcp")
        wait(lambda: run("xdpyinfo"), "X server")
        wm = start("matchbox-window-manager", "-use_titlebar", "no")
        wait(lambda: "(WINDOW)" in run("xprop", "-root", "_NET_SUPPORTING_WM_CHECK"), "Matchbox WM")
        shell = start("kaarne")
        conf = root / "config/kaarne/desktop.conf"
        wait(lambda: conf.exists() and "launch.desktop" in conf.read_text(), "Application catalog")
        wid = run("xdotool", "search", "--name", "^Kaarne$").splitlines()[0]
        assert "_NET_WM_WINDOW_TYPE_NORMAL" in run("xprop", "-id", wid, "_NET_WM_WINDOW_TYPE")
        run("xdotool", "key", "Super+Home")
        time.sleep(.25)
        run("xdotool", "mousemove", "--window", wid, "100", "75", "click", "1")
        wait(lambda: run("xdotool", "search", "--onlyvisible", "--name", "^KaarneLaunchTest$"), "Launched window")
        app = run("xdotool", "search", "--onlyvisible", "--name", "^KaarneLaunchTest$").splitlines()[0]
        wait(lambda: run("xdotool", "getwindowfocus") == app, "Launched window focus")
        assert shell.poll() is None and wm.poll() is None
        print("Matchbox: launch and focus OK")
    finally:
        for p in reversed(children):
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
