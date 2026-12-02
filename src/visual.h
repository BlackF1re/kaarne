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
/* Separable evaluation of the exact original integer kernel. No intermediate
 * rounding. Only three horizontal rows and three x indices per column. */
typedef struct {uint16_t *rows;int *indices;int tag[3];int w;} KvFilter;
int kv_filter_init(KvFilter *,int);
void kv_filter_line(KvFilter *,const uint8_t *,int,int,uint8_t *);
void kv_filter_free(KvFilter *);
int kv_capture(const char *path);
Pixmap kv_backdrop(Display *d,Window win);
Pixmap kv_screen_backdrop(Display *d,Window root);
void kv_sleep_symbol(Display *d,Window win);
#endif
