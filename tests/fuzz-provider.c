/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/settings-provider.h"
#include <stdint.h>
int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    if(size>65536)return 0;
    KsCatalog *c=ks_builtin(false);if(!c)return 0;
    for(int i=0;i<c->count;i++)if(ks_state(c->pages[i],(const char *)data,size)){
        ks_apply_conditions(c->pages[i]);(void)ks_changed(c->pages[i]);ks_unload(c->pages[i]);
    }
    ks_free(c);return 0;
}
