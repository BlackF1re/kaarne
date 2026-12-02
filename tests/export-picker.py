import sys,runpy,tkinter as tk,tkinter.font as tf,subprocess
from tkinter import ttk
from pathlib import Path
from PIL import Image
out=Path(sys.argv[1]); prefix=sys.argv[2]
ns=runpy.run_path("data/poweroff-picker"); Picker=ns["Picker"]
r=tk.Tk(); w,h=r.winfo_screenwidth(),r.winfo_screenheight()
pw,ph=ns["preview_size"](w,h)
Picker.__init__.__globals__.update(W=w,H=h,PW=pw,PH=ph)
p=Picker(r);r.update()
def snap(n,name):
    r.update(); W,H=r.winfo_width(),r.winfo_height()
    ref=f"{prefix}-{n}.ppm"
    subprocess.run(["import","-window",hex(r.winfo_id()),"ppm:"+str(out/ref)],check=True)
    print("PAGE",name,W,H,ref,sep="\t",file=f)
    def rect(x,y,w,h,fill=255,border=0,stroke=0):
        print("RECT",x,y,w,h,0,fill,border,stroke,sep="\t",file=f)
    def txt(x,y,w,h,t,widget):
        font_name=widget.colors["secondary"] if getattr(widget,"_kaarne_slider",False) else ttk.Style(r).lookup(widget.winfo_class(),"font") if isinstance(widget,ttk.Widget) else widget.cget("font")
        font=tf.Font(font=font_name or "TkDefaultFont");a=font.actual();size=abs(a["size"])
        if a["size"]>0:size=round(size*float(r.tk.call("tk","scaling")))
        print("TEXT",x,y,w,h,size,0,1,int(a["weight"]=="bold"),a["family"].encode().hex(),t.encode().hex(),sep="\t",file=f)
    rect(0,0,W,H)
    def descendants(parent):
        for child in parent.winfo_children():
            if child.winfo_viewable():
                yield child
                yield from descendants(child)
    for c in descendants(r):
        x,y,cw,ch=c.winfo_rootx()-r.winfo_rootx(),c.winfo_rooty()-r.winfo_rooty(),c.winfo_width(),c.winfo_height()
        if getattr(c,"_kaarne_slider",False):
            xx,yy=c.coords(p.zoom.get());rect(x+16,y+yy-6,cw-32,12,210,100,1);rect(x+16,y+yy-5,max(1,xx-16),10,34);rect(x+xx-13,y+yy-13,26,26,255,100,2)
            txt(x,y,cw,30,c.caption+"  "+str(p.zoom.get())+"×",c)
        elif isinstance(c,tk.Canvas):
            rect(x,y,cw,ch,255,0,1)
            if p.source is not None:
                img=out/f"{prefix}-preview.png";p.rendered((pw,ph)).save(img)
                print("IMAGE",x+1,y+1,pw,ph,img,sep="\t",file=f)
        elif isinstance(c,(tk.Button,ttk.Button,tk.Label,ttk.Label)):
            if isinstance(c,(tk.Button,ttk.Button)):rect(x,y,cw,ch,255,90,2)
            txt(x,y,cw,ch,c.cget("text"),c)
    print("END",file=f)
with (out/f"{prefix}.tsv").open("w") as f:
    snap(1,"Выбор изображения выключения — пусто")
    p.source=Image.linear_gradient("L").resize((700,900));p.draw();snap(2,"Выбор изображения выключения — предпросмотр")
# Drive the Kaarne slider with actual X11
# events and confirm the variable moves while the mouse button is held.
r.update()
x,y=p.scale.coords(1);end,_=p.scale.coords(4)
ox,oy=p.scale.winfo_rootx(),p.scale.winfo_rooty()
subprocess.run(["xdotool","mousemove",str(ox+x),str(oy+y),"mousedown","1"],check=True);r.update()
subprocess.run(["xdotool","mousemove",str(ox+end),str(oy+y)],check=True);r.update()
assert p.zoom.get()>3.5,"Picker zoom thumb did not follow motion"
subprocess.run(["xdotool","mouseup","1"],check=True);r.update()
r.destroy()
