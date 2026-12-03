/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Short-lived iwd client and credential agent. No resident network daemon. */
#define _POSIX_C_SOURCE 200809L
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>
#define IWD "net.connman.iwd"
#define AGENT "/org/kaarne/WifiAgent"
static GDBusConnection *bus;
static const char *owner;
static char secret[256];
static const char *network;
static GMainLoop *loop;
static int status=1;
static GVariant *call(const char *dest,const char *path,const char *iface,const char *method,GVariant *args,int ms){
    GError *err=NULL;
    GVariant *r=g_dbus_connection_call_sync(bus,dest,path,iface,method,args,NULL,G_DBUS_CALL_FLAGS_NONE,ms,NULL,&err);
    if(err){
        char *name=g_dbus_error_get_remote_error(err);
        if (!strcmp(method,"Scan") && !g_strcmp0(name,IWD ".Busy"))
            r=g_variant_ref_sink(g_variant_new("()"));
        else {
            g_dbus_error_strip_remote_error(err);
            fprintf(stderr,"%s: %s\n",method,err->message);
        }
        g_free(name);g_error_free(err);
    }
    return r;
}
static int list(void){
    GVariant *r=call(owner,"/","org.freedesktop.DBus.ObjectManager","GetManagedObjects",NULL,5000);
    if(!r)return 1;
    if(!g_variant_is_of_type(r,G_VARIANT_TYPE("(a{oa{sa{sv}}})"))){g_variant_unref(r);return 1;}
    GVariant *objects=g_variant_get_child_value(r,0);
    GVariantIter iter;g_variant_iter_init(&iter,objects);
    const char *path;GVariant *ifaces;
    while(g_variant_iter_next(&iter,"{&o@a{sa{sv}}}",&path,&ifaces)){
        GVariant *station=g_variant_lookup_value(ifaces,IWD ".Station",G_VARIANT_TYPE("a{sv}"));
        if(station){
            GVariant *device=g_variant_lookup_value(ifaces,IWD ".Device",G_VARIANT_TYPE("a{sv}"));
            const char *name="",*state="";
            if(device)g_variant_lookup(device,"Name","&s",&name);
            g_variant_lookup(station,"State","&s",&state);
            gchar *encoded=g_base64_encode((const guchar *)name,strlen(name));
            printf("station\t%s\t%s\t%s\n",path,encoded,state);
            g_free(encoded);if(device)g_variant_unref(device);g_variant_unref(station);
        }
        GVariant *net=g_variant_lookup_value(ifaces,IWD ".Network",G_VARIANT_TYPE("a{sv}"));
        if(net){
            const char *name="",*type="",*device="";gboolean connected=FALSE;
            if(g_variant_lookup(net,"Name","&s",&name)&&g_variant_lookup(net,"Type","&s",&type)&&
               g_variant_lookup(net,"Device","&o",&device)){
                g_variant_lookup(net,"Connected","b",&connected);
                gchar *encoded=g_base64_encode((const guchar *)name,strlen(name));
                GVariant *known=g_variant_lookup_value(net,"KnownNetwork",G_VARIANT_TYPE_OBJECT_PATH);
                printf("network\t%s\t%s\t%s\t%s\t%d\t%d\n",path,device,encoded,type,connected?1:0,known?1:0);
                if(known)g_variant_unref(known);
                g_free(encoded);
            }
            g_variant_unref(net);
        }
        g_variant_unref(ifaces);
    }
    g_variant_unref(objects);g_variant_unref(r);return 0;
}
/* Read-only network identity. Never activate either daemon just for a label.
 * The shell runs this disposable client with a bounded deadline. */
#define NM "org.freedesktop.NetworkManager"
static GVariant *read_call(const char *dest,const char *path,const char *iface,const char *method,GVariant *args,const GVariantType *type){
    return g_dbus_connection_call_sync(bus,dest,path,iface,method,args,type,G_DBUS_CALL_FLAGS_NO_AUTO_START,700,NULL,NULL);
}
static GVariant *read_property(const char *dest,const char *path,const char *iface,const char *name){
    GVariant *r=read_call(dest,path,"org.freedesktop.DBus.Properties","Get",g_variant_new("(ss)",iface,name),G_VARIANT_TYPE("(v)"));
    if(!r)return NULL;
    GVariant *box=g_variant_get_child_value(r,0),*v=g_variant_get_variant(box);
    g_variant_unref(box);g_variant_unref(r);return v;
}
static int emit_ssid(const char *data,gsize len){
    if(!data||!len||len>32||!g_utf8_validate(data,(gssize)len,NULL))return 1;
    for(const char *p=data;p<data+len;p=g_utf8_next_char(p))
        if(g_unichar_iscntrl(g_utf8_get_char(p)))return 1;
    return fwrite(data,1,len,stdout)==len&&fflush(stdout)==0?0:1;
}
static int nm_ssid(const char *iface){
    GVariant *dev=read_call(NM,"/org/freedesktop/NetworkManager",NM,"GetDeviceByIpIface",g_variant_new("(s)",iface),G_VARIANT_TYPE("(o)"));
    if(!dev)return 1;
    const char *path;g_variant_get(dev,"(&o)",&path);
    GVariant *ap=read_property(NM,path,NM ".Device.Wireless","ActiveAccessPoint");
    g_variant_unref(dev);
    if(!ap)return 1;
    int rc=1;
    if(g_variant_is_of_type(ap,G_VARIANT_TYPE_OBJECT_PATH)){
        path=g_variant_get_string(ap,NULL);
        if(strcmp(path,"/")){
            GVariant *ssid=read_property(NM,path,NM ".AccessPoint","Ssid");
            if(ssid){
                if(g_variant_is_of_type(ssid,G_VARIANT_TYPE("ay"))){
                    gsize len=0;const char *bytes=g_variant_get_fixed_array(ssid,&len,1);
                    rc=emit_ssid(bytes,len);
                }
                g_variant_unref(ssid);
            }
        }
    }
    g_variant_unref(ap);return rc;
}
static int iwd_ssid(const char *iface){
    GVariant *r=read_call(IWD,"/","org.freedesktop.DBus.ObjectManager","GetManagedObjects",NULL,G_VARIANT_TYPE("(a{oa{sa{sv}}})"));
    if(!r)return 1;
    GVariant *objects=g_variant_get_child_value(r,0),*ifaces;
    GVariantIter iter;const char *path;char *connected=NULL;
    g_variant_iter_init(&iter,objects);
    while(g_variant_iter_next(&iter,"{&o@a{sa{sv}}}",&path,&ifaces)){
        GVariant *device=g_variant_lookup_value(ifaces,IWD ".Device",G_VARIANT_TYPE("a{sv}"));
        GVariant *station=g_variant_lookup_value(ifaces,IWD ".Station",G_VARIANT_TYPE("a{sv}"));
        const char *name,*network_path;
        if(device&&station&&g_variant_lookup(device,"Name","&s",&name)&&!strcmp(name,iface)&&
           g_variant_lookup(station,"ConnectedNetwork","&o",&network_path)&&strcmp(network_path,"/")){
            g_free(connected);connected=g_strdup(network_path);
        }
        if(device)g_variant_unref(device);
        if(station)g_variant_unref(station);
        g_variant_unref(ifaces);
        if(connected)break;
    }
    int rc=1;
    if(connected){
        g_variant_iter_init(&iter,objects);
        while(g_variant_iter_next(&iter,"{&o@a{sa{sv}}}",&path,&ifaces)){
            gboolean match=!strcmp(path,connected);
            if(match){
                GVariant *net=g_variant_lookup_value(ifaces,IWD ".Network",G_VARIANT_TYPE("a{sv}"));
                const char *name;
                if(net){
                    if(g_variant_lookup(net,"Name","&s",&name))rc=emit_ssid(name,strlen(name));
                    g_variant_unref(net);
                }
            }
            g_variant_unref(ifaces);if(match)break;
        }
    }
    g_free(connected);g_variant_unref(objects);g_variant_unref(r);return rc;
}
static void agent(GDBusConnection *c,const gchar *sender,const gchar *path,const gchar *iface,
                  const gchar *method,GVariant *params,GDBusMethodInvocation *inv,gpointer data){
    (void)c;(void)path;(void)iface;(void)data;
    if(g_strcmp0(sender,owner)){
        g_dbus_method_invocation_return_dbus_error(inv,IWD ".Agent.Error.Canceled","Wrong service");return;
    }
    if(!strcmp(method,"RequestPassphrase")){
        const char *requested;g_variant_get(params,"(&o)",&requested);
        if(!strcmp(requested,network)&&secret[0]){
            g_dbus_method_invocation_return_value(inv,g_variant_new("(s)",secret));return;
        }
    }else if(!strcmp(method,"Cancel")||!strcmp(method,"Release")){
        g_dbus_method_invocation_return_value(inv,NULL);return;
    }
    g_dbus_method_invocation_return_dbus_error(inv,IWD ".Agent.Error.Canceled","Credential unavailable");
}
static const GDBusInterfaceVTable vt={.method_call=agent};
static void connected(GObject *source,GAsyncResult *res,gpointer data){
    (void)data;
    GError *err=NULL;
    GVariant *r=g_dbus_connection_call_finish(G_DBUS_CONNECTION(source),res,&err);
    if(r){status=0;g_variant_unref(r);}
    if(err){g_dbus_error_strip_remote_error(err);fprintf(stderr,"Connect: %s\n",err->message);g_error_free(err);}
    g_main_loop_quit(loop);
}
static int connect_network(const char *station,const char *path){
    g_autoptr(GVariant) ret=call(owner,path,"org.freedesktop.DBus.Properties","Get",g_variant_new("(ss)",IWD ".Network","Device"),5000);
    if(!ret||!g_variant_is_of_type(ret,G_VARIANT_TYPE("(v)")))return 1;
    g_autoptr(GVariant) box=g_variant_get_child_value(ret,0);
    g_autoptr(GVariant) device=g_variant_get_variant(box);
    if(!g_variant_is_of_type(device,G_VARIANT_TYPE_OBJECT_PATH)||strcmp(g_variant_get_string(device,NULL),station))return 1;
    network=path;
    if(fgets(secret,sizeof secret,stdin)){
        size_t n=strcspn(secret,"\r\n");
        if(!secret[n]&&!feof(stdin))return 1;
        secret[n]=0;
    }
    GError *err=NULL;
    const char *xml="<node><interface name='" IWD ".Agent'>"
        "<method name='RequestPassphrase'><arg type='o' direction='in'/><arg type='s' direction='out'/></method>"
        "<method name='Cancel'><arg type='s' direction='in'/></method><method name='Release'/></interface></node>";
    GDBusNodeInfo *info=g_dbus_node_info_new_for_xml(xml,&err);
    if(!info){g_clear_error(&err);return 1;}
    guint id=g_dbus_connection_register_object(bus,AGENT,info->interfaces[0],&vt,NULL,NULL,&err);
    if(!id){g_clear_error(&err);g_dbus_node_info_unref(info);return 1;}
    /* The daemon's unique bus name is pinned; no unrelated client receives secrets. */
    GVariant *r=call(owner,"/net/connman/iwd",IWD ".AgentManager","RegisterAgent",g_variant_new("(o)",AGENT),5000);
    if(r){
        g_variant_unref(r);
        loop=g_main_loop_new(NULL,FALSE);
        g_dbus_connection_call(bus,owner,path,IWD ".Network","Connect",NULL,NULL,G_DBUS_CALL_FLAGS_NONE,90000,NULL,connected,NULL);
        g_main_loop_run(loop);g_main_loop_unref(loop);
        r=call(owner,"/net/connman/iwd",IWD ".AgentManager","UnregisterAgent",g_variant_new("(o)",AGENT),5000);
        if(r)g_variant_unref(r);
    }
    volatile char *wipe=secret;for(size_t i=0;i<sizeof secret;i++)wipe[i]=0;
    g_dbus_connection_unregister_object(bus,id);g_dbus_node_info_unref(info);
    return status;
}
int main(int argc,char **argv){
    if(argc<2||argc>4)return 2;
    if(argc==4&&strcmp(argv[1],"connect"))return 2;
    if(argc==4&&(!g_variant_is_object_path(argv[3])||!g_str_has_prefix(argv[3],"/net/connman/iwd/")))return 2;
    gboolean ssid=argc==3&&!strcmp(argv[1],"ssid");
    if(ssid){
        if(!*argv[2]||strlen(argv[2])>15||!g_utf8_validate(argv[2],-1,NULL))return 2;
    }else if(argc>=3&&(!g_variant_is_object_path(argv[2])||!g_str_has_prefix(argv[2],"/net/connman/iwd/")))return 2;
    GError *err=NULL;bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,&err);
    if(!bus){if(err){fprintf(stderr,"%s\n",err->message);g_error_free(err);}return 1;}
    if(ssid){
        int rc=nm_ssid(argv[2]);
        if(rc)rc=iwd_ssid(argv[2]);
        g_object_unref(bus);return rc;
    }
    /* A call to the well-known name allows the system bus to activate iwd.
       The credential exchange still uses the pinned unique owner. */
    if (argc == 2 && !strcmp(argv[1], "list")) {
        GVariant *activation = call(IWD, "/", "org.freedesktop.DBus.ObjectManager",
                                    "GetManagedObjects", NULL, 10000);
        if (!activation) { g_object_unref(bus); return 1; }
        g_variant_unref(activation);
    }
    GVariant *r=call("org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","GetNameOwner",g_variant_new("(s)",IWD),5000);
    if(!r){g_object_unref(bus);return 1;}
    g_variant_get(r,"(&s)",&owner);
    int rc=2;
    if(argc==2&&!strcmp(argv[1],"list"))rc=list();
    else if(argc==4&&!strcmp(argv[1],"connect"))rc=connect_network(argv[2],argv[3]);
    else if(argc==3&&(!strcmp(argv[1],"scan")||!strcmp(argv[1],"disconnect"))){
        GVariant *reply=call(owner,argv[2],IWD ".Station",!strcmp(argv[1],"scan")?"Scan":"Disconnect",NULL,10000);
        rc=reply?0:1;if(reply)g_variant_unref(reply);
        if(!rc&&!strcmp(argv[1],"scan")){
            gint64 until=g_get_monotonic_time()+20*G_USEC_PER_SEC;rc=1;
            do{
                g_autoptr(GVariant) ret=call(owner,argv[2],"org.freedesktop.DBus.Properties","Get",g_variant_new("(ss)",IWD ".Station","Scanning"),3000);
                if(!ret||!g_variant_is_of_type(ret,G_VARIANT_TYPE("(v)")))break;
                g_autoptr(GVariant) box=g_variant_get_child_value(ret,0);
                g_autoptr(GVariant) scanning=g_variant_get_variant(box);
                if(!g_variant_is_of_type(scanning,G_VARIANT_TYPE_BOOLEAN))break;
                if(!g_variant_get_boolean(scanning)){rc=0;break;}
                g_usleep(400000);
            }while(g_get_monotonic_time()<until);
        }
    }
    g_variant_unref(r);g_object_unref(bus);return rc;
}
