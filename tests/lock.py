"""Exercise enrollment and actual XSecureLock authentication under Xvfb."""
import os
import pathlib
import subprocess
import tempfile
import time

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    env = dict(os.environ, DISPLAY=":95", XDG_CONFIG_HOME=str(root), LC_ALL="C.UTF-8")
    children = []
    def start(*cmd):
        p = subprocess.Popen(cmd, env=env)
        children.append(p)
        return p
    def run(*cmd):
        return subprocess.check_output(cmd, env=env, text=True, stderr=subprocess.DEVNULL, timeout=5).strip()
    def wait(fn, label):
        for _ in range(100):
            try:
                if fn():
                    return
            except subprocess.CalledProcessError:
                pass
            time.sleep(.05)
        raise AssertionError(label)
    def click(x, y):
        run("xdotool", "mousemove", str(x), str(y), "mousedown", "1")
        time.sleep(.12)
        run("xdotool", "mouseup", "1")
        time.sleep(.12)
    try:
        start("Xvfb", ":95", "-screen", "0", "758x1024x16", "-nolisten", "tcp")
        wait(lambda: run("xdpyinfo"), "X server")
        setup = start("kaarne-lock-settings")
        wait(lambda: run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Lock Settings$"), "Settings")
        wid = run("xdotool", "search", "--name", "^Kaarne Lock Settings$").splitlines()[0]
        run("xdotool", "windowfocus", wid)
        time.sleep(.3)
        click(500, 64+6*68+20)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        time.sleep(.4)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        assert setup.wait(timeout=10)==0
        config = root/"kaarne/lock.conf"
        assert config.exists() and config.stat().st_mode & 0o777 == 0o600
        assert "123456" not in config.read_text()
        lock = start("kaarne-lock")
        time.sleep(1)
        run("xdotool", "key", "space")
        time.sleep(.8)
        run("xdotool", "key", "1", "1", "1", "1", "1", "1", "Return")
        time.sleep(.8)
        assert lock.poll() is None, "Wrong PIN unlocked the session"
        time.sleep(2.2)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        assert lock.wait(timeout=10)==0
        print("Lock enrollment and XSecureLock authentication: OK")
    finally:
        for p in reversed(children):
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
