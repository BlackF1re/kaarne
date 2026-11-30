/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_VISUAL_H
#define KAARNE_VISUAL_H
#include <X11/Xlib.h>
#include <stdint.h>
#include <stddef.h>
/* Filter on logical X11 coordinates. Both buffers are unpacked 4-bit gray. */
static inline int kv_reflect(int x,int n){return n==1?0:x<0?-x:x>=n?2*n-2-x:x;}
static inline int kv_pair(int x,int n){return (x^1)<n?x^1:x;}
static inline unsigned kv_pixel(const uint8_t *src,int w,int h,int x,int y){
    static const unsigned k[]={85,86,85};unsigned sum=0;
    for(int dy=-1;dy<=1;dy++){
        int sy=kv_reflect(y+dy,h);
        for(int dx=-1;dx<=1;dx++){
            int sx=kv_pair(kv_reflect(kv_pair(x,w)+dx,w),w);
            unsigned v=((sx+sy)&1)?src[(size_t)sy*w+sx]:15;
            sum+=(v<<4)*k[dx+1]*k[dy+1];
        }
    }
    return ((sum+32768)>>16)>>4;
}
int kv_capture(const char *path);
Pixmap kv_backdrop(Display *d,Window win);
Pixmap kv_screen_backdrop(Display *d,Window root);
void kv_sleep_symbol(Display *d,Window win);
#endif
