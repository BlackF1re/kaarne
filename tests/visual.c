#include "../src/visual.h"
#include <assert.h>
int main(void){
    uint8_t white[15],black[15]={0};
    for(int i=0;i<15;i++)white[i]=15;
    for(int y=0;y<3;y++)for(int x=0;x<5;x++){
        assert(kv_pixel(white,5,3,x,y)==15);
        assert(kv_pixel(black,5,3,x,y)>=5&&kv_pixel(black,5,3,x,y)<=10);
    }
    uint8_t one=0;assert(kv_pixel(&one,1,1,0,0)==15);
    return 0;
}
