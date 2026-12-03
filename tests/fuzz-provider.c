/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/settings-provider.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    if(size>65536)return 0;
    char path[]="/tmp/kaarne-fuzz-XXXXXX";int fd=mkstemp(path);if(fd<0)return 0;
    FILE *out=fdopen(fd,"w");if(!out){close(fd);unlink(path);return 0;}
    static const char manifest[]="version\t2\npage\tfuzz.page\t0\t-\troot\tbattery\tFuzz\tFuzz\t\t\nfield\tn\tslider\tNumber\tNumber\t-100\t100\t1\nfield\tc\tchoices\tChoice\tChoice\nfield\ts\ttext\tText\tText\nfield\tp\tsecret\tPassword\tPassword\nend\n";
    if(size&&data[0]&1)fwrite(data+1,1,size-1,out);
    else fputs(manifest,out);
    if(!fclose(out)){
        KsCatalog *c=ks_load(path,false);
        if(c){
            for(int i=0;i<c->count;i++)if(ks_state(c->pages[i],(const char *)data,size)){
                ks_apply_conditions(c->pages[i]);(void)ks_changed(c->pages[i]);ks_unload(c->pages[i]);
            }
            ks_free(c);
        }
    }
    unlink(path);return 0;
}
