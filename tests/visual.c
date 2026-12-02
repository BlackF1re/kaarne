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
    /* Exhaustively compare both implementations over odd/even dimensions,
     * reflected borders, degenerate rows and deterministic random frames. */
    uint32_t state=1;uint8_t src[37*35],line[37];
    for(int h=1;h<=35;h++)for(int w=1;w<=37;w++){
        for(int i=0;i<w*h;i++){state=state*1664525u+1013904223u;src[i]=(uint8_t)(state>>28);}
        KvFilter f;assert(kv_filter_init(&f,w));
        for(int y=0;y<h;y++){
            kv_filter_line(&f,src,h,y,line);
            for(int x=0;x<w;x++)assert(line[x]==kv_pixel(src,w,h,x,y));
        }
        kv_filter_free(&f);
    }
    return 0;
}
