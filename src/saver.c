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
    kv_sleep_symbol(d,win);
}
int main(int argc,char **argv){
    if(argc==3&&!strcmp(argv[1],"capture"))return kv_capture(argv[2]);
    const char *s=getenv("XSCREENSAVER_WINDOW");if(!s)return 1;
    char *end;unsigned long v=strtoul(s,&end,0);if(!v||*end)return 1;
    Display *d=XOpenDisplay(NULL);if(!d)return 1;
    Window win=(Window)v;
    XSelectInput(d,win,ExposureMask|StructureNotifyMask);
    XMapRaised(d,win);draw(d,win);
    /* Complete server-side drawing before acknowledging a sleep barrier. */
    XSync(d,False);
    const char *ready=getenv("KAARNE_SAVER_READY");
    if(ready){FILE *f=fopen(ready,"w");if(f)fclose(f);}
    for(;;){XEvent e;XNextEvent(d,&e);if(e.type==DestroyNotify)break;if(e.type==Expose||e.type==ConfigureNotify)draw(d,win);}
    XCloseDisplay(d);return 1;
}
