/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "kaarne/ui.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH=758, HEIGHT=1024 };
static const char *const zones[]={"UTC","Europe/Moscow","Asia/Tomsk","Asia/Vladivostok"};
static const KuRect dropdown={24,112,710,64}, toggle={24,200,710,64},
    slider={24,320,710,64}, input={24,440,710,64}, apply={24,520,710,64};
static int zone=2, light=50;
static bool enabled=true, expanded=false, editing=false, applied=false;
static char name[128];
static KuEdit edit;
static KuRangeDrag drag;
static KuInput actions;
static void render(KuCanvas *ui){
    ku_clear(ui,(KuRect){0,0,WIDTH,HEIGHT});
    ku_text(ui,(KuRect){24,24,710,40},KU_TITLE,KU_INK,"Настройки",false);
    ku_text(ui,(KuRect){24,72,710,32},KU_BODY,KU_INK,"Часовой пояс",false);
    ku_dropdown(ui,dropdown,zones[zone],expanded,0);
    ku_switch(ui,toggle,"Подсветка",enabled?KU_SELECTED:0);
    ku_text(ui,(KuRect){24,280,710,32},KU_BODY,KU_INK,"Яркость",false);
    ku_slider(ui,slider,light,100,enabled?0:KU_UNAVAILABLE);
    ku_text(ui,(KuRect){24,400,710,32},KU_BODY,KU_INK,"Имя устройства",false);
    if(editing)ku_edit_field(ui,input,name,edit.cursor,KU_FOCUSED);
    else ku_field(ui,input,name,0);
    ku_button(ui,apply,"Применить",KU_PRIMARY,0);
    ku_text(ui,(KuRect){24,600,710,40},KU_BODY,KU_INK,applied?"Применено":"Готово",false);
    if(expanded){
        ku_surface(ui,(KuRect){24,176,710,256},0,KU_PAPER,KU_INK,2);
        for(int i=0;i<4;i++)ku_option(ui,(KuRect){24,176+i*64,710,64},zones[i],i==zone?KU_SELECTED:0);
    }
    XFlush(ui->display);
}
int main(void){
    setlocale(LC_ALL,"");
    Display *d=XOpenDisplay(NULL);if(!d)return 1;
    int screen=DefaultScreen(d);Window win=XCreateSimpleWindow(d,RootWindow(d,screen),0,0,WIDTH,HEIGHT,0,BlackPixel(d,screen),WhitePixel(d,screen));
    XStoreName(d,win,"Kaarne controls experiment");
    XSelectInput(d,win,ExposureMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|KeyPressMask|StructureNotifyMask);
    Atom close=XInternAtom(d,"WM_DELETE_WINDOW",False);XSetWMProtocols(d,win,&close,1);
    KuCanvas ui={0};if(!ku_open(&ui,d,win,DefaultVisual(d,screen),DefaultColormap(d,screen)))return 1;
    ku_edit_init(&edit,name,sizeof name);
    XIM im=XOpenIM(d,NULL,NULL,NULL);
    XIC ic=im?XCreateIC(im,XNInputStyle,XIMPreeditNothing|XIMStatusNothing,XNClientWindow,win,XNFocusWindow,win,NULL):NULL;
    XMapWindow(d,win);
    for(bool run=true;run;){
        XEvent e;XNextEvent(d,&e);if(XFilterEvent(&e,win))continue;
        bool dirty=false;
        if(e.type==ClientMessage&&(Atom)e.xclient.data.l[0]==close)run=false;
        else if(e.type==Expose)dirty=e.xexpose.count==0;
        else if(e.type==ButtonPress||e.type==ButtonRelease||e.type==MotionNotify){
            int x=e.type==MotionNotify?e.xmotion.x:e.xbutton.x,y=e.type==MotionNotify?e.xmotion.y:e.xbutton.y;
            KuEvent k={e.type==ButtonPress?KU_PRESS:e.type==ButtonRelease?KU_RELEASE:KU_MOTION,x,y};
            if(expanded){
                if(k.kind==KU_RELEASE){
                    if(ku_contains((KuRect){24,176,710,256},x,y))zone=(y-176)/64;
                    expanded=false;dirty=true;
                }
            }else{
                if(ku_action(&actions,1,dropdown,true,k)){expanded=true;dirty=true;}
                if(ku_action(&actions,2,toggle,true,k)){enabled=!enabled;dirty=true;}
                if(ku_action(&actions,3,input,true,k)){editing=true;if(ic)XSetICFocus(ic);dirty=true;}
                if(ku_action(&actions,4,apply,true,k)){applied=true;editing=false;if(ic)XUnsetICFocus(ic);dirty=true;}
                int next;
                if(enabled&&ku_slider_input(&drag,slider,100,light,k,&next)){light=next;dirty=true;}
            }
        }else if(e.type==KeyPress&&editing){
            KeySym key=NoSymbol;char buf[128];Status status=0;
            int n=ic?Xutf8LookupString(ic,&e.xkey,buf,sizeof buf,&key,&status):XLookupString(&e.xkey,buf,sizeof buf,&key,NULL);
            if(key==XK_BackSpace)ku_edit_backspace(&edit);
            else if(key==XK_Delete)ku_edit_delete(&edit);
            else if(key==XK_Left||key==XK_Right)ku_edit_move(&edit,key==XK_Right);
            else if(key==XK_Return||key==XK_Escape){editing=false;if(ic)XUnsetICFocus(ic);}
            else if(n>0&&n<(int)sizeof buf&&status!=XBufferOverflow)ku_edit_insert(&edit,buf,(size_t)n);
            dirty=true;
        }
        if(dirty)render(&ui);
    }
    if(ic)XDestroyIC(ic);
    if(im)XCloseIM(im);
    ku_close(&ui);XDestroyWindow(d,win);XCloseDisplay(d);return 0;
}
