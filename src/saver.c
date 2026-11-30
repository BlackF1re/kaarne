/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "visual.h"
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* XSecureLock owns input grabs and the security cover. This is artwork only. */
static void draw(Display *d,Window win){
    XWindowAttributes a;if(!XGetWindowAttributes(d,win,&a))return;
    Pixmap bg=kv_backdrop(d,win);
    XSetWindowBackground(d,win,WhitePixel(d,DefaultScreen(d)));
    if(bg)XSetWindowBackgroundPixmap(d,win,bg);
    XClearWindow(d,win);
    if(bg)XFreePixmap(d,bg);
    GC gc=XCreateGC(d,win,0,NULL);
    int side=a.width<a.height?a.width:a.height;side=side/4;
    int x=(a.width-side)/2,y=(a.height-side)/2;
    XSetForeground(d,gc,WhitePixel(d,DefaultScreen(d)));
    XFillArc(d,win,gc,x-side/8,y-side/8,(unsigned)(side+side/4),(unsigned)(side+side/4),0,360*64);
    XSetForeground(d,gc,BlackPixel(d,DefaultScreen(d)));
    XSetLineAttributes(d,gc,side/24+1,LineSolid,CapRound,JoinRound);
    XPoint book[]={{(short)(x+side/8),(short)(y+side/3)},{(short)(x+side/2),(short)(y+side/2)},{(short)(x+7*side/8),(short)(y+side/3)},{(short)(x+7*side/8),(short)(y+3*side/4)},{(short)(x+side/2),(short)(y+7*side/8)},{(short)(x+side/8),(short)(y+3*side/4)},{(short)(x+side/8),(short)(y+side/3)}};
    XDrawLines(d,win,gc,book,7,CoordModeOrigin);
    XDrawLine(d,win,gc,x+side/2,y+side/2,x+side/2,y+7*side/8);
    for(int i=0;i<2;i++){
        int u=x+side/2+i*side/5,v=y+side/8-i*side/8,z=side/6;
        XDrawLine(d,win,gc,u,v,u+z,v);XDrawLine(d,win,gc,u+z,v,u,v+z);XDrawLine(d,win,gc,u,v+z,u+z,v+z);
    }
    XFreeGC(d,gc);XSync(d,False);
}
int main(int argc,char **argv){
    if(argc==3&&!strcmp(argv[1],"capture"))return kv_capture(argv[2]);
    const char *s=getenv("XSCREENSAVER_WINDOW");if(!s)return 1;
    char *end;unsigned long v=strtoul(s,&end,0);if(!v||*end)return 1;
    Display *d=XOpenDisplay(NULL);if(!d)return 1;
    Window win=(Window)v;
    XSelectInput(d,win,ExposureMask|StructureNotifyMask);
    XMapRaised(d,win);draw(d,win);
    const char *ready=getenv("KAARNE_SAVER_READY");
    if(ready){FILE *f=fopen(ready,"w");if(f)fclose(f);}
    for(;;){XEvent e;XNextEvent(d,&e);if(e.type==DestroyNotify)break;if(e.type==Expose||e.type==ConfigureNotify)draw(d,win);}
    XCloseDisplay(d);return 1;
}
