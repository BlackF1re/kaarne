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
static unsigned long gray_channel(unsigned v,unsigned long mask){
    if(!mask)return 0;
    unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
    return ((v*(unsigned long long)mask+127)/255)<<shift;
}
int kv_filter_init(KvFilter *f,int w){
    *f=(KvFilter){.w=w,.tag={-1,-1,-1}};
    if(w<=0||w>32768)return 0;
    f->rows=malloc((size_t)w*3*sizeof *f->rows);
    f->indices=malloc((size_t)w*3*sizeof *f->indices);
    if(!f->rows||!f->indices){kv_filter_free(f);return 0;}
    for(int x=0;x<w;x++)for(int k=0;k<3;k++)
        f->indices[3*x+k]=kv_pair(kv_reflect(kv_pair(x,w)+k-1,w),w);
    return 1;
}
void kv_filter_free(KvFilter *f){free(f->rows);free(f->indices);*f=(KvFilter){0};}
void kv_filter_line(KvFilter *f,const uint8_t *src,int h,int y,uint8_t *dst){
    int w=f->w;uint16_t *r[3];
    for(int k=0;k<3;k++){
        int sy=kv_reflect(y+k-1,h),slot=sy%3;
        r[k]=f->rows+(size_t)slot*w;
        if(f->tag[slot]==sy)continue;
        const uint8_t *line=src+(size_t)sy*w;
        for(int x=0;x<w;x++){
            const int *idx=f->indices+3*x;
            unsigned a=((idx[0]+sy)&1)?line[idx[0]]:15;
            unsigned b=((idx[1]+sy)&1)?line[idx[1]]:15;
            unsigned c=((idx[2]+sy)&1)?line[idx[2]]:15;
            r[k][x]=(uint16_t)(85*(a+c)+86*b);
        }
        f->tag[slot]=sy;
    }
    for(int x=0;x<w;x++)dst[x]=(uint8_t)((85u*(r[0][x]+r[2][x])+86u*r[1][x]+2048u)>>16);
}
/* Use XImage byte order, never assume host endian or framebuffer layout. */
static unsigned long image_pixel(XImage *im,int x,int y){
    int bytes=im->bits_per_pixel/8;
    if(im->xoffset||!(bytes==2||bytes==3||bytes==4)||im->bits_per_pixel!=bytes*8||im->format!=ZPixmap)return XGetPixel(im,x,y);
    const unsigned char *p=(const unsigned char *)im->data+(size_t)y*im->bytes_per_line+(size_t)x*bytes;
    unsigned long v=0;
    if(im->byte_order==LSBFirst)for(int i=bytes-1;i>=0;i--)v=(v<<8)|p[i];
    else for(int i=0;i<bytes;i++)v=(v<<8)|p[i];
    return v;
}
static void image_put(XImage *im,int x,int y,unsigned long v){
    int bytes=im->bits_per_pixel/8;
    if(im->xoffset||!(bytes==2||bytes==3||bytes==4)||im->bits_per_pixel!=bytes*8||im->format!=ZPixmap){XPutPixel(im,x,y,v);return;}
    unsigned char *p=(unsigned char *)im->data+(size_t)y*im->bytes_per_line+(size_t)x*bytes;
    for(int i=0;i<bytes;i++){p[im->byte_order==LSBFirst?i:bytes-1-i]=(unsigned char)v;v>>=8;}
}
typedef struct {unsigned long mask;unsigned shift;unsigned values[256];} Channel;
static Channel channel(unsigned long mask,unsigned weight){
    Channel c={0};if(!mask)return c;
    while(!(mask&1)){mask>>=1;c.shift++;}
    c.mask=mask;
    if(mask<=255)for(unsigned i=0;i<=mask;i++)c.values[i]=(unsigned)(i*255ull/mask)*weight;
    return c;
}
static unsigned weighted(unsigned long pixel,const Channel *c,unsigned weight){
    unsigned long n=(pixel>>c->shift)&c->mask;
    return c->mask<=255?c->values[n]:(unsigned)(n*255ull/c->mask)*weight;
}
/* Read screen in strips: only one byte per screen pixel plus one XImage strip. */
static uint8_t *snapshot_gray(Display *d,Window root,const XWindowAttributes *a){
    int w=a->width,h=a->height;
    uint8_t *src=malloc((size_t)w*h);if(!src)return NULL;
    for(int y=0;y<h;y+=64){
        int rows=h-y<64?h-y:64;
        XImage *im=XGetImage(d,root,0,y,(unsigned)w,(unsigned)rows,AllPlanes,ZPixmap);
        if(!im){free(src);return NULL;}
        Channel r=channel(im->red_mask,77),g=channel(im->green_mask,150),b=channel(im->blue_mask,29);
        for(int j=0;j<rows;j++)for(int x=0;x<w;x++){
            unsigned long px=image_pixel(im,x,j);
            src[(size_t)(y+j)*w+x]=(uint8_t)((weighted(px,&r,77)+weighted(px,&g,150)+weighted(px,&b,29)+128)>>12);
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
    KvFilter filter={0};uint8_t *line=malloc((size_t)w);
    if(!line||!kv_filter_init(&filter,w)){free(line);goto done;}
    ok=1;
    for(int y=0;y<h;y++){
        kv_filter_line(&filter,src,h,y,line);
        for(int x=0;x<w;x++)line[x]=(uint8_t)(17*line[x]);
        if(fwrite(line,1,(size_t)w,out)!=(size_t)w){ok=0;break;}
    }
    free(line);kv_filter_free(&filter);
    ok=ok&&fflush(out)==0;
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
    Pixmap pix=None;GC gc=NULL;KvFilter filter={0};uint8_t *line=malloc((size_t)w);
    XImage *im=XCreateImage(d,a.visual,(unsigned)a.depth,ZPixmap,0,NULL,(unsigned)w,64,32,0);
    if(!line||!kv_filter_init(&filter,w))goto done;
    if(!im)goto done;
    im->data=calloc(64,(size_t)im->bytes_per_line);if(!im->data)goto done;
    pix=XCreatePixmap(d,root,(unsigned)w,(unsigned)h,(unsigned)a.depth);
    if(!pix)goto done;
    gc=XCreateGC(d,pix,0,NULL);
    if(!gc){XFreePixmap(d,pix);pix=None;goto done;}
    unsigned long palette[16];
    for(unsigned v=0;v<16;v++)palette[v]=gray_channel(17*v,a.visual->red_mask)|gray_channel(17*v,a.visual->green_mask)|gray_channel(17*v,a.visual->blue_mask);
    for(int y=0;y<h;y+=64){
        int rows=h-y<64?h-y:64;
        for(int j=0;j<rows;j++){
            kv_filter_line(&filter,src,h,y+j,line);
            for(int x=0;x<w;x++)image_put(im,x,j,palette[line[x]]);
        }
        XPutImage(d,pix,gc,im,0,0,0,y,(unsigned)w,(unsigned)rows);
    }
done:
    if(gc)XFreeGC(d,gc);
    if(im)XDestroyImage(im);
    kv_filter_free(&filter);free(line);free(src);return pix;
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

void kv_sleep_symbol(Display *d,Window win){
    XWindowAttributes a;if(!XGetWindowAttributes(d,win,&a))return;
    GC gc=XCreateGC(d,win,0,NULL);
    int side=a.width<a.height?a.width:a.height;side=side/4;
    int x=(a.width-side)/2,y=(a.height-side)/2;
    XSetForeground(d,gc,WhitePixel(d,DefaultScreen(d)));
    XFillArc(d,win,gc,x-side/8,y-side/8,(unsigned)(side+side/4),(unsigned)(side+side/4),0,360*64);
    XSetForeground(d,gc,BlackPixel(d,DefaultScreen(d)));
    XSetLineAttributes(d,gc,side/24+1,LineSolid,CapRound,JoinRound);
    XPoint book[]={{(short)(x+side/8),(short)(y+side/3)},{(short)(x+side/2),(short)(y+side/2)},{(short)(x+7*side/8),(short)(y+side/3)},{(short)(x+7*side/8),(short)(y+3*side/4)},{(short)(x+side/2),(short)(y+7*side/8)},{(short)(x+side/8),(short)(y+3*side/4)},{(short)(x+side/8),(short)(y+side/3)}};
    XDrawLines(d,win,gc,book,7,CoordModeOrigin);
    XDrawLine(d,win,gc,x+side/2,y+side/2,x+side/2,y+7*side/8);
    for(int i=0;i<2;i++){
        int u=x+side/2+i*side/5,v=y+side/8-i*side/8,z=side/6;
        XDrawLine(d,win,gc,u,v,u+z,v);XDrawLine(d,win,gc,u+z,v,u,v+z);XDrawLine(d,win,gc,u,v+z,u+z,v+z);
    }
    XFreeGC(d,gc);XSync(d,False);
}
