import os, pathlib, re, subprocess, tempfile, time
def check(position, display):
    with tempfile.TemporaryDirectory() as tmp:
        p=pathlib.Path(tmp); cfg=p/"config/kaarne";cfg.mkdir(parents=True)
        (cfg/"desktop.conf").write_text(f"version=1\ntabs=1\ntabs_position={position}\ntabs_hold=300\nposition=0\n")
        runtime=p/"runtime";runtime.mkdir(mode=0o700)
        env=dict(os.environ,DISPLAY=display,HOME=str(p),XDG_RUNTIME_DIR=str(runtime),XDG_CACHE_HOME=str(p/"cache"),XDG_CONFIG_HOME=str(p/"config"),XDG_DATA_HOME=str(p/"data"),XDG_DATA_DIRS="/usr/share",LC_ALL="C.UTF-8")
        children=[]
        def run(*args): return subprocess.check_output(args,env=env,stderr=subprocess.DEVNULL,text=True,timeout=8).strip()
        def wait(fn,label):
            deadline=time.monotonic()+12
            while time.monotonic()<deadline:
                try:
                    value=fn()
                    if value:return value
                except subprocess.CalledProcessError:pass
                time.sleep(.05)
            raise AssertionError(label)
        def find(name): return run("xdotool","search","--onlyvisible","--name","^"+name+"$").splitlines()[0]
        def active(w): return run("xdotool","getactivewindow")==w
        def geom(w):
            info=run("xwininfo","-id",w)
            return tuple(int(re.search(r"^\s*"+key+r":\s*(-?\d+)",info,re.M).group(1)) for key in ("Absolute upper-left X","Absolute upper-left Y","Width","Height"))
        def spawn(*args):
            child=subprocess.Popen(args,env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL);children.append(child);return child
        try:
            spawn("Xvfb","-noreset",display,"-screen","0","758x1024x16","-nolisten","tcp")
            wait(lambda:run("xdpyinfo"),"X server")
            spawn("openbox")
            wait(lambda:"(WINDOW)" in run("xprop","-root","_NET_SUPPORTING_WM_CHECK"),"WM")
            spawn("kaarne")
            tabs=wait(lambda:find("Kaarne Application Tabs"),"Tabs dock")
            expected=(0,64,758,64) if position==1 else (0,64,64,888)
            wait(lambda:geom(tabs)==expected,"Tab geometry")
            spawn("xterm","-title","Settings","-e","sleep","60")
            a=wait(lambda:find("Settings"),"First app")
            wait(lambda:active(a),"First app active")
            spawn("xterm","-title","htop","-e","sleep","60")
            b=wait(lambda:find("htop"),"Second app")
            wait(lambda:active(b),"Second app active")
            time.sleep(.3)
            x,y,w,h=geom(tabs)
            run("xdotool","mousemove",str(x+min(30,w//2)),str(y+30),"click","1")
            wait(lambda:active(a),"Tab activation")
            # Moving off a tab cancels a long press, even when released
            # back on the original tab. Holding must close BEFORE release.
            run("xdotool","mousedown","1")
            run("xdotool","mousemove",str(x+w+20 if position==2 else x+30),str(y+30 if position==2 else y+h+20))
            time.sleep(.5)
            run("xdotool","mousemove",str(x+min(30,w//2)),str(y+30),"mouseup","1")
            assert children[-2].poll() is None,"Moving off a tab closed it"
            run("xdotool","mousedown","1")
            try:
                wait(lambda:children[-2].poll() is not None,"Hold closes app before release")
            finally:run("xdotool","mouseup","1")
            previews=pathlib.Path("build/previews");previews.mkdir(parents=True,exist_ok=True)
            run("import","-window","root",str(previews/f"tabs-edge-{position}.png"))
            # A very long title forces overflow. The dedicated end target
            # must switch pages instead of activating/closing the last tab.
            long="Long window "+("title "*39)+"title"
            spawn("xterm","-title",long,"-e","sleep","60")
            c=wait(lambda:find(long),"Long-title app")
            wait(lambda:active(c),"Long-title app active")
            spawn("xterm","-title","Overflow last","-e","sleep","60")
            d=wait(lambda:find("Overflow last"),"Final app")
            wait(lambda:active(d),"Final app active")
            time.sleep(.3)
            x,y,w,h=geom(tabs)
            edge_x=x+w-30 if position==1 else x+w//2
            edge_y=y+h//2 if position==1 else y+h-30
            # First page contains htop; page forward to the long-title window.
            run("xdotool","mousemove",str(edge_x),str(edge_y),"click","1")
            run("xdotool","mousemove",str(x+30),str(y+30),"click","1")
            wait(lambda:active(c),"Overflow reaches long title")
            run("xdotool","mousemove",str(edge_x),str(edge_y),"click","1")
            run("xdotool","mousemove",str(x+30),str(y+30),"click","1")
            wait(lambda:active(d),"Overflow reaches final app")
            run("xdotool","mousemove",str(edge_x),str(edge_y),"click","1")
            run("xdotool","mousemove",str(x+30),str(y+30),"click","1")
            wait(lambda:active(b),"Final page returns to first")
            print("Application tabs: edge",position,"switch, hold close and overflow OK")
        finally:
            for child in reversed(children):
                if child.poll() is None:
                    child.terminate()
                    try:child.wait(timeout=5)
                    except subprocess.TimeoutExpired:child.kill();child.wait()
check(1,":97")
check(2,":98")
