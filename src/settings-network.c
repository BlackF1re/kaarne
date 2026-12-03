/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include <gio/gio.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include "settings-network.h"
#ifndef KAARNE_WIFI_HELPER
#define KAARNE_WIFI_HELPER "/usr/libexec/kaarne/wifi"
#endif
bool plain(const char *);
void value(const char *,const char *);
void option(const char *,const char *,const char *);
char *runv(const char *const *,const char *);
bool execv_ok(const char *const *,const char *);
bool exact(int,char **,const char *const *);
const char *platform(void);
bool platform_has(const char *);
#define RUN(...) runv((const char *const[]){__VA_ARGS__,NULL},NULL)
#define DO(...) execv_ok((const char *const[]){__VA_ARGS__,NULL},NULL)
#define EXACT(...) exact(n,v,(const char *const[]){__VA_ARGS__,NULL})
/* The desktop supports NetworkManager as well as direct iwd. Pin the
 * unique D-Bus owner and do not activate a dormant service merely to read UI. */
#define NM "org.freedesktop.NetworkManager"
#define NM_PATH "/org/freedesktop/NetworkManager"
#define NM_SETTINGS NM ".Settings"
#define NM_DEVICE NM ".Device"
#define NM_WIRELESS NM_DEVICE ".Wireless"
#define NM_AP NM ".AccessPoint"
static GVariant *nm_call(GDBusConnection *bus,const char *owner,const char *path,const char *iface,const char *method,GVariant *args,const GVariantType *type,int timeout){
    return g_dbus_connection_call_sync(bus,owner,path,iface,method,args,type,G_DBUS_CALL_FLAGS_NO_AUTO_START,timeout,NULL,NULL);
}
static char *nm_owner(GDBusConnection *bus){
    if(!bus)return NULL;
    g_autoptr(GVariant) ret=nm_call(bus,"org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","GetNameOwner",g_variant_new("(s)",NM),G_VARIANT_TYPE("(s)"),2000);
    char *owner=NULL;if(ret)g_variant_get(ret,"(s)",&owner);return owner;
}
static GVariant *nm_props(GDBusConnection *bus,const char *owner,const char *path,const char *iface){
    g_autoptr(GVariant) ret=nm_call(bus,owner,path,"org.freedesktop.DBus.Properties","GetAll",g_variant_new("(s)",iface),G_VARIANT_TYPE("(a{sv})"),4000);
    return ret?g_variant_get_child_value(ret,0):NULL;
}
static char **nm_paths(GDBusConnection *bus,const char *owner,const char *path,const char *iface,const char *method){
    g_autoptr(GVariant) ret=nm_call(bus,owner,path,iface,method,NULL,G_VARIANT_TYPE("(ao)"),5000);
    if(!ret)return NULL;
    g_autoptr(GVariant) arr=g_variant_get_child_value(ret,0);
    return g_variant_dup_objv(arr,NULL);
}
static bool nm_wifi_device(GDBusConnection *bus,const char *owner,const char *path){
    g_autoptr(GVariant) p=nm_props(bus,owner,path,NM_DEVICE);guint32 type=0;
    return p&&g_variant_lookup(p,"DeviceType","u",&type)&&type==2;
}
static GVariant *nm_ssid(GVariant *p){return p?g_variant_lookup_value(p,"Ssid",G_VARIANT_TYPE("ay")):NULL;}
static bool nm_wifi_read(GDBusConnection *bus,const char *owner,const char *requested){
    g_auto(GStrv) devices=nm_paths(bus,owner,NM_PATH,NM,"GetDevices");
    if(!devices)return false;
    char *selected=NULL;int total=0;
    if(requested&&g_str_has_prefix(requested,"nm:")&&g_variant_is_object_path(requested+3)&&g_strv_contains((const gchar *const *)devices,requested+3)&&nm_wifi_device(bus,owner,requested+3))selected=g_strdup(requested);
    g_autoptr(GHashTable) seen=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);
    for(int i=0;devices[i]&&i<64;i++){
        if(!nm_wifi_device(bus,owner,devices[i]))continue;
        g_autoptr(GVariant) p=nm_props(bus,owner,devices[i],NM_DEVICE);
        const char *name=devices[i];if(p)g_variant_lookup(p,"Interface","&s",&name);
        g_autofree char *id=g_strconcat("nm:",devices[i],NULL);option("station",id,name);
        if(!selected)selected=g_strdup(id);
        if(strcmp(selected,id))continue;
        g_autoptr(GVariant) w=nm_props(bus,owner,devices[i],NM_WIRELESS);
        const char *active="/";if(w)g_variant_lookup(w,"ActiveAccessPoint","&o",&active);
        g_auto(GStrv) aps=nm_paths(bus,owner,devices[i],NM_WIRELESS,"GetAccessPoints");
        for(int j=0;aps&&aps[j]&&total<900;j++){
            g_autoptr(GVariant) ap=nm_props(bus,owner,aps[j],NM_AP);
            g_autoptr(GVariant) ssid=nm_ssid(ap);if(!ssid)continue;
            gsize n=0;const guint8 *bytes=g_variant_get_fixed_array(ssid,&n,1);if(!bytes||!n||n>32)continue;
            g_autofree char *label=g_utf8_make_valid((const char *)bytes,(gssize)n);
            guint32 flags=0,wpa=0,rsn=0;g_variant_lookup(ap,"Flags","u",&flags);g_variant_lookup(ap,"WpaFlags","u",&wpa);g_variant_lookup(ap,"RsnFlags","u",&rsn);
            const char *kind=(wpa|rsn)&0x100?"WPA-PSK":rsn&0x400?"SAE":flags&1?"secured":"open";
            g_autofree char *desc=g_strdup_printf("%s: %s (%s%s)",name,label,kind,!strcmp(active,aps[j])?", connected":"");
            g_autofree char *aid=g_strconcat("nm:",aps[j],NULL);if(g_hash_table_add(seen,g_strdup(aid))){option("network",aid,desc);total++;}
        }
    }
    value("station",selected?selected:"none");g_free(selected);value("network","none");value("operation","none");return true;
}
static bool nm_wait_active(GDBusConnection *bus,const char *owner,const char *path){
    gint64 until=g_get_monotonic_time()+60*G_USEC_PER_SEC;
    do{
        g_autoptr(GVariant) p=nm_props(bus,owner,path,NM ".Connection.Active");guint32 state=0;
        if(!p||!g_variant_lookup(p,"State","u",&state)||state>=3)return false;
        if(state==2)return true;
        g_usleep(400000);
    }while(g_get_monotonic_time()<until);
    return false;
}
static bool nm_activate_saved(GDBusConnection *bus,const char *owner,const char *device,const char *ap,GVariant *ssid){
    g_auto(GStrv) profiles=nm_paths(bus,owner,NM_PATH "/Settings",NM_SETTINGS,"ListConnections");
    for(int i=0;profiles&&profiles[i]&&i<1024;i++){
        g_autoptr(GVariant) ret=nm_call(bus,owner,profiles[i],NM_SETTINGS ".Connection","GetSettings",NULL,G_VARIANT_TYPE("(a{sa{sv}})"),4000);
        if(!ret)continue;
        g_autoptr(GVariant) dict=g_variant_get_child_value(ret,0);
        g_autoptr(GVariant) wireless=g_variant_lookup_value(dict,"802-11-wireless",G_VARIANT_TYPE("a{sv}"));
        g_autoptr(GVariant) saved=wireless?g_variant_lookup_value(wireless,"ssid",G_VARIANT_TYPE("ay")):NULL;
        if(!saved||!g_variant_equal(ssid,saved))continue;
        g_autoptr(GVariant) result=nm_call(bus,owner,NM_PATH,NM,"ActivateConnection",g_variant_new("(ooo)",profiles[i],device,ap),G_VARIANT_TYPE("(o)"),30000);
        if(result){const char *active;g_variant_get(result,"(&o)",&active);return nm_wait_active(bus,owner,active);}
    }
    return false;
}
static bool nm_wifi_write(GDBusConnection *bus,const char *owner,const char *station,const char *network,const char *operation){
    if(!g_str_has_prefix(station,"nm:")||!g_variant_is_object_path(station+3)||!nm_wifi_device(bus,owner,station+3))return false;
    const char *device=station+3;
    if(!strcmp(operation,"scan")){
        g_autoptr(GVariant) before=nm_props(bus,owner,device,NM_WIRELESS);gint64 requested=-1;
        if(!before||!g_variant_lookup(before,"LastScan","x",&requested))return false;
        GVariantBuilder opts;g_variant_builder_init(&opts,G_VARIANT_TYPE("a{sv}"));
        g_autoptr(GVariant) ret=nm_call(bus,owner,device,NM_WIRELESS,"RequestScan",g_variant_new("(@a{sv})",g_variant_builder_end(&opts)),G_VARIANT_TYPE("()"),10000);
        if(!ret)return false;
        /* LastScan uses monotonic milliseconds. Wait for a new scan result. */
        gint64 until=g_get_monotonic_time()+20*G_USEC_PER_SEC;
        do{
            g_autoptr(GVariant) p=nm_props(bus,owner,device,NM_WIRELESS);gint64 stamp=-1;
            if(p&&g_variant_lookup(p,"LastScan","x",&stamp)&&stamp>requested)return true;
            g_usleep(400000);
        }while(g_get_monotonic_time()<until);
        return false;
    }
    if(!strcmp(operation,"disconnect")){
        g_autoptr(GVariant) ret=nm_call(bus,owner,device,NM_DEVICE,"Disconnect",NULL,G_VARIANT_TYPE("()"),10000);return ret!=NULL;
    }
    if(strcmp(operation,"connect")||!g_str_has_prefix(network,"nm:")||!g_variant_is_object_path(network+3))return false;
    const char *ap=network+3;g_auto(GStrv) aps=nm_paths(bus,owner,device,NM_WIRELESS,"GetAccessPoints");
    if(!aps||!g_strv_contains((const gchar *const *)aps,ap))return false;
    g_autoptr(GVariant) p=nm_props(bus,owner,ap,NM_AP);g_autoptr(GVariant) ssid=nm_ssid(p);if(!ssid)return false;
    char pass[256]={0};if(!fgets(pass,sizeof pass,stdin))return false;size_t len=strlen(pass);
    if(!len||pass[len-1]!='\n'){explicit_bzero(pass,sizeof pass);return false;}pass[--len]=0;
    if(!len&&nm_activate_saved(bus,owner,device,ap,ssid)){explicit_bzero(pass,sizeof pass);return true;}
    guint32 flags=0,wpa=0,rsn=0;g_variant_lookup(p,"Flags","u",&flags);g_variant_lookup(p,"WpaFlags","u",&wpa);g_variant_lookup(p,"RsnFlags","u",&rsn);
    const char *key=(wpa|rsn)&0x100?"wpa-psk":rsn&0x400?"sae":NULL;
    if((flags&1)&&(!key||!len||len>64)){explicit_bzero(pass,sizeof pass);return false;}
    if(key&&!strcmp(key,"wpa-psk")&&(len<8||(len==64&&strspn(pass,"0123456789abcdefABCDEF")!=64))){explicit_bzero(pass,sizeof pass);return false;}
    if(!key&&len){explicit_bzero(pass,sizeof pass);return false;}
    GVariantBuilder settings,section;g_variant_builder_init(&settings,G_VARIANT_TYPE("a{sa{sv}}"));
    g_variant_builder_init(&section,G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&section,"{sv}","type",g_variant_new_string("802-11-wireless"));
    g_variant_builder_add(&settings,"{s@a{sv}}","connection",g_variant_builder_end(&section));
    g_variant_builder_init(&section,G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&section,"{sv}","ssid",ssid);
    g_variant_builder_add(&section,"{sv}","mode",g_variant_new_string("infrastructure"));
    g_variant_builder_add(&settings,"{s@a{sv}}","802-11-wireless",g_variant_builder_end(&section));
    if(key){
        g_variant_builder_init(&section,G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&section,"{sv}","key-mgmt",g_variant_new_string(key));
        g_variant_builder_add(&section,"{sv}","psk",g_variant_new_string(pass));
        g_variant_builder_add(&settings,"{s@a{sv}}","802-11-wireless-security",g_variant_builder_end(&section));
    }
    explicit_bzero(pass,sizeof pass);
    g_autoptr(GVariant) ret=nm_call(bus,owner,NM_PATH,NM,"AddAndActivateConnection",g_variant_new("(@a{sa{sv}}oo)",g_variant_builder_end(&settings),device,ap),G_VARIANT_TYPE("(oo)"),30000);
    if(!ret)return false;
    const char *profile,*active;g_variant_get(ret,"(&o&o)",&profile,&active);(void)profile;
    return nm_wait_active(bus,owner,active);
}
bool wifi_read(const char *requested){
    option("station","none","Select adapter");option("network","none","Select network");
    g_autoptr(GDBusConnection) bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);g_autofree char *owner=nm_owner(bus);
    if(owner)return nm_wifi_read(bus,owner,requested);
    g_autofree char *out=RUN(KAARNE_WIFI_HELPER,"list");if(!out)return false;
    g_auto(GStrv) rows=g_strsplit(out,"\n",-1);
    char *station=NULL;
    for(int i=0;rows[i]&&i<1000;i++){
        g_auto(GStrv) f=g_strsplit(rows[i],"\t",-1);unsigned n=g_strv_length(f);
        if(n==4&&!strcmp(f[0],"station")){
            gsize len;g_autofree guchar *s=g_base64_decode(f[2],&len);g_autofree char *name=g_strndup((char *)s,len);
            option("station",f[1],name);if(!station||(requested&&!strcmp(requested,f[1]))){g_free(station);station=g_strdup(f[1]);}
        }
    }
    for(int i=0;rows[i]&&i<1000;i++){
        g_auto(GStrv) f=g_strsplit(rows[i],"\t",-1);unsigned n=g_strv_length(f);
        if(n==7&&!strcmp(f[0],"network")&&station&&!strcmp(station,f[2])){
            gsize len;g_autofree guchar *s=g_base64_decode(f[3],&len);g_autofree char *name=g_strndup((char *)s,len);
            g_autofree char *label=g_strdup_printf("%s (%s%s%s)",name,f[4],!strcmp(f[5],"1")?", connected":"",!strcmp(f[6],"1")?", saved":"");
            option("network",f[1],label);
        }
    }
    value("station",station?station:"none");g_free(station);value("network","none");value("operation","none");return true;
}
bool wifi_write(int n,char **v){
    if(!EXACT("station","network","password","operation")||strcmp(v[5],"-"))return false;
    g_autoptr(GDBusConnection) bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);g_autofree char *owner=nm_owner(bus);
    if(owner)return nm_wifi_write(bus,owner,v[1],v[3],v[7]);
    if(!strcmp(v[7],"scan")||!strcmp(v[7],"disconnect"))return DO(KAARNE_WIFI_HELPER,v[7],v[1]);
    if(strcmp(v[7],"connect"))return false;
    /* The existing C iwd client consumes the credential directly on stdin;
     * it validates the object path and pins the iwd D-Bus owner. */
    execl(KAARNE_WIFI_HELPER,KAARNE_WIFI_HELPER,"connect",v[1],v[3],(char *)NULL);return false;
}

#define IWD "net.connman.iwd"
#define KNOWN IWD ".KnownNetwork"
static char *iwd_owner(GDBusConnection *bus){
    if(!bus)return NULL;
    g_autoptr(GVariant) ret=nm_call(bus,"org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","GetNameOwner",g_variant_new("(s)",IWD),G_VARIANT_TYPE("(s)"),2000);
    char *owner=NULL;if(ret)g_variant_get(ret,"(s)",&owner);return owner;
}
static GVariant *profile_settings(GDBusConnection *bus,const char *owner,const char *path){
    g_autoptr(GVariant) r=nm_call(bus,owner,path,NM_SETTINGS ".Connection","GetSettings",NULL,G_VARIANT_TYPE("(a{sa{sv}})"),4000);
    return r?g_variant_get_child_value(r,0):NULL;
}
static GVariant *nm_connection(GVariant *dict){
    if(!dict)return NULL;
    g_autoptr(GVariant) wireless=g_variant_lookup_value(dict,"802-11-wireless",G_VARIANT_TYPE("a{sv}"));
    return wireless?g_variant_lookup_value(dict,"connection",G_VARIANT_TYPE("a{sv}")):NULL;
}
static bool valid_profile(const char *path,const char *prefix){
    return plain(path)&&g_variant_is_object_path(path)&&g_str_has_prefix(path,prefix);
}
static bool ipv4(const char *text){
    struct in_addr a;return text&&inet_pton(AF_INET,text,&a)==1;
}
static bool cidr(const char *text){
    g_auto(GStrv) p=g_strsplit(text,"/",3);
    if(g_strv_length(p)!=2||!ipv4(p[0])||!*p[1]||strspn(p[1],"0123456789")!=strlen(p[1]))return false;
    return strlen(p[1])<=2&&atoi(p[1])<=32;
}
static bool dns_list(const char *text){
    if(!*text)return true;
    g_auto(GStrv) items=g_strsplit(text,",",9);
    if(g_strv_length(items)>8)return false;
    for(int i=0;items[i];i++)if(!ipv4(items[i]))return false;
    return true;
}
static bool mac_value(const char *text){
    if(!strcmp(text,"default")||!strcmp(text,"random")||!strcmp(text,"stable"))return true;
    if(strlen(text)!=17)return false;
    for(int i=0;i<17;i++)if(i%3==2?text[i]!=':':!g_ascii_isxdigit(text[i]))return false;
    return !(g_ascii_xdigit_value(text[1])&1)&&strcmp(text,"00:00:00:00:00:00");
}
static bool set_property(GDBusConnection *bus,const char *owner,const char *path,const char *iface,const char *key,GVariant *value){
    g_autoptr(GVariant) r=nm_call(bus,owner,path,"org.freedesktop.DBus.Properties","Set",g_variant_new("(ssv)",iface,key,value),G_VARIANT_TYPE("()"),10000);
    return r!=NULL;
}
bool profiles_read(const char *requested){
    option("profile","none","Select saved network");
    g_autoptr(GDBusConnection) bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);
    g_autofree char *owner=nm_owner(bus);
    bool config=false;g_autofree char *selected=NULL,*details=NULL;
    if(owner){
        g_autofree char *nmcli=g_find_program_in_path("nmcli");config=nmcli!=NULL;
        g_auto(GStrv) profiles=nm_paths(bus,owner,NM_PATH "/Settings",NM_SETTINGS,"ListConnections");
        for(int i=0;profiles&&profiles[i]&&i<900;i++){
            g_autoptr(GVariant) dict=profile_settings(bus,owner,profiles[i]);
            g_autoptr(GVariant) conn=nm_connection(dict);
            const char *name=NULL;gboolean automatic=TRUE;
            if(!conn||!g_variant_lookup(conn,"id","&s",&name))continue;
            g_variant_lookup(conn,"autoconnect","b",&automatic);
            g_autofree char *label=g_strdup_printf("%s (%s)",name,automatic?"auto":"manual");
            g_autofree char *id=g_strconcat("nm:",profiles[i],NULL);option("profile",id,label);
            if(requested&&!strcmp(id,requested)){
                selected=g_strdup(id);const char *uuid=NULL;
                if(config&&g_variant_lookup(conn,"uuid","&s",&uuid)&&g_uuid_string_is_valid(uuid))
                    details=RUN("nmcli","-t","-e","no","-g","ipv4.method,ipv4.addresses,ipv4.gateway,ipv4.dns,802-11-wireless.cloned-mac-address","connection","show","uuid",uuid);
            }
        }
    }else{
        owner=iwd_owner(bus);
        config=platform_has("wifi-profile");
        if(owner){
            g_autoptr(GVariant) r=nm_call(bus,owner,"/","org.freedesktop.DBus.ObjectManager","GetManagedObjects",NULL,G_VARIANT_TYPE("(a{oa{sa{sv}}})"),5000);
            if(!r)return false;
            g_autoptr(GVariant) objects=g_variant_get_child_value(r,0);GVariantIter iter;g_variant_iter_init(&iter,objects);
            const char *path;GVariant *interfaces;int count=0;
            while(count<900&&g_variant_iter_next(&iter,"{&o@a{sa{sv}}}",&path,&interfaces)){
                g_autoptr(GVariant) ifaces=interfaces;
                g_autoptr(GVariant) p=g_variant_lookup_value(ifaces,KNOWN,G_VARIANT_TYPE("a{sv}"));
                const char *name=NULL,*type="";gboolean automatic=TRUE;
                if(!p||!g_variant_lookup(p,"Name","&s",&name))continue;
                g_variant_lookup(p,"Type","&s",&type);g_variant_lookup(p,"AutoConnect","b",&automatic);
                g_autofree char *label=g_strdup_printf("%s (%s, %s)",name,type,automatic?"auto":"manual");
                g_autofree char *id=g_strconcat("iwd:",path,NULL);option("profile",id,label);count++;
                if(requested&&!strcmp(id,requested)){
                    selected=g_strdup(id);if(config&&platform_has("wifi-profile-read"))details=RUN(platform(),"wifi-profile-read",path);
                }
            }
        }
    }
    value("profile",selected?selected:"none");value("operation","none");
    g_auto(GStrv) parts=details?g_strsplit(details,"\n",-1):NULL;
    /* Do not silently flatten profiles with multiple addresses or unsupported modes. */
    bool editable=config&&selected&&parts&&g_strv_length(parts)>=5&&
        (!strcmp(parts[0],"auto")||!strcmp(parts[0],"manual"))&&
        (!*parts[1]||cidr(parts[1]))&&(!*parts[2]||ipv4(parts[2]))&&dns_list(parts[3]);
    const char *hardware=editable&&*parts[4]?parts[4]:"default";
    if(!strcmp(hardware,"permanent")||!strcmp(hardware,"--"))hardware="default";
    if(!mac_value(hardware))editable=false;
    if(!selected){printf("disabled\toperation\tauto-on\ndisabled\toperation\tauto-off\ndisabled\toperation\tforget\n");}
    if(!editable)printf("disabled\toperation\tconfigure\n");
    value("method",editable?parts[0]:"auto");value("address",editable?parts[1]:"");value("gateway",editable?parts[2]:"");
    value("dns",editable?parts[3]:"");value("mac",editable?hardware:"default");
    return true;
}
bool profiles_write(int n,char **v){
    if(!EXACT("profile","operation","method","address","gateway","dns","mac"))return false;
    const char *id=v[1],*op=v[3],*method=v[5],*addr=v[7],*gateway=v[9],*dns=v[11],*mac=v[13];
    bool configure=!strcmp(op,"configure"),forget=!strcmp(op,"forget"),automatic=!strcmp(op,"auto-on");
    if(!configure&&!forget&&!automatic&&strcmp(op,"auto-off"))return false;
    if(configure){
        if(strcmp(method,"auto")&&strcmp(method,"manual"))return false;
        if(!strcmp(method,"manual")&&(!cidr(addr)||!ipv4(gateway)))return false;
        if(!dns_list(dns)||!mac_value(mac))return false;
    }
    g_autoptr(GDBusConnection) bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);g_autofree char *owner=nm_owner(bus);
    if(owner){
        if(!g_str_has_prefix(id,"nm:")||!valid_profile(id+3,NM_PATH "/Settings/"))return false;
        g_autoptr(GVariant) dict=profile_settings(bus,owner,id+3);g_autoptr(GVariant) conn=nm_connection(dict);
        if(!conn)return false;
        const char *uuid=NULL;if(!g_variant_lookup(conn,"uuid","&s",&uuid)||!g_uuid_string_is_valid(uuid))return false;
        if(forget){g_autoptr(GVariant) r=nm_call(bus,owner,id+3,NM_SETTINGS ".Connection","Delete",NULL,G_VARIANT_TYPE("()"),10000);return r!=NULL;}
        if(!configure)return DO("nmcli","connection","modify","uuid",uuid,"connection.autoconnect",automatic?"yes":"no");
        return DO("nmcli","connection","modify","uuid",uuid,"ipv4.method",method,
                  "ipv4.addresses",!strcmp(method,"manual")?addr:"","ipv4.gateway",!strcmp(method,"manual")?gateway:"",
                  "ipv4.dns",dns,"ipv4.ignore-auto-dns",*dns?"yes":"no",
                  "802-11-wireless.cloned-mac-address",!strcmp(mac,"default")?"permanent":mac);
    }
    owner=iwd_owner(bus);
    if(!owner||!g_str_has_prefix(id,"iwd:")||!valid_profile(id+4,"/net/connman/iwd/"))return false;
    g_autoptr(GVariant) known=nm_props(bus,owner,id+4,KNOWN);
    const char *name=NULL;if(!known||!g_variant_lookup(known,"Name","&s",&name))return false;
    if(forget){g_autoptr(GVariant) r=nm_call(bus,owner,id+4,KNOWN,"Forget",NULL,G_VARIANT_TYPE("()"),10000);return r!=NULL;}
    if(!configure)return set_property(bus,owner,id+4,KNOWN,"AutoConnect",g_variant_new_boolean(automatic));
    if(!platform_has("wifi-profile"))return false;
    return DO(platform(),"wifi-profile",id+4,method,!strcmp(method,"manual")?addr:"",!strcmp(method,"manual")?gateway:"",dns,mac);
}
