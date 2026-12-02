/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "settings-provider.h"
#include "buttons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static bool ident(const char *s){
    size_t n=strlen(s);
    return n>0&&n<64&&strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")==n;
}
static bool plain(const char *s,size_t max){
    if(strlen(s)>=max)return false;
    for(;*s;s++)if((unsigned char)*s<32||(unsigned char)*s==127)return false;
    return true;
}
static bool integer(const char *s,int lo,int hi,int *v){
    if(!*s||strspn(s,"0123456789")!=strlen(s))return false;
    char *end;errno=0;long n=strtol(s,&end,10);
    if(errno||*end||n<lo||n>hi)return false;
    *v=(int)n;return true;
}
static int split(char *s,char **out,int max){
    int n=0;
    for(;;){
        if(n==max)return -1;
        out[n++]=s;
        char *tab=strchr(s,'\t');
        if(!tab)return n;
        *tab=0;s=tab+1;
    }
}
static void options_clear(KsField *f){
    for(int i=0;i<f->option_count;i++){free(f->options[i].id);free(f->options[i].label);}
    free(f->options);f->options=NULL;f->option_count=0;
}
static bool options_add(KsField *f,const char *id,const char *label){
    if(f->option_count>=KS_OPTIONS)return false;
    KsOption *next=realloc(f->options,(size_t)(f->option_count+1)*sizeof *next);
    if(!next)return false;
    f->options=next;KsOption *o=&next[f->option_count++];
    *o=(KsOption){.id=strdup(id),.label=strdup(label)};
    return o->id&&o->label;
}
static void wipe(char *s,size_t n){volatile char *p=s;while(n--)*p++=0;}
void ks_clear_input(KsPage *p){
    if(!p)return;
    for(int i=0;i<p->count;i++)if(p->fields[i].type==KS_SECRET)wipe(p->fields[i].input,sizeof p->fields[i].input);
}
void ks_unload(KsPage *p){
    if(!p)return;
    ks_clear_input(p);p->loaded=false;p->refresh=false;p->failed=false;
    for(int i=0;i<p->count;i++)if(p->fields[i].dynamic)options_clear(&p->fields[i]);
}
static int field_index(const KsPage *p,const char *id){
    for(int i=0;i<p->count;i++)if(!strcmp(p->fields[i].id,id))return i;
    return -1;
}
static int option_index(const KsField *f,const char *id){
    for(int i=0;i<f->option_count;i++)if(!strcmp(f->options[i].id,id))return i;
    return -1;
}
void ks_free(KsCatalog *c){
    if(!c)return;
    for(int i=0;i<c->count;i++){
        KsPage *p=c->pages[i];
        for(int j=0;j<p->count;j++){
            KsField *f=&p->fields[j];
            options_clear(f);wipe(f->input,sizeof f->input);
            free(f->id);free(f->label);
        }
        free(p->id);free(p->label);free(p->slot);free(p->confirm);free(p);
    }
    free(c);
}
int ks_find(const KsCatalog *c,const char *id){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->id,id))return i;
    return -1;
}
/* External and builtin catalogs have separate backend identity. A provider
 * cannot acquire builtin authority by using a matching page ID. */
KsCatalog *ks_merge(KsCatalog *external,KsCatalog *builtin){
    if(!builtin)return external;
    for(int i=0;i<builtin->count;i++)builtin->pages[i]->builtin=true;
    if(!external)return builtin;
    for(int i=0;i<builtin->count;){
        KsPage *p=builtin->pages[i];
        if(external->count==KS_PAGES||ks_find(external,p->id)>=0){i++;continue;}
        external->pages[external->count++]=p;
        memmove(&builtin->pages[i],&builtin->pages[i+1],(size_t)(builtin->count-i-1)*sizeof p);
        builtin->count--;
    }
    ks_free(builtin);return external;
}
int ks_slot(const KsCatalog *c,const char *slot){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->slot,slot))return i;
    return -1;
}
bool ks_buttons(KsCatalog *c,const char *path,bool russian){
    int index=ks_find(c,"kaarne.buttons");if(index<0)return false;
    KsPage *p=c->pages[index];if(!p->builtin||p->count!=2)return false;
    KaButtonCatalog buttons;if(!ka_button_catalog(&buttons,path,russian))return false;
    KsField timings[2]={p->fields[0],p->fields[1]};
    memset(p->fields,0,sizeof p->fields);p->count=0;
    const char *en[]={"Short","Hold","Double"},*ru[]={"Одинарное","Долгое","Двойное"};
    for(int k=0;k<KA_MAX_KEYS;k++)if(buttons.active&(UINT32_C(1)<<k))for(int j=0;j<3;j++){
        char id[16],label[KS_VALUE];snprintf(id,sizeof id,"k%d_%d",k,j);
        snprintf(label,sizeof label,"%s — %s",buttons.names[k],russian?ru[j]:en[j]);
        KsField *f=&p->fields[p->count++];*f=(KsField){.id=strdup(id),.label=strdup(label),.type=KS_CHOICE,.dynamic=true};
        if(!f->id||!f->label){for(int i=0;i<p->count;i++){free(p->fields[i].id);free(p->fields[i].label);}p->count=2;p->fields[0]=timings[0];p->fields[1]=timings[1];return false;}
    }
    p->fields[p->count++]=timings[0];p->fields[p->count++]=timings[1];return true;
}
static bool valid_page(const KsPage *p){
    if(!p||!p->count)return false;
    int secrets=0;
    for(int i=0;i<p->count;i++){const KsField *f=&p->fields[i];if(f->type==KS_CHOICE&&!f->dynamic&&!f->option_count)return false;if(f->type==KS_SECRET)secrets++;}
    if(secrets>1)return false;
    return true;
}
KsCatalog *ks_load(const char *path,bool russian){
    if(!path||path[0]!='/')return NULL;
    FILE *file=fopen(path,"r");if(!file)return NULL;
    KsCatalog *c=calloc(1,sizeof *c);
    if(!c){fclose(file);return NULL;}
    c->current=c->choice=c->job_page=c->confirm_field=c->edit_field=c->gesture_key=-1;
    char line[1024],*v[10];size_t total=0;bool version=false;KsPage *p=NULL;KsField *f=NULL;
    while(fgets(line,sizeof line,file)){
        size_t len=strlen(line);total+=len;
        if(total>65536||!len||line[len-1]!='\n')goto bad;
        line[--len]=0;
        if(!len||line[0]=='#')continue;
        int n=split(line,v,10);
        if(!version){if(n!=2||strcmp(v[0],"version")||strcmp(v[1],"1"))goto bad;version=true;continue;}
        if(n==8&&!strcmp(v[0],"page")){
            int group;
            if(p||c->count==KS_PAGES||!ident(v[1])||!integer(v[2],0,3,&group)||
               !ident(v[3])||
               !plain(v[4],KS_VALUE)||!*v[4]||!plain(v[5],KS_VALUE)||!*v[5]||
               !plain(v[6],256)||!plain(v[7],256))goto bad;
            for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->id,v[1]))goto bad;
            if(strcmp(v[3],"-")&&ks_slot(c,v[3])>=0)goto bad;
            p=calloc(1,sizeof *p);if(!p)goto bad;
            c->pages[c->count++]=p;p->group=group;
            p->id=strdup(v[1]);p->slot=strdup(v[3]);p->label=strdup(v[russian?5:4]);p->confirm=strdup(v[russian?7:6]);
            if(!p->id||!p->slot||!p->label||!p->confirm)goto bad;
            f=NULL;
        }else if(n>=5&&!strcmp(v[0],"field")){
            if(!p||p->count==KS_FIELDS||!ident(v[1])||field_index(p,v[1])>=0||
               !plain(v[3],KS_VALUE)||!*v[3]||!plain(v[4],KS_VALUE)||!*v[4])goto bad;
            f=&p->fields[p->count++];
            f->id=strdup(v[1]);f->label=strdup(v[russian?4:3]);
            if(!f->id||!f->label)goto bad;
            if(!strcmp(v[2],"number")){
                f->type=KS_NUMBER;
                if(n!=8||!integer(v[5],0,1000000,&f->min)||!integer(v[6],0,1000000,&f->max)||
                   !integer(v[7],1,1000000,&f->step)||f->max<f->min||(f->max-f->min)%f->step)goto bad;
            }else{
                if(n!=5)goto bad;
                if(!strcmp(v[2],"choice"))f->type=KS_CHOICE;
                else if(!strcmp(v[2],"switch"))f->type=KS_SWITCH;
                else if(!strcmp(v[2],"status"))f->type=KS_STATUS;
                else if(!strcmp(v[2],"action"))f->type=KS_ACTION;
                else if(!strcmp(v[2],"text"))f->type=KS_TEXT;
                else if(!strcmp(v[2],"secret"))f->type=KS_SECRET;
                else if(!strcmp(v[2],"choices")){f->type=KS_CHOICE;f->dynamic=true;}
                else goto bad;
            }
        }else if(n==4&&!strcmp(v[0],"option")){
            if(!f||f->type!=KS_CHOICE||f->dynamic||f->option_count==KS_OPTIONS||!ident(v[1])||
               option_index(f,v[1])>=0||!plain(v[2],KS_VALUE)||!*v[2]||!plain(v[3],KS_VALUE)||!*v[3])goto bad;
            if(!options_add(f,v[1],v[russian?3:2]))goto bad;
        }else if(n==1&&!strcmp(v[0],"end")){
            if(!valid_page(p))goto bad;
            p=NULL;f=NULL;
        }else goto bad;
    }
    if(ferror(file)||!version||p||!c->count)goto bad;
    fclose(file);return c;
bad:
    fclose(file);ks_free(c);return NULL;
}
bool ks_valid(const KsField *f,int v){
    switch(f->type){
    case KS_NUMBER:return v>=f->min&&v<=f->max&&(v-f->min)%f->step==0;
    case KS_CHOICE:return v>=0&&v<f->option_count&&(!f->options[v].disabled||v==f->actual);
    case KS_SWITCH:return v==0||v==1;
    default:return false;
    }
}
bool ks_changed(const KsPage *p){
    if(!p||!p->loaded)return false;
    for(int i=0;i<p->count;i++){
        const KsField *f=&p->fields[i];
        if(f->type==KS_TEXT||f->type==KS_SECRET){if(strcmp(f->input,f->status))return true;}
        else if(f->type!=KS_ACTION&&f->type!=KS_STATUS&&f->actual!=f->draft)return true;
    }
    return false;
}
const char *ks_value(const KsField *f,char *buf,size_t n){
    if(f->type==KS_TEXT)return plain(f->input,KS_VALUE)?f->input:NULL;
    if(f->type==KS_SECRET)return plain(f->input,KS_VALUE)?"-":NULL;
    if(!ks_valid(f,f->draft))return NULL;
    if(f->type==KS_CHOICE)return f->options[f->draft].id;
    if(f->type==KS_SWITCH)return f->draft?"1":"0";
    int len=snprintf(buf,n,"%d",f->draft);return len>=0&&(size_t)len<n?buf:NULL;
}
bool ks_state(KsPage *p,const char *data,size_t len){
    if(!p)return false;
    p->loaded=false;ks_clear_input(p);
    if(len>262144||(len&&!data)||(len&&memchr(data,0,len)))return false;
    bool seen[KS_FIELDS]={0};int values[KS_FIELDS]={0};
    char status[KS_FIELDS][KS_VALUE]={{0}};
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];if(f->dynamic)options_clear(f);
        else for(int j=0;j<f->option_count;j++)f->options[j].disabled=false;
    }
    for(size_t offset=0;offset<len;){
        const char *end=memchr(data+offset,'\n',len-offset);
        if(!end)return false;
        size_t n=(size_t)(end-(data+offset));
        char line[1024],*v[5];
        if(!n||n>=sizeof line)return false;
        memcpy(line,data+offset,n);line[n]=0;offset+=n+1;
        int count=split(line,v,5);
        if(count<3)return false;
        int i=field_index(p,v[1]);if(i<0)return false;
        KsField *f=&p->fields[i];
        if(!strcmp(v[0],"option")){
            if(count!=4||!f->dynamic||seen[i]||!*v[2]||
               !plain(v[2],KS_VALUE)||!*v[3]||!plain(v[3],KS_VALUE)||
               option_index(f,v[2])>=0||!options_add(f,v[2],v[3]))return false;
            continue;
        }
        if(count!=3)return false;
        if(!strcmp(v[0],"disabled")){
            int j=option_index(f,v[2]);if(f->type!=KS_CHOICE||j<0)return false;
            f->options[j].disabled=true;continue;
        }
        if(strcmp(v[0],"value")||seen[i])return false;
        seen[i]=true;
        if(f->type==KS_CHOICE){
            values[i]=option_index(f,v[2]);if(values[i]<0)return false;
        }else if(f->type==KS_NUMBER){
            if(!integer(v[2],f->min,f->max,&values[i])||(values[i]-f->min)%f->step)return false;
        }else if(f->type==KS_SWITCH){
            if(!integer(v[2],0,1,&values[i]))return false;
        }else if(f->type==KS_STATUS||f->type==KS_TEXT){
            if(!plain(v[2],sizeof status[i]))return false;
            memcpy(status[i],v[2],strlen(v[2])+1);
        }else return false;
    }
    for(int i=0;i<p->count;i++)if(p->fields[i].type!=KS_ACTION&&p->fields[i].type!=KS_SECRET&&!seen[i])return false;
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];f->actual=f->draft=values[i];
        memcpy(f->status,status[i],sizeof f->status);
        if(f->type==KS_TEXT)memcpy(f->input,f->status,sizeof f->input);
    }
    p->loaded=true;return true;
}
