/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included in shell.c: use the native navigation, canvas, focus and jobs. */
static KsPage *extension_page(Shell *s){
    KsCatalog *c=s->extensions;
    return c&&c->current>=0&&c->current<c->count?c->pages[c->current]:NULL;
}
static bool extension_busy(Shell *s){
    return s->job.kind==KS_READ_JOB||s->job.kind==KS_WRITE_JOB;
}
static void extension_button(Shell *s,KuRect r,const char *label,KuButton style,int action,int arg,bool enabled){
    ku_button(&s->ui,r,label,style,enabled?flags(s):KU_UNAVAILABLE);
    target_enabled(s,r,action,arg,enabled);
}
static void extension_view(Shell *s){
    KsPage *p=extension_page(s);if(!p)return;
    KsCatalog *c=s->extensions;
    if(p->section){provider_section(s,p);return;}
    int w=s->w-48;
    bool busy=extension_busy(s)||p->refresh,ready=p->loaded&&!busy;
    if(c->gesture_key>=0){
        const char *names[]={_("Single press"),_("Long press"),_("Double press")};
        int y=heading(s,_("Key bindings"),1);
        for(int j=0;j<3;j++,y+=72){KuRect r={24,y,w,64};ku_option(&s->ui,r,names[j],c->gestures[c->gesture_key]==j?KU_SELECTED:flags(s));target_enabled(s,r,EXT_GESTURE_PICK,j,true);}
        return;
    }
    if(c->choice>=0&&c->choice<p->count){
        KsField *f=&p->fields[c->choice];int y=heading(s,f->label,1);
        if(f->type==KS_FILE){text(s,(KuRect){24,y,w,32},KU_META,KU_MUTED,c->directory);y+=40;}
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
        if(y+136<=s->body_h)button(s,(KuRect){24,y+72,w,64},_("Apply"),KU_PRIMARY,EXT_TEXT_DONE,0);
        return;
    }
    int y=heading(s,p->label,1);
    if(!p->loaded||busy||p->failed){
        const char *msg=busy?(s->job.kind==KS_WRITE_JOB?_("Applying…"):_("Loading…")):
            p->failed?_("Operation failed"):_("Unavailable");
        text(s,(KuRect){24,y,w,36},KU_SECONDARY,KU_MUTED,msg);y+=40;
    }
    bool bindings=p->builtin&&!strcmp(p->id,"kaarne.buttons")&&p->count>=5&&(p->count-2)%3==0;
    int keys=bindings?(p->count-2)/3:0,rows=bindings?keys+2:p->count;
    int per=max(1,(s->body_h-y-152)/112),pages=max(1,(rows+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);
    for(int row=s->app_page*per;row<rows&&row<(s->app_page+1)*per;row++,y+=112){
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
        int i=bindings?3*keys+row-keys:row;
        KsField *f=&p->fields[i];KuRect r={24,y+36,w,64};
        if(f->type!=KS_SWITCH&&f->type!=KS_ACTION)text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_INK,f->label);
        if(f->type==KS_CHOICE){
            const char *label=p->loaded?f->options[f->draft].label:_("Unknown");
            ku_dropdown(&s->ui,r,label,false,ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_CHOICE,i,ready);
        }else if(f->type==KS_NUMBER){
            char value[32];if(p->loaded)snprintf(value,sizeof value,"%d",f->draft);else snprintf(value,sizeof value,"—");
            int bw=min(64,w/3);
            KuRect minus={24,y+36,bw,64},plus={24+w-bw,y+36,bw,64};
            bool down=ready&&ks_valid(f,f->draft-f->step),up=ready&&ks_valid(f,f->draft+f->step);
            ku_icon_button(&s->ui,minus,KU_MINUS,down?flags(s):KU_UNAVAILABLE);
            target_enabled(s,minus,EXT_NUMBER,i*2,down);
            KuRect center={24+bw,y+36,w-2*bw,64};ku_field(&s->ui,center,value,ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,center,EXT_TEXT,i,ready);
            ku_icon_button(&s->ui,plus,KU_PLUS,up?flags(s):KU_UNAVAILABLE);
            target_enabled(s,plus,EXT_NUMBER,i*2+1,up);
        }else if(f->type==KS_SWITCH){
            check_enabled(s,(KuRect){24,y+16,w,64},f->label,f->draft,EXT_SWITCH,i,ready);
        }else if(f->type==KS_FILE){
            KuRect entry={r.x,r.y,r.w-72,r.h},browse={r.x+r.w-64,r.y,64,64};
            ku_field(&s->ui,entry,ready?f->input:_("Unknown"),ready?flags(s):KU_UNAVAILABLE);target_enabled(s,entry,EXT_TEXT,i,ready);
            ku_icon_button(&s->ui,browse,KU_FOLDER,ready?flags(s):KU_UNAVAILABLE);target_enabled(s,browse,EXT_FILE,i,ready);
        }else if(f->type==KS_TEXT||f->type==KS_SECRET){
            const char *label=f->type==KS_SECRET?(f->input[0]?"********":""):f->input;
            ku_field(&s->ui,r,ready?label:_("Unknown"),ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_TEXT,i,ready);
        }else if(f->type==KS_STATUS){
            text(s,r,KU_BODY,KU_INK,p->loaded?f->status:_("Unknown"));
        }else if(f->type==KS_ACTION){
            extension_button(s,(KuRect){24,y+16,w,64},f->label,KU_SECONDARY_BUTTON,EXT_INVOKE,i,ready&&!ks_changed(p));
        }
    }
    int by=s->body_h-144,bw=(w-8)/2;
    extension_button(s,(KuRect){24,by,bw,64},_("Refresh"),KU_SECONDARY_BUTTON,EXT_REFRESH,0,!busy);
    bool writable=false;for(int i=0;i<p->count;i++)if(p->fields[i].type!=KS_STATUS&&p->fields[i].type!=KS_ACTION)writable=true;
    if(writable)extension_button(s,(KuRect){32+bw,by,w-bw-8,64},_("Apply"),KU_PRIMARY,EXT_APPLY,0,ready&&ks_changed(p));
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
