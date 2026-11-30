/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "visual.h"
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#define PIXEL_LIMIT (16u*1024u*1024u)
static int valid(int w,int h){return w>0&&h>0&&(size_t)w*h<=PIXEL_LIMIT;}
static unsigned component(unsigned long pixel,unsigned long mask){
    if(!mask)return 0;
    unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
    return (unsigned)(((pixel>>shift)&mask)*255ull/mask);
}
static unsigned long gray_channel(unsigned v,unsigned long mask){
    if(!mask)return 0;
    unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
    return ((v*(unsigned long long)mask+127)/255)<<shift;
}
/* Read screen in strips: only one byte per screen pixel plus one XImage strip. */
static uint8_t *snapshot_gray(Display *d,Window root,const XWindowAttributes *a){
    int w=a->width,h=a->height;
    uint8_t *src=malloc((size_t)w*h);if(!src)return NULL;
    for(int y=0;y<h;y+=32){
        int rows=h-y<32?h-y:32;
        XImage *im=XGetImage(d,root,0,y,(unsigned)w,(unsigned)rows,AllPlanes,ZPixmap);
        if(!im){free(src);return NULL;}
        for(int j=0;j<rows;j++)for(int x=0;x<w;x++){
            unsigned long px=XGetPixel(im,x,j);
            unsigned r=component(px,im->red_mask),g=component(px,im->green_mask),b=component(px,im->blue_mask);
            src[(size_t)(y+j)*w+x]=(uint8_t)((77*r+150*g+29*b+128)>>12);
        }
        XDestroyImage(im);
    }
    return src;
}
int kv_capture(const char *path){
    Display *d=XOpenDisplay(NULL);if(!d)return 1;
    Window root=DefaultRootWindow(d);XWindowAttributes a;int ok=0;uint8_t *src=NULL;
    FILE *out=NULL;
    if(!XGetWindowAttributes(d,root,&a)||!valid(a.width,a.height)||a.visual->class!=TrueColor)goto done;
    int w=a.width,h=a.height;
    src=snapshot_gray(d,root,&a);if(!src)goto done;
    out=fopen(path,"wb");if(!out)goto done;
    if(fprintf(out,"P5\n%d %d\n255\n",w,h)<0)goto done;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)
        if(fputc((int)(17*kv_pixel(src,w,h,x,y)),out)==EOF)goto done;
    ok=fflush(out)==0;
done:
    if(out&&fclose(out))ok=0;
    free(src);XCloseDisplay(d);
    if(!ok)unlink(path);
    return !ok;
}
Pixmap kv_screen_backdrop(Display *d,Window root){
    XWindowAttributes a;
    if(!XGetWindowAttributes(d,root,&a)||!valid(a.width,a.height)||
       (size_t)a.width*a.height>4u*1024*1024||a.visual->class!=TrueColor)return None;
    int w=a.width,h=a.height;
    uint8_t *src=snapshot_gray(d,root,&a);if(!src)return None;
    Pixmap pix=None;GC gc=NULL;
    XImage *im=XCreateImage(d,a.visual,(unsigned)a.depth,ZPixmap,0,NULL,(unsigned)w,32,32,0);
    if(!im)goto done;
    im->data=calloc(32,(size_t)im->bytes_per_line);if(!im->data)goto done;
    pix=XCreatePixmap(d,root,(unsigned)w,(unsigned)h,(unsigned)a.depth);
    if(!pix)goto done;
    gc=XCreateGC(d,pix,0,NULL);
    if(!gc){XFreePixmap(d,pix);pix=None;goto done;}
    for(int y=0;y<h;y+=32){
        int rows=h-y<32?h-y:32;
        for(int j=0;j<rows;j++)for(int x=0;x<w;x++){
            unsigned v=17*kv_pixel(src,w,h,x,y+j);
            unsigned long px=gray_channel(v,a.visual->red_mask)|gray_channel(v,a.visual->green_mask)|gray_channel(v,a.visual->blue_mask);
            XPutPixel(im,x,j,px);
        }
        XPutImage(d,pix,gc,im,0,0,0,y,(unsigned)w,(unsigned)rows);
    }
done:
    if(gc)XFreeGC(d,gc);
    if(im)XDestroyImage(im);
    free(src);return pix;
}
/* Only a filtered image is stored, in the session's private directory.
 * Mismatched geometry, corrupt files and cold start use a white background. */
Pixmap kv_backdrop(Display *d,Window win){
    const char *path=getenv("KAARNE_LOCK_BACKDROP");
    if(!path||!*path)return None;
    XWindowAttributes a;if(!XGetWindowAttributes(d,win,&a)||!valid(a.width,a.height)||a.visual->class!=TrueColor)return None;
    FILE *f=fopen(path,"rb");if(!f)return None;
    int w=0,h=0,maxv=0;Pixmap pix=None;GC gc=NULL;
    XImage *im=NULL;
    if(fscanf(f,"P5\n%d %d\n%d",&w,&h,&maxv)!=3||fgetc(f)!='\n'||maxv!=255||w!=a.width||h!=a.height)goto done;
    pix=XCreatePixmap(d,win,(unsigned)w,(unsigned)h,(unsigned)a.depth);
    gc=XCreateGC(d,pix,0,NULL);
    im=XCreateImage(d,a.visual,(unsigned)a.depth,ZPixmap,0,NULL,(unsigned)w,32,32,0);
    if(!im)goto fail;
    im->data=calloc(32,(size_t)im->bytes_per_line);if(!im->data)goto fail;
    for(int y=0;y<h;y+=32){
        int rows=h-y<32?h-y:32;
        for(int j=0;j<rows;j++)for(int x=0;x<w;x++){
            int v=fgetc(f);if(v==EOF)goto fail;
            unsigned long px=gray_channel((unsigned)v,a.visual->red_mask)|gray_channel((unsigned)v,a.visual->green_mask)|gray_channel((unsigned)v,a.visual->blue_mask);
            XPutPixel(im,x,j,px);
        }
        XPutImage(d,pix,gc,im,0,0,0,y,(unsigned)w,(unsigned)rows);
    }
    if(fgetc(f)!=EOF)goto fail;
    goto done;
fail:
    if(pix)XFreePixmap(d,pix);
    pix=None;
done:
    if(im)XDestroyImage(im);
    if(gc)XFreeGC(d,gc);
    fclose(f);return pix;
}
