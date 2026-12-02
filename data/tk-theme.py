"""On-demand Tk design tokens shared by Kaarne companion applications."""
import os
import gettext
import shutil
import subprocess
from pathlib import Path
import tkinter as tk
from tkinter import ttk
from tkinter import font as tkfont
import math

tr=gettext.translation('kaarne',fallback=True).gettext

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
    try:
        config=Path(os.environ.get("XDG_CONFIG_HOME") or Path.home()/".config")/"kaarne/ui-font"
        value=config.read_text().splitlines()[0]
        if value and len(value.encode())<128:family=value
    except (OSError,IndexError,UnicodeError):pass
    body=(family,-round(24*scale)); secondary=(family,-round(20*scale)); title=(family,-round(32*scale),"bold")
    root.configure(bg=paper)
    root.option_add("*Font",body)
    root.option_add("*Background",paper)
    root.option_add("*Foreground",ink)
    root.option_add("*Entry.insertBackground",ink)
    colors=dict(paper=paper,surface=surface,line=line,control=control,muted=muted,disabled=disabled,action=action,ink=ink,body=body,secondary=secondary,title=title,scale=scale)
    root._kaarne_colors=colors
    install_controls(root,colors)
    return colors

# The controls mirror src/controls.c. Tk supplies focus, text input and
# widget state, not the platform's visual appearance. Nine-slice images
# are tiny and are created only in this short-lived process.
def rounded(root,w,h,r,fill,outline=None,stroke=0):
    image=tk.PhotoImage(master=root,width=w,height=h)
    def inside(x,y,inset):
        rr=max(0,r-inset)
        l,t=inset,inset
        right,bottom=w-inset,h-inset
        if not (l<=x<right and t<=y<bottom):return False
        dx=max(l+rr-x,0,x-(right-1-rr))
        dy=max(t+rr-y,0,y-(bottom-1-rr))
        return dx*dx+dy*dy<=rr*rr
    for y in range(h):
        x=0
        while x<w:
            if not inside(x,y,0):x+=1;continue
            color=fill if not stroke or inside(x,y,stroke) else outline
            a=x;x+=1
            while x<w and inside(x,y,0) and (fill if not stroke or inside(x,y,stroke) else outline)==color:x+=1
            image.put(color,to=(a,y,x,y+1))
    root._kaarne_images.append(image)
    return image

def glyph(root,kind,color,size=32):
    im=tk.PhotoImage(master=root,width=size,height=size)
    paths={"left":((20,8),(10,16),(20,24)),"right":((12,8),(22,16),(12,24)),
           "down":((7,12),(16,19),(25,12)),"check":((7,16),(13,22),(25,10)),
           "plus":((8,16),(24,16)),"minus":((8,16),(24,16))}
    lines=[paths[kind]]
    if kind=="plus":lines.append(((16,8),(16,24)))
    for points in lines:
        for (x,y),(xx,yy) in zip(points,points[1:]):
            for i in range(max(abs(xx-x),abs(yy-y))+1):
                steps=max(abs(xx-x),abs(yy-y),1)
                a=round((x+(xx-x)*i/steps)*size/32)
                b=round((y+(yy-y)*i/steps)*size/32)
                im.put(color,to=(max(0,a-1),max(0,b-1),min(size,a+2),min(size,b+2)))
    root._kaarne_images.append(im)
    return im

def install_controls(root,c):
    root._kaarne_images=[]
    root._kaarne_glyphs={k:glyph(root,k,c["ink"]) for k in ("left","right","down","check","plus","minus")}
    root._kaarne_disabled={k:glyph(root,k,c["disabled"]) for k in ("left","right","down","plus","minus")}
    paper,surface,ink,control,line,action,disabled=(c[k] for k in ("paper","surface","ink","control","line","action","disabled"))
    style=ttk.Style(root)
    style.theme_use("clam")
    style.configure(".",font=c["body"],background=paper,foreground=ink,fieldbackground=paper,
                    bordercolor=line,lightcolor=paper,darkcolor=paper,focuscolor=ink)
    def face(name,fill,r=16,stroke=2,edge=control):
        size=2*r+4
        normal=rounded(root,size,size,r,fill,edge,stroke)
        focus=rounded(root,size,size,r,fill,ink,3)
        down=rounded(root,size,size,r,action,ink,2)
        off=rounded(root,size,size,r,paper,line,stroke)
        style.element_create(name,"image",normal,("disabled",off),("pressed",down),("focus",focus),border=r,padding=0,sticky="nsew")
    face("Kaarne.Button",surface)
    face("Kaarne.Primary",action,edge=action)
    face("Kaarne.Quiet",paper,stroke=0)
    face("Kaarne.Field",paper)
    face("Kaarne.Choice",paper,r=12,stroke=1)
    face("Kaarne.Row",paper,r=8,stroke=0)
    face("Kaarne.SelectedRow",surface,r=8,stroke=0)
    pad=max(12,math.ceil((64-tkfont.Font(root=root,font=c["body"]).metrics("linespace"))/2))
    for name,element in (("TButton","Button"),("Primary.TButton","Primary"),("Quiet.TButton","Quiet"),
                         ("Icon.TButton","Field"),("Row.TButton","Row"),("Selected.Row.TButton","SelectedRow")):
        style.layout(name,[("Kaarne."+element,{"sticky":"nsew","children":[("Button.padding",{"sticky":"nsew","children":[("Button.label",{"sticky":"nsew"})]})]})])
        style.configure(name,padding=(16,pad),anchor="center")
        style.map(name,foreground=[("disabled",disabled),("pressed",paper)])
    style.configure("Primary.TButton",foreground=paper)
    style.map("Primary.TButton",foreground=[("disabled",disabled),("pressed",paper),("!disabled",paper)])
    style.configure("Icon.TButton",padding=(16,16))
    # Label images on the X11 Tk button use a disabled stipple. Keep the
    # disabled icon visually quiet without Tk adding a white checkerboard.
    style.layout("Inactive.Icon.TButton",style.layout("Icon.TButton"))
    style.configure("Inactive.Icon.TButton",padding=(16,16),foreground=disabled)
    style.configure("Primary.TButton",anchor="center")
    for name in ("Row.TButton","Selected.Row.TButton"):
        style.configure(name,anchor="w",padding=(16,0))
    style.layout("TEntry",[("Kaarne.Field",{"sticky":"nsew","children":[("Entry.padding",{"sticky":"nsew","children":[("Entry.textarea",{"sticky":"nsew"})]})]})])
    style.configure("TEntry",padding=(16,pad),insertcolor=ink,selectbackground=action,selectforeground=paper)
    style.map("TEntry",foreground=[("disabled",disabled),("!disabled",ink)])
    style.element_create("Kaarne.downarrow","image",root._kaarne_glyphs["down"],("disabled",root._kaarne_disabled["down"]),sticky="e")
    style.layout("TCombobox",[("Kaarne.Choice",{"sticky":"nsew","children":[("Kaarne.downarrow",{"side":"right","sticky":"e"}),("Combobox.padding",{"sticky":"nsew","children":[("Combobox.textarea",{"sticky":"nsew"})]})]})])
    style.configure("TCombobox",padding=(16,pad),insertcolor=ink,selectbackground=action,selectforeground=paper)
    style.map("TCombobox",foreground=[("disabled",disabled),("!disabled",ink)],fieldbackground=[("readonly",paper)])
    for name,radio in (("TCheckbutton",False),("TRadiobutton",True)):
        r=16 if radio else 8
        off=rounded(root,32,32,r,paper,control,2)
        on=rounded(root,32,32,r,paper if radio else action,control if radio else action,2)
        if radio:
            for y in range(8,24):
                dx=int(math.sqrt(max(0,8*8-(y-15.5)**2)))
                on.put(ink,to=(16-dx,y,16+dx,y+1))
        else:
            mark=glyph(root,"check",paper,24)
            on.tk.call(str(on),"copy",str(mark),"-to",4,4)
        indicator="Kaarne."+name+".indicator"
        style.element_create(indicator,"image",off,("selected",on),sticky="w")
        style.layout(name,[("Kaarne.Quiet",{"sticky":"nsew","children":[(name[1:]+".padding",{"sticky":"nsew","children":[(indicator,{"side":"left","sticky":"w"}),(name[1:]+".label",{"side":"left","sticky":"w"})]})]})])
        style.configure(name,padding=(16, max(0,(64-max(32,tkfont.Font(root=root,font=c["body"]).metrics("linespace")))//2)))
        style.map(name,foreground=[("disabled",disabled)])
    style.configure("TLabel",font=c["body"],anchor="w",justify="left")
    style.configure("TFrame",background=paper)

def icon_button(parent,kind,command):
    root=parent._root()
    b=ttk.Button(parent,image=root._kaarne_glyphs[kind],style="Icon.TButton",command=command,takefocus=True)
    b._kaarne_kind=kind;b._kaarne_command=command;b._kaarne_enabled=True
    return b

def set_icon_enabled(b,enabled):
    b._kaarne_enabled=enabled
    b.state(["!disabled" if enabled else "disabled"])
    root=b._root()
    b.configure(image=(root._kaarne_glyphs[b._kaarne_kind],"disabled",root._kaarne_disabled[b._kaarne_kind]),takefocus=enabled)

def header(parent,title,back):
    row=ttk.Frame(parent)
    icon_button(row,"left",back).pack(side="left")
    c=parent._root()._kaarne_colors
    label=tk.Label(row,textvariable=title,font=c["title"],anchor="w",bg=c["paper"],fg=c["ink"])
    label.pack(side="left",fill="both",expand=True,padx=(16,0))
    row.pack(fill="x",padx=24,pady=(8,8))
    return row

class PageBar(ttk.Frame):
    def __init__(self,parent,change):
        super().__init__(parent,height=64)
        self.pack_propagate(False)
        self.previous=icon_button(self,"left",lambda:change(-1))
        self.next=icon_button(self,"right",lambda:change(1))
        self.previous.pack(side="left");self.next.pack(side="right")
        self.label=ttk.Label(self,anchor="center")
        self.label.pack(fill="both",expand=True)
    def update_page(self,index,total):
        self.label.configure(text=f"{index+1} / {total}")
        set_icon_enabled(self.previous,index>0)
        set_icon_enabled(self.next,index+1<total)

def padding(value):
    if isinstance(value,(tuple,list)):return sum(int(x) for x in value)
    return 2*int(value or 0)

class PagedForm(ttk.Frame):
    """Discrete pages of real widgets. Variables survive page changes.
    Never use a scroll canvas or split a control across a page boundary."""
    def __init__(self,parent):
        super().__init__(parent)
        self.content=ttk.Frame(self)
        self.content.pack_propagate(False)
        self.content.place(x=0,y=0,relwidth=1,relheight=1)
        self.bar=PageBar(self,self.move)
        self.index=0;self.groups=[];self.items=None;self.pending=None;self.running=False
        self.bind("<Configure>",self.schedule)
        self.bind("<Map>",self.schedule)
        self.content.bind("<Map>",lambda e:self.schedule())
    def schedule(self,event=None):
        if self.pending is None and not self.running:self.pending=self.after_idle(self.reflow)
    def reflow(self):
        self.pending=None
        if self.running or not self.winfo_viewable():return
        width,height=self.winfo_width(),self.winfo_height()
        if width<160 or height<100:return
        self.running=True
        try:
            if self.items is None:
                self.items=[]
                for w in self.content.pack_slaves():
                    info=w.pack_info();info.pop("in",None)
                    self.items.append((w,info))
            for w,_ in self.items:
                if getattr(w,"_kaarne_wrap",False):w.configure(wraplength=max(80,width-16))
            self.update_idletasks()
            def extent(item):
                w,info=item
                return w.winfo_reqheight()+padding(info.get("pady"))+padding(info.get("ipady"))
            total=sum(map(extent,self.items))
            budget=height if total<=height else max(64,height-72)
            groups=[[]];used=0;i=0
            while i<len(self.items):
                item=self.items[i];chunk=[item];i+=1
                if getattr(item[0],"_kaarne_keep_next",False) and i<len(self.items):
                    if extent(item)+extent(self.items[i])<=budget:
                        chunk.append(self.items[i]);i+=1
                need=sum(map(extent,chunk))
                if used and used+need>budget:groups.append([]);used=0
                groups[-1].extend(chunk);used+=need
            self.groups=groups
            self.index=min(self.index,len(groups)-1)
            self.render()
        finally:self.running=False
    def render(self):
        for w,_ in self.items or ():w.pack_forget()
        many=len(self.groups)>1
        self.content.place_configure(relheight=1,height=-72 if many else 0)
        if many:self.bar.place(relx=0,rely=1,relwidth=1,y=-64,height=64)
        else:self.bar.place_forget()
        if self.groups:
            for w,info in self.groups[self.index]:w.pack(**info)
        self.bar.update_page(self.index,max(1,len(self.groups)))
    def move(self,delta):
        index=max(0,min(self.index+delta,len(self.groups)-1))
        if index!=self.index:self.index=index;self.render()
    def reset(self):
        self.index=0
        if self.winfo_viewable():self.reflow()
        else:self.schedule()

class PagedList(ttk.Frame):
    """A single selection list with fixed 64px rows and discrete pages."""
    def __init__(self,parent,rows=3,command=None):
        super().__init__(parent,height=rows*64+72)
        self.pack_propagate(False)
        self.values=[];self.selected=None;self.index=0;self.rows=rows;self.command=command
        self.pending=None;self.buttons=[]
        self.bar=PageBar(self,self.move)
        self.body=ttk.Frame(self);self.body.pack(fill="both",expand=True)
        body=self.body
        for i in range(rows):
            b=ttk.Button(body,style="Row.TButton",compound="right",command=lambda i=i:self.pick(i))
            b.place(x=0,y=i*64,relwidth=1,height=64)
            self.buttons.append(b)
        self.bind("<Configure>",lambda e:self.schedule())
        self.schedule()
    def size(self):return len(self.values)
    def curselection(self):return () if self.selected is None else (self.selected,)
    def delete(self,first,last=None):
        if first==0 and last=="end":self.values.clear();self.selected=None;self.index=0
        else:raise ValueError("PagedList supports clearing the list")
        self.schedule()
    def insert(self,index,value):
        if index!="end":raise ValueError("PagedList supports appending")
        self.values.append(str(value));self.schedule()
    def selection_set(self,index):
        if 0<=index<len(self.values):
            self.selected=index;self.index=index//self.rows;self.schedule()
    def schedule(self):
        if self.pending is None:self.pending=self.after_idle(self.render)
    def render(self):
        self.pending=None
        pages=max(1,(len(self.values)+self.rows-1)//self.rows)
        self.index=max(0,min(self.index,pages-1))
        if pages>1:self.bar.pack(side="bottom",fill="x",pady=(8,0),before=self.body)
        else:self.bar.pack_forget()
        if isinstance(self.master.master,PagedForm):
            height=max(64,min(self.rows,len(self.values))*64)+(72 if pages>1 else 0)
            if int(self.cget("height"))!=height:
                self.configure(height=height);self.master.master.schedule()
        root=self._root();font=tkfont.Font(root=root,font=root._kaarne_colors["body"])
        for i,b in enumerate(self.buttons):
            n=self.index*self.rows+i
            if n>=len(self.values):b.place_forget();continue
            value=self.values[n]
            width=max(40,self.winfo_width()-80)
            if font.measure(value)>width:
                lo,hi=0,len(value)
                while lo<hi:
                    mid=(lo+hi+1)//2
                    if font.measure(value[:mid]+"…")<=width:lo=mid
                    else:hi=mid-1
                value=value[:lo]+"…"
            chosen=n==self.selected
            b.configure(text=value,style="Selected.Row.TButton" if chosen else "Row.TButton",
                        image=root._kaarne_glyphs["check"] if chosen else "")
            b.place(x=0,y=i*64,relwidth=1,height=64)
        self.bar.update_page(self.index,pages)
    def move(self,delta):
        self.index+=delta;self.render()
    def pick(self,local):
        n=self.index*self.rows+local
        if n>=len(self.values):return
        self.selected=n;self.render()
        self.event_generate("<<ListboxSelect>>")
        if self.command:self.command(n)

def paged_list(parent,colors,height=3):
    count=3 if parent.winfo_screenheight()>=900 else 2
    listing=PagedList(parent,min(height,count))
    return listing,listing

class Choice(ttk.Combobox):
    """The standard entry semantics with a Kaarne paged option popup."""
    def __init__(self,*args,**kw):
        super().__init__(*args,**kw)
        self.popup=None
        self.bind("<ButtonPress-1>",self.press)
        self.bind("<Alt-Down>",self.open)
        self.bind("<F4>",self.open)
        self.bind("<Return>",self.key_open)
        self.bind("<space>",self.key_open)
        self.bind("<Destroy>",lambda e:self.dismiss() if e.widget is self else None)
    def press(self,e):
        if self.instate(["disabled"]):return "break"
        if self.instate(["readonly"]) or e.x>=self.winfo_width()-48:
            self.focus_set();self.open();return "break"
    def key_open(self,e):
        if self.instate(["readonly"]):return self.open()
    def dismiss(self):
        popup=self.popup;self.popup=None
        if popup is not None and popup.winfo_exists():
            if popup.grab_current()==popup:popup.grab_release()
            popup.destroy()
    def open(self,event=None):
        if self.instate(["disabled"]):return "break"
        if self.popup is not None:self.dismiss();return "break"
        post=self.cget("postcommand")
        if post:self.tk.call("eval",post)
        values=tuple(self.cget("values"))
        if not values:return "break"
        root=self.winfo_toplevel();root.update_idletasks()
        width=min(max(240,self.winfo_width()),root.winfo_screenwidth()-16)
        x=max(8,min(self.winfo_rootx(),root.winfo_screenwidth()-width-8))
        below=root.winfo_screenheight()-self.winfo_rooty()-self.winfo_height()-8
        above=self.winfo_rooty()-8
        count=max(1,min(5,len(values),(max(below,above)-80)//64))
        height=count*64+80
        y=self.winfo_rooty()+self.winfo_height() if below>=height else max(8,self.winfo_rooty()-height)
        popup=tk.Toplevel(root);self.popup=popup
        popup.overrideredirect(True);popup.transient(root)
        c=self._root()._kaarne_colors
        popup.configure(bg=c["control"],padx=1,pady=1)
        popup.geometry(f"{width}x{height}+{x}+{y}")
        def select(index):
            self.current(index);self.dismiss();self.focus_set();self.event_generate("<<ComboboxSelected>>")
        listing=PagedList(popup,count,select);listing.pack(fill="both",expand=True,padx=4,pady=3)
        for value in values:listing.insert("end",value)
        if self.current()>=0:listing.selection_set(self.current())
        def outside(e):
            if not (x<=e.x_root<x+width and y<=e.y_root<y+height):
                self.dismiss();self.focus_set();return "break"
        popup.bind("<ButtonRelease-1>",outside)
        popup.bind("<Escape>",lambda e:(self.dismiss(),self.focus_set(),"break")[-1])
        popup.bind("<Page_Up>",lambda e:listing.move(-1))
        popup.bind("<Page_Down>",lambda e:listing.move(1))
        popup.update_idletasks();popup.grab_set();listing.buttons[0].focus_set()
        return "break"

class Stepper(ttk.Frame):
    def __init__(self,parent,*,textvariable,from_,to,increment=1,**kw):
        super().__init__(parent,height=64)
        self.pack_propagate(False)
        self.variable=textvariable;self.minimum=from_;self.maximum=to;self.increment=increment
        self.minus=icon_button(self,"minus",lambda:self.step(-1));self.minus.pack(side="left")
        self.plus=icon_button(self,"plus",lambda:self.step(1));self.plus.pack(side="right")
        ttk.Label(self,textvariable=self.variable,anchor="center").pack(fill="both",expand=True)
        self.trace=self.variable.trace_add("write",self.refresh)
        self.bind("<Destroy>",self.cleanup)
        self.refresh()
    def get(self):return str(self.variable.get())
    def set(self,value):self.variable.set(int(value))
    def step(self,delta):
        self.set(max(self.minimum,min(self.maximum,self.variable.get()+delta*self.increment)))
    def refresh(self,*args):
        set_icon_enabled(self.minus,self.variable.get()>self.minimum)
        set_icon_enabled(self.plus,self.variable.get()<self.maximum)
    def cleanup(self,e):
        if e.widget is self:self.variable.trace_remove("write",self.trace)


def dialog(parent,title,*,editable=False):
    """A themed transient. Text input keeps the independent X11 keyboard
    usable (no application grab); disable parent widgets for that case."""
    root=parent._root();c=root._kaarne_colors
    win=tk.Toplevel(parent);win.title(title);win.transient(parent);win.configure(bg=c["paper"])
    win.resizable(True,True)
    width=min(640,win.winfo_screenwidth()-32);height=min(620,win.winfo_screenheight()-80)
    win.geometry(f"{width}x{height}+{max(0,(win.winfo_screenwidth()-width)//2)}+{max(0,(win.winfo_screenheight()-height)//2)}")
    previous=parent.focus_get()
    enabled=[]
    def disable(w):
        for child in w.winfo_children():
            if child is win:continue
            if isinstance(child,ttk.Widget) and child.winfo_class() in ("TButton","TEntry","TCombobox","TCheckbutton","TRadiobutton") and not child.instate(["disabled"]):
                child.state(["disabled"]);enabled.append(child)
            disable(child)
    disable(parent)
    win._kaarne_heading=tk.StringVar(master=win,value=title)
    header(win,win._kaarne_heading,win.destroy)
    win.protocol("WM_DELETE_WINDOW",win.destroy)
    win.bind("<Escape>",lambda e:(win.destroy(),"break")[-1])
    previous_escape=parent.bind("<Escape>")
    previous_close=parent.protocol("WM_DELETE_WINDOW")
    parent.bind("<Escape>",lambda e:(win.destroy(),"break")[-1])
    parent.protocol("WM_DELETE_WINDOW",win.destroy)
    result=[None]
    def finish(value):
        result[0]=value;win.destroy()
    def wait():
        win.update_idletasks()
        if not editable:win.grab_set()
        parent.wait_window(win)
        if parent.winfo_exists():
            parent.tk.call("bind",str(parent),"<Escape>",previous_escape)
            parent.protocol("WM_DELETE_WINDOW",previous_close)
        for child in enabled:
            if child.winfo_exists():child.state(["!disabled"])
        if previous and previous.winfo_exists():previous.focus_set()
        return result[0]
    return win,finish,wait

def ask_text(parent,title,prompt,*,secret=False):
    win,finish,wait=dialog(parent,title,editable=True)
    c=parent._root()._kaarne_colors
    win.geometry(f"{min(640,win.winfo_screenwidth()-32)}x340")
    ttk.Label(win,text=prompt,wraplength=min(580,win.winfo_screenwidth()-80)).pack(fill="x",padx=24,pady=8)
    value=tk.StringVar(master=win)
    field=ttk.Entry(win,textvariable=value,show="*" if secret else "")
    field.pack(fill="x",padx=24,pady=8)
    ttk.Button(win,text=tr("Apply"),style="Primary.TButton",command=lambda:finish(value.get())).pack(fill="x",padx=24,pady=8)
    field.bind("<Return>",lambda e:finish(value.get()))
    field.focus_set()
    return wait()

def confirm(parent,title,prompt):
    win,finish,wait=dialog(parent,title)
    win.geometry(f"{min(640,win.winfo_screenwidth()-32)}x300")
    ttk.Label(win,text=prompt,wraplength=min(580,win.winfo_screenwidth()-80)).pack(fill="x",padx=24,pady=12)
    row=ttk.Frame(win);row.pack(fill="x",padx=24,pady=8)
    ttk.Button(row,text=tr("Cancel"),command=lambda:finish(False)).pack(side="left",fill="x",expand=True,padx=(0,4))
    ttk.Button(row,text=tr("Confirm"),style="Primary.TButton",command=lambda:finish(True)).pack(side="right",fill="x",expand=True,padx=(4,0))
    return bool(wait())

def choose_file(parent,title,extensions):
    win,finish,wait=dialog(parent,title,editable=True)
    directory=Path.home()
    location=tk.StringVar(master=win,value=str(directory))
    error=tk.StringVar(master=win)
    row=ttk.Frame(win);row.pack(fill="x",padx=24,pady=(0,8))
    field=ttk.Entry(row,textvariable=location);field.pack(side="left",fill="x",expand=True)
    def up():
        show(directory.parent)
    icon_button(row,"left",up).pack(side="right",padx=(8,0))
    ttk.Label(win,textvariable=error,wraplength=min(580,win.winfo_screenwidth()-80)).pack(fill="x",padx=24)
    count=max(1,min(4,(win.winfo_screenheight()-380)//64))
    listing=PagedList(win,count);listing.pack(fill="x",padx=24,pady=8)
    choices=[]
    def show(path):
        nonlocal directory
        try:
            path=Path(path).expanduser()
            if path.is_file():
                if path.suffix.lower() in extensions:finish(str(path));return
                raise ValueError(tr("Unsupported file type"))
            entries=[p for p in path.iterdir() if p.is_dir() or p.suffix.lower() in extensions]
            entries.sort(key=lambda p:(not p.is_dir(),p.name.casefold()))
            directory=path;location.set(str(path));error.set("")
            choices[:]=entries;listing.delete(0,"end")
            for p in entries:listing.insert("end",p.name+("/" if p.is_dir() else ""))
        except (OSError,ValueError) as exc:error.set(str(exc)[:240])
    def select():
        selected=listing.curselection()
        show(choices[selected[0]] if selected else location.get())
    field.bind("<Return>",lambda e:show(location.get()))
    ttk.Button(win,text=tr("Open"),style="Primary.TButton",command=select).pack(fill="x",padx=24,pady=8)
    show(directory)
    return wait()

def choose_image(parent):
    return choose_file(parent,tr("Choose image"),{".png",".jpg",".jpeg",".webp",".bmp",".gif",".tif",".tiff"})

class Slider(tk.Canvas):
    """64px touch target, native-style 12px track and 26px circular thumb."""
    _kaarne_slider=True
    def __init__(self,parent,*,variable,from_,to,length,label):
        c=parent._root()._kaarne_colors
        super().__init__(parent,width=length,height=96,bg=c["paper"],highlightthickness=0,takefocus=True)
        self.variable=variable;self.minimum=from_;self.maximum=to;self.caption=label;self.colors=c
        self.active=False
        self.bind("<Configure>",lambda e:self.draw())
        self.bind("<ButtonPress-1>",self.press)
        self.bind("<B1-Motion>",self.motion)
        self.bind("<ButtonRelease-1>",self.release)
        self.bind("<Left>",lambda e:self.change(-.1))
        self.bind("<Right>",lambda e:self.change(.1))
        self.bind("<FocusIn>",lambda e:self.draw());self.bind("<FocusOut>",lambda e:self.draw())
        self.trace=variable.trace_add("write",lambda *a:self.draw())
        self.bind("<Destroy>",self.cleanup)
    def coords(self,value):
        w=max(self.winfo_width(),int(self.cget("width")))
        return 16+round((w-32)*(float(value)-self.minimum)/(self.maximum-self.minimum)),64
    def draw(self):
        self.delete("all");c=self.colors
        w=max(self.winfo_width(),int(self.cget("width")))
        x,y=self.coords(self.variable.get())
        if self.focus_get() is self:self.create_rectangle(2,34,w-2,94,outline=c["ink"],width=2)
        self.create_text(16,15,text=self.caption,anchor="w",font=c["secondary"],fill=c["ink"])
        self.create_text(w-16,15,text=f"{self.variable.get():.1f}×",anchor="e",font=c["secondary"],fill=c["ink"])
        self.create_line(16,y,w-16,y,fill=c["control"],width=12,capstyle="round")
        self.create_line(16,y,max(16,x),y,fill=c["action"],width=10,capstyle="round")
        self.create_oval(x-13,y-13,x+13,y+13,fill=c["paper"],outline=c["control"],width=2)
    def update_value(self,e):
        w=max(self.winfo_width(),int(self.cget("width")))
        v=self.minimum+(self.maximum-self.minimum)*max(0,min(1,(e.x-16)/max(1,w-32)))
        self.variable.set(round(v,1))
    def press(self,e):
        if e.y>=32:self.active=True;self.focus_set();self.update_value(e)
    def motion(self,e):
        if self.active:self.update_value(e)
    def release(self,e):
        if self.active:self.update_value(e)
        self.active=False
    def change(self,delta):
        self.variable.set(round(max(self.minimum,min(self.maximum,self.variable.get()+delta)),1))
    def cleanup(self,e):
        if e.widget is self:self.variable.trace_remove("write",self.trace)

class UsageBar(tk.Canvas):
    def __init__(self,parent):
        self.colors=parent._root()._kaarne_colors
        super().__init__(parent,height=48,bg=self.colors["paper"],highlightthickness=0)
        self.value=None
        self.bind("<Configure>",lambda e:self.draw())
    def set(self,value):self.value=value;self.draw()
    def draw(self):
        self.delete("all")
        if self.value is None:return
        c=self.colors;w=max(1,self.winfo_width())
        self.create_rectangle(1,2,w-1,24,outline=c["control"],fill=c["surface"])
        if self.value:self.create_rectangle(2,3,2+(w-4)*self.value/100,23,outline="",fill=c["action"])
        self.create_text(w/2,36,text=f"{self.value}%",font=c["secondary"],fill=c["ink"])
