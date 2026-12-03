/* Render the production locker without enrolling or changing real credentials. */
#include "export-trace.h"
#include <X11/Xutil.h>
static int traced_line(Display *d,Drawable w,GC gc,int x,int y,int u,int v){
    XPoint p[]={{(short)x,(short)y},{(short)u,(short)v}};
    trace_gc_path(d,w,gc,p,2);return XDrawLine(d,w,gc,x,y,u,v);
}
#define XDrawLine traced_line
#define main kaarne_auth_main
#include "../src/lock.c"
#undef main
#undef XDrawLine
#include <assert.h>
static void screen(Lock *l,const char *name,int stage,int pattern,int rows,int cols,int count,int blurred){
    l->stage=stage;l->cfg.pattern=pattern;l->cfg.rows=rows;l->cfg.cols=cols;l->cfg.lines=1;l->cfg.points=1;
    l->previous_stage=-1;l->dirty=2;l->painted=-1;l->count=count;
    strcpy(l->pin,"123456");
    for(int i=0;i<count;i++)l->nodes[i]=i;
    if(l->backdrop){XSetWindowBackground(l->d,l->win,WhitePixel(l->d,DefaultScreen(l->d)));XFreePixmap(l->d,l->backdrop);l->backdrop=None;}
    if(blurred){l->backdrop=kv_backdrop(l->d,l->win);if(l->backdrop)XSetWindowBackgroundPixmap(l->d,l->win,l->backdrop);}
    trace_begin(l->d,l->win,l->w,l->h,name);
    if(l->backdrop)trace_image(getenv("KAARNE_LOCK_BACKDROP"),l->w,l->h);
    draw(l);trace_meta("lock",stage,pattern,rows,cols);
    if(stage==0){trace_target(l->d,l->win,(KuRect){24,0,64,64},1,7,1,"lock-settings");for(int i=0;i<9;i++)trace_target(l->d,l->win,l->controls[i],1,i,1,"lock-settings");}
    else if(pattern){trace_target(l->d,l->win,l->grid,2,0,1,"lock-pattern");for(int i=10;i<12;i++)trace_target(l->d,l->win,l->keys[i],3,i,1,"lock-key");}
    else for(int i=0;i<12;i++)trace_target(l->d,l->win,l->keys[i],3,i,1,"lock-key");
    trace_end();
}
int main(int argc,char **argv){
    if(argc!=4)return 2;
    setlocale(LC_ALL,"");bindtextdomain("kaarne",LOCALEDIR);bind_textdomain_codeset("kaarne","UTF-8");textdomain("kaarne");
    Lock l={0};l.d=XOpenDisplay(NULL);assert(l.d);int sc=DefaultScreen(l.d);Window root=RootWindow(l.d,sc);
    l.w=DisplayWidth(l.d,sc);l.h=DisplayHeight(l.d,sc);
    l.win=XCreateSimpleWindow(l.d,root,0,0,(unsigned)l.w,(unsigned)l.h,0,0,WhitePixel(l.d,sc));
    XMapRaised(l.d,l.win);XSync(l.d,False);
    assert(ku_open(&l.ui,l.d,l.win,DefaultVisual(l.d,sc),DefaultColormap(l.d,sc)));
    setenv("KAARNE_LOCK_BACKDROP",argv[3],1);
    trace_open(argv[1],argv[2]);
    /* Settings uses the actual dimensions of the setup window. */
    int w=l.w,h=l.h;l.w=min(758,w);l.h=min(1024,h);
    XResizeWindow(l.d,l.win,(unsigned)l.w,(unsigned)l.h);
    assert(shuffle(&l));
    screen(&l,"Настройки блокировки",0,0,3,3,0,0);
    screen(&l,"Установка PIN",1,0,3,3,0,0);
    screen(&l,"Подтверждение PIN",2,0,3,3,4,0);
    screen(&l,"Проверка старого PIN",3,0,3,3,0,0);
    screen(&l,"Установка графического ключа",1,1,5,4,4,0);
    screen(&l,"Подтверждение графического ключа",2,1,5,4,0,0);
    l.w=w;l.h=h;XResizeWindow(l.d,l.win,(unsigned)w,(unsigned)h);
    screen(&l,"Холодный запуск — PIN",4,0,3,3,0,0);
    screen(&l,"Холодный запуск — графический ключ",4,1,5,4,0,0);
    screen(&l,"Разблокировка поверх фона — PIN",4,0,3,3,4,1);
    screen(&l,"Разблокировка поверх фона — графический ключ",4,1,5,4,4,1);
    strcpy(l.notice,_("Incorrect code. Try again."));screen(&l,"Неверный PIN",4,0,3,3,0,1);l.notice[0]=0;
    l.cfg.reveal=1;screen(&l,"PIN — открытый ввод",4,0,3,3,4,1);l.cfg.reveal=0;
    l.cfg.shuffle=1;assert(shuffle(&l));screen(&l,"PIN — перемешанная клавиатура",4,0,3,3,0,1);
    ku_close(&l.ui);XCloseDisplay(l.d);return 0;
}
