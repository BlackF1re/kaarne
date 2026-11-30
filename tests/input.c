/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "kaarne/ui.h"
#include <assert.h>
#include <string.h>

int main(void){
    KuRect r={10,20,64,64};
    assert(ku_contains(r,10,20)&&ku_contains(r,73,83));
    assert(!ku_contains(r,74,83)&&!ku_contains(r,9,20));
    KuRect q=ku_intersect(r,(KuRect){70,80,40,40});
    assert(q.w==4&&q.h==4);
    assert(ku_intersect(r,(KuRect){80,80,10,10}).w==0);
    KuInput input={0};
    assert(!ku_action(&input,1,r,true,(KuEvent){KU_PRESS,20,30}));
    assert(input.capture==1&&input.focus==1);
    assert(!ku_action(&input,2,r,true,(KuEvent){KU_RELEASE,20,30}));
    assert(ku_action(&input,1,r,true,(KuEvent){KU_RELEASE,20,30}));
    assert(!ku_action(&input,1,r,true,(KuEvent){KU_RELEASE,20,30}));
    assert(ku_action(&input,1,r,true,(KuEvent){KU_ACTIVATE,0,0}));
    assert(!ku_action(&input,1,r,false,(KuEvent){KU_ACTIVATE,0,0}));
    assert(!input.focus);
    ku_action(&input,1,r,true,(KuEvent){KU_PRESS,20,30});
    assert(!ku_action(&input,1,r,true,(KuEvent){KU_RELEASE,100,100}));
    ku_action(&input,1,r,true,(KuEvent){KU_PRESS,20,30});
    ku_cancel(&input);assert(!input.capture);
    const uint32_t ids[]={1,3,4};
    assert(ku_focus_next(1,ids,3,false)==3);
    assert(ku_focus_next(1,ids,3,true)==4);
    assert(ku_focus_next(0,ids,3,false)==1);
    assert(ku_focus_next(1,ids,0,false)==0);

    KuRect track={0,0,100,64};
    assert(ku_range_value(track,KU_HORIZONTAL,-20,0,100)==0);
    assert(ku_range_value(track,KU_HORIZONTAL,99,0,100)==100);
    assert(ku_range_value(track,KU_HORIZONTAL,20,0,0)==0);
    KuRangeDrag drag={0};int value=-1;
    assert(ku_slider_input(&drag,track,100,50,(KuEvent){KU_PRESS,55,30},&value));
    assert(value==50&&drag.active); /* Grab off-center, no jump. */
    assert(ku_slider_input(&drag,track,100,50,(KuEvent){KU_MOTION,65,30},&value));
    assert(value>50&&value<80&&drag.active);
    assert(ku_slider_input(&drag,track,100,50,(KuEvent){KU_RELEASE,200,100},&value));
    assert(value==100&&!drag.active);
    assert(!ku_slider_input(&drag,track,100,50,(KuEvent){KU_RELEASE,50,30},&value));
    assert(ku_slider_input(&drag,track,100,50,(KuEvent){KU_PRESS,20,30},&value));
    assert(value<10&&drag.active); /* Tap the track. */
    assert(!ku_slider_input(&drag,track,100,50,(KuEvent){KU_CANCEL,0,0},&value));
    assert(!drag.active);
    assert(!ku_slider_input(&drag,track,100,50,(KuEvent){KU_MOTION,50,30},&value));

    KuRect bar={0,0,64,320};
    q=ku_scroll_thumb(bar,KU_VERTICAL,80,20,100);
    assert(q.y==256&&q.h==64);
    assert(ku_scroll_value(bar,KU_VERTICAL,320,0,20,100)==80);
    assert(ku_scroll_thumb(bar,KU_VERTICAL,0,100,100).h==320);
    KuScrollDrag scroll={0};
    assert(!ku_scroll_input(&scroll,bar,KU_VERTICAL,0,20,100,(KuEvent){KU_PRESS,32,200},&value));
    assert(ku_scroll_input(&scroll,bar,KU_VERTICAL,0,20,100,(KuEvent){KU_RELEASE,32,200},&value));
    assert(value==20);
    ku_scroll_input(&scroll,bar,KU_VERTICAL,0,20,100,(KuEvent){KU_PRESS,32,10},&value);
    assert(ku_scroll_input(&scroll,bar,KU_VERTICAL,0,20,100,(KuEvent){KU_RELEASE,32,266},&value)&&value==80);

    char s[16]="a";KuEdit edit;
    assert(ku_edit_init(&edit,s,sizeof s));
    assert(ku_edit_insert(&edit,"\xd0\xb1",2));
    assert(edit.cursor==3&&strlen(s)==3);
    ku_edit_move(&edit,false);assert(edit.cursor==1);
    assert(ku_edit_insert(&edit,"Z",1));assert(strcmp(s,"aZ\xd0\xb1")==0);
    assert(ku_edit_delete(&edit)&&strcmp(s,"aZ")==0);
    assert(ku_edit_backspace(&edit)&&strcmp(s,"a")==0);
    assert(!ku_edit_insert(&edit,"\xc0\xaf",2));
    assert(!ku_edit_insert(&edit,"\xed\xa0\x80",3));
    assert(!ku_edit_insert(&edit,"\n",1));
    assert(!ku_edit_insert(&edit,"123456789012345",15));
    ku_edit_edge(&edit,false);assert(!ku_edit_backspace(&edit));
    assert(ku_edit_delete(&edit)&&!*s);
    return 0;
}
