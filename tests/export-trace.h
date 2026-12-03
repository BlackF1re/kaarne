#ifndef EXPORT_TRACE_H
#define EXPORT_TRACE_H
#include "kaarne/ui.h"
#include <stdio.h>
void trace_open(const char *directory,const char *prefix);
void trace_begin(Display *d,Drawable origin,int w,int h,const char *name);
void trace_end(void);
void trace_surface(KuCanvas *c,KuRect r,int radius,KuColor fill,KuColor border,int stroke);
void trace_text(KuCanvas *c,KuRect r,KuFont font,KuColor color,const char *s,size_t n,int ell,int center);
void trace_path(KuCanvas *c,const XPoint *points,int n,KuColor color);
void trace_image(const char *path,int w,int h);
void trace_gc_path(Display *d,Drawable win,GC gc,const XPoint *points,int n);
void trace_gc_arc(Display *d,Drawable win,GC gc,int x,int y,unsigned w,unsigned h);
void trace_target(Display *,Drawable,KuRect,int,int,int,const char *);
void trace_mask(KuCanvas *,int,int,const uint64_t *,int,int,KuColor);
void trace_clip_fill(KuCanvas *,KuRect,int,KuColor);
void trace_polygon(KuCanvas *,const XPoint *,int,KuColor);
int trace_control_begin(KuCanvas *,const char *,KuRect,int,int,int);
void trace_control_end(int *);
void trace_meta(const char *,int,int,int,int);
#endif
