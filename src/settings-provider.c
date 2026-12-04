/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "settings-provider.h"
#include "buttons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <strings.h>
#include <unistd.h>

/* Reject control characters, overlong encodings, surrogates and invalid UTF-8. */
static bool plain(const char *s,size_t max){
    if(!s||strlen(s)>=max)return false;
    const unsigned char *p=(const unsigned char *)s;
    while(*p){
        unsigned c=*p++;
        if(c<32||c==127)return false;
        if(c<128)continue;
        unsigned n,cp,min;
        if(c>=0xc2&&c<=0xdf){n=1;cp=c&31;min=0x80;}
        else if(c>=0xe0&&c<=0xef){n=2;cp=c&15;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){n=3;cp=c&7;min=0x10000;}
        else return false;
        while(n--){if((*p&0xc0)!=0x80)return false;cp=(cp<<6)|(*p++&63);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
    }
    return true;
}
static bool integer(const char *s,int lo,int hi,int *v){
    const char *digits=*s=='-'?s+1:s;
    if(!*digits||strspn(digits,"0123456789")!=strlen(digits))return false;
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
static bool file_suffix(const KsField *f,const char *name){
    if(!f->suffixes)return false;
    const char *dot=strrchr(name,'.');if(!dot||!dot[1])return false;dot++;
    for(const char *p=f->suffixes;*p;){
        size_t n=strcspn(p,",");
        if(strlen(dot)==n&&!strncasecmp(dot,p,n))return true;
        p+=n;if(*p)p++;
    }return false;
}
static int compare_files(const void *a,const void *b){
    const KsOption *x=a,*y=b;
    if(x->directory!=y->directory)return x->directory?-1:1;
    return strcasecmp(x->label,y->label);
}
void ks_file_close(KsField *f){if(f&&f->type==KS_FILE)options_clear(f);}
bool ks_file_list(KsField *f,const char *dir){
    if(!f||f->type!=KS_FILE||!dir||dir[0]!='/'||!plain(dir,KS_VALUE))return false;
    DIR *d=opendir(dir);if(!d)return false;
    options_clear(f);
    if(strcmp(dir,"/")){
        char parent[KS_VALUE];strcpy(parent,dir);
        char *slash=strrchr(parent,'/');if(slash==parent)slash[1]=0;else *slash=0;
        if(!options_add(f,parent,"..")){closedir(d);options_clear(f);return false;}
        f->options[0].directory=true;
    }
    int visited=0,first=f->option_count;struct dirent *entry;
    while(f->option_count<KS_OPTIONS&&visited++<8192&&(entry=readdir(d))){
        if(entry->d_name[0]=='.'||!plain(entry->d_name,KS_VALUE))continue;
        char path[KS_VALUE],label[KS_VALUE];int n=snprintf(path,sizeof path,"%s%s%s",dir,!strcmp(dir,"/")?"":"/",entry->d_name);
        if(n<0||n>=(int)sizeof path)continue;
        struct stat st;if(stat(path,&st))continue;
        bool folder=S_ISDIR(st.st_mode);
        if(!folder&&(!S_ISREG(st.st_mode)||!file_suffix(f,entry->d_name)))continue;
        n=snprintf(label,sizeof label,"%s%s",entry->d_name,folder?"/":"");
        if(n<0||n>=(int)sizeof label)continue;
        if(!options_add(f,path,label)){closedir(d);options_clear(f);return false;}
        f->options[f->option_count-1].directory=folder;
    }
    closedir(d);
    if(f->option_count>first)qsort(f->options+first,(size_t)(f->option_count-first),sizeof(KsOption),compare_files);
    return true;
}
/* Parse a bounded listing from the disposable backend. Replace only on success. */
bool ks_file_state(KsField *f,const char *data,size_t len){
    if(!f||f->type!=KS_FILE||len>524288||(len&&(!data||memchr(data,0,len))))return false;
    KsField tmp={.type=KS_FILE};
    for(size_t off=0;off<len;){
        const char *end=memchr(data+off,'\n',len-off);
        if(!end)goto bad;
        size_t n=(size_t)(end-(data+off));
        char line[1024],*v[4];
        if(!n||n>=sizeof line)goto bad;
        memcpy(line,data+off,n);line[n]=0;off+=n+1;
        if(split(line,v,4)!=3||v[1][0]!='/'||!plain(v[1],KS_VALUE)||!*v[2]||!plain(v[2],KS_VALUE)||
           (strcmp(v[0],"dir")&&strcmp(v[0],"file")))goto bad;
        if(!options_add(&tmp,v[1],v[2]))goto bad;
        tmp.options[tmp.option_count-1].directory=!strcmp(v[0],"dir");
    }
    options_clear(f);f->options=tmp.options;f->option_count=tmp.option_count;return true;
bad:
    options_clear(&tmp);return false;
}
static void wipe(char *s,size_t n){volatile char *p=s;while(n--)*p++=0;}
void ks_clear_input(KsPage *p){
    if(!p)return;
    for(int i=0;i<p->count;i++)if(p->fields[i].type==KS_SECRET&&p->fields[i].input)wipe(p->fields[i].input,KS_VALUE);
}
static void field_state_clear(KsField *f){
    if(f->input){wipe(f->input,KS_VALUE);free(f->input);f->input=NULL;}
    free(f->status);f->status=NULL;
}
void ks_unload(KsPage *p){
    if(!p)return;
    ks_clear_input(p);p->loaded=false;p->refresh=false;p->failed=false;
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];field_state_clear(f);
        if(f->type==KS_NUMBER||f->type==KS_SLIDER){f->min=f->declared_min;f->max=f->declared_max;f->step=f->declared_step;}
        if(f->dynamic||f->type==KS_FILE)options_clear(f);
    }
}
static int field_index(const KsPage *p,const char *id){
    for(int i=0;i<p->count;i++)if(!strcmp(p->fields[i].id,id))return i;
    return -1;
}
static int option_index(const KsField *f,const char *id){
    for(int i=0;i<f->option_count;i++)if(!strcmp(f->options[i].id,id))return i;
    return -1;
}
static void page_free(KsPage *p){
    if(!p)return;
    for(int j=0;j<p->count;j++){
        KsField *f=&p->fields[j];
        options_clear(f);field_state_clear(f);
        free(f->id);free(f->label);free(f->suffixes);free(f->visible_if.value);free(f->enabled_if.value);
    }
    free(p->fields);free(p->id);free(p->label);free(p->slot);free(p->parent);free(p->icon);free(p->confirm);free(p);
}
void ks_free(KsCatalog *c){
    if(!c)return;
    for(int i=0;i<c->count;i++)page_free(c->pages[i]);
    free(c);
}
int ks_find(const KsCatalog *c,const char *id){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->id,id))return i;
    return -1;
}
int ks_slot(const KsCatalog *c,const char *slot){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->slot,slot))return i;
    return -1;
}
bool ks_has_children(const KsCatalog *c,const char *parent){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->parent,parent))return true;
    return false;
}
bool ks_buttons(KsCatalog *c,const char *path,bool russian){
    int index=ks_find(c,"kaarne.buttons");if(index<0)return false;
    KsPage *p=c->pages[index];if(p->count!=2)return false;
    KaButtonCatalog buttons;if(!ka_button_catalog(&buttons,path,russian))return false;
    KsField timings[2]={p->fields[0],p->fields[1]};
    int count=2;for(int k=0;k<KA_MAX_KEYS;k++)if(buttons.active&(UINT32_C(1)<<k))count+=3;
    KsField *fields=calloc((size_t)count,sizeof *fields);if(!fields)return false;
    free(p->fields);p->fields=fields;p->count=0;
    const char *en[]={"Short","Hold","Double"},*ru[]={"Одинарное","Долгое","Двойное"};
    for(int k=0;k<KA_MAX_KEYS;k++)if(buttons.active&(UINT32_C(1)<<k))for(int j=0;j<3;j++){
        char id[16],label[KS_VALUE];snprintf(id,sizeof id,"k%d_%d",k,j);
        snprintf(label,sizeof label,"%s — %s",buttons.names[k],russian?ru[j]:en[j]);
        KsField *f=&p->fields[p->count++];*f=(KsField){.id=strdup(id),.label=strdup(label),.type=KS_CHOICE,.dynamic=true};
        if(!f->id||!f->label){for(int i=0;i<p->count;i++){free(p->fields[i].id);free(p->fields[i].label);}p->count=2;p->fields[0]=timings[0];p->fields[1]=timings[1];return false;}
    }
    p->fields[p->count++]=timings[0];p->fields[p->count++]=timings[1];return true;
}
/* All page definitions are ordinary C data in this translation unit.
 * Only values and dynamic lists are read from the asynchronous backend. */
typedef struct {const char *id,*en,*ru;} OptionDef;
typedef struct {
    const char *id,*en,*ru,*suffixes,*visible_value,*enabled_value;
    KsType type;int min,max,step,option_count,visible_source,enabled_source;
    bool dynamic;const OptionDef *options;
} FieldDef;
typedef struct {
    const char *id,*slot,*parent,*icon,*en,*ru,*confirm_en,*confirm_ru;
    int group,count,refresh_field,restart_field;
    bool section,autosave;const FieldDef *fields;
} PageDef;
static const PageDef pages[]={
#include "settings-pages.inc"
};
_Static_assert(sizeof pages/sizeof pages[0]<=KS_PAGES,"too many settings pages");
KsCatalog *ks_builtin(bool ru){
    KsCatalog *c=calloc(1,sizeof *c);if(!c)return NULL;
    c->current=c->choice=c->job_page=c->confirm_field=c->edit_field=c->gesture_key=-1;
    for(size_t i=0;i<sizeof pages/sizeof pages[0];i++){
        const PageDef *d=&pages[i];
        if(d->count<0||d->count>KS_FIELDS)goto bad;
        KsPage *p=calloc(1,sizeof *p);if(!p)goto bad;
        c->pages[c->count++]=p;
        p->id=strdup(d->id);p->slot=strdup(d->slot);p->parent=strdup(d->parent);
        p->icon=strdup(d->icon);p->label=strdup(ru?d->ru:d->en);p->confirm=strdup(ru?d->confirm_ru:d->confirm_en);
        p->group=d->group;p->section=d->section;p->autosave=d->autosave;
        p->refresh_field=d->refresh_field;p->restart_field=d->restart_field;
        if(!p->id||!p->slot||!p->parent||!p->icon||!p->label||!p->confirm)goto bad;
        snprintf(p->icon_tag,sizeof p->icon_tag,"@%s",p->icon);
        if(d->count){p->fields=calloc((size_t)d->count,sizeof *p->fields);if(!p->fields)goto bad;}
        for(int j=0;j<d->count;j++){
            const FieldDef *src=&d->fields[j];KsField *f=&p->fields[p->count++];
            f->id=strdup(src->id);f->label=strdup(ru?src->ru:src->en);f->type=src->type;f->dynamic=src->dynamic;
            f->declared_min=f->min=src->min;f->declared_max=f->max=src->max;f->declared_step=f->step=src->step;
            if(!f->id||!f->label)goto bad;
            if(src->suffixes&&!(f->suffixes=strdup(src->suffixes)))goto bad;
            if(src->visible_source){f->visible_if.source=src->visible_source;if(!(f->visible_if.value=strdup(src->visible_value)))goto bad;}
            if(src->enabled_source){f->enabled_if.source=src->enabled_source;if(!(f->enabled_if.value=strdup(src->enabled_value)))goto bad;}
            for(int k=0;k<src->option_count;k++){const OptionDef *o=&src->options[k];if(!options_add(f,o->id,ru?o->ru:o->en))goto bad;}
        }
    }
    return c;
bad:
    ks_free(c);return NULL;
}
bool ks_valid(const KsField *f,int v){
    switch(f->type){
    case KS_SLIDER:case KS_NUMBER:return v>=f->min&&v<=f->max&&(v-f->min)%f->step==0;
    case KS_CHOICE:return v>=0&&v<f->option_count&&(!f->options[v].disabled||v==f->actual);
    case KS_SWITCH:return v==0||v==1;
    default:return false;
    }
}
static bool condition_matches(const KsPage *p,const KsCondition *c){
    if(!c->source||!p->loaded)return true;
    const KsField *f=&p->fields[c->source-1];
    char buf[32];const char *value=ks_value(f,buf,sizeof buf);
    return value&&!strcmp(value,c->value);
}
bool ks_visible(const KsPage *p,int i){
    return p&&i>=0&&i<p->count&&p->restart_field!=i+1&&condition_matches(p,&p->fields[i].visible_if);
}
bool ks_interactive(const KsPage *p,int i){
    return ks_visible(p,i)&&condition_matches(p,&p->fields[i].enabled_if);
}
void ks_apply_conditions(KsPage *p){
    if(!p||!p->loaded)return;
    for(int i=0;i<p->count;i++)if(p->fields[i].type==KS_SECRET&&!ks_interactive(p,i)&&p->fields[i].input)wipe(p->fields[i].input,KS_VALUE);
}
bool ks_changed(const KsPage *p){
    if(!p||!p->loaded)return false;
    for(int i=0;i<p->count;i++){
        const KsField *f=&p->fields[i];
        if(f->type==KS_SECRET){if(f->input&&*f->input)return true;}
        else if(f->type==KS_TEXT||f->type==KS_FILE){if(strcmp(f->input,f->status))return true;}
        else if(f->type!=KS_ACTION&&f->type!=KS_STATUS&&f->actual!=f->draft)return true;
    }
    return false;
}
const char *ks_value(const KsField *f,char *buf,size_t n){
    if(f->type==KS_TEXT||f->type==KS_FILE)return plain(f->input,KS_VALUE)?f->input:NULL;
    if(f->type==KS_SECRET)return plain(f->input,KS_VALUE)?"-":NULL;
    if(!ks_valid(f,f->draft))return NULL;
    if(f->type==KS_CHOICE)return f->options[f->draft].id;
    if(f->type==KS_SWITCH)return f->draft?"1":"0";
    int len=snprintf(buf,n,"%d",f->draft);return len>=0&&(size_t)len<n?buf:NULL;
}
bool ks_state(KsPage *p,const char *data,size_t len){
    if(!p)return false;
    ks_unload(p);
    if(len>524288||(len&&!data)||(len&&memchr(data,0,len)))return false;
    bool seen[KS_FIELDS]={0},ranged[KS_FIELDS]={0};int values[KS_FIELDS]={0};
    char status[KS_FIELDS][KS_VALUE]={{0}};
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];if(f->dynamic||f->type==KS_FILE)options_clear(f);
        else for(int j=0;j<f->option_count;j++)f->options[j].disabled=false;
    }
    for(size_t offset=0;offset<len;){
        const char *end=memchr(data+offset,'\n',len-offset);
        if(!end)return false;
        size_t n=(size_t)(end-(data+offset));
        char line[1024],*v[6];
        if(!n||n>=sizeof line)return false;
        memcpy(line,data+offset,n);line[n]=0;offset+=n+1;
        int count=split(line,v,6);
        if(count<3)return false;
        int i=field_index(p,v[1]);if(i<0)return false;
        KsField *f=&p->fields[i];
        if(!strcmp(v[0],"option")){
            if(count!=4||!f->dynamic||seen[i]||!*v[2]||
               !plain(v[2],KS_VALUE)||!*v[3]||!plain(v[3],KS_VALUE)||
               option_index(f,v[2])>=0||!options_add(f,v[2],v[3]))return false;
            continue;
        }
        if(!strcmp(v[0],"range")){
            int lo,hi,step;
            if(count!=5||seen[i]||ranged[i]||(f->type!=KS_NUMBER&&f->type!=KS_SLIDER)||
               !integer(v[2],f->declared_min,f->declared_max,&lo)||
               !integer(v[3],lo,f->declared_max,&hi)||
               !integer(v[4],1,1000000,&step)||step%f->declared_step||
               (lo-f->declared_min)%f->declared_step||(hi-lo)%step)return false;
            f->min=lo;f->max=hi;f->step=step;ranged[i]=true;continue;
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
        }else if(f->type==KS_NUMBER||f->type==KS_SLIDER){
            if(!integer(v[2],f->min,f->max,&values[i])||(values[i]-f->min)%f->step)return false;
        }else if(f->type==KS_SWITCH){
            if(!integer(v[2],0,1,&values[i]))return false;
        }else if(f->type==KS_STATUS||f->type==KS_TEXT||f->type==KS_FILE){
            if(!plain(v[2],sizeof status[i]))return false;
            memcpy(status[i],v[2],strlen(v[2])+1);
        }else return false;
    }
    for(int i=0;i<p->count;i++)if(p->fields[i].type!=KS_ACTION&&p->fields[i].type!=KS_SECRET&&!seen[i])return false;
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];f->actual=f->draft=values[i];
        bool textual=f->type==KS_TEXT||f->type==KS_FILE;
        if(textual||f->type==KS_STATUS){
            f->status=calloc(KS_VALUE,1);
            if(!f->status){ks_unload(p);return false;}
            memcpy(f->status,status[i],KS_VALUE);
        }
        if(textual||f->type==KS_SECRET||f->type==KS_NUMBER){
            f->input=calloc(KS_VALUE,1);
            if(!f->input){ks_unload(p);return false;}
            if(textual)memcpy(f->input,f->status,KS_VALUE);
        }
    }
    p->loaded=true;ks_apply_conditions(p);return true;
}
