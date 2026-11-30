/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <X11/Xutil.h>
#include <assert.h>

static int errors;
static int on_error(Display *d,XErrorEvent *e){(void)d;(void)e;errors++;return 0;}
static unsigned long pixel(Display *d,Drawable p,int x,int y){
    XImage *image=XGetImage(d,p,x,y,1,1,AllPlanes,ZPixmap);
    assert(image);unsigned long v=XGetPixel(image,0,0);XDestroyImage(image);return v;
}
int main(void){
    Display *d=XOpenDisplay(NULL);assert(d);
    XSetErrorHandler(on_error);
    int screen=DefaultScreen(d);
    Pixmap p=XCreatePixmap(d,RootWindow(d,screen),760,1024,(unsigned)DefaultDepth(d,screen));
    KuCanvas c={0};
    assert(ku_open(&c,d,p,DefaultVisual(d,screen),DefaultColormap(d,screen)));
    ku_clear(&c,(KuRect){0,0,760,1024});
    ku_clip(&c,(KuRect){20,20,64,64});
    ku_surface(&c,(KuRect){0,0,128,128},0,KU_INK,KU_INK,0);
    assert(pixel(d,p,0,0)==c.colors[KU_PAPER].pixel);
    assert(pixel(d,p,30,30)==c.colors[KU_INK].pixel);
    ku_text(&c,(KuRect){0,0,128,128},KU_BODY,KU_PAPER,"Clip",true);
    assert(c.clipped&&c.clip.x==20&&c.clip.w==64);
    ku_unclip(&c);
    ku_clear(&c,(KuRect){0,0,760,1024});
    ku_button(&c,(KuRect){24,24,300,64},"Primary",KU_PRIMARY,0);
    ku_button(&c,(KuRect){336,24,300,64},"Focused",KU_SECONDARY_BUTTON,KU_FOCUSED);
    ku_checkbox(&c,(KuRect){24,96,300,64},"Selected",KU_SELECTED);
    ku_checkbox(&c,(KuRect){336,96,300,64},"Mixed",KU_MIXED);
    ku_radio(&c,(KuRect){24,168,300,64},"Radio",KU_SELECTED);
    ku_switch(&c,(KuRect){336,168,300,64},"Wi-Fi",KU_SELECTED);
    ku_edit_field(&c,(KuRect){24,240,300,64},"UTF-8: \xd0\xa2\xd0\xb5\xd1\x81\xd1\x82",15,KU_FOCUSED);
    ku_field(&c,(KuRect){336,240,300,64},"Error",KU_ERROR);
    ku_dropdown(&c,(KuRect){24,312,300,64},"4 x 5",true,0);
    ku_option(&c,(KuRect){24,376,300,64},"3 x 4",0);
    ku_option(&c,(KuRect){24,440,300,64},"4 x 5",KU_SELECTED);
    ku_slider(&c,(KuRect){336,312,300,64},40,100,0);
    ku_progress(&c,(KuRect){336,392,300,12},82,100);
    ku_scrollbar(&c,(KuRect){656,24,64,480},KU_VERTICAL,20,40,100,0);
    ku_scrollbar(&c,(KuRect){336,432,300,64},KU_HORIZONTAL,20,40,100,0);
    ku_pagination(&c,(KuRect){24,512,300,64},1,5,0);
    ku_segment(&c,(KuRect){336,512,148,64},"Grid",KU_SELECTED);
    ku_segment(&c,(KuRect){492,512,144,64},"List",0);
    ku_status(&c,(KuRect){24,584,300,96},KU_STALE,"Battery","Updated 09:41");
    ku_row(&c,(KuRect){336,584,300,80},"Settings","System",0);
    ku_battery(&c,24,650,50,false,false,"50%");
    assert(pixel(d,p,36,674)==c.colors[KU_ACTION].pixel);
    assert(pixel(d,p,78,674)==c.colors[KU_PAPER].pixel);
    ku_battery(&c,104,650,87,true,false,"87%");
    ku_battery(&c,184,650,100,false,true,"FULL");
    ku_wifi_status(&c,(KuRect){264,650,64,40},2,0);
    ku_wifi_status(&c,(KuRect){328,650,64,40},4,2);
    ku_wifi_status(&c,(KuRect){392,650,64,40},0,1);
    ku_wifi_status(&c,(KuRect){456,650,64,40},0,3);
    ku_round_control(&c,(KuRect){520,640,64,64},0,0);
    ku_round_control(&c,(KuRect){584,640,64,64},1,0);
    ku_round_control(&c,(KuRect){648,640,64,64},2,0);
    ku_light_status(&c,(KuRect){24,710,56,62},false,KU_ACTION);
    ku_light_status(&c,(KuRect){88,710,56,62},true,KU_ACTION);
    assert(pixel(d,p,51,721)==c.colors[KU_PAPER].pixel);
    assert(pixel(d,p,115,721)==c.colors[KU_ACTION].pixel);
    ku_dialog(&c,(KuRect){24,704,612,240},"Confirm","Save changes?");
    ku_button(&c,(KuRect){48,856,260,64},"Cancel",KU_SECONDARY_BUTTON,0);
    ku_button(&c,(KuRect){332,856,280,64},"Save",KU_PRIMARY,0);
    for(int i=KU_HOME;i<=KU_SEARCH;i++)ku_icon(&c,(KuRect){24+i*34,960,32,32},(KuIcon)i,KU_INK);
    XSync(d,False);
    assert(!errors);
    assert(pixel(d,p,45,45)==c.colors[KU_ACTION].pixel);
    ku_close(&c);XFreePixmap(d,p);XCloseDisplay(d);
    return 0;
}
