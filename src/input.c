/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <string.h>
#include <limits.h>

static int clamp(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }
static int imin(int a,int b) { return a < b ? a : b; }
static int imax(int a,int b) { return a > b ? a : b; }

bool ku_contains(KuRect r,int x,int y) {
    return r.w>0 && r.h>0 && x>=r.x && y>=r.y &&
        (int64_t)x-r.x<r.w && (int64_t)y-r.y<r.h;
}
KuRect ku_intersect(KuRect a,KuRect b) {
    int x=imax(a.x,b.x), y=imax(a.y,b.y);
    int64_t right=(int64_t)a.x+imax(0,a.w), bottom=(int64_t)a.y+imax(0,a.h);
    int64_t br=(int64_t)b.x+imax(0,b.w), bb=(int64_t)b.y+imax(0,b.h);
    if(br<right) right=br;
    if(bb<bottom) bottom=bb;
    int64_t w=right-x,h=bottom-y;
    return (KuRect){x,y,w>0?(int)w:0,h>0?(int)h:0};
}
int ku_range_value(KuRect r,KuAxis axis,int x,int y,int max) {
    int len=axis==KU_HORIZONTAL?r.w:r.h;
    int64_t p=axis==KU_HORIZONTAL?(int64_t)x-r.x:(int64_t)y-r.y;
    if(len<=1||max<=0) return 0;
    if(p<0) p=0;
    if(p>=len) p=len-1;
    return (int)((p*max+(len-1)/2)/(len-1));
}
KuRect ku_scroll_thumb(KuRect r,KuAxis axis,int position,int page,int total) {
    int len=imax(0,axis==KU_HORIZONTAL?r.w:r.h);
    int shown=total>0?clamp(page,total):0;
    int extent=total>0?imin(len,imax(32,(int)((int64_t)len*shown/total))):len;
    int range=total>0?total-shown:0;
    int start=range?(int)((int64_t)(len-extent)*clamp(position,range)/range):0;
    if(axis==KU_HORIZONTAL){r.x+=start;r.w=extent;}
    else {r.y+=start;r.h=extent;}
    return r;
}
int ku_scroll_value(KuRect r,KuAxis axis,int coordinate,int offset,int page,int total) {
    if(total<=0) return 0;
    KuRect thumb=ku_scroll_thumb(r,axis,0,page,total);
    int travel=axis==KU_HORIZONTAL?r.w-thumb.w:r.h-thumb.h;
    int range=total-clamp(page,total);
    int64_t p=(int64_t)coordinate-(axis==KU_HORIZONTAL?r.x:r.y)-offset;
    if(travel<=0) return 0;
    if(p<0) p=0;
    if(p>travel) p=travel;
    return (int)((p*range+travel/2)/travel);
}
bool ku_action(KuInput *s,uint32_t id,KuRect r,bool enabled,KuEvent e) {
    if(!s||!id) return false;
    if(e.kind==KU_CANCEL||!enabled) {
        if(s->capture==id) s->capture=0;
        if(!enabled&&s->focus==id) s->focus=0;
        return false;
    }
    if(e.kind==KU_ACTIVATE) return s->focus==id;
    if(e.kind==KU_PRESS && !s->capture && ku_contains(r,e.x,e.y)) {
        s->capture=id;s->focus=id;
    } else if(e.kind==KU_RELEASE && s->capture==id) {
        s->capture=0;
        return ku_contains(r,e.x,e.y);
    }
    return false;
}
void ku_cancel(KuInput *s){ if(s) s->capture=0; }
uint32_t ku_focus_next(uint32_t current,const uint32_t *ids,size_t count,bool reverse) {
    if(!ids||!count) return 0;
    for(size_t i=0;i<count;i++) if(ids[i]==current)
        return ids[reverse?(i?i-1:count-1):(i+1==count?0:i+1)];
    return ids[reverse?count-1:0];
}
bool ku_slider_input(KuRangeDrag *d,KuRect r,int max,int current,KuEvent e,int *next) {
    if(!d||!next)return false;
    if(e.kind==KU_CANCEL||max<=0||r.w<=32){d->active=false;return false;}
    KuRect track={r.x+16,r.y,r.w-32,r.h};
    if(e.kind==KU_PRESS){
        d->active=ku_contains(r,e.x,e.y);
        if(!d->active)return false;
        int center=track.x+(int)(((int64_t)(track.w-1)*clamp(current,max)+max/2)/max);
        d->offset=e.x>=center-16&&e.x<=center+16?e.x-center:0;
        if(e.x>=center-16&&e.x<=center+16){*next=clamp(current,max);return true;}
    }else if(!d->active||(e.kind!=KU_MOTION&&e.kind!=KU_RELEASE))return false;
    *next=ku_range_value(track,KU_HORIZONTAL,e.x-d->offset,e.y,max);
    if(e.kind==KU_RELEASE)d->active=false;
    return true;
}
bool ku_scroll_input(KuScrollDrag *d,KuRect r,KuAxis axis,int position,int page,int total,KuEvent e,int *next) {
    if(!d||!next) return false;
    if(e.kind==KU_CANCEL||total<=0||page<=0||page>=total){d->active=false;return false;}
    int coord=axis==KU_HORIZONTAL?e.x:e.y;
    KuRect thumb=ku_scroll_thumb(r,axis,position,page,total);
    int start=axis==KU_HORIZONTAL?thumb.x:thumb.y;
    if(e.kind==KU_PRESS){
        d->active=ku_contains(r,e.x,e.y);
        d->offset=d->active&&ku_contains(thumb,e.x,e.y)?coord-start:(coord<start?-1:-2);
        return false;
    }
    if(e.kind!=KU_RELEASE||!d->active) return false;
    d->active=false;
    if(d->offset<0){
        if(!ku_contains(r,e.x,e.y)) return false;
        int64_t p=(int64_t)position+(d->offset==-1?-(int64_t)page:page);
        *next=p<0?0:p>total-page?total-page:(int)p;
    }else *next=ku_scroll_value(r,axis,coord,d->offset,page,total);
    return true;
}

/* Reject overlong encodings, surrogates, controls and truncated sequences. */
static size_t unit(const unsigned char *s,size_t n) {
    if(!n) return 0;
    unsigned a=s[0];
    if(a>=0x20&&a<0x7f) return 1;
    size_t k=a>=0xc2&&a<=0xdf?2:a>=0xe0&&a<=0xef?3:a>=0xf0&&a<=0xf4?4:0;
    if(!k||k>n) return 0;
    for(size_t i=1;i<k;i++) if((s[i]&0xc0)!=0x80) return 0;
    if((a==0xc2&&s[1]<0xa0)||(a==0xe0&&s[1]<0xa0)||
       (a==0xed&&s[1]>=0xa0)||(a==0xf0&&s[1]<0x90)||(a==0xf4&&s[1]>=0x90)) return 0;
    return k;
}
static bool valid(const char *s,size_t n) {
    while(n){size_t k=unit((const unsigned char *)s,n);if(!k)return false;s+=k;n-=k;}
    return true;
}
static size_t prev(const char *s,size_t p) {
    if(p) { --p; while(p&&((unsigned char)s[p]&0xc0)==0x80)--p; }
    return p;
}
bool ku_edit_init(KuEdit *e,char *s,size_t capacity) {
    if(!e||!s||!capacity||capacity>KU_TEXT_LIMIT+1) return false;
    const char *end=memchr(s,0,capacity);
    if(!end||!valid(s,(size_t)(end-s)))return false;
    *e=(KuEdit){s,capacity,(size_t)(end-s)};return true;
}
bool ku_edit_insert(KuEdit *e,const char *s,size_t n) {
    if(!e||!s||!n||n>=e->capacity||!valid(s,n)) return false;
    size_t len=strlen(e->text);
    if(n>e->capacity-1-len) return false;
    /* Source must not overlap the edit buffer. */
    memmove(e->text+e->cursor+n,e->text+e->cursor,len-e->cursor+1);
    memcpy(e->text+e->cursor,s,n);e->cursor+=n;return true;
}
bool ku_edit_backspace(KuEdit *e) {
    if(!e||!e->cursor) return false;
    size_t p=prev(e->text,e->cursor);
    memmove(e->text+p,e->text+e->cursor,strlen(e->text+e->cursor)+1);
    e->cursor=p;return true;
}
bool ku_edit_delete(KuEdit *e) {
    if(!e||!e->text[e->cursor])return false;
    size_t k=unit((unsigned char *)e->text+e->cursor,strlen(e->text+e->cursor));
    if(!k)return false;
    memmove(e->text+e->cursor,e->text+e->cursor+k,strlen(e->text+e->cursor+k)+1);
    return true;
}
void ku_edit_move(KuEdit *e,bool right) {
    if(!e)return;
    if(right)e->cursor+=unit((unsigned char *)e->text+e->cursor,strlen(e->text+e->cursor));
    else e->cursor=prev(e->text,e->cursor);
}
void ku_edit_edge(KuEdit *e,bool end){if(e)e->cursor=end?strlen(e->text):0;}
