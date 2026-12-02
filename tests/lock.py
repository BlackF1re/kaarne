"""Exercise enrollment and actual XSecureLock authentication under Xvfb."""
import os
import pathlib
import subprocess
import tempfile
import time
import signal

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    runtime = root / "runtime"
    runtime.mkdir(mode=0o700)
    env = dict(os.environ, DISPLAY=":95", XDG_CONFIG_HOME=str(root), XDG_RUNTIME_DIR=str(runtime), LC_ALL="C.UTF-8", KAARNE_TOUCH_LOCK="1")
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
    def lock_session():
        ready=root/"locked"
        ready.unlink(missing_ok=True)
        lock=start("kaarne-lock","--","/usr/bin/touch",str(ready))
        wait(ready.exists,"XSecureLock acquired input grabs")
        state = runtime / "kaarne-lock-_95"
        wait(lambda: (state / "grabbed").is_file() and (state / "painted").is_file(), "Secure lock readiness")
        # A second lock must not acquire another session or replace the PID.
        pid = (state / "pid").read_text()
        assert subprocess.run(["kaarne-lock", "--request"], env=env, timeout=15).returncode == 0
        assert (state / "pid").read_text() == pid
        run("kaarne-lock", "--wake")
        try:
            wait(lambda: run("xdotool","search","--onlyvisible","--name","^Kaarne Unlock$"),"Authentication surface")
        except AssertionError:
            print(run("xwininfo", "-root", "-tree"), flush=True)
            print("locker state", lock.poll(), flush=True)
            raise
        return lock
    try:
        start("Xvfb","-noreset", ":95", "-screen", "0", "758x1024x16", "-extension", "Composite", "-nolisten", "tcp")
        wait(lambda: run("xdpyinfo"), "X server")
        setup = start("kaarne-lock-settings")
        wait(lambda: run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Lock Settings$"), "Settings")
        wid = run("xdotool", "search", "--name", "^Kaarne Lock Settings$").splitlines()[0]
        run("xdotool", "windowfocus", wid)
        time.sleep(.3)
        subprocess.run(["import","-window",wid,"build/previews/758x1024-lock-settings.png"],env=env,check=True,timeout=10)
        click(500, 64+6*68+20)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        time.sleep(.4)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        assert setup.wait(timeout=10)==0
        config = root/"kaarne/lock.conf"
        assert config.exists() and config.stat().st_mode & 0o777 == 0o600
        assert "123456" not in config.read_text()
        lock = lock_session()
        time.sleep(.2)
        subprocess.run(["import","-window","root","build/previews/758x1024-lock-pin.png"],env=env,check=True,timeout=10)
        run("xdotool", "key", "1", "1", "1", "1", "1", "1", "Return")
        time.sleep(.8)
        assert lock.poll() is None, "Wrong PIN unlocked the session"
        time.sleep(2.2)
        # Drive the actual touch keypad, not only the forwarded keyboard.
        for x,y in [(267,280),(379,280),(491,280),(267,392),(379,392),(491,392),(491,616)]:
            click(x,y)
        assert lock.wait(timeout=10)==0
        # Re-enroll as a rectangular pattern after verifying the current PIN.
        setup = start("kaarne-lock-settings")
        wait(lambda: run("xdotool", "search", "--onlyvisible", "--name", "^Kaarne Lock Settings$"), "Pattern settings")
        wid = run("xdotool", "search", "--name", "^Kaarne Lock Settings$").splitlines()[0]
        run("xdotool", "windowfocus", wid)
        time.sleep(.3)
        run("xdotool", "key", "1", "2", "3", "4", "5", "6", "Return")
        time.sleep(.5)
        click(100, 90)
        click(230, 424)  # columns: 4
        click(500, 424)  # rows: 4
        click(500, 424)  # rows: 5
        click(500, 492)
        def gesture(points):
            x, y = points[0]
            run("xdotool", "mousemove", str(x), str(y), "mousedown", "1")
            time.sleep(.15)
            for x,y in points[1:]:
                run("xdotool", "mousemove", str(x), str(y))
                time.sleep(.15)
            run("xdotool", "mouseup", "1")
            time.sleep(.4)
        good = [(110,260),(648,260),(648,836)]
        gesture(good)
        gesture(good)
        assert setup.wait(timeout=10)==0
        assert config.read_text().startswith("1 1 5 4 ")
        lock=lock_session()
        time.sleep(.2)
        subprocess.run(["import","-window","root","build/previews/758x1024-lock-pattern.png"],env=env,check=True,timeout=10)
        gesture([(110,260),(648,260)])
        assert lock.poll() is None, "Wrong pattern unlocked"
        time.sleep(2.4)
        gesture(good)
        assert lock.wait(timeout=10)==0
        print("PIN and rectangular pattern enrollment and XSecureLock authentication: OK")
    finally:
        for p in reversed(children):
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
