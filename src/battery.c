/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "battery.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>

static bool field(const char *root,const char *name,const char *key,char *out,size_t size){
    char path[4096];int n=snprintf(path,sizeof path,"%s/%s/%s",root,name,key);
    if(n<0||(size_t)n>=sizeof path)return false;
    FILE *f=fopen(path,"r");if(!f)return false;
    bool ok=fgets(out,(int)size,f)!=NULL;fclose(f);
    if(ok)out[strcspn(out,"\r\n")]=0;
    return ok;
}
Battery battery_read(const char *root){
    Battery result={-1,BAT_UNKNOWN};
    DIR *dir=opendir(root);if(!dir)return result;
    struct dirent *e;char chosen[256]={0},v[64];
    while((e=readdir(dir))){
        if(e->d_name[0]=='.'||strlen(e->d_name)>=sizeof chosen||
           (*chosen&&strcmp(e->d_name,chosen)>=0))continue;
        if(!field(root,e->d_name,"type",v,sizeof v)||strcmp(v,"Battery"))continue;
        if(field(root,e->d_name,"scope",v,sizeof v)&&!strcmp(v,"Device"))continue;
        if(field(root,e->d_name,"present",v,sizeof v)&&!strcmp(v,"0"))continue;
        int percent;char extra;
        if(!field(root,e->d_name,"capacity",v,sizeof v)||
           sscanf(v,"%d %c",&percent,&extra)!=1||percent<0||percent>100)continue;
        BatteryStatus status=BAT_UNKNOWN;
        if(field(root,e->d_name,"status",v,sizeof v)){
            if(!strcmp(v,"Charging"))status=BAT_CHARGING;
            else if(!strcmp(v,"Full"))status=BAT_FULL;
            else if(strcmp(v,"Unknown"))status=BAT_OTHER;
        }
        result=(Battery){percent,status};
        snprintf(chosen,sizeof chosen,"%s",e->d_name);
    }
    closedir(dir);return result;
}
bool battery_equal(Battery a,Battery b){return a.percent==b.percent&&a.status==b.status;}
void battery_label(Battery b,char label[16]){
    if(b.status==BAT_FULL)snprintf(label,16,"FULL");
    else if(b.percent>=0)snprintf(label,16,"%d%%",b.percent);
    else snprintf(label,16,"—");
}
