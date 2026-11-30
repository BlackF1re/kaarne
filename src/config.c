/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
static void mkdirs(char *p){
    for(char *q=p+1;*q;q++)if(*q=='/'){*q=0;mkdir(p,0700);*q='/';}
}
static int bounded(int v,int lo,int hi,int fallback){return v<lo||v>hi?fallback:v;}
void config_load(Shell *s){
    s->columns=4;s->rows=3;s->auto_add=1;s->show_labels=1;s->panel_height=72;s->panel_visible=1;s->widget_mask=3;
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
            else if(sscanf(line,"widgets=%d",&v)==1)s->widget_mask=bounded(v,0,3,3);
            else if(sscanf(line,"panel=%d",&v)==1)s->panel_height=bounded(v,64,96,72);
            else if(sscanf(line,"visible=%d",&v)==1)s->panel_visible=!!v;
            else if(sscanf(line,"page=%d",&v)==1)s->page=bounded(v,0,SLOT_LIMIT-1,0);
            else if(sscanf(line,"start=%d",&v)==1)s->start_page=bounded(v,0,SLOT_LIMIT-1,0);
            else if(sscanf(line,"count=%d",&v)==1)s->slot_count=bounded(v,0,SLOT_LIMIT,0);
            else if(sscanf(line,"slot=%d %d %n",&n,&v,&version)==2&&n>=0&&n<SLOT_LIMIT&&v>=0&&v<=2&&version>0){
                char *id=line+version;id[strcspn(id,"\r\n")]=0;
                if(strlen(id)>4096)continue;
                free(s->slots[n].id);s->slots[n]=(Slot){*id?strdup(id):NULL,v};
                if(n>=s->slot_count)s->slot_count=n+1;
            }
        }
    }
    fclose(f);
}
void config_save(Shell *s){
    if(!*s->config)return;
    mkdirs(s->config);
    char tmp[4200];if(snprintf(tmp,sizeof tmp,"%s.XXXXXX",s->config)>=(int)sizeof tmp)return;
    int fd=mkstemp(tmp);if(fd<0)return;
    FILE *f=fdopen(fd,"w");if(!f){close(fd);unlink(tmp);return;}
    fprintf(f,"version=1\ncolumns=%d\nrows=%d\nauto=%d\nlabels=%d\ntheme=%d\nwidgets=%d\npanel=%d\nvisible=%d\npage=%d\nstart=%d\ncount=%d\n",
        s->columns,s->rows,s->auto_add,s->show_labels,s->theme,s->widget_mask,s->panel_height,s->panel_visible,s->page,s->start_page,s->slot_count);
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].id)fprintf(f,"slot=%d %d %s\n",i,s->slots[i].state,s->slots[i].id);
    int ok=!fflush(f)&&!fsync(fd);if(fclose(f))ok=0;
    if(ok&&rename(tmp,s->config)==0)return;
    unlink(tmp);
}
void slots_reconcile(Shell *s){
    /* state 0 visible, 1 removed from home, 2 hidden from catalog. */
    for(int i=0;i<s->slot_count;i++)if(s->slots[i].id&&!s->slots[i].state&&app_find(s,s->slots[i].id)<0){
        free(s->slots[i].id);s->slots[i].id=NULL;
    }
    if(s->auto_add)for(int a=0;a<s->app_count;a++){
        int seen=0,i=0;
        for(;i<s->slot_count;i++)if(s->slots[i].id&&!strcmp(s->slots[i].id,s->apps[a].id)){seen=1;break;}
        if(seen)continue;
        for(i=0;i<s->slot_count&&s->slots[i].id;i++){}
        if(i>=SLOT_LIMIT)break;
        char *id=strdup(s->apps[a].id);if(!id)break;
        s->slots[i]=(Slot){id,0};if(i==s->slot_count)s->slot_count++;
    }
    config_save(s);
}
