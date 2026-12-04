/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "shell.h"
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <signal.h>
#include <time.h>
#include <limits.h>
#ifndef KAARNE_HELPER
#define KAARNE_HELPER "/usr/libexec/kaarne/desktop"
#endif
#ifndef KAARNE_WIFI_HELPER
#define KAARNE_WIFI_HELPER "/usr/libexec/kaarne/wifi"
#endif
#define JOB_LIMIT (8u*1024u*1024u)

static unsigned hash_id(const char *id){
    unsigned h=2166136261u;for(;*id;id++)h=(h^(unsigned char)*id)*16777619u;return h;
}
int app_find(Shell *s,const char *id){
    if(!id||!s->index_size)return -1;
    unsigned mask=s->index_size-1,n=hash_id(id)&mask;
    for(unsigned k=0;k<s->index_size;k++,n=(n+1)&mask){
        int i=(int)s->app_index[n]-1;
        if(i<0)return -1;
        if(!strcmp(s->apps[i].id,id))return i;
    }
    return -1;
}
static void index_add(Shell *s,int i){
    unsigned mask=s->index_size-1,n=hash_id(s->apps[i].id)&mask;
    while(s->app_index[n])n=(n+1)&mask;
    s->app_index[n]=(uint16_t)(i+1);
}
void catalog_free(Shell *s){
    free(s->apps);free(s->app_index);free(s->catalog_data);
    s->apps=NULL;s->app_index=NULL;s->catalog_data=NULL;s->app_count=0;s->index_size=0;
}
static int cmp(const void *a,const void *b){
    const App *x=a,*y=b;int n=strcoll(x->name,y->name);return n?n:strcmp(x->id,y->id);
}
/* Own the helper buffer rather than copying every field into separate allocations. */
static int parse_catalog(Shell *s,char *data){
    unsigned limit=0,capacity=1;
    if(data&&*data){limit=1;for(char *p=data;*p&&limit<APP_LIMIT;p++)if(*p=='\n'&&p[1])limit++;}
    while(capacity<2*limit)capacity*=2;
    App *apps=limit?calloc(limit,sizeof *apps):NULL;
    uint16_t *index=calloc(capacity,sizeof *index);
    if((limit&&!apps)||!index){free(apps);free(index);return 0;}
    catalog_free(s);s->apps=apps;s->app_index=index;s->index_size=capacity;s->catalog_data=data;
    char *save=NULL;
    for(char *line=data?strtok_r(data,"\n",&save):NULL;line&&(unsigned)s->app_count<limit;line=strtok_r(NULL,"\n",&save)){
        char *f[4]={line};int n=1;
        for(char *p=line;*p&&n<4;p++)if(*p=='\t'){*p=0;f[n++]=p+1;}
        if(n!=4||!*f[0]||!*f[1]||app_find(s,f[0])>=0)continue;
        s->apps[s->app_count]=(App){.id=f[0],.name=f[1],.categories=f[2],.detail=f[3],.slot=-1};
        index_add(s,s->app_count++);
    }
    if(s->app_count>1)qsort(s->apps,(size_t)s->app_count,sizeof(App),cmp);
    memset(s->app_index,0,capacity*sizeof *index);
    for(int i=0;i<s->app_count;i++)index_add(s,i);
    slots_reconcile(s);return 1;
}
static uint64_t now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000+(uint64_t)t.tv_nsec/1000000;}
static Job *job_slot(Shell *s,int kind){
    if(kind==KS_READ_JOB||kind==KS_WRITE_JOB||kind==KS_FILE_JOB)return &s->settings_job;
    if(kind==KA_LIGHT_LEVEL_JOB||kind==KA_LIGHT_TOGGLE_JOB)return &s->light_job;
    if(kind==KA_LIFECYCLE_JOB)return &s->lifecycle_job;
    return &s->job;
}
static void cancel_slot(Shell *,Job *);
static int start_input(Shell *s,int kind,char **args,const char *input){
    Job *j=job_slot(s,kind);
    if(j->fd>=0)return 0;
    int p[2],in[2]={-1,-1};if(pipe2(p,O_CLOEXEC)<0)return 0;
    if(input){
        if(pipe2(in,O_CLOEXEC)<0){close(p[0]);close(p[1]);return 0;}
        size_t n=strlen(input);
        if(n>=KS_VALUE||write(in[1],input,n)!=(ssize_t)n||write(in[1],"\n",1)!=1){
            close(in[0]);close(in[1]);close(p[0]);close(p[1]);return 0;
        }
        close(in[1]);
    }
    pid_t pid=fork();
    if(pid==0){
        if(setpgid(0,0)<0)_exit(126);
        sigset_t empty;sigemptyset(&empty);sigprocmask(SIG_SETMASK,&empty,NULL);
        close(p[0]);if(dup2(p[1],STDOUT_FILENO)<0)_exit(126);close(p[1]);
        if(in[0]>=0){if(dup2(in[0],STDIN_FILENO)<0)_exit(126);close(in[0]);}
        execvp(args[0],args);_exit(127);
    }
    close(p[1]);if(in[0]>=0)close(in[0]);
    if(pid<0){close(p[0]);return 0;}
    (void)setpgid(pid,pid);
    if(fcntl(p[0],F_SETFL,O_NONBLOCK)<0){close(p[0]);kill(-pid,SIGTERM);return 0;}
    *j=(Job){.fd=p[0],.pid=pid,.kind=kind,.deadline=now_ms()+30000};
    return 1;
}
static int start(Shell *s,int kind,char **args){return start_input(s,kind,args,NULL);}
int catalog_start(Shell *s){
    char *args[]={KAARNE_HELPER,"catalog",NULL};
    if(!start(s,1,args))return 0;
    s->need_catalog=0;return 1;
}
Icon *icon_get(Shell *s,const char *id){
    for(int i=0;i<ICON_CACHE;i++)if(s->icons[i].id&&!strcmp(s->icons[i].id,id)){
        s->icons[i].age=(unsigned)++s->icon_clock;return &s->icons[i];
    }
    return NULL;
}
int icons_start(Shell *s,const int *apps,int n){
    if(s->job.fd>=0)return 0;
    char *args[ICON_CACHE+3]={KAARNE_HELPER,"icons"};
    int count=0;
    for(int i=0;i<n&&count<ICON_CACHE;i++){
        if(apps[i]<0||apps[i]>=s->app_count)continue;
        char *id=s->apps[apps[i]].id;
        if(icon_get(s,id))continue;
        int seen=0;for(int j=0;j<count;j++)if(!strcmp(args[j+2],id))seen=1;
        if(!seen)args[2+count++]=id;
    }
    if(!count||!start(s,2,args))return 0;
    s->job.count=count;
    for(int i=0;i<count;i++)s->job.ids[i]=strdup(args[2+i]);
    return 1;
}
/* The same disposable helper, bounded cache and cancellation path as app icons. */
int ui_icons_start(Shell *s,const char *const *names,int n){
    if(s->job.fd>=0)return 0;
    char *args[ICON_CACHE+3]={KAARNE_HELPER,"icons"};
    int count=0;
    for(int i=0;i<n&&count<ICON_CACHE;i++){
        if(!names[i]||names[i][0]!='@'||icon_get(s,names[i]))continue;
        args[2+count++]=(char *)names[i];
    }
    if(!count||!start(s,2,args))return 0;
    s->job.count=count;
    for(int i=0;i<count;i++)s->job.ids[i]=strdup(args[2+i]);
    return 1;
}
int run_command(Shell *s,const char *file,const char *op,const char *value){
    if(!file||!*file)return 0;
    char *args[]={(char *)file,(char *)op,(char *)value,NULL};
    int kind=4;
    if(!strcmp(op,"reboot")||!strcmp(op,"poweroff")||!strcmp(op,"suspend")||!strcmp(op,"suspend-idle")||!strcmp(op,"poweroff-idle")||
       (!strcmp(op,"button-action")&&value&&(!strcmp(value,"sys-reboot")||!strcmp(value,"sys-poweroff"))))kind=KA_LIFECYCLE_JOB;
    else if(!strcmp(op,"light-level")||!strcmp(op,"frontlight"))kind=KA_LIGHT_LEVEL_JOB;
    else if(!strcmp(op,"light-on")||!strcmp(op,"light-off"))kind=KA_LIGHT_TOGGLE_JOB;
    else if(!strcmp(op,"wifi-on")||!strcmp(op,"wifi-off"))kind=KA_WIFI_JOB;
    if(kind!=KA_LIFECYCLE_JOB&&s->settings_job.kind==KS_WRITE_JOB)return 0;
    return start(s,kind,args);
}
int extension_command(Shell *s,int kind,int page,int field){
    if(!s->extensions||page<0||page>=s->extensions->count)return 0;
    KsPage *p=s->extensions->pages[page];
    if(p->native_read){
        if(s->settings_job.fd>=0)return 0;
        if(kind==KS_READ_JOB){(void)ks_refresh_native(p,s->d);return 1;}
        if(kind!=KS_WRITE_JOB||!p->native_command||!p->loaded||
           s->light_job.fd>=0||s->lifecycle_job.fd>=0||s->job.kind==4||
           s->job.kind==7||s->job.kind==8||s->job.kind==9||s->job.kind==KA_WIFI_JOB)return 0;
        if(field>=0&&(field>=p->count||p->fields[field].type!=KS_ACTION))return 0;
        char *native_args[2*KS_FIELDS+4]={0};
        if(!p->native_command(p,field,native_args,sizeof native_args/sizeof native_args[0])||
           !native_args[0]||native_args[0][0]!='/'||
           native_args[sizeof native_args/sizeof native_args[0]-1])return 0;
        if(!start(s,kind,native_args))return 0;
        s->extensions->job_page=page;s->extensions->job_field=field;
        s->settings_job.deadline=now_ms()+120000;return 1;
    }
    const char *helper=p->builtin?"/usr/libexec/kaarne/settings-backend":p->provider;
    if(!helper||helper[0]!='/')return 0;
    char *args[2*KS_FIELDS+4]={(char *)helper,kind==KS_READ_JOB?"settings-read":field<0?"settings-write":"settings-invoke",p->id};
    char values[KS_FIELDS][32];int n=3;const char *secret=NULL;
    if(kind==KS_WRITE_JOB){
        if(s->light_job.fd>=0||s->lifecycle_job.fd>=0||s->job.kind==4||s->job.kind==7||s->job.kind==8||s->job.kind==9||s->job.kind==KA_WIFI_JOB)return 0;
        if(field>=0){
            if(field>=p->count||p->fields[field].type!=KS_ACTION)return 0;
            args[n++]=p->fields[field].id;
        }else for(int i=0;i<p->count;i++){
            KsField *f=&p->fields[i];if(f->type==KS_STATUS||f->type==KS_ACTION)continue;
            const char *v=ks_value(f,values[i],sizeof values[i]);if(!v)return 0;
            if(f->type==KS_SECRET)secret=f->input;
            args[n++]=f->id;args[n++]=(char *)v;
        }
    }else if(kind==KS_READ_JOB){
        if(p->refresh_field&&s->extensions->read_value[0]){
            args[n++]=p->fields[p->refresh_field-1].id;args[n++]=s->extensions->read_value;
        }
    }else return 0;
    args[n]=NULL;
    if(!start_input(s,kind,args,secret))return 0;
    ks_clear_input(p);s->extensions->job_page=page;s->extensions->job_field=field;
    if(kind==KS_WRITE_JOB)s->settings_job.deadline=now_ms()+120000;
    return 1;
}
int extension_file_command(Shell *s,int page,int field,const char *dir){
    KsCatalog *c=s->extensions;
    if(!c||page<0||page>=c->count||field<0||field>=c->pages[page]->count||!dir||strlen(dir)>=KS_VALUE)return 0;
    KsField *f=&c->pages[page]->fields[field];
    if(f->type!=KS_FILE)return 0;
    char *args[]={"/usr/libexec/kaarne/settings-backend","--list-files",(char *)dir,f->suffixes,NULL};
    if(!start(s,KS_FILE_JOB,args))return 0;
    c->job_page=page;snprintf(c->file_directory,sizeof c->file_directory,"%s",dir);return 1;
}
static void extension_result(Shell *s,int kind,int result,const char *data,size_t len){
    bool ok=result==1;
    KsCatalog *c=s->extensions;if(!c||c->job_page<0||c->job_page>=c->count)return;
    KsPage *p=c->pages[c->job_page];c->job_page=-1;
    if(kind==KS_FILE_JOB){
        int i=c->choice;
        if(c->current>=0&&c->pages[c->current]==p&&i>=0&&i<p->count){
            if(ok&&ks_file_state(&p->fields[i],data,len)){snprintf(c->directory,sizeof c->directory,"%s",c->file_directory);s->app_page=0;}
            else snprintf(s->message,sizeof s->message,"%s",_("Unable to open directory"));
        }
     }else if(kind==KS_READ_JOB){
        p->loaded=ok&&ks_state(p,data,len);p->failed=!p->loaded;
        if(c->restart_pending){
            if(p->loaded&&c->restart_pending==c->current+1&&c->pages[c->current]==p&&s->view==EXT_SETTINGS_VIEW)s->confirm=7;
            c->restart_pending=0;
        }
        if(p->loaded&&p->refresh_field){
            KsField *f=&p->fields[p->refresh_field-1];char buf[32];
            const char *v=ks_value(f,buf,sizeof buf);
            if(v)snprintf(c->read_value,sizeof c->read_value,"%s",v);
        }
    }
    else{if(ok&&c->job_field<0&&p->restart_field&&c->current>=0&&c->pages[c->current]==p)c->restart_pending=c->current+1;p->loaded=false;p->refresh=true;p->failed=!ok;if(ok&&p->builtin&&(!strcmp(p->id,"kaarne.icons")||!strcmp(p->id,"kaarne.font")))s->settings_return=true;if(!ok)snprintf(s->message,sizeof s->message,"%s",result<0?_("Operation outcome uncertain; re-reading actual values"):_("Settings action failed; re-reading actual values"));}
}
int idle_light_command(Shell *s,const char *file,bool restore,const char *value){
    if(!file||!*file||s->settings_job.kind==KS_WRITE_JOB)return 0;
    char *args[]={(char *)file,restore?"light-undim":"light-dim",(char *)value,NULL};
    return start(s,restore?9:8,args);
}
int tether_command(Shell *s,const char *file,const char *op){
    if(!file||!*file||(s->settings_job.kind==KS_WRITE_JOB&&strcmp(op,"status")))return 0;
    char *args[]={(char *)file,(char *)op,NULL};return start(s,7,args);
}
int connectivity_command(Shell *s,const char *file,int custom){
    char *args[]={(char *)file,custom?s->wifi_interface:"networking",custom?NULL:"connectivity",NULL};
    if(!start(s,10,args))return 0;
    s->job.deadline=now_ms()+5000;return 1;
}
int ssid_command(Shell *s){
    if(access(KAARNE_WIFI_HELPER,X_OK)!=0)return 0;
    char *args[]={KAARNE_WIFI_HELPER,"ssid",s->wifi_interface,NULL};
    if(!start(s,11,args))return 0;
    s->job.deadline=now_ms()+4000;return 1;
}
static int slot_wait_ms(Job *j){
    if(j->fd<0)return -1;
    uint64_t now=now_ms();return now>=j->deadline?0:(int)(j->deadline-now);
}
int job_wait_ms(Shell *s){
    Job *jobs[]={&s->job,&s->settings_job,&s->light_job,&s->lifecycle_job};int result=-1;
    for(unsigned i=0;i<sizeof jobs/sizeof jobs[0];i++){
        int delay=slot_wait_ms(jobs[i]);if(delay>=0&&(result<0||delay<result))result=delay;
    }
    return result;
}
void job_timeout(Shell *s){
    Job *jobs[]={&s->job,&s->settings_job,&s->light_job,&s->lifecycle_job};
    for(unsigned i=0;i<sizeof jobs/sizeof jobs[0];i++){
        Job *j=jobs[i];if(slot_wait_ms(j)!=0)continue;
        int kind=j->kind;cancel_slot(s,j);
        if(kind==10){s->wifi_connectivity=0;continue;}
        if(kind==11){s->wifi_ssid[0]=0;s->dirty=1;s->damage=(KuRect){0};continue;}
        if(kind==5||kind==6)s->form_ready=1;
        if(kind==7)s->tether_state=-1;
        if(kind==8)s->idle_restore_pending=true;
        snprintf(s->message,sizeof s->message,"%s",_("Operation timed out"));
        s->dirty=1;s->damage=(KuRect){0};
    }
}
int request_details(Shell *s,int i){
    if(i<0||i>=s->app_count)return 0;
    char *args[]={KAARNE_HELPER,"details",s->apps[i].id,NULL};return start(s,5,args);
}
int save_shortcut(Shell *s,const char *id){
    char *args[]={KAARNE_HELPER,"shortcut",(char *)id,s->form_name,s->form_exec,s->form_path,s->form_icon,s->form_terminal?"true":"false",NULL};
    return start(s,6,args);
}
int launch_app(Shell *s,int i){
    if(i<0||i>=s->app_count)return 0;
    if(s->launch_pid>0)return 0;
    pid_t pid=fork();
    if(pid==0){
        sigset_t empty;sigemptyset(&empty);sigprocmask(SIG_SETMASK,&empty,NULL);
        execlp(KAARNE_HELPER,KAARNE_HELPER,"launch",s->apps[i].id,(char *)NULL);
        _exit(127);
    }
    if(pid<0)return 0;
    s->launch_pid=pid;
    return 1;
}
static void icon_store(Shell *s,const char *id,const unsigned char *p){
    if(!id)return;
    int i=0;
    for(int k=0;k<ICON_CACHE;k++){
        if(!s->icons[k].id){i=k;break;}
        if(s->icons[k].age<s->icons[i].age)i=k;
    }
    char *copy=strdup(id);if(!copy)return;
    unsigned char *data=NULL;
    if(p[0]){
        data=malloc(ICON_SIZE*ICON_SIZE);
        if(!data){free(copy);return;}
        memcpy(data,p+1,ICON_SIZE*ICON_SIZE);
    }
    free(s->icons[i].id);free(s->icons[i].data);
    s->icons[i]=(Icon){.id=copy,.data=data,.found=p[0]!=0,.age=(unsigned)++s->icon_clock};
}
void icon_cache_clear(Shell *s){
    for(int i=0;i<ICON_CACHE;i++){
        free(s->icons[i].id);free(s->icons[i].data);s->icons[i]=(Icon){0};
    }
}
static void cancel_slot(Shell *s,Job *j){
    if(j->kind==KS_READ_JOB||j->kind==KS_WRITE_JOB||j->kind==KS_FILE_JOB)extension_result(s,j->kind,j->kind==KS_WRITE_JOB?-1:0,NULL,0);
    if(j->fd>=0)close(j->fd);
    if(j->pid>0)kill(-j->pid,SIGKILL);
    for(int i=0;i<j->count;i++)free(j->ids[i]);
    free(j->data);*j=(Job){.fd=-1};
}
void job_cancel(Shell *s){cancel_slot(s,&s->job);}
void settings_job_cancel(Shell *s){if(s->settings_job.kind==KS_FILE_JOB&&s->extensions)s->extensions->job_page=-1;cancel_slot(s,&s->settings_job);}
void light_job_cancel(Shell *s){cancel_slot(s,&s->light_job);}
void lifecycle_job_cancel(Shell *s){cancel_slot(s,&s->lifecycle_job);}
void job_reap(Shell *s){
    int status;pid_t pid;
    while((pid=waitpid(-1,&status,WNOHANG))>0){
        Job *jobs[]={&s->job,&s->settings_job,&s->light_job,&s->lifecycle_job};
        for(unsigned i=0;i<sizeof jobs/sizeof jobs[0];i++)if(pid==jobs[i]->pid){jobs[i]->reaped=1;jobs[i]->status=status;}
        if(pid==s->launch_pid){
            s->launch_pid=0;
            if(!WIFEXITED(status)||WEXITSTATUS(status)!=0){
                snprintf(s->message,sizeof s->message,"%s",_("Application launch failed"));
                s->dirty=1;s->damage=(KuRect){0};
            }
        }

    }
}
static void read_slot(Shell *s,Job *j){
    char b[8192];ssize_t n=0;
    if(j->fd<0)return;
    while(!j->eof&&(n=read(j->fd,b,sizeof b))>0){
        if(j->len+(size_t)n>((j->kind==KS_READ_JOB||j->kind==KS_WRITE_JOB||j->kind==KS_FILE_JOB)?524288u:JOB_LIMIT)){cancel_slot(s,j);snprintf(s->message,sizeof s->message,"%s",_("Catalog limit exceeded"));s->dirty=1;return;}
        if(j->len+(size_t)n+1>j->cap){
            size_t cap=j->cap?j->cap*2:16384;
            if(cap<j->len+(size_t)n+1)cap=j->len+(size_t)n+1;
            char *p=realloc(j->data,cap);if(!p){cancel_slot(s,j);return;}j->data=p;j->cap=cap;
        }
        memcpy(j->data+j->len,b,(size_t)n);j->len+=(size_t)n;j->data[j->len]=0;
    }
    if(n<0&&(errno==EAGAIN||errno==EINTR))return;
    j->eof=1;job_reap(s);
    if(!j->reaped)return;
    int ok=WIFEXITED(j->status)&&WEXITSTATUS(j->status)==0;
    j->pid=0;
    if(j->kind==KS_READ_JOB||j->kind==KS_WRITE_JOB||j->kind==KS_FILE_JOB){extension_result(s,j->kind,ok?1:(!WIFEXITED(j->status)||WEXITSTATUS(j->status)==3)?-1:0,j->data,j->len);}
    else if(ok&&j->kind==1){
        ku_cancel(&s->input);
        if(j->data){char *compact=realloc(j->data,j->len+1);if(compact)j->data=compact;}
        if(parse_catalog(s,j->data))j->data=NULL;
        else snprintf(s->message,sizeof s->message,"%s",_("Not enough memory"));
    }
    else if(ok&&j->kind==2&&j->len==(size_t)j->count*(1+ICON_SIZE*ICON_SIZE)){
        for(int i=0;i<j->count;i++)icon_store(s,j->ids[i],(unsigned char *)j->data+i*(1+ICON_SIZE*ICON_SIZE));
    }else if(ok&&j->kind==5&&j->data){
        char *fields[5]={j->data};int n=1;for(char *p=j->data;*p&&n<5;p++)if(*p=='\t'){*p=0;fields[n++]=p+1;}
        if(n==5){snprintf(s->form_name,sizeof s->form_name,"%s",fields[0]);snprintf(s->form_exec,sizeof s->form_exec,"%s",fields[1]);snprintf(s->form_path,sizeof s->form_path,"%s",fields[2]);snprintf(s->form_icon,sizeof s->form_icon,"%s",fields[3]);s->form_terminal=atoi(fields[4])!=0;s->form_ready=1;}
    }else if(ok&&j->kind==6){s->need_catalog=1;s->form_ready=2;}
    else if(!ok&&(j->kind==5||j->kind==6)){s->form_ready=1;snprintf(s->message,sizeof s->message,"%s",_("Shortcut operation failed"));}
    else if(j->kind==11){
        bool valid=ok&&j->data&&j->len>0&&j->len<sizeof s->wifi_ssid;
        for(size_t i=0;valid&&i<j->len;i++)
            if((unsigned char)j->data[i]<32||j->data[i]==127)valid=false;
        char name[sizeof s->wifi_ssid]={0};
        if(valid)memcpy(name,j->data,j->len);
        if(strcmp(name,s->wifi_ssid)){
            memcpy(s->wifi_ssid,name,sizeof name);
            s->dirty=1;s->damage=(KuRect){0};
        }
        cancel_slot(s,j);return;
    }
    else if(j->kind==10){
        s->wifi_connectivity=0;
        if(ok&&j->data){
            char *end=strchr(j->data,'\n');
            if(end){*end++=0;int dbm=0;char extra[2];if(sscanf(end,"%d %1s",&dbm,extra)==1&&dbm<0&&dbm>=-120)s->wifi_dbm=dbm;}
            if(!strcmp(j->data,"full"))s->wifi_connectivity=1;
            else if(!strcmp(j->data,"portal")||!strcmp(j->data,"limited")||!strcmp(j->data,"none"))s->wifi_connectivity=2;
        }
        cancel_slot(s,j);return;
    }
    else if(j->kind==7){
        s->tether_state=-1;
        if(ok&&j->data){
            if(!strcmp(j->data,"on\n"))s->tether_state=1;
            else if(!strcmp(j->data,"off\n"))s->tether_state=0;
            else if(!strcmp(j->data,"pending\n"))s->tether_state=2;
        }
        if(!ok)snprintf(s->message,sizeof s->message,"%s",_("System action failed"));
    }
    else if(j->kind==8||j->kind==9){
        if(j->kind==9&&ok)s->idle_dim_active=false;
        if(j->kind==8&&!ok)s->idle_restore_pending=true;
        if(!ok)snprintf(s->message,sizeof s->message,"%s",_("System action failed"));
    }
    else if((j->kind==4||j->kind==KA_WIFI_JOB||j->kind==KA_LIGHT_LEVEL_JOB||j->kind==KA_LIGHT_TOGGLE_JOB||j->kind==KA_LIFECYCLE_JOB)&&!ok)snprintf(s->message,sizeof s->message,"%s",_("System action failed"));
    else if(!ok&&j->kind==1)snprintf(s->message,sizeof s->message,"%s",_("Application catalog unavailable"));
    else if(!ok&&j->kind==2){unsigned char empty[1+ICON_SIZE*ICON_SIZE]={0};for(int i=0;i<j->count;i++)icon_store(s,j->ids[i],empty);}
    cancel_slot(s,j);s->dirty=1;s->damage=(KuRect){0};
}
void job_read(Shell *s){read_slot(s,&s->job);}
void settings_job_read(Shell *s){read_slot(s,&s->settings_job);}
void light_job_read(Shell *s){read_slot(s,&s->light_job);}
void lifecycle_job_read(Shell *s){read_slot(s,&s->lifecycle_job);}
static void watch_tree(int fd,const char *path,int depth,int *budget){
    if(depth>12||*budget<=0)return;
    if(inotify_add_watch(fd,path,IN_CREATE|IN_DELETE|IN_MOVED_FROM|IN_MOVED_TO|IN_CLOSE_WRITE|IN_DELETE_SELF|IN_MOVE_SELF)>=0)(*budget)--;
    DIR *d=opendir(path);if(!d)return;
    struct dirent *e;
    while((e=readdir(d))&&*budget>0){
        if(e->d_name[0]=='.')continue;
        char p[4096];int n=snprintf(p,sizeof p,"%s/%s",path,e->d_name);
        struct stat st;
        if(n>0&&(size_t)n<sizeof p&&!lstat(p,&st)&&S_ISDIR(st.st_mode))watch_tree(fd,p,depth+1,budget);
    }
    closedir(d);
}
static void watch_base(int fd,const char *base,int *budget){
    char path[4096];int n=snprintf(path,sizeof path,"%s/applications",base);
    if(n<=0||(size_t)n>=sizeof path)return;
    if(inotify_add_watch(fd,base,IN_CREATE|IN_DELETE|IN_MOVED_TO|IN_MOVED_FROM)>=0)(*budget)--;
    watch_tree(fd,path,0,budget);
    n=snprintf(path,sizeof path,"%s/icons",base);
    if(n>0&&(size_t)n<sizeof path)watch_tree(fd,path,0,budget);
}
int watch_apps(void){
    int fd=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);if(fd<0)return -1;
    int budget=2048;
    const char *home=getenv("XDG_DATA_HOME");
    if(home&&home[0]=='/')watch_base(fd,home,&budget);
    else if((home=getenv("HOME"))){char p[4096];if(snprintf(p,sizeof p,"%s/.local/share",home)<(int)sizeof p)watch_base(fd,p,&budget);}
    const char *dirs=getenv("XDG_DATA_DIRS");if(!dirs||!*dirs)dirs="/usr/local/share:/usr/share";
    char *copy=strdup(dirs),*save=NULL;
    if(copy){for(char *p=strtok_r(copy,":",&save);p&&budget>0;p=strtok_r(NULL,":",&save))if(p[0]=='/')watch_base(fd,p,&budget);free(copy);}
    const char *cfg=getenv("XDG_CONFIG_HOME");char path[4096];int n=-1;
    if(cfg&&cfg[0]=='/')n=snprintf(path,sizeof path,"%s/gtk-3.0",cfg);
    else if((cfg=getenv("HOME")))n=snprintf(path,sizeof path,"%s/.config/gtk-3.0",cfg);
    if(n>0&&(size_t)n<sizeof path)watch_tree(fd,path,0,&budget);
    return fd;
}
