/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "battery.h"
#include "visual.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void field(const char *root,const char *name,const char *key,const char *value){
    char path[512];snprintf(path,sizeof path,"%s/%s",root,name);
    (void)mkdir(path,0700);
    snprintf(path,sizeof path,"%s/%s/%s",root,name,key);
    FILE *f=fopen(path,"w");assert(f);assert(fputs(value,f)>=0);assert(!fclose(f));
}
int main(void){
    char root[]="/tmp/kaarne-battery-XXXXXX";assert(mkdtemp(root));char label[16];
    Battery b=battery_read(root);assert(b.percent==-1);
    field(root,"AC","type","Mains\n");field(root,"AC","capacity","100\n");
    field(root,"mouse","type","Battery\n");field(root,"mouse","scope","Device\n");field(root,"mouse","capacity","10\n");
    field(root,"BAT0","type","Battery\n");field(root,"BAT0","capacity","87\n");field(root,"BAT0","status","Charging\n");
    b=battery_read(root);assert(b.percent==87&&b.status==BAT_CHARGING);
    battery_label(b,label);assert(!strcmp(label,"87%"));
    field(root,"BAT0","capacity","88\n");assert(!battery_equal(b,battery_read(root)));
    field(root,"BAT0","capacity","100\n");b=battery_read(root);assert(b.status==BAT_CHARGING);battery_label(b,label);assert(!strcmp(label,"100%"));
    field(root,"BAT0","status","Full\n");b=battery_read(root);assert(b.status==BAT_FULL);battery_label(b,label);assert(!strcmp(label,"FULL"));
    field(root,"BAT0","status","Discharging\n");b=battery_read(root);battery_label(b,label);assert(!strcmp(label,"100%"));
    int battery_uv,input_uv;
    field(root,"BAT0","voltage_now","3987000\n");
    field(root,"AC","online","1\n");
    field(root,"AC","voltage_now","5012000\n");
    battery_voltages(root,&battery_uv,&input_uv);assert(battery_uv==3987000&&input_uv==5012000);
    field(root,"AC","online","0\n");
    battery_voltages(root,&battery_uv,&input_uv);assert(battery_uv==3987000&&input_uv==-1);
    field(root,"BAT0","present","0\n");assert(battery_read(root).percent==-1);
    battery_voltages(root,&battery_uv,&input_uv);assert(battery_uv==-1&&input_uv==-1);
    uint8_t white[16],black[16]={0};memset(white,15,sizeof white);
    for(int y=0;y<4;y++)for(int x=0;x<4;x++){
        assert(kv_pixel(white,4,4,x,y)==15);
        unsigned v=kv_pixel(black,4,4,x,y);assert(v>=6&&v<=9);
    }
    /* Golden result of pb626-sleep.h on an even logical image. */
    const uint8_t gradient[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    const uint8_t expected[]={9,8,10,9,9,10,10,11,12,11,13,11,12,13,13,13};
    for(int y=0;y<4;y++)for(int x=0;x<4;x++)assert(kv_pixel(gradient,4,4,x,y)==expected[y*4+x]);
    const uint8_t odd[]={0,1,2,3,4,5,6,7,8};
    for(int y=0;y<3;y++)for(int x=0;x<3;x++)assert(kv_pixel(odd,3,3,x,y)<=15);
    assert(kv_pixel(white,1,1,0,0)==15);
    const char *paths[]={"AC/voltage_now","AC/online","BAT0/voltage_now","AC/type","AC/capacity","mouse/type","mouse/scope","mouse/capacity","BAT0/type","BAT0/capacity","BAT0/status","BAT0/present","AC","mouse","BAT0"};
    for(size_t i=0;i<sizeof paths/sizeof paths[0];i++){char p[512];snprintf(p,sizeof p,"%s/%s",root,paths[i]);if(unlink(p))assert(!rmdir(p));}
    assert(!rmdir(root));puts("Battery state and modal filter: OK");
}
