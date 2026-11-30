#include "export-trace.h"
#include <X11/Xutil.h>
static int traced_arc(Display *d,Drawable w,GC gc,int x,int y,unsigned width,unsigned height,int a,int b){
    trace_gc_arc(d,w,gc,x,y,width,height);return XFillArc(d,w,gc,x,y,width,height,a,b);
}
static int traced_line(Display *d,Drawable w,GC gc,int x,int y,int u,int v){
    XPoint p[]={{(short)x,(short)y},{(short)u,(short)v}};
    trace_gc_path(d,w,gc,p,2);return XDrawLine(d,w,gc,x,y,u,v);
}
static int traced_lines(Display *d,Drawable w,GC gc,XPoint *p,int n,int mode){
    trace_gc_path(d,w,gc,p,n);return XDrawLines(d,w,gc,p,n,mode);
}
#define XFillArc traced_arc
#define XDrawLine traced_line
#define XDrawLines traced_lines
#define main kaarne_saver_main
#include "../src/saver.c"
#undef main
#include <assert.h>
int main(int argc,char **argv){
    if(argc!=4)return 2;
    setenv("KAARNE_LOCK_BACKDROP",argv[3],1);
    Display *d=XOpenDisplay(NULL);assert(d);int sc=DefaultScreen(d),w=DisplayWidth(d,sc),h=DisplayHeight(d,sc);
    Window win=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,(unsigned)w,(unsigned)h,0,0,WhitePixel(d,sc));
    XMapRaised(d,win);XSync(d,False);
    trace_open(argv[1],argv[2]);trace_begin(d,win,w,h,"Сон — спящая книга");
    trace_image(argv[3],w,h);draw(d,win);trace_end();XCloseDisplay(d);return 0;
}
