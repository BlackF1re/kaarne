/* Native keyboard trace, including actual key geometry and popup. */
#include "export-trace.h"
#include <X11/Xutil.h>
static int traced_lines(Display *d,Drawable w,GC gc,XPoint *p,int n,int mode){trace_gc_path(d,w,gc,p,n);return XDrawLines(d,w,gc,p,n,mode);}
static int traced_polygon(Display *d,Drawable w,GC gc,XPoint *p,int n,int shape,int mode){XGCValues v={0};XGetGCValues(d,gc,GCForeground,&v);XColor color={.pixel=v.foreground};XQueryColor(d,DefaultColormap(d,DefaultScreen(d)),&color);KuCanvas c={.display=d,.drawable=w};c.colors[KU_INK].color.red=color.red;trace_polygon(&c,p,n,KU_INK);return XFillPolygon(d,w,gc,p,n,shape,mode);}
#define XDrawLines traced_lines
#define XFillPolygon traced_polygon
#define main kaarne_keyboard_main
#include "../src/keyboard.c"
#undef main
#undef XDrawLines
#undef XFillPolygon
#include <assert.h>
static void sample(Keyboard *k,const char *name,int group,int shift,int symbols,int numbers,int height,int popup){
    k->symbols=symbols;k->shift=shift;k->numbers=numbers;k->height=height;k->popup=0;k->pressed.action=0;
    XkbLockGroup(k->display,XkbUseCoreKbd,group);XSync(k->display,False);XkbGetState(k->display,XkbUseCoreKbd,&k->state);
    place(k);XMapRaised(k->display,k->window);XSync(k->display,False);
    ku_target(&k->canvas,k->window);build_keys(k);
    if(popup){for(size_t i=0;i<k->count;i++){Key q=k->keys[i];if((popup==1&&q.action==SEND&&q.alternatives[1])||(popup==2&&q.action==SPACE)){k->pressed=q;hold(k);break;}}}
    trace_begin(k->display,k->window,k->bounds.w,k->bounds.h,name);
    trace_meta("keyboard",group,shift,symbols,numbers);
    ku_target(&k->canvas,k->window);
    ku_clear(&k->canvas,(KuRect){0,0,k->bounds.w,k->bounds.h});
    for(size_t i=0;i<k->count;i++){Key *q=&k->keys[i];if(*q->label||q->action==SHIFT)paint_key(k,q);}
    if(k->popup){ku_surface(&k->canvas,k->popup_bounds,9,KU_PAPER,KU_INK,2);
       for(size_t i=0;i<k->choice_count;i++){Key *q=&k->choices[i];if(k->popup==LANGUAGES)ku_radio(&k->canvas,q->rect,q->label,i==k->state.group?KU_SELECTED:0);else text_label(k,q->rect,KU_BODY,q->label,true);trace_target(k->display,k->window,q->rect,q->action,(int)q->sym,1,"keyboard-choice");}}
    else for(size_t i=0;i<k->count;i++){Key *q=&k->keys[i];if(*q->label||q->action==SHIFT)trace_target(k->display,k->window,q->rect,q->action,(int)q->sym,1,"keyboard");}
    trace_end();k->pressed.action=0;k->popup=0;
}
int main(int argc,char **argv){
 if(argc!=3)return 2;setlocale(LC_ALL,"");Keyboard k={0};k.display=XOpenDisplay(NULL);assert(k.display);int sc=DefaultScreen(k.display);
 k.root=RootWindow(k.display,sc);k.window=XCreateSimpleWindow(k.display,k.root,0,0,1,1,0,0,WhitePixel(k.display,sc));k.strut=atom(&k,"_NET_WM_STRUT");k.partial=atom(&k,"_NET_WM_STRUT_PARTIAL");
 assert(ku_open(&k.canvas,k.display,k.window,DefaultVisual(k.display,sc),DefaultColormap(k.display,sc)));preferences(&k);reload_map(&k);k.visible=true;
 trace_open(argv[1],argv[2]);
 for(int g=0;g<2;g++)for(int sh=0;sh<3;sh++){char name[100];snprintf(name,sizeof name,"Клавиатура — %s / %s",g?"RU":"EN",sh==0?"lower":sh==1?"Shift":"Caps");sample(&k,name,g,sh,0,1,32,0);}
 sample(&k,"Клавиатура — символы",0,0,1,1,32,0);
 sample(&k,"Клавиатура — без цифрового ряда",0,0,0,0,32,0);
 sample(&k,"Клавиатура — альтернативные символы",1,0,0,1,32,1);
 sample(&k,"Клавиатура — выбор языка",0,0,0,1,32,2);
 sample(&k,"Клавиатура — высота 22%",0,0,0,1,22,0);sample(&k,"Клавиатура — высота 42%",0,0,0,1,42,0);
 release_buffer(&k);ku_close(&k.canvas);XCloseDisplay(k.display);return 0;
}
