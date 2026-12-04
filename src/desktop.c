/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <gio/gdesktopappinfo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <sys/stat.h>

#define ICON_SIZE 48
#ifndef KAARNE_UI_ICON_DIR
#define KAARNE_UI_ICON_DIR "/usr/share/icons/KaarneUI/scalable/actions"
#endif
#define MAX_APPS 4096
/* Keep desktop entry parsing and image codecs outside the resident shell. */
static void field(const char *s){
    for(size_t i=0;s&&s[i]&&i<4096;i++){
        unsigned char c=(unsigned char)s[i];
        if(c=='\t'||c=='\n'||c=='\r')c=' ';
        putchar(c);
    }
}
static int catalog(void){
    GList *all=g_app_info_get_all(); unsigned count=0;
    for(GList *l=all;l&&count<MAX_APPS;l=l->next){
        GAppInfo *a=l->data;
        if(!G_IS_DESKTOP_APP_INFO(a)||!g_app_info_should_show(a)||!g_app_info_get_id(a))continue;
        const char *id=g_app_info_get_id(a);
        if(strpbrk(id,"\t\r\n"))continue;
        GDesktopAppInfo *d=G_DESKTOP_APP_INFO(a);
        if(g_desktop_app_info_get_is_hidden(d))continue;
        char *tryexec=g_desktop_app_info_get_string(d,"TryExec");
        if(tryexec&&*tryexec){
            char *found=g_find_program_in_path(tryexec);g_free(tryexec);
            if(!found)continue;
            g_free(found);
        }else g_free(tryexec);
        field(id);putchar('\t');field(g_app_info_get_display_name(a));putchar('\t');
        field(g_desktop_app_info_get_categories(d));putchar('\t');
        field(g_app_info_get_description(a));putchar(' ');
        const char *const *kw=g_desktop_app_info_get_keywords(d);
        for(;kw&&*kw;kw++){field(*kw);putchar(' ');}
        putchar('\n');count++;
    }
    g_list_free_full(all,g_object_unref);return ferror(stdout)?1:0;
}
static int launch(const char *id){
    GDesktopAppInfo *a=g_desktop_app_info_new(id);
    if(!a){fprintf(stderr,"Desktop entry unavailable: %s\n",id);return 1;}
    GError *error=NULL;
    /* Applications must not inherit the catalog protocol pipe. */
    int devnull=open("/dev/null",O_WRONLY);
    if(devnull<0||dup2(devnull,STDOUT_FILENO)<0){if(devnull>=0)close(devnull);g_object_unref(a);return 1;}
    if(devnull!=STDOUT_FILENO)close(devnull);
    GAppLaunchContext *ctx=g_app_launch_context_new();
    gboolean ok=g_app_info_launch(G_APP_INFO(a),NULL,ctx,&error);
    if(error){fprintf(stderr,"%s\n",error->message);g_error_free(error);}
    g_object_unref(ctx);g_object_unref(a);return ok?0:1;
}
static GPtrArray *roots;
static void add_root(const char *base,const char *suffix){
    char *s=g_build_filename(base,suffix,NULL);
    if(!g_ptr_array_find_with_equal_func(roots,s,g_str_equal,NULL))g_ptr_array_add(roots,s);
    else g_free(s);
}
static void init_roots(void){
    roots=g_ptr_array_new_with_free_func(g_free);
    add_root(g_get_user_data_dir(),"icons");add_root(g_get_home_dir(),".icons");
    const char *const *dirs=g_get_system_data_dirs();
    for(;*dirs;dirs++)add_root(*dirs,"icons");
}
static char *candidate(const char *base,const char *name){
    static const char *exts[]={".png",".svg",".xpm",""};
    if(strchr(name,'/'))return NULL;
    for(unsigned i=0;i<G_N_ELEMENTS(exts);i++){
        char *n=g_strconcat(name,exts[i],NULL);
        char *p=g_build_filename(base,n,NULL);g_free(n);
        if(g_file_test(p,G_FILE_TEST_IS_REGULAR))return p;
        g_free(p);
    }
    return NULL;
}
/* Theme lookup: directory size ranges, ordered roots, inheritance, hicolor. */
static char *theme_icon(const char *theme,const char *name,GHashTable *visited,unsigned depth){
    if(depth>16||!theme||!*theme||strchr(theme,'/')||g_hash_table_contains(visited,theme))return NULL;
    g_hash_table_add(visited,g_strdup(theme));
    char *best=NULL;int best_distance=G_MAXINT;
    GKeyFile *index=g_key_file_new();
    for(guint r=0;r<roots->len;r++){
        char *p=g_build_filename(g_ptr_array_index(roots,r),theme,"index.theme",NULL);
        gboolean ok=g_key_file_load_from_file(index,p,G_KEY_FILE_NONE,NULL);
        g_free(p);if(ok)break;
    }
    gsize nd=0,ns=0;
    char **dirs=g_key_file_get_string_list(index,"Icon Theme","Directories",&nd,NULL);
    /* The icon-theme spec uses comma-separated lists. */
    if(!dirs||nd==1){
        g_strfreev(dirs);
        char *raw=g_key_file_get_string(index,"Icon Theme","Directories",NULL);
        dirs=raw?g_strsplit(raw,",",-1):NULL;g_free(raw);
        nd=dirs?g_strv_length(dirs):0;
    }
    char *scaled=g_key_file_get_string(index,"Icon Theme","ScaledDirectories",NULL);
    char **sd=scaled?g_strsplit(scaled,",",-1):NULL;g_free(scaled);
    ns=sd?g_strv_length(sd):0;
    for(gsize i=0;i<nd+ns;i++){
        const char *dir=g_strstrip(i<nd?dirs[i]:sd[i-nd]);
        if(!*dir||dir[0]=='/'||strstr(dir,".."))continue;
        int size=g_key_file_get_integer(index,dir,"Size",NULL);
        int scale=g_key_file_get_integer(index,dir,"Scale",NULL);if(scale<1)scale=1;
        if(size<1||size>4096||scale>16)continue;
        int lo=size*scale,hi=lo;
        char *type=g_key_file_get_string(index,dir,"Type",NULL);
        if(type&&!strcmp(type,"Scalable")){
            int a=g_key_file_get_integer(index,dir,"MinSize",NULL),b=g_key_file_get_integer(index,dir,"MaxSize",NULL);
            if(a>0&&b>=a&&b<=4096){lo=a*scale;hi=b*scale;}
        }else if(!type||!strcmp(type,"Threshold")){
            int threshold=g_key_file_has_key(index,dir,"Threshold",NULL)?g_key_file_get_integer(index,dir,"Threshold",NULL):2;
            if(threshold>=0&&threshold<=4096){lo-=threshold*scale;hi+=threshold*scale;}
        }
        g_free(type);
        int distance=ICON_SIZE<lo?lo-ICON_SIZE:ICON_SIZE>hi?ICON_SIZE-hi:0;
        if(distance>=best_distance)continue;
        for(guint r=0;r<roots->len;r++){
            char *base=g_build_filename(g_ptr_array_index(roots,r),theme,dir,NULL);
            char *p=candidate(base,name);g_free(base);
            if(p){g_free(best);best=p;best_distance=distance;break;}
        }
    }
    g_strfreev(dirs);g_strfreev(sd);
    if(!best){
        char *raw=g_key_file_get_string(index,"Icon Theme","Inherits",NULL);
        char **parents=raw?g_strsplit(raw,",",-1):NULL;g_free(raw);
        for(char **p=parents;p&&*p&&!best;p++)best=theme_icon(g_strstrip(*p),name,visited,depth+1);
        g_strfreev(parents);
    }
    g_key_file_unref(index);return best;
}
static char *find_icon(const char *name,const char *theme){
    if(g_path_is_absolute(name))return g_file_test(name,G_FILE_TEST_IS_REGULAR)?g_strdup(name):NULL;
    GHashTable *visited=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);
    char *p=theme_icon(theme,name,visited,0);
    if(!p)p=theme_icon("hicolor",name,visited,0);
    g_hash_table_destroy(visited);
    for(guint r=0;!p&&r<roots->len;r++)p=candidate(g_ptr_array_index(roots,r),name);
    const char *const *dirs=g_get_system_data_dirs();
    for(;!p&&*dirs;dirs++){
        char *base=g_build_filename(*dirs,"pixmaps",NULL);p=candidate(base,name);g_free(base);
    }
    return p;
}
typedef struct { gboolean valid; int width,height; } IconDecode;
static void prepared(GdkPixbufLoader *loader,int w,int h,gpointer data){
    IconDecode *state=data;
    if(w<=0||h<=0||(int64_t)w*h>16000000){
        state->valid=FALSE;gdk_pixbuf_loader_set_size(loader,1,1);return;
    }
    int width=state->width,height=state->height;
    if((int64_t)w*height>(int64_t)h*width)height=MAX(1,(int)((int64_t)h*width/w));
    else width=MAX(1,(int)((int64_t)w*height/h));
    gdk_pixbuf_loader_set_size(loader,width,height);
}
static GdkPixbuf *decode_scaled(const char *path,int width,int height){
    GStatBuf st;
    if(g_stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>8*1024*1024)return NULL;
    const char *ext=strrchr(path,'.'),*type=NULL;
    if(ext){
        if(!g_ascii_strcasecmp(ext,".png"))type="png";
        else if(!g_ascii_strcasecmp(ext,".xpm"))type="xpm";
        else if(!g_ascii_strcasecmp(ext,".svg")||!g_ascii_strcasecmp(ext,".svgz"))type="svg";
        else if(!g_ascii_strcasecmp(ext,".jpg")||!g_ascii_strcasecmp(ext,".jpeg"))type="jpeg";
    }
    GError *error=NULL;
    GdkPixbufLoader *loader=type?gdk_pixbuf_loader_new_with_type(type,&error):gdk_pixbuf_loader_new();
    GdkPixbuf *result=NULL;
    if(!loader)goto done;
    IconDecode state={.valid=TRUE,.width=width,.height=height};
    g_signal_connect(loader,"size-prepared",G_CALLBACK(prepared),&state);
    FILE *f=g_fopen(path,"rb");gboolean ok=f!=NULL;
    if(f){
        unsigned char buffer[8192];size_t n,total=0;
        while((n=fread(buffer,1,sizeof buffer,f))>0){
            total+=n;
            if(total>8*1024*1024||!gdk_pixbuf_loader_write(loader,buffer,n,&error)||!state.valid){ok=FALSE;break;}
        }
        if(ferror(f))ok=FALSE;
        fclose(f);
    }
    if(!gdk_pixbuf_loader_close(loader,error?NULL:&error))ok=FALSE;
    if(ok&&state.valid){
        GdkPixbuf *p=gdk_pixbuf_loader_get_pixbuf(loader);
        if(p)result=g_object_ref(p);
    }
    g_object_unref(loader);
done:
    if(error){
        if(getenv("KAARNE_DEBUG_ICONS"))fprintf(stderr,"%s: %s\n",path,error->message);
        g_error_free(error);
    }
    return result;
}
static GdkPixbuf *decode_icon(const char *path){return decode_scaled(path,ICON_SIZE,ICON_SIZE);}
static GdkPixbuf *load_icon(const char *id,const char *theme){
    GDesktopAppInfo *a=g_desktop_app_info_new(id);if(!a)return NULL;
    GIcon *icon=g_app_info_get_icon(G_APP_INFO(a));char *path=NULL;
    if(G_IS_FILE_ICON(icon))path=g_file_get_path(g_file_icon_get_file(G_FILE_ICON(icon)));
    else if(G_IS_THEMED_ICON(icon)){
        const char *const *names=g_themed_icon_get_names(G_THEMED_ICON(icon));
        for(;names&&*names&&!path;names++)path=find_icon(*names,theme);
    }
    g_object_unref(a);
    if(!path)return NULL;
    GdkPixbuf *p=decode_icon(path);
    g_free(path);return p;
}
static char *saved_icon_theme(void){
    char *path=g_build_filename(g_get_user_config_dir(),"kaarne","icon-theme",NULL);
    FILE *f=g_fopen(path,"r");g_free(path);if(!f)return NULL;
    char name[128]={0};
    char *result=NULL;
    if(fgets(name,sizeof name,f)&&(strchr(name,'\n')||feof(f))){
        g_strstrip(name);
        if(*name&&!strchr(name,'/')&&strcmp(name,".")&&strcmp(name,".."))result=g_strdup(name);
    }
    fclose(f);return result;
}
static int icons(int argc,char **argv){
    init_roots();
    const char *theme=getenv("KAARNE_ICON_THEME");char *configured=NULL;
    if(!theme||!*theme){configured=saved_icon_theme();theme=configured;}
    if(!theme||!*theme){
        GKeyFile *settings=g_key_file_new();
        char *path=g_build_filename(g_get_user_config_dir(),"gtk-3.0","settings.ini",NULL);
        if(g_key_file_load_from_file(settings,path,G_KEY_FILE_NONE,NULL))configured=g_key_file_get_string(settings,"Settings","gtk-icon-theme-name",NULL);
        g_free(path);g_key_file_unref(settings);theme=configured&&*configured?configured:"hicolor";
    }
    for(int i=0;i<argc&&i<64;i++){
        unsigned char pixels[ICON_SIZE*ICON_SIZE];
        memset(pixels,15,sizeof pixels);
        GdkPixbuf *p=NULL;gboolean named=argv[i][0]=='@';
        if(named){
            /* UI names are semantic, not desktop IDs. Prefer symbolic assets. */
            const char *name=argv[i]+1;
            if(*name&&!strchr(name,'/')){
                char *symbolic=g_strconcat(name,"-symbolic",NULL);
                /* Built-in UI assets define the shell's visual language.
                   Application icons still use the configured theme. */
                char *path=candidate(KAARNE_UI_ICON_DIR,symbolic);
                if(!path)path=find_icon(symbolic,theme);
                if(!path)path=find_icon(name,theme);
                g_free(symbolic);
                if(path){p=decode_icon(path);g_free(path);}
            }
        }else p=load_icon(argv[i],theme);
        unsigned char found=p?1:0;
        if(p){
            int w=gdk_pixbuf_get_width(p),h=gdk_pixbuf_get_height(p);
            int stride=gdk_pixbuf_get_rowstride(p),n=gdk_pixbuf_get_n_channels(p);
            const guchar *src=gdk_pixbuf_read_pixels(p);
            if(w>ICON_SIZE||h>ICON_SIZE||n<3)found=0;
            else {
                gboolean transparent=FALSE;
                if(named&&n==4)for(int y=0;y<h&&!transparent;y++)for(int x=0;x<w;x++)
                    if(src[y*stride+x*n+3]<250){transparent=TRUE;break;}
                for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                const guchar *s=src+y*stride+x*n;
                unsigned gray=(77u*s[0]+150u*s[1]+29u*s[2])>>8;
                unsigned alpha=n==4?s[3]:255;
                if(named&&!transparent)alpha=255-gray;
                pixels[(y+(ICON_SIZE-h)/2)*ICON_SIZE+x+(ICON_SIZE-w)/2]=(unsigned char)(((alpha+8)/17)*16+(gray+8)/17);
                }
            }
            g_object_unref(p);
        }
        if(fwrite(&found,1,1,stdout)!=1||fwrite(pixels,1,sizeof pixels,stdout)!=sizeof pixels)return 1;
    }
    g_ptr_array_free(roots,TRUE);g_free(configured);return 0;
}
static int details(const char *id){
    GDesktopAppInfo *a=g_desktop_app_info_new(id);if(!a)return 1;
    const char *keys[]={"Exec","Path","Icon"};
    field(g_app_info_get_display_name(G_APP_INFO(a)));
    for(unsigned i=0;i<G_N_ELEMENTS(keys);i++){
        char *v=g_desktop_app_info_get_string(a,keys[i]);putchar('\t');field(v);g_free(v);
    }
    printf("\t%d",g_desktop_app_info_get_boolean(a,"Terminal"));
    g_object_unref(a);return ferror(stdout)?1:0;
}
static int shortcut(char **v){
    const char *id=v[0];
    if(!g_str_has_prefix(id,"kaarne-custom-")||!g_str_has_suffix(id,".desktop")||strchr(id,'/')||strchr(id,'\\')||
       !*v[1]||!*v[2]||(strcmp(v[5],"true")&&strcmp(v[5],"false")))return 2;
    GKeyFile *key=g_key_file_new();
    g_key_file_set_string(key,"Desktop Entry","Type","Application");
    g_key_file_set_string(key,"Desktop Entry","Name",v[1]);
    g_key_file_set_string(key,"Desktop Entry","Exec",v[2]);
    if(*v[3])g_key_file_set_string(key,"Desktop Entry","Path",v[3]);
    if(*v[4])g_key_file_set_string(key,"Desktop Entry","Icon",v[4]);
    g_key_file_set_boolean(key,"Desktop Entry","Terminal",!strcmp(v[5],"true"));
    g_key_file_set_string(key,"Desktop Entry","Categories","Utility;");
    GDesktopAppInfo *entry=g_desktop_app_info_new_from_keyfile(key);
    int ok=0;
    if(entry){
        char *dir=g_build_filename(g_get_user_data_dir(),"applications",NULL);
        char *file=g_build_filename(dir,id,NULL);
        gsize n;char *contents=g_key_file_to_data(key,&n,NULL);
        if(g_mkdir_with_parents(dir,0700)==0&&contents)
            ok=g_file_set_contents_full(file,contents,(gssize)n,G_FILE_SET_CONTENTS_CONSISTENT|G_FILE_SET_CONTENTS_DURABLE,0600,NULL);
        g_free(contents);g_free(file);g_free(dir);g_object_unref(entry);
    }
    g_key_file_unref(key);return ok?0:1;
}
static void autostart_dir(const char *base,GHashTable *seen){
    char *dir=g_build_filename(base,"autostart",NULL);
    GDir *list=g_dir_open(dir,0,NULL);
    if(!list){g_free(dir);return;}
    const char *name;
    while((name=g_dir_read_name(list))){
        if(!g_str_has_suffix(name,".desktop")||g_hash_table_contains(seen,name))continue;
        g_hash_table_add(seen,g_strdup(name));
        char *path=g_build_filename(dir,name,NULL);
        GDesktopAppInfo *entry=g_desktop_app_info_new_from_filename(path);g_free(path);
        if(!entry)continue;
        if(!g_desktop_app_info_get_is_hidden(entry)&&g_desktop_app_info_get_show_in(entry,NULL)){
            char *tryexec=g_desktop_app_info_get_string(entry,"TryExec");
            char *found=tryexec&&*tryexec?g_find_program_in_path(tryexec):NULL;
            if(!tryexec||!*tryexec||found)g_app_info_launch(G_APP_INFO(entry),NULL,NULL,NULL);
            g_free(found);g_free(tryexec);
        }
        g_object_unref(entry);
    }
    g_dir_close(list);g_free(dir);
}
static int autostart(void){
    GHashTable *seen=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);
    autostart_dir(g_get_user_config_dir(),seen);
    const char *const *dirs=g_get_system_config_dirs();
    for(;*dirs;dirs++)autostart_dir(*dirs,seen);
    g_hash_table_destroy(seen);return 0;
}
int main(int argc,char **argv){
    setlocale(LC_ALL,"");
    if(argc==3&&!strcmp(argv[1],"banner-gray")){
        /* As for SVG icons, select the loader explicitly by extension.
           Auto-detection is unreliable for SVGs with long embedded data. */
        GdkPixbuf *p=decode_scaled(argv[2],384,120);
        if(!p){fprintf(stderr,"Banner: cannot decode %s\n",argv[2]);return 1;}
        int w=gdk_pixbuf_get_width(p),h=gdk_pixbuf_get_height(p),n=gdk_pixbuf_get_n_channels(p),stride=gdk_pixbuf_get_rowstride(p);
        if(w<=0||h<=0||w>1280||h>400||n<3){fprintf(stderr,"Banner: invalid decoded geometry %dx%d\n",w,h);g_object_unref(p);return 1;}
        unsigned char row[384];const guchar *pixels=gdk_pixbuf_read_pixels(p);
        int rc=0;
        for(int y=0;y<120;y++){
            for(int x=0;x<384;x++){
                const guchar *v=pixels+(y*h/120)*stride+(x*w/384)*n;unsigned a=n==4?v[3]:255;
                unsigned lum=(77u*v[0]+150u*v[1]+29u*v[2])>>8;
                row[x]=(unsigned char)(((lum*a+255u*(255u-a)+127u)/255u+8u)/17u);
            }
            if(fwrite(row,1,sizeof row,stdout)!=sizeof row){rc=1;break;}
        }
        g_object_unref(p);return rc;
    }
    if(argc==3&&!strcmp(argv[1],"banner")){
        GError *error=NULL;GdkPixbuf *p=decode_scaled(argv[2],540,160);
        if(!p)return 1;
        gchar *data=NULL;gsize size=0;gboolean ok=gdk_pixbuf_save_to_buffer(p,&data,&size,"png",&error,NULL);
        g_object_unref(p);
        int rc=ok&&size<=512*1024&&fwrite(data,1,size,stdout)==size?0:1;
        if(error)g_error_free(error);
        g_free(data);return rc;
    }
    if(argc==2&&!strcmp(argv[1],"catalog"))return catalog();
    if(argc==2&&!strcmp(argv[1],"autostart"))return autostart();
    if(argc==3&&!strcmp(argv[1],"launch"))return launch(argv[2]);
    if(argc==3&&!strcmp(argv[1],"details"))return details(argv[2]);
    if(argc==8&&!strcmp(argv[1],"shortcut"))return shortcut(argv+2);
    if(argc>=2&&!strcmp(argv[1],"icons"))return icons(argc-2,argv+2);
    if(argc==3&&!strcmp(argv[1],"open")){
        char *uri=g_filename_to_uri(argv[2],NULL,NULL);
        if(!uri)return 1;
        gboolean ok=g_app_info_launch_default_for_uri(uri,NULL,NULL);g_free(uri);return ok?0:1;
    }
    return 2;
}
