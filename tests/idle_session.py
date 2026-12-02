"""Test real X11 IDLETIME and the optional provider, without changing host power."""
import os
import pathlib
import subprocess
import tempfile
import time
import signal
import argparse

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('stage',nargs='?',default='all',choices=('all','dim','blank','poweroff','gestures'))
parser.add_argument('--shell',default='build/test-idle-shell',type=pathlib.Path,
                    help='Non-installable shell built with make build/test-idle-shell')
args=parser.parse_args()
stage=args.stage
shell_binary=str(args.shell.resolve())
assert args.shell.name=="test-idle-shell" and args.shell.is_file(), "Build the fast-idle test fixture first"
display={'all':':96','dim':':96','blank':':100','poweroff':':101','gestures':':102'}[stage]

with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp)
    config=root/"config/kaarne"
    config.mkdir(parents=True)
    (config/"desktop.conf").write_text("version=1\nidle_minutes=0\nidle_dim_minutes=1\nidle_dim_percent=75\n")
    (root/"data/applications").mkdir(parents=True)
    helper=root/"platform"
    helper.write_text("#!/bin/sh\nset -eu\nprintf '%s\\n' \"$*\" >> \"$KAARNE_TEST_LOG\"\n")
    helper.chmod(0o755)
    log=root/"platform.log"
    env=dict(os.environ,DISPLAY=display,XDG_CONFIG_HOME=str(root/"config"),
             XDG_DATA_HOME=str(root/"data"),XDG_DATA_DIRS=str(root/"empty"),
             KAARNE_PLATFORM=str(helper),KAARNE_IDLE_LIGHT_CONTROL="1",
             KAARNE_TEST_LOG=str(log),KAARNE_SYSFS_ROOT=str(root/"sys"),LC_ALL="C.UTF-8")
    env.pop("KAARNE_EXTERNAL_IDLE",None)
    def commands():
        return log.read_text().splitlines() if log.exists() else []
    def wait(fn,label,seconds=5):
        deadline=time.monotonic()+seconds
        while time.monotonic()<deadline:
            if fn():return
            time.sleep(.1)
        raise AssertionError(f"{label}: {commands()}")
    def input_event():
        subprocess.run(["xdotool","mousemove","1","1","mousemove","3","3","key","Shift_L"],env=env,check=True,timeout=5)
    x=subprocess.Popen(["Xvfb","-noreset",display,"-screen","0","758x1024x16","-nolisten","tcp"])
    shell=None
    try:
        wait(lambda: subprocess.run(["xdpyinfo"],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode==0,"X server")
        if stage in ("all","dim"):
            shell=subprocess.Popen([shell_binary],env=env)
            wait(lambda: commands()==["light-undim"],"Startup recovery")
            input_event()
            time.sleep(.25)
            assert commands()==["light-undim"],"Dim fired before the configured deadline"
            wait(lambda: commands().count("light-dim 75")==1,"Real inactivity dim",10)
            time.sleep(2)
            assert commands()==["light-undim","light-dim 75"],commands()
            input_event()
            wait(lambda: commands()==["light-undim","light-dim 75","light-undim"],"Activity restores light")
            assert shell.poll() is None
            print("Actual IDLETIME dim, no repeated requests, input restores light: OK")
            shell.send_signal(signal.SIGTERM)
            assert shell.wait(timeout=5)==0
            shell=None
        if stage in ("all","blank"):
            # A blank on a fresh idle episode covers the full screen, consumes
            # the wake click and restores the light, rather than invoking an app.
            log.unlink(missing_ok=True)
            (config/"desktop.conf").write_text("version=1\nidle_minutes=0\nidle_blank_minutes=1\n")
            shell=subprocess.Popen([shell_binary],env=env)
            wait(lambda: commands()==["light-undim"],"Blank startup recovery")
            input_event()
            def blank_visible():
                return subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne Blank$"],env=env,
                                      stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode==0
            assert not blank_visible(),"Blank appeared before inactivity deadline"
            wait(blank_visible,"White blank after inactivity",10)
            wait(lambda: commands()==["light-undim","light-dim 100"],"Blank light off")
            subprocess.run(["xdotool","mousemove","30","30","mousedown","1"],env=env,check=True)
            time.sleep(.2)
            assert blank_visible(),"Press must not dismiss blank"
            subprocess.run(["xdotool","mouseup","1"],env=env,check=True)
            wait(lambda:not blank_visible(),"Wake on release")
            wait(lambda:commands()==["light-undim","light-dim 100","light-undim"],"Blank light restored")
            # The session's sleep frame is prepared by the DE even without
            # authentication enrollment; the renderer sees only the final X frame.
            subprocess.run([shell_binary,"--session-transition","prepare"],env=env,check=True,timeout=12)
            subprocess.run([shell_binary,"--session-transition","cover"],env=env,check=True,timeout=12)
            subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne Sleep$"],env=env,check=True,timeout=5)
            subprocess.run([shell_binary,"--session-transition","wake"],env=env,check=True,timeout=12)
            assert subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne Sleep$"],env=env,
                                  stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode!=0
            assert subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne Quick Settings$"],env=env,
                                  stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode!=0,"Wake tap leaked to status panel"
            print("Blank stage and consumed wake tap: OK")
            shell.terminate();assert shell.wait(timeout=5)==0;shell=None
        if stage in ("all","poweroff"):
            log.unlink(missing_ok=True)
            (config/"desktop.conf").write_text("version=1\nidle_minutes=0\nidle_off_minutes=1\n")
            shell=subprocess.Popen([shell_binary],env=dict(env,KAARNE_IDLE_POWEROFF_CONTROL="1"))
            wait(lambda:commands()==["light-undim"],"Shutdown test startup")
            input_event()
            wait(lambda:commands()==["light-undim","poweroff-idle"],"Automatic shutdown request",10)
            time.sleep(2)
            assert commands()==["light-undim","poweroff-idle"],commands()
            print("Opt-in idle poweroff requests exactly once, with no real shutdown: OK")
            shell.terminate();assert shell.wait(timeout=5)==0;shell=None
        if stage in ("all","gestures"):
            log.unlink(missing_ok=True)
            (config/"desktop.conf").write_text("version=1\nidle_minutes=0\n")
            (config/"power-button.conf").write_text("none poweroff 350\n")
            shell=subprocess.Popen([shell_binary],env=dict(env,KAARNE_POWER_KEY_CONTROL="1"))
            wait(lambda:commands()==["light-undim"],"Power key test startup")
            subprocess.run([shell_binary,"--session-transition","power-tap","1"],env=env,check=True,timeout=12)
            time.sleep(.6)
            assert commands()==["light-undim"],commands()
            subprocess.run([shell_binary,"--session-transition","power-tap","2"],env=env,check=True,timeout=12)
            wait(lambda:commands()==["light-undim","poweroff"],"Power gesture selected by DE")
            shell.terminate();assert shell.wait(timeout=5)==0;shell=None
            # Disabling the desktop policy also disables startup restore.
            log.unlink(missing_ok=True)
            shell=subprocess.Popen([shell_binary],env=dict(env,KAARNE_EXTERNAL_IDLE="1"))
            time.sleep(1)
            assert shell.poll() is None and not log.exists(),commands()
            print("External inactivity owner: no desktop light operations")
    finally:
        if shell is not None and shell.poll() is None:
            shell.terminate()
            try:shell.wait(timeout=5)
            except subprocess.TimeoutExpired:shell.kill();shell.wait()
        x.terminate();x.wait(timeout=5)
