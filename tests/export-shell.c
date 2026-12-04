/* Fixture uses the production shell layout and all its actual controls. */
#define main kaarne_program_main
#include "../src/shell.c"
#undef main
#include "export-trace.h"
#include "../src/visual.h"
#include <assert.h>
static unsigned fixture_hash(const char *id){
    unsigned h=2166136261u;for(;*id;id++)h=(h^(unsigned char)*id)*16777619u;return h;
}
static void fixture_wait_job(Shell *s){
    for(int i=0;s->job.fd>=0&&i<500;i++){
        struct pollfd p={s->job.fd,POLLIN|POLLHUP,0};poll(&p,1,20);job_read(s);
    }
    assert(s->job.fd<0);
}
static void fixture_icons(Shell *s){
    DIR *dir=opendir("/usr/share/icons/KaarneUI/scalable/actions");assert(dir);
    const char *names[ICON_CACHE];int n=0;struct dirent *entry;
    while((entry=readdir(dir))&&n<ICON_CACHE){
        const char *suffix=strstr(entry->d_name,"-symbolic.svg");if(!suffix||strcmp(suffix,"-symbolic.svg"))continue;
        size_t len=(size_t)(suffix-entry->d_name);char *tag=malloc(len+2);assert(tag);
        tag[0]='@';memcpy(tag+1,entry->d_name,len);tag[len+1]=0;names[n++]=tag;
    }
    closedir(dir);assert(n>0&&ui_icons_start(s,names,n));fixture_wait_job(s);
    for(int i=0;i<n;i++){Icon *icon=icon_get(s,names[i]);assert(icon&&icon->found);free((void *)names[i]);}
}
static void fixture(Shell *s){
    const char *names[]={"Калькулятор","Файлы","Заметки","Читалка","Настройки","Терминал"};
    const char *ids[]={"calc.desktop","files.desktop","notes.desktop","reader.desktop","settings.desktop","terminal.desktop"};
    const char *cats[]={"Utility;","System;","Office;","Office;","Settings;","System;"};
    s->app_count=6;s->apps=calloc(6,sizeof *s->apps);s->index_size=16;s->app_index=calloc(16,sizeof *s->app_index);
    assert(s->apps&&s->app_index&&slots_reserve(s,24)&&pages_reserve(s,2));
    for(int i=0;i<6;i++){
        s->apps[i]=(App){strdup(ids[i]),strdup(names[i]),strdup(cats[i]),strdup("Демонстрационное приложение"),i};
        unsigned n=fixture_hash(ids[i])&15;
        while(s->app_index[n])n=(n+1)&15;
        s->app_index[n]=(uint16_t)(i+1);
        s->slots[i].id=strdup(ids[i]);
    }
    s->slot_count=6;s->catalog_epoch=1;
    s->battery=82;s->battery_state=(Battery){82,BAT_CHARGING};s->light=s->light_level=45;s->light_enabled=1;s->light_can_set=s->light_can_toggle=true;s->wifi=s->wifi_enabled=1;
    strcpy(memory_text,"128 / 256 MiB");strcpy(storage_text,"1.8 / 6.8 GiB");memory_percent=50;disk_percent=26;
    custom_platform=1;
    setenv("KAARNE_REFRESH_COMMAND","/bin/true",1);
    setenv("KAARNE_LOCK_COMMAND","/usr/bin/kaarne-lock",1);
}
static void render(Shell *s,const char *name,int view,int quick){
    s->view=view;s->visible=1;s->quick=quick;s->app_page=0;s->damage=(KuRect){0};s->dirty=1;
    filtered_epoch=UINT64_MAX;
    if(quick_backdrop){XDestroyWindow(s->d,quick_backdrop);quick_backdrop=None;}
    XUnmapWindow(s->d,overlay);
    trace_begin(s->d,s->root,root_w,root_h,name);
    body(s);panels(s);
    if(quick){assert(quick_background(s));XMapRaised(s->d,overlay);quick_draw(s);}
    if(s->confirm||*s->message)modal_open(s);
    XSync(s->d,False);trace_end();
    if(modal)modal_close(s);
    if(quick_backdrop){XDestroyWindow(s->d,quick_backdrop);quick_backdrop=None;}
    if(quick)XUnmapWindow(s->d,overlay);
}
static void client_list(Shell *s,int count){
    static Window w[2];
    if(!w[0])for(int i=0;i<2;i++){
        w[i]=XCreateSimpleWindow(s->d,s->root,0,0,240,180,0,0,0);
        XStoreName(s->d,w[i],i?"Терминал":"Документ — Читалка");
        XClassHint h={(char *)"demo",(char *)(i?"Terminal":"Reader")};XSetClassHint(s->d,w[i],&h);
    }
    XChangeProperty(s->d,s->root,s->clients,XA_WINDOW,32,PropModeReplace,(unsigned char *)w,count);
    last_active=count?w[0]:None;
}
static void audit_targets(Shell *s,const char *name,Target *targets,int count,int w,int h){
    for(int i=0;i<count;i++){
        KuRect a=targets[i].rect;
        if(a.x<0||a.y<0||a.w<=0||a.h<=0||a.x+a.w>w||a.y+a.h>h){
            fprintf(stderr,"UX audit %s: view=%d action=%d arg=%d target %d,%d %dx%d outside %dx%d\n",name,s->view,targets[i].action,targets[i].arg,a.x,a.y,a.w,a.h,w,h);abort();
        }
        for(int j=0;j<i;j++){
            KuRect b=targets[j].rect,q=ku_intersect(a,b);
            if(q.w&&q.h){
                fprintf(stderr,"UX audit %s: view=%d actions %d/%d overlap %dx%d\n",name,s->view,targets[i].action,targets[j].action,q.w,q.h);abort();
            }
        }
    }
}
static void audit_home_grid(Shell *s){
    int ow=s->w,oh=s->h,ob=s->body_h,oc=s->columns,orr=s->rows,om=s->widget_mask,op=s->page;
    const int sizes[][2]={{3,4},{4,5},{5,6},{4,3}};
    for(int compact=0;compact<2;compact++){
        s->w=compact?max(500,root_w-192):root_w;s->h=s->body_h=compact?root_h-256:root_h-136;
        for(int grid=0;grid<4;grid++){
            s->columns=sizes[grid][0];s->rows=sizes[grid][1];
            for(int mask=0;mask<64;mask++){
                s->widget_mask=mask;s->page=0;
                HomeGrid g=home_grid(s);int count=0,apps=0;
                for(int cell=0;cell<g.cells;cell++){
                    if(g.owner[cell]==-1)apps++;
                    if(g.owner[cell]>=0){assert(cell%g.columns+1<g.columns&&g.owner[cell+1]==-2);count++;}
                }
                assert(count==g.widgets&&apps==g.apps&&g.apps==g.cells-2*g.widgets&&g.apps>=1);
                if(!mask)assert(g.apps==g.cells);
                s->view=HOME;body(s);audit_targets(s,"home grid",s->targets,s->target_count,s->w,s->body_h);
                for(int i=0;i<s->target_count;i++)assert(!(s->targets[i].action==GO&&(s->targets[i].arg==EDIT||s->targets[i].arg==SETTINGS)));
                s->view=EDIT;body(s);audit_targets(s,"edit grid",s->targets,s->target_count,s->w,s->body_h);
            }
        }
    }
    s->w=ow;s->h=oh;s->body_h=ob;s->columns=oc;s->rows=orr;s->widget_mask=om;s->page=op;
    fprintf(stderr,"UX audit: all 64 widget masks, four grids, compact and normal desktop/edit bounds OK\n");
}
/* Run against the compiled catalog, not a second hardcoded menu model.
 * A distribution can run the same fixture with its adapted page declarations. */
static void audit_compiled_pages(Shell *s){
    int ow=s->w,oh=s->h,ob=s->body_h,of=s->font_percent,ov=s->view;
    KsCatalog *old=s->extensions,*c=ks_builtin(true);assert(c);s->extensions=c;
    for(int compact=0;compact<2;compact++){
        s->w=compact?max(500,root_w-192):root_w;
        s->h=s->body_h=compact?root_h-256:root_h-136;
        s->font_percent=compact?120:100;ku_font_scale(&s->ui,s->font_percent);
        for(int n=0;n<c->count;n++){
            KsPage *p=c->pages[n];c->current=n;
            for(int variant=0;variant<2;variant++){
                char state[32768];size_t used=0;
                for(int i=0;i<p->count;i++){
                    KsField *f=&p->fields[i];char number[32];const char *value="Example";
                    if(f->type==KS_ACTION||f->type==KS_SECRET)continue;
                    if(f->type==KS_CHOICE){
                        if(f->dynamic){
                            int len=snprintf(state+used,sizeof state-used,"option\t%s\ttest\tExample\n",f->id);
                            assert(len>0&&(size_t)len<sizeof state-used);used+=(size_t)len;value="test";
                        }else{
                            assert(f->option_count>0);
                            value=f->options[variant?f->option_count-1:0].id;
                        }
                    }else if(f->type==KS_NUMBER||f->type==KS_SLIDER){
                        snprintf(number,sizeof number,"%d",f->declared_min);value=number;
                    }else if(f->type==KS_SWITCH)value=variant?"1":"0";
                    int len=snprintf(state+used,sizeof state-used,"value\t%s\t%s\n",f->id,value);
                    assert(len>0&&(size_t)len<sizeof state-used);used+=(size_t)len;
                }
                assert(ks_state(p,state,used));
                s->view=EXT_SETTINGS_VIEW;s->app_page=0;body(s);
                int last=body_page_max;
                for(int page=0;page<=last;page++){
                    s->app_page=page;body(s);
                    audit_targets(s,p->id,s->targets,s->target_count,s->w,s->body_h);
                }
                ks_unload(p);
            }
        }
    }
    fprintf(stderr,"UX audit: %d actual compiled settings pages, normal and compact work areas, both form states OK\n",c->count);
    ui_wanted_count=0;ks_free(c);s->extensions=old;s->view=ov;
    s->w=ow;s->h=oh;s->body_h=ob;s->font_percent=of;ku_font_scale(&s->ui,of);
}
static void audit_provider(Shell *s){
    int oldw=s->w,oldh=s->h,oldbody=s->body_h;
    s->w=max(500,root_w-192);s->h=s->body_h=root_h-256;
    s->font_percent=120;ku_font_scale(&s->ui,120);
    KsCatalog *old=s->extensions;s->extensions=calloc(1,sizeof *s->extensions);assert(s->extensions);
    KsCatalog *c=s->extensions;c->current=c->choice=c->job_page=c->confirm_field=c->edit_field=c->gesture_key=-1;
    KsPage *section=calloc(1,sizeof *section),*form=calloc(1,sizeof *form);assert(section&&form);
    c->pages[c->count++]=section;c->pages[c->count++]=form;
    *section=(KsPage){.id=strdup("test.device"),.label=strdup("Устройство"),.slot=strdup("-"),.parent=strdup("display"),
        .icon=strdup("video-display"),.confirm=strdup(""),.icon_tag="@video-display",.section=true};
    *form=(KsPage){.id=strdup("test.panel"),.label=strdup("Панель"),.slot=strdup("-"),.parent=strdup("test.device"),
        .icon=strdup("battery"),.confirm=strdup(""),.icon_tag="@battery",.count=5,.fields=calloc(5,sizeof(KsField))};
    assert(form->fields);
    KsField *fields=form->fields;
    fields[0]=(KsField){.id=strdup("mode"),.label=strdup("Режим"),.type=KS_CHOICE,.option_count=2,.options=calloc(2,sizeof(KsOption))};
    assert(fields[0].options);fields[0].options[0]=(KsOption){.id=strdup("one"),.label=strdup("Один")};
    fields[0].options[1]=(KsOption){.id=strdup("two"),.label=strdup("Два")};
    fields[1]=(KsField){.id=strdup("level"),.label=strdup("Уровень"),.type=KS_NUMBER,.min=0,.max=100,.step=1,.declared_min=0,.declared_max=100,.declared_step=1};
    fields[2]=(KsField){.id=strdup("switch"),.label=strdup("Включить"),.type=KS_SWITCH};
    fields[3]=(KsField){.id=strdup("status"),.label=strdup("Состояние"),.type=KS_STATUS};
    fields[4]=(KsField){.id=strdup("name"),.label=strdup("Имя"),.type=KS_TEXT};
    assert(s->extensions);
    int group=ks_find(s->extensions,"test.device"),page=ks_find(s->extensions,"test.panel");assert(group>=0&&page>=0);
    assert(!strcmp(s->extensions->pages[group]->icon_tag,"@video-display"));
    assert(!strcmp(s->extensions->pages[page]->icon_tag,"@battery"));
    s->view=DISPLAY_SETTINGS;s->app_page=0;s->quick=0;body(s);
    bool found=false;for(int i=0;i<s->target_count;i++)if(s->targets[i].action==EXT_OPEN&&s->targets[i].arg==group)found=true;
    for(int n=1;!found&&n<=body_page_max;n++){s->app_page=n;body(s);audit_targets(s,"provider parent",s->targets,s->target_count,s->w,s->body_h);for(int i=0;i<s->target_count;i++)if(s->targets[i].action==EXT_OPEN&&s->targets[i].arg==group)found=true;}
    assert(found);
    s->view=EXT_SETTINGS_VIEW;s->extensions->current=group;s->app_page=0;body(s);
    audit_targets(s,"provider submenu",s->targets,s->target_count,s->w,s->body_h);
    assert(s->target_count==2&&s->targets[1].action==EXT_OPEN&&s->targets[1].arg==page);
    s->extensions->current=page;KsPage *p=s->extensions->pages[page];
    const char *state="value\tmode\tone\nvalue\tlevel\t40\nvalue\tswitch\t1\nvalue\tstatus\tReady\nvalue\tname\tTest\n";assert(ks_state(p,state,strlen(state)));
    for(int theme=0;theme<3;theme++){
        s->theme=theme;apply_theme(s);s->app_page=0;body(s);
        audit_targets(s,"provider form",s->targets,s->target_count,s->w,s->body_h);
        int pages=body_page_max;
        for(int i=1;i<=pages;i++){s->app_page=i;body(s);audit_targets(s,"provider form page",s->targets,s->target_count,s->w,s->body_h);}
        s->extensions->choice=0;s->app_page=0;body(s);audit_targets(s,"provider selector",s->targets,s->target_count,s->w,s->body_h);
        s->extensions->choice=-1;s->extensions->edit_field=4;assert(ku_edit_init(&s->form_edit,p->fields[4].input,KS_VALUE));body(s);
        audit_targets(s,"provider text",s->targets,s->target_count,s->w,s->body_h);s->extensions->edit_field=-1;
    }
    /* Autosaving forms expose choices as direct touch targets, not a second
       page, and reserve no Apply button. Check every resulting page. */
    p->autosave=true;s->app_page=0;body(s);
    bool direct=false;int autosave_pages=body_page_max;
    for(int n=0;n<=autosave_pages;n++){
        s->app_page=n;body(s);audit_targets(s,"autosave provider form",s->targets,s->target_count,s->w,s->body_h);
        for(int j=0;j<s->target_count;j++){
            assert(s->targets[j].action!=EXT_APPLY);
            if(s->targets[j].action==EXT_DIRECT_OPTION)direct=true;
        }
    }
    assert(direct);p->autosave=false;
    s->view=EXT_SETTINGS_VIEW;s->extensions->current=page;back_to(s,SETTINGS);assert(s->extensions->current==group);
    /* Export the new native settings, not the removed companion window. */
    s->w=oldw;s->h=oldh;s->body_h=oldbody;
    s->font_percent=100;ku_font_scale(&s->ui,100);
    s->theme=0;apply_theme(s);
    s->extensions->current=group;
    render(s,"Настройки — вложенный раздел",EXT_SETTINGS_VIEW,0);
    s->extensions->current=page;
    assert(ks_state(p,state,strlen(state)));
    render(s,"Настройки — нативная форма",EXT_SETTINGS_VIEW,0);
    p->autosave=true;render(s,"Настройки — автоматическое сохранение",EXT_SETTINGS_VIEW,0);p->autosave=false;
    s->extensions->choice=0;
    render(s,"Настройки — выбор значения",EXT_SETTINGS_VIEW,0);
    s->extensions->choice=-1;
    s->extensions->edit_field=4;
    assert(ku_edit_init(&s->form_edit,p->fields[4].input,KS_VALUE));
    render(s,"Настройки — текстовое поле",EXT_SETTINGS_VIEW,0);
    s->extensions->edit_field=-1;
    s->theme=1;apply_theme(s);
    render(s,"Настройки — тёмная тема",EXT_SETTINGS_VIEW,0);
    s->theme=2;apply_theme(s);
    render(s,"Настройки — монохромная тема",EXT_SETTINGS_VIEW,0);
    ui_wanted_count=0;ks_free(s->extensions);s->extensions=old;
    s->theme=0;apply_theme(s);
    fprintf(stderr,"UX audit: provider icon tags, nested sections, native controls, portrait/landscape bounds and back navigation OK\n");
}
static void audit_compact(Shell *s){
    int oldw=s->w,oldh=s->h,oldbody=s->body_h;
    /* A conservative combined work area: two 96px side reservations and
       256px horizontal reservation. Real three-dock configurations
       cannot consume more than this in either dimension. */
    s->w=max(500,root_w-192);s->h=s->body_h=root_h-256;
    s->font_percent=120;ku_font_scale(&s->ui,120);
    s->wifi=s->wifi_enabled=1;s->light=s->light_level=45;s->light_enabled=1;
    s->light_can_set=s->light_can_toggle=true;s->tether_state=1;
    setenv("KAARNE_NETWORK_COMMAND","/bin/true",1);setenv("KAARNE_TETHER_COMMAND","/bin/true",1);
    setenv("KAARNE_IDLE_LIGHT_CONTROL","1",1);setenv("KAARNE_IDLE_POWEROFF_CONTROL","1",1);
    s->idle_counter=1;
    setenv("KAARNE_SYSTEM_SETTINGS_CONTROL","1",1);setenv("KAARNE_BATTERY_POLICY_CONTROL","1",1);setenv("KAARNE_SYSTEM_LOCALE_CONTROL","1",1);
    const int views[]={SETTINGS,DESKTOP,PAGES,CATEGORIES,HIDDEN,APPEARANCE,PANELS,NAV_SETTINGS,TABS_SETTINGS,STATUS_LABEL_SETTINGS,INPUT,WIDGETS,WIDGET_SETTINGS,STATUS,PROPERTIES,FOLDER,FOLDER_CHOOSE,FOLDER_PICK,SHORTCUT,RENAME,POWER,POWER_SETTINGS,POWERSAVE,IDLE_DIM_SETTINGS,IDLE_BLANK_SETTINGS,IDLE_SLEEP_SETTINGS,IDLE_OFF_SETTINGS,DISPLAY_SETTINGS,NETWORK_SETTINGS,USB_SETTINGS,LOCK_VIEW,WINDOWS,APPS};
    for(int k=0;k<(int)(sizeof views/sizeof views[0]);k++){
        s->view=views[k];s->quick=0;s->app_page=0;s->damage=(KuRect){0};s->dirty=1;
        body(s);audit_targets(s,"compact",s->targets,s->target_count,s->w,s->body_h);
        int pages=body_page_max;
        for(int i=1;i<=pages&&i<16;i++){s->app_page=i;body(s);audit_targets(s,"compact page",s->targets,s->target_count,s->w,s->body_h);}
    }
    s->view=POWER_SETTINGS;s->idle_counter=0;s->app_page=0;body(s);
    s->idle_counter=1;
    s->view=DESKTOP;dropdown=1;body(s);audit_targets(s,"grid choices",s->targets,s->target_count,s->w,s->body_h);dropdown=0;
    const int panel_views[]={TABS_SETTINGS,STATUS_LABEL_SETTINGS,NAV_SETTINGS};
    for(int i=0;i<3;i++){
        s->view=panel_views[i];s->app_page=0;dropdown=1;body(s);
        audit_targets(s,"panel edge selector",s->targets,s->target_count,s->w,s->body_h);dropdown=0;
    }
    assert(range_current(s,TAB_SIZE)==s->tabs_height-24);
    assert(range_maximum(TAB_HOLD)==4700&&range_maximum(STATUS_SIZE)==72);
    assert(range_maximum(TAB_SIZE)==120&&range_maximum(NAV_SIZE)==88);
    s->view=SHORTCUT;select_field(s,1);body(s);audit_targets(s,"shortcut keyboard",s->targets,s->target_count,s->w,s->body_h);keyboard=0;
    int old_status=s->status_position,old_panel=s->panel_visible,old_tabs=s->tabs_visible;
    s->panel_visible=0;s->tabs_visible=1;s->quick=1;
    for(int edge=0;edge<4;edge++){
        s->status_position=edge;geometry(s);quick_page=0;
        QuickItem items[12];int count=quick_items(s,items),seen=0;
        QuickLayout q=quick_layout(s,count);
        assert(q.x>=0&&q.y>=0&&q.x+q.w<=root_w&&q.y+q.h<=root_h);
        for(int page=0;page<q.pages;page++){
            quick_page=page;quick_draw(s);
            XWindowAttributes bounds;
            assert(XGetWindowAttributes(s->d,overlay,&bounds));
            audit_targets(s,"quick on every edge",overlay_targets,noverlay,bounds.width,bounds.height);
            for(int i=0;i<noverlay;i++)if(overlay_targets[i].action!=PREV&&overlay_targets[i].action!=NEXT&&
                !(overlay_targets[i].action==LIGHT&&overlay_targets[i].arg==0))seen++;
        }
        assert(seen==count);
    }
    s->quick=0;s->status_position=old_status;s->panel_visible=old_panel;s->tabs_visible=old_tabs;geometry(s);
    s->w=oldw;s->h=oldh;s->body_h=oldbody;
    s->font_percent=100;ku_font_scale(&s->ui,100);s->idle_counter=0;
    fprintf(stderr,"UX audit: %dx%d compact work area, 120%% text, targets in bounds and disjoint\n",max(500,root_w-192),root_h-256);
}
static void audit_navigation(Shell *s){
    /* Drive the production transition dispatcher, not a separate model. */
    history_count=0;s->view=HOME;s->confirm=0;s->message[0]=0;
    go(s,SETTINGS);go(s,DESKTOP);go(s,PAGES);
    assert(history_count==3&&s->view==PAGES);
    selected_page=1;go(s,RENAME);action(s,FORM_CANCEL,0,(KuRect){0},0);
    assert(s->view==PAGES&&selected_page==1&&history_count==3);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==DESKTOP&&history_count==2);
    go(s,EDIT);action(s,EDIT_CANCEL,0,(KuRect){0},0);
    assert(s->view==DESKTOP&&!editing&&history_count==2);
    go(s,SHORTCUT);action(s,FORM_CANCEL,0,(KuRect){0},0);
    assert(s->view==DESKTOP&&history_count==2);
    action(s,GRID,-1,(KuRect){0},0);assert(dropdown);
    action(s,BACK,0,(KuRect){0},0);assert(!dropdown&&s->view==DESKTOP);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==SETTINGS&&history_count==1);
    go(s,CATEGORIES);action(s,CATEGORY,3,(KuRect){0},0);
    assert(s->view==APPS&&s->category==3&&history_count==3);
    action(s,APP_MENU,0,(KuRect){0},0);assert(s->view==PROPERTIES);
    go(s,SHORTCUT);action(s,FORM_CANCEL,0,(KuRect){0},0);
    assert(s->view==PROPERTIES&&history_count==4);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==APPS&&s->category==3&&history_count==3);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==CATEGORIES&&history_count==2);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==SETTINGS&&history_count==1);
    open_catalog(s);assert(s->view==APPS&&!s->category&&!history_count);
    strcpy(s->query,"reader");ku_edit_init(&s->edit,s->query,sizeof s->query);
    s->app_page=1;go(s,CATEGORIES);action(s,CATEGORY,2,(KuRect){0},0);
    assert(!*s->query&&s->category==2);
    action(s,BACK,0,(KuRect){0},0);action(s,BACK,0,(KuRect){0},0);
    assert(s->view==APPS&&!s->category&&!strcmp(s->query,"reader")&&s->app_page==1);
    go(s,FOLDER);go(s,FOLDER_PICK);assert(!*s->query&&!s->category);
    strcpy(s->query,"folder search");action(s,BACK,0,(KuRect){0},0);
    assert(s->view==FOLDER&&!strcmp(s->query,"reader"));
    go(s,HOME);assert(quick_hold(s,GO,POWER));
    assert(s->view==POWER_SETTINGS&&history_count==2);
    action(s,BACK,0,(KuRect){0},0);assert(s->view==SETTINGS);
    fprintf(stderr,"UX audit: back stack, form cancellation, grid dismissal, search context and category navigation OK\n");
}
static unsigned long sample_pixel(Display *d,Drawable w,int x,int y){
    XImage *im=XGetImage(d,w,x,y,1,1,AllPlanes,ZPixmap);assert(im);
    unsigned long pixel=XGetPixel(im,0,0);XDestroyImage(im);return pixel;
}
static void audit_transients(Shell *s){
    /* Real X11 icon data, including alpha and a rejected malformed record. */
    s->theme=0;apply_theme(s);
    Window probe=XCreateSimpleWindow(s->d,s->root,0,0,64,64,0,0,0);
    unsigned long pixels[]={2,2,0xff000000ul,0xfffffffful,0x00000000ul,0xff000000ul};
    XChangeProperty(s->d,probe,window_icon_atom,XA_CARDINAL,32,PropModeReplace,(unsigned char *)pixels,6);
    Pixmap scratch=XCreatePixmap(s->d,s->root,32,32,(unsigned)DefaultDepth(s->d,DefaultScreen(s->d)));
    ku_target(&s->ui,scratch);ku_clear(&s->ui,(KuRect){0,0,32,32});
    assert(live_window_icon(s,probe,(KuRect){0,0,32,32},KU_PAPER));
    assert(sample_pixel(s->d,scratch,4,4)==gray[0]);
    assert(sample_pixel(s->d,scratch,24,4)==gray[15]);
    assert(sample_pixel(s->d,scratch,4,24)==gray[15]);
    pixels[0]=0xfffffffful;
    XChangeProperty(s->d,probe,window_icon_atom,XA_CARDINAL,32,PropModeReplace,(unsigned char *)pixels,6);
    assert(!live_window_icon(s,probe,(KuRect){0,0,32,32},KU_PAPER));
    ku_target(&s->ui,s->win);XFreePixmap(s->d,scratch);XDestroyWindow(s->d,probe);
    /* The blurred surface must intercept BOTH button edges. A real
       underlying window, not a mock hit target, receives no pointer event. */
    s->view=HOME;s->status_position=1;s->status_visible=1;s->quick=0;
    s->confirm=0;s->message[0]=0;geometry(s);
    int px=root_w/2-32,py=root_h-160;
    probe=create_window(s,1,64,64);
    XMoveWindow(s->d,probe,px,py);XSetWindowBackground(s->d,probe,gray[0]);
    XMapRaised(s->d,probe);XClearWindow(s->d,probe);XSetInputFocus(s->d,probe,RevertToPointerRoot,CurrentTime);
    XSync(s->d,False);
    assert(sample_pixel(s->d,s->root,px+32,py+32)==gray[0]);
    show_quick(s);assert(s->quick&&quick_backdrop);
    XSync(s->d,False);
    assert(!ku_contains((KuRect){overlay_x,overlay_y,overlay_w,overlay_h},px+32,py+32));
    unsigned long blurred=sample_pixel(s->d,s->root,px+32,py+32);
    assert(blurred!=gray[0]&&blurred!=gray[15]);
    Window backdrop=quick_backdrop;
    XTestFakeMotionEvent(s->d,DefaultScreen(s->d),px+32,py+32,CurrentTime);
    XTestFakeButtonEvent(s->d,1,True,CurrentTime);
    XTestFakeButtonEvent(s->d,1,False,CurrentTime);XSync(s->d,False);
    XEvent e;
    assert(XCheckWindowEvent(s->d,backdrop,ButtonPressMask,&e));click(s,&e.xbutton,1);
    assert(XCheckWindowEvent(s->d,backdrop,ButtonReleaseMask,&e));click(s,&e.xbutton,0);
    XSync(s->d,False);
    assert(!s->quick&&!quick_backdrop);
    assert(!XCheckWindowEvent(s->d,probe,ButtonPressMask|ButtonReleaseMask,&e));
    Window focus;int revert;XGetInputFocus(s->d,&focus,&revert);assert(focus==probe);
    XDestroyWindow(s->d,probe);
    fprintf(stderr,"UX audit: live icon alpha and bounds, real filtered pixels, outside-tap isolation and focus restoration OK\n");
}
int main(int argc,char **argv){
    bool compiled_only=argc==2&&!strcmp(argv[1],"--audit-compiled");
    if(argc!=3&&!compiled_only)return 2;
    setlocale(LC_ALL,"");bindtextdomain("kaarne",LOCALEDIR);bind_textdomain_codeset("kaarne","UTF-8");textdomain("kaarne");
    Shell *s=calloc(1,sizeof *s);assert(s);
    s->job.fd=s->settings_job.fd=s->light_job.fd=s->lifecycle_job.fd=-1;s->watch=-1;s->edit_slot=-1;s->view=HOME;s->running=1;
    config_load(s);fixture(s);ku_edit_init(&s->edit,s->query,sizeof s->query);
    assert(setup(s));XSync(s->d,False);
    fixture_icons(s);
    if(compiled_only){audit_compiled_pages(s);XCloseDisplay(s->d);return 0;}
    trace_open(argv[1],argv[2]);
    render(s,"Рабочий стол",HOME,0);
    s->widget_mask=3;render(s,"Рабочий стол — виджеты в сетке",HOME,0);s->widget_mask=0;
    char bg[4096];snprintf(bg,sizeof bg,"%s/%s-backdrop.pgm",argv[1],argv[2]);assert(kv_capture(bg)==0);
    render(s,"Редактор раскладки",EDIT,0);
    s->edit_slot=1;render(s,"Редактор: выбран ярлык",EDIT,0);s->edit_slot=-1;
    render(s,"Каталог — сетка",APPS,0);s->list=1;render(s,"Каталог — список",APPS,0);s->list=0;
    strcpy(s->query,"Чит");ku_edit_init(&s->edit,s->query,sizeof s->query);render(s,"Поиск — результат",APPS,0);
    keyboard=1;render(s,"Поиск — активное поле",APPS,0);keyboard=0;
    strcpy(s->query,"несуществующее");ku_edit_init(&s->edit,s->query,sizeof s->query);render(s,"Поиск — пустой результат",APPS,0);
    s->query[0]=0;ku_edit_init(&s->edit,s->query,sizeof s->query);
    client_list(s,0);render(s,"Открытые окна — пусто",WINDOWS,0);
    client_list(s,2);render(s,"Открытые окна",WINDOWS,0);
    render(s,"Настройки",SETTINGS,0);
    render(s,"Параметры рабочего стола",DESKTOP,0);
    dropdown=1;render(s,"Выбор сетки",DESKTOP,0);dropdown=0;
    s->slot_count=24;s->page_names[0]=strdup("Главная");s->page_names[1]=strdup("Чтение");
    render(s,"Страницы рабочего стола",PAGES,0);
    s->confirm=3;render(s,"Удаление страницы — подтверждение",PAGES,0);s->confirm=0;
    render(s,"Категории приложений",CATEGORIES,0);
    render(s,"Скрытые приложения — пусто",HIDDEN,0);s->slots[0].state=2;slots_index(s);render(s,"Скрытые приложения",HIDDEN,0);
    s->slots[0].state=0;slots_index(s);
    render(s,"Оформление",APPEARANCE,0);
    render(s,"Панели",PANELS,0);
    render(s,"Ввод и язык",INPUT,0);
    render(s,"Виджеты",WIDGETS,0);
    const char *widget_names[]={"Память","Хранилище","Батарея","Часы","Подсветка","Окна"};
    for(widget_index=0;widget_index<6;widget_index++){
        char name[128];snprintf(name,sizeof name,"Виджет — %s",widget_names[widget_index]);render(s,name,WIDGET_SETTINGS,0);
    }
    render(s,"Системное состояние",STATUS,0);
    s->extensions=ks_builtin(true);assert(s->extensions);
    s->extensions->current=ks_find(s->extensions,"kaarne.about");assert(s->extensions->current>=0);
    KsPage *about=s->extensions->pages[s->extensions->current];
    const char *about_state="value\tversion\t0.2.1\nvalue\tos\tDebian GNU/Linux\nvalue\tkernel\tLinux\nvalue\tsession\tX11\n";
    assert(ks_state(about,about_state,strlen(about_state)));
    assert(banner_start(s));fixture_wait_job(s);assert(s->banner&&!s->banner_failed);
    render(s,"О системе",EXT_SETTINGS_VIEW,0);
    free(s->banner);s->banner=NULL;ks_free(s->extensions);s->extensions=NULL;
    strcpy(menu_id,s->apps[3].id);render(s,"Действия приложения",PROPERTIES,0);
    s->folder_names[0]=strdup("Чтение");current_folder=1;
    s->slots[3].state=3;s->slots[3].folder=1;s->slots[6]=(Slot){.state=4,.folder=1};slots_index(s);
    render(s,"Рабочий стол — папка",HOME,0);
    render(s,"Папка",FOLDER,0);s->confirm=4;render(s,"Роспуск папки — подтверждение",FOLDER,0);s->confirm=0;
    s->slots[3].state=0;s->slots[3].folder=0;slots_index(s);render(s,"Папка — пусто",FOLDER,0);
    render(s,"Выбор папки",FOLDER_CHOOSE,0);render(s,"Добавление приложения в папку",FOLDER_PICK,0);
    s->form_ready=0;render(s,"Свойства ярлыка — загрузка",SHORTCUT,0);
    s->form_ready=1;strcpy(s->form_name,"Читалка");strcpy(s->form_exec,"reader %f");strcpy(s->form_path,"/home/user");strcpy(s->form_icon,"reader");
    render(s,"Свойства ярлыка",SHORTCUT,0);
    select_field(s,1);render(s,"Свойства ярлыка — активное поле",SHORTCUT,0);keyboard=0;
    render(s,"Переименование",RENAME,0);
    render(s,"Питание",POWER,0);
    setenv("KAARNE_IDLE_LIGHT_CONTROL","1",1);setenv("KAARNE_IDLE_POWEROFF_CONTROL","1",1);
    s->idle_counter=1; /* layout only, no alarms or platform operations */
    render(s,"Питание и аккумулятор",POWER_SETTINGS,0);render(s,"Энергосбережение",POWERSAVE,0);
    render(s,"Гашение экрана",IDLE_BLANK_SETTINGS,0);
    render(s,"Время до сна",IDLE_SLEEP_SETTINGS,0);
    render(s,"Автовыключение",IDLE_OFF_SETTINGS,0);
    s->idle_counter=0;render(s,"Питание",POWER,0);
    s->confirm=1;render(s,"Перезапуск — подтверждение",POWER,0);
    s->confirm=2;render(s,"Выключение — подтверждение",POWER,0);
    s->confirm=5;render(s,"Выход — подтверждение",POWER,0);s->confirm=0;
    strcpy(s->message,"Не удалось сохранить настройки");render(s,"Сообщение об ошибке",SETTINGS,0);s->message[0]=0;
    render(s,"Быстрые настройки",HOME,1);
    s->wifi=s->wifi_enabled=s->light=s->light_level=s->light_enabled=-1;unsetenv("KAARNE_REFRESH_COMMAND");render(s,"Быстрые настройки — без аппаратных функций",HOME,1);
    s->theme=1;apply_theme(s);render(s,"Тёмная тема",HOME,0);s->theme=2;apply_theme(s);render(s,"Монохромная тема",HOME,0);
    audit_home_grid(s);audit_compact(s);audit_compiled_pages(s);audit_provider(s);audit_navigation(s);audit_transients(s);
    XCloseDisplay(s->d);return 0;
}
