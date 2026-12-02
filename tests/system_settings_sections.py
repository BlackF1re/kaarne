"""Focused sections, Russian labels, and a real persisted theme selection."""
import os
import runpy
import tempfile
import time
from pathlib import Path
import tkinter as tk
from tkinter import ttk

with tempfile.TemporaryDirectory() as tmp:
    rootdir=Path(tmp)
    icons=rootdir/"data/icons/TestIcons"
    icons.mkdir(parents=True)
    (icons/"index.theme").write_text("[Icon Theme]\nName=TestIcons\nDirectories=\n")
    os.environ.update(XDG_CONFIG_HOME=str(rootdir/"config"),XDG_DATA_HOME=str(rootdir/"data"),
                      LANGUAGE="ru",KAARNE_SYSTEM_SETTINGS_CONTROL="0",KAARNE_BATTERY_POLICY_CONTROL="0")
    os.environ.pop("KAARNE_ICON_THEME",None)
    m=runpy.run_path("data/system-settings")
    assert m["tr"]("Icon theme")=="Тема пиктограмм"
    real=tk.Tk
    errors=[]
    def exercise(section,available):
        def factory(*args,**kwargs):
            root=real(*args,**kwargs)
            def fail(typ,value,tb):
                import traceback
                errors.append("".join(traceback.format_exception(typ,value,tb)))
                root.destroy()
            root.report_callback_exception=fail
            def descendants(w):
                for child in w.winfo_children():
                    if child.winfo_viewable():
                        yield child
                        yield from descendants(child)
            def check():
                assert root.title()=="Kaarne UI — "+m["tr"](section)
                # The standalone selector is deliberately not mapped on deep links.
                assert not any(isinstance(w,ttk.Combobox) and w.winfo_viewable() for w in root.winfo_children())
                if available:
                    root.update_idletasks()
                    form=next(w for w in descendants(root) if hasattr(w,"groups") and hasattr(w,"bar"))
                    assert form.groups, "Focused section did not lay out"
                    combo=next(w for w in descendants(root) if isinstance(w,ttk.Combobox) and "TestIcons" in w.cget("values"))
                    combo.set("TestIcons")
                    apply=next(w for w in descendants(root) if isinstance(w,ttk.Button) and w.cget("text")==m["tr"]("Apply"))
                    apply.invoke()
                    path=rootdir/"config/kaarne/icon-theme"
                    deadline=time.monotonic()+4
                    while time.monotonic()<deadline:
                        root.update()
                        if path.is_file() and not apply.instate(["disabled"]):break
                        time.sleep(.02)
                    assert path.read_text()=="TestIcons\n"
                else:
                    assert any(isinstance(w,tk.Label) and w.cget("text")==m["tr"]("This section is not available on this system.") for w in descendants(root))
                    assert not any(isinstance(w,ttk.Combobox) for w in descendants(root))
                root.destroy()
            root.after(100,check)
            root.after(8000,lambda:(errors.append("UI timeout"),root.destroy()))
            return root
        tk.Tk=factory
        try:m["main"](initial_page=section)
        finally:tk.Tk=real
        assert not errors,errors
    exercise("Icon theme",True)
    exercise("Battery",False)
print("Focused sections, localized navigation and persistent icon selection: OK")
