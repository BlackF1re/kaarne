/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_BUTTONS_H
#define KAARNE_BUTTONS_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
enum { KA_LEGACY_KEYS=4, KA_KEYS=5, KA_MAX_KEYS=32, KA_GESTURES=3 };
typedef struct { bool down, second, pending, held; unsigned long due; } KaKey;
typedef struct { char action[KA_MAX_KEYS][KA_GESTURES][24]; KaKey keys[KA_MAX_KEYS]; unsigned hold, twice; uint32_t active,release; } KaButtons;
typedef void (*KaButtonAction)(void *,const char *);
typedef struct { uint32_t active,release; char names[KA_MAX_KEYS][128]; } KaButtonCatalog;
static inline bool ka_button_catalog(KaButtonCatalog *c,const char *path,bool russian){
    *c=(KaButtonCatalog){0};
    if(!path||!*path){
        const char *en[]={"Left","Right","Home","Menu"},*ru[]={"Влево","Вправо","Домой","Меню"};
        c->active=15;
        for(int i=0;i<4;i++)strcpy(c->names[i],russian?ru[i]:en[i]);
        return true;
    }
    if(path[0]!='/')return false;
    FILE *f=fopen(path,"r");if(!f)return false;
    char line[1024];size_t total=0;bool ok=true;
    while(fgets(line,sizeof line,f)){
        size_t n=strlen(line);total+=n;
        if(!n||line[n-1]!='\n'||total>65536){ok=false;break;}line[n-1]=0;
        if(strncmp(line,"button\t",7))continue;
        char *id=line+7,*en=strchr(id,'\t');if(!en){ok=false;break;}*en++=0;
        char *ru=strchr(en,'\t');if(!ru){ok=false;break;}*ru++=0;
        char *mode=strchr(ru,'\t');if(mode)*mode++=0;
        if(!*id||strspn(id,"0123456789")!=strlen(id)||strlen(id)>2){ok=false;break;}
        int k=atoi(id);const char *name=russian?ru:en;
        if(k>=KA_MAX_KEYS||!*name||strlen(name)>=sizeof c->names[k]){ok=false;break;}
        uint32_t bit=UINT32_C(1)<<k;
        if(c->active&bit){ok=false;break;}
        c->active|=bit;
        if(mode){if(!strcmp(mode,"release"))c->release|=bit;else if(strcmp(mode,"press")){ok=false;break;}}
        else if(k==KA_LEGACY_KEYS)c->release|=bit;
        strcpy(c->names[k],name);
    }
    if(ferror(f))ok=false;
    fclose(f);
    if(!ok||!c->active){*c=(KaButtonCatalog){0};return false;}
    return true;
}
static inline bool ka_system_button_action(const char *a){
    size_t n=strlen(a);
    return n>4&&n<24&&!strncmp(a,"sys-",4)&&strspn(a+4,"abcdefghijklmnopqrstuvwxyz0123456789-")==n-4;
}
static inline bool ka_button_valid(const char *a){
    const char *allowed[]={"none","Left","Right","Up","Down","Page_Up","Page_Down","Home","End","Escape","Return","BackSpace","Tab","space","Menu","F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","keyboard","refresh","light-toggle","recent-apps","desktop-home","applications","touch-toggle","lock","sleep","poweroff"};
    for(unsigned i=0;i<sizeof allowed/sizeof allowed[0];i++)if(!strcmp(a,allowed[i]))return true;
    return ka_system_button_action(a);
}
static inline void ka_buttons_defaults(KaButtons *b){
    *b=(KaButtons){.hold=1000,.twice=350,.active=31,.release=16};
    for(int k=0;k<KA_MAX_KEYS;k++)for(int j=0;j<KA_GESTURES;j++)strcpy(b->action[k][j],"none");
    const char *a[KA_KEYS][KA_GESTURES]={{"Left","none","none"},{"Right","none","none"},{"keyboard","recent-apps","none"},{"Menu","refresh","none"},{"lock","none","light-toggle"}};
    for(int k=0;k<KA_KEYS;k++)for(int j=0;j<KA_GESTURES;j++)strcpy(b->action[k][j],a[k][j]);
}
static inline bool ka_buttons_load(KaButtons *b,FILE *f,int key_count){
    KaButtons next;ka_buttons_defaults(&next);
    if(key_count<0||key_count>KA_KEYS)return false;
    if(fscanf(f,"%u %u",&next.hold,&next.twice)!=2||next.hold<300||next.hold>2000||next.twice<200||next.twice>750)return false;
    for(int k=0;k<key_count;k++)for(int j=0;j<KA_GESTURES;j++){
        int got=fscanf(f,"%23s",next.action[k][j]);
        if(got!=1||!ka_button_valid(next.action[k][j]))return false;
    }
    char extra[2];if(fscanf(f,"%1s",extra)!=EOF||ferror(f))return false;
    *b=next;return true;
}
static inline bool ka_buttons_load_v2(KaButtons *b,FILE *f){
    KaButtons next=*b;memset(next.keys,0,sizeof next.keys);
    char version[8];uint32_t seen=0;
    if(fscanf(f,"%7s %u %u",version,&next.hold,&next.twice)!=3||strcmp(version,"v2")||next.hold<300||next.hold>2000||next.twice<200||next.twice>750)return false;
    for(;;){
        char id[4];int got=fscanf(f,"%3s",id);
        if(got==EOF){if(ferror(f))return false;break;}
        if(got!=1||strlen(id)>2||strspn(id,"0123456789")!=strlen(id))return false;
        int k=atoi(id);if(k>=KA_MAX_KEYS)return false;
        uint32_t bit=UINT32_C(1)<<k;if(seen&bit)return false;seen|=bit;
        for(int j=0;j<KA_GESTURES;j++)if(fscanf(f,"%23s",next.action[k][j])!=1||!ka_button_valid(next.action[k][j]))return false;
    }
    *b=next;return true;
}
static inline void ka_buttons_cancel(KaButtons *b){memset(b->keys,0,sizeof b->keys);}
static inline bool ka_due(unsigned long now,unsigned long due){return (long)(now-due)>=0;}
static inline void ka_buttons_tick(KaButtons *b,unsigned long now,KaButtonAction emit,void *ctx){
    for(int k=0;k<KA_MAX_KEYS;k++){
        KaKey *v=&b->keys[k];
        if(v->due&&ka_due(now,v->due)){
            v->due=0;
            if(v->down){v->held=true;v->second=false;v->pending=false;emit(ctx,b->action[k][1]);}
            else if(v->pending){v->pending=false;emit(ctx,b->action[k][0]);}
        }
    }
}
static inline void ka_buttons_edge(KaButtons *b,int k,int edge,unsigned long now,KaButtonAction emit,void *ctx){
    if(k<0||k>=KA_MAX_KEYS||!(b->active&(UINT32_C(1)<<k))||edge<0||edge>2)return;
    ka_buttons_tick(b,now,emit,ctx);
    KaKey *v=&b->keys[k];bool hold=strcmp(b->action[k][1],"none")!=0,twice=strcmp(b->action[k][2],"none")!=0;
    if(!hold&&!twice){
        const char *a=b->action[k][0];
        if(b->release&(UINT32_C(1)<<k)){
            if(edge==0&&v->down)emit(ctx,a);
        }else if((edge==1&&!v->down)||(edge==2&&v->down&&
                  (!strcmp(a,"Left")||!strcmp(a,"Right")||!strcmp(a,"Up")||!strcmp(a,"Down")||
                   !strcmp(a,"Page_Up")||!strcmp(a,"Page_Down")||!strcmp(a,"BackSpace"))))emit(ctx,a);
        if(edge!=2)v->down=edge==1;
        return;
    }
    if(edge==1&&!v->down){v->down=true;v->second=v->pending;v->pending=false;v->held=false;v->due=hold?now+b->hold:0;}
    else if(edge==0&&v->down){
        v->down=false;v->due=0;
        if(v->held){v->held=false;}
        else if(v->second){emit(ctx,b->action[k][2]);}
        else if(twice){v->pending=true;v->due=now+b->twice;}
        else emit(ctx,b->action[k][0]);
        v->second=false;
    }
}
static inline int ka_buttons_wait(const KaButtons *b,unsigned long now){
    int result=-1;
    for(int k=0;k<KA_MAX_KEYS;k++)if(b->keys[k].due){
        long delta=(long)(b->keys[k].due-now);int ms=delta>0?(int)delta:0;
        if(result<0||ms<result)result=ms;
    }
    return result;
}
#endif
