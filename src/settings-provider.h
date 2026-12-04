/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_SETTINGS_PROVIDER_H
#define KAARNE_SETTINGS_PROVIDER_H
#include <stdbool.h>
#include <stddef.h>
enum { KS_PAGES=48, KS_FIELDS=98, KS_OPTIONS=1024, KS_VALUE=256 };
enum { KS_READ_JOB=12, KS_WRITE_JOB=13, KS_FILE_JOB=17 };
typedef enum { KS_CHOICE, KS_NUMBER, KS_SWITCH, KS_STATUS, KS_ACTION, KS_TEXT, KS_SECRET, KS_FILE, KS_SLIDER } KsType;
typedef struct { char *id,*label; bool disabled,directory; } KsOption;
typedef struct { int source; char *value; } KsCondition; /* source is field index + 1 */
typedef struct {
    char *id,*label,*suffixes; KsType type;
    int min,max,step,option_count,actual,draft;
    int declared_min,declared_max,declared_step;
    KsOption *options;
    bool dynamic;
    KsCondition visible_if,enabled_if;
    char *status, *input; /* Allocated only for applicable types on an open page. */
} KsField;
typedef struct KsPage {
    char *id,*label,*slot,*parent,*icon,*confirm,*provider;
    char icon_tag[66];
    int group,count,refresh_field,restart_field; /* Field index + 1, or zero. */
    bool loaded,refresh,failed,builtin,section,autosave;
    KsField *fields;
    /* Optional compiled-in page: quick read in the shell, async command for writes. */
    bool (*native_read)(struct KsPage *,void *display);
    bool (*native_command)(const struct KsPage *,int field,char **argv,size_t capacity);
} KsPage;
typedef struct {
    KsPage *pages[KS_PAGES]; int count,current,choice,return_page,job_page;
    int confirm_field,edit_field,gesture_key,job_field,restart_pending;
    int parent_pages[KS_PAGES];
    unsigned char gestures[32];
    char filter[KS_VALUE],directory[KS_VALUE],file_directory[KS_VALUE],read_value[KS_VALUE];
} KsCatalog;
KsCatalog *ks_load(const char *path,bool russian);
void ks_free(KsCatalog *);
int ks_find(const KsCatalog *,const char *);
KsCatalog *ks_builtin(const char *,bool);
KsCatalog *ks_discover(KsCatalog *,const char *,bool);
void ks_clear_input(KsPage *);
void ks_unload(KsPage *);
bool ks_file_list(KsField *,const char *);
bool ks_file_state(KsField *,const char *,size_t);
void ks_file_close(KsField *);
bool ks_buttons(KsCatalog *,const char *,bool);
int ks_slot(const KsCatalog *,const char *);
bool ks_native_parent(const char *);
bool ks_has_children(const KsCatalog *,const char *);
bool ks_state(KsPage *,const char *,size_t);
bool ks_changed(const KsPage *);
bool ks_valid(const KsField *,int);
bool ks_visible(const KsPage *,int);
bool ks_interactive(const KsPage *,int);
void ks_apply_conditions(KsPage *);
/* A module supplies immutable definitions; the catalog owns a deep copy.
 * Initial native API supports status, switch, fixed choice and action fields. */
bool ks_register_native(KsCatalog *,const KsPage *);
bool ks_refresh_native(KsPage *,void *display);
bool ks_native_status(KsField *,const char *);
void kaarne_platform_register(KsCatalog *,bool russian);
const char *ks_value(const KsField *,char *,size_t);
#endif
