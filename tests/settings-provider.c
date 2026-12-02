/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/settings-provider.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void){
    char path[]="/tmp/kaarne-settings-XXXXXX";int fd=mkstemp(path);assert(fd>=0);
    FILE *f=fdopen(fd,"w");assert(f);
    fputs("version\t2\npage\tvendor.example\t0\tusb\troot\tdrive-removable-media\tDevice\tУстройство\tConfirm?\tПодтвердить?\n"
          "field\tmode\tchoice\tMode\tРежим\noption\ta\tA\tА\noption\tb\tB\tБ\n"
          "field\tlimit\tnumber\tLimit\tПорог\t5\t30\t1\nfield\tactive\tswitch\tActive\tАктивно\n"
          "field\tstate\tstatus\tState\tСостояние\nfield\trestart\taction\tRestart\tПерезапуск\nend\n",f);
    assert(!fclose(f));
    KsCatalog *c=ks_load(path,true);assert(c&&c->count==1&&ks_slot(c,"usb")==0);
    KsPage *p=c->pages[0];assert(!strcmp(p->label,"Устройство")&&!strcmp(p->icon,"drive-removable-media")&&!strcmp(p->parent,"root"));
    const char *state="value\tmode\ta\nvalue\tlimit\t15\nvalue\tactive\t1\nvalue\tstate\tReady\ndisabled\tmode\tb\n";
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    assert(!ks_valid(&p->fields[0],1));assert(!ks_valid(&p->fields[1],31));
    p->fields[1].draft=20;assert(ks_changed(p));
    char val[32];assert(!strcmp(ks_value(&p->fields[1],val,sizeof val),"20"));
    assert(!ks_state(p,"value\tmode\ta\n",13)&&!p->loaded);
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    ks_free(c);
    f=fopen(path,"w");assert(f);
    fputs("version\t2\npage\tvendor.dynamic\t0\t-\troot\tpreferences-system\tDynamic\tDynamic\t\t\nfield\tnet\tchoices\tNetwork\tNetwork\nfield\tname\ttext\tName\tName\nfield\tpassword\tsecret\tPassword\tPassword\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c);p=c->pages[0];
    state="option\tnet\t/a/b\tNetwork\nvalue\tnet\t/a/b\nvalue\tname\tExample\n";
    assert(ks_state(p,state,strlen(state)));assert(!ks_changed(p));
    strcpy(p->fields[2].input,"secret");assert(ks_changed(p));
    assert(!strcmp(ks_value(&p->fields[2],val,sizeof val),"-"));
    ks_clear_input(p);assert(!ks_changed(p));
    ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t2\nsection\tvendor.menu\t0\t-\tdisplay\tvideo-display\tMenu\tMenu\t\t\nend\npage\tvendor.child\t0\t-\tvendor.menu\tbattery\tChild\tChild\t\t\nfield\tstatus\tstatus\tState\tState\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c&&c->count==2&&c->pages[0]->section&&ks_has_children(c,"vendor.menu"));ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t2\nsection\tvendor.cycle\t0\t-\tvendor.cycle\tbattery\tCycle\tCycle\t\t\nend\n",f);assert(!fclose(f));assert(!ks_load(path,false));
    f=fopen(path,"w");assert(f);fputs("version\t2\npage\tvendor.file\t0\t-\troot\tfolder\tFile\tFile\t\t\nfield\tpath\tfile\tPath\tPath\tttf,otf\nend\n",f);assert(!fclose(f));
    c=ks_load(path,false);assert(c);p=c->pages[0];
    state="value\tpath\t\n";assert(ks_state(p,state,strlen(state)));
    assert(ks_file_list(&p->fields[0],"/tmp"));ks_file_close(&p->fields[0]);assert(!p->fields[0].options);ks_free(c);
    f=fopen(path,"w");assert(f);fputs("version\t1\n",f);assert(!fclose(f));
    assert(!ks_load(path,false));unlink(path);
    puts("Native settings schema, localization, state and validation: OK");return 0;
}
