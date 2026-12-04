/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "shell.h"
#include "buttons.h"
#include <X11/extensions/XTest.h>
#include <X11/extensions/shape.h>
#include "visual.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/wireless.h>
#include <glob.h>
#include <sys/utsname.h>
#include <linux/netlink.h>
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
    APP_MENU, WIDGET, THEME, RESCAN, EXIT_SHELL,
    FOLDER_OPEN, FOLDER_NEW, FOLDER_RENAME, FOLDER_DISSOLVE, FOLDER_ADD, FOLDER_REMOVE,
    FOLDER_SELECT, SHORTCUT_NEW, SHORTCUT_EDIT, FORM_FIELD, FORM_SAVE, FORM_CANCEL,
    PAGE_RENAME, PAGE_UP, PAGE_DOWN, PAGE_OPEN, ADD_HOME, KEY_DONE,
    FORM_TERMINAL, WIDGET_CONFIG, PANEL_KEY, FONT_SCALE, LOCK_SETTINGS, IDLE_MINUTES, SLEEP_MODE, IDLE_DIM_MINUTES, IDLE_DIM_PERCENT, IDLE_BLANK_MINUTES, IDLE_OFF_MINUTES, TETHER_ACTION, NETWORK_REFRESH, PANEL_EDGE, TAB_SIZE, TAB_HOLD, NAV_SIZE, SYSTEM_LANGUAGE, STATUS_SIZE, EXT_OPEN, EXT_CHOICE, EXT_OPTION, EXT_NUMBER, EXT_SWITCH, EXT_APPLY, EXT_REFRESH, EXT_INVOKE, EXT_TEXT, EXT_TEXT_DONE, EXT_FILTER, EXT_GESTURE, EXT_GESTURE_PICK, EXT_FILE, EXT_SLIDER, EXT_DIRECT_OPTION
};
enum { WIFI_UI_OP=1000,WIFI_UI_PICK };
enum { CFG_AUTO, CFG_LABELS, CFG_PANEL, CFG_MEMORY, CFG_DISK };
static Window overlay,quick_backdrop,quick_previous_focus,modal,modal_previous_focus,sleep_cover,tabs_dock;
static uint32_t quick_previous_target;
static bool quick_outside_pressed;
static void quick_close(Shell *,bool);
static bool light_busy(Shell *);
static Window tab_press;
static unsigned long tab_press_time;
static int tab_icon_apps[ICON_CACHE],tab_icon_count;
static Atom window_icon_atom;
static KuRect tab_rects[256];
static Window tab_windows[256];
static int tab_count,tab_offset;
static KuRect tab_more;
static bool tab_more_pressed,logout_requested;
static void draw_tabs(Shell *);
static int tab_wrap(KuCanvas *,const char *,int,char [128][256]);
static Atom lifecycle_atom,physical_button,display_request,keyboard_request;
static KaButtons physical_keys;
static bool physical_enabled,pointer_fallback,pointer_vertical;

static bool session_suspending,touch_pending;
static void draw_panels(Shell *,int,int);
static unsigned long power_key_deadline;
static char power_key_single[16],power_key_double[16];
static unsigned long monotonic_ms(void);
static uint32_t modal_previous_target;
static int modal_w,modal_h;
static int battery_fd=-1;
static Window create_window(Shell *,int,int,int);
static int overlay_h, overlay_y, overlay_x, overlay_w, root_w, root_h;
static int active_surface, pending_power;
static int quick_page,quick_page_max;
static Target pressed_target;
static Window pressed_window;
static unsigned pressed_button;
static unsigned long pressed_at;
static const char *ui_wanted[32];static int ui_wanted_count;
static struct { KuRangeDrag drag; Target target; Window window; int value,maximum; } slider;
static void slider_cancel(Shell *s){if(slider.drag.active){slider.drag.active=false;ku_cancel(&s->input);s->dirty=1;s->damage=(KuRect){0};}}
static int slider_value(Window w,int action,int fallback){return slider.drag.active&&slider.window==w&&slider.target.action==action?slider.value:fallback;}
static int history[16],history_count;
static int view_pages[EXT_SETTINGS_VIEW+1],body_page_max;
static uint32_t view_focus[EXT_SETTINGS_VIEW+1];
static uint16_t filtered[APP_LIMIT];
static int filtered_count,filtered_category=-1;
static uint64_t filtered_epoch=UINT64_MAX;
static char filtered_query[256];
static int dropdown, menu_app=-1, editing, config_changed, snapshot_count;
static uint32_t dropdown_focus;
static char picker_saved_query[256],category_saved_query[256];
static int picker_saved_category,category_saved_category,category_saved_page;
static bool category_origin_saved,navigating_back;
static int selected_page,current_folder,rename_kind,rename_target,keyboard;
static int widget_index;
static char memory_text[64],storage_text[64];
static int memory_percent=-1,disk_percent=-1;
static KuRect clock_widget;
static Window last_active, watched_active;
static int fullscreen_active;
static int custom_platform;
static bool tether_refresh;
static unsigned long connectivity_due,ssid_due;
static unsigned long tether_retry_at,tether_retry_until;
static char menu_id[4097],shortcut_id[128];
static Slot *snapshot;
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
/* Preference changes invalidate the existing symbolic icon cache. */
static void reload_icon_theme(Shell *s){
    if(!*s->config)return;
    char path[4096],name[128]={0};const char *end=strrchr(s->config,'/');
    if(!end)return;
    int n=snprintf(path,sizeof path,"%.*s/icon-theme",(int)(end-s->config),s->config);
    if(n<=0||n>=(int)sizeof path)return;
    FILE *f=fopen(path,"r");
    if(f){if(fgets(name,sizeof name,f))name[strcspn(name,"\r\n")]=0;fclose(f);}
    if(!strcmp(name,s->icon_theme))return;
    memcpy(s->icon_theme,name,sizeof name);
    if(s->job.kind==2)job_cancel(s);
    icon_cache_clear(s);s->dirty=1;s->damage=(KuRect){0};draw_panels(s,1,1);
}
static void reload_settings_style(Shell *s){
    if(!s->settings_return)return;
    s->settings_return=false;reload_icon_theme(s);ku_reload_font(&s->ui);s->dirty=1;s->damage=(KuRect){0};

}
static void update_fullscreen(Shell *s){
    Window w=active_window(s);
    if(w&&w!=s->win&&w!=s->top&&w!=s->bottom&&w!=tabs_dock&&w!=overlay){
        if(w!=watched_active){XSelectInput(s->d,w,PropertyChangeMask|StructureNotifyMask);watched_active=w;}
    }
    int full=w&&w!=s->win&&has_atom(s,w,s->net_state,atom(s,"_NET_WM_STATE_FULLSCREEN"));
    if(full==fullscreen_active)return;
    fullscreen_active=full;
    if(panel_mode)return;
    if(full){XUnmapWindow(s->d,s->top);XUnmapWindow(s->d,s->bottom);XUnmapWindow(s->d,tabs_dock);}
    else {if(s->status_visible)XMapWindow(s->d,s->top);if(s->panel_visible)XMapWindow(s->d,s->bottom);if(s->tabs_visible)XMapWindow(s->d,tabs_dock);}
}
static void read_windows(Shell *s){
    unsigned long n;Window *v=(Window *)property(s,s->root,s->clients,XA_WINDOW,1024,&n);
    s->window_count=0;
    for(unsigned long i=0;v&&i<n&&s->window_count<256;i++){
        Window w=v[i];
        if(w==s->win||w==s->top||w==s->bottom||w==tabs_dock||w==overlay||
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
static int touch_state(void){
    const char *path=getenv("KAARNE_TOUCH_POWER_STATE"),*provider=getenv("KAARNE_PLATFORM");
    if(!path||!*path||!provider||!*provider)return -1;
    int state=read_number(path,-1);return state==0||state==1?state:-1;
}
static bool touch_allowed(Shell *s){
    int state=touch_state();
    if(state<0||session_suspending)return false;
    /* A locked session may restore its disabled touchscreen, but may not
       use this gesture to disable authentication or send synthetic input. */
    if(state==1){
        if(XGrabKeyboard(s->d,s->root,False,GrabModeAsync,GrabModeAsync,CurrentTime)!=GrabSuccess)return false;
        XUngrabKeyboard(s->d,CurrentTime);XSync(s->d,False);
    }
    return true;
}
static void request_touch(Shell *s){
    if(touch_allowed(s))touch_pending=!touch_pending;
}
/* The override is read-only and supports isolated integration tests. */
static const char *sysfs_root(void){
    const char *root=getenv("KAARNE_SYSFS_ROOT");
    return root&&root[0]=='/'&&strlen(root)<512?root:"/sys";
}
static void sample_backlight(Shell *s){
    char base[768],path[2048],name[256]={0};
    snprintf(base,sizeof base,"%s/class/backlight",sysfs_root());
    s->light=s->light_level=s->light_enabled=-1;
    s->light_can_toggle=s->light_can_set=false;
    DIR *d=opendir(base);if(!d)return;
    struct dirent *e;
    while((e=readdir(d))){
        if(e->d_name[0]=='.'||(*name&&strcmp(e->d_name,name)>=0))continue;
        snprintf(path,sizeof path,"%s/%s/max_brightness",base,e->d_name);
        int maxlight=read_number(path,-1);if(maxlight<=0)continue;
        snprintf(path,sizeof path,"%s/%s/brightness",base,e->d_name);
        int level=read_number(path,-1);if(level<0)continue;
        s->light_can_set=custom_platform||access(path,W_OK)==0||access("/usr/bin/busctl",X_OK)==0||access("/usr/bin/brightnessctl",X_OK)==0;
        snprintf(path,sizeof path,"%s/%s/bl_power",base,e->d_name);
        int power=read_number(path,-1);
        s->light_can_toggle=power>=0&&(custom_platform||access(path,W_OK)==0);
        s->light_enabled=power<0?-1:power==0;
        s->light_level=clamp((int)(((long long)level*100+maxlight/2)/maxlight),0,100);
        s->light=s->light_enabled==0?0:s->light_level;
        snprintf(name,sizeof name,"%s",e->d_name);
    }
    closedir(d);
}
static bool sample_battery(Shell *s){
    char root[768];snprintf(root,sizeof root,"%s/class/power_supply",sysfs_root());
    Battery next=battery_read(root);
    bool changed=!battery_equal(next,s->battery_state);
    s->battery_state=next;s->battery=next.status==BAT_FULL?100:next.percent;
    return changed;
}
static int battery_watch(void){
    int fd=socket(AF_NETLINK,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,NETLINK_KOBJECT_UEVENT);
    if(fd<0)return -1;
    struct sockaddr_nl addr={.nl_family=AF_NETLINK,.nl_groups=1};
    if(bind(fd,(struct sockaddr *)&addr,sizeof addr)<0){close(fd);return -1;}
    return fd;
}
static bool battery_event(int fd){
    bool changed=false;
    /* Bound the drain to avoid starving X11 under a burst of uevents. */
    for(int i=0;i<64;i++){
        char buf[8192];struct sockaddr_nl addr={0};socklen_t len=sizeof addr;
        ssize_t n=recvfrom(fd,buf,sizeof buf,MSG_DONTWAIT,(struct sockaddr *)&addr,&len);
        if(n<0){if(errno==ENOBUFS)changed=true;break;}
        if(!n||addr.nl_pid!=0)continue;
        for(size_t off=0;off<(size_t)n;){
            size_t size=strnlen(buf+off,(size_t)n-off);
            if(size==(size_t)n-off)break;
            if(!strcmp(buf+off,"SUBSYSTEM=power_supply")||!strcmp(buf+off,"SUBSYSTEM=backlight")){changed=true;break;}
            off+=size+1;
        }
    }
    return changed;
}
/* WEXT is a best-effort standard Linux query, not a board contract.
 * Drivers without it simply keep the generic Wi-Fi label. No subprocess. */
static void sample_ssid(Shell *s){
    s->wifi_ssid_fallback[0]=0;
    if(s->wifi!=1||s->wifi_enabled==0||s->wifi_monitor||!*s->wifi_interface||
       strlen(s->wifi_interface)>=IFNAMSIZ||getenv("KAARNE_SYSFS_ROOT"))return;
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);if(fd<0)return;
    struct iwreq req={0};char raw[IW_ESSID_MAX_SIZE+1]={0};
    memcpy(req.ifr_name,s->wifi_interface,strlen(s->wifi_interface)+1);
    req.u.essid.pointer=raw;req.u.essid.length=IW_ESSID_MAX_SIZE;req.u.essid.flags=0;
    if(ioctl(fd,SIOCGIWESSID,&req)==0&&req.u.essid.flags){
        raw[IW_ESSID_MAX_SIZE]=0;
        size_t n=strnlen(raw,IW_ESSID_MAX_SIZE);
        for(size_t i=0;i<n;i++)if((unsigned char)raw[i]<32||raw[i]==127)raw[i]=' ';
        /* Do not pass invalid byte strings to Xft. */
        mbstate_t state={0};const char *p=raw;
        if(mbsrtowcs(NULL,&p,0,&state)!=(size_t)-1)memcpy(s->wifi_ssid_fallback,raw,n+1);
    }
    close(fd);
}
static void sample(Shell *s){
    s->wifi_enabled=-1;
    char base[768];snprintf(base,sizeof base,"%s/class/rfkill",sysfs_root());
    DIR *rf=opendir(base);if(rf){struct dirent *e;while((e=readdir(rf))){
        if(e->d_name[0]=='.')continue;
        char path[2048],type[32];snprintf(path,sizeof path,"%s/%s/type",base,e->d_name);
        FILE *f=fopen(path,"r");if(!f)continue;int iswifi=fgets(type,sizeof type,f)&&!strncmp(type,"wlan",4);fclose(f);
        if(iswifi){snprintf(path,sizeof path,"%s/%s/soft",base,e->d_name);int soft=read_number(path,-1);if(soft>=0){snprintf(path,sizeof path,"%s/%s/hard",base,e->d_name);s->wifi_enabled=!soft&&read_number(path,0)==0;}break;}
    }closedir(rf);}
    sample_battery(s);
    sample_backlight(s);
    int previous_dbm=s->wifi_dbm;
    char previous_iface[64];memcpy(previous_iface,s->wifi_interface,sizeof previous_iface);
    s->wifi=-1;s->wifi_dbm=0;s->wifi_monitor=0;s->wifi_interface[0]=0;
    snprintf(base,sizeof base,"%s/class/net",sysfs_root());
    DIR *d=opendir(base);if(d){
        struct dirent *e;while((e=readdir(d))){
            char path[2048];snprintf(path,sizeof path,"%s/%s/wireless",base,e->d_name);
            if(access(path,F_OK)){snprintf(path,sizeof path,"%s/%s/phy80211",base,e->d_name);if(access(path,F_OK))continue;}
            snprintf(path,sizeof path,"%s/%s/type",base,e->d_name);
            if(read_number(path,0)==803){s->wifi_monitor=1;continue;}
            snprintf(path,sizeof path,"%s/%s/carrier",base,e->d_name);
            int carrier=read_number(path,-1);
            snprintf(path,sizeof path,"%s/%s/operstate",base,e->d_name);
            FILE *f=fopen(path,"r");char state[32];
            int linked=0;if(f){if(fgets(state,sizeof state,f))linked=!strncmp(state,"up",2);fclose(f);}
            if(carrier>=0)linked=carrier==1;
            if(s->wifi==1)continue;
            s->wifi=linked;
            if(linked){
                if(strlen(e->d_name)<sizeof s->wifi_interface)memcpy(s->wifi_interface,e->d_name,strlen(e->d_name)+1);
                FILE *wireless=fopen("/proc/net/wireless","r");
                if(wireless){char line[256],name[64];double quality,dbm;
                    while(fgets(line,sizeof line,wireless))
                        if(sscanf(line," %63[^:]: %*x %lf %lf",name,&quality,&dbm)==3&&!strcmp(name,e->d_name)&&dbm<0&&dbm>=-120){s->wifi_dbm=(int)dbm;break;}
                    fclose(wireless);
                }
            }
        }closedir(d);
    }
    if(s->wifi!=1||s->wifi_enabled==0||s->wifi_monitor||strcmp(previous_iface,s->wifi_interface)){
        s->wifi_connectivity=0;connectivity_due=0;ssid_due=0;s->wifi_ssid[0]=0;
        if(s->job.kind==10||s->job.kind==11)job_cancel(s);
    }else if(!s->wifi_dbm)s->wifi_dbm=previous_dbm;
    sample_ssid(s);
}
static const char *wifi_name(Shell *s){
    if(s->wifi!=1||s->wifi_enabled==0||s->wifi_monitor)return NULL;
    return *s->wifi_ssid?s->wifi_ssid:*s->wifi_ssid_fallback?s->wifi_ssid_fallback:NULL;
}
static void resource_text(char *mem,size_t m,char *disk,size_t d){
    memory_percent=disk_percent=-1;
    unsigned long total=0,available=0,v;char key[64],unit[32];
    FILE *f=fopen("/proc/meminfo","r");
    if(f){char line[256];while(fgets(line,sizeof line,f)){
        if(sscanf(line,"%63s %lu %31s",key,&v,unit)>=2){
            if(!strcmp(key,"MemTotal:"))total=v;
            else if(!strcmp(key,"MemAvailable:"))available=v;
        }
    }fclose(f);}
    if(total&&available<=total){snprintf(mem,m,_("%lu / %lu MiB"),(total-available)/1024,total/1024);memory_percent=(int)((total-available)*100.0/total);}
    else snprintf(mem,m,"%s",_("Unknown"));
    struct statvfs st;
    if(!statvfs(getenv("HOME")?getenv("HOME"):"/",&st)){
        double free_gib=(double)st.f_bavail*st.f_frsize/1073741824.0;
        snprintf(disk,d,_("%.1f GiB free"),free_gib);
        if(st.f_blocks)disk_percent=(int)((st.f_blocks-st.f_bavail)*100.0/st.f_blocks);
    }else snprintf(disk,d,"%s",_("Unknown"));
}
static void sample_resources(void){resource_text(memory_text,sizeof memory_text,storage_text,sizeof storage_text);}
static void target_enabled(Shell *s,KuRect r,int action,int arg,bool enabled){
    if(r.w<=0||r.h<=0||s->target_count>=TARGET_LIMIT)return;
    int i=s->target_count++;
    s->targets[i]=(Target){r,action,arg,(uint32_t)i+1,enabled};
    if(!enabled&&s->input.focus==(uint32_t)i+1)s->input.focus=0;
    if(!enabled&&s->input.capture==(uint32_t)i+1)ku_cancel(&s->input);
}
static void target(Shell *s,KuRect r,int action,int arg){target_enabled(s,r,action,arg,true);}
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
static void check_enabled(Shell *s,KuRect r,const char *name,int on,int action,int arg,bool enabled){
    ku_switch(&s->ui,r,name,(enabled?flags(s):KU_UNAVAILABLE)|(on?KU_SELECTED:0));
    target_enabled(s,r,action,arg,enabled);
}
static void check(Shell *s,KuRect r,const char *name,int on,int action,int arg){
    check_enabled(s,r,name,on,action,arg,true);
}
static void text(Shell *s,KuRect r,KuFont font,KuColor col,const char *name){
    ku_text(&s->ui,r,font,col,name,false);
}
static int hidden(Shell *s,const char *id){
    int a=app_find(s,id);return a>=0&&s->apps[a].slot>=0&&s->slots[s->apps[a].slot].state==2;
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
static void update_filter(Shell *s){
    if(filtered_epoch==s->catalog_epoch&&filtered_category==s->category&&!strcmp(filtered_query,s->query))return;
    filtered_count=0;for(int i=0;i<s->app_count;i++)if(matches(s,i))filtered[filtered_count++]=i;
    filtered_epoch=s->catalog_epoch;filtered_category=s->category;snprintf(filtered_query,sizeof filtered_query,"%s",s->query);
}
static void remember_icon(int app){
    for(int i=0;i<visible_count;i++)if(visible_apps[i]==app)return;
    if(visible_count<ICON_CACHE)visible_apps[visible_count++]=app;
}
static void draw_icon_bg(Shell *s,KuRect r,int app,KuColor background){
    remember_icon(app);
    Icon *icon=icon_get(s,s->apps[app].id);
    if(s->ui.clipped){KuRect q=ku_intersect(r,s->ui.clip);if(!q.w||!q.h)return;}
    int side=min(ICON_SIZE,min(r.w,r.h));if(side<=0)return;
    if(icon&&icon->found&&icon_image){
        for(int y=0;y<side;y++)for(int x=0;x<side;x++){
            unsigned pixel=icon->data[(y*ICON_SIZE/side)*ICON_SIZE+x*ICON_SIZE/side];
            unsigned n=pixel&15u,a=pixel>>4,bg=background==KU_SURFACE?14u:15u;
            if(s->theme==1){n=15-n;bg=background==KU_SURFACE?2u:0u;}
            else if(s->theme==2){n=n>=8?15:0;bg=15;}
            n=(n*a+bg*(15-a)+7)/15;
            XPutPixel(icon_image,x,y,gray[n]);
        }
        XPutImage(s->d,s->ui.drawable,s->ui.gc,icon_image,0,0,r.x+(r.w-side)/2,r.y+(r.h-side)/2,(unsigned)side,(unsigned)side);
    }else {side=min(40,side);ku_icon(&s->ui,(KuRect){r.x+(r.w-side)/2,r.y+(r.h-side)/2,side,side},KU_GRID,KU_INK);}
}
static void draw_icon(Shell *s,KuRect r,int app){draw_icon_bg(s,r,app,KU_PAPER);}
/* The cache stores 48x48 grayscale/alpha pixels, shared with application
 * icons. No theme loader or SVG library is linked into the shell. */
/* Four-bit coverage composited into the existing Xft target. No additional pixmap. */
static bool themed_render(Shell *s,KuRect r,const char *name,KuColor ink){
    Icon *icon=icon_get(s,name);
    if(!icon){
        int seen=0;for(int i=0;i<ui_wanted_count;i++)if(!strcmp(ui_wanted[i],name))seen=1;
        if(!seen&&ui_wanted_count<32)ui_wanted[ui_wanted_count++]=name;
        return false;
    }
    int side=min(ICON_SIZE,min(r.w,r.h));
    if(side<=0||!icon->found||!icon->data||!s->ui.draw)return false;
    Picture picture=XftDrawPicture(s->ui.draw);if(!picture)return false;
    int ox=r.x+(r.w-side)/2,oy=r.y+(r.h-side)/2;
    XRectangle spans[ICON_SIZE*ICON_SIZE];XRenderColor fg=s->ui.colors[ink].color;
    for(unsigned level=1;level<=15;level++){
        int n=0;
        for(int y=0;y<side;y++)for(int x=0;x<side;){
            unsigned a=icon->data[(y*ICON_SIZE/side)*ICON_SIZE+x*ICON_SIZE/side]>>4;
            if(a!=level){x++;continue;}
            int start=x++;
            while(x<side&&(icon->data[(y*ICON_SIZE/side)*ICON_SIZE+x*ICON_SIZE/side]>>4)==level)x++;
            spans[n++]=(XRectangle){(short)(ox+start),(short)(oy+y),(unsigned short)(x-start),1};
        }
        if(n){
            XRenderColor c={(unsigned short)((unsigned)fg.red*level/15u),(unsigned short)((unsigned)fg.green*level/15u),(unsigned short)((unsigned)fg.blue*level/15u),(unsigned short)(level*4369u)};
            XRenderFillRectangles(s->d,PictOpOver,picture,&c,spans,n);
        }
    }
    return true;
}
static void themed_icon(Shell *s,KuRect r,const char *name,KuIcon fallback,KuColor bg,KuColor ink){
    (void)bg;(void)fallback;
    /* Never flash a legacy drawing while the real symbolic asset is loading. */
    (void)themed_render(s,r,name,ink);
}
static bool themed_control(void *ctx,KuRect r,KuIcon icon,KuColor ink){
    static const char *const names[]={
        [KU_HOME]="@go-home",[KU_GRID]="@view-app-grid",[KU_WINDOWS]="@preferences-system-windows",
        [KU_SETTINGS]="@preferences-system",[KU_WIFI]="@network-wireless",[KU_BATTERY]="@battery",
        [KU_SUN]="@kaarne-frontlight-on",[KU_KEYBOARD]="@input-keyboard",[KU_REFRESH]="@view-refresh",
        [KU_POWER]="@system-shutdown",[KU_FOLDER]="@folder",[KU_TERMINAL]="@utilities-terminal",
        [KU_CLOSE]="@window-close",[KU_CHECK]="@emblem-ok",[KU_PLUS]="@list-add",[KU_MINUS]="@list-remove",
        [KU_SEARCH]="@system-search",[KU_MOON]="@kaarne-frontlight-off",[KU_LOCK]="@system-lock-screen",
        [KU_WIFI_OFF]="@network-wireless-offline"
    };
    if((unsigned)icon>=sizeof names/sizeof names[0]||!names[icon])return false;
    (void)themed_render(ctx,r,names[icon],ink);
    return true; /* Mapped symbols belong exclusively to the icon pack. */
}
/* Prefer the live EWMH icon. Bound the property read, validate every
 * record and reuse the existing 48px XImage; no new resident icon cache. */
static bool live_window_icon(Shell *s,Window win,KuRect r,KuColor bg){
    if(!icon_image)return false;
    unsigned long count=0;unsigned long *data=(unsigned long *)property(s,win,window_icon_atom,XA_CARDINAL,16386,&count);
    if(!data)return false;
    int side=min(ICON_SIZE,min(r.w,r.h)),best_score=INT_MAX;
    unsigned long bw=0,bh=0,*best=NULL;
    if(side>0)for(unsigned long i=0;i+2<=count;){
        unsigned long w=data[i++],h=data[i++];
        if(!w||!h||w>128||h>128||w*h>count-i)break;
        int extent=(int)max((int)w,(int)h);
        int score=abs(extent-side)*2+(extent<side?1:0);
        if(score<best_score){best_score=score;best=data+i;bw=w;bh=h;}
        i+=w*h;
    }
    if(best){
        int w=max(1,side*(int)bw/max((int)bw,(int)bh)),h=max(1,side*(int)bh/max((int)bw,(int)bh));
        unsigned back=(unsigned)s->ui.colors[bg].color.red/4369u;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            unsigned long p=best[(unsigned long)y*bh/(unsigned long)h*bw+(unsigned long)x*bw/(unsigned long)w];
            unsigned a=(unsigned)(p>>24)&255u,red=(unsigned)(p>>16)&255u,g=(unsigned)(p>>8)&255u,b=(unsigned)p&255u;
            unsigned v=(77u*red+150u*g+29u*b+128u)>>12;
            if(s->theme==1)v=15-v;else if(s->theme==2)v=v>=8?15:0;
            XPutPixel(icon_image,x,y,gray[(v*a+back*(255u-a)+127u)/255u]);
        }
        XPutImage(s->d,s->ui.drawable,s->ui.gc,icon_image,0,0,r.x+(r.w-w)/2,r.y+(r.h-h)/2,(unsigned)w,(unsigned)h);
    }
    bool found=best!=NULL;XFree(data);return found;
}
static int window_app(Shell *s,const char *name){
    if(!name||!*name)return -1;
    size_t len=strlen(name);
    for(int i=0;i<s->app_count;i++){
        const char *id=s->apps[i].id;size_t n=strlen(id);
        if((n==len+8&&!strncasecmp(id,name,len)&&!strcmp(id+len,".desktop"))||
           !strcasecmp(s->apps[i].name,name))return i;
    }
    return -1;
}
static void window_icon(Shell *s,Window win,KuRect r,const char *name,KuColor bg,bool dock){
    if(live_window_icon(s,win,r,bg))return;
    int app=window_app(s,name);
    if(app>=0){
        if(dock){
            bool seen=false;for(int i=0;i<tab_icon_count;i++)if(tab_icon_apps[i]==app)seen=true;
            if(!seen&&tab_icon_count<ICON_CACHE)tab_icon_apps[tab_icon_count++]=app;
        }
        draw_icon_bg(s,r,app,bg);
    }else themed_icon(s,r,"@preferences-system-windows",KU_WINDOWS,bg,KU_INK);
}
static void tile(Shell *s,KuRect r,int app,int action,int arg,int selected){
    unsigned f=flags(s);
    if(selected||f)ku_surface(&s->ui,r,16,selected?KU_SURFACE:KU_PAPER,KU_INK,f?3:2);
    if(app>=0){
        int area=r.h-((s->show_labels||s->view==APPS)?36:4),side=min(64,min(r.w-8,area-4));
        if(side>=24){KuRect icon={r.x+(r.w-side)/2,r.y+(area-side)/2,side,side};
            ku_surface(&s->ui,icon,16,KU_SURFACE,KU_SURFACE,0);
            draw_icon_bg(s,(KuRect){icon.x+6,icon.y+6,side-12,side-12},app,KU_SURFACE);}
        if(s->show_labels||s->view==APPS)ku_text(&s->ui,(KuRect){r.x+4,r.y+r.h-34,r.w-8,32},KU_SECONDARY,KU_INK,s->apps[app].name,true);
    }else ku_icon(&s->ui,(KuRect){r.x+(r.w-32)/2,r.y+(r.h-32)/2,32,32},KU_PLUS,KU_MUTED);
    target(s,r,action,arg);
}
static int cols(Shell *s){return max(1,min(s->columns,(s->w-48)/96));}
static void folder_tile(Shell *s,KuRect r,int folder,int action,int arg,int selected){
    unsigned f=flags(s);
    if(selected||f)ku_surface(&s->ui,r,16,selected?KU_SURFACE:KU_PAPER,KU_INK,f?3:2);
    int area=r.h-(s->show_labels?36:4),side=min(48,min(r.w-8,area));
    if(side>0)ku_icon(&s->ui,(KuRect){r.x+(r.w-side)/2,r.y+(area-side)/2,side,side},KU_FOLDER,KU_INK);
    if(s->show_labels)ku_text(&s->ui,(KuRect){r.x+4,r.y+r.h-34,r.w-8,32},KU_SECONDARY,KU_INK,s->folder_names[folder-1],true);
    target(s,r,action,arg);
}
static int rows(Shell *s,int available){return max(1,min(s->rows,(available+8)/72));}
/* One grid for applications, folders and 2x1 widgets. Keep identical
 * logical capacity in HOME and EDIT; the editor has its own action footer.
 * Reserve the smallest possible number of cells, never a separate strip. */
typedef struct {int columns,rows,cells,widgets,apps,owner[30];} HomeGrid;
static HomeGrid home_grid(Shell *s){
    HomeGrid g={.columns=cols(s),.rows=rows(s,s->body_h-164)};
    g.cells=g.columns*g.rows;
    for(int i=0;i<g.cells;i++)g.owner[i]=-1;
    int requested=0;for(int i=0;i<6;i++)if(s->widget_mask&(1<<i))requested++;
    int capacity=min(g.rows*(g.columns/2),(g.cells-1)/2);
    g.widgets=min(requested,capacity);g.apps=g.cells-2*g.widgets;
    int remaining=g.widgets;
    for(int row=g.rows-1;row>=0&&remaining;row--)
        for(int col=g.columns-2;col>=0&&remaining;col-=2){
            int cell=row*g.columns+col;g.owner[cell]=-3;g.owner[cell+1]=-2;remaining--;
        }
    int widget=0;
    for(int i=0;i<g.cells;i++)if(g.owner[i]==-3){
        while(widget<6&&!(s->widget_mask&(1<<widget)))widget++;
        g.owner[i]=widget++;
    }
    return g;
}
static int page_size(Shell *s){return home_grid(s).apps;}
static int page_count(Shell *s){return max(1,(s->slot_count+page_size(s)-1)/page_size(s));}
static void pagination(Shell *s,int y,int p,int count){
    body_page_max=max(0,count-1);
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
/* Home contains user shortcuts and opt-in resource widgets, not a second shutter. */
static void resource_tile(Shell *s,KuRect r,const char *label,const char *value,int percent,bool interactive){
    ku_surface(&s->ui,r,16,KU_PAPER,interactive&&flags(s)?KU_INK:KU_CONTROL,interactive&&flags(s)?3:2);
    int progress=percent>=0&&r.h>=88?14:0;
    int h=(r.h-12-progress)/2;
    text(s,(KuRect){r.x+12,r.y+4,r.w-24,h},KU_SECONDARY,KU_MUTED,label);
    text(s,(KuRect){r.x+12,r.y+4+h,r.w-24,h},KU_BODY,KU_INK,value);
    if(progress)ku_progress(&s->ui,(KuRect){r.x+12,r.y+r.h-17,r.w-24,8},percent,100);
    if(interactive)target(s,r,GO,STATUS);
}
static void home(Shell *s,int edit){
    clock_widget=(KuRect){0};
    HomeGrid g=home_grid(s);int pages=page_count(s),gap=8;
    int py=s->body_h-(edit?140:68);
    int bottom=edit||pages>1?py-8:s->body_h-12;
    int w=(s->w-48-(g.columns-1)*gap)/g.columns;
    int h=max(64,(bottom-12-(g.rows-1)*gap)/g.rows);
    s->page=clamp(s->page,0,pages-1);
    char battery[32],frontlight[32],clock[32],windows_count[32];
    time_t now=time(NULL);struct tm tm;localtime_r(&now,&tm);strftime(clock,sizeof clock,"%H:%M",&tm);
    battery_label(s->battery_state,battery);
    snprintf(frontlight,sizeof frontlight,s->light>=0?"%d%%":"—",s->light);
    if(s->widget_mask&32)read_windows(s);
    snprintf(windows_count,sizeof windows_count,"%d",s->window_count);
    const char *names[]={_("Memory"),_("Storage"),_("Battery"),_("Clock"),_("Frontlight"),_("Open windows")};
    const char *data[]={memory_text,storage_text,battery,clock,frontlight,windows_count};
    int percents[]={memory_percent,disk_percent,s->battery,-1,s->light,-1};
    int index=0;
    for(int i=0;i<g.cells;i++){
        KuRect r={24+(i%g.columns)*(w+gap),12+(i/g.columns)*(h+gap),w,h};
        int widget=g.owner[i];
        if(widget==-2)continue;
        if(widget>=0){
            r.w=2*w+gap;
            resource_tile(s,r,names[widget],data[widget],percents[widget],!edit);
            if(!edit&&widget==3)clock_widget=r;
            if(!edit&&widget==5&&s->target_count>0)s->targets[s->target_count-1].arg=WINDOWS;
            continue;
        }
        int slot=s->page*g.apps+index++;if(slot>=SLOT_LIMIT)continue;
        Slot empty={0};Slot *p=slot<s->slot_count?&s->slots[slot]:&empty;
        int a=p->id&&!p->state?app_find(s,p->id):-1;
        if(p->state==4&&p->folder>0&&p->folder<=FOLDER_LIMIT&&s->folder_names[p->folder-1]){
            folder_tile(s,r,p->folder,edit?EDIT_PICK:FOLDER_OPEN,edit?slot:p->folder,edit&&s->edit_slot==slot);continue;
        }
        if((a<0&&!edit)||(edit&&p->state!=0))continue;
        tile(s,r,a,edit?EDIT_PICK:APP,edit?slot:a,edit&&s->edit_slot==slot);
    }
    if(pages>1)pagination(s,py,s->page,pages);
    if(edit){
        int w2=(s->w-64)/3;
        button(s,(KuRect){24,py+72,w2,64},_("Remove"),KU_SECONDARY_BUTTON,EDIT_REMOVE,0);
        button(s,(KuRect){32+w2,py+72,w2,64},_("Cancel"),KU_SECONDARY_BUTTON,EDIT_CANCEL,0);
        button(s,(KuRect){40+2*w2,py+72,s->w-64-2*w2,64},_("Done"),KU_PRIMARY,EDIT_DONE,0);
    }
}
static void keyboard_message(Shell *s,long request){
    XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=s->root;
    e.xclient.message_type=keyboard_request;e.xclient.format=32;
    e.xclient.data.l[0]=request;e.xclient.data.l[1]=s->win;
    XSendEvent(s->d,s->root,False,SubstructureNotifyMask,&e);XFlush(s->d);
}
static void edit_keyboard(Shell *s,int show){
    if(show||keyboard)keyboard_message(s,show?2:3);
    keyboard=show;s->dirty=1;
}
static void applications(Shell *s){
    int picking=s->view==FOLDER_PICK;
    heading(s,picking?_("Add application"):(s->category>0?category_name(s->category):_("Applications")),picking||history_count>0);
    KuRect search={24,88,s->w-48-72,64};
    ku_edit_field(&s->ui,search,s->query,s->edit.cursor,flags(s)|(keyboard?KU_FOCUSED:0));
    if(!*s->query&&!keyboard)text(s,(KuRect){search.x+16,search.y,search.w-32,search.h},KU_BODY,KU_MUTED,_("Search applications"));
    target(s,search,QUERY,0);
    icon_button(s,(KuRect){s->w-88,88,64,64},keyboard?KU_CLOSE:KU_KEYBOARD,keyboard?KEY_DONE:QUERY,0);
    int y=160;
    if(!keyboard&&!picking){
        int w=(s->w-64)/3;
        const char *names[]={_("Grid"),_("List"),_("Categories")};
        for(int i=0;i<3;i++){
            KuRect r={24+i*(w+8),160,w,64};
            ku_segment(&s->ui,r,names[i],flags(s)|((i==s->list)?KU_SELECTED:0));
            target(s,r,i==2?GO:MODE,i==2?CATEGORIES:i);
        }y=240;
    }
    int bottom=s->body_h;
    int available=bottom-y-76,list=s->list||keyboard||picking;
    if(keyboard&&available<72)return;
    int columns=cols(s),per=list?max(1,available/80):columns*max(1,available/112);
    update_filter(s);int count=filtered_count;
    int pages=max(1,(count+per-1)/per);s->app_page=clamp(s->app_page,0,pages-1);
    int start=s->app_page*per,shown=0;
    for(int index=start;index<count&&shown<per;index++){
        int i=filtered[index];
        if(list){
            KuRect r={24,y+shown*80,s->w-48,72};
            draw_icon(s,(KuRect){r.x,r.y,64,r.h},i);
            unsigned f=flags(s);
            if(f)ku_surface(&s->ui,(KuRect){r.x+64,r.y,r.w-136,r.h},8,KU_PAPER,KU_INK,3);
            text(s,(KuRect){r.x+72,r.y+4,r.w-152,32},KU_BODY,KU_INK,s->apps[i].name);
            text(s,(KuRect){r.x+72,r.y+36,r.w-152,32},KU_SECONDARY,KU_MUTED,s->apps[i].detail);
            target(s,(KuRect){r.x,r.y,r.w-72,r.h},picking?FOLDER_ADD:APP,i);
            icon_button(s,(KuRect){r.x+r.w-64,r.y+4,64,64},picking?KU_PLUS:KU_SETTINGS,picking?FOLDER_ADD:APP_MENU,i);
        }else{
            int tw=(s->w-48-(columns-1)*8)/columns;
            tile(s,(KuRect){24+(shown%columns)*(tw+8),y+(shown/columns)*112,tw,104},i,APP,i,0);
        }shown++;
    }
    if(!count){
        ku_icon(&s->ui,(KuRect){(s->w-40)/2,y+4,40,40},KU_SEARCH,KU_MUTED);
        ku_text(&s->ui,(KuRect){24,y+48,s->w-48,56},KU_BODY,KU_INK,s->job.kind==1?_("Loading applications…"):_("No matching applications"),true);
        if(*s->query&&bottom-y>=192)button(s,(KuRect){(s->w-240)/2,y+112,240,64},_("Clear search"),KU_SECONDARY_BUTTON,QUERY,-1);
    }
    pagination(s,bottom-68,s->app_page,pages);
}
static void windows(Shell *s){
    heading(s,_("Open windows"),0);read_windows(s);
    int per=max(1,(s->body_h-164)/88),pages=max(1,(s->window_count+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);Window current=last_active?last_active:active_window(s);
    for(int i=0;i<per&&s->app_page*per+i<s->window_count;i++){
        int index=s->app_page*per+i;Window win=s->windows[index];
        char title[512],app[128];title_for(s,win,title,sizeof title,app,sizeof app);
        KuRect r={24,88+i*88,s->w-48-80,80};
        unsigned f=flags(s);KuColor bg=win==current?KU_SURFACE:KU_PAPER;
        ku_surface(&s->ui,r,8,bg,KU_INK,f?3:0);
        window_icon(s,win,(KuRect){r.x+12,r.y+24,32,32},app,bg,false);
        text(s,(KuRect){r.x+56,r.y+4,r.w-72,36},KU_BODY,KU_INK,app);
        text(s,(KuRect){r.x+56,r.y+40,r.w-72,36},KU_SECONDARY,KU_MUTED,title);
        target(s,r,WINDOW,(int)(uint32_t)win);
        icon_button(s,(KuRect){s->w-88,r.y+8,64,64},KU_CLOSE,CLOSE_WINDOW,(int)(uint32_t)win);
    }
    if(!s->window_count)ku_text(&s->ui,(KuRect){24,96,s->w-48,96},KU_BODY,KU_MUTED,_("No open windows"),true);
    pagination(s,s->body_h-68,s->app_page,pages);
}
static int can_sleep(void){
    if(!custom_platform&&access("/usr/bin/systemctl",X_OK)!=0&&access("/bin/systemctl",X_OK)!=0)return 0;
    char path[768];snprintf(path,sizeof path,"%s/power/state",sysfs_root());
    FILE *f=fopen(path,"r");if(!f)return 0;
    char mode[32];int found=0;
    while(fscanf(f,"%31s",mode)==1)if(!strcmp(mode,"mem")||!strcmp(mode,"freeze")){found=1;break;}
    fclose(f);return found;
}
/* The kernel advertises supported modes. Only expose an explicit selection
 * if an adapter can request it atomically with suspend. Never rewrite global
 * mem_sleep or sleep.conf from an unprivileged session. */
static unsigned sleep_modes(void){
    const char *cap=getenv("KAARNE_SLEEP_MODE_CONTROL");
    if(!custom_platform||!cap||strcmp(cap,"1")||!can_sleep())return 0;
    char path[768],word[32];unsigned mask=0;
    snprintf(path,sizeof path,"%s/power/state",sysfs_root());
    FILE *f=fopen(path,"r");if(!f)return 0;
    bool mem=false;while(fscanf(f,"%31s",word)==1)if(!strcmp(word,"mem"))mem=true;
    fclose(f);if(!mem)return 0;
    snprintf(path,sizeof path,"%s/power/mem_sleep",sysfs_root());
    f=fopen(path,"r");if(!f)return 0;
    while(fscanf(f,"%31s",word)==1){
        char *mode=word;if(*mode=='[')mode++;
        size_t n=strlen(mode);if(n&&mode[n-1]==']')mode[n-1]=0;
        if(!strcmp(mode,"s2idle"))mask|=2u;
        else if(!strcmp(mode,"deep"))mask|=4u;
    }
    fclose(f);return mask;
}
static const char *sleep_mode_label(int mode){
    return mode==1?_("Light sleep (s2idle)"):mode==2?_("Deep sleep"):_("System default");
}
static bool idle_light_available(void){
    const char *cap=getenv("KAARNE_IDLE_LIGHT_CONTROL");
    return custom_platform&&cap&&!strcmp(cap,"1");
}
static bool idle_off_available(void){
    const char *cap=getenv("KAARNE_IDLE_POWEROFF_CONTROL");
    return custom_platform&&cap&&!strcmp(cap,"1");
}
static bool idle_order(int dim,int blank,int sleep,int off){
    int times[]={dim,blank,sleep,off},previous=0;
    for(int i=0;i<4;i++)if(times[i]){
        if(times[i]<=previous)return false;
        previous=times[i];
    }
    return true;
}
static void idle_configure(Shell *s){
    int sleep=can_sleep()?s->idle_minutes:0;
    int off=idle_off_available()?s->idle_off_minutes:0;
    int blank=s->idle_blank_minutes;
    int dim=idle_light_available()?s->idle_dim_minutes:0;
    /* A manually edited invalid configuration must never cause early shutdown. */
    if(off&&(!idle_order(dim,blank,sleep,off)))off=0;
    if(blank&&sleep&&blank>=sleep)blank=0;
    if(dim&&((blank&&dim>=blank)||(sleep&&dim>=sleep)||(off&&dim>=off)))dim=0;
    ka_idle_configure(s->d,s->idle_counter,&s->idle_sleep,ka_idle_minutes_ms(sleep));
    ka_idle_configure(s->d,s->idle_counter,&s->idle_dim,ka_idle_minutes_ms(dim));
    ka_idle_configure(s->d,s->idle_counter,&s->idle_blank,ka_idle_minutes_ms(blank));
    ka_idle_configure(s->d,s->idle_counter,&s->idle_off,ka_idle_minutes_ms(off));
    if(s->idle_dim_active&&!s->blank.window)s->idle_restore_pending=true;
}
static void idle_blank_close(Shell *s){
    if(!s->blank.window)return;
    ka_blank_close(s->d,&s->blank);
    if(s->idle_dim_active)s->idle_restore_pending=true;
    s->dirty=1;s->damage=(KuRect){0};
}
/* Session lifecycle requests are sent over the existing X connection.
 * The renderer waits for the DE's paint acknowledgement, not for a guessed delay.
 * This cover is visual only; XSecureLock owns authentication when enabled. */
static void close_sleep_cover(Shell *s){
    if(sleep_cover){XDestroyWindow(s->d,sleep_cover);sleep_cover=None;}
    s->dirty=1;s->damage=(KuRect){0};
}
static bool show_sleep_cover(Shell *s){
    if(sleep_cover)return true;
    Pixmap bg=kv_screen_backdrop(s->d,s->root);
    XSetWindowAttributes a={0};a.override_redirect=True;a.background_pixel=WhitePixel(s->d,DefaultScreen(s->d));
    a.event_mask=ExposureMask;
    sleep_cover=XCreateWindow(s->d,s->root,0,0,(unsigned)max(1,root_w),(unsigned)max(1,root_h),0,CopyFromParent,InputOutput,CopyFromParent,
                              CWOverrideRedirect|CWBackPixel|CWEventMask,&a);
    if(!sleep_cover){if(bg)XFreePixmap(s->d,bg);return false;}
    XStoreName(s->d,sleep_cover,"Kaarne Sleep");
    if(bg){XSetWindowBackgroundPixmap(s->d,sleep_cover,bg);XFreePixmap(s->d,bg);}
    XMapRaised(s->d,sleep_cover);XClearWindow(s->d,sleep_cover);
    kv_sleep_symbol(s->d,sleep_cover);XSync(s->d,False);return true;
}
static bool valid_power_key_action(const char *a){
    return !strcmp(a,"lock")||!strcmp(a,"light")||!strcmp(a,"sleep")||!strcmp(a,"poweroff")||!strcmp(a,"none")||!strcmp(a,"touch-toggle");
}
static int read_power_key(Shell *s, bool *configured){
    if(configured)*configured=false;
    strcpy(power_key_single,"lock");strcpy(power_key_double,"light");
    char path[sizeof s->config];size_t n=strlen(s->config);
    if(n<strlen("/desktop.conf")||n>=sizeof path)return 350;
    memcpy(path,s->config,n+1);
    char *slash=strrchr(path,'/');if(!slash)return 350;
    if((size_t)(slash-path)+sizeof "/power-button.conf">sizeof path)return 350;
    strcpy(slash,"/power-button.conf");
    FILE *f=fopen(path,"r");if(!f)return 350;
    char a[16],b[16],extra[2];int ms;
    int got=fscanf(f,"%15s %15s %d %1s",a,b,&ms,extra);fclose(f);
    if(got==3&&valid_power_key_action(a)&&valid_power_key_action(b)&&ms>=200&&ms<=750){
        strcpy(power_key_single,a);strcpy(power_key_double,b);if(configured)*configured=true;return ms;
    }
    return 350;
}
static char power_key_pending[16];
static void queue_power_key(Shell *s,long count){
    unsigned long now=monotonic_ms();
    /* A tap wakes a visual blank; never perform an additional action on it. */
    if(s->blank.window){idle_blank_close(s);power_key_deadline=0;return;}
    if(session_suspending)return;
    if(count==2||(power_key_deadline&&(long)(power_key_deadline-now)>=0)){
        if(!power_key_deadline)read_power_key(s,NULL);
        power_key_deadline=0;strcpy(power_key_pending,power_key_double);
    }else{
        int delay=read_power_key(s,NULL);
        power_key_deadline=now+(unsigned long)delay;
    }
}
static void lifecycle(Shell *s,const XClientMessageEvent *e){
    Window reply=(Window)e->data.l[1];
    long op=e->data.l[0];bool ok=true;
    if(op==1){idle_blank_close(s);}
    else if(op==2||op==3){
        if(s->quick)quick_close(s,false);
        slider_cancel(s);session_suspending=true;light_job_cancel(s);touch_pending=false;ka_buttons_cancel(&physical_keys);power_key_deadline=0;power_key_pending[0]=0;idle_blank_close(s);
        s->idle_sleep.pending=s->idle_dim.pending=s->idle_blank.pending=s->idle_off.pending=false;
        if(op==3)ok=show_sleep_cover(s);
    }else if(op==4){
        close_sleep_cover(s);session_suspending=false;idle_configure(s);
    }else if(op==5&&(e->data.l[2]==1||e->data.l[2]==2)&&getenv("KAARNE_POWER_KEY_CONTROL")){
        queue_power_key(s,e->data.l[2]);
    }else ok=false;
    XSync(s->d,False);
    if(reply){
        XEvent response={0};response.xclient.type=ClientMessage;
        response.xclient.window=reply;response.xclient.message_type=lifecycle_atom;response.xclient.format=32;
        response.xclient.data.l[0]=ok?1:0;response.xclient.data.l[1]=op;
        XSendEvent(s->d,reply,False,NoEventMask,&response);XFlush(s->d);
    }
}
static void idle_set_minutes(Shell *s,int action,int value){
    if(value<0||value>999)return;
    int dim=s->idle_dim_minutes,blank=s->idle_blank_minutes,sleep=s->idle_minutes,off=s->idle_off_minutes;
    if(action==IDLE_DIM_MINUTES)dim=value;
    else if(action==IDLE_BLANK_MINUTES)blank=value;
    else if(action==IDLE_OFF_MINUTES)off=value;
    else sleep=value;
    if(value&&!idle_order(idle_light_available()?dim:0,blank,can_sleep()?sleep:0,idle_off_available()?off:0)){
        snprintf(s->message,sizeof s->message,"%s",_("Enabled inactivity stages must have increasing times"));
        return;
    }
    s->idle_dim_minutes=dim;s->idle_blank_minutes=blank;s->idle_minutes=sleep;s->idle_off_minutes=off;
    config_save(s);idle_configure(s);
}
static void idle_init(Shell *s){
    if(getenv("KAARNE_EXTERNAL_IDLE"))return;
    if(idle_light_available()){s->idle_dim_active=true;s->idle_restore_pending=true;}
    int error,major,minor,count;
    if(!XSyncQueryExtension(s->d,&s->idle_event_base,&error)||!XSyncInitialize(s->d,&major,&minor))return;
    XSyncSystemCounter *c=XSyncListSystemCounters(s->d,&count);
    for(int i=0;c&&i<count;i++)if(!strcmp(c[i].name,"IDLETIME")){s->idle_counter=c[i].counter;break;}
    if(c)XSyncFreeSystemCounterList(c);
    idle_configure(s);
}
static int idle_event(Shell *s,XEvent *e){
    if(!s->idle_counter||e->type!=s->idle_event_base+XSyncAlarmNotify)return 0;
    XSyncAlarmNotifyEvent *a=(XSyncAlarmNotifyEvent *)e;
    int dim=ka_idle_event(s->d,s->idle_counter,&s->idle_dim,a);
    int blank=ka_idle_event(s->d,s->idle_counter,&s->idle_blank,a);
    if((dim==KA_IDLE_RESET||blank==KA_IDLE_RESET)&&s->idle_dim_active&&!s->blank.window)
        s->idle_restore_pending=true;
    ka_idle_event(s->d,s->idle_counter,&s->idle_sleep,a);
    ka_idle_event(s->d,s->idle_counter,&s->idle_off,a);
    return 1;
}
static bool has_program(const char *name){
    char p[256];const char *dirs[]={"/usr/bin","/usr/sbin","/bin","/sbin"};
    for(unsigned i=0;i<sizeof dirs/sizeof dirs[0];i++){
        snprintf(p,sizeof p,"%s/%s",dirs[i],name);if(access(p,X_OK)==0)return true;
    }
    return false;
}
static bool provider_supports(const char *op){
    if(!custom_platform)return false;
    const char *ops=getenv("KAARNE_PLATFORM_OPERATIONS");
    if(!ops)return true; /* Legacy providers use the session capability flags. */
    size_t length=strlen(op);
    for(const char *p=ops;*p;){
        p+=strspn(p," ");
        size_t n=strcspn(p," ");
        if(n==length&&!strncmp(p,op,n))return true;
        p+=n;
    }
    return false;
}
static bool native_settings_available(void){return access("/usr/libexec/kaarne/settings-backend",X_OK)==0;}
static bool has_governors(void){
    glob_t g={0};int rc=glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_available_governors",0,NULL,&g);
    bool found=rc==0&&g.gl_pathc>0;globfree(&g);return found;
}
static bool capability(const char *name){const char *v=getenv(name);return v&&*v;}
static bool enabled_capability(const char *name){const char *v=getenv(name);return v&&!strcmp(v,"1");}
static bool system_capability(const char *name){return native_settings_available()&&custom_platform&&enabled_capability("KAARNE_SYSTEM_SETTINGS_CONTROL")&&enabled_capability(name);}
static bool governor_available(void){
    if(!native_settings_available()||!has_governors())return false;
    if(enabled_capability("KAARNE_SYSTEM_SETTINGS_CONTROL")&&provider_supports("governor"))return true;
    glob_t g={0};bool ok=glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_governor",0,NULL,&g)==0&&g.gl_pathc;
    for(size_t i=0;ok&&i<g.gl_pathc;i++)if(access(g.gl_pathv[i],W_OK)!=0)ok=false;
    globfree(&g);return ok;
}
static void settings_row(Shell *s,KuRect r,const char *name,const char *tag,KuIcon fallback,int a,int arg){
    if(flags(s))ku_surface(&s->ui,r,8,KU_PAPER,KU_INK,3);
    themed_icon(s,(KuRect){r.x+12,r.y+(r.h-32)/2,32,32},tag,fallback,KU_PAPER,KU_INK);
    text(s,(KuRect){r.x+60,r.y,r.w-112,r.h},KU_BODY,KU_INK,name);
    ku_icon(&s->ui,(KuRect){r.x+r.w-40,r.y+(r.h-24)/2,24,24},KU_RIGHT,KU_MUTED);
    target(s,r,a,arg);
}
static void provider_section(Shell *,KsPage *);
static int provider_children(Shell *,const char *,int *);
static void provider_row(Shell *,KuRect,int);
static int about_banner(Shell *s,int y,int w){
    int h=min(160,min(w*KA_BANNER_H/KA_BANNER_W,max(0,s->body_h-y-264)));
    if(h<48)return y;
    int bw=h*KA_BANNER_W/KA_BANNER_H,x=24+(w-bw)/2;
    if(!s->app_page){
        if(s->banner){
            int screen=DefaultScreen(s->d);
            XImage *im=XCreateImage(s->d,DefaultVisual(s->d,screen),(unsigned)DefaultDepth(s->d,screen),ZPixmap,0,NULL,(unsigned)bw,(unsigned)h,32,0);
            if(im){
                im->data=calloc((size_t)im->bytes_per_line,(size_t)h);
                if(im->data){
                    for(int yy=0;yy<h;yy++)for(int xx=0;xx<bw;xx++){
                        unsigned value=s->banner[(yy*KA_BANNER_H/h)*KA_BANNER_W+xx*KA_BANNER_W/bw];
                        if(s->theme==1)value=15-value;else if(s->theme==2)value=value>=8?15:0;
                        XPutPixel(im,xx,yy,gray[value]);
                    }
                    XPutImage(s->d,s->ui.drawable,s->ui.gc,im,0,0,x,y,(unsigned)bw,(unsigned)h);
                }
                XDestroyImage(im);
            }
        }else if(s->banner_failed)ku_text(&s->ui,(KuRect){x,y,bw,h},KU_TITLE,KU_INK,"Kaarne UI",true);
    }
    return y+h+8;
}
#include "settings-view.h"
static bool page_available(Shell *s,const KsPage *p){
    if(!native_settings_available())return false;
    const char *slot=p->slot;
    if(!strcmp(slot,"buttons"))return physical_enabled;
    if(!strcmp(slot,"powerkey"))return !physical_enabled&&enabled_capability("KAARNE_POWER_KEY_CONTROL");
    if(!strcmp(slot,"cpu"))return governor_available();
    if(!strcmp(slot,"clock"))return has_program("timedatectl");
    if(!strcmp(slot,"identity"))return has_program("hostnamectl");
    if(!strcmp(slot,"storage"))return capability("KAARNE_STORAGE_COMMAND")||has_program("lsblk");
    if(!strcmp(slot,"actions"))return enabled_capability("KAARNE_SETTINGS_ACTIONS");
    if(!strcmp(slot,"wifi")||!strcmp(slot,"profiles"))return s->wifi>=0||s->wifi_enabled>0;
    if(!strcmp(slot,"dpi"))return has_program("xrdb");
    if(!strcmp(slot,"poweroff")){const char *v=getenv("KAARNE_POWEROFF_IMAGE");return !v||strcmp(v,"0");}
    return true;
}
static void provider_row(Shell *s,KuRect r,int index){
    KsPage *p=s->extensions->pages[index];
    settings_row(s,r,p->label,p->icon_tag,KU_SETTINGS,EXT_OPEN,index);
}
static int provider_children(Shell *s,const char *parent,int *ids){
    int n=0;if(s->extensions)for(int i=0;i<s->extensions->count;i++){
        KsPage *p=s->extensions->pages[i];
        if(!strcmp(p->parent,parent)&&page_available(s,p))ids[n++]=i;
    }return n;
}
/* Native controls occupy page zero; generated links use remaining space or
 * dedicated subsequent pages. All rows and pagination share shell metrics. */
static void provider_links(Shell *s,const char *parent,int y){
    int ids[KS_PAGES],n=provider_children(s,parent,ids);
    if(!n){s->app_page=0;return;}
    int first=max(0,(s->body_h-y-76)/72);
    int full=max(1,(s->body_h-88-76)/72);
    int pages=1+(max(0,n-first)+full-1)/full;
    if(n<=max(0,(s->body_h-y)/72)){first=n;pages=1;}
    s->app_page=clamp(s->app_page,0,pages-1);
    int start=s->app_page?first+(s->app_page-1)*full:0;
    int count=s->app_page?full:first;
    if(s->app_page)y=88;
    for(int i=start;i<n&&i<start+count;i++,y+=72)provider_row(s,(KuRect){24,y,s->w-48,64},ids[i]);
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void provider_section(Shell *s,KsPage *p){
    int y=heading(s,p->label,1),ids[KS_PAGES],n=provider_children(s,p->id,ids);
    int per=max(1,(s->body_h-y-76)/72),pages=max(1,(n+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);
    for(int i=s->app_page*per;i<n&&i<(s->app_page+1)*per;i++,y+=72)provider_row(s,(KuRect){24,y,s->w-48,64},ids[i]);
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void settings(Shell *s){
    int y=heading(s,_("Settings"),1);
    struct SettingRow {const char *name,*tag;KuIcon icon;int action,arg,group;bool available;} v[10+KS_PAGES]={
        {_("Network"),"@network-wireless",KU_WIFI,GO,NETWORK_SETTINGS,0,s->wifi>=0||s->wifi_enabled>=0||provider_children(s,"network",(int[KS_PAGES]){0})>0},
        {_("Power & Battery"),"@battery",KU_BATTERY,GO,POWER_SETTINGS,0,s->battery>=0||s->idle_counter||can_sleep()||has_program("systemctl")||custom_platform||ks_has_children(s->extensions,"power")},
        {_("Display"),"@video-display",KU_SUN,GO,DISPLAY_SETTINGS,0,s->light_level>=0||capability("KAARNE_REFRESH_COMMAND")||ks_has_children(s->extensions,"display")},
        {_("USB"),"@drive-removable-media",KU_FOLDER,GO,USB_SETTINGS,0,capability("KAARNE_TETHER_COMMAND")&&ks_slot(s->extensions,"usb")<0},
        {_("Personalization"),"@preferences-desktop-theme",KU_SETTINGS,GO,APPEARANCE,1,true},
        {_("Screen lock"),"@system-lock-screen",KU_LOCK,LOCK_SETTINGS,0,1,has_program("kaarne-lock-settings")},
        {_("Home screen"),"@user-desktop",KU_HOME,GO,DESKTOP,1,true},
        {_("Panels"),"@kaarne-application-tabs",KU_WINDOWS,GO,PANELS,1,true},
        {_("Input and language"),"@preferences-desktop-locale",KU_KEYBOARD,GO,INPUT,2,true}
    };
    int count_rows=9;
    int ids[KS_PAGES],n=provider_children(s,"root",ids);
    for(int i=0;i<n;i++){
        KsPage *p=s->extensions->pages[ids[i]];
        v[count_rows++]=(struct SettingRow){p->label,p->icon_tag,KU_SETTINGS,EXT_OPEN,ids[i],p->group,true};
    }
    const char *groups[]={_("Connection and device"),_("Interface"),_("Input"),_("System")};
    int cols=s->w>=920?2:1,w=(s->w-48-(cols-1)*8)/cols;
    int available=max(0,s->body_h-y-76);
    /* Build page locations from visible rows, never leave an orphan header. */
    struct SettingLocation {int item,page,x,y;bool header;} layout[128];int count=0,page=0,dy=0;
    for(int g=0;g<4;g++){
        int ids[10+KS_PAGES],n=0;for(int i=0;i<count_rows;i++)if(v[i].available&&v[i].group==g)ids[n++]=(int)i;
        for(int i=0;i<n;){
            if(dy+104>available&&dy){page++;dy=0;}
            layout[count++]=(struct SettingLocation){g,page,24,y+dy,true};dy+=32;
            do{
                int row_count=min(cols,n-i);
                for(int j=0;j<row_count;j++)layout[count++]=(struct SettingLocation){ids[i++],page,24+j*(w+8),y+dy,false};
                dy+=72;
            }while(i<n&&dy+72<=available);
            if(i<n){page++;dy=0;}else dy+=8;
        }
    }
    s->app_page=clamp(s->app_page,0,page);
    for(int i=0;i<count;i++)if(layout[i].page==s->app_page){
        int n=layout[i].item,x=layout[i].x,yy=layout[i].y;
        if(layout[i].header)text(s,(KuRect){24,yy,s->w-48,24},KU_META,KU_MUTED,groups[n]);
        else settings_row(s,(KuRect){x,yy,w,64},v[n].name,v[n].tag,v[n].icon,v[n].action,v[n].arg);
    }
    if(page)pagination(s,s->body_h-68,s->app_page,page+1);
}
static int light_controls(Shell *s,int w,int y){
    if(s->light_level>=0){
        bool separate=s->light_enabled>=0;
        bool enabled=!light_busy(s)&&s->light_can_set;
        int level=separate?s->light_level:s->light;
        int preview=slider_value(s->ui.drawable,LIGHT,level);
        char value[32];snprintf(value,sizeof value,"%d%%",preview);
        text(s,(KuRect){24,y,w-144,40},KU_BODY,KU_INK,_("Brightness"));
        ku_text(&s->ui,(KuRect){w-120,y,96,40},KU_BODY,KU_INK,value,true);y+=44;
        int left=24;
        if(separate){
            KuRect toggle={24,y,64,64};
            bool can=!light_busy(s)&&s->light_can_toggle;
            KuColor bg=s->light_enabled?(s->theme==2?KU_INK:KU_SURFACE):KU_PAPER;
            KuColor fg=!can?KU_DISABLED:s->light_enabled&&s->theme==2?KU_PAPER:KU_INK;
            ku_surface(&s->ui,toggle,32,bg,KU_CONTROL,flags(s)?3:2);
            themed_icon(s,(KuRect){toggle.x+12,toggle.y+12,40,40},s->light_enabled?"@kaarne-frontlight-on":"@kaarne-frontlight-off",s->light_enabled?KU_SUN:KU_MOON,bg,fg);
            target_enabled(s,toggle,LIGHT,101,can);left+=72;
        }
        KuRect minus={left,y,64,64},track={left+72,y,w-96-left-72,64},plus={w-88,y,64,64};
        ku_icon_button(&s->ui,minus,KU_MINUS,enabled&&level>(separate?1:0)?flags(s):KU_UNAVAILABLE);
        target_enabled(s,minus,LIGHT,-10,enabled&&level>(separate?1:0));
        ku_slider(&s->ui,track,preview,100,enabled?flags(s):KU_UNAVAILABLE);
        target_enabled(s,track,LIGHT,0,enabled);
        ku_icon_button(&s->ui,plus,KU_PLUS,enabled&&level<100?flags(s):KU_UNAVAILABLE);
        target_enabled(s,plus,LIGHT,10,enabled&&level<100);y+=72;
    }
    return y;
}
static void display_settings(Shell *s){
    int y=heading(s,_("Display"),1);
    if(s->light_level>=0){if(!s->app_page)y=light_controls(s,s->w,y);else y+=116;}
    if(capability("KAARNE_REFRESH_COMMAND")){
        if(!s->app_page)settings_row(s,(KuRect){24,y,s->w-48,64},_("Full refresh"),"@view-refresh",KU_REFRESH,REFRESH,0);
        y+=72;
    }
    provider_links(s,"display",y);
}
static void network_settings(Shell *s){
    int y=heading(s,_("Network"),1);
    bool busy=s->job.kind==4||s->job.kind==7||s->job.kind==KA_WIFI_JOB;
    if(s->wifi_enabled>=0){
        if(!s->app_page)check_enabled(s,(KuRect){24,y,s->w-48,64},_("Wi-Fi"),s->wifi_enabled,WIFI,0,
            !busy&&(custom_platform||access("/usr/sbin/rfkill",X_OK)==0||access("/usr/bin/rfkill",X_OK)==0));
        y+=72;
    }
    if(s->wifi>=0){
        if(!s->app_page)text(s,(KuRect){24,y,s->w-48,40},KU_SECONDARY,KU_MUTED,s->wifi?(wifi_name(s)?wifi_name(s):_("Wireless link up")):_("Wireless link down"));
        y+=48;
    }
    if(!s->app_page){
        KuRect r={24,y,s->w-48,64};
        ku_button(&s->ui,r,_("Refresh values"),KU_SECONDARY_BUTTON,busy?KU_UNAVAILABLE:flags(s));
        target_enabled(s,r,NETWORK_REFRESH,0,!busy);
    }
    provider_links(s,"network",y+72);
}
static void usb_settings(Shell *s){
    int y=heading(s,_("USB"),1);
    bool busy=s->job.kind==4||s->job.kind==7||s->job.kind==KA_WIFI_JOB;
    if(getenv("KAARNE_TETHER_COMMAND")){
        const char *state=s->tether_state==1?_("Enabled"):s->tether_state==0?_("Disabled"):s->tether_state==2?_("Applying…"):_("Unknown");
        if(s->body_h-y<232&&s->w>=440){
            int half=(s->w-56)/2;
            text(s,(KuRect){24,y,half,40},KU_BODY,KU_INK,_("USB tethering"));
            ku_text(&s->ui,(KuRect){32+half,y,half,40},KU_SECONDARY,KU_MUTED,state,true);y+=44;
        }else{
            text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,_("USB tethering"));y+=44;
            text(s,(KuRect){24,y,s->w-48,40},KU_SECONDARY,KU_MUTED,state);y+=44;
        }
        if(s->tether_state==0||s->tether_state==1){
            check_enabled(s,(KuRect){24,y,s->w-48,64},_("Share network over USB"),s->tether_state,TETHER_ACTION,0,!busy);y+=72;
        }
    }
    KuRect r={24,y,s->w-48,64};
    ku_button(&s->ui,r,_("Refresh values"),KU_SECONDARY_BUTTON,busy?KU_UNAVAILABLE:flags(s));
    target_enabled(s,r,NETWORK_REFRESH,0,!busy);
}
static void power_settings(Shell *s){
    int y=heading(s,_("Power & Battery"),1);
    if(s->battery>=0){
        int w=s->w-48,bar=min(240,w/3);
        char value[96],root[768],battery_text[96]="",input_text[96]="";int battery_uv,input_uv;
        snprintf(root,sizeof root,"%s/class/power_supply",sysfs_root());
        battery_voltages(root,&battery_uv,&input_uv);
        if(battery_uv>0)snprintf(battery_text,sizeof battery_text,_("Battery voltage: %.2f V"),battery_uv/1000000.0);
        if(input_uv>0)snprintf(input_text,sizeof input_text,_("Input voltage: %.2f V"),input_uv/1000000.0);
        if(!s->app_page){
            KuRect body={24,y+10,bar-10,44};
            ku_surface(&s->ui,(KuRect){24+bar-12,y+22,12,20},4,KU_ACTION,KU_ACTION,0);
            ku_surface(&s->ui,body,10,KU_PAPER,KU_ACTION,2);
            KuRect inside={body.x+5,body.y+5,body.w-10,body.h-10};
            int filled=inside.w*clamp(s->battery,0,100)/100;
            if(filled>0)ku_surface(&s->ui,(KuRect){inside.x,inside.y,filled,inside.h},min(6,filled/2),KU_ACTION,KU_ACTION,0);
            snprintf(value,sizeof value,_("Charge: %d%%"),s->battery);
            text(s,(KuRect){40+bar,y,w-bar-16,64},KU_TITLE,KU_INK,value);
        }
        y+=72;
        if(*battery_text&&*input_text&&ku_text_width(&s->ui,KU_SECONDARY,battery_text)+ku_text_width(&s->ui,KU_SECONDARY,input_text)+24<=w){
            int left=ku_text_width(&s->ui,KU_SECONDARY,battery_text)+24;
            if(!s->app_page){
                text(s,(KuRect){24,y,left,32},KU_SECONDARY,KU_MUTED,battery_text);
                text(s,(KuRect){24+left,y,w-left,32},KU_SECONDARY,KU_MUTED,input_text);
            }
            y+=40;
        }else{
            if(*battery_text){if(!s->app_page)text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_MUTED,battery_text);y+=36;}
            if(*input_text){if(!s->app_page)text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_MUTED,input_text);y+=36;}
        }
    }
    int ids[KS_PAGES],n=provider_children(s,"power",ids),saving=s->idle_counter||can_sleep(),count=n+saving;
    int first=max(0,(s->body_h-y-76)/72),full=max(1,(s->body_h-88-76)/72);
    int pages=1+(max(0,count-first)+full-1)/full;
    if(count<=max(0,(s->body_h-y)/72)){first=count;pages=1;}
    s->app_page=clamp(s->app_page,0,pages-1);
    int start=s->app_page?first+(s->app_page-1)*full:0;
    int per=s->app_page?full:first;
    if(s->app_page)y=88;
    for(int i=start;i<count&&i<start+per;i++,y+=72){
        KuRect r={24,y,s->w-48,64};
        if(saving&&i==0)settings_row(s,r,_("Power saving"),"@battery",KU_BATTERY,GO,POWERSAVE);
        else provider_row(s,r,ids[i-saving]);
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void powersave_settings(Shell *s){
    int y=heading(s,_("Power saving"),1);
    unsigned modes=sleep_modes();
    if(modes||s->sleep_mode){
        text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,_("Memory sleep mode"));y+=48;
        int cols=s->w>=700?3:s->w>=440?2:1;
        int width=(s->w-48-(cols-1)*8)/cols,shown=0;
        for(int mode=0;mode<=2;mode++){
            if(mode&&!(modes&(1u<<mode)))continue;
            KuRect r={24+(shown%cols)*(width+8),y+(shown/cols)*72,width,64};
            ku_radio(&s->ui,r,mode==1?_("Light sleep"):mode==2?_("Deep sleep"):_("Default"),flags(s)|(mode==s->sleep_mode?KU_SELECTED:0));
            target(s,r,SLEEP_MODE,mode);shown++;
        }
        y+=((shown+cols-1)/cols)*72+8;
        if(s->sleep_mode&&!(modes&(1u<<s->sleep_mode))){
            text(s,(KuRect){24,y,s->w-48,40},KU_SECONDARY,KU_MUTED,_("Saved sleep mode unavailable"));y+=48;
        }
    }
    if(!s->idle_counter){
        text(s,(KuRect){24,y,s->w-48,48},KU_SECONDARY,KU_MUTED,
            getenv("KAARNE_EXTERNAL_IDLE")?_("Inactivity is managed by the system"):_("Automatic sleep unavailable"));
        y+=56;
    }
    struct {const char *name;int action,arg,minutes;bool available;} stages[]={
        {_("Dim frontlight"),GO,IDLE_DIM_SETTINGS,s->idle_dim_minutes,s->idle_counter&&idle_light_available()},
        {_("Blank screen"),GO,IDLE_BLANK_SETTINGS,s->idle_blank_minutes,s->idle_counter!=0},
        {_("Sleep after inactivity"),GO,IDLE_SLEEP_SETTINGS,s->idle_minutes,s->idle_counter&&can_sleep()},
        {_("Power off after inactivity"),GO,IDLE_OFF_SETTINGS,s->idle_off_minutes,s->idle_counter&&idle_off_available()}};
    int count=0;for(unsigned i=0;i<sizeof stages/sizeof stages[0];i++)if(stages[i].available)count++;
    int per=max(1,(s->body_h-y)/88);
    if(per<count)per=max(1,(s->body_h-y-72)/88);
    int pages=max(1,(count+per-1)/per);s->app_page=clamp(s->app_page,0,pages-1);
    int index=0;
    for(unsigned i=0;i<sizeof stages/sizeof stages[0];i++)if(stages[i].available){
        int n=index++-s->app_page*per;
        if(n<0||n>=per)continue;
        char value[64];
        if(stages[i].minutes>0)snprintf(value,sizeof value,_("%d min"),stages[i].minutes);
        else snprintf(value,sizeof value,"%s",stages[i].minutes==0?_("Never"):_("Warning and shutdown thresholds"));
        row(s,(KuRect){24,y+n*88,s->w-48,80},stages[i].name,value,stages[i].action,stages[i].arg);
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void idle_timeout_settings(Shell *s,int view){
    const char *name=view==IDLE_BLANK_SETTINGS?_("Blank screen"):view==IDLE_OFF_SETTINGS?_("Power off after inactivity"):_("Sleep after inactivity");
    int action=view==IDLE_BLANK_SETTINGS?IDLE_BLANK_MINUTES:view==IDLE_OFF_SETTINGS?IDLE_OFF_MINUTES:IDLE_MINUTES;
    int current=view==IDLE_BLANK_SETTINGS?s->idle_blank_minutes:view==IDLE_OFF_SETTINGS?s->idle_off_minutes:s->idle_minutes;
    int y=heading(s,name,1);
    const int values[]={0,1,2,5,10,15,30,60,120};
    if(view==IDLE_OFF_SETTINGS){
        text(s,(KuRect){24,y,s->w-48,48},KU_SECONDARY,KU_MUTED,_("Save documents before enabling automatic power off"));y+=56;
    }
    int cols=s->w>=680?3:s->w>=440?2:1,width=(s->w-48-(cols-1)*8)/cols;
    int per=max(1,(s->body_h-y)/72)*cols;
    if(per<9)per=max(1,(s->body_h-y-72)/72)*cols;
    int pages=(9+per-1)/per;s->app_page=clamp(s->app_page,0,pages-1);
    for(int i=0;i<per&&s->app_page*per+i<9;i++){
        int value=values[s->app_page*per+i];char label[64];
        if(value)snprintf(label,sizeof label,_("%d min"),value);else snprintf(label,sizeof label,"%s",_("Never"));
        KuRect r={24+(i%cols)*(width+8),y+(i/cols)*72,width,64};
        ku_radio(&s->ui,r,label,flags(s)|(current==value?KU_SELECTED:0));target(s,r,action,value);
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void idle_dim_settings(Shell *s){
    int y=heading(s,_("Dim frontlight"),1);
    const int minutes[]={0,1,2,5,10,15,30};
    int cols=s->w>=680?3:s->w>=440?2:1;
    int width=(s->w-48-(cols-1)*8)/cols;
    for(int i=0;i<7;i++){
        char label[32];
        if(!minutes[i])snprintf(label,sizeof label,"%s",_("Never"));
        else snprintf(label,sizeof label,_("%d min"),minutes[i]);
        KuRect r={24+(i%cols)*(width+8),y+(i/cols)*72,width,64};
        ku_radio(&s->ui,r,label,flags(s)|(minutes[i]==s->idle_dim_minutes?KU_SELECTED:0));
        target(s,r,IDLE_DIM_MINUTES,minutes[i]);
    }
    y+=((7+cols-1)/cols)*72+8;
    if(s->idle_dim_minutes&&s->idle_minutes&&s->idle_dim_minutes>=s->idle_minutes){
        text(s,(KuRect){24,y,s->w-48,48},KU_SECONDARY,KU_MUTED,_("Dimming must precede sleep"));y+=56;
    }
    char label[64];snprintf(label,sizeof label,_("Brightness reduction: %d%%"),s->idle_dim_percent);
    text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,label);y+=48;
    cols=s->w>=600?4:2;width=(s->w-48-(cols-1)*8)/cols;
    for(int i=0;i<4;i++){
        int pct=(i+1)*25;snprintf(label,sizeof label,"%d%%",pct);
        KuRect r={24+(i%cols)*(width+8),y+(i/cols)*72,width,64};
        button(s,r,label,s->idle_dim_percent==pct?KU_PRIMARY:KU_SECONDARY_BUTTON,IDLE_DIM_PERCENT,pct);
    }
}
static void desktop_settings(Shell *s){
    int y=heading(s,_("Home screen"),1);
    if(s->app_page>0){settings_row(s,(KuRect){24,y,s->w-48,64},_("Widgets"),"@view-grid",KU_GRID,GO,WIDGETS);button(s,(KuRect){24,y+72,(s->w-56)/2,64},_("New folder"),KU_SECONDARY_BUTTON,FOLDER_NEW,0);button(s,(KuRect){32+(s->w-56)/2,y+72,(s->w-56)/2,64},_("New shortcut"),KU_SECONDARY_BUTTON,SHORTCUT_NEW,0);pagination(s,s->body_h-68,1,2);return;}
    check(s,(KuRect){24,y,s->w-48,64},_("Add new applications automatically"),s->auto_add,TOGGLE,CFG_AUTO);y+=72;
    check(s,(KuRect){24,y,s->w-48,64},_("Show application labels"),s->show_labels,TOGGLE,CFG_LABELS);y+=72;
    char value[64];snprintf(value,sizeof value,"%d Г— %d",s->columns,s->rows);
    text(s,(KuRect){24,y,s->w-48,32},KU_SECONDARY,KU_MUTED,_("Grid"));y+=32;
    KuRect r={24,y,s->w-48,64};ku_dropdown(&s->ui,r,value,dropdown,flags(s));target(s,r,GRID,-1);y+=72;
    int compact=s->body_h-y<328&&s->w>=440,half=(s->w-56)/2;
    if(dropdown){
        const char *names[]={"3 Г— 4","4 Г— 5","5 Г— 6","4 Г— 3"};
        const int c[]={3,4,5,4},rr[]={4,5,6,3};
        int cols=(s->body_h-y<264&&s->w>=440)?2:1,w=(s->w-48)/cols;
        ku_surface(&s->ui,(KuRect){24,y,s->w-48,(4/cols)*64},12,KU_PAPER,KU_LINE,1);
        for(int i=0;i<4;i++){
            KuRect o={24+(i%cols)*w,y+(i/cols)*64,w,64};
            ku_option(&s->ui,o,names[i],flags(s)|(s->columns==c[i]&&s->rows==rr[i]?KU_SELECTED:0));
            target(s,o,GRID,i);
        }
    }else{
        if(compact){
            row(s,(KuRect){24,y,half,80},_("Pages"),_("Manage desktop pages"),GO,PAGES);
            row(s,(KuRect){32+half,y,half,80},_("Edit layout"),_("Move or remove shortcuts"),GO,EDIT);y+=88;
        }else{
            row(s,(KuRect){24,y,s->w-48,80},_("Pages"),_("Manage desktop pages"),GO,PAGES);y+=88;
            row(s,(KuRect){24,y,s->w-48,80},_("Edit layout"),_("Move or remove shortcuts"),GO,EDIT);y+=88;
        }
        button(s,(KuRect){24,y,half,64},_("New folder"),KU_SECONDARY_BUTTON,FOLDER_NEW,0);
        button(s,(KuRect){32+half,y,s->w-56-half,64},_("New shortcut"),KU_SECONDARY_BUTTON,SHORTCUT_NEW,0);
        y+=72;
        if(y+64<=s->body_h)settings_row(s,(KuRect){24,y,s->w-48,64},_("Widgets"),"@view-grid",KU_GRID,GO,WIDGETS);
        else { /* Compact workspace: second page for layout utilities. */
            s->target_count-=2;ku_clear(&s->ui,(KuRect){24,y-72,s->w-48,64});
            pagination(s,s->body_h-68,0,2);
        }
    }
}
static void pages(Shell *s){
    int y=heading(s,_("Pages"),1),per=max(1,(s->body_h-y-216)/72),count=page_count(s);
    selected_page=clamp(selected_page,0,count-1);
    s->app_page=clamp(s->app_page,0,max(0,(count-1)/per));
    int start=s->app_page*per;
    for(int i=0;i<per&&start+i<count;i++){
        int n=start+i;char name[160];
        if(page_name(s,n))snprintf(name,sizeof name,"%s",page_name(s,n));else snprintf(name,sizeof name,_("Page %d"),n+1);
        KuRect r={24,y+i*72,s->w-48-72,64};
        ku_row(&s->ui,r,name,n==s->start_page?_("Start page"):NULL,flags(s)|(n==selected_page?KU_SELECTED:0));target(s,r,SELECT_PAGE,n);
        icon_button(s,(KuRect){s->w-88,r.y,64,64},KU_CLOSE,DELETE_PAGE,n);
    }
    pagination(s,s->body_h-212,s->app_page,max(1,(count+per-1)/per));
    int w=(s->w-64)/3;
    const char *labels[]={_("New"),_("Rename"),_("Set start page"),_("Move up"),_("Move down"),_("Open")};
    int actions[]={ADD_PAGE,PAGE_RENAME,PAGE_START,PAGE_UP,PAGE_DOWN,PAGE_OPEN};
    for(int i=0;i<6;i++)button(s,(KuRect){24+(i%3)*(w+8),s->body_h-140+(i/3)*72,w,64},labels[i],i==5?KU_PRIMARY:KU_SECONDARY_BUTTON,actions[i],0);
}
static void categories_view(Shell *s){
    int y=heading(s,_("Categories"),1),per=max(1,(s->body_h-y-140)/64),n=(int)(sizeof categories/sizeof categories[0]);
    s->app_page=clamp(s->app_page,0,(n-1)/per);
    int start=s->app_page*per;
    for(int i=0;i<per&&start+i<n;i++)row(s,(KuRect){24,y+i*64,s->w-48,64},category_name(start+i),NULL,CATEGORY,start+i);
    pagination(s,s->body_h-140,s->app_page,max(1,(n+per-1)/per));
    button(s,(KuRect){24,s->body_h-68,s->w-48,64},_("Hidden applications"),KU_SECONDARY_BUTTON,GO,HIDDEN);
}
static void hidden_view(Shell *s){
    int y=heading(s,_("Hidden applications"),1),per=max(1,(s->body_h-y-76)/80),n=0;
    for(int i=0;i<s->app_count;i++)if(hidden(s,s->apps[i].id))n++;
    s->app_page=clamp(s->app_page,0,max(0,(n-1)/per));n=0;
    for(int i=0;i<s->app_count;i++)if(hidden(s,s->apps[i].id)){
        if(n>=s->app_page*per&&n<(s->app_page+1)*per)
            row(s,(KuRect){24,y+(n%per)*80,s->w-48,72},s->apps[i].name,_("Restore"),RESTORE_APP,i);
        n++;
    }
    if(!n)text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,_("No hidden applications"));
    pagination(s,s->body_h-68,s->app_page,max(1,(n+per-1)/per));
}
static void appearance(Shell *s){
    int y=heading(s,_("Personalization"),1);

    const char *names[]={_("Light"),_("Dark"),_("Monochrome")};
    int cols=s->body_h<600&&s->w>=600?3:1,tw=(s->w-48-(cols-1)*8)/cols;
    if(!s->app_page)for(int i=0;i<3;i++){
        KuRect r={24+(i%cols)*(tw+8),y+(i/cols)*72,tw,64};ku_radio(&s->ui,r,names[i],flags(s)|(s->theme==i?KU_SELECTED:0));target(s,r,THEME,i);
    }
    y+=((3+cols-1)/cols)*72+8;
    int preview=slider_value(s->win,FONT_SCALE,s->font_percent-85);
    char label[64];snprintf(label,sizeof label,_("Text size: %d%%"),85+preview);
    if(!s->app_page)text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,label);
    y+=44;
    if(!s->app_page){
    icon_button(s,(KuRect){24,y,64,64},KU_MINUS,FONT_SCALE,-5);
    ku_slider(&s->ui,(KuRect){96,y,s->w-192,64},preview,35,flags(s));
    target(s,(KuRect){96,y,s->w-192,64},FONT_SCALE,0);
    icon_button(s,(KuRect){s->w-88,y,64,64},KU_PLUS,FONT_SCALE,5);}
    y+=72;
    provider_links(s,"personalization",y);
}
static const char *edge_name(int edge){
    switch(edge){case -1:return _("Automatic");case 0:return _("Bottom");case 1:return _("Top");case 2:return _("Left");default:return _("Right");}
}
/* While expanded only the selector and its choices are present. This keeps
 * all touch targets inside compact work areas and prevents tap-through. */
static int edge_selector(Shell *s,int y,int current,bool automatic){
    KuRect r={24,y,s->w-48,64};
    ku_dropdown(&s->ui,r,edge_name(current),dropdown,flags(s));target(s,r,PANEL_EDGE,-2);y+=72;
    if(!dropdown)return y;
    int first=automatic?-1:0,count=automatic?5:4,cols=s->w>=440?2:1,w=(s->w-48)/cols;
    ku_surface(&s->ui,(KuRect){24,y,s->w-48,((count+cols-1)/cols)*64},12,KU_PAPER,KU_LINE,1);
    for(int i=0;i<count;i++){
        int edge=first+i;KuRect q={24+(i%cols)*w,y+(i/cols)*64,w,64};
        ku_option(&s->ui,q,edge_name(edge),flags(s)|(edge==current?KU_SELECTED:0));target(s,q,PANEL_EDGE,edge);
    }
    return -1;
}
static int range_settings(Shell *s,int y,int action,int value,int lo,int hi,int step,const char *format){
    int preview=slider_value(s->win,action,value-lo);char label[80];
    snprintf(label,sizeof label,format,lo+preview);
    text(s,(KuRect){24,y,s->w-48,40},KU_BODY,KU_INK,label);y+=44;
    icon_button(s,(KuRect){24,y,64,64},KU_MINUS,action,-step);
    ku_slider(&s->ui,(KuRect){96,y,s->w-192,64},preview,hi-lo,flags(s));target(s,(KuRect){96,y,s->w-192,64},action,0);
    icon_button(s,(KuRect){s->w-88,y,64,64},KU_PLUS,action,step);
    return y+72;
}
static void status_label_settings(Shell *s){
    int y=heading(s,_("Status bar"),1);
    if(!dropdown){check(s,(KuRect){24,y,s->w-48,64},_("Enabled"),s->status_visible,TOGGLE,273);y+=72;}
    y=edge_selector(s,y,s->status_position,true);if(y<0)return;
    const char *labels[]={_("Clock"),_("Date"),_("Frontlight"),_("Wi-Fi"),_("Battery"),_("Charge label"),_("Wi-Fi signal")};
    int on[]={s->status_mask&STATUS_CLOCK,s->status_mask&STATUS_DATE,s->status_mask&STATUS_LIGHT,s->status_mask&STATUS_WIFI,s->status_mask&STATUS_BATTERY,s->battery_label_visible,s->wifi_label_visible};
    int actions[]={260,261,262,263,264,250,251};
    int cols=s->w>=440?2:1,w=(s->w-56)/2;
    if(cols==1)w=s->w-48;
    bool inline_size=s->body_h-y>=((7+cols-1)/cols)*72+116;
    int per=inline_size?7:max(1,(s->body_h-y-72)/72)*cols;
    int toggle_pages=(7+per-1)/per,pages=toggle_pages+(inline_size?0:1);
    s->app_page=clamp(s->app_page,0,pages-1);
    if(!inline_size&&s->app_page==toggle_pages){
        ku_clear(&s->ui,(KuRect){0,88,s->w,s->body_h-88});s->target_count=1;
        range_settings(s,88,STATUS_SIZE,64+s->status_extra,24,96,4,_("Panel size: %d px"));
        pagination(s,s->body_h-68,s->app_page,pages);return;
    }
    if(cols==2)ku_surface(&s->ui,(KuRect){s->w/2,y,1,min((min(per,7-s->app_page*per)+1)/2*72,s->body_h-y-(inline_size?0:72))},0,KU_LINE,KU_LINE,0);
    for(int i=0;i<per&&i+s->app_page*per<7;i++){
        int n=i+s->app_page*per;
        bool enabled=n==5?(s->status_mask&STATUS_BATTERY)!=0:n==6?(s->status_mask&STATUS_WIFI)!=0:true;
        KuRect q={24+(i%cols)*(w+8),y+(i/cols)*72,w,64};
        ku_checkbox(&s->ui,q,labels[n],(enabled?flags(s):KU_UNAVAILABLE)|(on[n]?KU_SELECTED:0));
        target_enabled(s,q,TOGGLE,actions[n],enabled);
    }
    if(inline_size)range_settings(s,y+((7+cols-1)/cols)*72,STATUS_SIZE,64+s->status_extra,24,96,4,_("Panel size: %d px"));
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void tabs_settings(Shell *s){
    int y=heading(s,_("Application tabs"),1);
    if(!dropdown){check(s,(KuRect){24,y,s->w-48,64},_("Enabled"),s->tabs_visible,TOGGLE,210);y+=72;}
    y=edge_selector(s,y,s->tabs_position,false);if(y<0)return;
    if(s->body_h-y<232){
        if(s->app_page>0){ku_clear(&s->ui,(KuRect){0,88,s->w,s->body_h-88});s->target_count=1;
            range_settings(s,88,TAB_HOLD,s->tabs_hold,300,5000,100,_("Close on hold: %d ms"));pagination(s,s->body_h-68,1,2);return;}
        range_settings(s,y,TAB_SIZE,s->tabs_height,24,144,8,_("Panel size: %d px"));pagination(s,s->body_h-68,0,2);return;
    }
    s->app_page=0;
    y=range_settings(s,y,TAB_SIZE,s->tabs_height,24,144,8,_("Panel size: %d px"));
    range_settings(s,y,TAB_HOLD,s->tabs_hold,300,5000,100,_("Close on hold: %d ms"));
}
static void panel_settings(Shell *s){
    int y=heading(s,_("Panels"),1);
    const char *names[]={_("Application tabs"),_("Status bar"),_("Navigation panel")};
    const char *tags[]={"@kaarne-application-tabs","@view-top-panel","@view-bottom-panel"};
    int views[]={TABS_SETTINGS,STATUS_LABEL_SETTINGS,NAV_SETTINGS};
    for(int i=0;i<3;i++)settings_row(s,(KuRect){24,y+i*72,s->w-48,64},names[i],tags[i],KU_WINDOWS,GO,views[i]);
}
static void navigation_settings(Shell *s){
    int y=heading(s,_("Navigation panel"),1);
    if(!dropdown){check(s,(KuRect){24,y,s->w-48,64},_("Enabled"),s->panel_visible,TOGGLE,CFG_PANEL);y+=72;}
    y=edge_selector(s,y,s->panel_position,false);if(y<0)return;
    y=range_settings(s,y,NAV_SIZE,s->panel_height,24,112,8,_("Panel size: %d px"));
    const char *names[]={_("Home"),_("Applications"),_("Windows"),_("Keyboard")};
    int cols=2,w=(s->w-56)/2;
    if(s->body_h-y<144){
        /* On very short areas reserve a second page for the element grid. */
        if(s->app_page>0){ku_clear(&s->ui,(KuRect){0,88,s->w,s->body_h-88});s->target_count=1;y=88;}
        else {pagination(s,s->body_h-68,0,2);return;}
    }
    ku_surface(&s->ui,(KuRect){s->w/2,y,1,144},0,KU_LINE,KU_LINE,0);
    for(int i=0;i<4;i++){
        KuRect q={24+(i%cols)*(w+8),y+(i/cols)*72,w,64};
        ku_checkbox(&s->ui,q,names[i],flags(s)|(s->panel_keys&(1<<i)?KU_SELECTED:0));target(s,q,PANEL_KEY,i);
    }
    if(s->body_h-(88+72+72+116)<144&&s->app_page>0)pagination(s,s->body_h-68,1,2);
    else s->app_page=0;
}
static void configured_locale(char out[128]){
    const char *paths[]={"/etc/locale.conf","/etc/default/locale"};
    *out=0;
    for(unsigned i=0;i<sizeof paths/sizeof paths[0];i++){
        FILE *f=fopen(paths[i],"r");if(!f)continue;
        char line[256];while(fgets(line,sizeof line,f)){
            if(strncmp(line,"LANG=",5))continue;
            char *v=line+5;v+=strspn(v," \t\"'");
            size_t n=strcspn(v," \t\r\n\"'");
            if(n&&n<128){memcpy(out,v,n);out[n]=0;break;}
        }
        fclose(f);if(*out)return;
    }
    const char *v=setlocale(LC_MESSAGES,NULL);if(v)snprintf(out,128,"%s",v);
}
static void input_settings(Shell *s){
    int y=heading(s,_("Input and language"),1);
    if(system_capability("KAARNE_SYSTEM_LOCALE_CONTROL")){
        char language[128];configured_locale(language);
        const char *choices[]={"English","Русский"};
        for(int i=0;i<2;i++){
            KuRect r={24,y,s->w-48,64};
            bool selected=i==1?!strncmp(language,"ru",2):!strncmp(language,"en",2);
            if(!s->app_page){ku_radio(&s->ui,r,choices[i],flags(s)|(selected?KU_SELECTED:0));target(s,r,SYSTEM_LANGUAGE,i);}y+=72;
        }
        if(!s->app_page)text(s,(KuRect){24,y,s->w-48,40},KU_SECONDARY,KU_MUTED,_("Applies at the next sign-in. Applications need their own translations."));
        y+=48;
    }else {
        if(!s->app_page){text(s,(KuRect){24,y,s->w-48,32},KU_SECONDARY,KU_MUTED,_("System locale"));
        text(s,(KuRect){24,y+32,s->w-48,32},KU_BODY,KU_INK,setlocale(LC_MESSAGES,NULL));}
        y+=72;
    }
    provider_links(s,"input",y);
}
static const char *widget_name(int i){switch(i){case 0:return _("Memory");case 1:return _("Storage");case 2:return _("Battery");case 3:return _("Clock");case 4:return _("Frontlight");default:return _("Open windows");}}
static void widgets(Shell *s){
    int y=heading(s,_("Widgets"),1),w=s->w-48;
    HomeGrid g=home_grid(s);int selected=0;
    for(int i=0;i<6;i++)if(s->widget_mask&(1<<i))selected++;
    if(selected>g.widgets){
        text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_MUTED,_("Some widgets do not fit this grid"));y+=40;
    }
    int available=s->body_h-y,per=max(1,available/72);
    if(per<7)per=max(1,(available-72)/72);
    int pages=(7+per-1)/per;s->app_page=clamp(s->app_page,0,pages-1);
    for(int i=0;i<per&&i+s->app_page*per<7;i++,y+=72){
        int n=i+s->app_page*per;
        if(!n){
            KuRect r={24,y,w,64};
            ku_button(&s->ui,r,_("Disable all widgets"),KU_SECONDARY_BUTTON,s->widget_mask?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,WIDGET,-1,s->widget_mask!=0);
        }else check(s,(KuRect){24,y,w,64},widget_name(n-1),s->widget_mask&(1<<(n-1)),WIDGET,n-1);
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void widget_settings(Shell *s){
    int y=heading(s,widget_name(widget_index),1);const char *a=memory_text,*b=storage_text;
    ku_surface(&s->ui,(KuRect){24,y,s->w-48,112},20,KU_SURFACE,KU_LINE,2);
    text(s,(KuRect){48,y+8,s->w-96,44},KU_BODY,KU_INK,widget_name(widget_index));
    text(s,(KuRect){48,y+52,s->w-96,48},KU_SECONDARY,KU_MUTED,widget_index==0?a:widget_index==1?b:_("Updates on request"));
    check(s,(KuRect){24,y+128,s->w-48,64},_("Show on desktop"),s->widget_mask&(1<<widget_index),WIDGET,widget_index);
    button(s,(KuRect){24,y+208,s->w-48,64},_("Refresh values"),KU_SECONDARY_BUTTON,RESCAN,0);
}
static void status_view(Shell *s){
    int y=heading(s,_("System status"),1);char battery[64],light[64];
    if(s->battery>=0)battery_label(s->battery_state,battery);else snprintf(battery,sizeof battery,"%s",_("Unknown"));
    snprintf(light,sizeof light,"%d%%",s->light);
    const char *names[]={_("Memory"),_("Storage"),_("Battery"),_("Wi-Fi"),_("Frontlight")};
    const char *values[]={memory_text,storage_text,battery,s->wifi<0?_("Unknown"):s->wifi?_("Connected"):_("Disconnected"),light};
    int count=s->light>=0?5:4,cols=s->body_h-y<count*88&&s->w>=440?2:1,w=(s->w-48-(cols-1)*8)/cols;
    for(int i=0;i<count;i++)row(s,(KuRect){24+(i%cols)*(w+8),y+(i/cols)*88,w,80},names[i],values[i],RESCAN,0);
}
static void properties(Shell *s){
    int y=heading(s,_("Application"),1);
    menu_app=app_find(s,menu_id);
    if(menu_app<0){text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,_("Application unavailable"));return;}
    App *a=&s->apps[menu_app];draw_icon(s,(KuRect){24,y,64,64},menu_app);
    text(s,(KuRect){104,y,s->w-128,64},KU_TITLE,KU_INK,a->name);y+=80;
    text(s,(KuRect){24,y,s->w-48,48},KU_SECONDARY,KU_MUTED,a->detail);y+=56;
    const char *labels[]={_("Launch"),_("Add to folder"),_("Shortcut properties"),_("Show on desktop"),_("Hide from catalog")};
    int actions[]={APP,GO,SHORTCUT_EDIT,ADD_HOME,HIDE_APP};
    int cols=s->body_h-y<360&&s->w>=440?2:1,w=(s->w-48-(cols-1)*8)/cols;
    int per=max(1,(s->body_h-y)/72)*cols;
    if(per<5)per=max(1,(s->body_h-y-72)/72)*cols;
    int pages=(5+per-1)/per;s->app_page=clamp(s->app_page,0,pages-1);
    for(int i=0;i<per&&i+s->app_page*per<5;i++){
        int n=i+s->app_page*per;
        button(s,(KuRect){24+(i%cols)*(w+8),y+(i/cols)*72,w,64},labels[n],n==0?KU_PRIMARY:KU_SECONDARY_BUTTON,actions[n],n==1?FOLDER_CHOOSE:menu_app);
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
static void folder_view(Shell *s){
    const char *name=current_folder>0&&current_folder<=FOLDER_LIMIT?s->folder_names[current_folder-1]:NULL;
    int y=heading(s,name?name:_("Folder"),1),per=max(1,(s->body_h-y-148)/80),n=0;
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].state==3&&s->slots[i].folder==current_folder&&app_find(s,s->slots[i].id)>=0)n++;
    s->app_page=clamp(s->app_page,0,max(0,(n-1)/per));n=0;
    for(int i=0;i<s->slot_count;i++){
        Slot *slot=&s->slots[i];if(slot->state!=3||slot->folder!=current_folder)continue;
        int a=app_find(s,slot->id);if(a<0)continue;
        if(n>=s->app_page*per&&n<(s->app_page+1)*per){
            KuRect r={24,y+(n%per)*80,s->w-48-72,72};
            draw_icon(s,(KuRect){r.x,r.y,64,72},a);text(s,(KuRect){r.x+72,r.y,r.w-80,r.h},KU_BODY,KU_INK,s->apps[a].name);
            target(s,r,APP,a);icon_button(s,(KuRect){s->w-88,r.y+4,64,64},KU_CLOSE,FOLDER_REMOVE,i);
        }n++;
    }
    if(!n)text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,_("Empty folder"));
    pagination(s,s->body_h-140,s->app_page,max(1,(n+per-1)/per));
    int w=(s->w-64)/3;
    button(s,(KuRect){24,s->body_h-68,w,64},_("Add"),KU_PRIMARY,GO,FOLDER_PICK);
    button(s,(KuRect){32+w,s->body_h-68,w,64},_("Rename"),KU_SECONDARY_BUTTON,FOLDER_RENAME,0);
    button(s,(KuRect){40+2*w,s->body_h-68,w,64},_("Dissolve"),KU_SECONDARY_BUTTON,FOLDER_DISSOLVE,0);
}
static void choose_folder(Shell *s){
    int y=heading(s,_("Choose folder"),1),per=max(1,(s->body_h-y-148)/72),n=0;
    for(int i=0;i<FOLDER_LIMIT;i++)if(s->folder_names[i])n++;
    s->app_page=clamp(s->app_page,0,max(0,(n-1)/per));n=0;
    for(int i=0;i<FOLDER_LIMIT;i++)if(s->folder_names[i]){
        if(n>=s->app_page*per&&n<(s->app_page+1)*per)
            row(s,(KuRect){24,y+(n%per)*72,s->w-48,64},s->folder_names[i],NULL,FOLDER_SELECT,i+1);
        n++;
    }
    if(!n)text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,_("Create a folder in desktop settings"));
    pagination(s,s->body_h-140,s->app_page,max(1,(n+per-1)/per));
    button(s,(KuRect){24,s->body_h-68,s->w-48,64},_("Desktop settings"),KU_SECONDARY_BUTTON,GO,DESKTOP);
}
static char *form_buffer(Shell *s,int field,size_t *size){
    switch(field){
    case 0:*size=sizeof s->form_name;return s->form_name;
    case 1:*size=sizeof s->form_exec;return s->form_exec;
    case 2:*size=sizeof s->form_path;return s->form_path;
    default:*size=sizeof s->form_icon;return s->form_icon;
    }
}
static void select_field(Shell *s,int i){
    size_t n;char *p=form_buffer(s,i,&n);s->form_field=i;
    if(!ku_edit_init(&s->form_edit,p,n)){*p=0;ku_edit_init(&s->form_edit,p,n);}
    edit_keyboard(s,1);
}
static void form_view(Shell *s){
    int rename=s->view==RENAME;
    int y=heading(s,rename?_("Name"):_("Shortcut properties"),1);
    if(!rename&&!s->form_ready){text(s,(KuRect){24,y,s->w-48,64},KU_BODY,KU_MUTED,s->job.kind==6?_("Saving…"):_("Loading…"));return;}
    const char *labels[]={_("Name"),_("Command"),_("Working directory"),_("Icon name or path")};
    int end=rename?1:4;
    int columns=!rename&&s->body_h<700&&s->w>=440?2:1;
    int width=(s->w-48-(columns-1)*8)/columns,top=y;
    int step=keyboard&&s->body_h<435?78:104;
    int label_h=step==78?24:32,field_h=step==78?50:64;
    for(int i=0;i<end;i++){
        size_t n;char *value=form_buffer(s,i,&n);(void)n;
        int x=24+(i%columns)*(width+8);y=top+(i/columns)*step;
        text(s,(KuRect){x,y,width,label_h},KU_SECONDARY,KU_MUTED,labels[i]);y+=label_h;
        KuRect r={x,y,width,field_h};
        bool focused=keyboard&&i==s->form_field;
        ku_edit_field(&s->ui,r,value,focused?s->form_edit.cursor:strlen(value),flags(s)|(focused?KU_FOCUSED:0));
        target(s,r,FORM_FIELD,i);y+=field_h+8;
    }
    if(!rename&&!keyboard){check(s,(KuRect){24,top+((end+columns-1)/columns)*step,s->w-48,64},_("Run in terminal"),s->form_terminal,FORM_TERMINAL,0);}
    int bottom=s->body_h;
    int half=(s->w-56)/2;
    /* The keyboard already has a Done key. Do not overlap the text field
       with a second footer in short landscape work areas. */
    if(!keyboard||bottom-68>=y){
        button(s,(KuRect){24,bottom-68,half,64},keyboard?_("Hide keyboard"):_("Cancel"),KU_SECONDARY_BUTTON,keyboard?KEY_DONE:FORM_CANCEL,0);
        button(s,(KuRect){32+half,bottom-68,s->w-56-half,64},_("Save"),KU_PRIMARY,FORM_SAVE,0);
    }
}
static void lock_settings_view(Shell *s){
    int y=heading(s,_("Screen lock"),1);
    if(has_program("kaarne-lock-settings"))settings_row(s,(KuRect){24,y,s->w-48,64},_("PIN and pattern settings"),"@system-lock-screen",KU_POWER,LOCK_SETTINGS,0);
}
static const char *lock_command(void){
    const char *p=getenv("KAARNE_LOCK_COMMAND");
    return p&&*p?p:access("/usr/bin/xsecurelock",X_OK)==0?"/usr/bin/kaarne-lock":NULL;
}
static void power(Shell *s){
    int y=heading(s,_("Power"),1),n=0;
    const char *names[5],*details[5];int args[5];
    if(lock_command()){names[n]=_("Lock");details[n]=NULL;args[n++]=1;}
    if(can_sleep()){names[n]=_("Sleep");details[n]=sleep_modes()?sleep_mode_label(s->sleep_mode):NULL;args[n++]=7;}
    names[n]=_("Restart");details[n]=NULL;args[n++]=2;
    names[n]=_("Power off");details[n]=NULL;args[n++]=3;
    names[n]=_("Log out");details[n]=NULL;args[n++]=6;
    int cols=s->body_h-y<n*88&&s->w>=440?2:1,w=(s->w-48-(cols-1)*8)/cols;
    for(int i=0;i<n;i++)row(s,(KuRect){24+(i%cols)*(w+8),y+(i/cols)*88,w,80},names[i],details[i],POWER_ACTION,args[i]);
}
static void body(Shell *s){
    KuInput prior=s->input;if(s->quick)s->input=(KuInput){0};
    ku_target(&s->ui,s->win);
    KuRect full={0,0,s->w,s->body_h};
    KuRect damage=s->damage.w>0?ku_intersect(full,s->damage):full;
    ku_clip(&s->ui,damage);ku_clear(&s->ui,damage);
    s->target_count=0;visible_count=0;body_page_max=0;
    switch(s->view){
    case HOME:home(s,0);break;case EDIT:home(s,1);break;case APPS:case FOLDER_PICK:applications(s);break;
    case WINDOWS:windows(s);break;case SETTINGS:settings(s);break;case DESKTOP:desktop_settings(s);break;
    case PAGES:pages(s);break;case CATEGORIES:categories_view(s);break;case HIDDEN:hidden_view(s);break;
    case APPEARANCE:appearance(s);break;case PANELS:panel_settings(s);break;case NAV_SETTINGS:navigation_settings(s);break;case TABS_SETTINGS:tabs_settings(s);break;case STATUS_LABEL_SETTINGS:status_label_settings(s);break;case INPUT:input_settings(s);break;
    case WIDGETS:widgets(s);break;case WIDGET_SETTINGS:widget_settings(s);break;case STATUS:status_view(s);break;
    case PROPERTIES:properties(s);break;case POWER:power(s);break;case POWER_SETTINGS:power_settings(s);break;case POWERSAVE:powersave_settings(s);break;
    case DISPLAY_SETTINGS:display_settings(s);break;case NETWORK_SETTINGS:network_settings(s);break;
    case EXT_SETTINGS_VIEW:extension_view(s);break;case USB_SETTINGS:usb_settings(s);break;case LOCK_VIEW:lock_settings_view(s);break;
    case IDLE_DIM_SETTINGS:idle_dim_settings(s);break;
    case IDLE_BLANK_SETTINGS:case IDLE_SLEEP_SETTINGS:case IDLE_OFF_SETTINGS:idle_timeout_settings(s,s->view);break;
    case FOLDER:folder_view(s);break;case FOLDER_CHOOSE:choose_folder(s);break;
    case SHORTCUT:case RENAME:form_view(s);break;default:settings(s);break;
    }
    ku_unclip(&s->ui);if(s->quick)s->input=prior;s->dirty=0;s->damage=(KuRect){0};
}
/* One immutable screenshot for the lifetime of a modal. Do not filter
 * the already filtered backdrop on focus changes or Expose events. */
static void modal_draw(Shell *s){
    if(!modal)return;
    ku_target(&s->ui,modal);
    int w=max(1,min(modal_w-48,640)),x=(modal_w-w)/2;
    const char *detail=s->confirm==1?_("Restart the device?"):s->confirm==2?_("Power off the device?"):
        s->confirm==3?_("Remove page and move its shortcuts?"):s->confirm==4?_("Dissolve folder and keep its shortcuts?"):s->confirm==5?_("End the desktop session?"):s->confirm==6&&extension_page(s)?extension_page(s)->confirm:s->confirm==7?_("Settings saved. Restart the desktop now? This closes graphical applications."):s->message;
    char lines[128][256]={{0}};
    int count=tab_wrap(&s->ui,detail,max(1,w-48),lines);
    int lh=max(32,32*s->font_percent/100);
    int shown=min(count,max(1,(modal_h-240)/lh+1));
    int extra=(shown-1)*lh,h=240+extra,y=max(0,(modal_h-h)/2);
    s->target_count=0;
    ku_dialog(&s->ui,(KuRect){x,y,w,h},s->confirm?_("Confirm action"):_("Operation failed"),"");
    for(int i=0;i<shown;i++)text(s,(KuRect){x+24,y+80+i*lh,w-48,lh},KU_SECONDARY,KU_INK,i==shown-1&&shown<count?"…":lines[i]);
    if(s->confirm){
        button(s,(KuRect){x+24,y+152+extra,(w-56)/2,64},_("Cancel"),KU_SECONDARY_BUTTON,DISMISS,0);
        button(s,(KuRect){x+32+(w-56)/2,y+152+extra,(w-56)/2,64},s->confirm==7?_("Restart now") : _("Confirm"),KU_PRIMARY,CONFIRM,0);
    }else button(s,(KuRect){x+24,y+152+extra,w-48,64},_("Close"),KU_PRIMARY,DISMISS,0);
    s->dirty=0;s->damage=(KuRect){0};
}
static void modal_open(Shell *s){
    slider_cancel(s);
    modal_w=root_w;modal_h=root_h;
    Pixmap background=kv_screen_backdrop(s->d,s->root);
    modal=create_window(s,1,modal_w,modal_h);
    if(!modal){if(background)XFreePixmap(s->d,background);return;}
    XStoreName(s->d,modal,"Kaarne Dialog");
    if(background){
        XSetWindowBackgroundPixmap(s->d,modal,background);
        XFreePixmap(s->d,background); /* window keeps a reference */
    }else XSetWindowBackground(s->d,modal,gray[12]);
    int revert;XGetInputFocus(s->d,&modal_previous_focus,&revert);
    modal_previous_target=s->input.focus;
    s->input=(KuInput){0};
    XMapRaised(s->d,modal);
    XSetInputFocus(s->d,modal,RevertToPointerRoot,CurrentTime);
    modal_draw(s);
}
static void modal_close(Shell *s){
    if(!modal)return;
    Window old=modal;modal=None;
    ku_target(&s->ui,s->win);
    XDestroyWindow(s->d,old); /* also releases the backdrop */
    Window focus=modal_previous_focus;
    XWindowAttributes a;
    if(focus!=None&&focus!=PointerRoot&&XGetWindowAttributes(s->d,focus,&a)&&a.map_state==IsViewable){
        if(focus==s->win)activate(s,s->win);
        XSetInputFocus(s->d,focus,RevertToPointerRoot,CurrentTime);
    }
    s->input=(KuInput){.focus=modal_previous_target};
    s->target_count=0;s->dirty=1;s->damage=(KuRect){0};
}
static Target panel_targets[16],overlay_targets[32];
static int npanel,noverlay;
static int status_thickness(Shell *s){return (64)+s->status_extra;}
static int quick_edge(Shell *s);
static void draw_status_separator(Shell *s,KuRect r,int offset,bool vertical){
    (void)offset;
    /* Quiet single-pixel seam; indicators remain fully sharp. */
    if(s->quick){
        if(vertical){if(s->status_position==2)r.x+=r.w-1;r.w=1;}
        else {if(quick_edge(s)==1)r.y+=r.h-1;r.h=1;}
    }
    ku_surface(&s->ui,r,0,KU_LINE,KU_LINE,0);
}
static bool status_battery(Shell *s){return (s->status_mask&STATUS_BATTERY)&&s->battery>=0;}
static void draw_battery(Shell *s){
    if(panel_mode||fullscreen_active||!s->status_visible||!status_battery(s))return;
    ku_target(&s->ui,s->top);
    if(s->status_position>=2)return;
    if(status_thickness(s)<64){draw_panels(s,1,0);return;}
    int x=max(0,root_w-98);
    int y=max(0,s->status_extra/2);
    ku_clear(&s->ui,(KuRect){x,y,74,62});
    char label[16];battery_label(s->battery_state,label);
    ku_battery(&s->ui,x,y+(s->battery_label_visible?0:8),s->battery,s->battery_state.status==BAT_CHARGING,
               s->battery_state.status==BAT_FULL,s->battery_label_visible?label:"");
}
static void battery_changed(Shell *s){
    bool had=status_battery(s);int old_light=s->light,old_enabled=s->light_enabled;
    bool changed=sample_battery(s);sample_backlight(s);
    bool light_changed=old_light!=s->light||old_enabled!=s->light_enabled;
    if(!changed&&!light_changed){if(s->visible&&s->view==POWER_SETTINGS){s->dirty=1;s->damage=(KuRect){0};}return;}
    if(had!=status_battery(s)||light_changed)draw_panels(s,1,0);else if(s->status_position>=2)draw_panels(s,1,0);else draw_battery(s);
    if(light_changed&&(s->view==DISPLAY_SETTINGS||s->quick)){s->dirty=1;s->damage=(KuRect){0};}
    XFlush(s->d);
    if(!modal&&s->visible&&(s->view==POWER_SETTINGS||s->view==STATUS||(s->view==HOME&&(s->widget_mask&4)))){
        s->dirty=1;s->damage=(KuRect){0};
    }
}
static void draw_panels(Shell *s,int redraw_top,int redraw_bottom){
    if(panel_mode||fullscreen_active)return;
    int saved=s->target_count;Target old[TARGET_LIMIT];memcpy(old,s->targets,(size_t)saved*sizeof(Target));s->target_count=0;
    int ph=s->panel_height;
    if(redraw_top&&s->status_visible){
    if(status_thickness(s)<64){
        XWindowAttributes a;if(XGetWindowAttributes(s->d,s->top,&a)){
            bool vertical=s->status_position>=2;int thick=status_thickness(s),step=thick+4;
            int cursor=4,limit=vertical?a.height:a.width;
            ku_target(&s->ui,s->top);ku_clear(&s->ui,(KuRect){0,0,a.width,a.height});
            ku_font_scale(&s->ui,max(40,s->font_percent*thick/64));
            time_t now=time(NULL);struct tm tm;localtime_r(&now,&tm);
            char clock[32],date[32],battery[32];strftime(clock,sizeof clock,"%H:%M",&tm);strftime(date,sizeof date,"%d/%m",&tm);
            battery_label(s->battery_state,battery);
            const char *labels[]={clock,date,battery};
            int on[]={s->status_mask&STATUS_CLOCK,s->status_mask&STATUS_DATE,status_battery(s)};
            for(int i=0;i<3;i++)if(on[i]){
                int extent=vertical?step:max(step,ku_text_width(&s->ui,KU_META,labels[i])+8);
                if(cursor+extent>limit)break;
                KuRect r=vertical?(KuRect){0,cursor,a.width,extent}:(KuRect){cursor,0,extent,a.height};
                ku_text(&s->ui,r,KU_META,KU_INK,labels[i],true);cursor+=extent;
            }
            if((s->status_mask&STATUS_WIFI)&&s->wifi_enabled>0&&cursor+step<=limit){
                KuRect r=vertical?(KuRect){2,cursor,thick-4,thick-4}:(KuRect){cursor,2,thick-4,thick-4};
                ku_icon(&s->ui,r,s->wifi==1?KU_WIFI:KU_WIFI_OFF,KU_INK);cursor+=step;
            }
            if((s->status_mask&STATUS_LIGHT)&&s->light>0&&cursor+step<=limit){
                KuRect r=vertical?(KuRect){2,cursor,thick-4,thick-4}:(KuRect){cursor,2,thick-4,thick-4};
                ku_icon(&s->ui,r,KU_SUN,KU_INK);
            }
            ku_font_scale(&s->ui,s->font_percent);
            draw_status_separator(s,vertical?(KuRect){s->status_position==2?a.width-1:0,0,1,a.height}:(KuRect){0,quick_edge(s)==0?0:a.height-1,a.width,1},0,vertical);
        }
    }else if(s->status_position>=2){
        XWindowAttributes a;
        if(XGetWindowAttributes(s->d,s->top,&a)){
            ku_target(&s->ui,s->top);
            ku_clear(&s->ui,(KuRect){0,0,a.width,a.height});
            int y=0;
            time_t now=time(NULL);struct tm tm;char clock[32];
            localtime_r(&now,&tm);
            if(s->status_mask&STATUS_CLOCK){
                strftime(clock,sizeof clock,"%H:%M",&tm);
                ku_text(&s->ui,(KuRect){0,y,a.width,44},KU_META,KU_INK,clock,true);y+=44;
            }
            if(s->status_mask&STATUS_DATE){
                strftime(clock,sizeof clock,"%d/%m",&tm);
                ku_text(&s->ui,(KuRect){0,y,a.width,44},KU_META,KU_INK,clock,true);y+=44;
            }
            if((s->status_mask&STATUS_LIGHT)&&s->light>0){
                ku_icon(&s->ui,(KuRect){(a.width-40)/2,y+8,40,40},KU_SUN,KU_ACTION);y+=56;
            }
            if((s->status_mask&STATUS_WIFI)&&s->wifi_enabled!=0&&(s->wifi>=0||s->wifi_enabled>0||s->wifi_monitor)){
                int bars=!s->wifi_dbm?0:s->wifi_dbm>=-55?4:s->wifi_dbm>=-67?3:s->wifi_dbm>=-80?2:1;
                int state=s->wifi_monitor?3:s->wifi==1?(s->wifi_connectivity==2?2:0):1;
                ku_wifi_status(&s->ui,(KuRect){0,y+8,a.width,40},bars,state);y+=56;
            }
            if(status_battery(s))
                ku_battery(&s->ui,(a.width-74)/2,y+4,s->battery,s->battery_state.status==BAT_CHARGING,
                           s->battery_state.status==BAT_FULL,"");
            draw_status_separator(s,(KuRect){s->status_position==2?a.width-2:0,0,2,a.height},a.y,true);
        }
    }else{
    int sy=max(0,s->status_extra/2);
    ku_target(&s->ui,s->top);ku_clear(&s->ui,(KuRect){0,0,root_w,status_thickness(s)});
    time_t now=time(NULL);struct tm tm;char clock[64],date[128];
    localtime_r(&now,&tm);strftime(clock,sizeof clock,"%H:%M",&tm);strftime(date,sizeof date,"%a, %e %b",&tm);
    int right=root_w-24,left=24;
    if(status_battery(s)){draw_battery(s);right-=82;}
    bool wifi=(s->status_mask&STATUS_WIFI)&&s->wifi_enabled!=0&&(s->wifi>=0||s->wifi_enabled>0||s->wifi_monitor);
    if(wifi){
        int bars=s->wifi_dbm>=-55?4:s->wifi_dbm>=-67?3:s->wifi_dbm>=-80?2:1;
        if(!s->wifi_dbm)bars=0;
        int state=s->wifi_monitor?3:s->wifi==1?(s->wifi_connectivity==2?2:0):1;
        bool label=s->wifi_label_visible&&s->wifi==1&&s->wifi_dbm&&!s->wifi_monitor;
        int width=max(64,ku_text_width(&s->ui,KU_META,"-100 dBm")+8);
        right-=width;
        ku_wifi_status(&s->ui,(KuRect){right,sy+(label?0:12),width,40},bars,state);
        if(label){char signal[24];snprintf(signal,sizeof signal,"%d dBm",s->wifi_dbm);
            ku_text(&s->ui,(KuRect){right,sy+38,width,24},KU_META,KU_ACTION,signal,true);}
        right-=8;
    }
    if((s->status_mask&STATUS_LIGHT)&&s->light>0){
        right-=56;
        ku_icon(&s->ui,(KuRect){right+8,sy+12,40,40},KU_SUN,KU_ACTION);
        right-=8;
    }
    if(s->status_mask&STATUS_CLOCK){
        int width=ku_text_width(&s->ui,KU_BODY,clock)+8;
        text(s,(KuRect){left,sy,max(0,min(width,right-left)),62},KU_BODY,KU_INK,clock);left+=width+8;
    }
    if(s->status_mask&STATUS_DATE)text(s,(KuRect){left,sy,max(0,right-left),62},KU_SECONDARY,KU_MUTED,date);
    if(!(s->status_mask&(STATUS_CLOCK|STATUS_DATE))&&right==root_w-24)
        text(s,(KuRect){24,sy,root_w-48,62},KU_SECONDARY,KU_MUTED,_("Quick settings"));
    draw_status_separator(s,(KuRect){0,quick_edge(s)==0?0:status_thickness(s)-2,root_w,2},0,false);
    }
    }
    if(redraw_bottom&&s->panel_visible){
    ku_target(&s->ui,s->bottom);ku_clear(&s->ui,(KuRect){0,0,root_w,ph});
    const char *labels[]={_("Home"),_("Applications"),_("Windows"),_("Keyboard")};
    KuIcon icons[]={KU_HOME,KU_GRID,KU_WINDOWS,KU_KEYBOARD};
    int count=0;for(int i=0;i<4;i++)if(s->panel_keys&(1<<i))count++;
    XWindowAttributes a;if(!XGetWindowAttributes(s->d,s->bottom,&a))goto restore_targets;
    bool vertical=s->panel_position>=2;
    ku_clear(&s->ui,(KuRect){0,0,a.width,a.height});
    int w=((vertical?a.height:a.width)-32)/max(1,count),index=0;
    for(int i=0;i<4;i++)if(s->panel_keys&(1<<i)){
        KuRect r=vertical?(KuRect){0,16+index*w,ph,w-8}:(KuRect){16+index*w,0,w-8,ph};index++;
        if(s->visible&&s->view==i)ku_surface(&s->ui,(KuRect){r.x,r.y+4,r.w,r.h-8},16,KU_SURFACE,KU_SURFACE,0);
        int size=min(32,min(r.w,r.h)-6);
        ku_font_scale(&s->ui,max(40,s->font_percent*min(ph,64)/64));
        if(!vertical&&r.w>=144){
            ku_icon(&s->ui,(KuRect){r.x+8,r.y+(r.h-size)/2,size,size},icons[i],KU_INK);
            ku_text(&s->ui,(KuRect){r.x+size+16,r.y,r.w-size-20,r.h},KU_SECONDARY,KU_INK,labels[i],true);
        }else ku_icon(&s->ui,(KuRect){r.x+(r.w-size)/2,r.y+(r.h-size)/2,size,size},icons[i],KU_INK);
        ku_font_scale(&s->ui,s->font_percent);
        target(s,r,i==3?KEYBOARD:GO,i);
    }
    npanel=min(s->target_count,16);memcpy(panel_targets,s->targets,(size_t)npanel*sizeof(Target));
    }
restore_targets:
    s->target_count=saved;memcpy(s->targets,old,(size_t)saved*sizeof(Target));
}
/* Wrap vertical labels at UTF-8 codepoint boundaries, growing the tab
 * along the edge. No text rotation buffer or font cache is needed. */
static int tab_wrap(KuCanvas *c,const char *label,int width,char lines[128][256]){
    int n=0;const char *p=label;
    while(*p&&n<128){
        while(*p==' ')p++;
        if(!*p)break;
        const char *start=p,*last=p,*space=NULL;
        char chunk[256]={0};
        while(*p){
            const char *next=p+1;
            while(((unsigned char)*next&0xc0)==0x80)next++;
            size_t bytes=(size_t)(next-start);
            if(bytes>=sizeof chunk)break;
            memcpy(chunk,start,bytes);chunk[bytes]=0;
            if(last!=start&&ku_text_width(c,KU_SECONDARY,chunk)>width)break;
            if(*p==' ')space=p;
            last=next;p=next;
        }
        if(*p&&space&&space>start)last=space;
        if(last==start)last=p+1;
        size_t bytes=(size_t)(last-start);memcpy(lines[n],start,bytes);lines[n][bytes]=0;
        n++;p=last;
    }
    return max(1,n);
}
static void draw_tabs(Shell *s){
    tab_icon_count=0;
    if(!s->tabs_visible||panel_mode||fullscreen_active)return;
    XWindowAttributes a;if(!XGetWindowAttributes(s->d,tabs_dock,&a))return;
    ku_target(&s->ui,tabs_dock);ku_clear(&s->ui,(KuRect){0,0,a.width,a.height});
    read_windows(s);
    Window active=active_window(s);int vertical=s->tabs_position>=2;
    int length=vertical?a.height:a.width,thick=vertical?a.width:a.height;
    int offset=0;tab_count=0;tab_more=(KuRect){0};
    ku_font_scale(&s->ui,max(40,s->font_percent*min(thick,64)/64));
    if(tab_offset>=s->window_count)tab_offset=max(0,s->window_count-1);
    if(s->window_count==0)tab_offset=0;
    int edge=s->tabs_position;
    KuRect border=edge==0?(KuRect){0,0,a.width,2}:edge==1?(KuRect){0,a.height-2,a.width,2}:edge==2?(KuRect){a.width-2,0,2,a.height}:(KuRect){0,0,2,a.height};
    ku_surface(&s->ui,border,0,KU_LINE,KU_LINE,0);
    for(int i=tab_offset;i<s->window_count;i++){
        char title[256],app[128];title_for(s,s->windows[i],title,sizeof title,app,sizeof app);
        const char *label=*title?title:app;
        int available=length-offset;
        char wrapped[128][256]={{0}};
        int lines=vertical?tab_wrap(&s->ui,label,thick-12,wrapped):1;
        int line_height=max(12,28*s->font_percent*min(thick,64)/6400);
        int extent=vertical?max(72,lines*line_height+44):max(88,ku_text_width(&s->ui,KU_SECONDARY,label)+60);
        /* Reserve a real, disjoint overflow target on every non-final
         * page, including the final page when a return to page one is needed. */
        if(tab_offset>0||i+1<s->window_count)available-=64;
        if(available<64)break;
        if(i>tab_offset&&extent>available)break;
        extent=min(extent,available);
        KuRect r=vertical?(KuRect){0,offset,thick,extent}:(KuRect){offset,0,extent,thick};
        bool selected=s->windows[i]==active;
        KuColor bg=selected?KU_SURFACE:KU_PAPER;
        ku_surface(&s->ui,(KuRect){r.x+2,r.y+2,r.w-4,r.h-4},8,bg,bg,0);
        if(selected){
            /* A short content-edge marker remains visible in monochrome. */
            KuRect marker=edge==0?(KuRect){r.x+8,r.y,r.w-16,3}:edge==1?(KuRect){r.x+8,r.y+r.h-3,r.w-16,3}:edge==2?(KuRect){r.x+r.w-3,r.y+8,3,r.h-16}:(KuRect){r.x,r.y+8,3,r.h-16};
            ku_surface(&s->ui,marker,1,KU_INK,KU_INK,0);
        }
        if(thick<64){
            int size=min(28,thick-6);
            window_icon(s,s->windows[i],(KuRect){vertical?r.x+(r.w-size)/2:r.x+4,vertical?r.y+4:r.y+(r.h-size)/2,size,size},app,bg,true);
            if(!vertical)ku_text(&s->ui,(KuRect){r.x+size+8,r.y,r.w-size-12,r.h},KU_META,KU_INK,label,false);
            else if(thick>=40)ku_text(&s->ui,(KuRect){r.x,r.y+size+8,r.w,r.h-size-10},KU_META,KU_INK,label,true);
        }else if(vertical){
            int shown=min(lines,max(1,(r.h-44)/line_height));
            window_icon(s,s->windows[i],(KuRect){r.x+(r.w-24)/2,r.y+8,24,24},app,bg,true);
            int y=r.y+36;
            for(int line=0;line<shown;line++)ku_text(&s->ui,(KuRect){r.x+6,y+line*line_height,r.w-12,line_height},KU_SECONDARY,KU_INK,shown<lines&&line==shown-1?"…":wrapped[line],true);
        }else{
            window_icon(s,s->windows[i],(KuRect){r.x+12,r.y+(r.h-28)/2,28,28},app,bg,true);
            ku_text(&s->ui,(KuRect){r.x+48,r.y+4,r.w-60,r.h-8},KU_SECONDARY,KU_INK,label,false);
        }
        tab_rects[tab_count]=r;tab_windows[tab_count++]=s->windows[i];offset+=extent;
        if(offset>=length-64&&i+1<s->window_count)break;
    }
    if(tab_offset>0||tab_offset+tab_count<s->window_count){
        tab_more=vertical?(KuRect){0,length-64,thick,64}:(KuRect){length-64,0,64,thick};
        if(thick<64){int z=thick-6;ku_icon(&s->ui,(KuRect){tab_more.x+(tab_more.w-z)/2,tab_more.y+(tab_more.h-z)/2,z,z},tab_offset+tab_count>=s->window_count?(vertical?KU_HOME:KU_LEFT):(vertical?KU_DOWN:KU_RIGHT),KU_INK);}
        else ku_icon_button(&s->ui,tab_more,tab_offset+tab_count>=s->window_count?(vertical?KU_HOME:KU_LEFT):(vertical?KU_DOWN:KU_RIGHT),0);
    }
    ku_font_scale(&s->ui,s->font_percent);
}
static Window tab_at(int x,int y){
    for(int i=0;i<tab_count;i++)if(ku_contains(tab_rects[i],x,y))return tab_windows[i];
    return None;
}
static void tab_cancel(void){tab_press=None;tab_more_pressed=false;}
static int tab_wait(Shell *s){
    if(!tab_press)return -1;
    unsigned long elapsed=monotonic_ms()-tab_press_time;
    return elapsed>=(unsigned long)s->tabs_hold?0:s->tabs_hold-(int)elapsed;
}
static void tab_tick(Shell *s){
    if(!tab_press)return;
    if(s->quick||modal||session_suspending||s->blank.window||fullscreen_active||!s->tabs_visible||panel_mode){tab_cancel();return;}
    if(tab_wait(s)>0)return;
    Window root,child;int rx,ry,x,y;unsigned mask;
    Window w=tab_press;tab_cancel(); /* one close request per gesture */
    XWindowAttributes a;
    if(XQueryPointer(s->d,tabs_dock,&root,&child,&rx,&ry,&x,&y,&mask)&&
       (mask&Button1Mask)&&tab_at(x,y)==w&&XGetWindowAttributes(s->d,w,&a)&&a.class==InputOutput)
        close_window(s,w);
}
static void panels(Shell *s){draw_panels(s,1,1);draw_tabs(s);}
static int margins[4];
typedef struct {const char *label,*tag;KuIcon icon;int action,arg;bool on,enabled;} QuickItem;
static int quick_items(Shell *s,QuickItem out[12]){
    int n=0;bool wifi_busy=s->job.kind==4||s->job.kind==7||s->job.kind==KA_WIFI_JOB;
    if(s->wifi_enabled>=0&&(custom_platform||has_program("rfkill")))
        out[n++]=(QuickItem){s->wifi_enabled&&wifi_name(s)?wifi_name(s):_("Wi-Fi"),s->wifi_enabled?"@network-wireless":"@network-wireless-offline",s->wifi_enabled?KU_WIFI:KU_WIFI_OFF,WIFI,0,s->wifi_enabled!=0,!wifi_busy};
    if(s->light_enabled>=0&&s->light_can_toggle)
        out[n++]=(QuickItem){_("Frontlight"),s->light_enabled?"@kaarne-frontlight-on":"@kaarne-frontlight-off",s->light_enabled?KU_SUN:KU_MOON,LIGHT,101,s->light_enabled!=0,!light_busy(s)};
    if(s->light_level>=0&&!s->light_can_toggle)out[n++]=(QuickItem){_("Brightness"),"@kaarne-frontlight-on",KU_SUN,GO,DISPLAY_SETTINGS,false,true};
    if(lock_command())out[n++]=(QuickItem){_("Lock"),"@system-lock-screen",KU_LOCK,POWER_ACTION,1,false,true};
    if(capability("KAARNE_REFRESH_COMMAND"))out[n++]=(QuickItem){_("Full refresh"),"@view-refresh",KU_REFRESH,REFRESH,0,false,true};
    out[n++]=(QuickItem){_("Power"),"@system-shutdown",KU_POWER,GO,POWER,false,true};
    out[n++]=(QuickItem){_("Settings"),"@preferences-system",KU_SETTINGS,GO,SETTINGS,false,true};
    if(!s->panel_visible||panel_mode||fullscreen_active){
        out[n++]=(QuickItem){_("Home"),"@go-home",KU_HOME,GO,HOME,false,true};
        out[n++]=(QuickItem){_("Applications"),"@view-app-grid",KU_GRID,GO,APPS,false,true};
        out[n++]=(QuickItem){_("Windows"),"@preferences-system-windows",KU_WINDOWS,GO,WINDOWS,false,true};
        out[n++]=(QuickItem){_("Keyboard"),"@input-keyboard",KU_KEYBOARD,KEYBOARD,0,false,true};
    }
    return n;
}
static int quick_edge(Shell *s){return s->status_position<0?(s->panel_position==1?0:1):s->status_position;}
typedef struct {int x,y,w,h,cols,step,diam,capacity,rows,pages;bool light;} QuickLayout;
/* The attached panel can cover other same-edge docks, never the opposite
 * edge or the horizontal docks' corners. Fullscreen has no visible docks. */
static QuickLayout quick_layout(Shell *s,int n){
    int edge=quick_edge(s);
    bool docks=!panel_mode&&!fullscreen_active;
    int left=docks?margins[2]:0,right=docks?margins[3]:0,top=docks?margins[1]:0,bottom=docks?margins[0]:0;
    int thick=docks&&s->status_visible?status_thickness(s):0;
    QuickLayout q={.x=left,.y=top,.step=112,.diam=80,.light=s->light_level>=0};
    int available;
    if(edge<2){
        q.w=max(1,root_w-left-right);
        available=max(1,root_h-thick-(edge==1?bottom:top));
    }else{
        q.w=max(1,min(480,root_w-thick-(edge==2?right:left)));
        available=max(1,root_h-top-bottom);
        q.x=edge==2?thick:root_w-thick-q.w;
    }
    q.cols=max(1,min(n,(q.w-48)/96));
    int total=(n+q.cols-1)/q.cols;
    int light=q.light?104:0;
    if(24+total*q.step+light>available){q.step=96;q.diam=64;}
    if(24+total*q.step+light<=available)q.rows=total;
    else{
        q.rows=(available-24-light-72)/q.step;
        if(q.rows<1&&q.light){q.light=false;light=0;q.rows=(available-24-72)/q.step;}
        if(q.rows<1){q.step=88;q.diam=56;q.rows=(available-24-light-72)/q.step;}
        q.rows=max(1,q.rows);
    }
    q.capacity=max(1,q.rows*q.cols);q.pages=max(1,(n+q.capacity-1)/q.capacity);
    q.h=min(available,24+q.rows*q.step+light+(q.pages>1?72:0));
    if(edge==0)q.y=root_h-thick-q.h;
    else if(edge==1)q.y=thick;
    return q;
}
static QuickLayout quick_geometry(Shell *s){
    QuickItem items[12];int n=quick_items(s,items);
    QuickLayout q=quick_layout(s,n);
    quick_page_max=q.pages-1;quick_page=clamp(quick_page,0,quick_page_max);
    if(q.w!=overlay_w||q.h!=overlay_h||q.x!=overlay_x||q.y!=overlay_y){
        overlay_w=q.w;overlay_h=q.h;overlay_y=q.y;overlay_x=q.x;
        XMoveResizeWindow(s->d,overlay,q.x,q.y,(unsigned)q.w,(unsigned)q.h);
    }
    return q;
}
static struct {int action,arg,icon,found;bool on,enabled,focused;char tag[96],label[256];} quick_cache[12];
static void quick_render(Shell *s,bool force){
    if(!s->quick)return;
    QuickLayout layout=quick_geometry(s);
    int saved=s->target_count;Target old[TARGET_LIMIT];memcpy(old,s->targets,(size_t)saved*sizeof(Target));s->target_count=0;
    int w=overlay_w,edge=quick_edge(s);ku_target(&s->ui,overlay);
    static int pw,ph,pp=-1,pt=-1,pfont,pc,ps,pd,pe,pn,pl=-1,pf=-1;static bool slider_enabled;
    QuickItem items[12];int n=quick_items(s,items),cols=layout.cols;
    force|=pw!=w||ph!=overlay_h||pp!=quick_page||pt!=s->theme||pfont!=s->font_percent||pc!=cols||ps!=layout.step||pd!=layout.diam||pe!=edge||pn!=n;
    pw=w;ph=overlay_h;pp=quick_page;pt=s->theme;pfont=s->font_percent;pc=cols;ps=layout.step;pd=layout.diam;pe=edge;pn=n;
    if(force){ku_clear(&s->ui,(KuRect){0,0,w,overlay_h});
    ku_surface(&s->ui,(KuRect){0,0,w,overlay_h},24,KU_PAPER,KU_CONTROL,2);
    /* Square the attached edge and erase its seam. The opposite corners stay rounded. */
    if(edge==0||edge==1)ku_surface(&s->ui,(KuRect){2,edge==1?0:overlay_h-24,w-4,24},0,KU_PAPER,KU_PAPER,0);
    else ku_surface(&s->ui,(KuRect){edge==2?0:w-24,2,24,overlay_h-4},0,KU_PAPER,KU_PAPER,0);
    }
    int cell=(w-48)/cols,y=12,rows=layout.rows;
    int step=layout.step,diam=min(layout.diam,max(1,cell-8));
    for(int i=0;i<layout.capacity&&i+quick_page*layout.capacity<n;i++){
        int yy=y+(i/cols)*step,x=24+(i%cols)*cell;
        if(yy+step>overlay_h)break;
        QuickItem *q=&items[i+quick_page*layout.capacity];KuRect r={x+4,yy,cell-8,step};
        KuRect circle={x+(cell-diam)/2,yy,diam,diam};
        Icon *cached=icon_get(s,q->tag);int found=cached?cached->found:-1;bool focused=flags(s)!=0;
        if(force||quick_cache[i].action!=q->action||quick_cache[i].arg!=q->arg||quick_cache[i].icon!=(int)q->icon||quick_cache[i].found!=found||quick_cache[i].on!=q->on||quick_cache[i].enabled!=q->enabled||quick_cache[i].focused!=focused||strcmp(quick_cache[i].tag,q->tag)||strcmp(quick_cache[i].label,q->label)){
        if(!force)ku_clear(&s->ui,(KuRect){x,yy-4,cell,step});
        quick_cache[i].action=q->action;quick_cache[i].arg=q->arg;quick_cache[i].icon=q->icon;quick_cache[i].found=found;quick_cache[i].on=q->on;quick_cache[i].enabled=q->enabled;quick_cache[i].focused=focused;
        snprintf(quick_cache[i].tag,sizeof quick_cache[i].tag,"%s",q->tag);snprintf(quick_cache[i].label,sizeof quick_cache[i].label,"%s",q->label);
        KuColor bg=q->on?(s->theme==2?KU_INK:KU_SURFACE):KU_PAPER;
        KuColor fg=q->on&&s->theme==2?KU_PAPER:KU_INK;
        if(!q->enabled){bg=KU_SURFACE;fg=KU_DISABLED;}
        if(flags(s))ku_surface(&s->ui,(KuRect){circle.x-4,circle.y-4,diam+8,diam+8},(diam+8)/2,KU_PAPER,KU_INK,2);
        ku_surface(&s->ui,circle,diam/2,bg,KU_CONTROL,2);
        int icon_size=min(40,diam-8);
        themed_icon(s,(KuRect){circle.x+(diam-icon_size)/2,circle.y+(diam-icon_size)/2,icon_size,icon_size},q->tag,q->icon,bg,fg);
        ku_text(&s->ui,(KuRect){x+4,yy+diam+4,cell-8,24},KU_META,q->enabled?KU_INK:KU_MUTED,q->label,true);
        }
        target_enabled(s,r,q->action,q->arg,q->enabled);
    }
    y+=rows*step;
    if(layout.light&&y+108<=overlay_h-(layout.pages>1?72:0)){
        bool enabled=s->light_can_set&&!light_busy(s);
        int value=slider_value(overlay,LIGHT,s->light_enabled>=0?s->light_level:s->light);
        int focus=flags(s)!=0;KuRect track={24,y+44,w-48,64};
        if(force||pl!=value||slider_enabled!=enabled||pf!=focus){
        if(!force)ku_clear(&s->ui,(KuRect){24,y,w-48,108});
        pl=value;slider_enabled=enabled;pf=focus;
        char label[16];snprintf(label,sizeof label,"%d%%",value);
        text(s,(KuRect){24,y,w-144,40},KU_BODY,KU_INK,_("Brightness"));
        ku_text(&s->ui,(KuRect){w-120,y,96,40},KU_BODY,KU_INK,label,true);
        ku_slider(&s->ui,track,value,100,enabled?flags(s):KU_UNAVAILABLE);}

        target_enabled(s,track,LIGHT,0,enabled);
    }
    if(layout.pages>1&&overlay_h>=64){
        int py=overlay_h-68;KuRect r={24,py,w-48,64};
        if(force)ku_pagination(&s->ui,r,quick_page,layout.pages,0);
        if(quick_page>0)target(s,(KuRect){24,py,64,64},PREV,0);
        if(quick_page<quick_page_max)target(s,(KuRect){w-88,py,64,64},NEXT,0);
    }
    noverlay=min(s->target_count,32);memcpy(overlay_targets,s->targets,(size_t)noverlay*sizeof(Target));
    s->target_count=saved;memcpy(s->targets,old,(size_t)saved*sizeof(Target));
}
static void quick_draw(Shell *s){quick_render(s,true);}
static void quick_update(Shell *s){quick_render(s,false);}
static void apply_theme(Shell *s){ku_theme(&s->ui,s->theme);}
/* Stacked edge reservations use the distance from the physical edge. */
static void dock(Shell *s,Window win,int edge,int thickness,int enabled){
    int x=margins[2],y=margins[1],w=max(1,root_w-margins[2]-margins[3]),h=max(1,root_h-margins[0]-margins[1]);
    if(edge==0){y=root_h-margins[0]-thickness;h=thickness;}
    else if(edge==1){y=margins[1];h=thickness;}
    else if(edge==2){x=margins[2];w=thickness;}
    else{x=root_w-margins[3]-thickness;w=thickness;}
    XSizeHints hints={0};hints.flags=USPosition|PPosition|PSize|PWinGravity;
    hints.x=x;hints.y=y;hints.width=w;hints.height=h;hints.win_gravity=NorthWestGravity;
    XSetWMNormalHints(s->d,win,&hints);
    unsigned long strut[12]={0};
    if(enabled&&!panel_mode){
        margins[edge]+=thickness;
        int idx=edge==0?3:edge==1?2:edge==2?0:1;
        strut[idx]=(unsigned long)margins[edge];
        int off=4+2*idx;
        strut[off]=(unsigned long)(edge<2?x:y);
        strut[off+1]=(unsigned long)(edge<2?x+w-1:y+h-1);
    }
    /* Publish the reservation before asking the WM to place the client. */
    cardinals(s,win,atom(s,"_NET_WM_STRUT_PARTIAL"),strut,12);
    cardinals(s,win,atom(s,"_NET_WM_STRUT"),strut,4);
    XMoveResizeWindow(s->d,win,x,y,(unsigned)max(1,w),(unsigned)max(1,h));
    if(enabled&&!panel_mode&&!fullscreen_active)XMapWindow(s->d,win);else XUnmapWindow(s->d,win);
}
static void geometry(Shell *s){
    slider_cancel(s);tab_cancel();
    XWindowAttributes a;
    if(!XGetWindowAttributes(s->d,s->root,&a))return;
    if(modal&&(a.width!=modal_w||a.height!=modal_h))modal_close(s);
    if(s->quick&&(a.width!=root_w||a.height!=root_h))quick_close(s,true);
    root_w=a.width;root_h=a.height;
    if(s->blank.window)XMoveResizeWindow(s->d,s->blank.window,0,0,(unsigned)max(1,root_w),(unsigned)max(1,root_h));
    memset(margins,0,sizeof margins);
    /* Horizontal docks own all corners, independently of type or order.
       On the same edge status is outermost, then navigation, then tabs. */
    Window windows[]={s->top,s->bottom,tabs_dock};
    int edges[]={s->status_position<0?(s->panel_position==1?0:1):s->status_position,s->panel_position,s->tabs_position};
    int thick[]={status_thickness(s),s->panel_height,s->tabs_height};
    int enabled[]={s->status_visible,s->panel_visible,s->tabs_visible};
    for(int pass=0;pass<2;pass++)for(int i=0;i<3;i++)if((edges[i]>=2)==pass)
        dock(s,windows[i],edges[i],thick[i],enabled[i]);
    if(!has_atom(s,s->root,atom(s,"_NET_SUPPORTED"),atom(s,"_NET_WM_STATE_MAXIMIZED_VERT"))){
        XMoveResizeWindow(s->d,s->win,margins[2],margins[1],(unsigned)max(1,root_w-margins[2]-margins[3]),(unsigned)max(1,root_h-margins[0]-margins[1]));
    }
    if(XGetWindowAttributes(s->d,s->win,&a)){s->w=a.width;s->h=a.height;s->body_h=a.height;}
    quick_geometry(s);
    s->dirty=1;s->damage=(KuRect){0};
}
/* One filtered snapshot, one temporary server pixmap. No compositing loop.
 * Cut the visible status dock out of the backdrop, keeping it live and sharp. */
static bool quick_background(Shell *s){
    Pixmap bg=kv_screen_backdrop(s->d,s->root);
    quick_backdrop=create_window(s,1,root_w,root_h);
    if(!quick_backdrop){if(bg)XFreePixmap(s->d,bg);return false;}
    XStoreName(s->d,quick_backdrop,"Kaarne Quick Backdrop");
    if(bg){XSetWindowBackgroundPixmap(s->d,quick_backdrop,bg);XFreePixmap(s->d,bg);}
    else XSetWindowBackground(s->d,quick_backdrop,gray[12]);
    bool raise_status=false;
    if(s->status_visible&&!panel_mode&&!fullscreen_active){
        XWindowAttributes a;Window child;int x,y,ev,err;
        if(XGetWindowAttributes(s->d,s->top,&a)&&a.map_state==IsViewable&&
           XTranslateCoordinates(s->d,s->top,s->root,0,0,&x,&y,&child)){
            if(XShapeQueryExtension(s->d,&ev,&err)){
                int l=clamp(x,0,root_w),t=clamp(y,0,root_h);
                int r=clamp(x+a.width,l,root_w),b=clamp(y+a.height,t,root_h);
                XRectangle rect[4];int n=0;
                if(t)rect[n++]=(XRectangle){0,0,(unsigned short)root_w,(unsigned short)t};
                if(b<root_h)rect[n++]=(XRectangle){0,(short)b,(unsigned short)root_w,(unsigned short)(root_h-b)};
                if(l&&b>t)rect[n++]=(XRectangle){0,(short)t,(unsigned short)l,(unsigned short)(b-t)};
                if(r<root_w&&b>t)rect[n++]=(XRectangle){(short)r,(short)t,(unsigned short)(root_w-r),(unsigned short)(b-t)};
                XShapeCombineRectangles(s->d,quick_backdrop,ShapeBounding,0,0,rect,n,ShapeSet,Unsorted);
            }else raise_status=true;
        }
    }
    XMapRaised(s->d,quick_backdrop);
    if(raise_status)XRaiseWindow(s->d,s->top);
    return true;
}
static void quick_close(Shell *s,bool restore_focus){
    if(!s->quick&&!quick_backdrop)return;
    slider_cancel(s);s->quick=0;quick_outside_pressed=false;
    XUnmapWindow(s->d,overlay);
    if(quick_backdrop){XDestroyWindow(s->d,quick_backdrop);quick_backdrop=None;}
    ku_cancel(&s->input);pressed_window=None;s->input.focus=quick_previous_target;
    draw_panels(s,1,0);
    if(restore_focus){
        Window w=quick_previous_focus;XWindowAttributes a;
        if(w&&w!=PointerRoot&&w!=overlay&&XGetWindowAttributes(s->d,w,&a)&&a.map_state==IsViewable)
            XSetInputFocus(s->d,w,RevertToPointerRoot,CurrentTime);
        else {w=active_window(s);if(w&&XGetWindowAttributes(s->d,w,&a)&&a.map_state==IsViewable)XSetInputFocus(s->d,w,RevertToPointerRoot,CurrentTime);}
    }
    quick_previous_focus=None;quick_previous_target=0;s->dirty=1;s->damage=(KuRect){0};
}
static void show_quick(Shell *s){
    if(s->quick){quick_close(s,true);return;}
    if(modal||session_suspending||s->blank.window||s->confirm||*s->message)return;
    slider_cancel(s);tab_cancel();
    int revert;XGetInputFocus(s->d,&quick_previous_focus,&revert);
    quick_previous_target=s->input.focus;
    if(!quick_background(s))return;
    s->quick=1;s->input.focus=0;quick_page=0;ssid_due=0;
    sample(s);quick_geometry(s);draw_panels(s,1,0);
    XMapRaised(s->d,overlay);XSetInputFocus(s->d,overlay,RevertToPointerRoot,CurrentTime);quick_draw(s);
    ku_cancel(&s->input);
}
static void snapshot_clear(void){
    for(int i=0;i<snapshot_count;i++)free(snapshot[i].id);
    free(snapshot);snapshot=NULL;snapshot_count=0;
}
static int begin_edit(Shell *s){
    snapshot_clear();
    if(s->slot_count){
        snapshot=calloc((size_t)s->slot_count,sizeof *snapshot);
        if(!snapshot)return 0;
        for(int i=0;i<s->slot_count;i++){
            snapshot[i]=s->slots[i];
            if(snapshot[i].id&&!(snapshot[i].id=strdup(snapshot[i].id))){snapshot_clear();return 0;}
            snapshot_count++;
        }
    }
    editing=1;s->edit_slot=-1;return 1;
}
static void cancel_edit(Shell *s){
    for(int i=0;i<s->slot_count;i++)free(s->slots[i].id);
    if(s->slot_count)memset(s->slots,0,(size_t)s->slot_count*sizeof(Slot));
    if(snapshot_count)memcpy(s->slots,snapshot,(size_t)snapshot_count*sizeof(Slot));
    s->slot_count=snapshot_count;
    free(snapshot);snapshot=NULL;snapshot_count=0;editing=0;s->edit_slot=-1;slots_index(s);
}
static unsigned long monotonic_ms(void);
static void query_tether(Shell *s,const char *op){
    bool status=!strcmp(op,"status");
    const char *helper=getenv("KAARNE_TETHER_COMMAND");if(!helper||!*helper)return;
    if(s->job.kind==2)job_cancel(s);
    if(s->job.fd>=0&&status){tether_refresh=true;return;}
    if(!tether_command(s,helper,op)){snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));return;}
    tether_refresh=false;
    s->tether_state=2;
    if(!status)tether_retry_until=monotonic_ms()+45000ul;
}
static void history_push(int view){
    if(history_count==(int)(sizeof history/sizeof history[0])){
        memmove(history,history+1,sizeof history-sizeof history[0]);history_count--;
    }
    history[history_count++]=view;
}
static bool navigation_busy(Shell *s){return (s->view==SHORTCUT&&s->job.kind==6)||s->settings_job.kind==KS_WRITE_JOB||(s->extensions&&s->extensions->restart_pending);}
static void go(Shell *s,int view){
    if(view!=s->view&&navigation_busy(s))return;
    slider_cancel(s);
    if(s->quick)show_quick(s);
    if(editing&&view!=EDIT){cancel_edit(s);}
    if(view==EDIT&&!editing&&!begin_edit(s)){snprintf(s->message,sizeof s->message,"%s",_("Not enough memory"));s->dirty=1;s->damage=(KuRect){0};return;}
    bool same=view==s->view,returning=false;
    if(view<=WINDOWS)history_count=0;
    if(!same){
        if(s->view==FOLDER_PICK){
            memcpy(s->query,picker_saved_query,sizeof s->query);s->category=picker_saved_category;
            ku_edit_init(&s->edit,s->query,sizeof s->query);
        }
        if(view==FOLDER_PICK){
            memcpy(picker_saved_query,s->query,sizeof picker_saved_query);picker_saved_category=s->category;
            s->query[0]=0;s->category=0;ku_edit_init(&s->edit,s->query,sizeof s->query);
            view_pages[FOLDER_PICK]=0;view_focus[FOLDER_PICK]=0;
        }
        if(!navigating_back&&s->view==APPS&&view==CATEGORIES){
            bool has_parent=false;for(int i=0;i<history_count;i++)if(history[i]==CATEGORIES)has_parent=true;
            if(!has_parent){
                memcpy(category_saved_query,s->query,sizeof category_saved_query);
                category_saved_category=s->category;category_saved_page=s->app_page;category_origin_saved=true;
            }
        }
        if(s->view==SHORTCUT&&s->job.kind==5)job_cancel(s);
        view_pages[s->view]=s->app_page;view_focus[s->view]=s->input.focus;
        if(view>WINDOWS){
            int ancestor=history_count-1;
            while(ancestor>=0&&history[ancestor]!=view)ancestor--;
            if(ancestor>=0){history_count=ancestor;returning=true;}
            else history_push(s->view);
        }
    }
    if(!same&&s->view==EXT_SETTINGS_VIEW&&s->extensions){if(extension_busy(s)&&(s->settings_job.kind==KS_READ_JOB||s->settings_job.kind==KS_FILE_JOB))settings_job_cancel(s);ks_unload(extension_page(s));s->extensions->edit_field=-1;}
    edit_keyboard(s,0);s->confirm=0;s->message[0]=0;s->previous=s->view;s->view=view;
    if(!same){s->app_page=view_pages[view];s->input=(KuInput){.focus=view_focus[view]};}
    dropdown=0;ku_cancel(&s->input);
    if(view==HOME||view==STATUS){sample(s);draw_panels(s,1,0);sample_resources();}
    if(view==WIDGETS){sample_resources();read_windows(s);}
    if(view==POWER_SETTINGS||view==DISPLAY_SETTINGS||view==NETWORK_SETTINGS){if(view==NETWORK_SETTINGS)ssid_due=0;sample(s);draw_panels(s,1,0);}
    if(view==USB_SETTINGS){s->tether_state=-1;tether_retry_until=monotonic_ms()+45000ul;query_tether(s,"status");}
    else{tether_refresh=false;tether_retry_at=0;tether_retry_until=0;}
    if(view==APPS&&s->watch<0)s->need_catalog=1;
    if(view==PAGES&&!same&&!returning&&s->previous!=RENAME)selected_page=s->page;
    activate(s,s->win);s->dirty=1;s->damage=(KuRect){0};draw_panels(s,0,1);
}
static void cancel_extension_edit(Shell *s){
    KsPage *p=extension_page(s);int i=s->extensions?s->extensions->edit_field:-1;
    if(p&&p->autosave&&i>=0&&i<p->count){KsField *f=&p->fields[i];
        if(f->type==KS_TEXT||f->type==KS_FILE)snprintf(f->input,KS_VALUE,"%s",f->status);
        else if(f->type==KS_SECRET)ks_clear_input(p);
    }
}
static void back_to(Shell *s,int fallback){
    if(navigation_busy(s))return;
    if(s->view==EXT_SETTINGS_VIEW&&s->extensions&&s->extensions->edit_field!=-1){cancel_extension_edit(s);s->extensions->edit_field=-1;edit_keyboard(s,0);s->input=(KuInput){0};s->dirty=1;s->damage=(KuRect){0};return;}
    if(s->view==EXT_SETTINGS_VIEW&&s->extensions&&s->extensions->gesture_key>=0){s->extensions->gesture_key=-1;s->app_page=s->extensions->return_page;s->input=(KuInput){0};s->dirty=1;s->damage=(KuRect){0};return;}
    if(s->view==EXT_SETTINGS_VIEW&&s->extensions&&s->extensions->choice>=0){if(s->settings_job.kind==KS_FILE_JOB)settings_job_cancel(s);KsPage *p=extension_page(s);if(p&&s->extensions->choice<p->count)ks_file_close(&p->fields[s->extensions->choice]);edit_keyboard(s,0);s->extensions->edit_field=-1;s->extensions->choice=-1;s->app_page=s->extensions->return_page;s->input=(KuInput){0};s->dirty=1;s->damage=(KuRect){0};return;}
    if(s->view==EXT_SETTINGS_VIEW&&s->extensions){
        KsPage *p=extension_page(s);int parent=p?ks_find(s->extensions,p->parent):-1;
        if(parent>=0){
            if((s->settings_job.kind==KS_READ_JOB||s->settings_job.kind==KS_FILE_JOB))settings_job_cancel(s);
            ks_unload(p);s->extensions->read_value[0]=0;s->extensions->current=parent;s->extensions->edit_field=s->extensions->choice=s->extensions->gesture_key=-1;
            s->extensions->pages[parent]->refresh=!s->extensions->pages[parent]->section;
            s->app_page=s->extensions->parent_pages[parent];s->input=(KuInput){0};s->dirty=1;s->damage=(KuRect){0};return;
        }
    }
    int origin=s->view,v=history_count?history[--history_count]:fallback;
    int n=history_count,selected=selected_page;
    navigating_back=true;go(s,v);navigating_back=false;history_count=n;
    if(v==PAGES)selected_page=selected;
    if(v==APPS&&origin==CATEGORIES&&category_origin_saved){
        memcpy(s->query,category_saved_query,sizeof s->query);s->category=category_saved_category;
        ku_edit_init(&s->edit,s->query,sizeof s->query);s->app_page=category_saved_page;
        category_origin_saved=false;
    }
}
static void open_catalog(Shell *s){
    if(navigation_busy(s))return;
    view_pages[APPS]=0;view_focus[APPS]=0;go(s,APPS);
    s->category=0;s->query[0]=0;ku_edit_init(&s->edit,s->query,sizeof s->query);
    s->app_page=0;s->input.focus=0;
}
static void close_dropdown(Shell *s){
    dropdown=0;ku_cancel(&s->input);s->input.focus=dropdown_focus;
    s->dirty=1;s->damage=(KuRect){0};
}
static void spawn_command(Shell *s,const char *file,const char *arg){
    if(!file||!*file)return;
    pid_t p=fork();
    if(p==0){sigset_t empty;sigemptyset(&empty);sigprocmask(SIG_SETMASK,&empty,NULL);
        if(arg)execlp(file,file,arg,(char *)NULL);else execlp(file,file,(char *)NULL);_exit(127);}
    if(p<0)snprintf(s->message,sizeof s->message,"%s",_("Unable to start command"));
}
static void open_extension(Shell *s,int page){
    if(!s->extensions||page<0||page>=s->extensions->count||navigation_busy(s))return;
    if(extension_busy(s)&&(s->settings_job.kind==KS_READ_JOB||s->settings_job.kind==KS_FILE_JOB))settings_job_cancel(s);
    if(s->view==EXT_SETTINGS_VIEW&&s->extensions->current>=0)s->extensions->parent_pages[s->extensions->current]=s->app_page;
    ks_unload(extension_page(s));
    if(s->view!=EXT_SETTINGS_VIEW)go(s,EXT_SETTINGS_VIEW);
    s->extensions->read_value[0]=0;s->extensions->current=page;s->extensions->choice=s->extensions->edit_field=s->extensions->gesture_key=-1;s->extensions->filter[0]=0;
    s->extensions->pages[page]->refresh=!s->extensions->pages[page]->section;
    s->app_page=0;s->input=(KuInput){0};s->dirty=1;s->damage=(KuRect){0};
}
static void open_slot(Shell *s,const char *slot){
    int page=ks_slot(s->extensions,slot);
    if(page>=0)open_extension(s,page);
    else {snprintf(s->message,sizeof s->message,"%s",_("System action unavailable"));s->dirty=1;s->damage=(KuRect){0};}
}
static void platform(Shell *s,const char *op,const char *value){
    const char *helper=getenv("KAARNE_PLATFORM");
    if(custom_platform&&!provider_supports(op)&&strcmp(op,"button-action"))
        helper="/usr/libexec/kaarne/platform";
    if(!helper||!*helper){snprintf(s->message,sizeof s->message,"%s",_("System action unavailable"));return;}
    if(s->job.kind==1){job_cancel(s);s->need_catalog=1;}
    else if(s->job.kind==2||s->job.kind==10||s->job.kind==11||s->job.kind==KA_BANNER_JOB)job_cancel(s);
    if(!run_command(s,helper,op,value))snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
}
static void request_sleep(Shell *s,bool idle){
    if(!can_sleep())return;
    if(!s->sleep_mode){platform(s,idle?"suspend-idle":"suspend",NULL);return;}
    if(!(sleep_modes()&(1u<<s->sleep_mode))){
        if(!idle){snprintf(s->message,sizeof s->message,"%s",_("Saved sleep mode unavailable"));s->dirty=1;s->damage=(KuRect){0};}
        return; /* Never silently suspend in a different mode. */
    }
    platform(s,idle?"suspend-idle":"suspend",s->sleep_mode==1?"s2idle":"deep");
}
/* glibc may cache a timezone loaded from /etc/localtime. Use its current
 * zoneinfo target after a successful system write, without restarting X11. */
static void refresh_timezone(void){
    char *path=realpath("/etc/localtime",NULL);
    if(path&&strncmp(path,"/usr/share/zoneinfo/",20)==0)setenv("TZ",path+20,1);
    free(path);tzset();
}
static unsigned long monotonic_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned long)t.tv_sec*1000ul+(unsigned long)t.tv_nsec/1000000ul;}
static void mark_hidden(Shell *s,int app,int state){
    if(app<0||app>=s->app_count)return;
    const char *id=s->apps[app].id;int i;
    for(i=0;i<s->slot_count;i++)if(s->slots[i].id&&!strcmp(s->slots[i].id,id))break;
    if(i==s->slot_count){if(i>=SLOT_LIMIT||!slots_reserve(s,i+1))return;s->slots[i].id=strdup(id);if(!s->slots[i].id)return;s->slot_count++;}
    s->slots[i].state=state;s->slots[i].folder=0;slots_index(s);config_save(s);
}
static int light_requested=-1,light_toggle_pending=-1;
static unsigned long light_next;
static int light_current(Shell *s){return s->light_enabled>=0?s->light_level:s->light;}
static bool light_busy(Shell *s){return s->light_job.kind==KA_LIGHT_TOGGLE_JOB||light_toggle_pending>=0||s->job.kind==7||s->job.kind==8||s->job.kind==9;}
static void light_queue(Shell *s,int level){
    if(!s->light_can_set||light_busy(s)||session_suspending)return;
    light_requested=clamp(level,s->light_enabled>=0?1:0,100);
}
static void light_tick(Shell *s){
    if(session_suspending){light_requested=light_toggle_pending=-1;return;}
    if(s->settings_job.kind==KS_WRITE_JOB||s->light_job.fd>=0||s->job.kind==8||s->job.kind==9||s->job.kind==7)return;
    const char *helper=getenv("KAARNE_PLATFORM");
    const char *op=light_toggle_pending>=0?(light_toggle_pending?"light-on":"light-off"):(s->light_enabled>=0?"light-level":"frontlight");
    if(custom_platform&&!provider_supports(op))helper="/usr/libexec/kaarne/platform";
    if(!helper||!*helper){light_requested=light_toggle_pending=-1;return;}
    if(light_toggle_pending>=0){
        int on=light_toggle_pending;light_toggle_pending=-1;light_requested=-1;
        if(!run_command(s,helper,on?"light-on":"light-off",NULL))snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
        s->dirty=1;s->damage=(KuRect){0};return;
    }
    if(light_requested<0||monotonic_ms()<light_next)return;
    int level=light_requested;light_requested=-1;
    if(level==light_current(s))return;
    char value[16];snprintf(value,sizeof value,"%d",level);
    if(!run_command(s,helper,s->light_enabled>=0?"light-level":"frontlight",value))snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
    light_next=monotonic_ms()+80;
}
static int light_wait(Shell *s){
    if(session_suspending||s->settings_job.kind==KS_WRITE_JOB||s->light_job.fd>=0||s->job.kind==7||s->job.kind==8||s->job.kind==9)return -1;
    if(light_toggle_pending>=0)return 0;
    if(light_requested<0)return -1;
    unsigned long now=monotonic_ms();return light_next<=now?0:(int)(light_next-now);
}
static int range_maximum(int action){
    return action==LIGHT?100:action==TAB_SIZE?120:action==NAV_SIZE?88:action==TAB_HOLD?4700:action==STATUS_SIZE?72:35;
}
static int range_current(Shell *s,int action){
    return action==LIGHT?light_current(s):action==TAB_SIZE?s->tabs_height-24:action==NAV_SIZE?s->panel_height-24:action==TAB_HOLD?s->tabs_hold-300:action==STATUS_SIZE?s->status_extra+40:s->font_percent-85;
}
static void commit_slider(Shell *s,int action,int value){
    if(action==FONT_SCALE){
        value=clamp(value,0,35)+85;
        if(value!=s->font_percent){s->font_percent=value;ku_font_scale(&s->ui,value);panels(s);config_save(s);}
    }else if(action==TAB_SIZE||action==NAV_SIZE||action==TAB_HOLD||action==STATUS_SIZE){
        if(action==TAB_SIZE)s->tabs_height=24+clamp(value,0,120);
        if(action==NAV_SIZE)s->panel_height=24+clamp(value,0,88);
        if(action==TAB_HOLD)s->tabs_hold=300+clamp(value,0,4700);
        if(action==STATUS_SIZE)s->status_extra=clamp(value,0,72)-40;
        if(action!=TAB_HOLD)geometry(s);
        config_save(s);
    }else if(action==LIGHT&&!light_busy(s)&&s->light_can_set){
        value=clamp(value,s->light_enabled>=0?1:0,100);
        light_queue(s,value);
    }
    s->dirty=1;s->damage=(KuRect){0};
}
static void extension_submit(Shell *s,int field){
    KsPage *p=extension_page(s);
    if(!p||!p->loaded||extension_busy(s)||p->refresh||s->lifecycle_job.fd>=0)return;
    if(field<0&&!ks_changed(p))return;
    if(field>=0&&(field>=p->count||p->fields[field].type!=KS_ACTION||!ks_interactive(p,field)||ks_changed(p)))return;
    if(!extension_command(s,KS_WRITE_JOB,s->extensions->current,field)){
        if(p->autosave)p->refresh=true;
        snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
    }
}
static void extension_save(Shell *s){
    KsPage *p=extension_page(s);
    if(!p||!p->autosave||!ks_changed(p)||p->refresh||extension_busy(s))return;
    if(*p->confirm){s->extensions->confirm_field=-1;s->confirm=6;}
    else extension_submit(s,-1);
}
static void action(Shell *s,int a,int arg,KuRect r,int x){
    switch(a){
    case WIFI_UI_OP:case WIFI_UI_PICK:{
        KsPage *p=extension_page(s);
        if(!p||strcmp(p->id,"kaarne.wifi")||!p->loaded||p->refresh||extension_busy(s)||p->count!=4)break;
        if(a==WIFI_UI_OP&&arg>=1&&arg<=3){p->fields[3].draft=arg;ks_apply_conditions(p);extension_submit(s,-1);}
        else if(a==WIFI_UI_PICK&&arg>0&&ks_valid(&p->fields[1],arg)){
            p->fields[1].draft=arg;p->fields[3].draft=1;ks_apply_conditions(p);
            s->app_page=0;s->extensions->edit_field=-1;
        }
        break;}
    case EXT_OPEN:open_extension(s,arg);break;
    case EXT_TEXT:{
        KsPage *p=extension_page(s);if(!p||!p->loaded||p->refresh||extension_busy(s)||arg<0||arg>=p->count||!ks_interactive(p,arg))break;
        KsField *f=&p->fields[arg];if(f->type!=KS_TEXT&&f->type!=KS_FILE&&f->type!=KS_SECRET&&f->type!=KS_NUMBER)break;
        if(s->extensions->edit_field==arg)break;
        if(f->type==KS_NUMBER)snprintf(f->input,KS_VALUE,"%d",f->draft);
        if(!ku_edit_init(&s->form_edit,f->input,KS_VALUE))break;
        s->extensions->edit_field=arg;edit_keyboard(s,1);if(s->ic)XSetICFocus(s->ic);break;}
    case EXT_TEXT_DONE:if(s->extensions){
        KsPage *p=extension_page(s);int i=s->extensions->edit_field;
        if(p&&i>=0&&i<p->count&&p->fields[i].type==KS_NUMBER){
            KsField *f=&p->fields[i];char *end;long n=strtol(f->input,&end,10);
            if(!*f->input||*end||n< -1000000||n>1000000||!ks_valid(f,(int)n)){snprintf(s->message,sizeof s->message,"%s",_("Invalid value"));break;}
            f->draft=(int)n;
        }
        s->extensions->edit_field=-1;edit_keyboard(s,0);s->input=(KuInput){0};
        if(i>=0)extension_save(s);
    }break;
    case EXT_FILE:{
        KsPage *p=extension_page(s);KsCatalog *c=s->extensions;
        if(!p||!p->loaded||extension_busy(s)||arg<0||arg>=p->count||!ks_interactive(p,arg)||p->fields[arg].type!=KS_FILE)break;
        const char *home=getenv("HOME");if(!home||home[0]!='/'||strlen(home)>=sizeof c->directory)home="/";
        snprintf(c->directory,sizeof c->directory,"%s",home);size_t len=strlen(c->directory);
        while(len>1&&c->directory[len-1]=='/')c->directory[--len]=0;
        if(!extension_file_command(s,c->current,arg,c->directory)){snprintf(s->message,sizeof s->message,"%s",_("Unable to open directory"));break;}
        c->choice=arg;c->filter[0]=0;c->return_page=s->app_page;s->app_page=0;s->input=(KuInput){0};break;}
    case EXT_FILTER:if(s->extensions&&s->extensions->choice>=0){
        if(s->extensions->edit_field==-2)break;
        if(!ku_edit_init(&s->form_edit,s->extensions->filter,sizeof s->extensions->filter))break;
        s->extensions->edit_field=-2;edit_keyboard(s,1);if(s->ic)XSetICFocus(s->ic);
    }break;
    case EXT_GESTURE:if(s->extensions&&arg>=0&&arg<32){
        if(s->extensions->gesture_key==arg){back_to(s,HOME);break;}
        s->extensions->gesture_key=arg;s->extensions->return_page=s->app_page;s->app_page=0;s->input=(KuInput){0};
    }break;
    case EXT_GESTURE_PICK:if(s->extensions&&s->extensions->gesture_key>=0&&s->extensions->gesture_key<32&&arg>=0&&arg<3){
        s->extensions->gestures[s->extensions->gesture_key]=(unsigned char)arg;s->extensions->gesture_key=-1;s->app_page=s->extensions->return_page;s->input=(KuInput){0};
    }break;
    case EXT_REFRESH:{KsPage *p=extension_page(s);if(p&&!extension_busy(s))p->refresh=true;break;}
    case EXT_CHOICE:{KsPage *p=extension_page(s);if(p&&p->loaded&&!p->refresh&&!extension_busy(s)&&arg>=0&&arg<p->count&&ks_interactive(p,arg)&&p->fields[arg].type==KS_CHOICE){if(s->extensions->choice==arg){edit_keyboard(s,0);s->extensions->edit_field=-1;back_to(s,HOME);break;}s->extensions->choice=arg;s->extensions->filter[0]=0;s->extensions->return_page=s->app_page;s->app_page=0;s->input=(KuInput){0};}break;}
    case EXT_DIRECT_OPTION:
        if(!s->extensions)break;
        s->extensions->choice=arg/KS_OPTIONS;s->extensions->return_page=s->app_page;arg%=KS_OPTIONS;
        /* fall through */
    case EXT_OPTION:{KsPage *p=extension_page(s);int i=s->extensions?s->extensions->choice:-1;
        if(p&&p->loaded&&!extension_busy(s)&&i>=0&&i<p->count&&p->fields[i].type==KS_FILE){
            KsField *f=&p->fields[i];KsCatalog *c=s->extensions;
            if(arg<0||arg>=f->option_count)break;
            char selected[KS_VALUE];snprintf(selected,sizeof selected,"%s",f->options[arg].id);
            edit_keyboard(s,0);c->edit_field=-1;c->filter[0]=0;s->input=(KuInput){0};
            if(f->options[arg].directory){
                if(extension_file_command(s,c->current,i,selected)){s->app_page=0;}
                else snprintf(s->message,sizeof s->message,"%s",_("Unable to open directory"));
            }else{snprintf(f->input,KS_VALUE,"%s",selected);ks_file_close(f);c->choice=-1;s->app_page=c->return_page;extension_save(s);}
            break;
        }
if(p&&p->loaded&&!extension_busy(s)&&i>=0&&i<p->count&&ks_interactive(p,i)&&ks_valid(&p->fields[i],arg)){if(p->refresh_field==i+1&&p->fields[i].draft!=arg){
            if(ks_changed(p)){snprintf(s->message,sizeof s->message,"%s",_("Apply or refresh changes before switching selection"));if(a==EXT_DIRECT_OPTION)s->extensions->choice=-1;break;}
            snprintf(s->extensions->read_value,sizeof s->extensions->read_value,"%s",p->fields[i].options[arg].id);p->refresh=true;
        }
        p->fields[i].draft=arg;ks_apply_conditions(p);edit_keyboard(s,0);s->extensions->edit_field=-1;s->extensions->choice=-1;s->app_page=s->extensions->return_page;s->input=(KuInput){0};extension_save(s);}break;}
    case EXT_NUMBER:case EXT_SWITCH:{KsPage *p=extension_page(s);int i=a==EXT_NUMBER?arg/2:arg;if(p&&p->loaded&&!p->refresh&&!extension_busy(s)&&i>=0&&i<p->count&&ks_interactive(p,i)){KsField *f=&p->fields[i];int v=a==EXT_NUMBER?f->draft+(arg%2?f->step:-f->step):!f->draft;if(ks_valid(f,v)){f->draft=v;ks_apply_conditions(p);extension_save(s);}}break;}
    case EXT_APPLY:case EXT_INVOKE:{KsPage *p=extension_page(s);int field=a==EXT_APPLY?-1:arg;if(p&&p->loaded&&!p->refresh&&!extension_busy(s)){if(*p->confirm){s->extensions->confirm_field=field;s->confirm=6;}else extension_submit(s,field);}break;}
    case GO:if(arg==HOME&&s->view==HOME&&s->visible)s->page=s->start_page;if(arg==APPS)open_catalog(s);else if(arg==NETWORK_SETTINGS&&ks_slot(s->extensions,"wifi")>=0)open_slot(s,"wifi");else go(s,arg);break;
    case BACK:if(dropdown)close_dropdown(s);else back_to(s,HOME);break;
    case PREV:case NEXT:{int delta=a==NEXT?1:-1;if(s->quick){quick_page=clamp(quick_page+delta,0,quick_page_max);s->input.focus=0;quick_draw(s);return;}if(s->view==HOME||s->view==EDIT){s->page=clamp(s->page+delta,0,page_count(s)-1);if(!editing)config_save(s);}else s->app_page=clamp(s->app_page+delta,0,body_page_max);break;}
    case APP:{
        if(arg<0||arg>=s->app_count)break;
        unsigned long now=monotonic_ms();
        if(arg==last_app&&now-last_launch<1000)break;
        if(launch_app(s,arg)){last_app=arg;last_launch=now;}
        else snprintf(s->message,sizeof s->message,"%s",_("Application service is busy"));
        break;}
    case APP_MENU:if(arg>=0&&arg<s->app_count){menu_app=arg;snprintf(menu_id,sizeof menu_id,"%s",s->apps[arg].id);go(s,PROPERTIES);}break;
    case WINDOW:case CLOSE_WINDOW:{Window w=(Window)(uint32_t)arg;read_windows(s);for(int i=0;i<s->window_count;i++)if(s->windows[i]==w){if(a==WINDOW)activate(s,w);else close_window(s,w);break;}break;}
    case QUERY:
        if(arg==-1){s->query[0]=0;ku_edit_init(&s->edit,s->query,sizeof s->query);s->app_page=0;}
        else{
            if(r.w>64)s->edit.cursor=ku_field_cursor(&s->ui,r,s->edit.text,s->edit.cursor,keyboard,x);
            edit_keyboard(s,1);
        }
        if(s->ic)XSetICFocus(s->ic);
        break;
    case MODE:s->list=arg;s->app_page=0;break;
    case CATEGORY:{
        int n=history_count,origin=s->view;
        open_catalog(s);s->category=arg;history_count=n;history_push(origin);
        break;}
    case QUICK_OPEN:show_quick(s);break;
    case DISMISS:
        if(s->confirm==6&&s->extensions&&s->extensions->confirm_field<0){
            KsPage *p=extension_page(s);if(p&&p->autosave)p->refresh=true;
        }
        s->confirm=0;s->message[0]=0;break;
    case LOCK_SETTINGS:spawn_command(s,"/usr/bin/kaarne-lock-settings",NULL);break;
    case POWER_ACTION:if(arg==1){if(s->quick)show_quick(s);const char *p=lock_command();if(p)spawn_command(s,p,NULL);}else if(arg==7){request_sleep(s,false);}else s->confirm=arg-1;break;
    case IDLE_MINUTES:case IDLE_DIM_MINUTES:case IDLE_BLANK_MINUTES:case IDLE_OFF_MINUTES:idle_set_minutes(s,a,arg);break;
    case SLEEP_MODE:if(arg>=0&&arg<=2&&(!arg||(sleep_modes()&(1u<<arg)))){s->sleep_mode=arg;config_save(s);}break;
    case IDLE_DIM_PERCENT:if(arg>=1&&arg<=100){s->idle_dim_percent=arg;config_save(s);idle_configure(s);}break;
    case CONFIRM:
        if(s->confirm==1)platform(s,"reboot",NULL);
        else if(s->confirm==2)platform(s,"poweroff",NULL);
        else if(s->confirm==3&&pending_power>=0){
            if(page_remove(s,pending_power,page_size(s)))config_save(s);
        }else if(s->confirm==4&&current_folder>0&&current_folder<=FOLDER_LIMIT){
            for(int i=0;i<s->slot_count;i++)if(s->slots[i].folder==current_folder){
                if(s->slots[i].state==4)s->slots[i]=(Slot){0};else if(s->slots[i].state==3){s->slots[i].state=0;s->slots[i].folder=0;}
            }
            free(s->folder_names[current_folder-1]);s->folder_names[current_folder-1]=NULL;slots_index(s);config_save(s);back_to(s,HOME);
        }else if(s->confirm==5){logout_requested=true;s->running=0;}
        else if(s->confirm==6&&s->extensions)extension_submit(s,s->extensions->confirm_field);
        else if(s->confirm==7&&s->extensions){
            KsPage *p=extension_page(s);
            if(p&&p->restart_field&&!extension_busy(s)&&!extension_command(s,KS_WRITE_JOB,s->extensions->current,p->restart_field-1))
                snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));
        }
        s->confirm=0;break;
    case TOGGLE:
        if(arg==CFG_AUTO){s->auto_add=!s->auto_add;slots_reconcile(s);}
        else if(arg==CFG_LABELS)s->show_labels=!s->show_labels;
        else if(arg==CFG_PANEL){s->panel_visible=!s->panel_visible;geometry(s);}
        else if(arg==CFG_MEMORY)s->widget_mask^=1;
        else if(arg==CFG_DISK)s->widget_mask^=2;
        else if(arg>=164&&arg<=196){s->panel_height=arg-100;geometry(s);}
        else if(arg>=200&&arg<=203){s->panel_position=arg-200;geometry(s);}
        else if(arg==210){s->tabs_visible=!s->tabs_visible;geometry(s);}
        else if(arg>=220&&arg<=223){s->tabs_position=arg-220;tab_offset=0;geometry(s);}
        else if(arg>=230&&arg<=232){s->tabs_height=64+(arg-230)*16;geometry(s);}
        else if(arg==240||arg==241)s->tabs_hold=clamp(s->tabs_hold+(arg==240?-100:100),300,2000);
        else if(arg==250){s->battery_label_visible=!s->battery_label_visible;draw_panels(s,1,0);}
        else if(arg==251){s->wifi_label_visible=!s->wifi_label_visible;draw_panels(s,1,0);}
        else if(arg>=260&&arg<=264){s->status_mask^=1<<(arg-260);draw_panels(s,1,0);}
        else if(arg>=270&&arg<=272){s->status_position=arg-271;geometry(s);panels(s);}
        else if(arg>=274&&arg<=275){s->status_position=arg-272;geometry(s);panels(s);}
        else if(arg==273){s->status_visible=!s->status_visible;geometry(s);panels(s);}
        draw_tabs(s);
        config_save(s);break;
    case SYSTEM_LANGUAGE:
        if((arg==0||arg==1)&&system_capability("KAARNE_SYSTEM_LOCALE_CONTROL"))platform(s,"locale",arg?"ru_RU.UTF-8":"en_US.UTF-8");
        break;
    case PANEL_EDGE:
        if(arg==-2){if(dropdown)close_dropdown(s);else{dropdown_focus=s->input.focus;dropdown=1;}}
        else if(arg>=-1&&arg<=3){
            if(s->view==STATUS_LABEL_SETTINGS)s->status_position=arg;
            else if(arg>=0&&s->view==TABS_SETTINGS){s->tabs_position=arg;tab_offset=0;}
            else if(arg>=0&&s->view==NAV_SETTINGS)s->panel_position=arg;
            close_dropdown(s);geometry(s);config_save(s);
        }break;
    case TAB_SIZE:case NAV_SIZE:case TAB_HOLD:case STATUS_SIZE:{
        if(!arg&&r.w>32){r.x+=16;r.w-=32;}
        commit_slider(s,a,arg?range_current(s,a)+arg:ku_range_value(r,KU_HORIZONTAL,x,0,range_maximum(a)));break;}
    case GRID:
        if(arg<0){
            if(dropdown)close_dropdown(s);
            else {dropdown_focus=s->input.focus;dropdown=1;s->dirty=1;s->damage=(KuRect){0};}
        }else{
            int c[]={3,4,5,4},rr[]={4,5,6,3};
            if(arg<4){s->columns=c[arg];s->rows=rr[arg];s->page=0;config_save(s);}
            close_dropdown(s);
        }break;
    case EDIT_PICK:
        if(arg<0||arg>=SLOT_LIMIT)break;
        if(s->edit_slot<0){if(arg<s->slot_count&&!slot_empty(&s->slots[arg])&&(s->slots[arg].state==0||s->slots[arg].state==4))s->edit_slot=arg;}
        else if((arg>=s->slot_count||s->slots[arg].state==0||s->slots[arg].state==4)&&slots_reserve(s,arg+1)){
            Slot tmp=s->slots[arg];s->slots[arg]=s->slots[s->edit_slot];s->slots[s->edit_slot]=tmp;
            if(arg>=s->slot_count)s->slot_count=arg+1;
            s->edit_slot=-1;slots_index(s);
        }break;
    case EDIT_REMOVE:if(s->edit_slot>=0&&s->slots[s->edit_slot].state==0){s->slots[s->edit_slot].state=1;s->edit_slot=-1;slots_index(s);}break;
    case EDIT_DONE:editing=0;snapshot_clear();config_save(s);back_to(s,HOME);break;
    case EDIT_CANCEL:cancel_edit(s);back_to(s,HOME);break;
    case HIDE_APP:mark_hidden(s,arg,2);back_to(s,APPS);break;
    case RESTORE_APP:mark_hidden(s,arg,0);break;
    case THEME:s->theme=arg;apply_theme(s);panels(s);config_save(s);break;
    case PANEL_KEY:if(arg>=0&&arg<4&&(s->panel_keys^(1<<arg))){s->panel_keys^=1<<arg;panels(s);config_save(s);}break;
    case WIDGET_CONFIG:widget_index=arg;go(s,WIDGET_SETTINGS);break;
    case WIDGET:if(arg==-1){s->widget_mask=0;config_save(s);}else if(arg>=0&&arg<6){s->widget_mask^=1<<arg;config_save(s);}break;
    case FONT_SCALE:
        if(!arg&&r.w>32){r.x+=16;r.w-=32;}
        commit_slider(s,FONT_SCALE,arg?s->font_percent-85+arg:ku_range_value(r,KU_HORIZONTAL,x,0,35));break;
    case ADD_PAGE:{int n=page_count(s)*page_size(s);if(n+page_size(s)<=SLOT_LIMIT&&slots_reserve(s,n+page_size(s))){s->slot_count=n+page_size(s);selected_page=n/page_size(s);config_save(s);}break;}
    case SELECT_PAGE:selected_page=arg;break;
    case PAGE_OPEN:s->page=selected_page;config_save(s);go(s,HOME);break;
    case PAGE_START:s->start_page=selected_page;config_changed=1;break;
    case PAGE_UP:case PAGE_DOWN:{
        int to=selected_page+(a==PAGE_UP?-1:1);
        if(to>=0&&to<page_count(s)&&page_swap(s,selected_page,to,page_size(s))){selected_page=to;config_save(s);}break;}
    case PAGE_RENAME:{
        rename_kind=1;rename_target=selected_page;
        if(page_name(s,selected_page))snprintf(s->form_name,sizeof s->form_name,"%s",page_name(s,selected_page));
        else snprintf(s->form_name,sizeof s->form_name,_("Page %d"),selected_page+1);
        go(s,RENAME);break;}
    case FOLDER_NEW:{
        int f=0;while(f<FOLDER_LIMIT&&s->folder_names[f])f++;
        if(f==FOLDER_LIMIT)break;
        int i=slot_allocate(s);if(i<0)break;
        s->folder_names[f]=strdup(_("Folder"));if(!s->folder_names[f])break;
        s->slots[i]=(Slot){.state=4,.folder=f+1};current_folder=f+1;config_save(s);go(s,FOLDER);break;}
    case FOLDER_OPEN:current_folder=arg;go(s,FOLDER);break;
    case FOLDER_RENAME:
        rename_kind=2;rename_target=current_folder-1;snprintf(s->form_name,sizeof s->form_name,"%s",s->folder_names[rename_target]);go(s,RENAME);break;
    case FOLDER_DISSOLVE:s->confirm=4;break;
    case FOLDER_SELECT:current_folder=arg;arg=app_find(s,menu_id);
        /* fall through */
    case FOLDER_ADD:
        if(arg>=0&&arg<s->app_count&&current_folder>0&&current_folder<=FOLDER_LIMIT&&s->folder_names[current_folder-1]){
            int i=s->apps[arg].slot;
            if(i<0){i=slot_allocate(s);if(i<0)break;s->slots[i].id=strdup(s->apps[arg].id);if(!s->slots[i].id)break;}
            s->slots[i].state=3;s->slots[i].folder=current_folder;slots_index(s);config_save(s);back_to(s,s->view==FOLDER_CHOOSE?PROPERTIES:FOLDER);
        }break;
    case FOLDER_REMOVE:
        if(arg>=0&&arg<s->slot_count&&s->slots[arg].state==3){s->slots[arg].state=0;s->slots[arg].folder=0;config_save(s);}break;
    case ADD_HOME:mark_hidden(s,arg,0);go(s,HOME);break;
    case SHORTCUT_NEW:
        s->form_name[0]=s->form_exec[0]=s->form_path[0]=s->form_icon[0]=0;
        s->form_terminal=0;s->form_ready=1;shortcut_id[0]=0;go(s,SHORTCUT);break;
    case SHORTCUT_EDIT:
        if(s->job.kind==2)job_cancel(s);
        if(request_details(s,arg)){
            s->form_ready=0;shortcut_id[0]=0;
            if(!strncmp(s->apps[arg].id,"kaarne-custom-",14))snprintf(shortcut_id,sizeof shortcut_id,"%.*s",(int)sizeof shortcut_id-1,s->apps[arg].id);
            go(s,SHORTCUT);
        }else snprintf(s->message,sizeof s->message,"%s",_("Application service is busy"));
        break;
    case FORM_FIELD:{
        bool focused=keyboard&&s->form_field==arg;
        size_t cursor=focused?s->form_edit.cursor:0;
        select_field(s,arg);
        if(r.w>0)s->form_edit.cursor=ku_field_cursor(&s->ui,r,s->form_edit.text,cursor,focused,x);
        break;}
    case FORM_TERMINAL:s->form_terminal=!s->form_terminal;break;
    case FORM_CANCEL:back_to(s,s->view==RENAME?(rename_kind==1?PAGES:FOLDER):DESKTOP);break;
    case FORM_SAVE:
        if(!*s->form_name){snprintf(s->message,sizeof s->message,"%s",_("Name is required"));break;}
        if(s->view==RENAME){
            char *name=strdup(s->form_name);if(!name)break;
            if(rename_kind==1&&!pages_reserve(s,rename_target+1)){free(name);break;}
            char **where=rename_kind==1?&s->page_names[rename_target]:&s->folder_names[rename_target];
            free(*where);*where=name;config_save(s);back_to(s,rename_kind==1?PAGES:FOLDER);
        }else{
            if(!*s->form_exec){snprintf(s->message,sizeof s->message,"%s",_("Command is required"));break;}
            if(!*shortcut_id)snprintf(shortcut_id,sizeof shortcut_id,"kaarne-custom-%ld-%lu.desktop",(long)getpid(),monotonic_ms());
            if(s->job.kind==2)job_cancel(s);
            if(!save_shortcut(s,shortcut_id))snprintf(s->message,sizeof s->message,"%s",_("Application service is busy"));
            else {edit_keyboard(s,0);s->form_ready=0;}
        }break;
    case KEY_DONE:if(s->view==EXT_SETTINGS_VIEW&&s->extensions){
        KsPage *p=extension_page(s);
        if(p&&p->autosave&&s->extensions->edit_field!=-1){action(s,EXT_TEXT_DONE,0,(KuRect){0},0);break;}
        s->extensions->edit_field=-1;
    }edit_keyboard(s,0);break;
    case DELETE_PAGE:
        if(page_count(s)>1){pending_power=arg;s->confirm=3;}
        else snprintf(s->message,sizeof s->message,"%s",_("At least one page is required"));
        break;
    case WIFI:if(s->wifi_enabled>=0&&s->job.kind!=4&&s->job.kind!=7&&s->job.kind!=KA_WIFI_JOB)platform(s,s->wifi_enabled?"wifi-off":"wifi-on",NULL);break;
    case TETHER_ACTION:if(s->tether_state==0||s->tether_state==1)query_tether(s,s->tether_state?"off":"on");break;
    case NETWORK_REFRESH:sample(s);if(s->view==USB_SETTINGS){tether_retry_until=monotonic_ms()+45000ul;query_tether(s,"status");}break;
    case LIGHT:{
        if(!arg&&r.w>32){r.x+=16;r.w-=32;}
        if(light_busy(s))break;
        if(arg==101){if(s->light_can_toggle){light_requested=-1;light_toggle_pending=!s->light_enabled;}break;}
        if(!s->light_can_set)break;
        int level=s->light_enabled>=0?s->light_level:s->light;
        int value=arg?clamp(level+arg,0,100):ku_range_value(r,KU_HORIZONTAL,x,0,100);
        commit_slider(s,LIGHT,value);break;}
    case SYSTEM_SETTINGS:go(s,SETTINGS);break;
    case KEYBOARD:keyboard_message(s,1);break;
    case REFRESH:spawn_command(s,getenv("KAARNE_REFRESH_COMMAND"),NULL);break;
    case RESCAN:sample(s);draw_panels(s,1,0);sample_resources();s->need_catalog=1;break;
    case EXIT_SHELL:s->running=0;break;
    default:break;
    }
    s->dirty=1;s->damage=(KuRect){0};
    if(a==TOGGLE&&arg==CFG_LABELS&&s->view==DESKTOP&&!*s->message)s->damage=r;
}
static bool slider_target(Target t){return t.enabled&&(t.action==EXT_SLIDER||(t.arg==0&&(t.action==LIGHT||t.action==FONT_SCALE||t.action==TAB_SIZE||t.action==NAV_SIZE||t.action==TAB_HOLD||t.action==STATUS_SIZE)));}
static KsField *provider_slider(Shell *s,Target t){
    KsPage *p=extension_page(s);
    if(t.action!=EXT_SLIDER||s->view!=EXT_SETTINGS_VIEW||!p||!p->loaded||p->refresh||extension_busy(s)||
       t.arg<0||t.arg>=p->count||!ks_interactive(p,t.arg)||p->fields[t.arg].type!=KS_SLIDER)return NULL;
    return &p->fields[t.arg];
}
static void slider_commit(Shell *s,Target t,int value){
    if(t.action!=EXT_SLIDER){commit_slider(s,t.action,value);return;}
    KsField *f=provider_slider(s,t);
    if(f){f->draft=f->min+clamp(value,0,(f->max-f->min)/f->step)*f->step;ks_apply_conditions(extension_page(s));extension_save(s);}
    s->dirty=1;s->damage=(KuRect){0};
}
static void slider_paint(Shell *s){
    KuRect r=slider.target.rect;
    ku_target(&s->ui,slider.window);
    ku_clear(&s->ui,r);
    ku_slider(&s->ui,r,slider.value,slider.maximum,KU_FOCUSED);
    char label[64];
    if(slider.target.action==EXT_SLIDER){
        KsField *f=provider_slider(s,slider.target);if(!f)return;
        KuRect number={24+(s->w-48)/2,r.y-36,(s->w-48)/2,32};ku_clear(&s->ui,number);
        snprintf(label,sizeof label,"%d",f->min+slider.value*f->step);text(s,number,KU_SECONDARY,KU_INK,label);
    }else if(slider.target.action==LIGHT){
        int w=slider.window==overlay?overlay_w:s->w;
        KuRect number={w-120,r.y-44,96,40};ku_clear(&s->ui,number);
        snprintf(label,sizeof label,"%d%%",max(s->light_enabled>=0?1:0,slider.value));
        ku_text(&s->ui,number,KU_BODY,KU_INK,label,true);
    }else{
        KuRect number={24,r.y-44,s->w-48,40};ku_clear(&s->ui,number);
        if(slider.target.action==TAB_HOLD)snprintf(label,sizeof label,_("Close on hold: %d ms"),300+slider.value);
        else if(slider.target.action==TAB_SIZE||slider.target.action==NAV_SIZE||slider.target.action==STATUS_SIZE)snprintf(label,sizeof label,_("Panel size: %d px"),24+slider.value);
        else snprintf(label,sizeof label,_("Text size: %d%%"),85+slider.value);
        text(s,number,KU_BODY,KU_INK,label);
    }
}
static bool slider_still_enabled(Shell *s){
    if(!slider.drag.active)return false;
    if(slider.target.action==LIGHT&&(light_busy(s)||!s->light_can_set))return false;
    if(slider.target.action==EXT_SLIDER&&!provider_slider(s,slider.target))return false;
    if(modal||session_suspending||s->blank.window)return false;
    if(slider.window==overlay&&!s->quick)return false;
    if(slider.window==s->win&&(s->quick||!s->visible))return false;
    Target *t=slider.window==overlay?overlay_targets:s->targets;
    int n=slider.window==overlay?noverlay:s->target_count;
    for(int i=0;i<n;i++)if(slider_target(t[i])&&t[i].action==slider.target.action&&t[i].arg==slider.target.arg&&
        t[i].rect.x==slider.target.rect.x&&t[i].rect.y==slider.target.rect.y&&t[i].rect.w==slider.target.rect.w&&t[i].rect.h==slider.target.rect.h)return true;
    return false;
}
static void slider_motion(Shell *s,XMotionEvent *e){
    if(!slider.drag.active||e->window!=slider.window)return;
    if(!(e->state&Button1Mask)||!slider_still_enabled(s)){slider_cancel(s);return;}
    int next=slider.value;
    if(ku_slider_input(&slider.drag,slider.target.rect,slider.maximum,slider.value,(KuEvent){KU_MOTION,e->x,e->y},&next)){
        if(slider.target.action==LIGHT&&s->light_enabled>=0)next=max(1,next);
        if(next!=slider.value){slider.value=next;slider_paint(s);if(slider.target.action==LIGHT)light_queue(s,next);}
    }
}
static bool quick_hold(Shell *s,int a,int arg){
    int view=-1;
    if(navigation_busy(s))return true;
    if(a==WIFI)view=NETWORK_SETTINGS;
    else if(a==LIGHT&&arg==101)view=DISPLAY_SETTINGS;
    else if(a==POWER_ACTION&&arg==1){go(s,SETTINGS);spawn_command(s,"/usr/bin/kaarne-lock-settings",NULL);return true;}
    else if(a==REFRESH)view=DISPLAY_SETTINGS;
    else if(a==GO&&arg==POWER)view=POWER_SETTINGS;
    else if(a==GO&&arg==HOME)view=DESKTOP;
    else if(a==GO&&arg==APPS)view=CATEGORIES;
    else if(a==GO&&arg==WINDOWS)view=TABS_SETTINGS;
    else if(a==GO&&arg==SETTINGS)view=SETTINGS;
    else if(a==KEYBOARD){
        go(s,SETTINGS);
        go(s,INPUT);
        if(native_settings_available()&&has_program("kaarne-keyboard"))open_slot(s,"keyboard");
        return true;
    }
    else if(a==GO&&arg==DISPLAY_SETTINGS)view=DISPLAY_SETTINGS;
    if(view<0)return false;
    /* Long press enters a settings section through its canonical parent,
       not through a synthetic back link to an unrelated workspace. */
    if(view!=SETTINGS&&s->view!=view)go(s,SETTINGS);
    go(s,view);
    if(a==WIFI&&ks_slot(s->extensions,"wifi")>=0)open_slot(s,"wifi");
    return true;
}
static int quick_hold_wait(Shell *s){
    if(!s->quick||pressed_window!=overlay||pressed_button!=Button1||slider.drag.active||!pressed_target.enabled)return -1;
    unsigned long elapsed=monotonic_ms()-pressed_at;
    return elapsed>=500?0:(int)(500-elapsed);
}
static void quick_hold_tick(Shell *s){
    if(quick_hold_wait(s)!=0)return;
    Window root,child;int rx,ry,x,y;unsigned mask;
    if(!XQueryPointer(s->d,overlay,&root,&child,&rx,&ry,&x,&y,&mask)||!(mask&Button1Mask)||!ku_contains(pressed_target.rect,x,y)){pressed_window=None;ku_cancel(&s->input);return;}
    Target t=pressed_target;
    /* Consume the release even if navigation destroys the overlay. */
    if(quick_hold(s,t.action,t.arg)){pressed_window=None;ku_cancel(&s->input);}
    else pressed_target.enabled=false;
}
static void click(Shell *s,XButtonEvent *e,int press){
    if(quick_backdrop&&e->window==quick_backdrop){
        if(!modal&&s->quick&&e->button==Button1){
            if(press)quick_outside_pressed=true;
            else if(quick_outside_pressed)quick_close(s,true);
        }
        return; /* consume the entire gesture, never replay to the app */
    }
    if(press&&(s->job.kind==10||s->job.kind==11))job_cancel(s);
    if(slider.drag.active){
        if(!press&&e->button==Button1){
            if(e->window==slider.window&&slider_still_enabled(s)){
                int next=slider.value;
                if(ku_slider_input(&slider.drag,slider.target.rect,slider.maximum,slider.value,(KuEvent){KU_RELEASE,e->x,e->y},&next)){
                    ku_cancel(&s->input);slider_commit(s,slider.target,next);return;
                }
            }
            slider_cancel(s);return;
        }
        if(press)slider_cancel(s);
    }
    Target *t=s->targets;int n=s->target_count,which=1;
    if(e->button!=Button1&&e->button!=Button3)return;
    if(press&&!modal&&!s->quick&&e->window==s->win&&e->button==Button1&&s->view==EXT_SETTINGS_VIEW&&s->extensions){
        KsPage *p=extension_page(s);KsCatalog *c=s->extensions;
        bool expanded=c->gesture_key>=0||(p&&c->choice>=0&&c->choice<p->count&&p->fields[c->choice].type==KS_CHOICE);
        if(expanded){
            bool inside=false;
            for(int i=0;i<n;i++)if(ku_contains(t[i].rect,e->x,e->y))inside=true;
            if(!inside){edit_keyboard(s,0);c->edit_field=-1;back_to(s,HOME);pressed_window=None;return;}
        }
    }
    if(press&&dropdown&&!modal&&!s->quick&&e->window==s->win&&e->button==Button1){
        bool inside=false;
        for(int i=0;i<n;i++)if((t[i].action==GRID||t[i].action==PANEL_EDGE)&&ku_contains(t[i].rect,e->x,e->y))inside=true;
        if(!inside){close_dropdown(s);pressed_window=None;return;}
    }
    if(keyboard&&!press&&e->button==Button1&&s->view!=EXT_SETTINGS_VIEW){
        bool text_field=false;
        if(e->window==s->win&&!s->quick&&!modal)
            for(int i=0;i<n;i++)if((t[i].action==QUERY||t[i].action==FORM_FIELD||t[i].action==EXT_TEXT)&&
                ku_contains(t[i].rect,e->x,e->y)){text_field=true;break;}
        if(!text_field&&pressed_target.action!=KEY_DONE)edit_keyboard(s,0);
    }
    if(modal){if(e->window!=modal)return;which=4;}
    else if(e->window==s->top){
        if(press){pressed_window=e->window;pressed_button=e->button;pressed_at=monotonic_ms();}
        else if(pressed_window==s->top&&pressed_button==Button1&&e->button==Button1){
            XWindowAttributes a;
            if(XGetWindowAttributes(s->d,s->top,&a)&&ku_contains((KuRect){0,0,a.width,a.height},e->x,e->y)){
                if(monotonic_ms()-pressed_at>=500)go(s,SETTINGS);else show_quick(s);
            }
        }
        if(!press)pressed_window=None;
        return;
    }
    if(e->window==tabs_dock){
        if(modal||s->quick||e->button!=Button1)return;
        Window w=tab_at(e->x,e->y);
        if(press){tab_press=w;tab_more_pressed=ku_contains(tab_more,e->x,e->y);tab_press_time=monotonic_ms();}
        else{
            bool open=w&&w==tab_press&&tab_wait(s)>0;
            bool more=tab_more_pressed&&ku_contains(tab_more,e->x,e->y);
            tab_cancel();
            if(open)activate(s,w);
            else if(more&&s->window_count){tab_offset=tab_offset+max(1,tab_count)>=s->window_count?0:tab_offset+max(1,tab_count);draw_tabs(s);}
        }
        return;
    }
    if(e->window==s->bottom){t=panel_targets;n=npanel;which=2;}
    if(e->window==overlay){t=overlay_targets;n=noverlay;which=3;}
    if(!modal&&s->quick&&which!=3){if(!press)show_quick(s);return;}
    if(e->button!=Button1&&e->button!=Button3)return;
    if(press){
        ku_cancel(&s->input);active_surface=which;pressed_window=e->window;pressed_button=e->button;pressed_at=monotonic_ms();pressed_target=(Target){0};
        for(int i=0;i<n;i++)if(ku_contains(t[i].rect,e->x,e->y)){
            pressed_target=t[i];
            ku_action(&s->input,t[i].id,t[i].rect,t[i].enabled,(KuEvent){KU_PRESS,e->x,e->y});
            if(e->button==Button1&&slider_target(t[i])){
                slider.target=t[i];slider.window=e->window;slider.maximum=range_maximum(t[i].action);
                slider.value=range_current(s,t[i].action);
                if(t[i].action==EXT_SLIDER){KsField *f=provider_slider(s,t[i]);if(!f)break;slider.maximum=(f->max-f->min)/f->step;slider.value=(f->draft-f->min)/f->step;}
                int next=slider.value;
                if(ku_slider_input(&slider.drag,t[i].rect,slider.maximum,slider.value,(KuEvent){KU_PRESS,e->x,e->y},&next)){
                    slider.value=t[i].action==LIGHT&&s->light_enabled>=0?max(1,next):next;slider_paint(s);if(t[i].action==LIGHT)light_queue(s,slider.value);
                }
            }break;
        }
    }else if(which==active_surface&&e->window==pressed_window&&e->button==pressed_button){
        for(int i=0;i<n;i++)if(s->input.capture==t[i].id&&t[i].action==pressed_target.action&&t[i].arg==pressed_target.arg&&
            t[i].rect.x==pressed_target.rect.x&&t[i].rect.y==pressed_target.rect.y&&t[i].rect.w==pressed_target.rect.w&&t[i].rect.h==pressed_target.rect.h){
            int a=t[i].action,arg=t[i].arg;KuRect r=t[i].rect;
            if(ku_action(&s->input,t[i].id,r,t[i].enabled,(KuEvent){KU_RELEASE,e->x,e->y})){
                if(e->button==Button3){if(a==APP)action(s,APP_MENU,arg,r,e->x);}
                else if(!(which==3&&monotonic_ms()-pressed_at>=500&&quick_hold(s,a,arg))){
                    action(s,a,arg,r,e->x);
                }
            }break;
        }
        ku_cancel(&s->input);
    }
}
static void key(Shell *s,XKeyEvent *e){
    slider_cancel(s);
    if(s->job.kind==10||s->job.kind==11)job_cancel(s);
    KeySym sym=NoSymbol;char buf[128];int n=0;
    if(s->ic&&e->window==s->win){Status status;n=Xutf8LookupString(s->ic,e,buf,sizeof buf,&sym,&status);if(status==XBufferOverflow)n=0;}
    else n=XLookupString(e,buf,sizeof buf,&sym,NULL);
    if(modal){
        if(sym==XK_Escape){action(s,DISMISS,0,(KuRect){0},0);return;}
        if(sym==XK_Tab||sym==XK_ISO_Left_Tab||sym==XK_Up||sym==XK_Down||sym==XK_Left||sym==XK_Right){
            uint32_t ids[TARGET_LIMIT];for(int i=0;i<s->target_count;i++)ids[i]=s->targets[i].id;
            s->input.focus=ku_focus_next(s->input.focus,ids,(size_t)s->target_count,
                sym==XK_ISO_Left_Tab||sym==XK_Up||sym==XK_Left||(e->state&ShiftMask));
            s->dirty=1;return;
        }
        if(sym==XK_Return||sym==XK_space)for(int i=0;i<s->target_count;i++)
            if(s->targets[i].id==s->input.focus){Target t=s->targets[i];action(s,t.action,t.arg,t.rect,t.rect.x+t.rect.w/2);break;}
        return;
    }
    if((e->state&Mod4Mask)&&sym==XK_Home){action(s,GO,HOME,(KuRect){0},0);return;}
    if(((e->state&Mod4Mask)&&sym>=XK_F1&&sym<=XK_F3)||(getenv("KAARNE_HARDWARE_KEYS")&&sym>=XK_F9&&sym<=XK_F11)){
        if(sym>=XK_F9&&sym<=XK_F11)sym=XK_F1+(sym-XK_F9);
        if(sym==XK_F3)show_quick(s);else if(sym==XK_F1)open_catalog(s);else go(s,WINDOWS);
        return;
    }
    if(sym==XK_Escape){
        if(s->quick)show_quick(s);
        else if(s->confirm||*s->message)action(s,DISMISS,0,(KuRect){0},0);
        else if(dropdown)close_dropdown(s);
        else if(keyboard){if(s->view==EXT_SETTINGS_VIEW&&s->extensions)s->extensions->edit_field=-1;edit_keyboard(s,0);}
        else if(s->view!=HOME)action(s,BACK,0,(KuRect){0},0);
        return;
    }
    if(!s->quick&&s->view==EXT_SETTINGS_VIEW&&s->extensions&&s->extensions->edit_field!=-1){
        KuEdit *edit=&s->form_edit;
        if(sym==XK_Return){action(s,EXT_TEXT_DONE,0,(KuRect){0},0);return;}
        if(sym==XK_BackSpace)ku_edit_backspace(edit);
        else if(sym==XK_Delete)ku_edit_delete(edit);
        else if(sym==XK_Left)ku_edit_move(edit,false);
        else if(sym==XK_Right)ku_edit_move(edit,true);
        else if(sym==XK_Home)ku_edit_edge(edit,false);
        else if(sym==XK_End)ku_edit_edge(edit,true);
        else if(n>0&&n<(int)sizeof buf&&!(e->state&ControlMask)){
            bool valid=true;for(int i=0;i<n;i++)if((unsigned char)buf[i]<32||buf[i]==127)valid=false;
            if(valid)ku_edit_insert(edit,buf,(size_t)n);
        }
        if(s->extensions->edit_field==-2)s->app_page=0;
        s->dirty=1;s->damage=(KuRect){0};return;
    }
    Target *t=s->quick?overlay_targets:s->targets;int count=s->quick?noverlay:s->target_count;
    if(sym==XK_Tab||sym==XK_ISO_Left_Tab||sym==XK_Up||sym==XK_Down){
        uint32_t ids[TARGET_LIMIT];int enabled_count=0;for(int i=0;i<count;i++)if(t[i].enabled)ids[enabled_count++]=t[i].id;
        uint32_t old=s->input.focus;
        s->input.focus=ku_focus_next(old,ids,(size_t)enabled_count,sym==XK_Up||sym==XK_ISO_Left_Tab||(e->state&ShiftMask));
        KuRect d={0};for(int i=0;i<count;i++)if(t[i].id==old||t[i].id==s->input.focus){KuRect r=t[i].rect;if(!d.w)d=r;else{int x=min(d.x,r.x),y=min(d.y,r.y);d=(KuRect){x,y,max(d.x+d.w,r.x+r.w)-x,max(d.y+d.h,r.y+r.h)-y};}}
        if(s->quick){quick_draw(s);return;}
        s->damage=d;s->dirty=1;return;
    }
    Target *selected=NULL;for(int i=0;i<count;i++)if(t[i].enabled&&t[i].id==s->input.focus)selected=&t[i];
    if(!s->quick&&!s->confirm&&!*s->message&&keyboard&&(s->view==APPS||s->view==FOLDER_PICK||s->view==SHORTCUT||s->view==RENAME)&&(!selected||selected->action==QUERY||selected->action==FORM_FIELD||sym!=XK_Return)){
        KuEdit *edit=(s->view==APPS||s->view==FOLDER_PICK)?&s->edit:&s->form_edit;
        int changed=0;
        if(sym==XK_BackSpace)changed=ku_edit_backspace(edit);
        else if(sym==XK_Delete)changed=ku_edit_delete(edit);
        else if(sym==XK_Left)ku_edit_move(edit,false);
        else if(sym==XK_Right)ku_edit_move(edit,true);
        else if(sym==XK_Home)ku_edit_edge(edit,false);
        else if(sym==XK_End)ku_edit_edge(edit,true);
        else if(sym==XK_Return){edit_keyboard(s,0);return;}
        else if(n>0&&n<(int)sizeof buf&&!(e->state&ControlMask))changed=ku_edit_insert(edit,buf,(size_t)n);
        if(changed)s->app_page=0;
        s->dirty=1;return;
    }
    if(selected&&slider_target(*selected)){
        int current=range_current(s,selected->action);
        int maximum=range_maximum(selected->action);
        if(selected->action==EXT_SLIDER){KsField *f=provider_slider(s,*selected);if(!f)return;maximum=(f->max-f->min)/f->step;current=(f->draft-f->min)/f->step;}
        if(sym==XK_Left||sym==XK_Right||sym==XK_Home||sym==XK_End){slider_commit(s,*selected,sym==XK_Home?0:sym==XK_End?maximum:current+(sym==XK_Left?-1:1)*(selected->action==TAB_HOLD?100:selected->action==TAB_SIZE||selected->action==NAV_SIZE?8:selected->action==STATUS_SIZE?4:1));return;}
        if(sym==XK_Return||sym==XK_space)return;
    }
    if((sym==XK_Return||sym==XK_space)&&selected){action(s,selected->action,selected->arg,selected->rect,selected->rect.x+selected->rect.w/2);return;}
    if(sym==XK_Left||sym==XK_Page_Up)action(s,PREV,0,(KuRect){0},0);
    else if(sym==XK_Right||sym==XK_Page_Down)action(s,NEXT,0,(KuRect){0},0);
    else if(sym==XK_Menu){if(s->quick&&selected&&quick_hold(s,selected->action,selected->arg))return;if(selected&&selected->action==APP)action(s,APP_MENU,selected->arg,selected->rect,0);else go(s,SETTINGS);}
}
static Window create_window(Shell *s,int override,int w,int h){
    XSetWindowAttributes a={0};a.override_redirect=override;a.background_pixel=WhitePixel(s->d,DefaultScreen(s->d));
    a.event_mask=ExposureMask|ButtonPressMask|ButtonReleaseMask|Button1MotionMask|KeyPressMask|StructureNotifyMask|FocusChangeMask|VisibilityChangeMask;
    return XCreateWindow(s->d,s->root,0,0,(unsigned)max(1,w),(unsigned)max(1,h),0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel|CWEventMask,&a);
}
static void physical_action(void *ctx,const char *a){
    Shell *s=ctx;
    if(session_suspending||s->blank.window||!strcmp(a,"none"))return;
    if(!strcmp(a,"touch-toggle")||(!strcmp(a,"sys-touch-power")&&getenv("KAARNE_BUTTON_CATALOG"))){
        if(!pointer_fallback)request_touch(s);
        return;
    }
    if(!strcmp(a,"lock")){spawn_command(s,"kaarne-session-event","toggle");return;}
    if((modal||s->confirm||*s->message)&&(!strcmp(a,"recent-apps")||!strcmp(a,"desktop-home")||!strcmp(a,"applications")))return;
    if(s->job.kind==10||s->job.kind==11)job_cancel(s);
    /* A foreign keyboard grab (including a locker) must not be bypassed. */
    if(XGrabKeyboard(s->d,s->root,False,GrabModeAsync,GrabModeAsync,CurrentTime)!=GrabSuccess)return;
    XUngrabKeyboard(s->d,CurrentTime);XSync(s->d,False);
    if(ka_system_button_action(a)){if(getenv("KAARNE_BUTTON_CATALOG"))platform(s,"button-action",a);}
    else if(!strcmp(a,"sleep"))request_sleep(s,false);
    else if(!strcmp(a,"poweroff"))platform(s,"poweroff",NULL);
    else if(!strcmp(a,"keyboard"))keyboard_message(s,1);
    else if(!strcmp(a,"recent-apps"))go(s,WINDOWS);
    else if(!strcmp(a,"desktop-home"))go(s,HOME);
    else if(!strcmp(a,"applications"))open_catalog(s);
    else if(!strcmp(a,"light-toggle")){sample(s);if(s->light_can_toggle&&s->light_enabled>=0)platform(s,s->light_enabled?"light-off":"light-on",NULL);}
    else if(!strcmp(a,"refresh")){
        XEvent x={0};x.xclient.type=ClientMessage;x.xclient.window=s->root;x.xclient.message_type=display_request;x.xclient.format=32;x.xclient.data.l[0]=1;
        XSendEvent(s->d,s->root,False,StructureNotifyMask,&x);
    }else{
        KeyCode code=XKeysymToKeycode(s->d,XStringToKeysym(a));
        if(code){XTestFakeKeyEvent(s->d,code,True,CurrentTime);XTestFakeKeyEvent(s->d,code,False,CurrentTime);}
    }
    XFlush(s->d);
}
static void physical_pointer(Shell *s){
    XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=s->root;e.xclient.message_type=display_request;e.xclient.format=32;
    e.xclient.data.l[0]=2;e.xclient.data.l[1]=pointer_vertical?2:1;XSendEvent(s->d,s->root,False,StructureNotifyMask,&e);XFlush(s->d);
}
static void reload_buttons(Shell *s){
    ka_buttons_defaults(&physical_keys);
    KaButtonCatalog c;if(!ka_button_catalog(&c,getenv("KAARNE_BUTTON_CATALOG"),false)){physical_keys.active=0;return;}
    physical_keys.active=c.active;physical_keys.release=c.release;
    if(!*s->config)return;
    char path[sizeof s->config];memcpy(path,s->config,strlen(s->config)+1);
    char *slash=strrchr(path,'/');
    if(slash&&(size_t)(slash-path)+sizeof "/button-bindings.conf"<=sizeof path){
        strcpy(slash,"/button-bindings.conf");FILE *f=fopen(path,"r");
        if(f){(void)ka_buttons_load_v2(&physical_keys,f);fclose(f);}
    }
}
static void physical_edge(Shell *s,const XClientMessageEvent *e){
    if(!physical_enabled)return;
    long k=e->data.l[0],v=e->data.l[1];
    if(k==-1){ka_buttons_cancel(&physical_keys);return;}
    if(k<0||k>=KA_MAX_KEYS||v<0||v>2||!(physical_keys.active&(UINT32_C(1)<<k)))return;
    if(session_suspending){ka_buttons_cancel(&physical_keys);return;}
    XResetScreenSaver(s->d);
    if(s->blank.window){if(v==0){idle_blank_close(s);ka_buttons_cancel(&physical_keys);}return;}
    if(pointer_fallback&&k<KA_LEGACY_KEYS){
        if(XGrabKeyboard(s->d,s->root,False,GrabModeAsync,GrabModeAsync,CurrentTime)!=GrabSuccess)return;
        XUngrabKeyboard(s->d,CurrentTime);XSync(s->d,False);
        if(k==2&&v==1){pointer_vertical=!pointer_vertical;physical_pointer(s);}
        else if(k<2&&v){int step=(v==2?28:12)*(k==0?-1:1);XTestFakeRelativeMotionEvent(s->d,pointer_vertical?0:step,pointer_vertical?step:0,CurrentTime);physical_pointer(s);}
        else if(k==3&&v==1){XTestFakeButtonEvent(s->d,1,True,CurrentTime);XTestFakeButtonEvent(s->d,1,False,CurrentTime);XFlush(s->d);}
    }else{
        bool idle=true;for(int i=0;i<KA_MAX_KEYS;i++)if(physical_keys.keys[i].down||physical_keys.keys[i].pending){idle=false;break;}
        if(v==1&&idle)reload_buttons(s);
        ka_buttons_edge(&physical_keys,(int)k,(int)v,monotonic_ms(),physical_action,s);
    }
}
static int setup(Shell *s){
    s->d=XOpenDisplay(NULL);if(!s->d)return 0;
    XSetErrorHandler(xerror);
    int sc=DefaultScreen(s->d);s->root=RootWindow(s->d,sc);root_w=DisplayWidth(s->d,sc);root_h=DisplayHeight(s->d,sc);
    lifecycle_atom=atom(s,"_KAARNE_SESSION_LIFECYCLE");
    physical_button=atom(s,"_LINUX_DESKTOP_BUTTON");
    display_request=atom(s,"_LINUX_EINK_REQUEST");
    keyboard_request=atom(s,"_KAARNE_KEYBOARD");
    physical_enabled=getenv("KAARNE_PHYSICAL_BUTTONS")!=NULL;
    pointer_fallback=physical_enabled&&getenv("KAARNE_POINTER_FALLBACK")!=NULL;
    ka_buttons_defaults(&physical_keys);
    if(physical_enabled)reload_buttons(s);
    s->wm_delete=atom(s,"WM_DELETE_WINDOW");s->wm_protocols=atom(s,"WM_PROTOCOLS");
    window_icon_atom=atom(s,"_NET_WM_ICON");
    s->utf8=atom(s,"UTF8_STRING");s->name=atom(s,"_NET_WM_NAME");s->active=atom(s,"_NET_ACTIVE_WINDOW");
    s->clients=atom(s,"_NET_CLIENT_LIST");s->net_state=atom(s,"_NET_WM_STATE");s->skip_taskbar=atom(s,"_NET_WM_STATE_SKIP_TASKBAR");
    s->net_type=atom(s,"_NET_WM_WINDOW_TYPE");s->desktop_type=atom(s,"_NET_WM_WINDOW_TYPE_DESKTOP");
    s->dock_type=atom(s,"_NET_WM_WINDOW_TYPE_DOCK");s->close=atom(s,"_NET_CLOSE_WINDOW");
    s->win=create_window(s,0,root_w,max(1,root_h-64-s->panel_height));
    s->top=create_window(s,0,root_w,64);s->bottom=create_window(s,0,root_w,s->panel_height);tabs_dock=create_window(s,0,root_w,s->tabs_height);
    overlay=create_window(s,1,max(1,root_w-48),600);
    XStoreName(s->d,s->win,"Kaarne");XStoreName(s->d,s->top,"Kaarne Status");XStoreName(s->d,s->bottom,"Kaarne Navigation");XStoreName(s->d,tabs_dock,"Kaarne Application Tabs");XStoreName(s->d,overlay,"Kaarne Quick Settings");
    unsigned long motif[5]={2,0,0,0,0};Atom mh=atom(s,"_MOTIF_WM_HINTS");XChangeProperty(s->d,s->win,mh,mh,32,PropModeReplace,(unsigned char *)motif,5);
    XClassHint hint={(char *)"kaarne",(char *)"Kaarne"};XSetClassHint(s->d,s->win,&hint);
    XSetWMProtocols(s->d,s->win,&s->wm_delete,1);
    Atom state[]={s->skip_taskbar,atom(s,"_NET_WM_STATE_MAXIMIZED_VERT"),atom(s,"_NET_WM_STATE_MAXIMIZED_HORZ")};
    set_atoms(s,s->win,s->net_state,state,3);
    Atom normal=atom(s,"_NET_WM_WINDOW_TYPE_NORMAL");
    set_atoms(s,s->win,s->net_type,&normal,1);
    set_atoms(s,s->top,s->net_type,&s->dock_type,1);set_atoms(s,s->bottom,s->net_type,&s->dock_type,1);set_atoms(s,tabs_dock,s->net_type,&s->dock_type,1);
    XWMHints hints={0};hints.flags=InputHint;hints.input=True;XSetWMHints(s->d,s->win,&hints);hints.input=False;XSetWMHints(s->d,s->top,&hints);XSetWMHints(s->d,s->bottom,&hints);XSetWMHints(s->d,tabs_dock,&hints);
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
    s->ui.icon_renderer=themed_control;s->ui.icon_context=s;
    apply_theme(s);ku_font_scale(&s->ui,s->font_percent);
    XSetLocaleModifiers("");s->im=XOpenIM(s->d,NULL,NULL,NULL);
    if(s->im)s->ic=XCreateIC(s->im,XNInputStyle,XIMPreeditNothing|XIMStatusNothing,XNClientWindow,s->win,XNFocusWindow,s->win,NULL);
    if(s->ic){long mask=0;XGetICValues(s->ic,XNFilterEvents,&mask,NULL);XWindowAttributes a;XGetWindowAttributes(s->d,s->win,&a);XSelectInput(s->d,s->win,a.your_event_mask|mask);}
    Bool detectable=False;XkbSetDetectableAutoRepeat(s->d,True,&detectable);
    KeySym keys[]={XK_Home,XK_F1,XK_F2,XK_F3};unsigned mods[]={Mod4Mask,Mod4Mask|LockMask,Mod4Mask|Mod2Mask,Mod4Mask|LockMask|Mod2Mask};
    for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++)for(unsigned j=0;j<sizeof mods/sizeof mods[0];j++){
        KeyCode code=XKeysymToKeycode(s->d,keys[i]);if(code)XGrabKey(s->d,code,mods[j],s->root,False,GrabModeAsync,GrabModeAsync);
    }
    if(getenv("KAARNE_HARDWARE_KEYS"))for(KeySym sym=XK_F9;sym<=XK_F11;sym++)for(unsigned j=0;j<sizeof mods/sizeof mods[0];j++){
        KeyCode code=XKeysymToKeycode(s->d,sym);if(code)XGrabKey(s->d,code,mods[j]&~Mod4Mask,s->root,False,GrabModeAsync,GrabModeAsync);
    }
    geometry(s);XMapWindow(s->d,s->win);wm_request(s,s->win,s->active,2,CurrentTime,0);XFlush(s->d);s->visible=1;return 1;
}
static void event(Shell *s,XEvent *e){
    if(idle_event(s,e))return;
    if(ka_blank_input(&s->blank,e)){
        /* Consume both edges: a wake tap cannot activate the app underneath. */
        if(e->type==KeyRelease||e->type==ButtonRelease)idle_blank_close(s);
        return;
    }
    if(XFilterEvent(e,None))return;
    switch(e->type){
    case Expose:if(e->xexpose.count==0){if(sleep_cover&&e->xexpose.window==sleep_cover){kv_sleep_symbol(s->d,sleep_cover);}else if(modal&&e->xexpose.window==modal){if(s->confirm||*s->message)modal_draw(s);}else if(e->xexpose.window==s->win){s->dirty=1;s->damage=(KuRect){0};}else if(e->xexpose.window==overlay)quick_draw(s);else if(e->xexpose.window==s->top)draw_panels(s,1,0);else if(e->xexpose.window==s->bottom)draw_panels(s,0,1);else if(e->xexpose.window==tabs_dock)draw_tabs(s);}break;
    case ConfigureNotify:
        if(e->xconfigure.window==s->root)geometry(s);
        else if(e->xconfigure.window==s->top)draw_panels(s,1,0);
        else if(e->xconfigure.window==s->bottom)draw_panels(s,0,1);
        else if(e->xconfigure.window==tabs_dock)draw_tabs(s);
        else if(e->xconfigure.window==s->win){if(s->w!=e->xconfigure.width||s->h!=e->xconfigure.height)slider_cancel(s);s->w=e->xconfigure.width;s->h=e->xconfigure.height;s->body_h=s->h;s->dirty=1;}
        break;
    case MapNotify:if(e->xmap.window==s->win){s->visible=1;s->dirty=1;}break;
    case DestroyNotify:if(e->xdestroywindow.window==tab_press)tab_cancel();break;
    case UnmapNotify:if(e->xunmap.window==tabs_dock||e->xunmap.window==tab_press)tab_cancel();if(slider.drag.active&&e->xunmap.window==slider.window)slider_cancel(s);if(e->xunmap.window==s->win){s->visible=0;ku_cancel(&s->input);}break;
    case VisibilityNotify:if(e->xvisibility.window==s->win){s->visible=e->xvisibility.state!=VisibilityFullyObscured;if(s->visible){s->dirty=1;s->damage=(KuRect){0};}draw_panels(s,0,1);}break;
    case FocusIn:if(e->xfocus.window==s->win&&s->ic)XSetICFocus(s->ic);break;
    case FocusOut:if(e->xfocus.window==overlay&&s->quick&&!modal&&e->xfocus.mode==NotifyNormal&&e->xfocus.detail!=NotifyInferior){quick_close(s,false);}
        if(slider.drag.active&&e->xfocus.window==slider.window&&e->xfocus.mode==NotifyNormal)slider_cancel(s);
        if(e->xfocus.window==s->win&&s->ic)XUnsetICFocus(s->ic);
        ku_cancel(&s->input);break;
    case ButtonPress:click(s,&e->xbutton,1);break;
    case ButtonRelease:click(s,&e->xbutton,0);break;
    case MotionNotify:
        if(e->xmotion.window==tabs_dock&&(e->xmotion.state&Button1Mask)){
            if(tab_press&&tab_at(e->xmotion.x,e->xmotion.y)!=tab_press)tab_cancel();
            if(tab_more_pressed&&!ku_contains(tab_more,e->xmotion.x,e->xmotion.y))tab_cancel();
        }
        if(!slider.drag.active&&(e->xmotion.state&Button1Mask)&&pressed_window==overlay&&
           !ku_contains(pressed_target.rect,e->xmotion.x,e->xmotion.y)){pressed_window=None;ku_cancel(&s->input);}
        slider_motion(s,&e->xmotion);break;
    case KeyPress:key(s,&e->xkey);break;
    case PropertyNotify:
        if(e->xproperty.atom==s->active||(e->xproperty.window==watched_active&&e->xproperty.atom==s->net_state))update_fullscreen(s);
        if(e->xproperty.atom==s->active){Window w=active_window(s);if(keyboard&&w&&w!=s->win)edit_keyboard(s,0);if(w&&w!=s->win&&w!=s->top&&w!=s->bottom&&w!=tabs_dock&&w!=overlay)last_active=w;}
        if(e->xproperty.atom==s->clients||e->xproperty.atom==s->active||e->xproperty.atom==s->name||e->xproperty.atom==XA_WM_NAME||e->xproperty.atom==window_icon_atom)draw_tabs(s);
        if(s->view==WINDOWS&&(e->xproperty.atom==s->clients||e->xproperty.atom==s->active||e->xproperty.atom==s->name||e->xproperty.atom==XA_WM_NAME||e->xproperty.atom==window_icon_atom)){ku_cancel(&s->input);s->dirty=1;s->damage=(KuRect){0};}break;
    case ClientMessage:if(e->xclient.message_type==keyboard_request&&e->xclient.format==32&&e->xclient.window==s->win&&e->xclient.data.l[0]==3){keyboard=0;s->dirty=1;}else if(e->xclient.message_type==physical_button&&e->xclient.format==32)physical_edge(s,&e->xclient);else if(e->xclient.message_type==lifecycle_atom&&e->xclient.format==32)lifecycle(s,&e->xclient);else if(e->xclient.message_type==s->wm_protocols&&(Atom)e->xclient.data.l[0]==s->wm_delete)s->running=0;break;
    }
}

static int lifecycle_request(const char *operation,long count){
    long op=!strcmp(operation,"release")?1:!strcmp(operation,"prepare")?2:!strcmp(operation,"cover")?3:!strcmp(operation,"wake")?4:!strcmp(operation,"power-tap")?5:0;
    if(!op||(op==5?(count!=1&&count!=2):count!=0))return 2;
    Display *d=XOpenDisplay(NULL);if(!d)return 1;
    Window root=DefaultRootWindow(d),reply=XCreateSimpleWindow(d,root,0,0,1,1,0,0,0);
    Atom type=XInternAtom(d,"_KAARNE_SESSION_LIFECYCLE",False);
    XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=root;e.xclient.message_type=type;e.xclient.format=32;
    e.xclient.data.l[0]=op;e.xclient.data.l[1]=(long)reply;e.xclient.data.l[2]=count;
    XSendEvent(d,root,False,StructureNotifyMask,&e);XFlush(d);
    unsigned long deadline=monotonic_ms()+10000;int rc=1;
    while(monotonic_ms()<deadline){
        while(XPending(d)){
            XNextEvent(d,&e);
            if(e.type==ClientMessage&&e.xclient.window==reply&&e.xclient.message_type==type&&e.xclient.data.l[1]==op){
                rc=e.xclient.data.l[0]==1?0:1;goto done;
            }
        }
        struct pollfd fd={ConnectionNumber(d),POLLIN,0};
        int n=poll(&fd,1,100);if(n<0&&errno!=EINTR)break;
        if(fd.revents&(POLLERR|POLLHUP|POLLNVAL))break;
    }
done:
    XDestroyWindow(d,reply);XCloseDisplay(d);return rc;
}
int main(int argc,char **argv){
    setlocale(LC_ALL,"");bindtextdomain("kaarne",LOCALEDIR);bind_textdomain_codeset("kaarne","UTF-8");textdomain("kaarne");
    if(argc==3&&!strcmp(argv[1],"--session-transition"))return lifecycle_request(argv[2],0);
    if(argc==4&&!strcmp(argv[1],"--session-transition")&&!strcmp(argv[2],"power-tap")&&
       (!strcmp(argv[3],"1")||!strcmp(argv[3],"2")))return lifecycle_request(argv[2],argv[3][0]-'0');
    if(argc>1&&!strcmp(argv[1],"--version")){puts("Kaarne UI 0.2.1");return 0;}
    if(argc>1&&!strcmp(argv[1],"--features")){puts("idle-suspend-v1\ndisplay-settings-v1\nnetwork-settings-v1\nsleep-mode-v1\nidle-dim-v1\nidle-blank-v1\nidle-poweroff-v1\nsystem-settings-v1\niwd-settings-v1\nsession-lifecycle-v1\npower-key-v1\nphysical-buttons-v1\nbutton-catalog-v1\nnative-builtin-settings-v1\nmonolithic-settings-v1");return 0;}
    if(argc>1&&!strcmp(argv[1],"--external-panels"))panel_mode=1;
    setenv("XDG_CURRENT_DESKTOP","Kaarne",0);
    custom_platform=getenv("KAARNE_PLATFORM")&&*getenv("KAARNE_PLATFORM");
    setenv("KAARNE_PLATFORM","/usr/libexec/kaarne/platform",0);
    Shell *s=calloc(1,sizeof *s);if(!s)return 1;
    const char *lang=getenv("LANGUAGE");if(!lang||!*lang)lang=setlocale(LC_MESSAGES,NULL);
    bool russian=lang&&!strncmp(lang,"ru",2);
    s->extensions=ks_builtin(russian);
    if(!s->extensions){free(s);return 1;}
    (void)ks_buttons(s->extensions,getenv("KAARNE_BUTTON_CATALOG"),russian);
    s->tether_state=-1;s->job.fd=s->settings_job.fd=s->light_job.fd=s->lifecycle_job.fd=-1;s->watch=-1;s->edit_slot=-1;s->view=HOME;s->running=1;s->dirty=1;
    config_load(s);s->page=s->start_page;ku_edit_init(&s->edit,s->query,sizeof s->query);
    sigset_t signals;sigemptyset(&signals);sigaddset(&signals,SIGTERM);sigaddset(&signals,SIGINT);sigaddset(&signals,SIGCHLD);
    sigprocmask(SIG_BLOCK,&signals,NULL);signal_fd=signalfd(-1,&signals,SFD_NONBLOCK|SFD_CLOEXEC);
    if(signal_fd<0||!setup(s)){fprintf(stderr,"Kaarne: unable to initialize X11\n");return 1;}
    fcntl(ConnectionNumber(s->d),F_SETFD,FD_CLOEXEC);
    s->battery_state=(Battery){-1,BAT_UNKNOWN};battery_fd=battery_watch();
    sample(s);sample_resources();reload_icon_theme(s);s->watch=watch_apps();s->need_catalog=1;clock_minute=(int)(time(NULL)/60);
    panels(s);idle_init(s);
    unsigned long battery_last=monotonic_ms();
    while(s->running){
        while(XPending(s->d)){XEvent e;XNextEvent(s->d,&e);event(s,&e);}
        tab_tick(s);quick_hold_tick(s);light_tick(s);reload_settings_style(s);
        if(s->form_ready==2&&s->view==SHORTCUT){s->form_ready=1;back_to(s,DESKTOP);}
        if(s->config_notice&&s->visible&&!s->quick&&!s->confirm&&!*s->message){
            s->config_notice=0;
            snprintf(s->message,sizeof s->message,"%s",_("Settings could not be saved. Check the configuration directory permissions and available storage."));
            s->dirty=1;s->damage=(KuRect){0};
        }
        if(s->view==USB_SETTINGS&&s->job.fd<0&&
           (tether_refresh||(tether_retry_at&&monotonic_ms()>=tether_retry_at))){
            tether_retry_at=0;query_tether(s,"status");
        }
        if(physical_enabled)ka_buttons_tick(&physical_keys,monotonic_ms(),physical_action,s);
        if(power_key_deadline&&(long)(monotonic_ms()-power_key_deadline)>=0){
            power_key_deadline=0;strcpy(power_key_pending,power_key_single);
        }
        if(*power_key_pending){
            if(!strcmp(power_key_pending,"touch-toggle"))request_touch(s);
            if(s->job.kind==1){job_cancel(s);s->need_catalog=1;}
            else if(s->job.kind==2||s->job.kind==10||s->job.kind==11||s->job.kind==KA_BANNER_JOB)job_cancel(s);
            /* Locking is independent of the application helper. Other
               power actions are attempted now, not delayed unexpectedly
               until an unrelated privileged operation completes. */
            if(!session_suspending){
                if(!strcmp(power_key_pending,"lock"))spawn_command(s,"kaarne-session-event","toggle");
                else if(!strcmp(power_key_pending,"sleep"))request_sleep(s,false);
                else if(!strcmp(power_key_pending,"poweroff"))platform(s,"poweroff",NULL);
                else if(!strcmp(power_key_pending,"light")){
                    sample(s);if(s->light_can_toggle&&s->light_enabled>=0)platform(s,s->light_enabled?"light-off":"light-on",NULL);
                }
            }
            power_key_pending[0]=0;
        }
        if(touch_pending&&!session_suspending){
            if(s->job.kind==2||s->job.kind==10||s->job.kind==11||s->job.kind==KA_BANNER_JOB)job_cancel(s);
            if(s->job.fd<0){
                touch_pending=false;
                if(touch_allowed(s)){
                    if(getenv("KAARNE_BUTTON_CATALOG"))platform(s,"button-action","sys-touch-power");
                    else platform(s,"touch-toggle",NULL);
                }
            }
        }
        if(!session_suspending&&!slider.drag.active&&s->lifecycle_job.fd<0&&s->settings_job.kind!=KS_WRITE_JOB){
            if(ka_idle_take(s->d,s->idle_counter,&s->idle_off)){
                s->idle_dim.pending=s->idle_blank.pending=s->idle_sleep.pending=false;
                idle_blank_close(s);platform(s,"poweroff-idle",NULL);
            }else if(ka_idle_take(s->d,s->idle_counter,&s->idle_sleep)){
                s->idle_dim.pending=s->idle_blank.pending=false;
                idle_blank_close(s);request_sleep(s,true);
            }
        }
        if(!session_suspending&&!slider.drag.active&&s->settings_job.kind!=KS_WRITE_JOB&&s->job.fd<0&&s->light_job.fd<0&&s->lifecycle_job.fd<0){
            const char *helper=getenv("KAARNE_PLATFORM");
            if(s->idle_restore_pending){
                s->idle_restore_pending=false;
                if(!idle_light_command(s,helper,true,NULL))s->idle_dim_active=true;
            }else if(ka_idle_take(s->d,s->idle_counter,&s->idle_blank)){
                s->idle_dim.pending=false;
                if(s->quick)quick_close(s,true);
                if(ka_blank_open(s->d,s->root,&s->blank,root_w,root_h)&&idle_light_available()){
                    if(idle_light_command(s,helper,false,"100"))s->idle_dim_active=true;
                }
            }else if(ka_idle_take(s->d,s->idle_counter,&s->idle_dim)){
                /* A mouse movement can reset IDLETIME without dismissing
                 * the blank. Never turn the light back on under that frame. */
                if(!s->blank.window){
                    char pct[16];snprintf(pct,sizeof pct,"%d",s->idle_dim_percent);
                    if(idle_light_command(s,helper,false,pct))s->idle_dim_active=true;
                }
            }
        }
        if(s->view==EXT_SETTINGS_VIEW&&s->visible&&s->settings_job.fd<0&&!session_suspending){
            KsPage *p=extension_page(s);if(p&&p->refresh){p->refresh=false;p->failed=false;if(!extension_command(s,KS_READ_JOB,s->extensions->current,-1)){p->loaded=false;p->failed=true;s->extensions->restart_pending=0;}s->dirty=1;s->damage=(KuRect){0};}
        }
        bool about=s->visible&&s->view==EXT_SETTINGS_VIEW&&extension_page(s)&&!strcmp(extension_page(s)->id,"kaarne.about");
        if(!about){
            if(s->job.kind==KA_BANNER_JOB)job_cancel(s);
            free(s->banner);s->banner=NULL;s->banner_failed=false;
        }else if(!s->banner&&!s->banner_failed&&!s->need_catalog&&s->job.fd<0&&!session_suspending&&!modal&&!s->quick){
            if(!banner_start(s))s->banner_failed=true;
        }
        if(s->need_catalog&&s->job.fd<0&&!editing)catalog_start(s);
        if(!panel_mode&&!fullscreen_active&&!session_suspending&&s->wifi==1&&s->wifi_enabled!=0&&!s->wifi_monitor&&
           s->job.fd<0&&!s->quick&&!modal&&*s->wifi_interface&&monotonic_ms()>=connectivity_due){
            const char *provider=getenv("KAARNE_CONNECTIVITY_COMMAND");
            connectivity_due=monotonic_ms()+((provider&&*provider)?300000ul:60000ul);
            if(provider&&*provider)connectivity_command(s,provider,1);
            else if(access("/usr/bin/nmcli",X_OK)==0)connectivity_command(s,"/usr/bin/nmcli",0);
        }
        /* SSID is a presentation detail, queried only while relevant. Do
         * not run on synthetic sysfs or preempt pending hardware actions. */
        if(!session_suspending&&!s->blank.window&&!modal&&!s->confirm&&!*s->message&&!getenv("KAARNE_SYSFS_ROOT")&&
           s->wifi==1&&s->wifi_enabled!=0&&!s->wifi_monitor&&*s->wifi_interface&&
           (s->quick||(s->visible&&s->view==NETWORK_SETTINGS))&&s->job.fd<0&&monotonic_ms()>=ssid_due){
            ssid_due=monotonic_ms()+30000ul;ssid_command(s);
        }
        bool wants_modal=s->confirm||*s->message;
        if(modal&&!wants_modal)modal_close(s);
        if(modal){if(s->dirty)modal_draw(s);}
        else{
            if(s->dirty&&s->visible){body(s);if(s->quick)quick_update(s);}
            else if(s->dirty&&s->quick){quick_update(s);s->dirty=0;}
            if(!session_suspending&&!s->blank.window&&wants_modal&&(s->visible||s->quick))modal_open(s);
        }
        if(!s->blank.window&&!modal&&(s->visible||s->quick||tab_count||s->status_visible||s->panel_visible)&&s->job.fd<0&&!s->need_catalog&&ui_wanted_count){
            ui_icons_start(s,ui_wanted,ui_wanted_count);ui_wanted_count=0;
        }
        if(!s->blank.window&&!modal&&s->visible&&s->job.fd<0&&!s->need_catalog&&visible_count)icons_start(s,visible_apps,visible_count);
        if(!s->blank.window&&!modal&&s->job.fd<0&&!s->need_catalog&&tab_icon_count)icons_start(s,tab_icon_apps,tab_icon_count);
        
        if(config_changed){config_changed=0;config_save(s);}
        XFlush(s->d);
        if(XPending(s->d))continue;
        struct pollfd p[]={{ConnectionNumber(s->d),POLLIN,0},{s->watch,POLLIN,0},{s->job.eof?-1:s->job.fd,POLLIN|POLLHUP,0},{signal_fd,POLLIN,0},{battery_fd,POLLIN,0},{s->settings_job.eof?-1:s->settings_job.fd,POLLIN|POLLHUP,0},{s->light_job.eof?-1:s->light_job.fd,POLLIN|POLLHUP,0},{s->lifecycle_job.eof?-1:s->lifecycle_job.fd,POLLIN|POLLHUP,0}};
        int timeout=!panel_mode&&!fullscreen_active?(int)((60-time(NULL)%60)*1000):-1;
        /* Keep the fallback deadline independent of unrelated input or jobs. */
        if(!panel_mode&&!fullscreen_active){
            unsigned long elapsed=monotonic_ms()-battery_last;
            int remain=elapsed>=15000?0:(int)(15000-elapsed);
            if(timeout<0||timeout>remain)timeout=remain;
        }
        if(power_key_deadline){
            long remaining=(long)(power_key_deadline-monotonic_ms());int delay=remaining>0?(int)remaining:0;
            if(timeout<0||delay<timeout)timeout=delay;
        }
        int key_wait=physical_enabled?ka_buttons_wait(&physical_keys,monotonic_ms()):-1;if(key_wait>=0&&(timeout<0||key_wait<timeout))timeout=key_wait;
        int tab_delay=tab_wait(s);if(tab_delay>=0&&(timeout<0||tab_delay<timeout))timeout=tab_delay;
        int hold_delay=quick_hold_wait(s);if(hold_delay>=0&&(timeout<0||hold_delay<timeout))timeout=hold_delay;
        int light_delay=light_wait(s);if(light_delay>=0&&(timeout<0||light_delay<timeout))timeout=light_delay;
        int wait=job_wait_ms(s);if(wait>=0&&(timeout<0||wait<timeout))timeout=wait;
        if(!session_suspending&&!s->blank.window&&!modal&&!s->confirm&&!*s->message&&!getenv("KAARNE_SYSFS_ROOT")&&s->job.fd<0&&
           s->wifi==1&&s->wifi_enabled!=0&&!s->wifi_monitor&&*s->wifi_interface&&(s->quick||(s->visible&&s->view==NETWORK_SETTINGS))){
            unsigned long now=monotonic_ms();int retry=ssid_due<=now?0:(int)(ssid_due-now);
            if(timeout<0||retry<timeout)timeout=retry;
        }
        if(s->view==USB_SETTINGS&&tether_retry_at&&s->job.fd<0){
            unsigned long now=monotonic_ms();int retry=tether_retry_at<=now?0:(int)(tether_retry_at-now);
            if(timeout<0||retry<timeout)timeout=retry;
        }
        int rc=poll(p,sizeof p/sizeof p[0],timeout);
        if(rc<0){if(errno==EINTR)continue;break;}
        if(p[0].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[1].revents&POLLIN){char buf[16384];while(read(s->watch,buf,sizeof buf)>0){}close(s->watch);s->watch=watch_apps();s->need_catalog=1;icon_cache_clear(s);}
        
        if(p[3].revents&POLLIN){
            struct signalfd_siginfo info;while(read(signal_fd,&info,sizeof info)==sizeof info){
                if(info.ssi_signo==SIGTERM||info.ssi_signo==SIGINT)s->running=0;
                else job_reap(s);
            }
        }
        if((p[2].revents&(POLLIN|POLLHUP|POLLERR))||(s->job.eof&&s->job.reaped)){
            int kind=s->job.kind;bool named=kind==2&&s->job.count&&s->job.ids[0]&&s->job.ids[0][0]=='@';uint64_t epoch=s->catalog_epoch;job_read(s);if(named&&s->job.fd<0)draw_panels(s,1,1);if((kind==2||epoch!=s->catalog_epoch)&&s->job.fd<0)draw_tabs(s);if(epoch!=s->catalog_epoch){ku_cancel(&s->input);pressed_window=None;}if(kind==10&&s->job.fd<0)draw_panels(s,1,0);if((kind==4||kind==KA_WIFI_JOB||kind==7||kind==8||kind==9)&&s->job.fd<0){sample(s);draw_panels(s,1,0);if(s->quick&&!modal)quick_update(s);if(kind==4&&s->view==USB_SETTINGS)query_tether(s,"status");if(kind==KA_WIFI_JOB&&s->view==EXT_SETTINGS_VIEW){KsPage *page=extension_page(s);if(page&&!strcmp(page->id,"kaarne.wifi"))page->refresh=true;}if(kind==7&&s->view==USB_SETTINGS&&s->tether_state==2&&monotonic_ms()<tether_retry_until)tether_retry_at=monotonic_ms()+1000ul;}
        }
        if((p[5].revents&(POLLIN|POLLHUP|POLLERR))||(s->settings_job.eof&&s->settings_job.reaped)){
            settings_job_read(s);
            if(s->settings_job.fd<0){refresh_timezone();draw_panels(s,1,0);if(s->confirm==7){KsPage *page=extension_page(s);s->confirm=0;if(page&&page->restart_field&&!extension_command(s,KS_WRITE_JOB,s->extensions->current,page->restart_field-1))snprintf(s->message,sizeof s->message,"%s",_("Unable to start system action"));}}
        }
        if((p[6].revents&(POLLIN|POLLHUP|POLLERR))||(s->light_job.eof&&s->light_job.reaped)){
            light_job_read(s);
            if(s->light_job.fd<0){sample_backlight(s);draw_panels(s,1,0);}
        }
        if((p[7].revents&(POLLIN|POLLHUP|POLLERR))||(s->lifecycle_job.eof&&s->lifecycle_job.reaped)){
            lifecycle_job_read(s);
            if(s->lifecycle_job.fd<0){sample(s);draw_panels(s,1,0);}
        }
        job_timeout(s);
        if(p[4].revents&(POLLERR|POLLHUP|POLLNVAL)){close(battery_fd);battery_fd=-1;}
        bool power_event=battery_fd>=0&&(p[4].revents&POLLIN)&&battery_event(battery_fd);
        if(power_event||(!panel_mode&&!fullscreen_active&&monotonic_ms()-battery_last>=15000)){
            battery_changed(s);battery_last=monotonic_ms();
        }
        int minute=(int)(time(NULL)/60);
        if(minute!=clock_minute&&!panel_mode&&!fullscreen_active){clock_minute=minute;sample(s);if(s->wifi!=1)s->wifi_connectivity=0;draw_panels(s,1,0);if(s->visible&&s->view==HOME&&clock_widget.w>0&&!s->dirty){s->dirty=1;s->damage=clock_widget;}}
    }
    ka_idle_destroy(s->d,&s->idle_sleep);ka_idle_destroy(s->d,&s->idle_dim);
    ka_idle_destroy(s->d,&s->idle_blank);ka_idle_destroy(s->d,&s->idle_off);
    quick_close(s,false);ka_blank_close(s->d,&s->blank);close_sleep_cover(s);
    modal_close(s);if(battery_fd>=0)close(battery_fd);
    job_cancel(s);settings_job_cancel(s);light_job_cancel(s);lifecycle_job_cancel(s);if(editing)cancel_edit(s);snapshot_clear();
    if(s->watch>=0)close(s->watch);
    if(signal_fd>=0)close(signal_fd);
    free(s->banner);ks_free(s->extensions);catalog_free(s);for(int i=0;i<s->slot_count;i++)free(s->slots[i].id);free(s->slots);
    icon_cache_clear(s);
    for(int i=0;i<s->page_capacity;i++)free(s->page_names[i]);
    free(s->page_names);
    for(int i=0;i<FOLDER_LIMIT;i++)free(s->folder_names[i]);
    if(icon_image)XDestroyImage(icon_image);
    XFreeColors(s->d,s->ui.colormap,gray,16,0);
    if(s->ic)XDestroyIC(s->ic);
    if(s->im)XCloseIM(s->im);
    ku_close(&s->ui);XCloseDisplay(s->d);free(s);return logout_requested?42:0;
}
