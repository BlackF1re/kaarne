#include "export-trace.h"
#define main kaarne_picker_main
#include "../src/file-picker.c"
#undef main
#include <assert.h>
static void render_picker(Picker *p,const char *name,int page,int focus,int theme){
 p->page=page;p->focus=focus;ku_theme(&p->ui,theme);trace_begin(p->d,p->win,p->w,p->h,name);draw(p);trace_meta("picker",page,pages(p),theme,p->failed);
 for(int j=0;j<p->per;j++){int i=p->page*p->per+j;if(i>=p->field.option_count)break;trace_target(p->d,p->win,(KuRect){24,88+j*72,p->w-48,64},1,i,1,p->field.options[i].directory?"picker-dir":"picker-file");}
 trace_target(p->d,p->win,(KuRect){24,p->h-80,64,64},2,0,p->page>0,"picker");
 trace_target(p->d,p->win,(KuRect){p->w-184,p->h-80,64,64},3,0,p->page+1<pages(p),"picker");
 trace_target(p->d,p->win,(KuRect){p->w-104,p->h-80,80,64},4,0,1,"picker");trace_end();
}
int main(int argc,char **argv){if(argc!=3)return 2;setlocale(LC_ALL,"");bindtextdomain("kaarne","/usr/share/locale");textdomain("kaarne");Picker p={.field={.type=KS_FILE,.suffixes="pdf,epub,ttf,otf,png"},.focus=-1};
 p.d=XOpenDisplay(NULL);assert(p.d);int sc=DefaultScreen(p.d);p.w=DisplayWidth(p.d,sc);if(p.w>758)p.w=758;p.h=DisplayHeight(p.d,sc);if(p.h>1024)p.h=1024;
 p.win=XCreateSimpleWindow(p.d,RootWindow(p.d,sc),0,0,p.w,p.h,0,0,WhitePixel(p.d,sc));XMapWindow(p.d,p.win);XSync(p.d,False);assert(ku_open(&p.ui,p.d,p.win,DefaultVisual(p.d,sc),DefaultColormap(p.d,sc)));
 trace_open(argv[1],argv[2]);assert(load(&p,"/tmp/kaarne-wireframe-files"));
 render_picker(&p,"Файловый диалог — каталог",0,-1,0);render_picker(&p,"Файловый диалог — фокус",0,2,0);render_picker(&p,"Файловый диалог — следующая страница",1,-1,0);
 render_picker(&p,"Файловый диалог — тёмная тема",0,-1,1);render_picker(&p,"Файловый диалог — монохромная тема",0,-1,2);
 assert(load(&p,"/tmp/kaarne-wireframe-files/Books"));render_picker(&p,"Файловый диалог — папка",0,-1,0);
 assert(load(&p,"/tmp/kaarne-wireframe-files/Empty"));render_picker(&p,"Файловый диалог — пустая папка",0,-1,0);p.failed=true;render_picker(&p,"Файловый диалог — ошибка",0,-1,0);
 ku_close(&p.ui);ks_file_close(&p.field);XCloseDisplay(p.d);return 0;}
