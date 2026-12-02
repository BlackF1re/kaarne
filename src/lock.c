/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "kaarne/ui.h"
#include "visual.h"
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <libintl.h>
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef LOCALEDIR
#define LOCALEDIR "/usr/share/locale"
#endif
#define _(s) gettext(s)
#define LIMIT 36
typedef struct { int pattern,rows,cols,shuffle,reveal,lines,points; char hash[CRYPT_OUTPUT_SIZE]; } Config;
typedef struct {
    Display *d; Window win,parent; Pixmap backdrop; KuCanvas ui; Config cfg;
    int setup,stage,w,h,count,order[10],nodes[LIMIT],down,old_x,old_y,dirty;
    int previous_stage,previous_pattern,previous_rows,previous_cols,painted,previous_w,previous_h;
    char previous_notice[128];
    unsigned long retry;
    char path[4096],first[128],pin[64],notice[128];
    KuRect keys[12],grid,controls[9];
} Lock;

static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static unsigned long ms(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (unsigned long)t.tv_sec*1000ul+(unsigned long)t.tv_nsec/1000000ul;
}
static int random_bytes(void *buf,size_t n){
    unsigned char *p=buf;
    while(n){
        ssize_t r=getrandom(p,n,0);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return 0;
        p+=r;n-=(size_t)r;
    }
    return 1;
}
static void setup_theme(Lock *l){
    char path[4096];const char *end=strrchr(l->path,'/');if(!end)return;
    int n=snprintf(path,sizeof path,"%.*s/desktop.conf",(int)(end-l->path),l->path);
    if(n<=0||(size_t)n>=sizeof path)return;
    FILE *file=fopen(path,"r");if(!file)return;
    char line[512];int theme=0,font=100,v;
    while(fgets(line,sizeof line,file)){
        if(sscanf(line,"theme=%d",&v)==1&&v>=0&&v<=2)theme=v;
        if(sscanf(line,"font=%d",&v)==1&&v>=85&&v<=120)font=v;
    }
    fclose(file);ku_theme(&l->ui,theme);ku_font_scale(&l->ui,font);
    XSetWindowBackground(l->d,l->win,l->ui.colors[KU_PAPER].pixel);
}
static int config_path(char *p,size_t n){
    const char *base=getenv("XDG_CONFIG_HOME");int len;
    if(base&&base[0]=='/')len=snprintf(p,n,"%s/kaarne/lock.conf",base);
    else if((base=getenv("HOME"))&&base[0]=='/')len=snprintf(p,n,"%s/.config/kaarne/lock.conf",base);
    else return 0;
    return len>0&&(size_t)len<n;
}
/* Return 0 for absent, -1 for invalid, 1 for a usable record. */
static int load(Lock *l){
    l->cfg=(Config){.rows=3,.cols=3,.lines=1,.points=1};
    int fd=open(l->path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return errno==ENOENT?0:-1;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||st.st_size>1024){close(fd);return -1;}
    FILE *f=fdopen(fd,"r");
    if(!f){close(fd);return -1;}
    Config *c=&l->cfg;
    int n=fscanf(f,"1 %d %d %d %d %d %d %d %383s",&c->pattern,&c->rows,&c->cols,&c->shuffle,&c->reveal,&c->lines,&c->points,c->hash);
    int tail=fgetc(f);
    while(tail==' '||tail=='\n'||tail=='\r'||tail=='\t')tail=fgetc(f);
    fclose(f);
    if(n!=8||tail!=EOF||c->rows<3||c->rows>6||c->cols<3||c->cols>6||strncmp(c->hash,"$y$",3))return -1;
    if((c->pattern|c->shuffle|c->reveal|c->lines|c->points)&~1)return -1;
    return 1;
}
static int save(Lock *l,const char *secret){
    char salt[CRYPT_GENSALT_OUTPUT_SIZE],random[16],temp[4200],dir[4096];
    struct crypt_data *cd=calloc(1,sizeof *cd);
    if(!cd)return 0;
    int ok=0,fd=-1;FILE *f=NULL;
    if(!random_bytes(random,sizeof random)||!crypt_gensalt_rn("$y$",0,random,sizeof random,salt,sizeof salt))goto done;
    char *hash=crypt_r(secret,salt,cd);
    if(!hash||strncmp(hash,"$y$",3))goto done;
    snprintf(dir,sizeof dir,"%s",l->path);
    for(char *p=dir+1;*p;p++)if(*p=='/'){
        *p=0;int rc=mkdir(dir,0700),err=errno;*p='/';
        if(rc&&err!=EEXIST)goto done;
    }
    if(snprintf(temp,sizeof temp,"%s.XXXXXX",l->path)>=(int)sizeof temp)goto done;
    fd=mkstemp(temp);if(fd<0)goto done;
    f=fdopen(fd,"w");if(!f){close(fd);unlink(temp);goto done;}
    Config *c=&l->cfg;
    int written=fprintf(f,"1 %d %d %d %d %d %d %d %s\n",c->pattern,c->rows,c->cols,c->shuffle,c->reveal,c->lines,c->points,hash);
    int failed=written<0||fflush(f)||fsync(fd);
    if(fclose(f))failed=1;
    if(!failed&&rename(temp,l->path)==0)ok=1;
    else unlink(temp);
done:
    explicit_bzero(cd,sizeof *cd);free(cd);explicit_bzero(random,sizeof random);
    return ok;
}
static int verify(const char *secret,const char *hash){
    struct crypt_data *cd=calloc(1,sizeof *cd);if(!cd)return 0;
    char *got=crypt_r(secret,hash,cd);unsigned diff=1;
    if(got&&strlen(got)==strlen(hash)){
        diff=0;for(size_t i=0;hash[i];i++)diff|=(unsigned char)got[i]^(unsigned char)hash[i];
    }
    explicit_bzero(cd,sizeof *cd);free(cd);return diff==0;
}
static void reset(Lock *l){
    explicit_bzero(l->pin,sizeof l->pin);explicit_bzero(l->nodes,sizeof l->nodes);
    l->count=0;l->dirty=1;l->down=0;l->painted=-1;
}
static int shuffle(Lock *l){
    for(int i=0;i<10;i++)l->order[i]=(i+1)%10;
    if(l->cfg.shuffle)for(int i=9;i>0;i--){
        unsigned v,limit=256u-(256u%(unsigned)(i+1));unsigned char b;
        do{if(!random_bytes(&b,1))return 0;v=b;}while(v>=limit);
        int j=(int)(v%(unsigned)(i+1)),a=l->order[i];l->order[i]=l->order[j];l->order[j]=a;
    }
    return 1;
}
static void notice(Lock *l,const char *s){snprintf(l->notice,sizeof l->notice,"%s",s);l->dirty=1;}
static int contains(Lock *l,int n){for(int i=0;i<l->count;i++)if(l->nodes[i]==n)return 1;return 0;}
static int gcd(int a,int b){a=abs(a);b=abs(b);while(b){int t=a%b;a=b;b=t;}return a;}
static void node(Lock *l,int n){
    if(n<0||n>=l->cfg.cols*l->cfg.rows||contains(l,n)||l->count>=LIMIT)return;
    if(l->count){
        int last=l->nodes[l->count-1],x=last%l->cfg.cols,y=last/l->cfg.cols;
        int dx=n%l->cfg.cols-x,dy=n/l->cfg.cols-y,g=gcd(dx,dy);
        for(int i=1;i<g;i++){
            int mid=(y+i*dy/g)*l->cfg.cols+x+i*dx/g;
            if(!contains(l,mid))l->nodes[l->count++]=mid;
        }
    }
    l->nodes[l->count++]=n;
    if(l->cfg.lines||l->cfg.points)l->dirty=1;
}
static void center(Lock *l,int n,int *x,int *y){
    *x=l->grid.x+(2*(n%l->cfg.cols)+1)*l->grid.w/(2*l->cfg.cols);
    *y=l->grid.y+(2*(n/l->cfg.cols)+1)*l->grid.h/(2*l->cfg.rows);
}
static void trace(Lock *l,int x,int y){
    int dx=x-l->old_x,dy=y-l->old_y,steps=max(1,max(abs(dx),abs(dy))/8);
    int r=max(7,min(l->grid.w/l->cfg.cols,l->grid.h/l->cfg.rows)/4);
    for(int i=1;i<=steps;i++){
        int px=l->old_x+dx*i/steps,py=l->old_y+dy*i/steps;
        for(int n=0;n<l->cfg.rows*l->cfg.cols;n++){
            int cx,cy;center(l,n,&cx,&cy);
            if(abs(px-cx)<=r&&abs(py-cy)<=r&&(px-cx)*(px-cx)+(py-cy)*(py-cy)<=r*r)node(l,n);
        }
    }
    l->old_x=x;l->old_y=y;
}
static void encode(Lock *l,char out[128]){
    if(!l->cfg.pattern){snprintf(out,128,"P:%s",l->pin);return;}
    int n=snprintf(out,128,"G:%dx%d:",l->cfg.cols,l->cfg.rows);
    for(int i=0;i<l->count;i++)out[n++]=(char)('A'+l->nodes[i]);
    out[n]=0;
}
/* stage 0: settings; 1: enroll; 2: confirm; 3: verify existing; 4: unlock. */
static int submit(Lock *l){
    char secret[128];encode(l,secret);
    if(l->retry&&(long)(ms()-l->retry)<0){explicit_bzero(secret,sizeof secret);return 0;}
    if(l->stage>=3){
        int ok=verify(secret,l->cfg.hash);
        explicit_bzero(secret,sizeof secret);reset(l);
        if(ok){if(l->stage==4)return 1;l->stage=0;l->notice[0]=0;return 0;}
        l->retry=ms()+2000;notice(l,_("Incorrect code. Try again."));
        if(!shuffle(l))return -1;
        if(l->cfg.shuffle)l->dirty=2;
        return 0;
    }
    if(l->count< (l->cfg.pattern?4:6)){notice(l,l->cfg.pattern?_("Connect at least four points"):_("Use at least six digits"));reset(l);explicit_bzero(secret,sizeof secret);return 0;}
    if(l->stage==1){snprintf(l->first,sizeof l->first,"%s",secret);l->stage=2;notice(l,_("Confirm your code"));}
    else if(strcmp(l->first,secret)){l->stage=1;explicit_bzero(l->first,sizeof l->first);notice(l,_("Codes do not match"));}
    else if(save(l,secret)){explicit_bzero(secret,sizeof secret);explicit_bzero(l->first,sizeof l->first);return 1;}
    else {l->stage=0;explicit_bzero(l->first,sizeof l->first);notice(l,_("Unable to save lock settings"));}
    explicit_bzero(secret,sizeof secret);reset(l);return 0;
}
static void label(Lock *l,KuRect r,KuFont font,const char *s){ku_text(&l->ui,r,font,KU_INK,s,true);}
static void draw(Lock *l){
    int w=l->w,h=l->h;KuCanvas *c=&l->ui;
    int full=l->stage==0||l->stage!=l->previous_stage||l->cfg.pattern!=l->previous_pattern||l->cfg.rows!=l->previous_rows||l->cfg.cols!=l->previous_cols||w!=l->previous_w||h!=l->previous_h||l->dirty==2;
    if(full){if(l->backdrop)XClearWindow(l->d,l->win);else ku_clear(c,(KuRect){0,0,w,h});}
    l->previous_stage=l->stage;l->previous_pattern=l->cfg.pattern;l->previous_rows=l->cfg.rows;l->previous_cols=l->cfg.cols;l->previous_w=w;l->previous_h=h;
    memset(l->controls,0,sizeof l->controls);memset(l->keys,0,sizeof l->keys);
    if(l->stage==0){
        int wide=min(600,w-48),x=(w-wide)/2,step=68,y=64;
        bool compact=h<620&&w>=440;
        if(h<460&&!compact)step=min(68,max(42,(h-68)/7));
        ku_icon_button(c,(KuRect){24,0,64,64},KU_LEFT,0);
        ku_text(c,(KuRect){104,0,w-128,64},KU_TITLE,KU_INK,_("Screen lock"),false);
        const char *names[]={_("Pattern"),_("Shuffle digits"),_("Show digits"),_("Show connecting lines"),_("Show selected points")};
        int values[]={l->cfg.pattern,l->cfg.shuffle,l->cfg.reveal,l->cfg.lines,l->cfg.points};
        for(int i=0;i<5;i++){
            l->controls[i]=(KuRect){x+(compact?(i%2)*(wide/2+4):0),y+(compact?i/2:i)*step,compact?wide/2-4:wide,step-4};
            ku_checkbox(c,l->controls[i],names[i],values[i]?KU_SELECTED:0);
        }
        y+=(compact?3:5)*step;
        char str[64];snprintf(str,sizeof str,_("Grid columns: %d"),l->cfg.cols);
        l->controls[5]=(KuRect){x,y,wide/2-4,step-4};
        ku_button(c,l->controls[5],str,KU_SECONDARY_BUTTON,0);
        snprintf(str,sizeof str,_("Grid rows: %d"),l->cfg.rows);
        l->controls[6]=(KuRect){x+wide/2+4,y,wide/2-4,step-4};
        ku_button(c,l->controls[6],str,KU_SECONDARY_BUTTON,0);y+=step;
        l->controls[7]=(KuRect){x,y,wide/2-4,step-4};l->controls[8]=(KuRect){x+wide/2+4,y,wide/2-4,step-4};
        ku_button(c,l->controls[7],_("Cancel"),KU_SECONDARY_BUTTON,0);
        ku_button(c,l->controls[8],_("Set code"),KU_PRIMARY,0);
        label(l,(KuRect){x,y+step,wide,step},KU_SECONDARY,l->notice);
    }else{
        char clock[32],date[128];time_t t=time(NULL);struct tm tm;
        localtime_r(&t,&tm);strftime(clock,sizeof clock,"%H:%M",&tm);strftime(date,sizeof date,"%A, %e %B",&tm);
        int head=min(176,h/4);
        if(full){if(l->backdrop)ku_surface(c,(KuRect){16,4,w-32,head-4},16,KU_PAPER,KU_PAPER,0);label(l,(KuRect){0,8,w,56},KU_TITLE,clock);label(l,(KuRect){0,64,w,32},KU_SECONDARY,date);
        label(l,(KuRect){16,head-40,w-32,40},KU_BODY,l->stage==3?_("Enter current code"):l->stage==1?_("Choose a code"):l->stage==2?_("Confirm your code"):l->cfg.pattern?_("Draw your pattern"):_("Enter PIN"));}
        if(l->cfg.pattern){
            int a=min(w-40,h-head-104);
            l->grid=(KuRect){(w-a)/2,head+12,a,a};
            int redraw=full||l->painted<0;
            if(!full&&redraw){if(l->backdrop)XClearArea(l->d,l->win,l->grid.x,l->grid.y,(unsigned)l->grid.w,(unsigned)l->grid.h,False);else ku_clear(c,l->grid);}
            if(l->cfg.lines&&l->count>1){
                XSetForeground(l->d,c->gc,c->colors[KU_MUTED].pixel);
                XSetLineAttributes(l->d,c->gc,3,LineSolid,CapRound,JoinRound);
                for(int i=redraw?1:max(1,l->painted);i<l->count;i++){int x,y,u,v;center(l,l->nodes[i-1],&x,&y);center(l,l->nodes[i],&u,&v);XDrawLine(l->d,l->win,c->gc,x,y,u,v);}
                XSetLineAttributes(l->d,c->gc,1,LineSolid,CapButt,JoinMiter);
            }
            /* Redraw only new nodes, except where a new line crosses a dot. */
            for(int i=0;i<l->cfg.rows*l->cfg.cols;i++){
                int changed=redraw;
                if(!changed&&l->cfg.points)for(int j=max(0,l->painted);j<l->count;j++)if(l->nodes[j]==i)changed=1;
                if(!changed&&l->cfg.lines&&l->count>l->painted){
                    int cx,cy;center(l,i,&cx,&cy);
                    for(int j=max(1,l->painted);j<l->count;j++){
                        int ax,ay,bx,by;center(l,l->nodes[j-1],&ax,&ay);center(l,l->nodes[j],&bx,&by);
                        if(cx>=min(ax,bx)-12&&cx<=max(ax,bx)+12&&cy>=min(ay,by)-12&&cy<=max(ay,by)+12)changed=1;
                    }
                }
                if(!changed)continue;
                int x,y;center(l,i,&x,&y);int chosen=l->cfg.points&&contains(l,i);
                int r=chosen?12:6;
                ku_surface(c,(KuRect){x-r,y-r,2*r,2*r},r,chosen?KU_INK:KU_MUTED,KU_INK,0);
            }
            l->keys[10]=(KuRect){max(16,w/2-160),h-88,140,64};
            l->keys[11]=(KuRect){w/2+20,h-88,140,64};
            if(full){ku_button(c,l->keys[10],_("Clear"),KU_SECONDARY_BUTTON,0);
            ku_button(c,l->keys[11],_("Confirm"),KU_PRIMARY,0);}
            l->painted=l->count;
        }else{
            char display[192];size_t n=0;
            for(int i=0;i<l->count;i++){if(l->cfg.reveal)display[n++]=l->pin[i];else {memcpy(display+n,"•",3);n+=3;}}
            display[n]=0;ku_clear(c,(KuRect){16,head,w-32,44});label(l,(KuRect){16,head,w-32,44},KU_TITLE,display);
            explicit_bzero(display,sizeof display);
            int pitch=min(112,min((w-32)/3,(h-head-108)/4)),diam=max(24,pitch-12);
            int x=(w-3*pitch)/2,y=head+48;
            for(int i=0;i<12;i++){
                l->keys[i]=(KuRect){x+(i%3)*pitch+6,y+(i/3)*pitch+6,diam,diam};
                char digit[16];
                if(i==9)snprintf(digit,sizeof digit,"⌫");
                else if(i==11)snprintf(digit,sizeof digit,"✓");
                else snprintf(digit,sizeof digit,"%d",l->order[i==10?9:i]);
                if(full){ku_surface(c,l->keys[i],diam/2,i==11?KU_ACTION:KU_SURFACE,KU_CONTROL,2);
                ku_text(c,l->keys[i],KU_TITLE,i==11?KU_PAPER:KU_INK,digit,true);}
            }
        }
        if(full||strcmp(l->notice,l->previous_notice)){ku_clear(c,(KuRect){16,h-36,w-32,32});label(l,(KuRect){16,h-36,w-32,32},KU_SECONDARY,l->notice);}
        snprintf(l->previous_notice,sizeof l->previous_notice,"%s",l->notice);
    }
    XFlush(l->d);l->dirty=0;
}
static void digit(Lock *l,int v){
    if(l->count>=0&&l->count<63){l->pin[l->count++]=(char)('0'+v);l->pin[l->count]=0;l->dirty=1;}
}
static int press(Lock *l,int x,int y){
    if(l->retry&&(long)(ms()-l->retry)<0)return 0;
    if(*l->notice){l->notice[0]=0;l->dirty=1;}
    if(l->stage==0){
        if(ku_contains((KuRect){24,0,64,64},x,y))return -1;
        for(int i=0;i<9;i++)if(ku_contains(l->controls[i],x,y)){
            switch(i){
            case 0:l->cfg.pattern^=1;break;case 1:l->cfg.shuffle^=1;break;case 2:l->cfg.reveal^=1;break;
            case 3:l->cfg.lines^=1;break;case 4:l->cfg.points^=1;break;
            case 5:l->cfg.cols=l->cfg.cols==6?3:l->cfg.cols+1;break;
            case 6:l->cfg.rows=l->cfg.rows==6?3:l->cfg.rows+1;break;
            case 7:return -1;
            case 8:l->stage=1;reset(l);if(!shuffle(l))return -1;break;
            }
            l->dirty=1;break;
        }
    }else if(l->cfg.pattern){
        if(ku_contains(l->keys[10],x,y))reset(l);
        else if(ku_contains(l->keys[11],x,y))return submit(l);
        else if(ku_contains(l->grid,x,y)){reset(l);l->old_x=x;l->old_y=y;trace(l,x,y);l->down=1;}
    }else for(int i=0;i<12;i++)if(ku_contains(l->keys[i],x,y)){
        if(i==9){if(l->count)l->pin[--l->count]=0;l->dirty=1;}
        else if(i==11)return submit(l);
        else digit(l,l->order[i==10?9:i]);
        break;
    }
    return 0;
}
static int key(Lock *l,unsigned char ch){
    if(l->retry&&(long)(ms()-l->retry)<0)return 0;
    if(l->stage==0)return ch==27?-1:0;
    if(ch=='\r'||ch=='\n')return submit(l);
    if(ch==27||ch==21){reset(l);return 0;}
    if(l->cfg.pattern)return 0;
    if(ch==8||ch==127){if(l->count)l->pin[--l->count]=0;l->dirty=1;}
    else if(ch>='0'&&ch<='9')digit(l,ch-'0');
    return 0;
}
static int self_test(void){
    Lock l={.cfg={.pattern=1,.rows=4,.cols=5}};
    node(&l,0);node(&l,4);node(&l,19);
    if(l.count!=8||l.nodes[1]!=1||l.nodes[5]!=9||l.nodes[7]!=19)return 1;
    char salt[CRYPT_GENSALT_OUTPUT_SIZE];char bytes[16]={0};
    struct crypt_data *cd=calloc(1,sizeof *cd);if(!cd)return 1;
    char *p=crypt_gensalt_rn("$y$",0,bytes,sizeof bytes,salt,sizeof salt);
    char *hash=p?crypt_r("P:123456",p,cd):NULL;
    int ok=hash&&verify("P:123456",hash)&&!verify("P:123457",hash);
    explicit_bzero(cd,sizeof *cd);free(cd);
    puts(ok?"Lock model and verifier: OK":"Lock verifier failed");return ok?0:1;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--self-test"))return self_test();
    setlocale(LC_ALL,"");bindtextdomain("kaarne",LOCALEDIR);bind_textdomain_codeset("kaarne","UTF-8");textdomain("kaarne");
    Lock l={0};const char *parent=getenv("XSCREENSAVER_WINDOW");
    l.setup=strstr(argv[0],"lock-settings")!=NULL;
    if(!l.setup&&!parent){fprintf(stderr,"Kaarne: missing XSCREENSAVER_WINDOW\n");return 1;}
    if(!config_path(l.path,sizeof l.path))return 1;
    int loaded=load(&l);
    if(loaded<0||(!l.setup&&!loaded)){fprintf(stderr,"Kaarne: invalid lock configuration\n");return 1;}
    l.stage=l.setup?(loaded?3:0):4;
    if(!shuffle(&l))return 1;
    l.d=XOpenDisplay(NULL);if(!l.d)return 1;
    int screen=DefaultScreen(l.d);Window root=RootWindow(l.d,screen);
    if(l.setup){
        l.win=XCreateSimpleWindow(l.d,root,0,0,(unsigned)min(758,DisplayWidth(l.d,screen)),(unsigned)min(1024,DisplayHeight(l.d,screen)),0,0,WhitePixel(l.d,screen));
        XStoreName(l.d,l.win,"Kaarne Lock Settings");
        Atom type=XInternAtom(l.d,"_NET_WM_WINDOW_TYPE",False),normal=XInternAtom(l.d,"_NET_WM_WINDOW_TYPE_NORMAL",False);
        XChangeProperty(l.d,l.win,type,XA_ATOM,32,PropModeReplace,(unsigned char *)&normal,1);
        XMapRaised(l.d,l.win);
    }else{
        char *end=NULL;unsigned long v=strtoul(parent,&end,0);
        if(!v||!end||*end)return 1;
        l.parent=(Window)v;
        XWindowAttributes parent_attrs;
        if(!XGetWindowAttributes(l.d,l.parent,&parent_attrs)){fprintf(stderr,"Kaarne: invalid auth window\n");return 1;}
        if(parent_attrs.width<240||parent_attrs.height<320){fprintf(stderr,"Kaarne: auth window too small\n");return 1;}
        l.win=XCreateSimpleWindow(l.d,l.parent,0,0,(unsigned)parent_attrs.width,(unsigned)parent_attrs.height,0,0,WhitePixel(l.d,screen));
        XStoreName(l.d,l.win,"Kaarne Unlock");
        XSelectInput(l.d,l.parent,StructureNotifyMask);
        /* XSecureLock leaves the auth parent unmapped until the helper maps it. */
        XMapRaised(l.d,l.win);
        XMapRaised(l.d,l.parent);
        l.backdrop=kv_backdrop(l.d,l.win);
        if(l.backdrop)XSetWindowBackgroundPixmap(l.d,l.win,l.backdrop);
    }
    XSelectInput(l.d,l.win,ExposureMask|StructureNotifyMask|(l.setup?KeyPressMask:0));
    XWindowAttributes wa;
    if(!XGetWindowAttributes(l.d,l.win,&wa)||wa.width<240||wa.height<320){fprintf(stderr,"Kaarne: unable to create lock surface\n");return 1;}
    l.w=wa.width;l.h=wa.height;
    if(!ku_open(&l.ui,l.d,l.win,wa.visual,wa.colormap)){fprintf(stderr,"Kaarne: unable to initialize lock canvas\n");return 1;}
    if(l.setup)setup_theme(&l);
    l.dirty=2;int result=0,was=1;
    while(!result){
        while(XPending(l.d)){
            XEvent e;XNextEvent(l.d,&e);
            if(e.type==Expose)l.dirty=2;
            else if(e.type==ConfigureNotify){
                if(e.xconfigure.window==l.parent)XMoveResizeWindow(l.d,l.win,0,0,(unsigned)e.xconfigure.width,(unsigned)e.xconfigure.height);
                else if(e.xconfigure.window==l.win){l.w=e.xconfigure.width;l.h=e.xconfigure.height;l.dirty=2;
                    if(l.backdrop){XSetWindowBackground(l.d,l.win,WhitePixel(l.d,screen));XFreePixmap(l.d,l.backdrop);l.backdrop=None;}
                }
            }
            else if(e.type==DestroyNotify)return 1;
            else if(l.setup&&e.type==KeyPress){char b[16];int n=XLookupString(&e.xkey,b,sizeof b,NULL,NULL);for(int i=0;i<n&&!result;i++)result=key(&l,(unsigned char)b[i]);}
        }
        if(l.dirty)draw(&l);
        struct pollfd p[2]={{ConnectionNumber(l.d),POLLIN,0},{l.setup?-1:STDIN_FILENO,POLLIN,0}};
        if(poll(p,2,25)<0&&errno!=EINTR)break;
        if(p[0].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[1].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[1].revents&POLLIN){unsigned char b[32];ssize_t n=read(STDIN_FILENO,b,sizeof b);if(n<=0)break;for(ssize_t i=0;i<n&&!result;i++)result=key(&l,b[i]);explicit_bzero(b,sizeof b);}
        if(result)break;
        Window rr,child;int rx,ry,x,y;unsigned mask;
        if(XQueryPointer(l.d,l.win,&rr,&child,&rx,&ry,&x,&y,&mask)){
            int pressed=(mask&Button1Mask)!=0;
            if(pressed&&!was)result=press(&l,x,y);
            else if(pressed&&l.down&&l.cfg.pattern&&l.stage!=0)trace(&l,x,y);
            else if(!pressed&&was){
                if(l.down&&l.cfg.pattern&&l.count){l.down=0;result=submit(&l);}else l.down=0;
            }
            was=pressed;
        }
    }
    explicit_bzero(l.pin,sizeof l.pin);explicit_bzero(l.first,sizeof l.first);
    if(l.backdrop)XFreePixmap(l.d,l.backdrop);
    ku_close(&l.ui);XDestroyWindow(l.d,l.win);XCloseDisplay(l.d);
    return result==1?0:1;
}
