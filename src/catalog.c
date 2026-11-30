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
#define JOB_LIMIT (8u*1024u*1024u)

static unsigned hash_id(const char *id){
    unsigned h=2166136261u;for(;*id;id++)h=(h^(unsigned char)*id)*16777619u;return h&(INDEX_LIMIT-1);
}
int app_find(Shell *s,const char *id){
    if(!id)return -1;
    unsigned n=hash_id(id);
    for(unsigned k=0;k<INDEX_LIMIT;k++,n=(n+1)&(INDEX_LIMIT-1)){
        int i=s->app_index[n]-1;
        if(i<0)return -1;
        if(!strcmp(s->apps[i].id,id))return i;
    }
    return -1;
}
static void index_add(Shell *s,int i){
    unsigned n=hash_id(s->apps[i].id);
    while(s->app_index[n])n=(n+1)&(INDEX_LIMIT-1);
    s->app_index[n]=i+1;
}
void catalog_free(Shell *s){
    for(int i=0;i<s->app_count;i++){
        free(s->apps[i].id);free(s->apps[i].name);free(s->apps[i].categories);free(s->apps[i].detail);
    }
    s->app_count=0;memset(s->app_index,0,sizeof s->app_index);
}
static int cmp(const void *a,const void *b){
    const App *x=a,*y=b;int n=strcoll(x->name,y->name);return n?n:strcmp(x->id,y->id);
}
static void parse_catalog(Shell *s,char *data){
    catalog_free(s);
    char *save=NULL;
    for(char *line=strtok_r(data,"\n",&save);line&&s->app_count<APP_LIMIT;line=strtok_r(NULL,"\n",&save)){
        char *f[4]={line};int n=1;
        for(char *p=line;*p&&n<4;p++)if(*p=='\t'){*p=0;f[n++]=p+1;}
        if(n!=4||!*f[0]||!*f[1]||app_find(s,f[0])>=0)continue;
        App a={.id=strdup(f[0]),.name=strdup(f[1]),.categories=strdup(f[2]),.detail=strdup(f[3]),.slot=-1};
        if(!a.id||!a.name||!a.categories||!a.detail){free(a.id);free(a.name);free(a.categories);free(a.detail);break;}
        s->apps[s->app_count]=a;index_add(s,s->app_count++);
    }
    qsort(s->apps,(size_t)s->app_count,sizeof(App),cmp);
    memset(s->app_index,0,sizeof s->app_index);for(int i=0;i<s->app_count;i++)index_add(s,i);
    slots_reconcile(s);
}
static uint64_t now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000+(uint64_t)t.tv_nsec/1000000;}
static int start(Shell *s,int kind,char **args){
    if(s->job.fd>=0)return 0;
    int p[2];if(pipe2(p,O_CLOEXEC)<0)return 0;
    pid_t pid=fork();
    if(pid==0){
        sigset_t empty;sigemptyset(&empty);sigprocmask(SIG_SETMASK,&empty,NULL);
        close(p[0]);if(dup2(p[1],STDOUT_FILENO)<0)_exit(126);close(p[1]);
        execvp(args[0],args);_exit(127);
    }
    close(p[1]);
    if(pid<0){close(p[0]);return 0;}
    if(fcntl(p[0],F_SETFL,O_NONBLOCK)<0){close(p[0]);kill(pid,SIGTERM);return 0;}
    s->job=(Job){.fd=p[0],.pid=pid,.kind=kind,.deadline=now_ms()+30000};
    return 1;
}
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
int run_command(Shell *s,const char *file,const char *op,const char *value){
    if(!file||!*file)return 0;
    char *args[]={(char *)file,(char *)op,(char *)value,NULL};
    return start(s,4,args);
}
int job_wait_ms(Shell *s){
    if(s->job.fd<0)return -1;
    uint64_t now=now_ms();return now>=s->job.deadline?0:(int)(s->job.deadline-now);
}
void job_timeout(Shell *s){
    if(s->job.fd>=0&&job_wait_ms(s)==0){int kind=s->job.kind;job_cancel(s);if(kind==5||kind==6)s->form_ready=1;snprintf(s->message,sizeof s->message,"%s",_("Operation timed out"));s->dirty=1;s->damage=(KuRect){0};}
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
    char *args[]={KAARNE_HELPER,"launch",s->apps[i].id,NULL};
    return start(s,3,args);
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
void job_cancel(Shell *s){
    Job *j=&s->job;
    if(j->fd>=0)close(j->fd);
    if(j->pid>0&&!j->reaped)kill(j->pid,SIGKILL);
    for(int i=0;i<j->count;i++)free(j->ids[i]);
    free(j->data);*j=(Job){.fd=-1};
}
void job_reap(Shell *s){
    int status;pid_t pid;
    while((pid=waitpid(-1,&status,WNOHANG))>0){
        if(pid==s->job.pid){s->job.reaped=1;s->job.status=status;}
    }
}
void job_read(Shell *s){
    Job *j=&s->job;char b[8192];ssize_t n=0;
    if(j->fd<0)return;
    while(!j->eof&&(n=read(j->fd,b,sizeof b))>0){
        if(j->len+(size_t)n>JOB_LIMIT){job_cancel(s);snprintf(s->message,sizeof s->message,"%s",_("Catalog limit exceeded"));s->dirty=1;return;}
        if(j->len+(size_t)n+1>j->cap){
            size_t cap=j->cap?j->cap*2:16384;
            if(cap<j->len+(size_t)n+1)cap=j->len+(size_t)n+1;
            char *p=realloc(j->data,cap);if(!p){job_cancel(s);return;}j->data=p;j->cap=cap;
        }
        memcpy(j->data+j->len,b,(size_t)n);j->len+=(size_t)n;j->data[j->len]=0;
    }
    if(n<0&&(errno==EAGAIN||errno==EINTR))return;
    j->eof=1;job_reap(s);
    if(!j->reaped)return;
    int ok=WIFEXITED(j->status)&&WEXITSTATUS(j->status)==0;
    j->pid=0;
    if(ok&&j->kind==1){char empty[1]={0};ku_cancel(&s->input);parse_catalog(s,j->data?j->data:empty);}
    else if(ok&&j->kind==2&&j->len==(size_t)j->count*(1+ICON_SIZE*ICON_SIZE)){
        for(int i=0;i<j->count;i++)icon_store(s,j->ids[i],(unsigned char *)j->data+i*(1+ICON_SIZE*ICON_SIZE));
    }else if(ok&&j->kind==5&&j->data){
        char *fields[5]={j->data};int n=1;for(char *p=j->data;*p&&n<5;p++)if(*p=='\t'){*p=0;fields[n++]=p+1;}
        if(n==5){snprintf(s->form_name,sizeof s->form_name,"%s",fields[0]);snprintf(s->form_exec,sizeof s->form_exec,"%s",fields[1]);snprintf(s->form_path,sizeof s->form_path,"%s",fields[2]);snprintf(s->form_icon,sizeof s->form_icon,"%s",fields[3]);s->form_terminal=atoi(fields[4])!=0;s->form_ready=1;}
    }else if(ok&&j->kind==6){s->need_catalog=1;s->form_ready=2;}
    else if(!ok&&(j->kind==5||j->kind==6)){s->form_ready=1;snprintf(s->message,sizeof s->message,"%s",_("Shortcut operation failed"));}
    else if(j->kind==4&&!ok)snprintf(s->message,sizeof s->message,"%s",_("System action failed"));
    else if(j->kind==3&&!ok)snprintf(s->message,sizeof s->message,"%s",_("Application launch failed"));
    else if(!ok&&j->kind==1)snprintf(s->message,sizeof s->message,"%s",_("Application catalog unavailable"));
    else if(!ok&&j->kind==2){unsigned char empty[1+ICON_SIZE*ICON_SIZE]={0};for(int i=0;i<j->count;i++)icon_store(s,j->ids[i],empty);}
    job_cancel(s);s->dirty=1;s->damage=(KuRect){0};
}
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
