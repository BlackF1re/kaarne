/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <fontconfig/fontconfig.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static const unsigned char shades[KU_COLOR_COUNT]={255,238,204,119,85,153,34,0};
static const int sizes[KU_FONT_COUNT]={18,20,24,32};

static void font_preference(KuCanvas *c){
    strcpy(c->font_family,"Roboto");
    const char *base=getenv("XDG_CONFIG_HOME"),*home=getenv("HOME");
    char path[4096];int n;
    if(base&&*base)n=snprintf(path,sizeof path,"%s/kaarne/ui-font",base);
    else if(home&&*home)n=snprintf(path,sizeof path,"%s/.config/kaarne/ui-font",home);
    else return;
    if(n<0||(size_t)n>=sizeof path)return;
    FILE *file=fopen(path,"r");if(!file)return;
    char family[128],font[4096];
    if(fgets(family,sizeof family,file)&&strchr(family,'\n')&&fgets(font,sizeof font,file)&&strchr(font,'\n')){
        family[strcspn(family,"\r\n")]=0;font[strcspn(font,"\r\n")]=0;
        if(*family&&font[0]=='/'&&FcConfigAppFontAddFile(NULL,(const FcChar8 *)font))
            snprintf(c->font_family,sizeof c->font_family,"%s",family);
    }
    fclose(file);
}
static XftFont *font_open(KuCanvas *c,const char *family,int size,bool bold) {
    return XftFontOpen(c->display,DefaultScreen(c->display),
        XFT_FAMILY,XftTypeString,family,
        XFT_PIXEL_SIZE,XftTypeDouble,(double)size,
        XFT_WEIGHT,XftTypeInteger,bold?FC_WEIGHT_BOLD:FC_WEIGHT_REGULAR,
        XFT_RGBA,XftTypeInteger,FC_RGBA_NONE,
        XFT_ANTIALIAS,XftTypeBool,True,NULL);
}

bool ku_open(KuCanvas *c,Display *d,Drawable target,Visual *v,Colormap map) {
    if(!c||!d||!target||!v)return false;
    *c=(KuCanvas){.display=d,.drawable=target,.visual=v,.colormap=map,.font_percent=100};
    c->gc=XCreateGC(d,target,0,NULL);
    c->draw=XftDrawCreate(d,target,v,map);
    if(!c->gc||!c->draw)goto fail;
    for(unsigned i=0;i<KU_COLOR_COUNT;i++){
        unsigned short g=(unsigned short)(shades[i]*257u);
        XRenderColor color={g,g,g,65535};
        if(!XftColorAllocValue(d,v,map,&color,&c->colors[i]))goto fail;
        c->allocated++;
    }
    font_preference(c);
    c->fonts[KU_BODY]=font_open(c,c->font_family,sizes[KU_BODY],false);
    if(!c->fonts[KU_BODY])goto fail;
    return true;
fail:
    ku_close(c);return false;
}
void ku_theme(KuCanvas *c,int theme){
    static const int light[]={15,14,12,7,5,9,2,0};
    static const int dark[]={0,2,4,8,11,6,13,15};
    for(int i=0;i<KU_COLOR_COUNT;i++){
        int n=(theme==1?dark:light)[i];if(theme==2)n=n>=8?15:0;
        XRenderColor color={(unsigned short)(n*4369u),(unsigned short)(n*4369u),(unsigned short)(n*4369u),65535};
        XftColor next;
        if(XftColorAllocValue(c->display,c->visual,c->colormap,&color,&next)){
            XftColorFree(c->display,c->visual,c->colormap,&c->colors[i]);c->colors[i]=next;
        }
    }
}
void ku_close(KuCanvas *c) {
    if(!c||!c->display)return;
    for(unsigned i=0;i<KU_FONT_COUNT;i++){
        if(c->fonts[i])XftFontClose(c->display,c->fonts[i]);
        if(c->fallback[i])XftFontClose(c->display,c->fallback[i]);
    }
    for(unsigned i=0;i<c->allocated;i++)
        XftColorFree(c->display,c->visual,c->colormap,&c->colors[i]);
    if(c->draw)XftDrawDestroy(c->draw);
    if(c->gc)XFreeGC(c->display,c->gc);
    *c=(KuCanvas){0};
}
void ku_target(KuCanvas *c,Drawable target){
    c->drawable=target;XftDrawChange(c->draw,target);ku_unclip(c);
}
static bool good(KuRect r){
    return r.w>0&&r.h>0&&r.w<=KU_MAX_DIM&&r.h<=KU_MAX_DIM&&
        r.x>=-16384&&r.y>=-16384&&r.x<=16384&&r.y<=16384;
}
void ku_clip(KuCanvas *c,KuRect r){
    if(!good(r))r=(KuRect){0,0,0,0};
    XRectangle xr={(short)r.x,(short)r.y,(unsigned short)r.w,(unsigned short)r.h};
    XSetClipRectangles(c->display,c->gc,0,0,&xr,1,Unsorted);
    XftDrawSetClipRectangles(c->draw,0,0,&xr,1);
    c->clipped=true;c->clip=r;
}
void ku_unclip(KuCanvas *c){
    XSetClipMask(c->display,c->gc,None);XftDrawSetClip(c->draw,NULL);
    c->clipped=false;
}
static void color(KuCanvas *c,KuColor col){
    XSetForeground(c->display,c->gc,c->colors[col].pixel);
}
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static KuRect inset(KuRect r,int d){
    return (KuRect){r.x+d,r.y+d,r.w-2*d,r.h-2*d};
}
static void fill(KuCanvas *c,KuRect r,int radius,KuColor col){
    if(!good(r))return;
    if(c->clipped){KuRect q=ku_intersect(r,c->clip);if(!q.w||!q.h)return;}
    radius=max(0,min(radius,min(r.w,r.h)/2));
    color(c,col);
    if(!radius){
        XFillRectangle(c->display,c->drawable,c->gc,r.x,r.y,(unsigned)r.w,(unsigned)r.h);
        return;
    }
    int d=radius*2;
    if(r.w>d)XFillRectangle(c->display,c->drawable,c->gc,r.x+radius,r.y,(unsigned)(r.w-d),(unsigned)r.h);
    if(r.h>d)XFillRectangle(c->display,c->drawable,c->gc,r.x,r.y+radius,(unsigned)r.w,(unsigned)(r.h-d));
    XArc arcs[4]={
        {(short)r.x,(short)r.y,(unsigned short)d,(unsigned short)d,0,360*64},
        {(short)(r.x+r.w-d),(short)r.y,(unsigned short)d,(unsigned short)d,0,360*64},
        {(short)r.x,(short)(r.y+r.h-d),(unsigned short)d,(unsigned short)d,0,360*64},
        {(short)(r.x+r.w-d),(short)(r.y+r.h-d),(unsigned short)d,(unsigned short)d,0,360*64}};
    XFillArcs(c->display,c->drawable,c->gc,arcs,4);
}
void ku_surface(KuCanvas *c,KuRect r,int radius,KuColor f,KuColor border,int stroke){
    if(!good(r))return;
    stroke=max(0,min(stroke,min(r.w,r.h)/2));
    if(stroke){fill(c,r,radius,border);fill(c,inset(r,stroke),max(0,radius-stroke),f);}
    else fill(c,r,radius,f);
}
void ku_clear(KuCanvas *c,KuRect r){fill(c,r,0,KU_PAPER);}

/* Decode one scalar, replacing malformed bytes without reading past the limit. */
static size_t decode(const unsigned char *s,size_t n,FcChar32 *cp){
    unsigned a=s[0];*cp=0xfffd;
    if(a<128){if(a>=32&&a!=127)*cp=a;return 1;}
    size_t k=a>=0xc2&&a<=0xdf?2:a>=0xe0&&a<=0xef?3:a>=0xf0&&a<=0xf4?4:0;
    if(!k||k>n)return 1;
    FcChar32 v=a&((1u<<(7-k))-1u);
    for(size_t i=1;i<k;i++){if((s[i]&0xc0)!=0x80)return 1;v=(v<<6)|(s[i]&63u);}
    if((k==2&&v<128)||(k==3&&v<2048)||(k==4&&v<65536)||
       v>0x10ffff||(v>=0xd800&&v<=0xdfff))return 1;
    *cp=v;return k;
}
void ku_font_scale(KuCanvas *c,int percent){
    if(!c||percent<40||percent>120||percent==c->font_percent)return;
    for(int i=0;i<KU_FONT_COUNT;i++){
        if(c->fonts[i])XftFontClose(c->display,c->fonts[i]);
        if(c->fallback[i])XftFontClose(c->display,c->fallback[i]);
        c->fonts[i]=c->fallback[i]=NULL;
    }
    c->font_percent=percent;
}
void ku_reload_font(KuCanvas *c){
    if(!c)return;
    for(int i=0;i<KU_FONT_COUNT;i++){if(c->fonts[i])XftFontClose(c->display,c->fonts[i]);c->fonts[i]=NULL;}
    font_preference(c);
}
static XftFont *pick(KuCanvas *c,KuFont f,FcChar32 cp){
    int size=(sizes[f]*c->font_percent+50)/100;
    if(!c->fonts[f])c->fonts[f]=font_open(c,c->font_family[0]?c->font_family:"Roboto",size,f==KU_TITLE);
    XftFont *a=c->fonts[f];
    if(a&&XftCharExists(c->display,a,cp))return a;
    if(!c->fallback[f])c->fallback[f]=font_open(c,"DejaVu Sans",size,f==KU_TITLE);
    XftFont *b=c->fallback[f];
    if(b&&XftCharExists(c->display,b,cp))return b;
    return a?a:b;
}
static int advance(KuCanvas *c,XftFont *f,FcChar32 cp){
    if(!f)return 0;
    XGlyphInfo ext;
    XftTextExtents32(c->display,f,&cp,1,&ext);return ext.xOff;
}
static size_t bounded_len(const char *s){
    size_t n=0;while(n<KU_TEXT_LIMIT&&s[n])n++;return n;
}
static int measure(KuCanvas *c,KuFont f,const char *s,size_t n){
    int w=0;
    for(size_t i=0;i<n;){FcChar32 cp;i+=decode((const unsigned char *)s+i,n-i,&cp);w+=advance(c,pick(c,f,cp),cp);}
    return w;
}
/* Fixed-size batches avoid a protocol request for every character. */
typedef struct { XftCharFontSpec spec[64]; int count; } GlyphBatch;
static void flush(KuCanvas *c,KuColor col,GlyphBatch *b){
    if(b->count)XftDrawCharFontSpec(c->draw,&c->colors[col],b->spec,b->count);
    b->count=0;
}
static void glyph(KuCanvas *c,KuFont f,KuColor col,FcChar32 cp,int *x,int baseline,GlyphBatch *b){
    XftFont *font=pick(c,f,cp);if(!font)return;
    if(b->count==64)flush(c,col,b);
    b->spec[b->count++]=(XftCharFontSpec){.font=font,.ucs4=cp,.x=(short)*x,.y=(short)baseline};
    *x+=advance(c,font,cp);
}
static int baseline(KuCanvas *c,KuFont f,KuRect r){
    XftFont *font=pick(c,f,'M');
    if(!font)return r.y+r.h/2;
    return r.y+(r.h-font->ascent-font->descent)/2+font->ascent;
}
static void restore_clip(KuCanvas *c,bool clipped,KuRect old){
    if(clipped)ku_clip(c,old);else ku_unclip(c);
}
int ku_text_width(KuCanvas *c,KuFont f,const char *s){return measure(c,f,s,strlen(s));}
void ku_text(KuCanvas *c,KuRect r,KuFont f,KuColor col,const char *s,bool center){
    if(!s||!good(r))return;
    bool clipped=c->clipped;KuRect old=c->clip;
    if(clipped){KuRect q=ku_intersect(r,old);if(!q.w||!q.h)return;}
    ku_clip(c,clipped?ku_intersect(r,old):r);
    size_t n=bounded_len(s);
    int full=measure(c,f,s,n), ell=advance(c,pick(c,f,0x2026),0x2026);
    bool cut=full>r.w;
    int x=r.x+(center&&!cut?(r.w-full)/2:0),y=baseline(c,f,r),used=0;
    GlyphBatch batch={0};
    for(size_t i=0;i<n;){
        FcChar32 cp;i+=decode((const unsigned char *)s+i,n-i,&cp);
        int w=advance(c,pick(c,f,cp),cp);
        if(used+w+(cut?ell:0)>r.w)break;
        glyph(c,f,col,cp,&x,y,&batch);used+=w;
    }
    if(cut&&ell<=r.w)glyph(c,f,col,0x2026,&x,y,&batch);
    flush(c,col,&batch);
    restore_clip(c,clipped,old);
}
void ku_battery(KuCanvas *c,int x,int y,int percent,bool charging,bool full,const char *label){
    const KuRect r={x,y,74,62};
    bool clipped=c->clipped;KuRect old=c->clip;
    KuRect outer=clipped?ku_intersect(r,old):r;
    if(outer.w<=0||outer.h<=0)return;
    ku_clip(c,outer);
    KuRect terminal={x+67,y+17,6,13},body={x,y+10,69,28},inside={x+5,y+15,59,18};
    fill(c,terminal,3,KU_ACTION);
    ku_surface(c,body,8,KU_PAPER,KU_ACTION,3);
    int p=full?100:max(0,min(100,percent));
    int units=inside.w*p;
    int whole=units/100,rem=units%100;
    if(whole){
        ku_clip(c,ku_intersect(outer,(KuRect){inside.x,inside.y,whole,inside.h}));
        fill(c,inside,3,KU_ACTION);
    }
    /* A sub-pixel edge uses the existing gray palette: even a 59px fill
       has a visually distinct transition for each integer percentage. */
    if(rem&&whole<inside.w){
        KuColor edge=rem>=75?KU_ACTION:rem>=50?KU_MUTED:rem>=25?KU_CONTROL:KU_LINE;
        ku_clip(c,ku_intersect(outer,(KuRect){inside.x+whole,inside.y,1,inside.h}));
        fill(c,inside,3,edge);
    }
    ku_clip(c,outer);
    if(charging&&!full){
        /* Rounded version of the approved lightning silhouette; a paper
           outline separates the bolt from both empty and filled regions. */
        XPoint bolt[]={{(short)(x+36),(short)(y+3)},{(short)(x+38),(short)(y+2)},
            {(short)(x+39),(short)(y+5)},{(short)(x+37),(short)(y+15)},
            {(short)(x+43),(short)(y+15)},{(short)(x+45),(short)(y+17)},
            {(short)(x+34),(short)(y+35)},{(short)(x+32),(short)(y+36)},
            {(short)(x+31),(short)(y+33)},{(short)(x+32),(short)(y+22)},
            {(short)(x+26),(short)(y+22)},{(short)(x+25),(short)(y+20)},
            {(short)(x+36),(short)(y+3)}};
        int n=(int)(sizeof bolt/sizeof bolt[0]);
        XSetForeground(c->display,c->gc,c->colors[KU_PAPER].pixel);
        XSetLineAttributes(c->display,c->gc,5,LineSolid,CapRound,JoinRound);
        XDrawLines(c->display,c->drawable,c->gc,bolt,n,CoordModeOrigin);
        XSetForeground(c->display,c->gc,c->colors[KU_ACTION].pixel);
        XFillPolygon(c->display,c->drawable,c->gc,bolt,n-1,Nonconvex,CoordModeOrigin);
        XSetLineAttributes(c->display,c->gc,1,LineSolid,CapRound,JoinRound);
        XDrawLines(c->display,c->drawable,c->gc,bolt,n,CoordModeOrigin);
        XSetLineAttributes(c->display,c->gc,0,LineSolid,CapButt,JoinMiter);
    }
    if(label&&*label)ku_text(c,(KuRect){x,y+38,69,24},KU_META,KU_ACTION,label,true);
    restore_clip(c,clipped,old);
}
size_t ku_field_cursor(KuCanvas *c,KuRect r,const char *s,size_t cursor,bool focused,int x){
    size_t n=bounded_len(s);
    if(cursor>n)cursor=n;
    int scroll=focused?max(0,measure(c,KU_BODY,s,cursor)-r.w+36):0;
    int position=x-r.x-16+scroll,w=0;
    for(size_t i=0;i<n;){
        FcChar32 cp;
        size_t next=i+decode((const unsigned char *)s+i,n-i,&cp);
        int width=advance(c,pick(c,KU_BODY,cp),cp);
        if(position<w+(width+1)/2)return i;
        w+=width;i=next;
    }
    return n;
}

void ku_edit_field(KuCanvas *c,KuRect r,const char *s,size_t cursor,unsigned flags){
    if(!good(r))return;
    ku_surface(c,r,16,KU_PAPER,flags&KU_FOCUSED?KU_INK:KU_CONTROL,flags&KU_FOCUSED?3:2);
    if(!s)return;
    KuRect area={r.x+16,r.y+4,r.w-32,r.h-8};
    if(!good(area))return;
    size_t n=bounded_len(s);if(cursor>n)cursor=n;
    while(cursor>0&&cursor<n&&((unsigned char)s[cursor]&0xc0)==0x80)cursor--;
    bool clipped=c->clipped;KuRect old=c->clip;
    ku_clip(c,clipped?ku_intersect(area,old):area);
    int cw=measure(c,KU_BODY,s,cursor);
    int scroll=(flags&KU_FOCUSED)?max(0,cw-area.w+4):0;
    int x=area.x-scroll,y=baseline(c,KU_BODY,area);
    GlyphBatch batch={0};
    KuColor col=flags&KU_UNAVAILABLE?KU_MUTED:KU_INK;
    for(size_t i=0;i<n;){
        FcChar32 cp;i+=decode((const unsigned char *)s+i,n-i,&cp);
        int w=advance(c,pick(c,KU_BODY,cp),cp);
        if(x>=area.x+area.w)break;
        if(x+w>area.x)glyph(c,KU_BODY,col,cp,&x,y,&batch);
        else x+=w;
    }
    flush(c,col,&batch);
    if((flags&KU_FOCUSED)&&!(flags&KU_UNAVAILABLE))
        fill(c,(KuRect){area.x+cw-scroll,area.y+8,2,max(1,area.h-16)},0,KU_INK);
    restore_clip(c,clipped,old);
    if(flags&KU_ERROR)fill(c,(KuRect){r.x+16,r.y+r.h-7,r.w-32,3},0,KU_INK);
}

/* Small normalized line icons: no SVG parser, raster cache or extra library. */
typedef struct { int x,y; } Point;
static void path(KuCanvas *c,KuRect r,const Point *p,size_t n,KuColor col){
    if(n>16||!n)return;
    XPoint points[16];
    int side=min(r.w,r.h),ox=r.x+(r.w-side)/2,oy=r.y+(r.h-side)/2;
    for(size_t i=0;i<n;i++)points[i]=(XPoint){(short)(ox+p[i].x*side/24),(short)(oy+p[i].y*side/24)};
    color(c,col);
    XSetLineAttributes(c->display,c->gc,2,LineSolid,CapRound,JoinRound);
    XDrawLines(c->display,c->drawable,c->gc,points,(int)n,CoordModeOrigin);
}
#define P(...) path(c,r,(Point[]){__VA_ARGS__},sizeof((Point[]){__VA_ARGS__})/sizeof(Point),col)
void ku_icon(KuCanvas *c,KuRect r,KuIcon icon,KuColor col){
    if(!good(r))return;
    if(c->clipped){KuRect q=ku_intersect(r,c->clip);if(!q.w||!q.h)return;}
    if(c->icon_renderer&&c->icon_renderer(c->icon_context,r,icon,col))return;
    ku_icon_native(c,r,icon,col);
}
void ku_icon_native(KuCanvas *c,KuRect r,KuIcon icon,KuColor col){
    if(!good(r))return;
    if(c->clipped){KuRect q=ku_intersect(r,c->clip);if(!q.w||!q.h)return;}
    int side=min(r.w,r.h);
    r=(KuRect){r.x+(r.w-side)/2,r.y+(r.h-side)/2,side,side};
    bool clipped=c->clipped;KuRect old=c->clip;
    ku_clip(c,clipped?ku_intersect(r,old):r);
    switch(icon){
    case KU_HOME:P({3,11},{12,3},{21,11},{19,11},{19,21},{14,21},{14,15},{10,15},{10,21},{5,21},{5,11});break;
    case KU_GRID:
        for(int y=3;y<=15;y+=12) {
            for(int x=3;x<=15;x+=12) {
                P({x,y},{x+6,y},{x+6,y+6},{x,y+6},{x,y});
            }
        }
        break;
    case KU_WINDOWS:P({3,8},{3,21},{16,21},{16,8},{3,8});P({8,5},{21,5},{21,17});break;
    case KU_SETTINGS:P({9,3},{15,3},{16,6},{20,7},{21,12},{19,15},{19,19},{15,21},{12,19},{8,21},{4,18},{5,14},{3,10},{6,6},{9,6},{9,3});P({9,10},{15,10},{15,15},{9,15},{9,10});break;
    case KU_WIFI:P({2,8},{7,5},{12,4},{17,5},{22,8});P({5,12},{9,10},{15,10},{19,12});P({9,16},{12,14},{15,16});P({12,19},{12,20});break;
    case KU_BATTERY:P({2,7},{19,7},{19,17},{2,17},{2,7});P({21,10},{22,10},{22,14},{21,14});P({5,10},{15,10});P({5,14},{15,14});break;
    case KU_SUN:P({8,8},{12,6},{16,8},{18,12},{16,16},{12,18},{8,16},{6,12},{8,8});P({12,1},{12,3});P({12,21},{12,23});P({1,12},{3,12});P({21,12},{23,12});break;
    case KU_KEYBOARD:P({2,6},{22,6},{22,18},{2,18},{2,6});for(int x=6;x<=18;x+=4)P({x,10},{x+1,10});P({7,14},{17,14});break;
    case KU_REFRESH:P({20,9},{18,5},{12,3},{6,5},{3,10},{4,16},{9,20},{15,20},{20,16});P({20,3},{20,9},{14,9});break;
    case KU_POWER:P({12,2},{12,11});P({7,5},{4,9},{3,14},{6,19},{12,21},{18,19},{21,14},{20,9},{17,5});break;
    case KU_FOLDER:P({2,6},{9,6},{11,9},{22,9},{22,20},{2,20},{2,6});break;
    case KU_TERMINAL:P({3,5},{21,5},{21,20},{3,20},{3,5});P({6,9},{10,12},{6,15});P({12,15},{18,15});break;
    case KU_LEFT:P({15,5},{8,12},{15,19});break;
    case KU_RIGHT:P({9,5},{16,12},{9,19});break;
    case KU_DOWN:P({3,9},{12,15},{21,9});break;
    case KU_UP:P({3,15},{12,9},{21,15});break;
    case KU_CLOSE:P({6,6},{18,18});P({18,6},{6,18});break;
    case KU_CHECK:P({4,12},{9,17},{20,6});break;
    case KU_PLUS:P({12,4},{12,20});P({4,12},{20,12});break;
    case KU_MINUS:P({4,12},{20,12});break;
    case KU_SEARCH:P({5,5},{10,3},{15,5},{17,10},{15,15},{10,17},{5,15},{3,10},{5,5});P({15,15},{21,21});break;
    case KU_MOON:P({13,3},{8,4},{4,8},{3,13},{5,18},{9,21},{14,21},{19,18},{21,14},{16,15},{12,12},{11,8},{13,3});break;
    case KU_LOCK:P({5,11},{19,11},{19,21},{5,21},{5,11});P({8,11},{8,6},{10,3},{14,3},{16,6},{16,11});P({12,15},{12,18});break;
    case KU_WIFI_OFF:P({2,8},{7,5},{12,4},{17,5},{22,8});P({5,12},{9,10},{15,10},{19,12});P({9,16},{12,14},{15,16});P({12,19},{12,20});P({3,3},{21,21});break;
    }
    restore_clip(c,clipped,old);
}
#undef P

/* Native-size 40px masks traced from the approved reader icon references.
 * A bounded batch of X rectangles preserves the exact monochrome silhouettes;
 * no pixmap cache, image decoder, extra process or theme-specific asset. */
/* Wi-Fi: all three arcs are concentric 5px round-ended strokes on the
 * same 40px grid, radii 9/16.5/24px, centre (19.5,31.5).
 * Filled/empty levels use identical masks. The slash and monitor dashes
 * use the same stroke width; the alert cuts a legible exclamation mark
 * into its badge. Masks are rasterized once, not during status updates. */
static const uint64_t glyph_wifi0[]={UINT64_C(0x00003c0000),UINT64_C(0x00007e0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x00007e0000),UINT64_C(0x00003c0000)};
#define GLYPH_wifi0 glyph_wifi0,28,(int)(sizeof glyph_wifi0/sizeof glyph_wifi0[0])
static const uint64_t glyph_wifi1[]={UINT64_C(0x0001ff8000),UINT64_C(0x0003ffc000),UINT64_C(0x000ffff000),UINT64_C(0x000ffff000),UINT64_C(0x001ffff800),UINT64_C(0x000f81f000),UINT64_C(0x000e007000)};
#define GLYPH_wifi1 glyph_wifi1,21,(int)(sizeof glyph_wifi1/sizeof glyph_wifi1[0])
static const uint64_t glyph_wifi2[]={UINT64_C(0x0000ff0000),UINT64_C(0x0007ffe000),UINT64_C(0x001ffff800),UINT64_C(0x007ffffe00),UINT64_C(0x00ffffff00),UINT64_C(0x01ff00ff80),UINT64_C(0x03fc003fc0),UINT64_C(0x03f0000fc0),UINT64_C(0x01e0000780)};
#define GLYPH_wifi2 glyph_wifi2,13,(int)(sizeof glyph_wifi2/sizeof glyph_wifi2[0])
static const uint64_t glyph_wifi3[]={UINT64_C(0x0007ffe000),UINT64_C(0x003ffffc00),UINT64_C(0x00ffffff00),UINT64_C(0x03ffffffc0),UINT64_C(0x07ffffffe0),UINT64_C(0x1ffc003ff8),UINT64_C(0x3fe00007fc),UINT64_C(0x7f800001fe),UINT64_C(0x7f000000fe),UINT64_C(0x7c0000003e),UINT64_C(0x380000001c)};
#define GLYPH_wifi3 glyph_wifi3,6,(int)(sizeof glyph_wifi3/sizeof glyph_wifi3[0])
static const uint64_t glyph_disconnected[]={UINT64_C(0x0e00000000),UINT64_C(0x1f00000000),UINT64_C(0x1f80000000),UINT64_C(0x1fc7ffe000),UINT64_C(0x0fe7fffc00),UINT64_C(0x07f3ffff00),UINT64_C(0x03f9ffffc0),UINT64_C(0x01fcffffe0),UINT64_C(0x1cfe003ff8),UINT64_C(0x3e7f0007fc),UINT64_C(0x7f3f9f01fe),UINT64_C(0x7f1fcfe0fe),UINT64_C(0x7c0fe7f83e),UINT64_C(0x3867f3fe1c),UINT64_C(0x00f3f9ff00),UINT64_C(0x01f9fcff80),UINT64_C(0x03fcfe3fc0),UINT64_C(0x03f07f0fc0),UINT64_C(0x01e13f8780),UINT64_C(0x00039fc000),UINT64_C(0x000fcfe000),UINT64_C(0x000fe7f000),UINT64_C(0x001ff3f800),UINT64_C(0x000f81fc00),UINT64_C(0x000e00fe00),UINT64_C(0x00003c7f00),UINT64_C(0x00007e3f80),UINT64_C(0x0000ff1fc0),UINT64_C(0x0000ff0fe0),UINT64_C(0x0000ff07f0),UINT64_C(0x0000ff03f8),UINT64_C(0x00007e01f8),UINT64_C(0x00003c00f8),UINT64_C(0x0000000070)};
#define GLYPH_disconnected glyph_disconnected,3,(int)(sizeof glyph_disconnected/sizeof glyph_disconnected[0])
static const uint64_t glyph_alert[]={UINT64_C(0x0007ffe000),UINT64_C(0x003ffffc00),UINT64_C(0x00ffffff00),UINT64_C(0x03ffffffc0),UINT64_C(0x07ffffffe0),UINT64_C(0x1ffc003ff8),UINT64_C(0x3fe00007fc),UINT64_C(0x7f80ff01fe),UINT64_C(0x7f07ffe0fe),UINT64_C(0x7c1ffff83e),UINT64_C(0x387ffffe1c),UINT64_C(0x00ffffff00),UINT64_C(0x01ff00ff80),UINT64_C(0x03fc003fc0),UINT64_C(0x03f0000fc0),UINT64_C(0x01e1ff8780),UINT64_C(0x0003ffc000),UINT64_C(0x000fffe100),UINT64_C(0x000fffcfe0),UINT64_C(0x001fff9ff0),UINT64_C(0x000f813c78),UINT64_C(0x000e007c7c),UINT64_C(0x00003c7c7c),UINT64_C(0x00007e7c7c),UINT64_C(0x0000ff7c7c),UINT64_C(0x0000ff7ffc),UINT64_C(0x0000ff7c7c),UINT64_C(0x0000ff3c78),UINT64_C(0x00007e1ef0),UINT64_C(0x00003c0fe0),UINT64_C(0x0000000100)};
#define GLYPH_alert glyph_alert,6,(int)(sizeof glyph_alert/sizeof glyph_alert[0])
static const uint64_t glyph_monitor[]={UINT64_C(0x00003c0000),UINT64_C(0x00003c0000),UINT64_C(0x00787e1e00),UINT64_C(0x00787e1e00),UINT64_C(0x007c3c3e00),UINT64_C(0x007c3c3e00),UINT64_C(0x107c003e08),UINT64_C(0x7838001c1e),UINT64_C(0x7c00ff003e),UINT64_C(0x7e07ffe07e),UINT64_C(0x7e1ffff87e),UINT64_C(0x3c7ffffe3c),UINT64_C(0x00ffffff00),UINT64_C(0x01ff00ff80),UINT64_C(0x03fc003fc0),UINT64_C(0x03f0180fc0),UINT64_C(0x01e03c0780),UINT64_C(0x00003c0000),UINT64_C(0x000e3c7000),UINT64_C(0x001f3cf800),UINT64_C(0x001f99f800),UINT64_C(0x000f00f000),UINT64_C(0x000f00f000),UINT64_C(0x00003c0000),UINT64_C(0x00007e0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x0000ff0000),UINT64_C(0x00007e0000),UINT64_C(0x00003c0000)};
#define GLYPH_monitor glyph_monitor,5,(int)(sizeof glyph_monitor/sizeof glyph_monitor[0])
static const uint64_t glyph_power[]={UINT64_C(0x0000180000),UINT64_C(0x00003c0000),UINT64_C(0x00003c0000),UINT64_C(0x00003c0000),UINT64_C(0x00043c0000),UINT64_C(0x001e3c7800),UINT64_C(0x003e3c7c00),UINT64_C(0x007e3c3e00),UINT64_C(0x007c3c1f00),UINT64_C(0x00f03c0f00),UINT64_C(0x01f03c0f80),UINT64_C(0x01e03c0780),UINT64_C(0x01e03c0380),UINT64_C(0x03c03c03c0),UINT64_C(0x03c03c03c0),UINT64_C(0x03c01803c0),UINT64_C(0x03c00003c0),UINT64_C(0x03c00003c0),UINT64_C(0x03c00003c0),UINT64_C(0x01c00003c0),UINT64_C(0x01e0000780),UINT64_C(0x01e0000780),UINT64_C(0x00f0000f80),UINT64_C(0x00f8001f00),UINT64_C(0x007c003e00),UINT64_C(0x003f007e00),UINT64_C(0x001fe7fc00),UINT64_C(0x000ffff000),UINT64_C(0x0007ffe000),UINT64_C(0x0000ff8000)};
#define GLYPH_power glyph_power,5,(int)(sizeof glyph_power/sizeof glyph_power[0])
static const uint64_t glyph_bulb[]={UINT64_C(0x0000180000),UINT64_C(0x0001ff0000),UINT64_C(0x000300c000),UINT64_C(0x0004002000),UINT64_C(0x0008001000),UINT64_C(0x0010000800),UINT64_C(0x0030000c00),UINT64_C(0x0020000400),UINT64_C(0x0020000400),UINT64_C(0x0060000400),UINT64_C(0x0060000600),UINT64_C(0x0060240600),UINT64_C(0x0061248600),UINT64_C(0x0021bd8400),UINT64_C(0x0020c30400),UINT64_C(0x0030420c00),UINT64_C(0x0010420800),UINT64_C(0x0008421000),UINT64_C(0x000c003000),UINT64_C(0x0004242000),UINT64_C(0x0006246000),UINT64_C(0x0002244000),UINT64_C(0x0002244000),UINT64_C(0x0002244000),UINT64_C(0x0001ff8000),UINT64_C(0x0001008000),UINT64_C(0x0001078000),UINT64_C(0x0001f08000),UINT64_C(0x0001078000),UINT64_C(0x0001f08000),UINT64_C(0x0001818000),UINT64_C(0x0000ff0000),UINT64_C(0x00003c0000)};
#define GLYPH_bulb glyph_bulb,3,(int)(sizeof glyph_bulb/sizeof glyph_bulb[0])
static const uint64_t glyph_bulb_on[]={UINT64_C(0x0000100000),UINT64_C(0x0000100000),UINT64_C(0x0000100000),UINT64_C(0x0010100800),UINT64_C(0x0018101800),UINT64_C(0x0008001000),UINT64_C(0x000c002000),UINT64_C(0x0000000000),UINT64_C(0x0000ff0000),UINT64_C(0x0c0301c020),UINT64_C(0x07043060c0),UINT64_C(0x0188e03180),UINT64_C(0x0013001800),UINT64_C(0x0032000800),UINT64_C(0x0024000c00),UINT64_C(0x0024000400),UINT64_C(0x0068000400),UINT64_C(0x0068000400),UINT64_C(0x3e6024047c),UINT64_C(0x0061258400),UINT64_C(0x0021ff0400),UINT64_C(0x0020820c00),UINT64_C(0x0030420800),UINT64_C(0x0010421800),UINT64_C(0x0088401100),UINT64_C(0x030c0421c0),UINT64_C(0x0e04246060),UINT64_C(0x0006244000),UINT64_C(0x0002244000),UINT64_C(0x0002244000),UINT64_C(0x000224c000),UINT64_C(0x0001ff8000),UINT64_C(0x0001008000),UINT64_C(0x00017f8000),UINT64_C(0x0001008000),UINT64_C(0x00013f8000),UINT64_C(0x0001808000),UINT64_C(0x0001830000),UINT64_C(0x00007e0000),UINT64_C(0x00003c0000)};
#define GLYPH_bulb_on glyph_bulb_on,0,(int)(sizeof glyph_bulb_on/sizeof glyph_bulb_on[0])
static void glyph_mask(KuCanvas *c,KuRect r,const uint64_t *rows,int first,int count,KuColor col){
    int ox=r.x+(r.w-40)/2,oy=r.y+(r.h-40)/2;
    XRectangle rects[800];int n=0;
    for(int y=0;y<count;y++){
        for(int x=0;x<40;){
            if(!(rows[y]&(UINT64_C(1)<<(39-x)))){x++;continue;}
            int start=x++;while(x<40&&(rows[y]&(UINT64_C(1)<<(39-x))))x++;
            rects[n++]=(XRectangle){(short)(ox+start),(short)(oy+first+y),(unsigned short)(x-start),1};
        }
    }
    color(c,col);if(n)XFillRectangles(c->display,c->drawable,c->gc,rects,n);
}
void ku_wifi_status(KuCanvas *c,KuRect r,int bars,int state){
    if(state==1)glyph_mask(c,r,GLYPH_disconnected,KU_ACTION);
    else if(state==2)glyph_mask(c,r,GLYPH_alert,KU_ACTION);
    else if(state==3)glyph_mask(c,r,GLYPH_monitor,KU_ACTION);
    else{
        glyph_mask(c,r,GLYPH_wifi0,bars>=1?KU_ACTION:KU_LINE);
        glyph_mask(c,r,GLYPH_wifi1,bars>=2?KU_ACTION:KU_LINE);
        glyph_mask(c,r,GLYPH_wifi2,bars>=3?KU_ACTION:KU_LINE);
        glyph_mask(c,r,GLYPH_wifi3,bars>=4?KU_ACTION:KU_LINE);
    }
}
void ku_light_status(KuCanvas *c,KuRect r,bool on,KuColor ink){
    if(on)glyph_mask(c,r,GLYPH_bulb_on,ink);
    else glyph_mask(c,r,GLYPH_bulb,ink);
}
void ku_round_control(KuCanvas *c,KuRect r,int kind,unsigned flags){
    int side=min(r.w,r.h);r=(KuRect){r.x+(r.w-side)/2,r.y+(r.h-side)/2,side,side};
    ku_surface(c,r,side/2,KU_SURFACE,(flags&KU_FOCUSED)?KU_INK:KU_SURFACE,(flags&KU_FOCUSED)?3:0);
    KuColor ink=flags&KU_UNAVAILABLE?KU_DISABLED:KU_ACTION;
    if(kind==0)glyph_mask(c,r,GLYPH_power,ink);
    else ku_light_status(c,r,kind==2,ink);
}
