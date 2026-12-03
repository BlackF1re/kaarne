#define _POSIX_C_SOURCE 200809L
#include "export-trace.h"
#include <X11/Xutil.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static FILE *logfile;
static char folder[4096],prefix[64],image[4096];
static Display *display;
static Drawable page;
static int width,height,seq,ox,oy;
static int active;
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static void offset(Display *d,Drawable w,int *x,int *y){
    Window child;*x=*y=0;
    XTranslateCoordinates(d,w,DefaultRootWindow(d),0,0,x,y,&child);
    *x-=ox;*y-=oy;
}
static unsigned shade(KuCanvas *c,KuColor color){return (c->colors[color].color.red+128u)/257u;}
static void hex(const char *s,size_t n){for(size_t i=0;i<n;i++)fprintf(logfile,"%02x",(unsigned char)s[i]);}
void trace_open(const char *directory,const char *name){
    snprintf(folder,sizeof folder,"%s",directory);snprintf(prefix,sizeof prefix,"%s",name);
    char path[8192];snprintf(path,sizeof path,"%s/%s.tsv",folder,prefix);
    logfile=fopen(path,"w");assert(logfile);
}
void trace_begin(Display *d,Drawable origin,int w,int h,const char *name){
    assert(logfile&&!active);
    display=d;page=origin;width=w;height=h;ox=oy=0;offset(d,origin,&ox,&oy);
    snprintf(image,sizeof image,"%s/%s-%03d.ppm",folder,prefix,++seq);
    fprintf(logfile,"PAGE\t%s\t%d\t%d\t%s-%03d.ppm\n",name,w,h,prefix,seq);
    active=1;
}
static void rect(Display *d,Drawable win,KuRect r,int rad,unsigned fill,unsigned border,int stroke){
    if(!active||r.w<=0||r.h<=0)return;
    int x,y;offset(d,win,&x,&y);
    fprintf(logfile,"RECT\t%d\t%d\t%d\t%d\t%d\t%u\t%u\t%d\n",x+r.x,y+r.y,r.w,r.h,rad,fill,border,stroke);
}
void trace_surface(KuCanvas *c,KuRect r,int radius,KuColor fill,KuColor border,int stroke){
    if(!active)return;
    if(c->clipped){KuRect q=ku_intersect(r,c->clip);if(!q.w||!q.h)return;}
    radius=max(0,min(radius,min(r.w,r.h)/2));stroke=max(0,min(stroke,min(r.w,r.h)/2));
    rect(c->display,c->drawable,r,radius,shade(c,fill),shade(c,border),stroke);
}
void trace_text(KuCanvas *c,KuRect r,KuFont font,KuColor color,const char *s,size_t n,int ell,int center){
    if(!active||!s||(!n&&!ell)||r.w<=0||r.h<=0)return;
    static const int sizes[]={18,20,24,32};
    int x,y;offset(c->display,c->drawable,&x,&y);
    const char *family="DejaVu Sans";
    FcChar8 *fc=NULL;
    if(c->fonts[font]&&FcPatternGetString(c->fonts[font]->pattern,FC_FAMILY,0,&fc)==FcResultMatch)family=(const char *)fc;
    fprintf(logfile,"TEXT\t%d\t%d\t%d\t%d\t%d\t%u\t%d\t%d\t",x+r.x,y+r.y,r.w,r.h,(sizes[font]*c->font_percent+50)/100,shade(c,color),center,font==KU_TITLE);
    hex(family,strlen(family));fputc('\t',logfile);hex(s,n);if(ell)hex("…",3);fputc('\n',logfile);
}
static void path(Display *d,Drawable win,const XPoint *points,int n,unsigned color,int line){
    if(!active||n<2)return;
    int x,y;offset(d,win,&x,&y);
    fprintf(logfile,"PATH\t%u\t%d",color,line);
    for(int i=0;i<n;i++)fprintf(logfile,"\t%d,%d",x+points[i].x,y+points[i].y);
    fputc('\n',logfile);
}
void trace_path(KuCanvas *c,const XPoint *points,int n,KuColor color){path(c->display,c->drawable,points,n,shade(c,color),2);}
static unsigned gc_gray(Display *d,GC gc,int *line){
    XGCValues values={0};XGetGCValues(d,gc,GCForeground|GCLineWidth,&values);
    XColor color={.pixel=values.foreground};XQueryColor(d,DefaultColormap(d,DefaultScreen(d)),&color);
    *line=values.line_width?values.line_width:1;return (color.red+128u)/257u;
}
void trace_gc_path(Display *d,Drawable win,GC gc,const XPoint *points,int n){
    int line;unsigned color=gc_gray(d,gc,&line);path(d,win,points,n,color,line);
}
void trace_gc_arc(Display *d,Drawable win,GC gc,int x,int y,unsigned w,unsigned h){
    int line;unsigned color=gc_gray(d,gc,&line);
    rect(d,win,(KuRect){x,y,(int)w,(int)h},(int)min((int)w,(int)h)/2,color,color,0);
}
void trace_image(const char *path,int w,int h){
    if(active)fprintf(logfile,"IMAGE\t0\t0\t%d\t%d\t%s\n",w,h,path);
}
static unsigned component(unsigned long p,unsigned long mask){
    if(!mask)return 0;
    unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
    return (unsigned)(((p>>shift)&mask)*255ull/mask);
}
void trace_end(void){
    assert(active);
    XSync(display,False);
    XImage *im=XGetImage(display,page,0,0,(unsigned)width,(unsigned)height,AllPlanes,ZPixmap);
    assert(im);
    FILE *f=fopen(image,"wb");assert(f);
    fprintf(f,"P6\n%d %d\n255\n",width,height);
    for(int y=0;y<height;y++)for(int x=0;x<width;x++){
        unsigned long p=XGetPixel(im,x,y);
        fputc((int)component(p,im->red_mask),f);
        fputc((int)component(p,im->green_mask),f);
        fputc((int)component(p,im->blue_mask),f);
    }
    fclose(f);XDestroyImage(im);
    fputs("END\n",logfile);fflush(logfile);active=0;
}

void trace_target(Display *d,Drawable win,KuRect r,int action,int arg,int enabled,const char *surface){
    if(!active)return;int x,y;offset(d,win,&x,&y);
    fprintf(logfile,"TARGET\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n",x+r.x,y+r.y,r.w,r.h,action,arg,enabled,surface);
}
void trace_mask(KuCanvas *c,int ox,int oy,const uint64_t *rows,int first,int count,KuColor col){
    if(!active)return;int x,y;offset(c->display,c->drawable,&x,&y);
    fprintf(logfile,"MASK\t%d\t%d\t%u\t%d",x+ox,y+oy,shade(c,col),first);
    for(int i=0;i<count;i++)fprintf(logfile,"\t%010llx",(unsigned long long)rows[i]);fputc('\n',logfile);
}
void trace_clip_fill(KuCanvas *c,KuRect r,int radius,KuColor col){
    if(!active)return;int x,y;offset(c->display,c->drawable,&x,&y);
    KuRect q=c->clipped?ku_intersect(r,c->clip):r;
    if(q.w<=0||q.h<=0)return;
    if(q.x==r.x&&q.y==r.y&&q.w==r.w&&q.h==r.h){rect(c->display,c->drawable,r,radius,shade(c,col),shade(c,col),0);return;}
    fprintf(logfile,"CLIPRECT\t%d\t%d\t%d\t%d\t%d\t%u\t%d\t%d\t%d\t%d\n",x+r.x,y+r.y,r.w,r.h,radius,shade(c,col),x+q.x,y+q.y,q.w,q.h);
}
void trace_polygon(KuCanvas *c,const XPoint *p,int n,KuColor col){
    if(!active)return;int x,y;offset(c->display,c->drawable,&x,&y);
    fprintf(logfile,"POLY\t%u",shade(c,col));for(int i=0;i<n;i++)fprintf(logfile,"\t%d,%d",x+p[i].x,y+p[i].y);fputc('\n',logfile);
}

int trace_control_begin(KuCanvas *c,const char *name,KuRect r,int a,int b,int f){
    if(!active)return 0;int x,y;offset(c->display,c->drawable,&x,&y);
    fprintf(logfile,"CONTROL\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n",name,x+r.x,y+r.y,r.w,r.h,a,b,f);return 1;
}
void trace_control_end(int *p){if(*p&&active)fputs("ENDCONTROL\n",logfile);}
void trace_meta(const char *key,int a,int b,int c,int d){if(active)fprintf(logfile,"META\t%s\t%d\t%d\t%d\t%d\n",key,a,b,c,d);}
