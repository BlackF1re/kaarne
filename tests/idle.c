/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/idle.h"
#include "../src/blank.h"
#include <X11/Xutil.h>
#include <assert.h>
#include <stdio.h>
static void step(Display *d,int base,XSyncCounter counter,KaIdleStage *dim,KaIdleStage *sleep,int value){
    XSyncValue v;XSyncIntToValue(&v,value);XSyncSetCounter(d,counter,v);
    XSync(d,False);
    while(XPending(d)){
        XEvent e;XNextEvent(d,&e);
        if(e.type==base+XSyncAlarmNotify){
            ka_idle_event(d,counter,dim,(XSyncAlarmNotifyEvent *)&e);
            ka_idle_event(d,counter,sleep,(XSyncAlarmNotifyEvent *)&e);
        }
    }
}
int main(void){
    assert(ka_idle_minutes_ms(0)==0);
    assert(ka_idle_minutes_ms(1)==60000);
    assert(ka_idle_minutes_ms(5)==300000);
    Display *d=XOpenDisplay(NULL);assert(d);
    int base,error,major,minor;
    assert(XSyncQueryExtension(d,&base,&error)&&XSyncInitialize(d,&major,&minor));
    XSyncValue zero;XSyncIntToValue(&zero,0);
    XSyncCounter counter=XSyncCreateCounter(d,zero);
    KaIdleStage dim={0},sleep={0};
    ka_idle_configure(d,counter,&dim,100);
    ka_idle_configure(d,counter,&sleep,200);
    step(d,base,counter,&dim,&sleep,99);
    assert(!dim.pending&&!sleep.pending);
    step(d,base,counter,&dim,&sleep,100);
    assert(ka_idle_take(d,counter,&dim)&&!sleep.pending);
    step(d,base,counter,&dim,&sleep,199);
    assert(!dim.pending&&!sleep.pending);
    step(d,base,counter,&dim,&sleep,200);
    assert(!dim.pending&&sleep.pending);
    step(d,base,counter,&dim,&sleep,0);
    assert(!dim.pending&&!sleep.pending&&!dim.waiting_activity&&!sleep.waiting_activity);
    step(d,base,counter,&dim,&sleep,100);
    assert(ka_idle_take(d,counter,&dim));
    ka_idle_configure(d,counter,&sleep,50);
    step(d,base,counter,&dim,&sleep,150);
    assert(!sleep.pending); /* no immediate firing after reconfiguration */
    step(d,base,counter,&dim,&sleep,0);
    step(d,base,counter,&dim,&sleep,50);
    assert(ka_idle_take(d,counter,&sleep));
    ka_idle_configure(d,counter,&dim,0);
    step(d,base,counter,&dim,&sleep,200);
    assert(!dim.pending&&!dim.alarm);
    ka_idle_destroy(d,&dim);ka_idle_destroy(d,&sleep);XSyncDestroyCounter(d,counter);
    Display *other=XOpenDisplay(NULL);assert(other);
    Window root=DefaultRootWindow(d);
    int w=DisplayWidth(d,DefaultScreen(d)),h=DisplayHeight(d,DefaultScreen(d));
    KaBlank blank={0};
    assert(XGrabKeyboard(other,DefaultRootWindow(other),False,GrabModeAsync,GrabModeAsync,CurrentTime)==GrabSuccess);
    assert(!ka_blank_open(d,root,&blank,w,h)&&!blank.window);
    XUngrabKeyboard(other,CurrentTime);XSync(other,False);
    assert(XGrabPointer(other,DefaultRootWindow(other),False,ButtonPressMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime)==GrabSuccess);
    assert(!ka_blank_open(d,root,&blank,w,h)&&!blank.window);
    /* Keyboard grab must have been rolled back when pointer grab failed. */
    assert(XGrabKeyboard(other,DefaultRootWindow(other),False,GrabModeAsync,GrabModeAsync,CurrentTime)==GrabSuccess);
    XUngrabKeyboard(other,CurrentTime);XUngrabPointer(other,CurrentTime);XSync(other,False);
    assert(ka_blank_open(d,root,&blank,w,h)&&blank.window);XSync(d,False);
    XWindowAttributes a;assert(XGetWindowAttributes(d,blank.window,&a));
    assert(a.width==w&&a.height==h&&a.map_state==IsViewable);
    XImage *im=XGetImage(d,root,w/2,h/2,1,1,AllPlanes,ZPixmap);assert(im);
    assert(XGetPixel(im,0,0)==WhitePixel(d,DefaultScreen(d)));XDestroyImage(im);
    XEvent event={.type=ButtonPress};assert(ka_blank_input(&blank,&event));
    event.type=ButtonRelease;assert(ka_blank_input(&blank,&event));
    ka_blank_close(d,&blank);XSync(d,False);
    assert(!ka_blank_input(&blank,&event));
    assert(XGrabKeyboard(other,DefaultRootWindow(other),False,GrabModeAsync,GrabModeAsync,CurrentTime)==GrabSuccess);
    XUngrabKeyboard(other,CurrentTime);
    assert(XGrabPointer(other,DefaultRootWindow(other),False,ButtonPressMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime)==GrabSuccess);
    XUngrabPointer(other,CurrentTime);XCloseDisplay(other);XCloseDisplay(d);
    puts("Blank white frame, refusal of foreign grabs and grab rollback: OK");
    puts("Independent idle stages, rearming, stale pending actions and disabled stages: OK");
    return 0;
}
