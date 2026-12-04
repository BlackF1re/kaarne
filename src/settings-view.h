/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included in shell.c: use the native navigation, canvas, focus and jobs. */
static KsPage *extension_page(Shell *s){
    KsCatalog *c=s->extensions;
    return c&&c->current>=0&&c->current<c->count?c->pages[c->current]:NULL;
}
static bool extension_busy(Shell *s){
    return s->settings_job.kind==KS_READ_JOB||s->settings_job.kind==KS_WRITE_JOB||s->settings_job.kind==KS_FILE_JOB;
}
static void extension_button(Shell *s,KuRect r,const char *label,KuButton style,int action,int arg,bool enabled){
    ku_button(&s->ui,r,label,style,enabled?flags(s):KU_UNAVAILABLE);
    target_enabled(s,r,action,arg,enabled);
}
static int extension_columns(Shell *s,const KsField *f,int width,int height){
    if(f->type!=KS_CHOICE||f->option_count<2||f->option_count>16)return 0;
    int longest=0;
    for(int i=0;i<f->option_count;i++)longest=max(longest,ku_text_width(&s->ui,KU_BODY,f->options[i].label));
    int cols=clamp((width+8)/max(100,longest+48),1,min(4,f->option_count));
    int rows=(f->option_count+cols-1)/cols;
    return 40+rows*68<=height?cols:0;
}
/* Common Wi-Fi path: power, scan, disconnect and visible network rows. */
static bool wifi_page(Shell *s,KsPage *p,bool busy){
    if(strcmp(p->id,"kaarne.wifi")||p->count!=4)return false;
    KsField *station=&p->fields[0],*net=&p->fields[1],*secret=&p->fields[2],*op=&p->fields[3];
    bool ready=p->loaded&&!busy,radio_busy=s->job.kind==4||s->job.kind==KA_WIFI_JOB;
    int required=88+72+(s->wifi_enabled>=0?72:0)+(station->option_count>2&&ready?72:0)+(ready&&op->draft==1&&net->draft>0?108:0);
    if(s->body_h<required+148)return false;
    int w=s->w-48,y=heading(s,p->label,1);
    if(s->wifi_enabled>=0){check_enabled(s,(KuRect){24,y,w,64},_("Wi-Fi"),s->wifi_enabled,WIFI,0,!busy&&!radio_busy);y+=72;}
    int half=(w-8)/2;
    extension_button(s,(KuRect){24,y,half,64},_("Scan"),KU_SECONDARY_BUTTON,WIFI_UI_OP,2,ready&&!radio_busy&&station->draft>0);
    extension_button(s,(KuRect){32+half,y,w-half-8,64},_("Disconnect"),KU_SECONDARY_BUTTON,WIFI_UI_OP,3,ready&&!radio_busy&&s->wifi==1);
    y+=72;
    if(station->option_count>2&&ready){ku_dropdown(&s->ui,(KuRect){24,y,w,64},station->options[station->draft].label,false,flags(s));target(s,(KuRect){24,y,w,64},EXT_CHOICE,0);y+=72;}
    if(ready&&op->draft==1&&net->draft>0&&net->draft<net->option_count){
        text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_INK,net->options[net->draft].label);y+=36;
        int pw=w*2/3;
        ku_field(&s->ui,(KuRect){24,y,pw-8,64},secret->input&&*secret->input?"********":secret->label,flags(s));
        target(s,(KuRect){24,y,pw-8,64},EXT_TEXT,2);
        extension_button(s,(KuRect){24+pw,y,w-pw,64},_("Connect"),KU_PRIMARY,WIFI_UI_OP,1,!radio_busy);y+=72;
    }
    int ids[KS_PAGES],n=provider_children(s,"kaarne.wifi",ids),extra=0;
    for(int i=0;i<n;i++)if(strcmp(s->extensions->pages[ids[i]]->id,p->id))extra++;
    int networks=ready?max(0,net->option_count-1):0;
    int per=max(1,(s->body_h-y-76)/72);
    if(networks+extra<=max(0,(s->body_h-y)/72))per=max(1,networks+extra);
    int pages=max(1,(networks+extra+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);
    int first=s->app_page*per,last=first+per;
    for(int i=first;i<last&&i<networks+extra;i++,y+=72){
        KuRect r={24,y,w,64};
        if(i<networks){
            int item=i+1;ku_option(&s->ui,r,net->options[item].label,(net->draft==item?KU_SELECTED:0)|(radio_busy?KU_UNAVAILABLE:flags(s)));
            target_enabled(s,r,WIFI_UI_PICK,item,!radio_busy&&ks_valid(net,item));
        }else{
            int pos=i-networks;
            for(int j=0;j<n;j++)if(strcmp(s->extensions->pages[ids[j]]->id,p->id)&&pos--==0){provider_row(s,r,ids[j]);break;}
        }
    }
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
    if(!ready&&y+40<=s->body_h)text(s,(KuRect){24,y,w,32},KU_META,KU_MUTED,busy?_("Loading…"):_("Unknown"));
    return true;
}
static void extension_view(Shell *s){
    KsPage *p=extension_page(s);if(!p)return;
    KsCatalog *c=s->extensions;
    if(p->section){provider_section(s,p);return;}
    int w=s->w-48;
    bool busy=extension_busy(s)||p->refresh,ready=p->loaded&&!busy;
    if(c->choice<0&&c->edit_field<0&&c->gesture_key<0&&wifi_page(s,p,busy))return;
    bool gesture=c->gesture_key>=0;
    bool choice=c->choice>=0&&c->choice<p->count&&p->fields[c->choice].type==KS_CHOICE;
    int selection_page=s->app_page;
    if(gesture||choice)s->app_page=c->return_page;
    if(c->choice>=0&&c->choice<p->count&&!choice){
        KsField *f=&p->fields[c->choice];int y=heading(s,f->label,1);
        if(f->type==KS_FILE){text(s,(KuRect){24,y,w,32},KU_META,KU_MUTED,busy?_("Loading…"):c->directory);y+=40;}
        if((f->dynamic||f->type==KS_FILE)&&f->option_count>8){
            KuRect search={24,y,w,64};
            if(c->edit_field==-2)ku_edit_field(&s->ui,search,c->filter,s->form_edit.cursor,KU_FOCUSED);
            else ku_field(&s->ui,search,*c->filter?c->filter:_("Search"),flags(s));
            target_enabled(s,search,EXT_FILTER,0,ready);y+=72;
        }
        int count=0,indices[KS_OPTIONS];
        for(int i=0;i<f->option_count;i++)if(!*c->filter||contains_fold(f->options[i].label,c->filter)||contains_fold(f->options[i].id,c->filter))indices[count++]=i;
        if(s->body_h-y<72)return;
        int per=max(1,(s->body_h-y)/72);
        if(count>per&&s->body_h-y>=136)per=max(1,(s->body_h-y-72)/72);
        int pages=max(1,(count+per-1)/per);
        s->app_page=clamp(s->app_page,0,pages-1);
        for(int j=s->app_page*per;j<count&&j<(s->app_page+1)*per;j++){
            int i=indices[j];
            KuRect r={24,y,w,64};
            bool enabled=ready&&(f->type==KS_FILE||ks_valid(f,i))&&!f->options[i].disabled;
            if(f->type==KS_FILE){if(flags(s))ku_surface(&s->ui,r,8,KU_PAPER,KU_INK,3);themed_icon(s,(KuRect){r.x+12,r.y+16,32,32},f->options[i].directory?"@folder":"@document-open",f->options[i].directory?KU_FOLDER:KU_SETTINGS,KU_PAPER,KU_INK);text(s,(KuRect){r.x+60,r.y,r.w-72,r.h},KU_BODY,KU_INK,f->options[i].label);}
            else ku_option(&s->ui,r,f->options[i].label,(enabled?flags(s):KU_UNAVAILABLE)|(f->draft==i?KU_SELECTED:0));
            target_enabled(s,r,EXT_OPTION,i,enabled);y+=72;
        }
        if(pages>1&&s->body_h-y>=64)pagination(s,s->body_h-68,s->app_page,pages);
        return;
    }
    if(c->edit_field>=0&&c->edit_field<p->count){
        KsField *f=&p->fields[c->edit_field];int y=heading(s,f->label,1);
        KuRect r={24,y,w,64};
        char masked[KS_VALUE];const char *shown=f->input;
        if(f->type==KS_SECRET){size_t n=strlen(f->input);memset(masked,'*',n);masked[n]=0;shown=masked;}
        ku_edit_field(&s->ui,r,shown,s->form_edit.cursor,KU_FOCUSED);
        target(s,r,EXT_TEXT,c->edit_field);
        if(y+136<=s->body_h)button(s,(KuRect){24,y+72,w,64},_("Done"),KU_PRIMARY,EXT_TEXT_DONE,0);
        return;
    }
    int y=heading(s,p->label,1);
    if(!strcmp(p->id,"kaarne.about"))y=about_banner(s,y,w);
    if(!p->loaded||busy||p->failed){
        const char *msg=busy?(s->settings_job.kind==KS_WRITE_JOB?_("Applying…"):_("Loading…")):
            p->failed?_("Operation failed"):_("Unavailable");
        text(s,(KuRect){24,y,w,36},KU_SECONDARY,KU_MUTED,msg);y+=40;
    }
    else if(p->autosave)y+=40; /* Stable layout during write/readback. */
    bool bindings=!strcmp(p->id,"kaarne.buttons")&&p->count>=5&&(p->count-2)%3==0;
    int keys=bindings?(p->count-2)/3:0,rows=0,field_rows[KS_FIELDS];
    if(bindings)rows=keys+2;
    else for(int i=0;i<p->count;i++)if(ks_visible(p,i))field_rows[rows++]=i;
    int columns[KS_FIELDS]={0},heights[KS_FIELDS],starts[KS_FIELDS+1]={0};
    int available=max(112,s->body_h-y-152),pages=1,used=0;
    for(int row=0;row<rows;row++){
        int h=112;
        if(!bindings){
            KsField *f=&p->fields[field_rows[row]];
            if(f->type==KS_STATUS||f->type==KS_SWITCH||f->type==KS_ACTION)h=80;
            int cols=extension_columns(s,f,w,available);
            /* Staged forms expose short choices directly if they fit one row.
               Longer lists retain the dropdown, so the form stays compact. */
            if(!p->autosave&&(cols!=f->option_count||cols>4))cols=0;
            columns[row]=cols;
            if(cols)h=40+((f->option_count+cols-1)/cols)*68;
        }
        heights[row]=h;
        if(used&&used+h>available){starts[pages++]=row;used=0;}
        used+=h;
    }
    starts[pages]=rows;
    s->app_page=clamp(s->app_page,0,pages-1);
    int first=starts[s->app_page],last=starts[s->app_page+1];
    for(int row=first;row<last;y+=heights[row++]){
        if(bindings&&row<keys){
            int k=row*3,j=c->gestures[row];KsField *f=&p->fields[k+j];
            const char *names[]={_("Single press"),_("Long press"),_("Double press")};
            char label[KS_VALUE];snprintf(label,sizeof label,"%s",p->fields[k].label);char *suffix=strstr(label," — ");if(suffix)*suffix=0;
            text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_INK,label);
            int left=w/2-4;KuRect g={24,y+36,left,64},a={32+left,y+36,w-left-8,64};
            ku_dropdown(&s->ui,g,names[j],false,ready?flags(s):KU_UNAVAILABLE);target_enabled(s,g,EXT_GESTURE,row,ready);
            ku_dropdown(&s->ui,a,p->loaded?f->options[f->draft].label:_("Unknown"),false,ready?flags(s):KU_UNAVAILABLE);target_enabled(s,a,EXT_CHOICE,k+j,ready);
            continue;
        }
        int i=bindings?3*keys+row-keys:field_rows[row];
        bool field_ready=ready&&ks_interactive(p,i);
        KsField *f=&p->fields[i];KuRect r={24,y+36,w,64};
        if(f->type!=KS_SWITCH&&f->type!=KS_ACTION)text(s,(KuRect){24,y,f->type==KS_SLIDER?w/2:w,32},KU_SECONDARY,KU_INK,f->label);
        if(f->type==KS_CHOICE&&columns[row]){
            int cols=columns[row],bw=(w-(cols-1)*8)/cols;
            for(int j=0;j<f->option_count;j++){
                KuRect item={24+(j%cols)*(bw+8),y+36+(j/cols)*68,bw,64};
                bool enabled=field_ready&&ks_valid(f,j)&&!f->options[j].disabled;
                ku_segment(&s->ui,item,f->options[j].label,(enabled?flags(s):KU_UNAVAILABLE)|(p->loaded&&f->draft==j?KU_SELECTED:0));
                target_enabled(s,item,EXT_DIRECT_OPTION,i*KS_OPTIONS+j,enabled);
            }
        }else if(f->type==KS_CHOICE){
            const char *label=p->loaded?f->options[f->draft].label:_("Unknown");
            ku_dropdown(&s->ui,r,label,false,field_ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_CHOICE,i,field_ready);
        }else if(f->type==KS_SLIDER){
            char value[32];snprintf(value,sizeof value,"%d",f->draft);
            text(s,(KuRect){24+w/2,y,w/2,32},KU_SECONDARY,KU_INK,p->loaded?value:_("Unknown"));
            ku_slider(&s->ui,r,p->loaded?(f->draft-f->min)/f->step:0,(f->max-f->min)/f->step,field_ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_SLIDER,i,field_ready&&f->max>f->min);
        }else if(f->type==KS_NUMBER){
            char value[32];if(p->loaded)snprintf(value,sizeof value,"%d",f->draft);else snprintf(value,sizeof value,"—");
            int bw=min(64,w/3);
            KuRect minus={24,y+36,bw,64},plus={24+w-bw,y+36,bw,64};
            bool down=field_ready&&ks_valid(f,f->draft-f->step),up=field_ready&&ks_valid(f,f->draft+f->step);
            ku_icon_button(&s->ui,minus,KU_MINUS,down?flags(s):KU_UNAVAILABLE);
            target_enabled(s,minus,EXT_NUMBER,i*2,down);
            KuRect center={24+bw,y+36,w-2*bw,64};ku_field(&s->ui,center,value,field_ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,center,EXT_TEXT,i,field_ready);
            ku_icon_button(&s->ui,plus,KU_PLUS,up?flags(s):KU_UNAVAILABLE);
            target_enabled(s,plus,EXT_NUMBER,i*2+1,up);
        }else if(f->type==KS_SWITCH){
            check_enabled(s,(KuRect){24,y+8,w,64},f->label,f->draft,EXT_SWITCH,i,field_ready);
        }else if(f->type==KS_FILE){
            KuRect entry={r.x,r.y,r.w-72,r.h},browse={r.x+r.w-64,r.y,64,64};
            ku_field(&s->ui,entry,field_ready?f->input:_("Unknown"),field_ready?flags(s):KU_UNAVAILABLE);target_enabled(s,entry,EXT_TEXT,i,field_ready);
            ku_icon_button(&s->ui,browse,KU_FOLDER,field_ready?flags(s):KU_UNAVAILABLE);target_enabled(s,browse,EXT_FILE,i,field_ready);
        }else if(f->type==KS_TEXT||f->type==KS_SECRET){
            const char *label=f->type==KS_SECRET?(f->input&&f->input[0]?"********":""):f->input;
            ku_field(&s->ui,r,field_ready?label:_("Unknown"),field_ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_TEXT,i,field_ready);
        }else if(f->type==KS_STATUS){
            text(s,(KuRect){24,y+32,w,40},KU_BODY,KU_INK,p->loaded?f->status:_("Unknown"));
        }else if(f->type==KS_ACTION){
            extension_button(s,(KuRect){24,y+8,w,64},f->label,KU_SECONDARY_BUTTON,EXT_INVOKE,i,field_ready&&!ks_changed(p));
        }
    }
    int by=s->body_h-144,bw=(w-8)/2;
    bool writable=false;for(int i=0;i<p->count;i++)if(p->fields[i].type!=KS_STATUS&&p->fields[i].type!=KS_ACTION)writable=true;
    extension_button(s,(KuRect){24,by,p->autosave||!writable?w:bw,64},_("Refresh"),KU_SECONDARY_BUTTON,EXT_REFRESH,0,!busy);
    if(writable&&!p->autosave)extension_button(s,(KuRect){32+bw,by,w-bw-8,64},_("Apply"),KU_PRIMARY,EXT_APPLY,0,ready&&ks_changed(p));
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
    if(!gesture&&!choice)return;

    /* An expanded selector is a transient control on the current form, not
       another navigation page. Keep the form visible, and intercept taps. */
    const char *gestures[]={_("Single press"),_("Long press"),_("Double press")};
    KsField *field=choice?&p->fields[c->choice]:NULL;
    int selected=gesture?c->gestures[c->gesture_key]:field->draft;
    int count=gesture?3:field->option_count,indices[KS_OPTIONS],visible=0;
    for(int i=0;i<count;i++){
        const char *name=gesture?gestures[i]:field->options[i].label;
        if(gesture||!*c->filter||contains_fold(name,c->filter)||contains_fold(field->options[i].id,c->filter))
            indices[visible++]=i;
    }
    bool search=choice&&field->option_count>8;
    int open_action=gesture?EXT_GESTURE:EXT_CHOICE,open_arg=gesture?c->gesture_key:c->choice;
    KuRect anchor={24,88,w,64};
    for(int i=0;i<s->target_count;i++)if(s->targets[i].action==open_action&&s->targets[i].arg==open_arg){anchor=s->targets[i].rect;break;}
    int avail=max(0,s->body_h-88),extra=64+(search?72:0);
    int capacity=max(0,(avail-extra)/64);
    bool paged=visible>capacity&&capacity>1;
    if(paged)capacity=max(1,(avail-extra-68)/64);
    int np=capacity?max(1,(visible+capacity-1)/capacity):1;
    s->app_page=clamp(selection_page,0,np-1);
    int shown=capacity?min(capacity,max(0,visible-s->app_page*capacity)):0;
    int ph=extra+shown*64+(np>1?68:0);
    /* While the keyboard reserves most of a short work area, keep the
       search control usable and show the results after Enter hides it. */
    int py=clamp(anchor.y,88,max(88,s->body_h-ph));
    s->target_count=1;body_page_max=0;
    if(avail<64)return;
    ku_surface(&s->ui,(KuRect){24,py,w,min(ph,avail)},12,KU_PAPER,KU_CONTROL,2);
    const char *label=selected>=0&&selected<count?(gesture?gestures[selected]:field->options[selected].label):_("Unknown");
    KuRect head={24,py,w,64};
    ku_dropdown(&s->ui,head,label,true,flags(s));
    target(s,head,open_action,open_arg);py+=64;
    if(search&&py+64<=s->body_h){
        KuRect filter={24,py,w,64};
        if(c->edit_field==-2)ku_edit_field(&s->ui,filter,c->filter,s->form_edit.cursor,KU_FOCUSED);
        else ku_field(&s->ui,filter,*c->filter?c->filter:_("Search"),flags(s));
        target(s,filter,EXT_FILTER,0);py+=72;
    }
    for(int j=0;j<shown&&py+64<=s->body_h;j++,py+=64){
        int i=indices[s->app_page*capacity+j];KuRect item={24,py,w,64};
        bool enabled=gesture||(!field->options[i].disabled&&ks_valid(field,i));
        ku_option(&s->ui,item,gesture?gestures[i]:field->options[i].label,
            (enabled?flags(s):KU_UNAVAILABLE)|(i==selected?KU_SELECTED:0));
        target_enabled(s,item,gesture?EXT_GESTURE_PICK:EXT_OPTION,i,enabled);
    }
    if(np>1&&py+64<=s->body_h)pagination(s,py,s->app_page,np);
}
