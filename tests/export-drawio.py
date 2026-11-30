import sys, io, base64, xml.etree.ElementTree as E
from pathlib import Path
from PIL import Image
out=Path(sys.argv[1]); rev=sys.argv[2]
doc=E.Element("mxfile",host="app.diagrams.net",agent="Kaarne source export",version="24.7.17")
def gray(v):
    return "#"+("%02x"%max(0,min(255,int(v))))*3
def embedded(path):
    with Image.open(path) as im:
        b=io.BytesIO(); im.save(b,format="PNG")
    return "data:image/png,"+base64.b64encode(b.getvalue()).decode()
def page(name,w,h):
    d=E.SubElement(doc,"diagram",name=name,id="p"+str(len(doc)))
    m=E.SubElement(d,"mxGraphModel",dx="1000",dy="1000",grid="0",guides="1",page="1",pageScale="1",pageWidth=str(w),pageHeight=str(h),background="#ffffff")
    root=E.SubElement(m,"root")
    E.SubElement(root,"mxCell",id="0")
    E.SubElement(root,"mxCell",id="1",value="Редактируемые элементы",parent="0")
    E.SubElement(root,"mxCell",id="2",value="Эталонный снимок X11 (скрытый)",parent="0",visible="0")
    return root
def cell(root,x,y,w,h,style,value="",parent="1"):
    c=E.SubElement(root,"mxCell",id=str(len(root)+1),value=value,style=style,vertex="1",parent=parent)
    E.SubElement(c,"mxGeometry",x=str(x),y=str(y),width=str(w),height=str(h),**{"as":"geometry"})
def pic(root,x,y,w,h,path,parent="1"):
    cell(root,x,y,w,h,"shape=image;imageAspect=0;image="+embedded(path)+";"+("locked=1;" if parent=="2" else ""),parent=parent)
def rect(root,x,y,w,h,rad,fill,border,stroke):
    if w<=0 or h<=0:return
    def one(x,y,w,h,r,c):
        cell(root,x,y,w,h,f"rounded={int(r>0)};absoluteArcSize=1;arcSize={2*max(0,r)};fillColor={gray(c)};strokeColor=none;")
    if stroke:
        one(x,y,w,h,rad,border)
        if w>2*stroke and h>2*stroke:one(x+stroke,y+stroke,w-2*stroke,h-2*stroke,rad-stroke,fill)
    else:one(x,y,w,h,rad,fill)
def txt(root,x,y,w,h,size,color,center,bold,family,value):
    cell(root,x,y,w,h,f"text;html=0;whiteSpace=nowrap;overflow=hidden;spacing=0;verticalAlign=middle;align={'center' if center else 'left'};fontSize={size};fontColor={gray(color)};fontStyle={bold};fontFamily={family};fillColor=none;strokeColor=none;",value)
def path(root,color,width,pts):
    c=E.SubElement(root,"mxCell",id=str(len(root)+1),edge="1",parent="1",style=f"edgeStyle=none;rounded=0;strokeColor={gray(color)};strokeWidth={width};startArrow=none;endArrow=none;")
    g=E.SubElement(c,"mxGeometry",relative="1",**{"as":"geometry"})
    for key,p in (("sourcePoint",pts[0]),("targetPoint",pts[-1])):
        E.SubElement(g,"mxPoint",x=str(p[0]),y=str(p[1]),**{"as":key})
    if len(pts)>2:
        a=E.SubElement(g,"Array",**{"as":"points"})
        for p in pts[1:-1]:E.SubElement(a,"mxPoint",x=str(p[0]),y=str(p[1]))
root=page("00 — О файле",758,1024)
txt(root,36,40,686,70,32,0,0,1,"DejaVu Sans","Kaarne — макеты интерфейса")
for i,line in enumerate(["Исходный коммит: "+rev[:12],"Геометрия и текст получены из реальных функций отрисовки.","Разрешения: 758×1024 и 1024×758.","Слой 1 — редактируемые фигуры, текст, линии и изображения.","Слой 2 — снимок X11 для точной визуальной сверки.","Открой слои: Вид → Слои (Ctrl+Shift+L).","Шрифты и сглаживание draw.io могут отличаться от Xft.","Данные приложений и системных индикаторов демонстрационные.","Внешние системные диалоги не являются окнами Kaarne."]):
    txt(root,36,140+i*46,686,42,17,35,0,0,"DejaVu Sans",line)
count=0
for size in ("758x1024","1024x758"):
    for kind in ("shell","lock","saver","picker"):
        for line in (out/f"{size}-{kind}.tsv").read_text().splitlines():
            a=line.split("\t"); tag=a[0]
            if tag=="PAGE":
                name,w,h,ref=a[1:]; w,h=int(w),int(h);root=page(f"{size} — {name}",w,h);count+=1
            elif tag=="RECT":rect(root,*map(int,a[1:]))
            elif tag=="TEXT":txt(root,*map(int,a[1:9]),bytes.fromhex(a[9]).decode(),bytes.fromhex(a[10]).decode())
            elif tag=="PATH":path(root,int(a[1]),int(a[2]),[tuple(map(int,p.split(","))) for p in a[3:]])
            elif tag=="IMAGE":pic(root,*map(int,a[1:5]),Path(a[5]))
            elif tag=="END":
                with Image.open(out/ref) as im:assert im.size==(w,h),(ref,im.size,w,h)
                pic(root,0,0,w,h,out/ref,"2")
assert count>=100,count
E.ElementTree(doc).write(out/"kaarne.drawio",encoding="utf-8",xml_declaration=True)
print("Exported",count,"source-rendered states + index")
