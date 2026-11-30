/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "shell.h"
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <sys/signalfd.h>
#include <sys/types.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <errno.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <limits.h>

#ifndef LOCALEDIR
#define LOCALEDIR "/usr/share/locale"
#endif
enum {
    GO=1, PREV, NEXT, APP, WINDOW, CLOSE_WINDOW, QUERY, MODE, CATEGORY, QUICK_OPEN,
    DISMISS, POWER_ACTION, CONFIRM, BACK, TOGGLE, GRID, EDIT_PICK, EDIT_REMOVE,
    EDIT_DONE, EDIT_CANCEL, HIDE_APP, RESTORE_APP, REFRESH, SYSTEM_SETTINGS,
    KEYBOARD, LIGHT, WIFI, SELECT_PAGE, ADD_PAGE, DELETE_PAGE, PAGE_START,
    APP_MENU, WIDGET, THEME, RESCAN, EXIT_SHELL
};
enum { CFG_AUTO, CFG_LABELS, CFG_PANEL, CFG_MEMORY, CFG_DISK };
static Window overlay;
static int overlay_h, overlay_y, root_w, root_h;
static int active_surface, pending_power;
static int history[16],history_count;
static int dropdown, menu_app=-1, editing, config_changed, snapshot_count;
static Slot snapshot[SLOT_LIMIT];
static int visible_apps[ICON_CACHE],visible_count;
static int panel_mode, clock_minute=-1;
static int signal_fd=-1;
static unsigned long gray[16];
static XImage *icon_image;
static unsigned long last_launch;
static int last_app=-1;
static const char *const categories[]={"","System","Utility","Office","Network","Graphics","Development","AudioVideo","Game","Education","Science","Settings"};
static const char *category_name(int i){
    switch(i){case 0:return _("All applications");case 1:return _("System");case 2:return _("Utilities");
    case 3:return _("Office");case 4:return _("Network");case 5:return _("Graphics");case 6:return _("Development");
    case 7:return _("Multimedia");case 8:return _("Games");case 9:return _("Education");case 10:return _("Science");
    case 11:return _("Settings");default:return _("Other");}
}
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static int clamp(int a,int lo,int hi){return max(lo,min(a,hi));}
static Atom atom(Shell *s,const char *name){return XInternAtom(s->d,name,False);}
static int xerror(Display *d,XErrorEvent *e){(void)d;if(e->error_code!=BadWindow&&e->error_code!=BadDrawable&&e->error_code!=BadAccess)fprintf(stderr,"Kaarne: X11 error %d\n",e->error_code);return 0;}
static void set_atoms(Shell *s,Window w,Atom property,Atom *values,int n){
    XChangeProperty(s->d,w,property,XA_ATOM,32,PropModeReplace,(unsigned char *)values,n);
}
static void cardinals(Shell *s,Window w,Atom p,unsigned long *v,int n){
    XChangeProperty(s->d,w,p,XA_CARDINAL,32,PropModeReplace,(unsigned char *)v,n);
}
static unsigned char *property(Shell *s,Window w,Atom p,Atom type,unsigned long maxlen,unsigned long *n){
    Atom actual;int format;unsigned long rest;unsigned char *data=NULL;*n=0;
    if(XGetWindowProperty(s->d,w,p,0,(long)maxlen,False,type,&actual,&format,n,&rest,&data)!=Success||actual!=type||
       format!=(type==XA_WINDOW||type==XA_ATOM||type==XA_CARDINAL?32:8)){
        if(data)XFree(data);
        *n=0;return NULL;
    }
    return data;
}
static int has_atom(Shell *s,Window w,Atom prop,Atom value){
    unsigned long n;Atom *a=(Atom *)property(s,w,prop,XA_ATOM,128,&n);int yes=0;
    for(unsigned long i=0;a&&i<n;i++)if(a[i]==value)yes=1;
    if(a)XFree(a);
    return yes;
}
static void wm_request(Shell *s,Window w,Atom type,long a,long b,long c){
    XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=type;
    e.xclient.format=32;e.xclient.data.l[0]=a;e.xclient.data.l[1]=b;e.xclient.data.l[2]=c;
    XSendEvent(s->d,s->root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);
}
static void activate(Shell *s,Window w){
    XMapWindow(s->d,w);wm_request(s,w,s->active,2,CurrentTime,0);
}
static void close_window(Shell *s,Window w){
    if(has_atom(s,w,s->wm_protocols,s->wm_delete)){
        XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=s->wm_protocols;
        e.xclient.format=32;e.xclient.data.l[0]=(long)s->wm_delete;e.xclient.data.l[1]=CurrentTime;
        XSendEvent(s->d,w,False,NoEventMask,&e);
    }else wm_request(s,w,s->close,CurrentTime,2,0);
}
static Window active_window(Shell *s){
    unsigned long n;Window *v=(Window *)property(s,s->root,s->active,XA_WINDOW,1,&n);
    Window w=v&&n?v[0]:None;if(v)XFree(v);return w;
}
static void read_windows(Shell *s){
    unsigned long n;Window *v=(Window *)property(s,s->root,s->clients,XA_WINDOW,1024,&n);
    s->window_count=0;
    for(unsigned long i=0;v&&i<n&&s->window_count<256;i++){
        Window w=v[i];
        if(w==s->win||w==s->top||w==s->bottom||w==overlay||
           has_atom(s,w,s->net_state,s->skip_taskbar)||has_atom(s,w,s->net_type,s->desktop_type)||
           has_atom(s,w,s->net_type,s->dock_type))continue;
        Window transient=None;if(XGetTransientForHint(s->d,w,&transient)&&transient!=s->root)continue;
        XSelectInput(s->d,w,PropertyChangeMask|StructureNotifyMask);
        s->windows[s->window_count++]=w;
    }
    if(v)XFree(v);
}
static void title_for(Shell *s,Window w,char *title,size_t size,char *app,size_t asize){
    unsigned long n;unsigned char *p=property(s,w,s->name,s->utf8,1024,&n);
    XClassHint hint={0};app[0]=0;title[0]=0;
    if(XGetClassHint(s->d,w,&hint)){
        snprintf(app,asize,"%s",hint.res_class?hint.res_class:hint.res_name?hint.res_name:"");
        if(hint.res_name)XFree(hint.res_name);
        if(hint.res_class)XFree(hint.res_class);
    }
    if(p){snprintf(title,size,"%.*s",(int)min((int)n,(int)size-1),p);XFree(p);}
    else{
        char *name=NULL;if(XFetchName(s->d,w,&name)&&name){snprintf(title,size,"%s",name);XFree(name);}
    }
    if(!*app)snprintf(app,asize,"%.*s",(int)asize-1,*title?title:_("Application"));
    if(!*title)snprintf(title,size,"%s",app);
}
static int read_number(const char *path,int fallback){
    FILE *f=fopen(path,"r");int v=fallback;if(f){if(fscanf(f,"%d",&v)!=1)v=fallback;fclose(f);}return v;
}
static int read_class(const char *base,const char *field,int fallback){
    DIR *d=opendir(base);if(!d)return fallback;struct dirent *e;int result=fallback;
    while((e=readdir(d))){
        if(e->d_name[0]=='.')continue;
        char path[1024];snprintf(path,sizeof path,"%s/%s/%s",base,e->d_name,field);
        int v=read_number(path,INT_MIN);if(v!=INT_MIN){result=v;break;}
    }
    closedir(d);return result;
}
static void sample(Shell *s){
    s->battery=read_class("/sys/class/power_supply","capacity",-1);
    int maxlight=read_class("/sys/class/backlight","max_brightness",-1);
    int light=read_class("/sys/class/backlight","actual_brightness",-1);
    if(light<0)light=read_class("/sys/class/backlight","brightness",-1);
    int power=read_class("/sys/class/backlight","bl_power",-1);
    s->light=maxlight>0&&light>=0?(power==4?0:clamp((int)((long long)light*100/maxlight),0,100)):-1;
    s->wifi=-1;
    DIR *d=opendir("/sys/class/net");if(d){
        struct dirent *e;while((e=readdir(d))){
            char path[1024];snprintf(path,sizeof path,"/sys/class/net/%s/wireless",e->d_name);
            if(access(path,F_OK))continue;
            snprintf(path,sizeof path,"/sys/class/net/%s/operstate",e->d_name);
            FILE *f=fopen(path,"r");char state[32];
            if(f){if(fgets(state,sizeof state,f))s->wifi=!strncmp(state,"up",2);fclose(f);}
            if(s->wifi==1)break;
        }closedir(d);
    }
}
static void resource_text(char *mem,size_t m,char *disk,size_t d){
    unsigned long total=0,available=0,v;char key[64],unit[32];
    FILE *f=fopen("/proc/meminfo","r");
    if(f){char line[256];while(fgets(line,sizeof line,f)){
        if(sscanf(line,"%63s %lu %31s",key,&v,unit)>=2){
            if(!strcmp(key,"MemTotal:"))total=v;
            else if(!strcmp(key,"MemAvailable:"))available=v;
        }
    }fclose(f);}
    if(total&&available<=total)snprintf(mem,m,_("%lu / %lu MiB"),(total-available)/1024,total/1024);
    else snprintf(mem,m,"%s",_("Unknown"));
    struct statvfs st;
    if(!statvfs(getenv("HOME")?getenv("HOME"):"/",&st)){
        double free_gib=(double)st.f_bavail*st.f_frsize/1073741824.0;
        snprintf(disk,d,_("%.1f GiB free"),free_gib);
    }else snprintf(disk,d,"%s",_("Unknown"));
}
static void target(Shell *s,KuRect r,int action,int arg){
    if(r.w<=0||r.h<=0||s->target_count>=TARGET_LIMIT)return;
    int i=s->target_count++;
    s->targets[i]=(Target){r,action,arg,(uint32_t)i+1};
}
static unsigned flags(Shell *s){return s->input.focus==(uint32_t)s->target_count+1?KU_FOCUSED:0;}
static void button(Shell *s,KuRect r,const char *name,KuButton type,int action,int arg){
    ku_button(&s->ui,r,name,type,flags(s));target(s,r,action,arg);
}
static void icon_button(Shell *s,KuRect r,KuIcon icon,int action,int arg){
    ku_icon_button(&s->ui,r,icon,flags(s));target(s,r,action,arg);
}
static void row(Shell *s,KuRect r,const char *name,const char *detail,int action,int arg){
    ku_row(&s->ui,r,name,detail,flags(s));target(s,r,action,arg);
}
static void check(Shell *s,KuRect r,const char *name,int on,int action,int arg){
    ku_switch(&s->ui,r,name,flags(s)|(on?KU_SELECTED:0));target(s,r,action,arg);
}
static void text(Shell *s,KuRect r,KuFont font,KuColor col,const char *name){
    ku_text(&s->ui,r,font,col,name,false);
}
static int hidden(Shell *s,const char *id){
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].id&&!strcmp(s->slots[i].id,id))return s->slots[i].state==2;
    return 0;
}
static int contains_fold(const char *s,const char *q){
    if(!*q)return 1;
    wchar_t needle[256],hay[4097];size_t n=mbstowcs(needle,q,255),h=mbstowcs(hay,s,4096);
    if(n==(size_t)-1||h==(size_t)-1)return strcasestr(s,q)!=NULL;
    needle[n]=0;hay[h]=0;
    for(size_t i=0;i<n;i++)needle[i]=towlower(needle[i]);
    for(size_t i=0;i<h;i++)hay[i]=towlower(hay[i]);
    return wcsstr(hay,needle)!=NULL;
}
static int matches(Shell *s,int i){
    App *a=&s->apps[i];if(hidden(s,a->id))return 0;
    if(s->category>0&&!strstr(a->categories,categories[s->category]))return 0;
    return contains_fold(a->name,s->query)||contains_fold(a->detail,s->query)||contains_fold(a->id,s->query);
}
static void remember_icon(int app){
    for(int i=0;i<visible_count;i++)if(visible_apps[i]==app)return;
    if(visible_count<ICON_CACHE)visible_apps[visible_count++]=app;
}
static void draw_icon(Shell *s,KuRect r,int app){
    remember_icon(app);
    Icon *icon=icon_get(s,s->apps[app].id);
    if(s->ui.clipped){KuRect q=ku_intersect(r,s->ui.clip);if(!q.w||!q.h)return;}
    if(icon&&icon->found&&icon_image){
        for(int y=0;y<ICON_SIZE;y++)for(int x=0;x<ICON_SIZE;x++){
            unsigned n=icon->data[y*ICON_SIZE+x]&15u;
            if(s->theme==1)n=15-n;else if(s->theme==2)n=n>=8?15:0;
            XPutPixel(icon_image,x,y,gray[n]);
        }
        XPutImage(s->d,s->ui.drawable,s->ui.gc,icon_image,0,0,r.x+(r.w-ICON_SIZE)/2,r.y+(r.h-ICON_SIZE)/2,ICON_SIZE,ICON_SIZE);
    }else ku_icon(&s->ui,(KuRect){r.x+(r.w-40)/2,r.y+(r.h-40)/2,40,40},KU_GRID,KU_INK);
}
static void tile(Shell *s,KuRect r,int app,int action,int arg,int selected){
    unsigned f=flags(s);
    if(selected||f)ku_surface(&s->ui,r,16,selected?KU_SURFACE:KU_PAPER,KU_INK,f?3:2);
    if(app>=0){
        draw_icon(s,(KuRect){r.x,r.y,r.w,r.h-28},app);
        if(s->show_labels||s->view==APPS)ku_text(&s->ui,(KuRect){r.x+4,r.y+r.h-34,r.w-8,32},KU_SECONDARY,KU_INK,s->apps[app].name,true);
    }else ku_icon(&s->ui,(KuRect){r.x+(r.w-32)/2,r.y+(r.h-32)/2,32,32},KU_PLUS,KU_MUTED);
    target(s,r,action,arg);
}
static int cols(Shell *s){return max(1,min(s->columns,(s->w-48)/96));}
static int rows(Shell *s,int available){return max(1,min(s->rows,available/80));}
static int page_size(Shell *s){int reserve=s->h>680&&s->widget_mask?248:160;return cols(s)*rows(s,s->body_h-reserve);}
static int page_count(Shell *s){return max(1,(s->slot_count+page_size(s)-1)/page_size(s));}
static void pagination(Shell *s,int y,int p,int count){
    KuRect r={24,y,s->w-48,64};
    ku_pagination(&s->ui,r,p,count,0);
    if(p>0)target(s,(KuRect){24,y,64,64},PREV,0);
    if(p+1<count)target(s,(KuRect){s->w-88,y,64,64},NEXT,0);
}
static int heading(Shell *s,const char *name,int back){
    if(back){icon_button(s,(KuRect){24,12,64,64},KU_LEFT,BACK,0);text(s,(KuRect){104,12,s->w-128,64},KU_TITLE,KU_INK,name);}
    else text(s,(KuRect){24,12,s->w-48,64},KU_TITLE,KU_INK,name);
    return 88;
}
static void home(Shell *s,int edit){
    int columns=cols(s),count=page_size(s),rws=count/columns;
    int grid_height=min(rws*136,s->body_h-(s->widget_mask&&s->h>680?248:160));
    int gap=8,w=(s->w-48-(columns-1)*gap)/columns,h=max(64,(grid_height-(rws-1)*gap)/rws);
    s->page=clamp(s->page,0,page_count(s)-1);
    for(int i=0;i<count;i++){
        int slot=s->page*count+i;
        if(slot>=SLOT_LIMIT)break;
        Slot *p=&s->slots[slot];int a=p->id&&!p->state?app_find(s,p->id):-1;
        if(a<0&&!edit)continue;
        KuRect r={24+(i%columns)*(w+gap),12+(i/columns)*(h+gap),w,h};
        tile(s,r,a,edit?EDIT_PICK:APP,edit?slot:a,edit&&s->edit_slot==slot);
    }
    int y=grid_height+20;
    if(!edit&&s->body_h-y>=216&&s->widget_mask){
        char a[64],b[64];resource_text(a,sizeof a,b,sizeof b);
        int half=(s->w-56)/2;
        if(s->widget_mask&1)row(s,(KuRect){24,y,half,80},_("Memory"),a,GO,STATUS);
        if(s->widget_mask&2)row(s,(KuRect){32+half,y,s->w-56-half,80},_("Storage"),b,GO,STATUS);
    }
    int py=s->body_h-140;
    pagination(s,py,s->page,page_count(s));
    if(edit){
        int w2=(s->w-64)/3;
        button(s,(KuRect){24,py+72,w2,64},_("Remove"),KU_SECONDARY_BUTTON,EDIT_REMOVE,0);
        button(s,(KuRect){32+w2,py+72,w2,64},_("Cancel"),KU_SECONDARY_BUTTON,EDIT_CANCEL,0);
        button(s,(KuRect){40+2*w2,py+72,s->w-64-2*w2,64},_("Done"),KU_PRIMARY,EDIT_DONE,0);
    }else button(s,(KuRect){24,py+72,s->w-48,64},_("Edit pages"),KU_QUIET,GO,EDIT);
}
static void applications(Shell *s){
    heading(s,_("Applications"),0);
    KuRect search={24,88,s->w-48,64};ku_edit_field(&s->ui,search,*s->query?s->query:_("Search applications"),s->edit.cursor,flags(s));target(s,search,QUERY,0);
    int w=(s->w-64)/3;
    const char *names[]={_("Grid"),_("List"),_("Categories")};
    for(int i=0;i<3;i++){
        KuRect r={24+i*(w+8),160,w,64};
        ku_segment(&s->ui,r,names[i],flags(s)|((i==s->list)?KU_SELECTED:0));
        target(s,r,i==2?GO:MODE,i==2?CATEGORIES:i);
    }
    int y=240,available=s->body_h-y-76;
    int columns=cols(s),per=s->list?max(1,available/80):columns*max(1,available/112);
    int count=0;for(int i=0;i<s->app_count;i++)if(matches(s,i))count++;
    int pages=max(1,(count+per-1)/per);s->app_page=clamp(s->app_page,0,pages-1);
    int start=s->app_page*per,index=0,shown=0;
    for(int i=0;i<s->app_count&&shown<per;i++){
        if(!matches(s,i))continue;
        if(index++<start)continue;
        if(s->list){
            KuRect r={24,y+shown*80,s->w-48,72};
            draw_icon(s,(KuRect){r.x,r.y,64,r.h},i);
            text(s,(KuRect){r.x+72,r.y+4,r.w-152,32},KU_BODY,KU_INK,s->apps[i].name);
            text(s,(KuRect){r.x+72,r.y+36,r.w-152,32},KU_SECONDARY,KU_MUTED,s->apps[i].detail);
            target(s,(KuRect){r.x,r.y,r.w-72,r.h},APP,i);
            button(s,(KuRect){r.x+r.w-64,r.y+4,64,64},"···",KU_QUIET,APP_MENU,i);
        }else{
            int tw=(s->w-48-(columns-1)*8)/columns;
            tile(s,(KuRect){24+(shown%columns)*(tw+8),y+(shown/columns)*112,tw,104},i,APP,i,0);
        }shown++;
    }
    if(!count)ku_text(&s->ui,(KuRect){24,y,s->w-48,100},KU_BODY,KU_MUTED,s->job.kind==1?_("Loading applications…"):_("No matching applications"),true);
    pagination(s,s->body_h-68,s->app_page,pages);
}
static void windows(Shell *s){
    heading(s,_("Open windows"),0);read_windows(s);
    int per=max(1,(s->body_h-164)/88),pages=max(1,(s->window_count+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);Window current=active_window(s);
    for(int i=0;i<per&&s->app_page*per+i<s->window_count;i++){
        int index=s->app_page*per+i;Window win=s->windows[index];
        char title[512],app[128];title_for(s,win,title,sizeof title,app,sizeof app);
        KuRect r={24,88+i*88,s->w-48-80,80};
        ku_row(&s->ui,r,app,title,flags(s)|(win==current?KU_SELECTED:0));target(s,r,WINDOW,index);
        icon_button(s,(KuRect){s->w-88,r.y+8,64,64},KU_CLOSE,CLOSE_WINDOW,index);
    }
    if(!s->window_count)ku_text(&s->ui,(KuRect){24,96,s->w-48,96},KU_BODY,KU_MUTED,_("No open windows"),true);
    pagination(s,s->body_h-68,s->app_page,pages);
}
static void settings(Shell *s){
    int y=heading(s,_("Settings"),1);
    struct {const char *name,*sub;int view;} v[]={
        {_("Desktop"),_("Pages, layout and shortcuts"),DESKTOP},
        {_("Applications"),_("Categories and hidden applications"),CATEGORIES},
        {_("Panels"),_("Navigation and visibility"),PANELS},
        {_("Appearance"),_("Theme and layout"),APPEARANCE},
        {_("Input and language"),_("Keyboard and locale"),INPUT},
        {_("Widgets"),_("Memory and storage"),WIDGETS},
        {_("System status"),_("Battery, network and resources"),STATUS}};
    int step=max(68,min(88,(s->body_h-y-72)/7));
    for(int i=0;i<7;i++)row(s,(KuRect){24,y+i*step,s->w-48,step-4},v[i].name,v[i].sub,GO,v[i].view);
    button(s,(KuRect){24,s->body_h-68,s->w-48,64},_("System settings"),KU_SECONDARY_BUTTON,SYSTEM_SETTINGS,0);
}
static void desktop_settings(Shell *s){
    int y=heading(s,_("Desktop settings"),1);
    check(s,(KuRect){24,y,s->w-48,64},_("Add new applications automatically"),s->auto_add,TOGGLE,CFG_AUTO);y+=72;
    check(s,(KuRect){24,y,s->w-48,64},_("Show application labels"),s->show_labels,TOGGLE,CFG_LABELS);y+=72;
    char value[64];snprintf(value,sizeof value,"%d × %d",s->columns,s->rows);
    text(s,(KuRect){24,y,s->w-48,32},KU_SECONDARY,KU_MUTED,_("Grid"));y+=32;
    KuRect r={24,y,s->w-48,64};ku_dropdown(&s->ui,r,value,dropdown,flags(s));target(s,r,GRID,-1);y+=72;
    if(dropdown){
        const char *names[]={"3 × 4","4 × 5","5 × 6","4 × 3"};
        for(int i=0;i<4;i++){KuRect o={24,y+i*64,s->w-48,64};ku_option(&s->ui,o,names[i],flags(s));target(s,o,GRID,i);}
    }else{
        row(s,(KuRect){24,y,s->w-48,80},_("Pages"),_("Manage desktop pages"),GO,PAGES);y+=88;
        row(s,(KuRect){24,y,s->w-48,80},_("Edit layout"),_("Move or remove shortcuts"),GO,EDIT);
    }
}
static void pages(Shell *s){
    int y=heading(s,_("Pages"),1),per=max(1,(s->body_h-y-148)/72),count=page_count(s);
    int start=clamp(s->app_page,0,max(0,(count-1)/per))*per;
    for(int i=0;i<per&&start+i<count;i++){
        char name[64];snprintf(name,sizeof name,_("Page %d"),start+i+1);
        row(s,(KuRect){24,y+i*72,s->w-48-72,64},name,start+i==s->start_page?_("Start page"):NULL,SELECT_PAGE,start+i);
        icon_button(s,(KuRect){s->w-88,y+i*72,64,64},KU_CLOSE,DELETE_PAGE,start+i);
    }
    pagination(s,s->body_h-140,s->app_page,max(1,(count+per-1)/per));
    button(s,(KuRect){24,s->body_h-68,(s->w-56)/2,64},_("New page"),KU_SECONDARY_BUTTON,ADD_PAGE,0);
    button(s,(KuRect){32+(s->w-56)/2,s->body_h-68,s->w-56-(s->w-56)/2,64},_("Set start page"),KU_PRIMARY,PAGE_START,0);
}
static void categories_view(Shell *s){
    int y=heading(s,_("Categories"),1),per=max(1,(s->body_h-y-140)/64),n=(int)(sizeof categories/sizeof categories[0]);
    int start=clamp(s->app_page,0,(n-1)/per)*per;
    for(int i=0;i<per&&start+i<n;i++)row(s,(KuRect){24,y+i*64,s->w-48,64},category_name(start+i),NULL,CATEGORY,start+i);
    pagination(s,s->body_h-140,s->app_page,max(1,(n+per-1)/per));
    button(s,(KuRect){24,s->body_h-68,s->w-48,64},_("Hidden applications"),KU_SECONDARY_BUTTON,GO,HIDDEN);
}
static void hidden_view(Shell *s){
    int y=heading(s,_("Hidden applications"),1),per=max(1,(s->body_h-y-76)/80),n=0;
    for(int i=0;i<s->app_count;i++)if(hidden(s,s->apps[i].id)){
        if(n>=s->app_page*per&&n<(s->app_page+1)*per)
            row(s,(KuRect){24,y+(n%per)*80,s->w-48,72},s->apps[i].name,_("Restore"),RESTORE_APP,i);
        n++;
    }
    if(!n)text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,_("No hidden applications"));
    pagination(s,s->body_h-68,s->app_page,max(1,(n+per-1)/per));
}
static void appearance(Shell *s){
    int y=heading(s,_("Appearance"),1);
    const char *names[]={_("Light"),_("Dark"),_("Monochrome")};
    for(int i=0;i<3;i++){
        KuRect r={24,y+i*72,s->w-48,64};ku_radio(&s->ui,r,names[i],flags(s)|(s->theme==i?KU_SELECTED:0));target(s,r,THEME,i);
    }
    y+=232;row(s,(KuRect){24,y,s->w-48,80},_("Desktop layout"),_("Grid and labels"),GO,DESKTOP);
}
static void panel_settings(Shell *s){
    int y=heading(s,_("Panels"),1);
    check(s,(KuRect){24,y,s->w-48,64},_("Show navigation panel"),s->panel_visible,TOGGLE,CFG_PANEL);y+=80;
    text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,_("Panel height"));y+=48;
    for(int i=0;i<3;i++){
        char label[32];int h=64+i*16;snprintf(label,sizeof label,"%d px",h);
        KuRect r={24,y+i*72,s->w-48,64};
        ku_radio(&s->ui,r,label,flags(s)|(s->panel_height==h?KU_SELECTED:0));target(s,r,TOGGLE,100+h);
    }
}
static void input_settings(Shell *s){
    int y=heading(s,_("Input and language"),1);
    row(s,(KuRect){24,y,s->w-48,80},_("System locale"),setlocale(LC_MESSAGES,NULL),GO,STATUS);
    row(s,(KuRect){24,y+88,s->w-48,80},_("On-screen keyboard"),_("Open system keyboard"),KEYBOARD,0);
    text(s,(KuRect){24,y+184,s->w-48,48},KU_BODY,KU_INK,_("Keyboard shortcuts"));
    text(s,(KuRect){24,y+232,s->w-48,48},KU_SECONDARY,KU_MUTED,"Super + Home");
    text(s,(KuRect){24,y+280,s->w-48,48},KU_SECONDARY,KU_MUTED,"Super + F1 / F2 / F3");
}
static void widgets(Shell *s){
    int y=heading(s,_("Widgets"),1);
    check(s,(KuRect){24,y,s->w-48,72},_("Memory"),s->widget_mask&1,TOGGLE,CFG_MEMORY);
    check(s,(KuRect){24,y+80,s->w-48,72},_("Storage"),s->widget_mask&2,TOGGLE,CFG_DISK);
    button(s,(KuRect){24,y+168,s->w-48,64},_("Refresh values"),KU_SECONDARY_BUTTON,RESCAN,0);
}
static void status_view(Shell *s){
    int y=heading(s,_("System status"),1);char a[64],b[64],c[64];
    resource_text(a,sizeof a,b,sizeof b);
    row(s,(KuRect){24,y,s->w-48,80},_("Memory"),a,RESCAN,0);
    row(s,(KuRect){24,y+88,s->w-48,80},_("Storage"),b,RESCAN,0);
    if(s->battery>=0)snprintf(c,sizeof c,"%d%%",s->battery);else snprintf(c,sizeof c,"%s",_("Unknown"));
    row(s,(KuRect){24,y+176,s->w-48,80},_("Battery"),c,RESCAN,0);
    row(s,(KuRect){24,y+264,s->w-48,80},_("Wi-Fi"),s->wifi<0?_("Unknown"):s->wifi?_("Connected"):_("Disconnected"),RESCAN,0);
    if(s->light>=0){snprintf(c,sizeof c,"%d%%",s->light);row(s,(KuRect){24,y+352,s->w-48,80},_("Frontlight"),c,RESCAN,0);}
}
static void properties(Shell *s){
    int y=heading(s,_("Application details"),1);
    if(menu_app<0||menu_app>=s->app_count)return;
    App *a=&s->apps[menu_app];draw_icon(s,(KuRect){24,y,64,64},menu_app);
    text(s,(KuRect){104,y,s->w-128,64},KU_TITLE,KU_INK,a->name);y+=80;
    text(s,(KuRect){24,y,s->w-48,48},KU_SECONDARY,KU_MUTED,a->id);y+=56;
    text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_INK,a->detail);y+=72;
    button(s,(KuRect){24,y,s->w-48,64},_("Launch"),KU_PRIMARY,APP,menu_app);y+=72;
    button(s,(KuRect){24,y,s->w-48,64},_("Hide from catalog"),KU_SECONDARY_BUTTON,HIDE_APP,menu_app);
}
static void power(Shell *s){
    int y=heading(s,_("Power"),1);
    row(s,(KuRect){24,y,s->w-48,80},_("Lock"),NULL,POWER_ACTION,1);
    row(s,(KuRect){24,y+88,s->w-48,80},_("Restart"),NULL,POWER_ACTION,2);
    row(s,(KuRect){24,y+176,s->w-48,80},_("Power off"),NULL,POWER_ACTION,3);
}
static void body(Shell *s){
    ku_target(&s->ui,s->win);
    KuRect full={0,0,s->w,s->body_h};
    KuRect damage=s->damage.w>0?ku_intersect(full,s->damage):full;
    ku_clip(&s->ui,damage);ku_clear(&s->ui,damage);
    s->target_count=0;visible_count=0;
    switch(s->view){
    case HOME:home(s,0);break;case EDIT:home(s,1);break;case APPS:applications(s);break;
    case WINDOWS:windows(s);break;case SETTINGS:settings(s);break;case DESKTOP:desktop_settings(s);break;
    case PAGES:pages(s);break;case CATEGORIES:categories_view(s);break;case HIDDEN:hidden_view(s);break;
    case APPEARANCE:appearance(s);break;case PANELS:panel_settings(s);break;case INPUT:input_settings(s);break;
    case WIDGETS:case WIDGET_SETTINGS:widgets(s);break;case STATUS:status_view(s);break;
    case PROPERTIES:properties(s);break;case POWER:power(s);break;default:settings(s);break;
    }
    if(*s->message||s->confirm){
        int w=min(s->w-48,640),x=(s->w-w)/2,y=max(8,(s->body_h-240)/2);
        KuRect r={x,y,w,240};s->target_count=0;
        ku_dialog(&s->ui,r,s->confirm?_("Confirm action"):_("Operation failed"),
            s->confirm==1?_("Restart the device?"):s->confirm==2?_("Power off the device?"):
            s->confirm==3?_("Remove this empty page?"):s->message);
        button(s,(KuRect){x+24,y+152,(w-56)/2,64},_("Cancel"),KU_SECONDARY_BUTTON,DISMISS,0);
        button(s,(KuRect){x+32+(w-56)/2,y+152,(w-56)/2,64},s->confirm?_("Confirm"):_("Close"),KU_PRIMARY,s->confirm?CONFIRM:DISMISS,0);
    }
    ku_unclip(&s->ui);s->dirty=0;s->damage=(KuRect){0};
}
static Target panel_targets[16],overlay_targets[32];
static int npanel,noverlay;
static void panels(Shell *s){
    int saved=s->target_count;Target old[TARGET_LIMIT];memcpy(old,s->targets,(size_t)saved*sizeof(Target));s->target_count=0;
    int ph=s->panel_height;
    ku_target(&s->ui,s->top);ku_clear(&s->ui,(KuRect){0,0,root_w,64});
    time_t now=time(NULL);struct tm tm;char clock[64],date[128],battery[32];
    localtime_r(&now,&tm);strftime(clock,sizeof clock,"%H:%M",&tm);strftime(date,sizeof date,"%a, %e %b",&tm);
    text(s,(KuRect){24,0,100,64},KU_BODY,KU_INK,clock);
    text(s,(KuRect){136,0,max(0,root_w-400),64},KU_SECONDARY,KU_MUTED,date);
    if(s->battery>=0)snprintf(battery,sizeof battery,"%d%%",s->battery);else snprintf(battery,sizeof battery,"—");
    ku_icon(&s->ui,(KuRect){root_w-216,16,32,32},KU_WIFI,s->wifi==1?KU_INK:KU_MUTED);
    ku_icon(&s->ui,(KuRect){root_w-168,16,32,32},KU_BATTERY,KU_INK);
    text(s,(KuRect){root_w-128,0,104,64},KU_BODY,KU_INK,battery);
    ku_surface(&s->ui,(KuRect){0,62,root_w,2},0,KU_LINE,KU_LINE,0);
    ku_target(&s->ui,s->bottom);ku_clear(&s->ui,(KuRect){0,0,root_w,ph});
    int w=(root_w-32)/3;
    const char *labels[]={_("Home"),_("Applications"),_("Windows")};
    KuIcon icons[]={KU_HOME,KU_GRID,KU_WINDOWS};
    for(int i=0;i<3;i++){
        KuRect r={16+i*w,4,w-8,ph-8};
        if(s->visible&&s->view==i)ku_surface(&s->ui,r,16,KU_SURFACE,KU_SURFACE,0);
        if(r.w>=144){
            ku_icon(&s->ui,(KuRect){r.x+12,r.y+(r.h-32)/2,32,32},icons[i],KU_INK);
            ku_text(&s->ui,(KuRect){r.x+52,r.y,r.w-56,r.h},KU_SECONDARY,KU_INK,labels[i],true);
        }else ku_icon(&s->ui,(KuRect){r.x+(r.w-32)/2,r.y+(r.h-32)/2,32,32},icons[i],KU_INK);
        target(s,r,GO,i);
    }
    npanel=min(s->target_count,16);memcpy(panel_targets,s->targets,(size_t)npanel*sizeof(Target));
    s->target_count=saved;memcpy(s->targets,old,(size_t)saved*sizeof(Target));
}
static void quick_draw(Shell *s){
    if(!s->quick)return;
    int saved=s->target_count;Target old[TARGET_LIMIT];memcpy(old,s->targets,(size_t)saved*sizeof(Target));s->target_count=0;
    int w=root_w-48;ku_target(&s->ui,overlay);ku_clear(&s->ui,(KuRect){0,0,w,overlay_h});
    ku_surface(&s->ui,(KuRect){0,0,w,overlay_h},24,KU_PAPER,KU_INK,2);
    text(s,(KuRect){24,12,w-112,64},KU_TITLE,KU_INK,_("Quick settings"));
    icon_button(s,(KuRect){w-88,12,64,64},KU_CLOSE,QUICK_OPEN,0);
    int y=88;
    if(s->wifi>=0){
        row(s,(KuRect){24,y,w-48,72},_("Wi-Fi"),s->wifi?_("Connected"):_("Disconnected"),SYSTEM_SETTINGS,0);y+=80;
    }
    if(s->light>=0){
        char value[32];snprintf(value,sizeof value,"%d%%",s->light);
        text(s,(KuRect){24,y,w-144,40},KU_BODY,KU_INK,_("Frontlight"));
        ku_text(&s->ui,(KuRect){w-120,y,96,40},KU_BODY,KU_INK,value,true);y+=44;
        icon_button(s,(KuRect){24,y,64,64},KU_MINUS,LIGHT,-10);
        ku_slider(&s->ui,(KuRect){96,y,w-192,64},s->light,100,0);
        target(s,(KuRect){96,y,w-192,64},LIGHT,0);
        icon_button(s,(KuRect){w-88,y,64,64},KU_PLUS,LIGHT,10);y+=72;
    }
    button(s,(KuRect){24,y,w-48,64},_("Keyboard"),KU_SECONDARY_BUTTON,KEYBOARD,0);y+=72;
    if(getenv("KAARNE_REFRESH_COMMAND")){button(s,(KuRect){24,y,w-48,64},_("Full refresh"),KU_SECONDARY_BUTTON,REFRESH,0);y+=72;}
    button(s,(KuRect){24,y,w-48,64},_("System settings"),KU_SECONDARY_BUTTON,SYSTEM_SETTINGS,0);y+=72;
    button(s,(KuRect){24,y,w-48,64},_("Power"),KU_SECONDARY_BUTTON,GO,POWER);
    noverlay=min(s->target_count,32);memcpy(overlay_targets,s->targets,(size_t)noverlay*sizeof(Target));
    s->target_count=saved;memcpy(s->targets,old,(size_t)saved*sizeof(Target));
}
static void apply_theme(Shell *s){
    KuCanvas *c=&s->ui;
    /* Colors retain their allocated pixel identities on TrueColor visuals. */
    static const int light[]={15,14,12,7,5,9,2,0};
    static const int dark[]={0,2,4,8,11,6,13,15};
    for(int i=0;i<KU_COLOR_COUNT;i++){
        int n=(s->theme==1?dark:light)[i];
        if(s->theme==2)n=n>=8?15:0;
        XftColorFree(c->display,c->visual,c->colormap,&c->colors[i]);
        unsigned short g=(unsigned short)(n*4369u);XRenderColor color={g,g,g,65535};
        if(!XftColorAllocValue(c->display,c->visual,c->colormap,&color,&c->colors[i]))abort();
    }
}
static void struts(Shell *s){
    Atom p=atom(s,"_NET_WM_STRUT_PARTIAL"),legacy=atom(s,"_NET_WM_STRUT");
    unsigned long top[12]={0,0,64,0,0,0,0,0,0,(unsigned long)max(0,root_w-1),0,0};
    unsigned long bottom[12]={0,0,0,(unsigned long)s->panel_height,0,0,0,0,0,0,0,(unsigned long)max(0,root_w-1)};
    cardinals(s,s->top,p,top,12);cardinals(s,s->top,legacy,top,4);
    if(!s->panel_visible||panel_mode)bottom[3]=0;
    cardinals(s,s->bottom,p,bottom,12);cardinals(s,s->bottom,legacy,bottom,4);
}
static void geometry(Shell *s){
    XWindowAttributes a;
    if(!XGetWindowAttributes(s->d,s->root,&a))return;
    root_w=a.width;root_h=a.height;
    XMoveResizeWindow(s->d,s->top,0,0,(unsigned)root_w,64);
    XMoveResizeWindow(s->d,s->bottom,0,root_h-s->panel_height,(unsigned)root_w,(unsigned)s->panel_height);
    struts(s);
    if(s->panel_visible&&!panel_mode)XMapWindow(s->d,s->bottom);else XUnmapWindow(s->d,s->bottom);
    if(!panel_mode)XMapWindow(s->d,s->top);else XUnmapWindow(s->d,s->top);
    if(XGetWindowAttributes(s->d,s->win,&a)){s->w=a.width;s->h=a.height;s->body_h=a.height;}
    overlay_h=min(root_h-24,600);overlay_y=root_h-overlay_h-12;
    XMoveResizeWindow(s->d,overlay,24,overlay_y,(unsigned)max(1,root_w-48),(unsigned)max(1,overlay_h));
    s->dirty=1;s->damage=(KuRect){0};
}
static void show_quick(Shell *s){
    s->quick=!s->quick;
    if(s->quick){
        sample(s);XMapRaised(s->d,overlay);XSetInputFocus(s->d,overlay,RevertToPointerRoot,CurrentTime);quick_draw(s);
    }else {XUnmapWindow(s->d,overlay);Window w=active_window(s);if(w)XSetInputFocus(s->d,w,RevertToPointerRoot,CurrentTime);}
    ku_cancel(&s->input);
}
static void snapshot_clear(void){for(int i=0;i<snapshot_count;i++){free(snapshot[i].id);snapshot[i]=(Slot){0};}snapshot_count=0;}
static void begin_edit(Shell *s){
    snapshot_clear();snapshot_count=s->slot_count;
    for(int i=0;i<snapshot_count;i++){snapshot[i]=s->slots[i];if(snapshot[i].id)snapshot[i].id=strdup(snapshot[i].id);}
    editing=1;s->edit_slot=-1;
}
static void cancel_edit(Shell *s){
    for(int i=0;i<s->slot_count;i++)free(s->slots[i].id);
    memset(s->slots,0,sizeof s->slots);
    memcpy(s->slots,snapshot,(size_t)snapshot_count*sizeof(Slot));s->slot_count=snapshot_count;
    memset(snapshot,0,sizeof snapshot);snapshot_count=0;editing=0;s->edit_slot=-1;
}
static void go(Shell *s,int view){
    if(s->quick)show_quick(s);
    if(editing&&view!=EDIT){cancel_edit(s);}
    if(view==EDIT&&!editing)begin_edit(s);
    if(view!=s->view){if(view<=WINDOWS)history_count=0;else if(history_count<16)history[history_count++]=s->view;}
    s->previous=s->view;s->view=view;s->app_page=0;s->input=(KuInput){0};dropdown=0;
    if(view==HOME||view==STATUS)sample(s);
    if(view==APPS)s->need_catalog=1;
    activate(s,s->win);s->dirty=1;
}
static void spawn_command(Shell *s,const char *file,const char *arg){
    if(!file||!*file)return;
    pid_t p=fork();
    if(p==0){sigset_t empty;sigemptyset(&empty);sigprocmask(SIG_SETMASK,&empty,NULL);
        if(arg)execlp(file,file,arg,(char *)NULL);else execlp(file,file,(char *)NULL);_exit(127);}
    if(p<0)snprintf(s->message,sizeof s->message,"%s",_("Unable to start command"));
}
static void platform(Shell *s,const char *op,const char *value){
    const char *helper=getenv("KAARNE_PLATFORM");
    if(!helper||!*helper){snprintf(s->message,sizeof s->message,"%s",_("System action unavailable"));return;}
    if(s->job.kind==2)job_cancel(s);
    if(!run_command(s,helper,op,value))snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
}
static unsigned long monotonic_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned long)t.tv_sec*1000ul+(unsigned long)t.tv_nsec/1000000ul;}
static void mark_hidden(Shell *s,int app,int state){
    if(app<0||app>=s->app_count)return;
    const char *id=s->apps[app].id;int i;
    for(i=0;i<s->slot_count;i++)if(s->slots[i].id&&!strcmp(s->slots[i].id,id))break;
    if(i==s->slot_count){if(i>=SLOT_LIMIT)return;s->slots[i].id=strdup(id);if(!s->slots[i].id)return;s->slot_count++;}
    s->slots[i].state=state;config_save(s);
}
static void action(Shell *s,int a,int arg,KuRect r,int x){
    switch(a){
    case GO:if(arg==HOME&&s->view==HOME&&s->visible)s->page=s->start_page;go(s,arg);break;
    case BACK:{int v=history_count?history[--history_count]:HOME;int n=history_count;go(s,v);history_count=v<=WINDOWS?0:n;break;}
    case PREV:case NEXT:{int delta=a==NEXT?1:-1;if(s->view==HOME||s->view==EDIT)s->page=max(0,s->page+delta);else s->app_page=max(0,s->app_page+delta);break;}
    case APP:{
        if(arg<0||arg>=s->app_count)break;
        unsigned long now=monotonic_ms();
        if(arg==last_app&&now-last_launch<1000)break;
        if(s->job.kind==2)job_cancel(s);
        if(launch_app(s,arg)){last_app=arg;last_launch=now;}
        else snprintf(s->message,sizeof s->message,"%s",_("Application service is busy"));
        break;}
    case APP_MENU:menu_app=arg;go(s,PROPERTIES);break;
    case WINDOW:if(arg>=0&&arg<s->window_count)activate(s,s->windows[arg]);break;
    case CLOSE_WINDOW:if(arg>=0&&arg<s->window_count)close_window(s,s->windows[arg]);break;
    case QUERY:if(s->ic)XSetICFocus(s->ic);break;
    case MODE:s->list=arg;s->app_page=0;break;
    case CATEGORY:s->category=arg;go(s,APPS);break;
    case QUICK_OPEN:show_quick(s);break;
    case DISMISS:s->confirm=0;s->message[0]=0;break;
    case POWER_ACTION:if(arg==1)platform(s,"lock",NULL);else s->confirm=arg-1;break;
    case CONFIRM:
        if(s->confirm==1)platform(s,"reboot",NULL);
        else if(s->confirm==2)platform(s,"poweroff",NULL);
        else if(s->confirm==3&&pending_power>=0){
            int per=page_size(s),base=pending_power*per;
            if(base<s->slot_count){int n=min(per,s->slot_count-base);memmove(s->slots+base,s->slots+base+n,(size_t)(s->slot_count-base-n)*sizeof(Slot));s->slot_count-=n;memset(s->slots+s->slot_count,0,(size_t)n*sizeof(Slot));}
            config_save(s);
        }s->confirm=0;break;
    case TOGGLE:
        if(arg==CFG_AUTO){s->auto_add=!s->auto_add;slots_reconcile(s);}
        else if(arg==CFG_LABELS)s->show_labels=!s->show_labels;
        else if(arg==CFG_PANEL){s->panel_visible=!s->panel_visible;geometry(s);}
        else if(arg==CFG_MEMORY)s->widget_mask^=1;
        else if(arg==CFG_DISK)s->widget_mask^=2;
        else if(arg>=164&&arg<=196){s->panel_height=arg-100;geometry(s);}
        config_save(s);break;
    case GRID:if(arg<0)dropdown=!dropdown;else{int c[]={3,4,5,4},rr[]={4,5,6,3};if(arg<4){s->columns=c[arg];s->rows=rr[arg];s->page=0;config_save(s);}dropdown=0;}break;
    case EDIT_PICK:
        if(arg<0||arg>=SLOT_LIMIT)break;
        if(s->edit_slot<0){if(s->slots[arg].id&&!s->slots[arg].state)s->edit_slot=arg;}
        else if(!s->slots[arg].state){
            Slot tmp=s->slots[arg];s->slots[arg]=s->slots[s->edit_slot];s->slots[s->edit_slot]=tmp;
            if(arg>=s->slot_count)s->slot_count=arg+1;
            s->edit_slot=-1;
        }break;
    case EDIT_REMOVE:if(s->edit_slot>=0){s->slots[s->edit_slot].state=1;s->edit_slot=-1;}break;
    case EDIT_DONE:editing=0;snapshot_clear();config_save(s);go(s,HOME);break;
    case EDIT_CANCEL:cancel_edit(s);go(s,HOME);break;
    case HIDE_APP:mark_hidden(s,arg,2);go(s,APPS);break;
    case RESTORE_APP:mark_hidden(s,arg,0);break;
    case THEME:s->theme=arg;apply_theme(s);config_save(s);break;
    case ADD_PAGE:{int n=page_count(s)*page_size(s);if(n+page_size(s)<=SLOT_LIMIT){s->slot_count=n+page_size(s);s->page=n/page_size(s);config_save(s);}break;}
    case SELECT_PAGE:s->page=arg;go(s,HOME);break;
    case PAGE_START:s->start_page=s->page;config_changed=1;break;
    case DELETE_PAGE:{
        int base=arg*page_size(s),n=min(page_size(s),s->slot_count-base),empty=1;
        for(int i=0;i<n;i++)if(s->slots[base+i].id)empty=0;
        if(empty&&page_count(s)>1){pending_power=arg;s->confirm=3;}
        else snprintf(s->message,sizeof s->message,"%s",_("Move shortcuts before removing this page"));
        break;}
    case LIGHT:{
        if(!arg&&r.w>32){r.x+=16;r.w-=32;}
        int value=arg?clamp(s->light+arg,0,100):ku_range_value(r,KU_HORIZONTAL,x,0,100);char b[16];snprintf(b,sizeof b,"%d",value);platform(s,"frontlight",b);break;}
    case SYSTEM_SETTINGS:spawn_command(s,getenv("KAARNE_SETTINGS_COMMAND")?getenv("KAARNE_SETTINGS_COMMAND"):"pb626-control-center",NULL);break;
    case KEYBOARD:spawn_command(s,getenv("KAARNE_KEYBOARD_COMMAND")?getenv("KAARNE_KEYBOARD_COMMAND"):"matchbox-keyboard",NULL);break;
    case REFRESH:spawn_command(s,getenv("KAARNE_REFRESH_COMMAND"),NULL);break;
    case RESCAN:sample(s);s->need_catalog=1;break;
    case EXIT_SHELL:s->running=0;break;
    default:break;
    }
    s->dirty=1;s->damage=(KuRect){0};
    if(a==TOGGLE&&arg==CFG_LABELS&&s->view==DESKTOP&&!*s->message)s->damage=r;
}
static void click(Shell *s,XButtonEvent *e,int press){
    Target *t=s->targets;int n=s->target_count,which=1;
    if(e->window==s->top){if(!press)show_quick(s);return;}
    if(e->window==s->bottom){t=panel_targets;n=npanel;which=2;}
    if(e->window==overlay){t=overlay_targets;n=noverlay;which=3;}
    if(s->quick&&which!=3)return;
    if(e->button!=Button1&&e->button!=Button3)return;
    if(press){
        ku_cancel(&s->input);active_surface=which;
        for(int i=0;i<n;i++)if(ku_contains(t[i].rect,e->x,e->y)){
            ku_action(&s->input,t[i].id,t[i].rect,true,(KuEvent){KU_PRESS,e->x,e->y});break;
        }
    }else if(which==active_surface){
        for(int i=0;i<n;i++)if(s->input.capture==t[i].id){
            int a=t[i].action,arg=t[i].arg;KuRect r=t[i].rect;
            if(ku_action(&s->input,t[i].id,r,true,(KuEvent){KU_RELEASE,e->x,e->y})){
                if(e->button==Button3&&a==APP){menu_app=arg;go(s,PROPERTIES);}else action(s,a,arg,r,e->x);
            }break;
        }
        ku_cancel(&s->input);
    }
}
static void key(Shell *s,XKeyEvent *e){
    KeySym sym=NoSymbol;char buf[128];int n=0;
    if(s->ic&&e->window==s->win){Status status;n=Xutf8LookupString(s->ic,e,buf,sizeof buf,&sym,&status);if(status==XBufferOverflow)n=0;}
    else n=XLookupString(e,buf,sizeof buf,&sym,NULL);
    if((e->state&Mod4Mask)&&sym==XK_Home){go(s,HOME);return;}
    if((e->state&Mod4Mask)&&sym>=XK_F1&&sym<=XK_F3){if(sym==XK_F3)show_quick(s);else go(s,sym==XK_F1?APPS:WINDOWS);return;}
    if(sym==XK_Escape){
        if(s->quick)show_quick(s);
        else if(s->confirm||*s->message)action(s,DISMISS,0,(KuRect){0},0);
        else if(s->view!=HOME)go(s,HOME);
        return;
    }
    Target *t=s->quick?overlay_targets:s->targets;int count=s->quick?noverlay:s->target_count;
    if(sym==XK_Tab||sym==XK_ISO_Left_Tab||sym==XK_Up||sym==XK_Down){
        uint32_t ids[TARGET_LIMIT];for(int i=0;i<count;i++)ids[i]=t[i].id;
        uint32_t old=s->input.focus;
        s->input.focus=ku_focus_next(old,ids,(size_t)count,sym==XK_Up||sym==XK_ISO_Left_Tab||(e->state&ShiftMask));
        KuRect d={0};for(int i=0;i<count;i++)if(t[i].id==old||t[i].id==s->input.focus){KuRect r=t[i].rect;if(!d.w)d=r;else{int x=min(d.x,r.x),y=min(d.y,r.y);d=(KuRect){x,y,max(d.x+d.w,r.x+r.w)-x,max(d.y+d.h,r.y+r.h)-y};}}
        s->damage=d;s->dirty=1;return;
    }
    Target *selected=NULL;for(int i=0;i<count;i++)if(t[i].id==s->input.focus)selected=&t[i];
    if(s->view==APPS&&!s->quick&&selected&&selected->action==QUERY){
        int changed=0;
        if(sym==XK_BackSpace)changed=ku_edit_backspace(&s->edit);
        else if(sym==XK_Delete)changed=ku_edit_delete(&s->edit);
        else if(sym==XK_Left)ku_edit_move(&s->edit,false);
        else if(sym==XK_Right)ku_edit_move(&s->edit,true);
        else if(sym==XK_Home)ku_edit_edge(&s->edit,false);
        else if(sym==XK_End)ku_edit_edge(&s->edit,true);
        else if(n>0&&n<(int)sizeof buf&&!(e->state&ControlMask))changed=ku_edit_insert(&s->edit,buf,(size_t)n);
        if(changed)s->app_page=0;
        s->dirty=1;return;
    }
    if((sym==XK_Return||sym==XK_space)&&selected){action(s,selected->action,selected->arg,selected->rect,selected->rect.x+selected->rect.w/2);return;}
    if(sym==XK_Left||sym==XK_Page_Up)action(s,PREV,0,(KuRect){0},0);
    else if(sym==XK_Right||sym==XK_Page_Down)action(s,NEXT,0,(KuRect){0},0);
    else if(sym==XK_Menu)go(s,SETTINGS);
}
static Window create_window(Shell *s,int override,int w,int h){
    XSetWindowAttributes a={0};a.override_redirect=override;a.background_pixel=WhitePixel(s->d,DefaultScreen(s->d));
    a.event_mask=ExposureMask|ButtonPressMask|ButtonReleaseMask|KeyPressMask|StructureNotifyMask|FocusChangeMask|VisibilityChangeMask;
    return XCreateWindow(s->d,s->root,0,0,(unsigned)max(1,w),(unsigned)max(1,h),0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel|CWEventMask,&a);
}
static int setup(Shell *s){
    s->d=XOpenDisplay(NULL);if(!s->d)return 0;
    XSetErrorHandler(xerror);
    int sc=DefaultScreen(s->d);s->root=RootWindow(s->d,sc);root_w=DisplayWidth(s->d,sc);root_h=DisplayHeight(s->d,sc);
    s->wm_delete=atom(s,"WM_DELETE_WINDOW");s->wm_protocols=atom(s,"WM_PROTOCOLS");
    s->utf8=atom(s,"UTF8_STRING");s->name=atom(s,"_NET_WM_NAME");s->active=atom(s,"_NET_ACTIVE_WINDOW");
    s->clients=atom(s,"_NET_CLIENT_LIST");s->net_state=atom(s,"_NET_WM_STATE");s->skip_taskbar=atom(s,"_NET_WM_STATE_SKIP_TASKBAR");
    s->net_type=atom(s,"_NET_WM_WINDOW_TYPE");s->desktop_type=atom(s,"_NET_WM_WINDOW_TYPE_DESKTOP");
    s->dock_type=atom(s,"_NET_WM_WINDOW_TYPE_DOCK");s->close=atom(s,"_NET_CLOSE_WINDOW");
    s->win=create_window(s,0,root_w,max(1,root_h-64-s->panel_height));
    s->top=create_window(s,0,root_w,64);s->bottom=create_window(s,0,root_w,s->panel_height);
    overlay=create_window(s,1,max(1,root_w-48),600);
    XStoreName(s->d,s->win,"Kaarne");XClassHint hint={(char *)"kaarne",(char *)"Kaarne"};XSetClassHint(s->d,s->win,&hint);
    XSetWMProtocols(s->d,s->win,&s->wm_delete,1);
    Atom state[]={s->skip_taskbar,atom(s,"_NET_WM_STATE_MAXIMIZED_VERT"),atom(s,"_NET_WM_STATE_MAXIMIZED_HORZ")};
    set_atoms(s,s->win,s->net_state,state,3);
    set_atoms(s,s->top,s->net_type,&s->dock_type,1);set_atoms(s,s->bottom,s->net_type,&s->dock_type,1);
    XWMHints hints={0};hints.flags=InputHint;hints.input=False;XSetWMHints(s->d,s->top,&hints);XSetWMHints(s->d,s->bottom,&hints);
    XSelectInput(s->d,s->root,PropertyChangeMask|StructureNotifyMask);
    XMoveWindow(s->d,s->win,0,panel_mode?0:64);
    if(!ku_open(&s->ui,s->d,s->win,DefaultVisual(s->d,sc),DefaultColormap(s->d,sc)))return 0;
    for(int i=0;i<16;i++){
        XColor c={.red=(unsigned short)(i*4369),.green=(unsigned short)(i*4369),.blue=(unsigned short)(i*4369),.flags=DoRed|DoGreen|DoBlue};
        if(!XAllocColor(s->d,s->ui.colormap,&c))return 0;
        gray[i]=c.pixel;
    }
    icon_image=XCreateImage(s->d,s->ui.visual,(unsigned)DefaultDepth(s->d,sc),ZPixmap,0,NULL,ICON_SIZE,ICON_SIZE,32,0);
    if(icon_image){icon_image->data=calloc(ICON_SIZE,(size_t)icon_image->bytes_per_line);if(!icon_image->data){XDestroyImage(icon_image);icon_image=NULL;}}
    apply_theme(s);
    XSetLocaleModifiers("");s->im=XOpenIM(s->d,NULL,NULL,NULL);
    if(s->im)s->ic=XCreateIC(s->im,XNInputStyle,XIMPreeditNothing|XIMStatusNothing,XNClientWindow,s->win,XNFocusWindow,s->win,NULL);
    if(s->ic){long mask=0;XGetICValues(s->ic,XNFilterEvents,&mask,NULL);XWindowAttributes a;XGetWindowAttributes(s->d,s->win,&a);XSelectInput(s->d,s->win,a.your_event_mask|mask);}
    Bool detectable=False;XkbSetDetectableAutoRepeat(s->d,True,&detectable);
    KeySym keys[]={XK_Home,XK_F1,XK_F2,XK_F3};unsigned mods[]={Mod4Mask,Mod4Mask|LockMask,Mod4Mask|Mod2Mask,Mod4Mask|LockMask|Mod2Mask};
    for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++)for(unsigned j=0;j<sizeof mods/sizeof mods[0];j++){
        KeyCode code=XKeysymToKeycode(s->d,keys[i]);if(code)XGrabKey(s->d,code,mods[j],s->root,False,GrabModeAsync,GrabModeAsync);
    }
    geometry(s);XMapWindow(s->d,s->win);s->visible=1;return 1;
}
static void event(Shell *s,XEvent *e){
    if(XFilterEvent(e,None))return;
    switch(e->type){
    case Expose:if(e->xexpose.count==0){if(e->xexpose.window==s->win){s->dirty=1;s->damage=(KuRect){0};}else if(e->xexpose.window==overlay)quick_draw(s);else panels(s);}break;
    case ConfigureNotify:
        if(e->xconfigure.window==s->root)geometry(s);
        else if(e->xconfigure.window==s->win){s->w=e->xconfigure.width;s->h=e->xconfigure.height;s->body_h=s->h;s->dirty=1;}
        break;
    case MapNotify:if(e->xmap.window==s->win){s->visible=1;s->dirty=1;}break;
    case UnmapNotify:if(e->xunmap.window==s->win){s->visible=0;ku_cancel(&s->input);}break;
    case VisibilityNotify:if(e->xvisibility.window==s->win){s->visible=e->xvisibility.state!=VisibilityFullyObscured;if(s->visible)s->dirty=1;}break;
    case FocusIn:if(e->xfocus.window==s->win&&s->ic)XSetICFocus(s->ic);break;
    case FocusOut:if(e->xfocus.window==s->win&&s->ic)XUnsetICFocus(s->ic);ku_cancel(&s->input);break;
    case ButtonPress:click(s,&e->xbutton,1);break;
    case ButtonRelease:click(s,&e->xbutton,0);break;
    case KeyPress:key(s,&e->xkey);break;
    case PropertyNotify:
        if(e->xproperty.atom==s->clients||e->xproperty.atom==s->active||s->view==WINDOWS){if(s->view==WINDOWS){ku_cancel(&s->input);s->dirty=1;s->damage=(KuRect){0};}}break;
    case ClientMessage:if(e->xclient.message_type==s->wm_protocols&&(Atom)e->xclient.data.l[0]==s->wm_delete)s->running=0;break;
    }
}
static void reap(Shell *s){
    /* Preserve the active helper's status for its pipe completion. */
    for(;;){
        siginfo_t info={0};
        if(waitid(P_ALL,0,&info,WEXITED|WNOHANG|WNOWAIT)<0||!info.si_pid)break;
        if(info.si_pid==s->job.pid)break;
        waitpid(info.si_pid,NULL,WNOHANG);
    }
}
int main(int argc,char **argv){
    setlocale(LC_ALL,"");bindtextdomain("kaarne",LOCALEDIR);bind_textdomain_codeset("kaarne","UTF-8");textdomain("kaarne");
    if(argc>1&&!strcmp(argv[1],"--version")){puts("Kaarne 0.2.0");return 0;}
    if(argc>1&&!strcmp(argv[1],"--external-panels"))panel_mode=1;
    setenv("XDG_CURRENT_DESKTOP","Kaarne",0);
    Shell *s=calloc(1,sizeof *s);if(!s)return 1;
    s->job.fd=-1;s->watch=-1;s->edit_slot=-1;s->view=HOME;s->running=1;s->dirty=1;
    config_load(s);ku_edit_init(&s->edit,s->query,sizeof s->query);
    sigset_t signals;sigemptyset(&signals);sigaddset(&signals,SIGTERM);sigaddset(&signals,SIGINT);sigaddset(&signals,SIGCHLD);
    sigprocmask(SIG_BLOCK,&signals,NULL);signal_fd=signalfd(-1,&signals,SFD_NONBLOCK|SFD_CLOEXEC);
    if(!setup(s)){fprintf(stderr,"Kaarne: unable to initialize X11\n");return 1;}
    fcntl(ConnectionNumber(s->d),F_SETFD,FD_CLOEXEC);
    sample(s);s->watch=watch_apps();s->need_catalog=1;clock_minute=(int)(time(NULL)/60);
    panels(s);
    while(s->running){
        while(XPending(s->d)){XEvent e;XNextEvent(s->d,&e);event(s,&e);}
        if(s->need_catalog&&s->job.fd<0&&!editing)catalog_start(s);
        if(s->dirty&&s->visible){body(s);if(s->quick)quick_draw(s);}
        if(s->visible&&s->job.fd<0&&!s->need_catalog&&visible_count)icons_start(s,visible_apps,visible_count);
        
        if(config_changed){config_changed=0;config_save(s);}
        XFlush(s->d);
        struct pollfd p[]={{ConnectionNumber(s->d),POLLIN,0},{s->watch,POLLIN,0},{s->job.fd,POLLIN|POLLHUP,0},{signal_fd,POLLIN,0}};
        int timeout=!panel_mode?(int)((60-time(NULL)%60)*1000):-1;
        int wait=job_wait_ms(s);if(wait>=0&&(timeout<0||wait<timeout))timeout=wait;
        int rc=poll(p,4,timeout);
        if(rc<0){if(errno==EINTR)continue;break;}
        if(p[0].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[1].revents&POLLIN){char buf[16384];while(read(s->watch,buf,sizeof buf)>0){}close(s->watch);s->watch=watch_apps();s->need_catalog=1;}
        if(p[2].revents&(POLLIN|POLLHUP|POLLERR)){int kind=s->job.kind;job_read(s);if(kind==4&&s->job.fd<0){sample(s);if(s->quick)quick_draw(s);}}
        job_timeout(s);
        if(p[3].revents&POLLIN){
            struct signalfd_siginfo info;while(read(signal_fd,&info,sizeof info)==sizeof info){
                if(info.ssi_signo==SIGTERM||info.ssi_signo==SIGINT)s->running=0;
                else reap(s);
            }
        }
        int minute=(int)(time(NULL)/60);
        if(minute!=clock_minute&&!panel_mode){clock_minute=minute;sample(s);panels(s);}
    }
    job_cancel(s);if(editing)cancel_edit(s);snapshot_clear();
    if(s->watch>=0)close(s->watch);
    if(signal_fd>=0)close(signal_fd);
    catalog_free(s);for(int i=0;i<s->slot_count;i++)free(s->slots[i].id);
    for(int i=0;i<ICON_CACHE;i++)free(s->icons[i].id);
    if(icon_image)XDestroyImage(icon_image);
    XFreeColors(s->d,s->ui.colormap,gray,16,0);
    if(s->ic)XDestroyIC(s->ic);
    if(s->im)XCloseIM(s->im);
    ku_close(&s->ui);XCloseDisplay(s->d);free(s);return 0;
}
