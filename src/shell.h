/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_SHELL_H
#define KAARNE_SHELL_H
#include "kaarne/ui.h"
#include "battery.h"
#include "idle.h"
#include "blank.h"
#include "settings-provider.h"
#include <libintl.h>
#include <sys/types.h>
#include <X11/extensions/sync.h>
#define _(s) gettext(s)
#define APP_LIMIT 4096
#define SLOT_LIMIT 4096
#define ICON_SIZE 48
#define KA_BANNER_W 384
#define KA_BANNER_H 120
#define ICON_CACHE 64
#define TARGET_LIMIT 256
#define INDEX_LIMIT 8192
#define PAGE_LIMIT 4096
#define FOLDER_LIMIT 64
enum { STATUS_CLOCK=1, STATUS_DATE=2, STATUS_LIGHT=4, STATUS_WIFI=8, STATUS_BATTERY=16, STATUS_ALL=31 };
typedef struct {char *id,*name,*categories,*detail;int slot;} App;
typedef struct {char *id;int state,folder;} Slot;
/* 0: home, 1: suppressed, 2: hidden, 3: folder member, 4: folder tile. */
typedef struct {char *id;unsigned char *data;int found;unsigned age;} Icon;
typedef enum { HOME, APPS, WINDOWS, SETTINGS, DESKTOP, PAGES, EDIT, APPEARANCE,
    PANELS, INPUT, WIDGETS, WIDGET_SETTINGS, CATEGORIES, HIDDEN, PROPERTIES, FOLDER,
    QUICK, POWER, STATUS, SHORTCUT, RENAME, FOLDER_PICK, FOLDER_CHOOSE, POWER_SETTINGS, DISPLAY_SETTINGS, NETWORK_SETTINGS, IDLE_DIM_SETTINGS, IDLE_BLANK_SETTINGS, IDLE_SLEEP_SETTINGS, IDLE_OFF_SETTINGS, TABS_SETTINGS, STATUS_LABEL_SETTINGS, NAV_SETTINGS, USB_SETTINGS, LOCK_VIEW, POWERSAVE, EXT_SETTINGS_VIEW } View;
typedef struct {KuRect rect;int action,arg;uint32_t id;bool enabled;} Target;
typedef struct {int fd;pid_t pid;int kind;char *data;size_t len,cap;char *ids[ICON_CACHE];int count, eof, reaped, status; uint64_t deadline; } Job;
typedef struct {
    Display *d;Window root,win,top,bottom;KuCanvas ui;XIM im;XIC ic;
    Atom wm_delete,utf8,active,clients,name,net_state,skip_taskbar,net_type,desktop_type,dock_type,close,wm_protocols;
    int w,h,body_h,visible,running,view,previous,page,app_page,columns,rows,list,category;
    int auto_add,show_labels,theme,widget_mask,panel_height,panel_visible,selected,edit_slot,start_page;
    int panel_position,panel_keys,font_percent,battery_label_visible,wifi_label_visible,status_mask,status_position,status_visible,status_extra;
    int tabs_visible,tabs_position,tabs_height,tabs_hold;
    int idle_minutes, idle_event_base, sleep_mode, idle_dim_minutes, idle_dim_percent, idle_blank_minutes, idle_off_minutes;
    XSyncCounter idle_counter;
    KaIdleStage idle_sleep,idle_dim,idle_blank,idle_off;
    KaBlank blank;
    bool idle_dim_active,idle_restore_pending;
    Battery battery_state;
    int battery,light,light_enabled,light_level,wifi,wifi_enabled,wifi_dbm,wifi_monitor,wifi_connectivity;
    char wifi_interface[64],wifi_ssid[33],wifi_ssid_fallback[33];
    int tether_state; /* -1 unknown, 0 off, 1 on, 2 pending */
    bool light_can_toggle,light_can_set;int dirty,need_catalog,watch,quick,confirm,config_notice; KuRect damage;
    int app_count,slot_count,icon_clock,window_count;
    uint64_t catalog_epoch;
    App *apps;uint16_t *app_index;unsigned index_size;char *catalog_data;Slot *slots;int slot_capacity;Icon icons[ICON_CACHE];
    char **page_names;int page_capacity;char *folder_names[FOLDER_LIMIT];
    char form_name[160],form_exec[768],form_path[512],form_icon[512];
    int form_terminal,form_field,form_ready;KuEdit form_edit;
    Window windows[256];Target targets[TARGET_LIMIT];int target_count;
    KuInput input;KuEdit edit;char query[256];char message[256];char config[4096];char icon_theme[128];
    KsCatalog *extensions;
    Job job,settings_job,light_job,lifecycle_job;
    pid_t launch_pid;
    bool settings_return;
    unsigned char *banner;bool banner_failed;
} Shell;
int catalog_start(Shell *);
int banner_start(Shell *);
int icons_start(Shell *,const int *,int);
int ui_icons_start(Shell *,const char *const *,int);
void job_read(Shell *);
void job_reap(Shell *);
void job_cancel(Shell *);
void settings_job_cancel(Shell *);
void light_job_cancel(Shell *);
void settings_job_read(Shell *);
void light_job_read(Shell *);
void lifecycle_job_read(Shell *);
void lifecycle_job_cancel(Shell *);
enum { KA_LIGHT_LEVEL_JOB=14, KA_LIGHT_TOGGLE_JOB=15, KA_WIFI_JOB=16, KA_LIFECYCLE_JOB=18, KA_BANNER_JOB=19 };
int app_find(Shell *,const char *);
void catalog_free(Shell *);
int watch_apps(void);
void config_load(Shell *);
int config_save(Shell *);
void icon_cache_clear(Shell *);
void slots_reconcile(Shell *);
int launch_app(Shell *,int);
int run_command(Shell *,const char *,const char *,const char *);
int extension_command(Shell *,int,int,int);
int extension_file_command(Shell *,int,int,const char *);
int tether_command(Shell *,const char *,const char *);
int connectivity_command(Shell *,const char *,int);
int ssid_command(Shell *);
int idle_light_command(Shell *,const char *,bool,const char *);
int request_details(Shell *,int);
int save_shortcut(Shell *,const char *);
int slot_empty(const Slot *);
void slots_index(Shell *);
int slot_allocate(Shell *);
int page_remove(Shell *,int,int);
int page_swap(Shell *,int,int,int);
int slots_reserve(Shell *,int);
int pages_reserve(Shell *,int);
const char *page_name(const Shell *,int);
void job_timeout(Shell *);
int job_wait_ms(Shell *);
Icon *icon_get(Shell *,const char *);
#endif
