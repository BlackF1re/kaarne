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

static bool ident(const char *s){
    size_t n=strlen(s);
    return n>0&&n<64&&strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")==n;
}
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
    free(p->fields);free(p->id);free(p->label);free(p->slot);free(p->parent);free(p->icon);free(p->confirm);free(p->provider);free(p);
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
KsCatalog *ks_builtin(const char *path,bool russian){
    KsCatalog *c=ks_load(path,russian);
    if(c)for(int i=0;i<c->count;i++)c->pages[i]->builtin=true;
    return c;
}
int ks_slot(const KsCatalog *c,const char *slot){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->slot,slot))return i;
    return -1;
}
bool ks_native_parent(const char *name){
    static const char *const parents[]={"root","display","power","network","personalization","input",NULL};
    for(int i=0;parents[i];i++)if(!strcmp(parents[i],name))return true;
    return false;
}
bool ks_has_children(const KsCatalog *c,const char *parent){
    if(c)for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->parent,parent))return true;
    return false;
}
static bool valid_graph(const KsCatalog *c){
    for(int i=0;i<c->count;i++){
        const KsPage *p=c->pages[i];const char *parent=p->parent;
        for(int depth=0;!ks_native_parent(parent);depth++){
            if(depth>=c->count)return false;
            int j=ks_find(c,parent);
            if(j<0||!c->pages[j]->section)return false;
            parent=c->pages[j]->parent;
        }
    }return true;
}
bool ks_buttons(KsCatalog *c,const char *path,bool russian){
    int index=ks_find(c,"kaarne.buttons");if(index<0)return false;
    KsPage *p=c->pages[index];if(!p->builtin||p->count!=2)return false;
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
static bool valid_page(const KsPage *p){
    if(!p)return false;
    if(p->section)return p->count==0;
    if(!p->count)return false;
    int secrets=0;
    for(int i=0;i<p->count;i++){const KsField *f=&p->fields[i];if(f->type==KS_CHOICE&&!f->dynamic&&!f->option_count)return false;if(f->type==KS_SECRET)secrets++;}
    if(secrets>1||(p->restart_field&&!p->autosave))return false;
    return true;
}
/* A compiled-in page uses the same renderer and ownership rules as a
 * builtin page, without an external schema or state-response protocol.
 * During migration it may replace its matching legacy external page. */
bool ks_register_native(KsCatalog *c,const KsPage *spec){
    if(!c||!spec||!spec->id||!spec->slot||!spec->parent||!spec->icon||
       !ident(spec->id)||!ident(spec->slot)||!ident(spec->parent)||!ident(spec->icon)||
       ks_native_parent(spec->id)||!plain(spec->label,KS_VALUE)||!*spec->label||
       !plain(spec->confirm,KS_VALUE)||spec->group<0||spec->group>3||
       spec->section||spec->refresh_field||spec->restart_field||!spec->native_read||
       !spec->fields||spec->count<1||spec->count>KS_FIELDS)return false;
    int old=ks_find(c,spec->id);
    if(old>=0){
        const KsPage *previous=c->pages[old];
        if(previous->builtin||previous->section||previous->native_read||
           strcmp(previous->parent,spec->parent)||strcmp(previous->slot,spec->slot))return false;
    }else if(c->count>=KS_PAGES)return false;
    int slot=strcmp(spec->slot,"-")?ks_slot(c,spec->slot):-1;
    if(slot>=0&&slot!=old)return false;
    if(!ks_native_parent(spec->parent)){
        int parent=ks_find(c,spec->parent);
        if(parent<0||!c->pages[parent]->section)return false;
    }
    KsPage *p=calloc(1,sizeof *p);if(!p)return false;
    p->group=spec->group;p->autosave=spec->autosave;
    p->native_read=spec->native_read;p->native_command=spec->native_command;
    p->id=strdup(spec->id);p->slot=strdup(spec->slot);p->parent=strdup(spec->parent);
    p->icon=strdup(spec->icon);p->label=strdup(spec->label);p->confirm=strdup(spec->confirm);
    p->fields=calloc((size_t)spec->count,sizeof *p->fields);
    if(!p->id||!p->slot||!p->parent||!p->icon||!p->label||!p->confirm||!p->fields)goto bad;
    snprintf(p->icon_tag,sizeof p->icon_tag,"@%s",p->icon);
    for(int i=0;i<spec->count;i++){
        const KsField *src=&spec->fields[i];
        if(!src->id||!ident(src->id)||field_index(p,src->id)>=0||
           !plain(src->label,KS_VALUE)||!*src->label||src->dynamic||
           src->visible_if.source||src->enabled_if.source||
           (src->type!=KS_STATUS&&src->type!=KS_SWITCH&&src->type!=KS_CHOICE&&src->type!=KS_ACTION)||
           (src->type!=KS_STATUS&&!spec->native_command))goto bad;
        KsField *f=&p->fields[p->count++];
        f->id=strdup(src->id);f->label=strdup(src->label);f->type=src->type;
        if(!f->id||!f->label)goto bad;
        if(src->type==KS_CHOICE){
            if(!src->options||src->option_count<1||src->option_count>KS_OPTIONS)goto bad;
            for(int j=0;j<src->option_count;j++){
                const KsOption *o=&src->options[j];
                if(!plain(o->id,KS_VALUE)||!*o->id||!plain(o->label,KS_VALUE)||!*o->label||
                   option_index(f,o->id)>=0||!options_add(f,o->id,o->label))goto bad;
            }
        }
    }
    if(old>=0){page_free(c->pages[old]);c->pages[old]=p;}
    else c->pages[c->count++]=p;
    return true;
bad:
    page_free(p);return false;
}
bool ks_native_status(KsField *f,const char *value){
    if(!f||f->type!=KS_STATUS||!plain(value,KS_VALUE))return false;
    char *copy=strdup(value);if(!copy)return false;
    free(f->status);f->status=copy;return true;
}
bool ks_refresh_native(KsPage *p,void *display){
    if(!p||!p->native_read)return false;
    ks_unload(p);
    for(int i=0;i<p->count;i++)
        for(int j=0;j<p->fields[i].option_count;j++)p->fields[i].options[j].disabled=false;
    if(!p->native_read(p,display))goto bad;
    for(int i=0;i<p->count;i++){
        KsField *f=&p->fields[i];
        if(f->type==KS_STATUS){if(!f->status)goto bad;}
        else if(f->type!=KS_ACTION){if(!ks_valid(f,f->actual))goto bad;f->draft=f->actual;}
    }
    p->loaded=true;return true;
bad:
    ks_unload(p);p->failed=true;return false;
}
KsCatalog *ks_load(const char *path,bool russian){
    if(!path||path[0]!='/')return NULL;
    FILE *file=fopen(path,"r");if(!file){fprintf(stderr,"kaarne: cannot read settings manifest %s: %s\n",path,strerror(errno));return NULL;}
    KsCatalog *c=calloc(1,sizeof *c);
    if(!c){fclose(file);return NULL;}
    c->current=c->choice=c->job_page=c->confirm_field=c->edit_field=c->gesture_key=-1;
    char line[2048],*v[12];size_t total=0;unsigned lineno=0;bool version=false;KsPage *p=NULL;KsField *f=NULL;
    while(fgets(line,sizeof line,file)){
        lineno++;
        size_t len=strlen(line);total+=len;
        if(total>65536||!len||line[len-1]!='\n')goto bad;
        line[--len]=0;
        if(!len||line[0]=='#')continue;
        int n=split(line,v,12);
        if(!version){if(n!=2||strcmp(v[0],"version")||strcmp(v[1],"2"))goto bad;version=true;continue;}
        if(n==10&&(!strcmp(v[0],"page")||!strcmp(v[0],"section"))){
            int group;
            if(p||c->count==KS_PAGES||!ident(v[1])||!integer(v[2],0,3,&group)||
               !ident(v[3])||!ident(v[4])||!ident(v[5])||
               !plain(v[6],KS_VALUE)||!*v[6]||!plain(v[7],KS_VALUE)||!*v[7]||
               !plain(v[8],KS_VALUE)||!plain(v[9],KS_VALUE)||ks_native_parent(v[1]))goto bad;
            for(int i=0;i<c->count;i++)if(!strcmp(c->pages[i]->id,v[1]))goto bad;
            if(strcmp(v[3],"-")&&ks_slot(c,v[3])>=0)goto bad;
            p=calloc(1,sizeof *p);if(!p)goto bad;
            c->pages[c->count++]=p;p->group=group;
            p->section=!strcmp(v[0],"section");
            p->id=strdup(v[1]);p->slot=strdup(v[3]);p->parent=strdup(v[4]);p->icon=strdup(v[5]);p->label=strdup(v[russian?7:6]);p->confirm=strdup(v[russian?9:8]);
            if(!p->id||!p->slot||!p->parent||!p->icon||!p->label||!p->confirm||(p->section&&(*p->confirm||strcmp(p->slot,"-"))))goto bad;
            snprintf(p->icon_tag,sizeof p->icon_tag,"@%s",p->icon);
            f=NULL;
        }else if(n>=5&&!strcmp(v[0],"field")){
            if(!p||p->count==KS_FIELDS||!ident(v[1])||field_index(p,v[1])>=0||
               !plain(v[3],KS_VALUE)||!*v[3]||!plain(v[4],KS_VALUE)||!*v[4])goto bad;
            if(p->section)goto bad;
            KsField *next=realloc(p->fields,(size_t)(p->count+1)*sizeof *next);if(!next)goto bad;
            p->fields=next;f=&p->fields[p->count++];*f=(KsField){0};
            f->id=strdup(v[1]);f->label=strdup(v[russian?4:3]);
            if(!f->id||!f->label)goto bad;
            if(!strcmp(v[2],"number")||!strcmp(v[2],"slider")){
                f->type=!strcmp(v[2],"slider")?KS_SLIDER:KS_NUMBER;
                if(n!=8||!integer(v[5],-1000000,1000000,&f->min)||!integer(v[6],-1000000,1000000,&f->max)||
                   !integer(v[7],1,1000000,&f->step)||f->max<f->min||(f->max-f->min)%f->step)goto bad;
                f->declared_min=f->min;f->declared_max=f->max;f->declared_step=f->step;
            }else if(!strcmp(v[2],"file")){
                if(n!=6||!*v[5]||strlen(v[5])>63||strspn(v[5],"abcdefghijklmnopqrstuvwxyz0123456789,")!=strlen(v[5]))goto bad;
                f->type=KS_FILE;f->suffixes=strdup(v[5]);if(!f->suffixes)goto bad;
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
        }else if(n==4&&(!strcmp(v[0],"visible-if")||!strcmp(v[0],"enabled-if"))){
            if(!p||p->section||!plain(v[3],KS_VALUE)||!*v[3])goto bad;
            int target=field_index(p,v[1]),source=field_index(p,v[2]);
            if(target<0||source<0||target==source)goto bad;
            KsField *src=&p->fields[source];
            if(src->type==KS_SWITCH){if(strcmp(v[3],"0")&&strcmp(v[3],"1"))goto bad;}
            else if(src->type!=KS_CHOICE||(!src->dynamic&&option_index(src,v[3])<0))goto bad;
            KsCondition *condition=!strcmp(v[0],"visible-if")?&p->fields[target].visible_if:&p->fields[target].enabled_if;
            if(condition->source)goto bad;
            condition->source=source+1;condition->value=strdup(v[3]);if(!condition->value)goto bad;
            f=NULL;
        }else if(n==1&&!strcmp(v[0],"autosave")){
            if(!p||p->section||p->autosave)goto bad;
            p->autosave=true;f=NULL;
        }else if(n==2&&!strcmp(v[0],"restart-after")){
            if(!p||p->section||p->restart_field)goto bad;
            int i=field_index(p,v[1]);
            if(i<0||p->fields[i].type!=KS_ACTION)goto bad;
            p->restart_field=i+1;f=NULL;
        }else if(n==2&&!strcmp(v[0],"refresh-on")){
            if(!p||p->section||p->refresh_field)goto bad;
            int i=field_index(p,v[1]);
            if(i<0||p->fields[i].type!=KS_CHOICE)goto bad;
            p->refresh_field=i+1;f=NULL;
        }else if(n==1&&!strcmp(v[0],"end")){
            if(!valid_page(p))goto bad;
            p=NULL;f=NULL;
        }else goto bad;
    }
    if(ferror(file)||!version||p||!c->count||!valid_graph(c))goto bad;
    fclose(file);return c;
bad:
    fprintf(stderr,"kaarne: invalid settings manifest %s:%u\n",path,lineno);
    fclose(file);ks_free(c);return NULL;
}
/* A package-owned descriptor selects an unprivileged executable. One
 * invalid module cannot hide the other modules or replace builtin pages. */
static int descriptor_filter(const struct dirent *e){
    size_t n=strlen(e->d_name);
    return n>5&&!strcmp(e->d_name+n-5,".conf");
}
static bool descriptor(const char *path,char manifest[2048],char exec[2048]){
    FILE *f=fopen(path,"r");if(!f)return false;
    char line[4096],*v[3];bool version=false,ok=true;manifest[0]=exec[0]=0;
    unsigned lines=0;
    while(fgets(line,sizeof line,f)){
        size_t n=strlen(line);
        if(++lines>32||!n||line[n-1]!='\n'){ok=false;break;}
        line[n-1]=0;if(!*line||*line=='#')continue;
        if(split(line,v,3)!=2){ok=false;break;}
        if(!version){if(strcmp(v[0],"version")||strcmp(v[1],"1")){ok=false;break;}version=true;continue;}
        char *dest=!strcmp(v[0],"manifest")?manifest:!strcmp(v[0],"exec")?exec:NULL;
        if(!dest||*dest||v[1][0]!='/'||!plain(v[1],2048)){ok=false;break;}
        strcpy(dest,v[1]);
    }
    ok=ok&&!ferror(f)&&version&&*manifest&&*exec&&access(exec,X_OK)==0;
    fclose(f);return ok;
}
KsCatalog *ks_discover(KsCatalog *base,const char *dir,bool russian){
    if(!base){base=calloc(1,sizeof *base);if(!base)return NULL;
        base->current=base->choice=base->job_page=base->confirm_field=base->edit_field=base->gesture_key=-1;}
    if(!dir||dir[0]!='/')return base;
    struct dirent **entries=NULL;int n=scandir(dir,&entries,descriptor_filter,alphasort);
    if(n<0)return base;
    int external=0;
    for(int i=0;i<n;i++){
        char path[4096],manifest[2048],exec[2048];
        int length=snprintf(path,sizeof path,"%s/%s",dir,entries[i]->d_name);
        free(entries[i]);
        if(length<0||length>=(int)sizeof path||!descriptor(path,manifest,exec)){
            fprintf(stderr,"kaarne: invalid provider descriptor %s\n",path);continue;
        }
        KsCatalog *module=ks_load(manifest,russian);if(!module)continue;
        bool ok=module->count+base->count<=KS_PAGES;
        for(int j=0;ok&&j<module->count;j++){
            KsPage *p=module->pages[j];
            if(ks_find(base,p->id)>=0||(strcmp(p->slot,"-")&&ks_slot(base,p->slot)>=0))ok=false;
            else{p->provider=strdup(exec);ok=p->provider!=NULL;}
        }
        if(ok){
            memmove(base->pages+external+module->count,base->pages+external,(size_t)(base->count-external)*sizeof base->pages[0]);
            memcpy(base->pages+external,module->pages,(size_t)module->count*sizeof base->pages[0]);
            base->count+=module->count;external+=module->count;module->count=0;
        }else fprintf(stderr,"kaarne: provider collision or limit: %s\n",path);
        ks_free(module);
    }
    free(entries);return base;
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
