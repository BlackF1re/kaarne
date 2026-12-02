/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_SETTINGS_PROVIDER_H
#define KAARNE_SETTINGS_PROVIDER_H
#include <stdbool.h>
#include <stddef.h>
enum { KS_PAGES=24, KS_FIELDS=12, KS_OPTIONS=24, KS_VALUE=128 };
enum { KS_READ_JOB=12, KS_WRITE_JOB=13 };
typedef enum { KS_CHOICE, KS_NUMBER, KS_SWITCH, KS_STATUS, KS_ACTION } KsType;
typedef struct { char *id,*label; bool disabled; } KsOption;
typedef struct {
    char *id,*label; KsType type;
    int min,max,step,option_count,actual,draft;
    KsOption options[KS_OPTIONS];
    char status[KS_VALUE];
} KsField;
typedef struct {
    char *id,*label,*slot,*confirm;
    int group,count;
    bool loaded,refresh,failed;
    KsField fields[KS_FIELDS];
} KsPage;
typedef struct {
    KsPage *pages[KS_PAGES]; int count,current,choice,return_page,job_page;
    int confirm_field;
} KsCatalog;
KsCatalog *ks_load(const char *path,bool russian);
void ks_free(KsCatalog *);
int ks_slot(const KsCatalog *,const char *);
bool ks_state(KsPage *,const char *,size_t);
bool ks_changed(const KsPage *);
bool ks_valid(const KsField *,int);
const char *ks_value(const KsField *,char *,size_t);
#endif
