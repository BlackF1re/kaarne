import os
import pathlib
import subprocess
import tempfile
import time
import signal
import statistics
import argparse

parser=argparse.ArgumentParser()
parser.add_argument('--seconds',type=int,default=15,choices=(15,65),help='Idle CPU/PSS sampling window; 65 for extended qualification')
seconds=parser.parse_args().seconds

def cmd(*args, **kw):
    return subprocess.check_output(args, text=True, **kw).strip()

def pss(pid):
    for line in pathlib.Path(f"/proc/{pid}/smaps_rollup").read_text().splitlines():
        if line.startswith("Pss:"):
            return int(line.split()[1])
    raise RuntimeError("PSS unavailable")

def cpu(pid):
    fields = pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    apps = root / "data/applications"
    apps.mkdir(parents=True)
    for i in range(1000):
        (apps / f"app-{i:04d}.desktop").write_text(
            f"[Desktop Entry]\nType=Application\nName=Application {i:04d}\nExec=/bin/true\nCategories=Utility;\n")
    env = dict(os.environ, DISPLAY=":91", XDG_DATA_HOME=str(root / "data"),
               XDG_DATA_DIRS=str(root / "empty"), XDG_CONFIG_HOME=str(root / "config"), LC_ALL="C.UTF-8")
    x = subprocess.Popen(["Xvfb","-noreset", ":91", "-screen", "0", "760x1024x16", "-nolisten", "tcp"])
    shell = None
    try:
        for i in range(100):
            if subprocess.run(["xdpyinfo"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
                break
            time.sleep(.05)
        t = time.monotonic()
        shell = subprocess.Popen(["kaarne"], env=env)
        wid = cmd("xdotool", "search", "--sync", "--name", "^Kaarne$", env=env).splitlines()[0]
        print(f"Window startup: {(time.monotonic()-t)*1000:.1f} ms")
        config = root / "config/kaarne/desktop.conf"
        for i in range(100):
            if config.exists() and config.read_text().count("slot=") == 1000:
                break
            time.sleep(.1)
        assert config.read_text().count("slot=") == 1000
        time.sleep(2)
        before = cpu(shell.pid)
        samples = []
        for _ in range(seconds):
            time.sleep(1)
            samples.append(pss(shell.pid))
        ticks = cpu(shell.pid)-before
        hz = os.sysconf("SC_CLK_TCK")
        print(f"Resident shell PSS median: {statistics.median(samples):.0f} KiB; peak: {max(samples)} KiB")
        print(f"Idle CPU over {seconds} s: {100*ticks/hz/seconds:.3f}% ({ticks} ticks)")
        assert ticks <= hz * seconds / 100, "Idle CPU exceeds 1% of one core"
        assert max(samples) <= 6144, "Resident shell PSS exceeds 6 MiB"
        cmd("xdotool", "windowfocus", wid, env=env)
        cmd("xdotool", "key", "Super+F1", env=env)
        time.sleep(.5)
        assert shell.poll() is None
        # Verify live installation and removal while the shell is running.
        extra = apps / "new.desktop"
        extra.write_text("[Desktop Entry]\nType=Application\nName=New\nExec=/bin/true\n")
        for _ in range(100):
            if "new.desktop" in config.read_text():
                break
            time.sleep(.1)
        assert "new.desktop" in config.read_text()
        extra.unlink()
        for _ in range(100):
            if "new.desktop" not in config.read_text():
                break
            time.sleep(.1)
        assert "new.desktop" not in config.read_text()
        print("Session startup, 1000 entries, live installation and removal: OK")
        shell.send_signal(signal.SIGTERM)
        assert shell.wait(timeout=5)==0
        shell=None
        # A malformed XDG config path must report failure, never silently succeed.
        blocked=root/"blocked"
        blocked.write_text("not a directory")
        bad_env=dict(env,XDG_CONFIG_HOME=str(blocked))
        shell=subprocess.Popen(["kaarne"],env=bad_env,stderr=subprocess.PIPE,text=True)
        time.sleep(1)
        assert shell.poll() is None
        shell.send_signal(signal.SIGTERM)
        _,errors=shell.communicate(timeout=5)
        assert "cannot save" in errors,errors
        shell=None
        print("Configuration write errors: OK")
    finally:
        if shell:
            shell.send_signal(signal.SIGTERM)
            try: shell.wait(timeout=5)
            except subprocess.TimeoutExpired: shell.kill(); shell.wait()
        x.terminate()
        x.wait(timeout=5)
