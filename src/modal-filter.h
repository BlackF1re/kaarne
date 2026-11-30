/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_MODAL_FILTER_H
#define KAARNE_MODAL_FILTER_H
#include <stddef.h>
#include <stdint.h>

/* Same fixed-point transform as pb626-linux display/pb626-sleep.h
 * (GPL-2.0-or-later), without a device bitmap or panel orientation.
 * Input: unpacked logical 4-bit grayscale pixels, 0=black, 15=white.
 * Odd widths and single-pixel dimensions are supported independently. */
static inline int modal_reflect(int i,int n){
    if(n<=1)return 0;
    return i<0?-i:i>=n?2*n-2-i:i;
}
static inline int modal_pair(int x,int w){
    return (x^1)<w?(x^1):x;
}
static inline uint8_t modal_gray(const uint8_t *src,int w,int h,int x,int y){
    static const unsigned k[]={85,86,85};
    unsigned sum=0;
    for(int dy=-1;dy<=1;dy++){
        int sy=modal_reflect(y+dy,h);
        for(int dx=-1;dx<=1;dx++){
            int sx=modal_pair(modal_reflect(modal_pair(x,w)+dx,w),w);
            unsigned v=((sx+sy)&1)?src[(size_t)sy*w+sx]:15;
            sum+=(v<<4)*k[dx+1]*k[dy+1];
        }
    }
    return (uint8_t)(((sum+32768)>>16)>>4);
}
#endif
