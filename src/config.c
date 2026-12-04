/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
static int mkdirs(char *p){
    for(char *q=p+1;*q;q++)if(*q=='/'){
        *q=0;int rc=mkdir(p,0700),err=errno;*q='/';
        if(rc<0&&err!=EEXIST){errno=err;return 0;}
    }
    return 1;
}
static int save_error(Shell *s,int err){
    fprintf(stderr,"Kaarne: cannot save %s: %s\n",*s->config?s->config:"configuration",strerror(err));
    s->config_notice=1;s->dirty=1;s->damage=(KuRect){0};
    return 0;
}
static int bounded(int v,int lo,int hi,int fallback){return v<lo||v>hi?fallback:v;}
static int memory_error(Shell *s){snprintf(s->message,sizeof s->message,"%s",_("Not enough memory"));s->dirty=1;s->damage=(KuRect){0};return 0;}
int slots_reserve(Shell *s,int need){
    if(need<0||need>SLOT_LIMIT)return 0;
    if(need<=s->slot_capacity)return 1;
    int n=s->slot_capacity?s->slot_capacity:16;
    while(n<need)n*=2;
    Slot *p=realloc(s->slots,(size_t)n*sizeof *p);if(!p)return memory_error(s);
    memset(p+s->slot_capacity,0,(size_t)(n-s->slot_capacity)*sizeof *p);
    s->slots=p;s->slot_capacity=n;return 1;
}
int pages_reserve(Shell *s,int need){
    if(need<0||need>PAGE_LIMIT)return 0;
    if(need<=s->page_capacity)return 1;
    int n=s->page_capacity?s->page_capacity:8;while(n<need)n*=2;
    char **p=realloc(s->page_names,(size_t)n*sizeof *p);if(!p)return memory_error(s);
    memset(p+s->page_capacity,0,(size_t)(n-s->page_capacity)*sizeof *p);
    s->page_names=p;s->page_capacity=n;return 1;
}
const char *page_name(const Shell *s,int page){return page>=0&&page<s->page_capacity?s->page_names[page]:NULL;}
void config_load(Shell *s){
    s->columns=4;s->rows=3;s->auto_add=1;s->show_labels=1;s->panel_height=72;s->panel_visible=1;s->widget_mask=0;s->font_percent=100;s->panel_keys=7;s->idle_dim_percent=50;s->battery_label_visible=1;s->wifi_label_visible=1;s->status_mask=STATUS_ALL;s->status_position=-1;s->status_visible=1;s->tabs_height=64;s->tabs_position=1;s->tabs_hold=750;
    const char *base=getenv("XDG_CONFIG_HOME");
    if(base&&base[0]=='/'){
        if(snprintf(s->config,sizeof s->config,"%s/kaarne/desktop.conf",base)>=(int)sizeof s->config)s->config[0]=0;
    }else if((base=getenv("HOME"))&&base[0]=='/'){
        if(snprintf(s->config,sizeof s->config,"%s/.config/kaarne/desktop.conf",base)>=(int)sizeof s->config)s->config[0]=0;
    }
    FILE *f=*s->config?fopen(s->config,"r"):NULL;if(!f)return;
    char line[8192];int version=0;
    if(fgets(line,sizeof line,f)&&sscanf(line,"version=%d",&version)==1&&version==1){
        while(fgets(line,sizeof line,f)){
            int n=0,v=0;
            if(sscanf(line,"columns=%d",&v)==1)s->columns=bounded(v,3,5,4);
            else if(sscanf(line,"rows=%d",&v)==1)s->rows=bounded(v,2,6,3);
            else if(sscanf(line,"auto=%d",&v)==1)s->auto_add=!!v;
            else if(sscanf(line,"labels=%d",&v)==1)s->show_labels=!!v;
            else if(sscanf(line,"theme=%d",&v)==1)s->theme=bounded(v,0,2,0);
            else if(sscanf(line,"widgets=%d",&v)==1)s->widget_mask=bounded(v,0,63,0);
            else if(sscanf(line,"panel=%d",&v)==1)s->panel_height=bounded(v,24,112,72);
            else if(sscanf(line,"visible=%d",&v)==1)s->panel_visible=!!v;
            else if(sscanf(line,"position=%d",&v)==1)s->panel_position=bounded(v,0,3,0);
            else if(sscanf(line,"status_visible=%d",&v)==1)s->status_visible=!!v;
            else if(sscanf(line,"status_extra=%d",&v)==1)s->status_extra=bounded(v,-40,32,0);
            else if(sscanf(line,"status_position=%d",&v)==1)s->status_position=bounded(v,-1,3,-1);
            else if(sscanf(line,"status_mask=%d",&v)==1)s->status_mask=bounded(v,0,STATUS_ALL,STATUS_ALL);
            else if(sscanf(line,"battery_label=%d",&v)==1)s->battery_label_visible=!!v;
            else if(sscanf(line,"wifi_label=%d",&v)==1)s->wifi_label_visible=!!v;
            else if(sscanf(line,"tabs=%d",&v)==1)s->tabs_visible=!!v;
            else if(sscanf(line,"tabs_position=%d",&v)==1)s->tabs_position=bounded(v,0,3,1);
            else if(sscanf(line,"tabs_height=%d",&v)==1)s->tabs_height=bounded(v,24,144,64);
            else if(sscanf(line,"tabs_hold=%d",&v)==1)s->tabs_hold=bounded(v,300,5000,750);
            else if(sscanf(line,"keys=%d",&v)==1)s->panel_keys=bounded(v,1,15,7);
            else if(sscanf(line,"font=%d",&v)==1)s->font_percent=bounded(v,85,120,100);
            else if(sscanf(line,"idle_minutes=%d",&v)==1)s->idle_minutes=bounded(v,0,999,0);
            else if(sscanf(line,"sleep_mode=%d",&v)==1)s->sleep_mode=bounded(v,0,2,0);
            else if(sscanf(line,"idle_dim_minutes=%d",&v)==1)s->idle_dim_minutes=bounded(v,0,999,0);
            else if(sscanf(line,"idle_dim_percent=%d",&v)==1)s->idle_dim_percent=bounded(v,1,100,50);
            else if(sscanf(line,"idle_blank_minutes=%d",&v)==1)s->idle_blank_minutes=bounded(v,0,999,0);
            else if(sscanf(line,"idle_off_minutes=%d",&v)==1)s->idle_off_minutes=bounded(v,0,999,0);
            else if(sscanf(line,"page=%d",&v)==1)s->page=bounded(v,0,SLOT_LIMIT-1,0);
            else if(sscanf(line,"start=%d",&v)==1)s->start_page=bounded(v,0,SLOT_LIMIT-1,0);
            else if(sscanf(line,"count=%d",&v)==1){v=bounded(v,0,SLOT_LIMIT,0);if(v>s->slot_count&&slots_reserve(s,v))s->slot_count=v;}
            else if(sscanf(line,"slot=%d %d %n",&n,&v,&version)==2&&n>=0&&n<SLOT_LIMIT&&v>=0&&v<=3&&version>0){
                char *id=line+version;id[strcspn(id,"\r\n")]=0;
                if(strlen(id)>4096||!slots_reserve(s,n+1))continue;
                free(s->slots[n].id);s->slots[n]=(Slot){.id=*id?strdup(id):NULL,.state=v};
                if(n>=s->slot_count)s->slot_count=n+1;
            }else if(sscanf(line,"folder_slot=%d %d",&n,&v)==2&&n>=0&&n<SLOT_LIMIT&&v>0&&v<=FOLDER_LIMIT){
                if(!slots_reserve(s,n+1))continue;
                free(s->slots[n].id);s->slots[n]=(Slot){.state=4,.folder=v};if(n>=s->slot_count)s->slot_count=n+1;
            }else if(sscanf(line,"member=%d %d",&n,&v)==2&&n>=0&&n<SLOT_LIMIT&&v>0&&v<=FOLDER_LIMIT){
                if(n<s->slot_count&&s->slots[n].state==3)s->slots[n].folder=v;
            }else if(sscanf(line,"folder_name=%d %n",&n,&version)==1&&n>=0&&n<FOLDER_LIMIT&&version>0){
                char *name=line+version;name[strcspn(name,"\r\n")]=0;free(s->folder_names[n]);s->folder_names[n]=strndup(name,159);
            }else if(sscanf(line,"page_name=%d %n",&n,&version)==1&&n>=0&&n<PAGE_LIMIT&&version>0){
                if(!pages_reserve(s,n+1))continue;
                char *name=line+version;name[strcspn(name,"\r\n")]=0;free(s->page_names[n]);s->page_names[n]=strndup(name,159);
            }
        }
    }
    fclose(f);
    for(int i=0;i<s->slot_count;i++)if((s->slots[i].state==3||s->slots[i].state==4)&&(s->slots[i].folder<=0||s->slots[i].folder>FOLDER_LIMIT||!s->folder_names[s->slots[i].folder-1])){
        if(s->slots[i].state==3){s->slots[i].state=0;s->slots[i].folder=0;}else s->slots[i]=(Slot){0};
    }
}
int config_save(Shell *s){
    if(!*s->config)return save_error(s,EINVAL);
    if(!mkdirs(s->config))return save_error(s,errno);
    char tmp[4200];if(snprintf(tmp,sizeof tmp,"%s.XXXXXX",s->config)>=(int)sizeof tmp)return save_error(s,ENAMETOOLONG);
    int fd=mkstemp(tmp);if(fd<0)return save_error(s,errno);
    FILE *f=fdopen(fd,"w");if(!f){int err=errno;close(fd);unlink(tmp);return save_error(s,err);}
    fprintf(f,"version=1\ncolumns=%d\nrows=%d\nauto=%d\nlabels=%d\ntheme=%d\nwidgets=%d\npanel=%d\nvisible=%d\npage=%d\nstart=%d\ncount=%d\nposition=%d\nkeys=%d\nfont=%d\n",
        s->columns,s->rows,s->auto_add,s->show_labels,s->theme,s->widget_mask,s->panel_height,s->panel_visible,s->page,s->start_page,s->slot_count,s->panel_position,s->panel_keys,s->font_percent);
    fprintf(f,"status_mask=%d\nstatus_position=%d\nstatus_visible=%d\nstatus_extra=%d\n",s->status_mask,s->status_position,s->status_visible,s->status_extra);
    fprintf(f,"battery_label=%d\nwifi_label=%d\ntabs=%d\ntabs_position=%d\ntabs_height=%d\ntabs_hold=%d\n",s->battery_label_visible,s->wifi_label_visible,s->tabs_visible,s->tabs_position,s->tabs_height,s->tabs_hold);
    fprintf(f,"idle_minutes=%d\nsleep_mode=%d\nidle_dim_minutes=%d\nidle_dim_percent=%d\nidle_blank_minutes=%d\nidle_off_minutes=%d\n",s->idle_minutes,s->sleep_mode,s->idle_dim_minutes,s->idle_dim_percent,s->idle_blank_minutes,s->idle_off_minutes);
    for(int i=0;i<FOLDER_LIMIT;i++)if(s->folder_names[i])fprintf(f,"folder_name=%d %s\n",i,s->folder_names[i]);
    for(int i=0;i<s->page_capacity;i++)if(s->page_names[i])fprintf(f,"page_name=%d %s\n",i,s->page_names[i]);
    for(int i=0;i<s->slot_count;i++){
        Slot *p=&s->slots[i];
        if(p->id){fprintf(f,"slot=%d %d %s\n",i,p->state,p->id);if(p->state==3)fprintf(f,"member=%d %d\n",i,p->folder);}
        else if(p->state==4)fprintf(f,"folder_slot=%d %d\n",i,p->folder);
    }
    int err=0;
    if(ferror(f))err=EIO;
    if(fflush(f)&&!err)err=errno;
    if(!err&&fsync(fd))err=errno;
    if(fclose(f)&&!err)err=errno;
    if(!err){if(rename(tmp,s->config)==0){s->config_notice=0;return 1;}err=errno;}
    unlink(tmp);return save_error(s,err);
}
int slot_empty(const Slot *p){return !p->id&&p->state!=4;}
void slots_index(Shell *s){
    s->catalog_epoch++;
    for(int i=0;i<s->app_count;i++)s->apps[i].slot=-1;
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].id){
        int a=app_find(s,s->slots[i].id);if(a>=0)s->apps[a].slot=i;
    }
}
int slot_allocate(Shell *s){
    for(int i=0;i<s->slot_count;i++)if(slot_empty(&s->slots[i]))return i;
    if(s->slot_count>=SLOT_LIMIT||!slots_reserve(s,s->slot_count+1))return -1;
    return s->slot_count++;
}
void slots_reconcile(Shell *s){
    int changed=0;
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].id&&(s->slots[i].state==0||s->slots[i].state==3)&&app_find(s,s->slots[i].id)<0){
        free(s->slots[i].id);s->slots[i]=(Slot){0};changed=1;
    }
    slots_index(s);
    int hole=0;
    if(s->auto_add)for(int a=0;a<s->app_count;a++){
        if(s->apps[a].slot>=0)continue;
        while(hole<s->slot_count&&!slot_empty(&s->slots[hole]))hole++;
        if(hole>=SLOT_LIMIT||!slots_reserve(s,hole+1))break;
        char *id=strdup(s->apps[a].id);if(!id)break;
        s->slots[hole]=(Slot){.id=id};s->apps[a].slot=hole;
        if(hole==s->slot_count)s->slot_count++;
        hole++;changed=1;
    }
    if(changed||access(s->config,F_OK))config_save(s);
}
int page_swap(Shell *s,int a,int b,int per){
    if(per<=0||per>30||a<0||b<0||a>=PAGE_LIMIT||b>=PAGE_LIMIT||
        (a+1)*per>SLOT_LIMIT||(b+1)*per>SLOT_LIMIT)return 0;
    int end=(a>b?a+1:b+1)*per;
    int named=page_name(s,a)||page_name(s,b);
    if(!slots_reserve(s,end)||(named&&!pages_reserve(s,a>b?a+1:b+1)))return 0;
    if(end>s->slot_count)s->slot_count=end;
    for(int i=0;i<per;i++){
        Slot tmp=s->slots[a*per+i];s->slots[a*per+i]=s->slots[b*per+i];s->slots[b*per+i]=tmp;
    }
    if(named){char *name=s->page_names[a];s->page_names[a]=s->page_names[b];s->page_names[b]=name;}
    if(s->page==a)s->page=b;else if(s->page==b)s->page=a;
    if(s->start_page==a)s->start_page=b;else if(s->start_page==b)s->start_page=a;
    slots_index(s);return 1;
}
int page_remove(Shell *s,int page,int per){
    if(per<=0||per>30||page<0||page>=PAGE_LIMIT||s->slot_count<=per)return 0;
    int base=page*per;if(base>=s->slot_count)return 0;
    int n=s->slot_count-base<per?s->slot_count-base:per;
    Slot moved[30]={0};memcpy(moved,s->slots+base,(size_t)n*sizeof(Slot));
    memmove(s->slots+base,s->slots+base+n,(size_t)(s->slot_count-base-n)*sizeof(Slot));
    s->slot_count-=n;memset(s->slots+s->slot_count,0,(size_t)n*sizeof(Slot));
    if(page<s->page_capacity){free(s->page_names[page]);memmove(s->page_names+page,s->page_names+page+1,(size_t)(s->page_capacity-page-1)*sizeof(char *));s->page_names[s->page_capacity-1]=NULL;}
    if(s->start_page==page)s->start_page=0;else if(s->start_page>page)s->start_page--;
    if(s->page>=page)s->page=s->start_page;
    for(int i=0;i<n;i++)if(!slot_empty(&moved[i])){
        int target=-1;
        for(int j=s->start_page*per;j<(s->start_page+1)*per&&j<s->slot_count;j++)
            if(slot_empty(&s->slots[j])){target=j;break;}
        if(target<0)target=slot_allocate(s);
        if(target<0)abort(); /* Removing n slots guarantees space for n objects. */
        s->slots[target]=moved[i];
    }
    slots_index(s);return 1;
}
