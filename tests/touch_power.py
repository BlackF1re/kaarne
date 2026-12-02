"""Physical and power-key gestures against a mock hardware provider."""
import ctypes as C
import os, pathlib, subprocess, tempfile, time

class Message(C.Structure):
    _fields_=[("type",C.c_int),("serial",C.c_ulong),("send_event",C.c_int),
              ("display",C.c_void_p),("window",C.c_ulong),("message_type",C.c_ulong),
              ("format",C.c_int),("data",C.c_long*5)]
class Event(C.Union):
    _fields_=[("message",Message),("padding",C.c_long*24)]

with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp);cfg=p/"config/kaarne";cfg.mkdir(parents=True)
    (cfg/"desktop.conf").write_text("version=1\n")
    (cfg/"button-bindings.conf").write_text("v2 500 350\n0 Left none none\n1 Right none none\n2 touch-toggle none none\n3 Menu refresh none\n")
    (cfg/"power-button.conf").write_text("touch-toggle none 200\n")
    touch=p/"touch";touch.write_text("1\n");log=p/"log"
    helper=p/"platform"
    helper.write_text('#!/bin/sh\nset -eu\n[ "$#" = 1 ] && [ "$1" = touch-toggle ] || exit 2\nread -r state < "$KAARNE_TOUCH_POWER_STATE"\nprintf "%s\\n" "$((1-state))" > "$KAARNE_TOUCH_POWER_STATE"\necho toggle >> "$KAARNE_TEST_LOG"\n')
    helper.chmod(0o755)
    env=dict(os.environ,DISPLAY=":99",XDG_CONFIG_HOME=str(p/"config"),XDG_DATA_HOME=str(p/"data"),
             XDG_DATA_DIRS=str(p/"empty"),KAARNE_PLATFORM=str(helper),KAARNE_PHYSICAL_BUTTONS="1",
             KAARNE_POWER_KEY_CONTROL="1",KAARNE_TOUCH_POWER_STATE=str(touch),KAARNE_TEST_LOG=str(log),
             KAARNE_EXTERNAL_IDLE="1",KAARNE_SYSFS_ROOT=str(p/"sys"),LC_ALL="C.UTF-8")
    env.pop("KAARNE_POINTER_FALLBACK",None)
    def wait(fn,label):
        deadline=time.monotonic()+8
        while time.monotonic()<deadline:
            if fn():return
            time.sleep(.05)
        raise AssertionError(label)
    def count():return len(log.read_text().splitlines()) if log.exists() else 0
    x=subprocess.Popen(["Xvfb","-noreset",":99","-screen","0","758x1024x16","-nolisten","tcp"])
    shell=None;display=probe=None
    lib=C.CDLL("libX11.so.6")
    lib.XOpenDisplay.argtypes=[C.c_char_p];lib.XOpenDisplay.restype=C.c_void_p
    lib.XDefaultRootWindow.argtypes=[C.c_void_p];lib.XDefaultRootWindow.restype=C.c_ulong
    lib.XInternAtom.argtypes=[C.c_void_p,C.c_char_p,C.c_int];lib.XInternAtom.restype=C.c_ulong
    lib.XSendEvent.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_long,C.POINTER(Event)]
    lib.XSync.argtypes=[C.c_void_p,C.c_int]
    lib.XGrabKeyboard.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_int,C.c_int,C.c_ulong]
    lib.XUngrabKeyboard.argtypes=[C.c_void_p,C.c_ulong]
    lib.XCloseDisplay.argtypes=[C.c_void_p]
    try:
        wait(lambda:subprocess.run(["xdpyinfo"],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode==0,"Xvfb")
        shell=subprocess.Popen(["kaarne"],env=env)
        wait(lambda:subprocess.run(["xdotool","search","--onlyvisible","--name","^Kaarne$"],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode==0,"Shell")
        display=lib.XOpenDisplay(b":99");assert display
        root=lib.XDefaultRootWindow(display)
        atom=lib.XInternAtom(display,b"_LINUX_DESKTOP_BUTTON",0)
        def edge(value):
            e=Event();e.message=Message(33,0,1,display,root,atom,32,(C.c_long*5)(2,value,0,0,0))
            assert lib.XSendEvent(display,root,0,1<<17,C.byref(e))
            lib.XSync(display,0)
        edge(1);wait(lambda:touch.read_text().strip()=="0" and count()==1,"Power cut")
        edge(2);edge(2);edge(0);time.sleep(.3);assert count()==1,"Autorepeat toggled"
        # Restore under a foreign keyboard grab without releasing that grab.
        assert lib.XGrabKeyboard(display,root,0,1,1,0)==0
        edge(1);edge(0);wait(lambda:touch.read_text().strip()=="1" and count()==2,"Power restore under lock")
        probe=lib.XOpenDisplay(b":99");assert probe
        assert lib.XGrabKeyboard(probe,root,0,1,1,0)==1,"Foreign grab was lost"
        edge(1);edge(0);time.sleep(.4);assert count()==2,"Disabled touch under lock"
        lib.XUngrabKeyboard(display,0);lib.XSync(display,0)
        for state,total in (("0",3),("1",4)):
            subprocess.run(["kaarne","--session-transition","power-tap","1"],env=env,check=True,timeout=12)
            wait(lambda:touch.read_text().strip()==state and count()==total,"Power-button gesture")
        # Change physical binding during the current session, without restart.
        (cfg/"button-bindings.conf").write_text("v2 500 350\n0 Left none none\n1 Right none none\n2 none touch-toggle none\n3 Menu refresh none\n")
        edge(1);edge(0);time.sleep(.25);assert count()==4,"Old short-press action survived"
        edge(1);time.sleep(.65);edge(0)
        wait(lambda:count()==5 and touch.read_text().strip()=="0","New hold assignment")
        edge(1);time.sleep(.65);edge(0)
        wait(lambda:count()==6 and touch.read_text().strip()=="1","New hold assignment restores touch")
        print("Touch power: physical key, autorepeat, foreign grab, power key and live assignment OK")
    finally:
        if probe:lib.XCloseDisplay(probe)
        if display:lib.XCloseDisplay(display)
        if shell and shell.poll() is None:shell.terminate();shell.wait(timeout=5)
        x.terminate();x.wait(timeout=5)
