"""Launch the real companion under Xvfb with all capability pages present."""
import os, runpy, tempfile, time, subprocess
from pathlib import Path
import tkinter as tk
from tkinter import ttk

with tempfile.TemporaryDirectory() as directory:
    rootdir=Path(directory);config=rootdir/"kaarne";config.mkdir()
    (config/"desktop.conf").write_text("version=1\nfont=120\ntheme=1\n")
    (config/"buttons.conf").write_text("500 350 Left none none Right none none desktop-home recent-apps none applications refresh light-toggle\n")
    (config/"power-button.conf").write_text("sleep poweroff 350\n")
    (config/"keyboard.conf").write_text("450 320 32 1\n")
    os.environ.update(XDG_CONFIG_HOME=directory,KAARNE_PLATFORM="/mock/provider",KAARNE_SYSTEM_SETTINGS_CONTROL="1",KAARNE_STORAGE_COMMAND="/mock/storage",KAARNE_PHYSICAL_BUTTONS="1",KAARNE_POWER_KEY_CONTROL="1",KAARNE_BATTERY_POLICY_CONTROL="1")
    state=rootdir/"touch";state.write_text("1\n");os.environ["KAARNE_TOUCH_POWER_STATE"]=str(state)
    m=runpy.run_path("data/system-settings");g=m["main"].__globals__
    g["governors"]=lambda: (["powersave","performance"],["performance"])
    g["shutil"].which=lambda command:"/mock/"+command
    requests=[]
    def run(*args):
        requests.append(args)
        if args[:2]==("timedatectl","list-timezones"):
            time.sleep(.35);return "Etc/UTC\nAsia/Tomsk"
        if args[:2]==("timedatectl","show"):return "Timezone=Etc/UTC\nNTP=yes\nCanNTP=yes\nNTPSynchronized=yes"
        if args==("setxkbmap","-query"):return "layout: us,ru"
        if args[:2]==("/mock/storage","list"):return '[{"path":"/dev/mock","label":"Card","size":"8G","mountpoints":[]}]'
        if args[:2]==("/mock/provider","battery-status"):return "10 3"
        return ""
    g["run"]=run
    real=tk.Tk;errors=[]
    def new_root(*args,**kwargs):
        root=real(*args,**kwargs)
        def fail(typ,value,tb):
            import traceback
            errors.append("".join(traceback.format_exception(typ,value,tb)));root.quit()
        root.report_callback_exception=fail
        def descendants(w):
            for c in w.winfo_children():
                yield c
                yield from descendants(c)
        def reveal(predicate):
            root.update()
            target=next((w for w in descendants(root) if predicate(w) and w.winfo_viewable()),None)
            if target:return target
            form=next(w for w in descendants(root) if hasattr(w,"groups") and hasattr(w,"bar") and w.winfo_viewable())
            for _ in range(len(form.groups)):
                if form.index+1>=len(form.groups):
                    while form.index:form.bar.previous.invoke();root.update()
                else:form.bar.next.invoke();root.update()
                target=next((w for w in descendants(root) if predicate(w) and w.winfo_viewable()),None)
                if target:return target
            raise AssertionError("Control is not reachable through pagination")
        def button(label):
            return reveal(lambda w:isinstance(w,ttk.Button) and w.cget("text")==label)
        selector=None
        def choose(name):
            selector.set(name);selector.event_generate("<<ComboboxSelected>>");root.update()
        def wait(fn):
            deadline=time.monotonic()+4
            while time.monotonic()<deadline:
                root.update()
                if fn():return
                time.sleep(.02)
            raise AssertionError("Timed out")
        def check():
            nonlocal selector
            selector=next(w for w in root.winfo_children() if isinstance(w,ttk.Combobox))
            assert set(selector.cget("values"))=={"CPU","Date & time","Identity","Storage","Scaling","Keyboard","Buttons","Power button","Battery","Icon theme","Font","About system"}
            assert root.cget("bg")=="#000000"
            assert not any(isinstance(w,(tk.Scrollbar,ttk.Scrollbar,tk.Listbox,ttk.Spinbox)) for w in descendants(root))
            choose("Date & time")
            # Slow service must not block UI selection and event dispatch.
            start=time.monotonic();choose("Identity")
            assert time.monotonic()-start<.25
            wait(lambda: not button("Apply hostname").instate(["disabled"]))
            button("Apply hostname").invoke()
            wait(lambda: any(x[:2]==("/mock/provider","hostname") for x in requests))
            wait(lambda:not button("Apply hostname").instate(["disabled"]))
            choose("Keyboard")
            wait(lambda: not button("Apply").instate(["disabled"]))
            spacing=reveal(lambda w:getattr(w,"maximum",None)==14 and hasattr(w,"step"))
            assert spacing.get()=="6"
            spacing.set("11")
            button("Preview").invoke()
            assert any(call[:2]==("kaarne-keyboard","--preview-for") and call[-3:]==("32","1","11")
                       for call in requests)
            button("Close preview").invoke()
            button("Apply").invoke()
            wait(lambda: ("kaarne-keyboard","--reload") in requests)
            wait(lambda: not button("Apply").instate(["disabled"]))
            assert (config/"keyboard.conf").read_text().strip()=="450 320 32 1 11 100"
            choose("Buttons");button("Apply").invoke()
            wait(lambda:not button("Apply").instate(["disabled"]))
            assert (config/"buttons.conf").read_text().split()[:2]==["500","350"]
            choose("Power button");button("Apply").invoke()
            wait(lambda:not button("Apply").instate(["disabled"]))
            assert (config/"power-button.conf").read_text().strip()=="sleep poweroff 350"
            choose("Storage");wait(lambda:any(x[:2]==("/mock/storage","list") for x in requests))
            wait(lambda:not button("Refresh").instate(["disabled"]))
            assert any(hasattr(x,"rows") and hasattr(x,"curselection") and x.size()==1 for x in descendants(root))
            choose("Battery");wait(lambda:any(x[:2]==("/mock/provider","battery-status") for x in requests))
            wait(lambda:not button("Apply thresholds").instate(["disabled"]))
            button("Apply thresholds").invoke()
            wait(lambda:("/mock/provider","battery-settings","10","3") in requests)
            wait(lambda:not button("Apply thresholds").instate(["disabled"]))
            previews=Path("build/settings-previews");previews.mkdir(parents=True,exist_ok=True)
            screen=f"{root.winfo_screenwidth()}x{root.winfo_screenheight()}"
            for name in selector.cget("values"):
                choose(name)
                form=next(w for w in descendants(root) if hasattr(w,"groups") and hasattr(w,"bar") and w.winfo_viewable())
                root.update_idletasks();form.reflow();root.update()
                seen=set()
                for page in range(len(form.groups)):
                    root.update()
                    for w in form.content.pack_slaves():
                        assert w.winfo_viewable(),(name,page,"invisible",str(w))
                        assert w.winfo_y()+w.winfo_height()<=form.content.winfo_height(),(name,page,"clipped",str(w))
                        seen.add(w)
                    # Capture the actual Tk/X11 window, not a mock.
                    if os.environ.get("KAARNE_CAPTURE_SETTINGS")=="1":
                        subprocess.run(["import","-window",hex(root.winfo_id()),str(previews/f"{screen}-{name.replace(' ','-')}-{page+1}.png")],check=True,timeout=8)
                    if page+1<len(form.groups):form.bar.next.invoke()
                assert len(seen)==len(form.items),(name,"inaccessible widgets")
            root.quit()
        root.after(100,check)
        root.after(35000,lambda:(errors.append("UI timeout"),root.quit()))
        return root
    tk.Tk=new_root
    try:g["main"]()
    finally:tk.Tk=real
    assert not errors,errors
    print("System settings UI: all capability pages, dark/large theme, nonblocking queries and independent button bindings OK")
