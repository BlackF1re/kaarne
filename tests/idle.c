/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/idle.h"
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
    ka_idle_destroy(d,&dim);ka_idle_destroy(d,&sleep);XSyncDestroyCounter(d,counter);XCloseDisplay(d);
    puts("Independent idle stages, rearming, stale pending actions and disabled stages: OK");
    return 0;
}
