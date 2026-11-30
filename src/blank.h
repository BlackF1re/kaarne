/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_BLANK_H
#define KAARNE_BLANK_H
#include <stdbool.h>
#include <X11/Xlib.h>
typedef struct { Window window; } KaBlank;
/* A visual blank, not an authentication mechanism. Never override another
 * client's grabs (notably a secure locker). No additional pixmap or buffer. */
static inline bool ka_blank_open(Display *d,Window root,KaBlank *b,int w,int h){
    if(b->window)return true;
    if(w<=0||h<=0)return false;
    if(XGrabKeyboard(d,root,False,GrabModeAsync,GrabModeAsync,CurrentTime)!=GrabSuccess)return false;
    if(XGrabPointer(d,root,False,ButtonPressMask|ButtonReleaseMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime)!=GrabSuccess){
        XUngrabKeyboard(d,CurrentTime);XSync(d,False);return false;
    }
    XSetWindowAttributes a={0};
    a.override_redirect=True;a.background_pixel=WhitePixel(d,DefaultScreen(d));
    b->window=XCreateWindow(d,root,0,0,(unsigned)w,(unsigned)h,0,CopyFromParent,InputOutput,CopyFromParent,
                            CWOverrideRedirect|CWBackPixel,&a);
    if(!b->window){XUngrabPointer(d,CurrentTime);XUngrabKeyboard(d,CurrentTime);XSync(d,False);return false;}
    XStoreName(d,b->window,"Kaarne Blank");
    XMapRaised(d,b->window);XFlush(d);return true;
}
static inline void ka_blank_close(Display *d,KaBlank *b){
    if(!b->window)return;
    XDestroyWindow(d,b->window);b->window=None;
    XUngrabPointer(d,CurrentTime);XUngrabKeyboard(d,CurrentTime);XSync(d,False);
}
static inline bool ka_blank_input(const KaBlank *b,const XEvent *e){
    return b->window&&(e->type==KeyPress||e->type==KeyRelease||e->type==ButtonPress||e->type==ButtonRelease);
}
#endif
