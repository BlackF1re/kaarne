"""Actual dock geometry and installed companion launch under a real WM.
Run with xvfb-run and the path to openbox or the patched Matchbox binary.
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time

W,H=760,1024
wm=sys.argv[1]
env=dict(os.environ,LC_ALL="C.UTF-8")
def run(*args, e=env):
    return subprocess.check_output(args,env=e,text=True,stderr=subprocess.DEVNULL,timeout=10).strip()
def wait(fn,label,seconds=20):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        try:
            v=fn()
            if v:return v
        except (subprocess.CalledProcessError,IndexError,ValueError,AttributeError):pass
        time.sleep(.08)
    print("Timed out:",label,flush=True)
    for args in (("xwininfo","-root","-tree"),("xprop","-root","_NET_ACTIVE_WINDOW","_NET_CLIENT_LIST")):
        try:print(run(*args),flush=True)
        except subprocess.SubprocessError:pass
    raise AssertionError(label)
def find(name):
    return run("xdotool","search","--onlyvisible","--name","^"+re.escape(name)+"$").splitlines()[0]
def geom(win):
    info=run("xwininfo","-id",win)
    return tuple(int(re.search(r"^\s*"+key+r":\s*(-?\d+)",info,re.M).group(1))
                 for key in ("Absolute upper-left X","Absolute upper-left Y","Width","Height"))
def active_name():
    return run("xdotool","getwindowname",run("xdotool","getactivewindow"))
def class_window(name):
    # Use the actual WM-managed windows and their ASCII class; Tk's WM_NAME
    # STRING may be mojibake even when _NET_WM_NAME is correct UTF-8.
    listing=run("xprop","-root","_NET_CLIENT_LIST")
    for wid in re.findall(r"0x[0-9a-fA-F]+",listing):
        try:
            prop=run("xprop","-id",wid,"WM_CLASS")
            if name.casefold() in [x.casefold() for x in re.findall(r'"([^"]*)"',prop)]:
                if "Map State: IsViewable" in run("xwininfo","-id",wid):return wid
        except subprocess.CalledProcessError:pass
    return None
def active_class(name):
    wid=class_window(name)
    return wid and int(wid,16)==int(run("xdotool","getactivewindow"))
def click(x,y):
    run("xdotool","mousemove",str(x),str(y),"click","1")
def stop(child):
    if child.poll() is None:
        child.terminate()
        try:child.wait(timeout=8)
        except subprocess.TimeoutExpired:child.kill();child.wait()
names=["Kaarne Status","Kaarne Navigation","Kaarne Application Tabs"]
manager=subprocess.Popen([wm]+(["-use_titlebar","no"] if "matchbox" in wm else []),env=env)
try:
    wait(lambda:"(WINDOW)" in run("xprop","-root","_NET_SUPPORTING_WM_CHECK"),"Window manager")
    def scenario(nav,tabs,expected,interaction=False):
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp);cfg=p/"config/kaarne";cfg.mkdir(parents=True)
            (cfg/"desktop.conf").write_text(f"version=1\nstatus_position=1\nstatus_visible=1\nvisible=1\nposition={nav}\ntabs=1\ntabs_position={tabs}\n")
            child_env=dict(env,HOME=tmp,XDG_CONFIG_HOME=str(p/"config"),XDG_DATA_HOME=str(p/"data"),
                XDG_DATA_DIRS="/usr/share",KAARNE_PHYSICAL_BUTTONS="1",KAARNE_POWER_KEY_CONTROL="1",
                KAARNE_SYSFS_ROOT=str(p/"sys"),KAARNE_EXTERNAL_IDLE="1")
            if interaction:
                # Separate installation/startup failures from menu navigation failures.
                for name,args in (("KaarneSystemSettings",[]),("KaarneKeyBindings",["--bindings"])):
                    direct=subprocess.Popen(["kaarne-system-settings",*args],env=child_env)
                    try:
                        wait(lambda:class_window(name),"Direct installed launch: "+name)
                        wait(lambda:active_class(name),"Direct installed focus: "+name)
                        run("xdotool","key","Escape")
                        wait(lambda:direct.poll() is not None,"Direct companion closes: "+name)
                        assert direct.returncode==0
                        print("Direct installed companion:",name,"OK",flush=True)
                    finally:stop(direct)
            child=subprocess.Popen(["kaarne"],env=child_env)
            try:
                win=wait(lambda:find("Kaarne"),"Desktop")
                ids=[wait(lambda:find(n),n) for n in names]
                def actual():return [geom(x) for x in ids]
                wait(lambda:actual()==expected,"Dock rectangles: "+str(expected))
                for i,a in enumerate(expected):
                    for b in expected[:i]:
                        assert min(a[0]+a[2],b[0]+b[2])<=max(a[0],b[0]) or min(a[1]+a[3],b[1]+b[3])<=max(a[1],b[1])
                if interaction:
                    wait(lambda:active_name()=="Kaarne","Active desktop")
                    x,y,w,h=geom(win)
                    # The fake sysfs hides Display and Network; ten rows
                    # include both companion entry points.
                    count=10;cols=2 if h<780 and w>=800 else 1
                    per=max(1,(h-88)//72)*cols
                    if per<count:per=max(1,(h-160)//72)*cols
                    def settings_row(index,enter=False):
                        nonlocal x,y,w,h,cols,per
                        if enter:run("xdotool","key","Menu")
                        # Always return to the first page before selecting a row.
                        run("xdotool","key","Page_Up","Page_Up");time.sleep(.3)
                        x,y,w,h=geom(win);cols=2 if h<780 and w>=800 else 1
                        per=max(1,(h-88)//72)*cols
                        if per<count:per=max(1,(h-160)//72)*cols
                        page=index//per
                        for _ in range(page):
                            click(x+w-56,y+h-36);time.sleep(.2)
                        idx=index%per;shown=min(per,count-page*per);rows=(shown+cols-1)//cols
                        step=max(72,min(88,(h-88-(72 if per<count else 0))//max(1,rows)))
                        cw=(w-48-(cols-1)*8)//cols
                        click(x+24+(idx%cols)*(cw+8)+cw//2,y+88+(idx//cols)*step+32)
                    settings_row(2,enter=True)
                    time.sleep(.2);x,y,w,h=geom(win)
                    click(x+56,y+120)
                    wait(lambda:"status_visible=0\n" in (cfg/"desktop.conf").read_text(),"Status off persisted")
                    def hidden(n):
                        return subprocess.run(["xdotool","search","--onlyvisible","--name","^"+re.escape(n)+"$"],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode!=0
                    wait(lambda:hidden(names[0]),"Status hidden")
                    x,y,w,h=geom(win);click(x+56,y+120)
                    wait(lambda:"status_visible=1\n" in (cfg/"desktop.conf").read_text(),"Status restored")
                    wait(lambda:actual()==expected,"Geometry restored after status toggle")
                    # A real installed package, not runpy with mocked Tk.
                    run("xdotool","key","Escape");time.sleep(.3)
                    settings_row(8)
                    wait(lambda:class_window("KaarneSystemSettings"),"Installed System settings mapped from menu")
                    wait(lambda:active_class("KaarneSystemSettings"),"System settings active")
                    run("xdotool","key","Escape")
                    wait(lambda:not class_window("KaarneSystemSettings"),"System settings closes")
                    wait(lambda:active_name()=="Kaarne","Back to settings menu")
                    settings_row(9)
                    wait(lambda:class_window("KaarneKeyBindings"),"Installed key bindings mapped from menu")
                    wait(lambda:active_class("KaarneKeyBindings"),"Key bindings active")
                    run("xdotool","key","Escape")
                    wait(lambda:not class_window("KaarneKeyBindings"),"Key bindings closes")
                    wait(lambda:active_name()=="Kaarne","Back to settings after key bindings")
                print("Dock layout verified",nav,tabs,expected,flush=True)
            finally:stop(child)
        time.sleep(.3)
    scenario(0,2,[(0,0,W,64),(0,H-72,W,72),(0,64,64,H-136)],True)
    scenario(2,0,[(0,0,W,64),(0,64,72,H-128),(0,H-64,W,64)])
    scenario(3,2,[(0,0,W,64),(W-72,64,72,H-64),(0,64,64,H-64)])
    scenario(1,1,[(0,0,W,64),(0,64,W,72),(0,136,W,64)])
    print("All dock geometry and installed settings entry points: OK",flush=True)
finally:stop(manager)
