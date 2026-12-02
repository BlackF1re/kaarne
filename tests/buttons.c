#include "../src/buttons.h"
#include <assert.h>
static int n;static char last[24];
static void emit(void *ctx,const char *action){(void)ctx;n++;strcpy(last,action);}
int main(void){
    KaButtons b;ka_buttons_defaults(&b);
    ka_buttons_edge(&b,0,1,10,emit,NULL);assert(n==1&&!strcmp(last,"Left"));
    ka_buttons_edge(&b,0,0,20,emit,NULL);
    ka_buttons_edge(&b,2,1,100,emit,NULL);assert(ka_buttons_wait(&b,100)==1000);
    ka_buttons_tick(&b,1100,emit,NULL);assert(n==2&&!strcmp(last,"recent-apps"));
    ka_buttons_edge(&b,2,0,1200,emit,NULL);assert(n==2);
    strcpy(b.action[3][2],"keyboard");ka_buttons_edge(&b,3,1,2000,emit,NULL);ka_buttons_edge(&b,3,0,2010,emit,NULL);
    ka_buttons_edge(&b,3,1,2100,emit,NULL);ka_buttons_edge(&b,3,0,2110,emit,NULL);assert(n==3&&!strcmp(last,"keyboard"));
    ka_buttons_edge(&b,3,1,3000,emit,NULL);ka_buttons_cancel(&b);ka_buttons_tick(&b,5000,emit,NULL);assert(n==3);
    assert(ka_button_valid("desktop-home")&&ka_button_valid("applications"));
    strcpy(b.action[2][0],"desktop-home");
    ka_buttons_edge(&b,2,1,6000,emit,NULL);ka_buttons_edge(&b,2,0,6100,emit,NULL);
    assert(n==4&&!strcmp(last,"desktop-home"));
    strcpy(b.action[3][0],"applications");strcpy(b.action[3][2],"light-toggle");
    ka_buttons_edge(&b,3,1,7000,emit,NULL);ka_buttons_edge(&b,3,0,7100,emit,NULL);
    ka_buttons_tick(&b,7450,emit,NULL);assert(n==5&&!strcmp(last,"applications"));
    strcpy(b.action[0][0],"touch-toggle");
    ka_buttons_edge(&b,0,1,8000,emit,NULL);assert(n==6&&!strcmp(last,"touch-toggle"));
    ka_buttons_edge(&b,0,2,8100,emit,NULL);ka_buttons_edge(&b,0,2,8200,emit,NULL);assert(n==6);
    ka_buttons_edge(&b,0,0,8300,emit,NULL);
    ka_buttons_edge(&b,0,1,8400,emit,NULL);assert(n==7&&!strcmp(last,"touch-toggle"));
    assert(ka_button_valid("sys-reboot")&&!ka_button_valid("sys-../../sh"));
    ka_buttons_defaults(&b);n=0;
    strcpy(b.action[4][1],"sys-reboot");
    ka_buttons_edge(&b,4,1,9000,emit,NULL);
    ka_buttons_edge(&b,4,0,9100,emit,NULL);
    ka_buttons_tick(&b,9450,emit,NULL);assert(n==1&&!strcmp(last,"lock"));
    ka_buttons_edge(&b,4,1,9500,emit,NULL);
    ka_buttons_edge(&b,4,0,9600,emit,NULL);
    ka_buttons_edge(&b,4,1,9700,emit,NULL);
    ka_buttons_edge(&b,4,0,9800,emit,NULL);assert(n==2&&!strcmp(last,"light-toggle"));
    ka_buttons_edge(&b,4,1,9900,emit,NULL);
    ka_buttons_tick(&b,10900,emit,NULL);assert(n==3&&!strcmp(last,"sys-reboot"));
    ka_buttons_edge(&b,4,2,11000,emit,NULL);
    ka_buttons_edge(&b,4,0,11100,emit,NULL);assert(n==3);
    FILE *f=tmpfile();assert(f);fputs("v2 500 300\n17 Up none none\n",f);rewind(f);
    assert(ka_buttons_load_v2(&b,f));fclose(f);b.active|=UINT32_C(1)<<17;
    ka_buttons_edge(&b,17,1,12000,emit,NULL);assert(!strcmp(last,"Up"));
    puts("Physical button gestures: OK");
}
