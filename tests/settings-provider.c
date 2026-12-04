/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/settings-provider.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static bool native_read(KsPage *p,void *display){
    if(!display)return false;
    p->fields[1].actual=1;
    return ks_native_status(&p->fields[0],"Ready");
}
static bool native_command(const KsPage *p,int field,char **args,size_t cap){
    if(field!=-1||cap<3||!ks_valid(&p->fields[1],p->fields[1].draft))return false;
    args[0]="/bin/true";args[1]=p->fields[1].draft?"1":"0";args[2]=NULL;return true;
}
static void test_native(KsCatalog *c){
    KsField fields[]={{.id="status",.label="State",.type=KS_STATUS},
                      {.id="power",.label="Power",.type=KS_SWITCH}};
    KsPage spec={.id="vendor.0",.label="Compiled",.slot="-",.parent="root",
        .icon="battery",.confirm="",.group=0,.autosave=true,.fields=fields,.count=2,
        .native_read=native_read,.native_command=native_command};
    int old=ks_find(c,spec.id),count=c->count;assert(old>=0);
    assert(ks_register_native(c,&spec)&&c->count==count);
    KsPage *p=c->pages[old];assert(!p->provider&&p->native_read&&p->fields!=fields);
    assert(!ks_register_native(c,&spec));
    assert(ks_refresh_native(p,c)&&p->loaded&&!ks_changed(p));
    assert(!strcmp(p->fields[0].status,"Ready")&&p->fields[1].draft==1);
    p->fields[1].draft=0;assert(ks_changed(p));char *args[3]={0};
    assert(p->native_command(p,-1,args,3)&&!strcmp(args[1],"0")&&!args[2]);
    assert(ks_refresh_native(p,c)&&!ks_changed(p)&&p->fields[1].draft==1);
    assert(!ks_refresh_native(p,NULL)&&!p->loaded&&p->failed&&!p->fields[0].status);
    spec.id="vendor.new";assert(ks_register_native(c,&spec)&&c->count==count+1);
}
int main(void){
    char path[]="/tmp/kaarne-settings-XXXXXX";int fd=mkstemp(path);assert(fd>=0);
    FILE *f=fdopen(fd,"w");assert(f);
    fputs("version\t2\npage\tvendor.example\t0\tusb\troot\tdrive-removable-media\tDevice\tУстройство\tConfirm?\tПодтвердить?\n"
          "field\tmode\tchoice\tMode\tРежим\noption\ta\tA\tА\noption\tb\tB\tБ\n"
          "field\tlimit\tslider\tLimit\tПорог\t5\t30\t1\nfield\tactive\tswitch\tActive\tАктивно\n"
          "field\tstate\tstatus\tState\tСостояние\nfield\trestart\taction\tRestart\tПерезапуск\nvisible-if\tlimit\tactive\t1\nenabled-if\trestart\tmode\ta\nrefresh-on\tmode\nend\n",f);
    assert(!fclose(f));
    KsCatalog *c=ks_load(path,true);assert(c&&c->count==1&&ks_slot(c,"usb")==0);
    KsPage *p=c->pages[0];assert(!strcmp(p->label,"Устройство")&&!strcmp(p->icon,"drive-removable-media")&&!strcmp(p->parent,"root"));
    const char *state="value\tmode\ta\nrange\tlimit\t10\t30\t5\nvalue\tlimit\t15\nvalue\tactive\t1\nvalue\tstate\tReady\ndisabled\tmode\tb\n";
    assert(!p->fields[0].input&&!p->fields[0].status);
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    assert(!p->fields[0].input&&!p->fields[0].status);
    assert(!p->fields[1].input&&!p->fields[1].status);
    assert(p->fields[1].min==10&&p->fields[1].step==5&&!ks_valid(&p->fields[1],16));
    assert(p->fields[3].status&&!p->fields[3].input);
    ks_unload(p);assert(!p->fields[1].input&&!p->fields[3].status);assert(p->fields[1].min==5&&p->fields[1].step==1);
    assert(ks_state(p,state,strlen(state)));
    assert(!ks_valid(&p->fields[0],1));assert(!ks_valid(&p->fields[1],31));
    assert(p->refresh_field==1);assert(ks_visible(p,1)&&ks_interactive(p,4));
    p->fields[2].draft=0;assert(!ks_visible(p,1)&&!ks_interactive(p,1));p->fields[2].draft=1;
    p->fields[0].draft=1;assert(!ks_interactive(p,4));p->fields[0].draft=0;
    p->fields[1].draft=20;assert(ks_changed(p));
    char val[32];assert(!strcmp(ks_value(&p->fields[1],val,sizeof val),"20"));
    assert(!ks_state(p,"value\tmode\ta\n",13)&&!p->loaded);
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    ks_free(c);
    f=fopen(path,"w");assert(f);
    fputs("version\t2\npage\tvendor.auto\t0\t-\troot\tbattery\tAuto\tAuto\t\t\nfield\tvalue\tswitch\tValue\tValue\nfield\trestart\taction\tRestart\tRestart\nautosave\nrestart-after\trestart\nend\n",f);
    assert(!fclose(f));c=ks_load(path,false);assert(c);p=c->pages[0];
    assert(p->autosave&&p->restart_field==2&&!ks_visible(p,1));
    state="value\tvalue\t1\n";assert(ks_state(p,state,strlen(state)));
    assert(!ks_changed(p)&&ks_visible(p,0)&&!ks_interactive(p,1));
    ks_free(c);
    f=fopen(path,"w");assert(f);
    fputs("version\t2\npage\tvendor.dynamic\t0\t-\troot\tpreferences-system\tDynamic\tDynamic\t\t\nfield\tnet\tchoices\tNetwork\tNetwork\nfield\tname\ttext\tName\tName\nfield\tpassword\tsecret\tPassword\tPassword\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c);p=c->pages[0];
    state="option\tnet\t/a/b\tNetwork\nvalue\tnet\t/a/b\nvalue\tname\tExample\n";
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    strcpy(p->fields[2].input,"secret");assert(ks_changed(p));
    assert(!strcmp(ks_value(&p->fields[2],val,sizeof val),"-"));
    ks_clear_input(p);assert(!ks_changed(p));
    const char *invalid="option\tnet\t/a/b\t\xc0\xaf\nvalue\tnet\t/a/b\nvalue\tname\tExample\n";
    assert(!ks_state(p,invalid,strlen(invalid)));
    ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t2\nsection\tvendor.menu\t0\t-\tdisplay\tvideo-display\tMenu\tMenu\t\t\nend\npage\tvendor.child\t0\t-\tvendor.menu\tbattery\tChild\tChild\t\t\nfield\tstatus\tstatus\tState\tState\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c&&c->count==2&&c->pages[0]->section&&ks_has_children(c,"vendor.menu"));ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t2\nsection\tvendor.cycle\t0\t-\tvendor.cycle\tbattery\tCycle\tCycle\t\t\nend\n",f);assert(!fclose(f));assert(!ks_load(path,false));
    f=fopen(path,"w");assert(f);fputs("version\t2\npage\tvendor.file\t0\t-\troot\tfolder\tFile\tFile\t\t\nfield\tpath\tfile\tPath\tPath\tttf,otf\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c);p=c->pages[0];
    state="value\tpath\t\n";assert(ks_state(p,state,strlen(state)));
    assert(ks_file_list(&p->fields[0],"/tmp"));ks_file_close(&p->fields[0]);assert(!p->fields[0].options);
    const char *listing="dir\t/tmp\t..\nfile\t/tmp/font.ttf\tfont.ttf\n";
    assert(ks_file_state(&p->fields[0],listing,strlen(listing)));
    assert(p->fields[0].option_count==2&&p->fields[0].options[0].directory);
    assert(!ks_file_state(&p->fields[0],"bad",3)&&p->fields[0].option_count==2);
    ks_file_close(&p->fields[0]);ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t1\n",f);assert(!fclose(f));
    assert(!ks_load(path,false));unlink(path);
    char dir[]="/tmp/kaarne-providers-XXXXXX";assert(mkdtemp(dir));
    char manifest[512],descriptor[512];
    for(int i=0;i<3;i++){
        snprintf(manifest,sizeof manifest,"%s/m%d.tsv",dir,i);
        f=fopen(manifest,"w");assert(f);
        fprintf(f,"version\t2\npage\tvendor.%d\t0\t-\troot\tbattery\tModule\tModule\t\t\nfield\tn\tnumber\tN\tN\t-5\t5\t1\nend\n",i==2?0:i);
        assert(!fclose(f));
        snprintf(descriptor,sizeof descriptor,"%s/%d.conf",dir,i);
        f=fopen(descriptor,"w");assert(f);
        fprintf(f,"version\t1\nmanifest\t%s\nexec\t/bin/true\n",manifest);assert(!fclose(f));
    }
    c=ks_discover(NULL,dir,false);assert(c&&c->count==2);
    assert(!strcmp(c->pages[0]->provider,"/bin/true")&&ks_find(c,"vendor.1")>=0);
    state="value\tn\t-2\n";assert(ks_state(c->pages[0],state,strlen(state)));
    test_native(c);
    ks_free(c);
    for(int i=0;i<3;i++){snprintf(manifest,sizeof manifest,"%s/m%d.tsv",dir,i);unlink(manifest);snprintf(descriptor,sizeof descriptor,"%s/%d.conf",dir,i);unlink(descriptor);}rmdir(dir);
    puts("Native settings schema, localization, state and validation: OK");return 0;
}
