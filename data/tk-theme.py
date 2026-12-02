"""On-demand Tk design tokens shared by Kaarne companion applications."""
import os
import shutil
import subprocess
from pathlib import Path
import tkinter as tk
from tkinter import ttk

def preferences():
    base=Path(os.environ.get("XDG_CONFIG_HOME") or Path.home()/".config")
    try:return dict(line.split("=",1) for line in (base/"kaarne/desktop.conf").read_text().splitlines() if "=" in line)
    except (OSError,UnicodeError):return {}

def keyboard_focus(root):
    executable=shutil.which("kaarne-keyboard")
    if executable is None:
        return
    owner=None

    def update(widget):
        nonlocal owner
        editable=widget is not None and widget.winfo_exists() and widget.winfo_class() in ("Entry","TEntry","Text","Spinbox","TSpinbox","TCombobox")
        if editable and str(widget.cget("state")) not in ("disabled","readonly"):
            new=widget.winfo_toplevel().winfo_id()
            subprocess.run((executable,"--show-for",str(new)),check=False)
            owner=new
        elif owner is not None:
            subprocess.run((executable,"--hide-for",str(owner)),check=False)
            owner=None

    def focus(_):
        root.after_idle(lambda:update(root.focus_get()))

    def click(event):
        widget=event.widget
        root.after_idle(lambda:update(widget))

    root.bind_all("<FocusIn>",focus,add="+")
    root.bind_all("<FocusOut>",focus,add="+")
    root.bind_all("<ButtonRelease-1>",click,add="+")

def apply(root):
    keyboard_focus(root)
    # Pixel-based typography, shared with the native Kaarne design tokens.
    prefs=preferences()
    try: scale=max(85,min(120,int(prefs.get("font","100"))))/100
    except ValueError: scale=1
    dark=prefs.get("theme")=="1"; mono=prefs.get("theme")=="2"
    paper,surface,line,control,muted,disabled,action,ink=("#000000","#222222","#444444","#888888","#bbbbbb","#666666","#dddddd","#ffffff") if dark else ("#ffffff","#eeeeee","#cccccc","#777777","#555555","#999999","#222222","#000000")
    if mono: surface=line=paper; control=muted=disabled=action=ink
    family="DejaVu Sans"
    body=(family,-round(24*scale)); secondary=(family,-round(20*scale)); title=(family,-round(32*scale),"bold")
    root.configure(bg=paper)
    root.option_add("*Font",body)
    root.option_add("*Background",paper)
    root.option_add("*Foreground",ink)
    root.option_add("*Listbox.selectBackground",action)
    root.option_add("*Listbox.selectForeground",paper)
    root.option_add("*TCombobox*Listbox.font",body)
    root.option_add("*TCombobox*Listbox.selectBorderWidth",max(12,(64-round(28*scale))//2))
    root.option_add("*TCombobox.height",6)
    root.option_add("*TCombobox*Listbox.borderWidth",2)
    root.option_add("*TCombobox*Listbox.relief","solid")
    style=ttk.Style(root);style.theme_use("clam")
    style.configure(".",font=body,background=paper,foreground=ink,fieldbackground=paper,bordercolor=line,lightcolor=paper,darkcolor=paper,focuscolor=ink)
    style.configure("TButton",padding=(16,max(12,(64-round(32*scale))//2)),background=paper,borderwidth=2)
    style.map("TButton",background=[("pressed",action),("active",paper)],foreground=[("disabled",disabled),("pressed",paper)])
    style.configure("TCombobox",padding=(12,max(12,(64-round(28*scale))//2)),arrowsize=24,borderwidth=1,relief="solid")
    style.configure("Vertical.TScrollbar",width=32,arrowsize=24)
    style.map("TCombobox",fieldbackground=[("readonly",paper)],foreground=[("disabled",disabled),("readonly",ink)],bordercolor=[("focus",ink),("!focus",control)],arrowcolor=[("disabled",disabled),("!disabled",ink)])
    style.configure("TEntry",padding=(12,max(12,(64-round(28*scale))//2)))
    style.configure("TLabel",font=body)
    style.configure("TNotebook",background=paper,borderwidth=0)
    style.configure("TNotebook.Tab",font=secondary,padding=(12,12),background=surface)
    style.map("TNotebook.Tab",background=[("selected",action),("active",surface)],foreground=[("selected",paper)])
    root.option_add("*Listbox.font",body)
    root.option_add("*Listbox.background",paper)
    root.option_add("*Listbox.foreground",ink)
    root.option_add("*Entry.insertBackground",ink)
    root.option_add("*Button.activeBackground",action)
    root.option_add("*Button.activeForeground",paper)
    root.option_add("*Button.background",surface)
    root.option_add("*Button.foreground",ink)
    root.option_add("*Button.highlightColor",ink)
    root.option_add("*Scale.troughColor",surface)
    root.option_add("*Scale.activeBackground",surface)
    root.option_add("*Scale.highlightColor",ink)
    return dict(paper=paper,surface=surface,line=line,control=control,muted=muted,disabled=disabled,action=action,ink=ink,body=body,secondary=secondary,title=title,scale=scale)

def scroll_list(parent, colors, **kw):
    frame=ttk.Frame(parent)
    rows=tk.Listbox(frame,exportselection=False,highlightthickness=2,
                    highlightcolor=colors["ink"],highlightbackground=colors["control"],
                    selectbackground=colors["action"],selectforeground=colors["paper"],**kw)
    bar=ttk.Scrollbar(frame,command=rows.yview,orient="vertical")
    rows.configure(yscrollcommand=bar.set)
    bar.pack(side="right",fill="y");rows.pack(side="left",fill="both",expand=True)
    return frame,rows
