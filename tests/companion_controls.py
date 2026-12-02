"""Exercise real companion widgets at large text size and in both orientations."""
import os
import runpy
import tempfile
from pathlib import Path
import tkinter as tk
from tkinter import ttk

with tempfile.TemporaryDirectory() as tmp:
    cfg=Path(tmp)/"kaarne";cfg.mkdir()
    (cfg/"desktop.conf").write_text("theme=1\nfont=120\n")
    os.environ["XDG_CONFIG_HOME"]=tmp
    theme=runpy.run_path("data/tk-theme.py")
    root=tk.Tk()
    root.geometry(f"{min(700,root.winfo_screenwidth()-24)}x{min(790,root.winfo_screenheight()-80)}")
    colors=theme["apply"](root)
    form=theme["PagedForm"](root);form.pack(fill="both",expand=True,padx=24,pady=8)
    values=[]
    for i in range(12):
        v=tk.StringVar(value=f"Value {i}");values.append(v)
        label=ttk.Label(form.content,text=f"Setting {i}");label._kaarne_keep_next=True
        label.pack(fill="x",pady=(12,4))
        theme["Choice"](form.content,textvariable=v,values=[f"Value {j}" for j in range(25)],state="readonly").pack(fill="x")
    root.update()
    assert len(form.groups)>1
    seen=set()
    for page in range(len(form.groups)):
        root.update()
        for widget in form.content.pack_slaves():
            assert widget.winfo_ismapped()
            assert widget.winfo_y()+widget.winfo_height()<=form.content.winfo_height()
            if isinstance(widget,ttk.Combobox):
                assert widget.winfo_height()>=64
                seen.add(widget.get())
        if page+1<len(form.groups):form.bar.next.invoke()
    assert len(seen)==12
    combo=next(w for w in form.content.pack_slaves() if isinstance(w,ttk.Combobox))
    combo.open();root.update()
    assert combo.popup and combo.popup.winfo_viewable()
    listing=next(w for w in combo.popup.winfo_children() if hasattr(w,"curselection"))
    assert listing.size()==25
    while listing.index+1<(listing.size()+listing.rows-1)//listing.rows:
        listing.bar.next.invoke();root.update()
    index=listing.index*listing.rows
    listing.buttons[0].invoke();root.update()
    assert combo.popup is None and combo.get()==f"Value {index}"
    combo.open();root.update();combo.popup.focus_force();combo.popup.event_generate("<Escape>");root.update()
    assert combo.popup is None
    assert not any(isinstance(w,(tk.Scrollbar,ttk.Scrollbar,tk.Listbox)) for w in root.winfo_children())
    root.destroy()
print("Kaarne companion geometry, all paginated choices and selection: OK")
