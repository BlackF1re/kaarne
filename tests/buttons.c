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
    puts("Physical button gestures: OK");
}
