/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/settings-provider.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    KsCatalog *c=ks_builtin(true);assert(c&&c->count>=15);
    int i=ks_find(c,"kaarne.keyboard");assert(i>=0);
    KsPage *p=c->pages[i];assert(!strcmp(p->label,"Клавиатура")&&p->count==8);
    const char *state="value\thold\t450\nvalue\tdouble\t300\nvalue\theight\t32\nvalue\tnumbers\t1\nvalue\tgap\t6\nvalue\trepeat\t100\nvalue\tlayouts\tus,ru\nvalue\tvariants\t\n";
    assert(ks_state(p,state,strlen(state))&&!ks_changed(p));
    p->fields[0].draft=500;assert(ks_changed(p));
    assert(!ks_state(p,"value\thold\t450\n",15)&&!p->loaded);
    assert(ks_state(p,state,strlen(state)));ks_unload(p);assert(!p->fields[6].input);
    i=ks_find(c,"kaarne.poweroff");assert(i>=0);p=c->pages[i];
    state="value\tpath\t\nvalue\trotation\t0\nrange\tzoom\t100\t300\t25\nvalue\tzoom\t150\nvalue\tx\t50\nvalue\ty\t50\nvalue\toperation\tsave\n";
    assert(ks_state(p,state,strlen(state))&&ks_visible(p,0));
    assert(p->fields[2].max==300&&!ks_valid(&p->fields[2],160));
    assert(ks_file_list(&p->fields[0],"/tmp"));ks_file_close(&p->fields[0]);
    const char *listing="dir\t/tmp\t..\nfile\t/tmp/a.png\ta.png\n";
    assert(ks_file_state(&p->fields[0],listing,strlen(listing)));
    assert(p->fields[0].option_count==2&&!ks_file_state(&p->fields[0],"bad",3));
    ks_unload(p);assert(p->fields[2].max==400&&!p->fields[0].options);
    i=ks_find(c,"kaarne.wifi");assert(i>=0);p=c->pages[i];
    state="option\tstation\twlan0\tWi-Fi\nvalue\tstation\twlan0\noption\tnetwork\tx\tNetwork\nvalue\tnetwork\tx\nvalue\toperation\tconnect\n";
    assert(ks_state(p,state,strlen(state)));assert(p->refresh_field==1&&ks_visible(p,2));
    strcpy(p->fields[2].input,"secret");assert(ks_changed(p));ks_clear_input(p);assert(!ks_changed(p));
    p->fields[3].draft=0;ks_apply_conditions(p);assert(!ks_visible(p,2));
    ks_free(c);c=ks_builtin(false);assert(c&&ks_find(c,"kaarne.keyboard")>=0);
    assert(!strcmp(c->pages[ks_find(c,"kaarne.keyboard")]->label,"Keyboard"));
    ks_free(c);puts("Compiled settings and asynchronous state: OK");return 0;
}
