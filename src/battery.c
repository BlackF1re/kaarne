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

/* Standard power_supply voltage_now values are microvolts. Never infer
 * input voltage from online status or a battery's design voltage. */
void battery_voltages(const char *root,int *battery_uv,int *input_uv){
    *battery_uv=*input_uv=-1;
    DIR *dir=opendir(root);if(!dir)return;
    struct dirent *e;char type[64],v[64],chosen[256]={0},input[256]={0};
    while((e=readdir(dir))){
        const char *name=e->d_name;
        if(name[0]=='.'||strlen(name)>=sizeof chosen||!field(root,name,"type",type,sizeof type))continue;
        bool bat=!strcmp(type,"Battery");
        if(bat){
            int capacity;char extra;
            if((*chosen&&strcmp(name,chosen)>=0)||
               (field(root,name,"scope",v,sizeof v)&&!strcmp(v,"Device"))||
               (field(root,name,"present",v,sizeof v)&&!strcmp(v,"0"))||
               !field(root,name,"capacity",v,sizeof v)||sscanf(v,"%d %c",&capacity,&extra)!=1||capacity<0||capacity>100)continue;
            snprintf(chosen,sizeof chosen,"%s",name);
            *battery_uv=-1;
        }else{
            if(strcmp(type,"Mains")&&strncmp(type,"USB",3)&&strcmp(type,"Wireless"))continue;
            if((*input&&strcmp(name,input)>=0)||!field(root,name,"online",v,sizeof v)||strcmp(v,"1"))continue;
        }
        int voltage;char extra;
        if(!field(root,name,"voltage_now",v,sizeof v)||sscanf(v,"%d %c",&voltage,&extra)!=1||voltage<=0)continue;
        if(bat)*battery_uv=voltage;
        else{*input_uv=voltage;snprintf(input,sizeof input,"%s",name);}
    }
    closedir(dir);
}
