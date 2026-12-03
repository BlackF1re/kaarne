#include "export-trace.h"
#include <assert.h>
#include <locale.h>
#include <libintl.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;setlocale(LC_ALL,"");bindtextdomain("kaarne","/usr/share/locale");textdomain("kaarne");
 Display *d=XOpenDisplay(NULL);assert(d);int sc=DefaultScreen(d);Window root=RootWindow(d,sc),win=XCreateSimpleWindow(d,root,0,0,400,260,0,0,WhitePixel(d,sc));
 XMapWindow(d,win);XSync(d,False);KuCanvas c={0};assert(ku_open(&c,d,win,DefaultVisual(d,sc),DefaultColormap(d,sc)));
 trace_open(argv[1],argv[2]);char name[128]; int theme=0;
 #define START(label,W,H) do{snprintf(name,sizeof name,"%s%s",label,theme==1?", Theme=Dark":theme==2?", Theme=Mono":", Theme=Light");XResizeWindow(d,win,W,H);XSync(d,False);trace_begin(d,win,W,H,name);ku_clear(&c,(KuRect){0,0,W,H});}while(0)
 #define END trace_end()
 #define R ((KuRect){0,0,300,64})
 for(theme=0;theme<3;theme++){ku_theme(&c,theme);
 const char *states[]={"Normal","Focused","Unavailable"};
 const unsigned flags[]={0,KU_FOCUSED,KU_UNAVAILABLE};
 const char *kinds[]={"Primary","Secondary","Quiet"};
 for(int k=0;k<3;k++)for(int i=0;i<3;i++){char label[100];snprintf(label,sizeof label,"Button/Kind=%s, State=%s",kinds[k],states[i]);START(label,300,64);ku_button(&c,R,"Кнопка",(KuButton)k,flags[i]);END;}
 for(int i=0;i<3;i++){char label[100];snprintf(label,sizeof label,"Icon button/State=%s",states[i]);START(label,64,64);ku_icon_button(&c,(KuRect){0,0,64,64},KU_PLUS,flags[i]);END;}
 const char *sel[]={"Off","On","Mixed"};
 for(int k=0;k<3;k++)for(int i=0;i<3;i++){char label[100];snprintf(label,sizeof label,"Checkbox/Value=%s, State=%s",sel[k],states[i]);START(label,300,64);ku_checkbox(&c,R,"Параметр",flags[i]|(k==1?KU_SELECTED:k==2?KU_MIXED:0));END;}
 for(int k=0;k<2;k++)for(int i=0;i<3;i++){
   char label[100];unsigned f=flags[i]|(k?KU_SELECTED:0);
   snprintf(label,sizeof label,"Radio/Value=%s, State=%s",sel[k],states[i]);START(label,300,64);ku_radio(&c,R,"Параметр",f);END;
   snprintf(label,sizeof label,"Switch/Value=%s, State=%s",sel[k],states[i]);START(label,300,64);ku_switch(&c,R,"Параметр",f);END;
   snprintf(label,sizeof label,"Segment/Value=%s, State=%s",sel[k],states[i]);START(label,148,64);ku_segment(&c,(KuRect){0,0,148,64},"Вариант",f);END;
   snprintf(label,sizeof label,"Option/Value=%s, State=%s",sel[k],states[i]);START(label,300,64);ku_option(&c,R,"Вариант",f);END;
   snprintf(label,sizeof label,"Row/Value=%s, State=%s",sel[k],states[i]);START(label,300,80);ku_row(&c,(KuRect){0,0,300,80},"Настройки","Система",f);END;
   snprintf(label,sizeof label,"Dropdown/Open=%s, State=%s",k?"Yes":"No",states[i]);START(label,300,64);ku_dropdown(&c,R,"Вариант",k,flags[i]);END;
 }
 for(int i=0;i<4;i++){char label[100];unsigned f=i==3?KU_ERROR:flags[i];snprintf(label,sizeof label,"Field/State=%s",i==3?"Error":states[i]);START(label,300,64);ku_field(&c,R,"Текст",f);END;}
 START("Edit field/State=Focused",300,64);ku_edit_field(&c,R,"Текст",strlen("Текст"),KU_FOCUSED);END;
 for(int i=0;i<3;i++){char label[100];snprintf(label,sizeof label,"Slider/State=%s",states[i]);START(label,300,64);ku_slider(&c,R,40,100,flags[i]);END;}
 for(int k=0;k<3;k++){char label[100];snprintf(label,sizeof label,"Progress/Value=%d",k*50);START(label,300,12);ku_progress(&c,(KuRect){0,0,300,12},k*50,100);END;}
 for(int k=0;k<2;k++)for(int i=0;i<3;i++){char label[100];int w=k?64:300,h=k?240:64;snprintf(label,sizeof label,"Scrollbar/Axis=%s, State=%s",k?"Vertical":"Horizontal",states[i]);START(label,w,h);ku_scrollbar(&c,(KuRect){0,0,w,h},k?KU_VERTICAL:KU_HORIZONTAL,20,40,100,flags[i]);END;}
 for(int k=0;k<3;k++){char label[100];snprintf(label,sizeof label,"Pagination/Position=%s",k==0?"First":k==1?"Middle":"Last");START(label,300,64);ku_pagination(&c,R,k*2,5,0);END;}
 const char *status[]={"Unknown","Pending","Confirmed","Stale","Failed","Unavailable"};
 for(int k=0;k<6;k++){char label[100];snprintf(label,sizeof label,"Status/State=%s",status[k]);START(label,300,96);ku_status(&c,(KuRect){0,0,300,96},k,"Батарея","09:41");END;}
 START("Dialog/Kind=Confirm",400,240);ku_dialog(&c,(KuRect){0,0,400,240},"Подтверждение","Сохранить изменения?");ku_button(&c,(KuRect){24,152,172,64},"Отмена",KU_SECONDARY_BUTTON,0);ku_button(&c,(KuRect){204,152,172,64},"Да",KU_PRIMARY,0);END;
 for(int k=0;k<4;k++){char label[100];snprintf(label,sizeof label,"Battery/State=%s",k==0?"Unknown":k==1?"Half":k==2?"Charging":"Full");START(label,74,62);ku_battery(&c,0,0,k==0?-1:k==1?50:k==2?82:100,k==2,k==3,k==0?"—":k==1?"50%":k==2?"82%":"FULL");END;}
 for(int k=0;k<8;k++){char label[100];snprintf(label,sizeof label,"Wi-Fi/State=%d",k);START(label,40,40);ku_wifi_status(&c,(KuRect){0,0,40,40},k<5?k:4,k<5?0:k-4);END;}
 for(int k=0;k<2;k++){char label[100];snprintf(label,sizeof label,"Light/Value=%s",sel[k]);START(label,40,40);ku_light_status(&c,(KuRect){0,0,40,40},k,KU_ACTION);END;}
 for(int k=0;k<3;k++)for(int i=0;i<3;i++){char label[100];snprintf(label,sizeof label,"Round control/Kind=%s, State=%s",k==0?"Power":k==1?"Light off":"Light on",states[i]);START(label,64,64);ku_round_control(&c,(KuRect){0,0,64,64},k,flags[i]);END;}
 const char *icons[]={"Home","Grid","Windows","Settings","Wi-Fi","Battery","Sun","Keyboard","Refresh","Power","Folder","Terminal","Left","Right","Down","Close","Check","Plus","Minus","Search","Moon","Lock","Wi-Fi off","Up"};
 for(int k=0;k<24;k++){char label[100];snprintf(label,sizeof label,"Native icon/Name=%s",icons[k]);START(label,32,32);ku_icon(&c,(KuRect){0,0,32,32},k,KU_INK);END;}
 }
 ku_close(&c);XCloseDisplay(d);return 0;
}
