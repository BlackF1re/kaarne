/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "kaarne/ui.h"
#include "settings-provider.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <libintl.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define _(x) gettext(x)
typedef struct {
    Display *d;Window win;KuCanvas ui;KsField field;
    int w,h,page,per,focus;char dir[KS_VALUE];Atom close;
    bool failed;KuInput input;
} Picker;
static int pages(Picker *p){return p->field.option_count?(p->field.option_count+p->per-1)/p->per:1;}
static void config(Picker *p){
    const char *home=getenv("HOME"),*base=getenv("XDG_CONFIG_HOME");char path[4096];
    int n=base&&*base?snprintf(path,sizeof path,"%s/kaarne/desktop.conf",base):home?snprintf(path,sizeof path,"%s/.config/kaarne/desktop.conf",home):-1;
    if(n<0||(size_t)n>=sizeof path)return;
    FILE *f=fopen(path,"r");if(!f)return;char line[256];int v;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"theme=%d",&v)==1&&v>=0&&v<=2)ku_theme(&p->ui,v);
        if(sscanf(line,"font=%d",&v)==1&&v>=85&&v<=120)ku_font_scale(&p->ui,v);
    }
    fclose(f);
}
static bool load(Picker *p,const char *dir){
    if(!ks_file_list(&p->field,dir)){p->failed=true;return false;}
    snprintf(p->dir,sizeof p->dir,"%s",dir);p->page=0;p->focus=-1;p->failed=false;return true;
}
static void draw(Picker *p){
    p->per=(p->h-176)/72;if(p->per<1)p->per=1;
    if(p->page>=pages(p))p->page=pages(p)-1;
    KuCanvas *u=&p->ui;ku_clear(u,(KuRect){0,0,p->w,p->h});
    ku_text(u,(KuRect){24,8,p->w-48,40},KU_TITLE,KU_INK,_("Open document"),false);
    ku_text(u,(KuRect){24,50,p->w-48,32},KU_META,KU_MUTED,p->failed?_("Unable to open directory"):p->dir,false);
    for(int j=0;j<p->per;j++){
        int i=p->page*p->per+j;if(i>=p->field.option_count)break;
        KsOption *o=&p->field.options[i];KuRect r={24,88+j*72,p->w-48,64};
        ku_row(u,r,o->label,NULL,p->focus==i?KU_FOCUSED:0);
        if(o->directory)ku_icon(u,(KuRect){r.x+r.w-42,r.y+16,32,32},KU_FOLDER,KU_INK);
    }
    ku_pagination(u,(KuRect){24,p->h-80,p->w-144,64},p->page,pages(p),0);
    ku_icon_button(u,(KuRect){p->w-104,p->h-80,80,64},KU_CLOSE,0);XFlush(p->d);
}
static int choose(Picker *p,int i){
    if(i<0||i>=p->field.option_count)return 0;
    KsOption *o=&p->field.options[i];char path[KS_VALUE];snprintf(path,sizeof path,"%s",o->id);
    if(o->directory){load(p,path);return 0;}
    printf("%s\n",path);return 1;
}
int main(int argc,char **argv){
    if(argc!=3||argv[1][0]!='/'||strlen(argv[1])>=KS_VALUE||!*argv[2]||strlen(argv[2])>63||strspn(argv[2],"abcdefghijklmnopqrstuvwxyz0123456789,")!=strlen(argv[2]))return 2;
    setlocale(LC_ALL,"");bindtextdomain("kaarne","/usr/share/locale");textdomain("kaarne");
    Picker p={.field={.type=KS_FILE,.suffixes=argv[2]},.focus=-1};
    if(!load(&p,argv[1]))return 1;
    p.d=XOpenDisplay(NULL);if(!p.d){ks_file_close(&p.field);return 1;}
    int screen=DefaultScreen(p.d);p.w=DisplayWidth(p.d,screen);p.h=DisplayHeight(p.d,screen);
    if(p.w>758)p.w=758;
    if(p.h>1024)p.h=1024;
    if(p.w<320||p.h<320){XCloseDisplay(p.d);ks_file_close(&p.field);return 1;}
    p.win=XCreateSimpleWindow(p.d,RootWindow(p.d,screen),0,0,p.w,p.h,0,BlackPixel(p.d,screen),WhitePixel(p.d,screen));
    XStoreName(p.d,p.win,"Kaarne file picker");
    XSizeHints hints={.flags=PMinSize,.min_width=320,.min_height=320};XSetWMNormalHints(p.d,p.win,&hints);
    XSelectInput(p.d,p.win,ExposureMask|StructureNotifyMask|KeyPressMask|ButtonPressMask|ButtonReleaseMask);
    p.close=XInternAtom(p.d,"WM_DELETE_WINDOW",False);XSetWMProtocols(p.d,p.win,&p.close,1);
    if(!ku_open(&p.ui,p.d,p.win,DefaultVisual(p.d,screen),DefaultColormap(p.d,screen))){XCloseDisplay(p.d);ks_file_close(&p.field);return 1;}
    config(&p);XMapWindow(p.d,p.win);
    int rc=1,pressed=-1;
    for(bool run=true;run;){
        XEvent e;XNextEvent(p.d,&e);
        if(e.type==ClientMessage&&(Atom)e.xclient.data.l[0]==p.close)break;
        if(e.type==ConfigureNotify){p.w=e.xconfigure.width;p.h=e.xconfigure.height;pressed=-1;draw(&p);}
        else if(e.type==Expose&&e.xexpose.count==0)draw(&p);
        else if(e.type==KeyPress){
            KeySym key=XLookupKeysym(&e.xkey,0);
            if(key==XK_Escape)break;
            if(key==XK_Left||key==XK_Page_Up){if(p.page>0)p.page--;p.focus=-1;}
            else if(key==XK_Right||key==XK_Page_Down){if(p.page+1<pages(&p))p.page++;p.focus=-1;}
            else if(key==XK_Up||key==XK_Down){
                int lo=p.page*p.per,hi=lo+p.per-1;if(hi>=p.field.option_count)hi=p.field.option_count-1;
                if(hi>=lo){if(p.focus<lo||p.focus>hi)p.focus=lo;else if(key==XK_Up&&p.focus>lo)p.focus--;else if(key==XK_Down&&p.focus<hi)p.focus++;}
            }else if(key==XK_Return&&choose(&p,p.focus)){rc=0;break;}
            draw(&p);
        }else if(e.type==ButtonPress||e.type==ButtonRelease){
            if(e.xbutton.button!=Button1)continue;
            int x=e.xbutton.x,y=e.xbutton.y,id=-1;
            if(y>=88&&y<88+72*p.per&&x>=24&&x<p.w-24&&(y-88)%72<64)id=p.page*p.per+(y-88)/72;
            else if(y>=p.h-80&&y<p.h-16){if(x>=p.w-104&&x<p.w-24)id=-2;else if(x>=24&&x<88)id=-3;else if(x>=p.w-184&&x<p.w-120)id=-4;}
            if(e.type==ButtonPress){pressed=id;continue;}
            if(id==pressed){if(id==-2)run=false;else if(id==-3&&p.page>0)p.page--;else if(id==-4&&p.page+1<pages(&p))p.page++;else if(id>=0&&choose(&p,id)){rc=0;run=false;}}
            pressed=-1;draw(&p);
        }
    }
    ku_close(&p.ui);XDestroyWindow(p.d,p.win);XCloseDisplay(p.d);ks_file_close(&p.field);return rc;
}
