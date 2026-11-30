/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_IDLE_H
#define KAARNE_IDLE_H
#include <stdbool.h>
#include <X11/Xlib.h>
#include <X11/extensions/sync.h>
typedef struct {
    XSyncAlarm alarm;
    int threshold;
    bool waiting_activity,pending;
} KaIdleStage;
enum { KA_IDLE_IGNORED, KA_IDLE_FIRED, KA_IDLE_RESET };
static inline void ka_idle_destroy(Display *d,KaIdleStage *s){
    if(s->alarm)XSyncDestroyAlarm(d,s->alarm);
    *s=(KaIdleStage){0};
}
static inline void ka_idle_arm(Display *d,XSyncCounter counter,KaIdleStage *s,bool waiting){
    if(s->alarm)XSyncDestroyAlarm(d,s->alarm);
    s->alarm=None;s->waiting_activity=waiting;
    if(!counter||s->threshold<=0)return;
    XSyncAlarmAttributes a={0};
    a.trigger.counter=counter;a.trigger.value_type=XSyncAbsolute;
    a.trigger.test_type=waiting?XSyncNegativeComparison:XSyncPositiveComparison;
    XSyncIntToValue(&a.trigger.wait_value,s->threshold-(waiting?1:0));
    XSyncIntToValue(&a.delta,0);a.events=True;
    s->alarm=XSyncCreateAlarm(d,XSyncCACounter|XSyncCAValueType|XSyncCAValue|XSyncCATestType|XSyncCADelta|XSyncCAEvents,&a);
}
static inline bool ka_idle_due(Display *d,XSyncCounter counter,const KaIdleStage *s){
    XSyncValue now,limit;
    if(!counter||s->threshold<=0)return false;
    XSyncIntToValue(&limit,s->threshold);
    return XSyncQueryCounter(d,counter,&now)&&XSyncValueGreaterOrEqual(now,limit);
}
static inline void ka_idle_configure(Display *d,XSyncCounter counter,KaIdleStage *s,int threshold){
    ka_idle_destroy(d,s);
    if(!counter||threshold<=0)return;
    s->threshold=threshold;
    /* Reconfiguration while already idle is not a new idle episode. */
    ka_idle_arm(d,counter,s,ka_idle_due(d,counter,s));
}
static inline int ka_idle_event(Display *d,XSyncCounter counter,KaIdleStage *s,const XSyncAlarmNotifyEvent *a){
    if(!s->alarm||a->alarm!=s->alarm||a->state==XSyncAlarmDestroyed)return KA_IDLE_IGNORED;
    if(s->waiting_activity){
        s->pending=false;ka_idle_arm(d,counter,s,false);return KA_IDLE_RESET;
    }
    if(!ka_idle_due(d,counter,s)){
        /* User activity may have occurred while the X event was queued. */
        s->pending=false;ka_idle_arm(d,counter,s,false);return KA_IDLE_RESET;
    }
    s->pending=true;ka_idle_arm(d,counter,s,true);return KA_IDLE_FIRED;
}
static inline bool ka_idle_take(Display *d,XSyncCounter counter,KaIdleStage *s){
    if(!s->pending)return false;
    s->pending=false;
    return ka_idle_due(d,counter,s);
}
#endif
