/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <stdio.h>
#include <libintl.h>

static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static KuRect inset(KuRect r,int n){return (KuRect){r.x+n,r.y+n,r.w-2*n,r.h-2*n};}
static KuColor fg(unsigned f){return f&KU_UNAVAILABLE?KU_MUTED:KU_INK;}
static int stroke(unsigned f){return f&KU_FOCUSED?3:2;}
static KuColor border(unsigned f){return f&(KU_FOCUSED|KU_ERROR)?KU_INK:f&KU_UNAVAILABLE?KU_LINE:KU_CONTROL;}
static KuRect centered(KuRect r,int w,int h){return (KuRect){r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h};}
static int bounded(int n,int limit){return max(0,min(n,max(0,limit)));}
static void focus(KuCanvas *c,KuRect r,unsigned f){
    /* Focus ring stays within the target; no surrounding damage. */
    if(f&KU_FOCUSED)ku_surface(c,r,16,KU_PAPER,KU_INK,3);
}
void ku_button(KuCanvas *c,KuRect r,const char *text,KuButton kind,unsigned f){
    bool primary=kind==KU_PRIMARY&&!(f&KU_UNAVAILABLE);
    KuColor fill=primary?KU_ACTION:kind==KU_QUIET?KU_PAPER:KU_SURFACE;
    if(f&KU_FOCUSED){
        focus(c,r,f);r=inset(r,6);
    }
    ku_surface(c,r,16,fill,primary?KU_ACTION:border(f),kind==KU_QUIET?0:2);
    ku_text(c,inset(r,12),KU_BODY,primary?KU_PAPER:fg(f),text,true);
}
void ku_icon_button(KuCanvas *c,KuRect r,KuIcon icon,unsigned f){
    ku_surface(c,r,16,KU_PAPER,border(f),stroke(f));
    ku_icon(c,centered(r,32,32),icon,fg(f));
}
void ku_checkbox(KuCanvas *c,KuRect r,const char *text,unsigned f){
    focus(c,r,f);
    KuRect mark={r.x+16,r.y+(r.h-32)/2,32,32};
    bool on=f&(KU_SELECTED|KU_MIXED);
    KuColor fill=on?(f&KU_UNAVAILABLE?KU_DISABLED:KU_ACTION):KU_PAPER;
    ku_surface(c,mark,8,fill,on?fill:border(f),2);
    if(f&KU_MIXED)ku_icon(c,centered(mark,24,24),KU_MINUS,KU_PAPER);
    else if(on)ku_icon(c,centered(mark,24,24),KU_CHECK,KU_PAPER);
    ku_text(c,(KuRect){r.x+64,r.y+4,r.w-80,r.h-8},KU_BODY,fg(f),text,false);
}
void ku_radio(KuCanvas *c,KuRect r,const char *text,unsigned f){
    focus(c,r,f);
    KuRect mark={r.x+16,r.y+(r.h-32)/2,32,32};
    ku_surface(c,mark,16,KU_PAPER,border(f),2);
    if(f&KU_SELECTED)ku_surface(c,inset(mark,8),8,fg(f),fg(f),0);
    ku_text(c,(KuRect){r.x+64,r.y+4,r.w-80,r.h-8},KU_BODY,fg(f),text,false);
}
void ku_switch(KuCanvas *c,KuRect r,const char *text,unsigned f){
    focus(c,r,f);
    bool on=f&KU_SELECTED;
    KuRect mark={r.x+r.w-80,r.y+(r.h-36)/2,64,36};
    KuColor fill=on?(f&KU_UNAVAILABLE?KU_DISABLED:KU_ACTION):KU_SURFACE;
    ku_surface(c,mark,18,fill,border(f),2);
    ku_surface(c,(KuRect){mark.x+(on?32:4),mark.y+4,28,28},14,KU_PAPER,KU_CONTROL,1);
    ku_text(c,(KuRect){r.x+16,r.y+4,r.w-112,r.h-8},KU_BODY,fg(f),text,false);
}
void ku_field(KuCanvas *c,KuRect r,const char *text,unsigned f){
    ku_surface(c,r,16,KU_PAPER,border(f),stroke(f));
    ku_text(c,inset(r,16),KU_BODY,fg(f),text,false);
    if(f&KU_ERROR)ku_surface(c,(KuRect){r.x+16,r.y+r.h-7,r.w-32,3},0,KU_INK,KU_INK,0);
}
void ku_dropdown(KuCanvas *c,KuRect r,const char *text,bool expanded,unsigned f){
    ku_surface(c,r,12,expanded?KU_SURFACE:KU_PAPER,border(f),f&KU_FOCUSED?3:1);
    ku_text(c,(KuRect){r.x+16,r.y+4,r.w-72,r.h-8},KU_BODY,fg(f),text,false);
    ku_icon(c,(KuRect){r.x+r.w-44,r.y+(r.h-24)/2,24,24},expanded?KU_UP:KU_DOWN,fg(f));
}
void ku_option(KuCanvas *c,KuRect r,const char *text,unsigned f){
    KuRect inner={r.x+4,r.y+2,r.w-8,r.h-4};
    ku_surface(c,inner,8,f&KU_SELECTED?KU_SURFACE:KU_PAPER,KU_INK,f&KU_FOCUSED?3:0);
    ku_text(c,(KuRect){r.x+16,r.y+4,r.w-64,r.h-8},KU_BODY,fg(f),text,false);
    if(f&KU_SELECTED)ku_icon(c,(KuRect){r.x+r.w-40,r.y+(r.h-24)/2,24,24},KU_CHECK,fg(f));
}
void ku_segment(KuCanvas *c,KuRect r,const char *text,unsigned f){
    ku_button(c,r,text,f&KU_SELECTED?KU_PRIMARY:KU_SECONDARY_BUTTON,f);
}
void ku_row(KuCanvas *c,KuRect r,const char *title,const char *sub,unsigned f){
    ku_surface(c,r,8,f&KU_SELECTED?KU_SURFACE:KU_PAPER,KU_INK,f&KU_FOCUSED?3:0);
    if(sub&&*sub){
        int h=r.h/2;
        ku_text(c,(KuRect){r.x+16,r.y+4,r.w-32,h},KU_BODY,fg(f),title,false);
        ku_text(c,(KuRect){r.x+16,r.y+h,r.w-32,r.h-h-4},KU_SECONDARY,KU_MUTED,sub,false);
    }else ku_text(c,inset(r,16),KU_BODY,fg(f),title,false);
}
void ku_progress(KuCanvas *c,KuRect r,int value,int maximum){
    ku_surface(c,r,6,KU_SURFACE,KU_CONTROL,1);
    int w=maximum>0?(int)((int64_t)r.w*bounded(value,maximum)/maximum):0;
    ku_surface(c,(KuRect){r.x,r.y,w,r.h},6,KU_ACTION,KU_ACTION,0);
}
void ku_slider(KuCanvas *c,KuRect r,int value,int maximum,unsigned f){
    focus(c,r,f);
    KuRect track={r.x+16,r.y+(r.h-12)/2,r.w-32,12};
    if(track.w<=0)return;
    ku_progress(c,track,value,maximum);
    int x=track.x+(maximum>0?(int)(((int64_t)(track.w-1)*bounded(value,maximum)+maximum/2)/maximum):0);
    ku_surface(c,(KuRect){x-13,r.y+(r.h-26)/2,26,26},13,KU_PAPER,border(f),2);
}
void ku_scrollbar(KuCanvas *c,KuRect r,KuAxis axis,int position,int page,int total,unsigned f){
    focus(c,r,f);
    KuRect thumb=ku_scroll_thumb(r,axis,position,page,total),track=r;
    if(axis==KU_HORIZONTAL){
        track.y=thumb.y=r.y+(r.h-12)/2;track.h=thumb.h=12;
    }else{
        track.x=thumb.x=r.x+(r.w-12)/2;track.w=thumb.w=12;
    }
    ku_surface(c,track,6,KU_SURFACE,KU_CONTROL,1);
    ku_surface(c,thumb,6,fg(f),fg(f),0);
}
void ku_pagination(KuCanvas *c,KuRect r,int index,int count,unsigned f){
    if(r.w<2*KU_MIN_TARGET)return;
    char text[48];
    snprintf(text,sizeof text,"%d / %d",count>0?bounded(index,count-1)+1:0,max(0,count));
    ku_icon_button(c,(KuRect){r.x,r.y,KU_MIN_TARGET,r.h},KU_LEFT,f|(index<=0?KU_UNAVAILABLE:0));
    ku_icon_button(c,(KuRect){r.x+r.w-KU_MIN_TARGET,r.y,KU_MIN_TARGET,r.h},KU_RIGHT,f|(count<=0||index>=count-1?KU_UNAVAILABLE:0));
    ku_text(c,(KuRect){r.x+KU_MIN_TARGET,r.y,r.w-2*KU_MIN_TARGET,r.h},KU_BODY,fg(f),text,true);
}
void ku_status(KuCanvas *c,KuRect r,KuStatus state,const char *title,const char *detail){
    #define N_(s) s
    static const char *const states[]={N_("Unknown"),N_("Pending"),N_("Confirmed"),N_("Stale"),N_("Failed"),N_("Unavailable")};
#undef N_
    const char *label=(unsigned)state<sizeof states/sizeof states[0]?states[state]:states[0];
    int h=r.h/3;
    ku_text(c,(KuRect){r.x+16,r.y+2,r.w-32,h},KU_META,KU_MUTED,dgettext("kaarne",label),false);
    ku_text(c,(KuRect){r.x+16,r.y+h,r.w-32,h},KU_BODY,KU_INK,title,false);
    ku_text(c,(KuRect){r.x+16,r.y+2*h,r.w-32,r.h-2*h},KU_SECONDARY,KU_MUTED,detail,false);
}
void ku_dialog(KuCanvas *c,KuRect r,const char *title,const char *detail){
    ku_surface(c,r,24,KU_PAPER,KU_INK,2);
    ku_text(c,(KuRect){r.x+24,r.y+24,r.w-48,48},KU_TITLE,KU_INK,title,false);
    ku_text(c,(KuRect){r.x+24,r.y+80,r.w-48,40},KU_BODY,KU_INK,detail,false);
    /* Buttons and the optional frozen modal backdrop are composed by the caller. */
}
