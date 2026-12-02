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
    int w=s->w-48;
    bool busy=extension_busy(s)||p->refresh,ready=p->loaded&&!busy;
    if(c->choice>=0&&c->choice<p->count){
        KsField *f=&p->fields[c->choice];int y=heading(s,f->label,1);
        int per=max(1,(s->body_h-y-72)/72);
        int pages=max(1,(f->option_count+per-1)/per);
        s->app_page=clamp(s->app_page,0,pages-1);
        for(int i=s->app_page*per;i<f->option_count&&i<(s->app_page+1)*per;i++){
            KuRect r={24,y,w,64};
            bool enabled=ready&&ks_valid(f,i)&&!f->options[i].disabled;
            ku_option(&s->ui,r,f->options[i].label,(enabled?flags(s):KU_UNAVAILABLE)|(f->draft==i?KU_SELECTED:0));
            target_enabled(s,r,EXT_OPTION,i,enabled);y+=72;
        }
        if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
        return;
    }
    if(c->edit_field>=0&&c->edit_field<p->count){
        KsField *f=&p->fields[c->edit_field];int y=heading(s,f->label,1);
        KuRect r={24,y,w,64};
        char masked[KS_VALUE];const char *shown=f->input;
        if(f->type==KS_SECRET){size_t n=strlen(f->input);memset(masked,'*',n);masked[n]=0;shown=masked;}
        ku_edit_field(&s->ui,r,shown,s->form_edit.cursor,KU_FOCUSED);
        target(s,r,EXT_TEXT,c->edit_field);
        button(s,(KuRect){24,y+72,w,64},_("Apply"),KU_PRIMARY,EXT_TEXT_DONE,0);
        return;
    }
    int y=heading(s,p->label,1);
    if(!p->loaded||busy||p->failed){
        const char *msg=busy?(s->job.kind==KS_WRITE_JOB?_("Applying…"):_("Loading…")):
            p->failed?_("Operation failed"):_("Unavailable");
        text(s,(KuRect){24,y,w,36},KU_SECONDARY,KU_MUTED,msg);y+=40;
    }
    int per=max(1,(s->body_h-y-152)/112),pages=max(1,(p->count+per-1)/per);
    s->app_page=clamp(s->app_page,0,pages-1);
    for(int i=s->app_page*per;i<p->count&&i<(s->app_page+1)*per;i++,y+=112){
        KsField *f=&p->fields[i];KuRect r={24,y+36,w,64};
        text(s,(KuRect){24,y,w,32},KU_SECONDARY,KU_INK,f->label);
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
            ku_text(&s->ui,(KuRect){24+bw,y+36,w-2*bw,64},KU_BODY,KU_INK,value,true);
            ku_icon_button(&s->ui,plus,KU_PLUS,up?flags(s):KU_UNAVAILABLE);
            target_enabled(s,plus,EXT_NUMBER,i*2+1,up);
        }else if(f->type==KS_SWITCH){
            check_enabled(s,r,f->label,f->draft,EXT_SWITCH,i,ready);
        }else if(f->type==KS_TEXT||f->type==KS_SECRET){
            const char *label=f->type==KS_SECRET?(f->input[0]?"********":""):f->input;
            ku_field(&s->ui,r,ready?label:_("Unknown"),ready?flags(s):KU_UNAVAILABLE);
            target_enabled(s,r,EXT_TEXT,i,ready);
        }else if(f->type==KS_STATUS){
            text(s,r,KU_BODY,KU_INK,p->loaded?f->status:_("Unknown"));
        }else if(f->type==KS_ACTION){
            extension_button(s,r,f->label,KU_SECONDARY_BUTTON,EXT_INVOKE,i,ready&&!ks_changed(p));
        }
    }
    int by=s->body_h-144,bw=(w-8)/2;
    extension_button(s,(KuRect){24,by,bw,64},_("Refresh"),KU_SECONDARY_BUTTON,EXT_REFRESH,0,!busy);
    extension_button(s,(KuRect){32+bw,by,w-bw-8,64},_("Apply"),KU_PRIMARY,EXT_APPLY,0,ready&&ks_changed(p));
    if(pages>1)pagination(s,s->body_h-68,s->app_page,pages);
}
