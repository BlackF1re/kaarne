/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_BUTTONS_H
#define KAARNE_BUTTONS_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
enum { KA_LEGACY_KEYS=4, KA_KEYS=5, KA_GESTURES=3 };
typedef struct { bool down, second, pending, held; unsigned long due; } KaKey;
typedef struct { char action[KA_KEYS][KA_GESTURES][24]; KaKey keys[KA_KEYS]; unsigned hold, twice; } KaButtons;
typedef void (*KaButtonAction)(void *,const char *);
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
    *b=(KaButtons){.hold=1000,.twice=350};
    const char *a[KA_KEYS][KA_GESTURES]={{"Left","none","none"},{"Right","none","none"},{"keyboard","recent-apps","none"},{"Menu","refresh","none"},{"lock","none","light-toggle"}};
    for(int k=0;k<KA_KEYS;k++)for(int j=0;j<KA_GESTURES;j++)strcpy(b->action[k][j],a[k][j]);
}
static inline bool ka_buttons_load(KaButtons *b,FILE *f,int key_count){
    KaButtons next;ka_buttons_defaults(&next);
    if(fscanf(f,"%u %u",&next.hold,&next.twice)!=2||next.hold<300||next.hold>2000||next.twice<200||next.twice>750)return false;
    for(int k=0;k<key_count;k++)for(int j=0;j<KA_GESTURES;j++){
        int got=fscanf(f,"%23s",next.action[k][j]);
        if(got!=1||!ka_button_valid(next.action[k][j]))return false;
    }
    char extra[2];if(fscanf(f,"%1s",extra)!=EOF||ferror(f))return false;
    *b=next;return true;
}
static inline void ka_buttons_cancel(KaButtons *b){memset(b->keys,0,sizeof b->keys);}
static inline bool ka_due(unsigned long now,unsigned long due){return (long)(now-due)>=0;}
static inline void ka_buttons_tick(KaButtons *b,unsigned long now,KaButtonAction emit,void *ctx){
    for(int k=0;k<KA_KEYS;k++){
        KaKey *v=&b->keys[k];
        if(v->due&&ka_due(now,v->due)){
            v->due=0;
            if(v->down){v->held=true;v->second=false;v->pending=false;emit(ctx,b->action[k][1]);}
            else if(v->pending){v->pending=false;emit(ctx,b->action[k][0]);}
        }
    }
}
static inline void ka_buttons_edge(KaButtons *b,int k,int edge,unsigned long now,KaButtonAction emit,void *ctx){
    if(k<0||k>=KA_KEYS||edge<0||edge>2)return;
    ka_buttons_tick(b,now,emit,ctx);
    KaKey *v=&b->keys[k];bool hold=strcmp(b->action[k][1],"none")!=0,twice=strcmp(b->action[k][2],"none")!=0;
    if(!hold&&!twice){
        const char *a=b->action[k][0];
        if(k==KA_LEGACY_KEYS){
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
    for(int k=0;k<KA_KEYS;k++)if(b->keys[k].due){
        long delta=(long)(b->keys[k].due-now);int ms=delta>0?(int)delta:0;
        if(result<0||ms<result)result=ms;
    }
    return result;
}
#endif
