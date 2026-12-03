from pathlib import Path
import sys
s=Path(sys.argv[1]).read_text()
def rep(a,b):
    global s
    if s.count(a)!=1: raise RuntimeError("Trace anchor: "+a[:90])
    s=s.replace(a,b)
rep('#include "kaarne/ui.h"', '#include "kaarne/ui.h"\n#include "export-trace.h"')
rep('    if(!good(r))return;\n    stroke=max(0,min(stroke,min(r.w,r.h)/2));','    if(!good(r))return;\n    trace_surface(c,r,radius,f,border,stroke);\n    stroke=max(0,min(stroke,min(r.w,r.h)/2));')
rep('void ku_clear(KuCanvas *c,KuRect r){fill(c,r,0,KU_PAPER);}','void ku_clear(KuCanvas *c,KuRect r){trace_surface(c,r,0,KU_PAPER,KU_PAPER,0);fill(c,r,0,KU_PAPER);}')
s=s.replace('    GlyphBatch batch={0};\n    for(size_t i=0;i<n;){','    GlyphBatch batch={0};\n    size_t emitted=0;\n    for(size_t i=0;i<n;){',1)
rep('        glyph(c,f,col,cp,&x,y,&batch);used+=w;','        glyph(c,f,col,cp,&x,y,&batch);used+=w;emitted=i;')
rep('    if(cut&&ell<=r.w)glyph(c,f,col,0x2026,&x,y,&batch);\n    flush(c,col,&batch);','    if(cut&&ell<=r.w)glyph(c,f,col,0x2026,&x,y,&batch);\n    flush(c,col,&batch);\n    trace_text(c,r,f,col,s,emitted,cut&&ell<=r.w,center&&!cut);')
rep('    if((flags&KU_FOCUSED)&&!(flags&KU_UNAVAILABLE))\n        fill(c,(KuRect){area.x+cw-scroll,area.y+8,2,max(1,area.h-16)},0,KU_INK);','    trace_text(c,area,KU_BODY,col,s,n,0,0);\n    if((flags&KU_FOCUSED)&&!(flags&KU_UNAVAILABLE)){\n        KuRect cursor_rect={area.x+cw-scroll,area.y+8,2,max(1,area.h-16)};\n        trace_surface(c,cursor_rect,0,KU_INK,KU_INK,0);fill(c,cursor_rect,0,KU_INK);\n    }')
rep('    XDrawLines(c->display,c->drawable,c->gc,points,(int)n,CoordModeOrigin);','    trace_path(c,points,(int)n,col);\n    XDrawLines(c->display,c->drawable,c->gc,points,(int)n,CoordModeOrigin);')
# Capture lower-level fills (the existing surface trace is redundant).
s=s.replace("    trace_surface(c,r,radius,f,border,stroke);\n","")
s=s.replace("trace_surface(c,r,0,KU_PAPER,KU_PAPER,0);","")
s=s.replace("trace_surface(c,cursor_rect,0,KU_INK,KU_INK,0);","")
rep("    color(c,col);\n    if(!radius){", "    trace_clip_fill(c,r,radius,col);\n    color(c,col);\n    if(!radius){")
rep("    color(c,col);if(n)XFillRectangles", "    trace_mask(c,ox,oy,rows,first,count,col);\n    color(c,col);if(n)XFillRectangles")
s=s.replace("        XDrawLines(c->display,c->drawable,c->gc,bolt,n,CoordModeOrigin);","        trace_gc_path(c->display,c->drawable,c->gc,bolt,n);\n        XDrawLines(c->display,c->drawable,c->gc,bolt,n,CoordModeOrigin);")
rep("        XFillPolygon(c->display,c->drawable,c->gc,bolt,n-1,Nonconvex,CoordModeOrigin);", "        trace_polygon(c,bolt,n-1,KU_ACTION);\n        XFillPolygon(c->display,c->drawable,c->gc,bolt,n-1,Nonconvex,CoordModeOrigin);")
Path(sys.argv[2]).write_text(s)
