/* Included by devices.c only with Q2_GATT. Uses BlueZ's public GATT client API.
 * Experimental standalone mode: no concurrent Classic input ownership. */
#include <gio/gio.h>
#define GATT_CHAR "org.bluez.GattCharacteristic1"
#define GATT_DESC "org.bluez.GattDescriptor1"
#define DEVICE_IF "org.bluez.Device1"
struct gatt_input {
    struct link link;
    struct out out;
    GDBusConnection *bus;
    char *paths[32];
    unsigned ids[32], count;
    int lost;
    const char *device;
};
static GVariant *gatt_call(GDBusConnection *bus, const char *path, const char *iface,
                           const char *method, GVariant *args, const GVariantType *reply) {
    GError *error = NULL;
    GVariant *v = g_dbus_connection_call_sync(bus, "org.bluez", path, iface, method,
                         args, reply, G_DBUS_CALL_FLAGS_NONE, 3000, NULL, &error);
    if (error) { say("GATT %s failed: %s", method, error->message); g_error_free(error); }
    return v;
}
static GVariant *gatt_read(GDBusConnection *bus, const char *path, const char *iface) {
    return gatt_call(bus,path,iface,"ReadValue",
                     g_variant_new("(@a{sv})",g_variant_new_array(G_VARIANT_TYPE("{sv}"),NULL,0)),
                     G_VARIANT_TYPE("(ay)"));
}
static int gatt_bytes(GVariant *reply, u8 *dst, size_t cap) {
    if (!reply) return -1;
    GVariant *a = g_variant_get_child_value(reply,0);
    gsize n;
    const void *p = g_variant_get_fixed_array(a,&n,1);
    int result = -1;
    if (n && n <= cap) { memcpy(dst,p,n); result=(int)n; }
    g_variant_unref(a); g_variant_unref(reply);
    return result;
}
static int gatt_under(const char *path,const char *parent) {
    size_t n=strlen(parent);
    return !strncmp(path,parent,n) && path[n]=='/';
}
static int gatt_ready(GVariant *objects,const char *device) {
    GVariant *ifs=NULL;
    GVariantIter it; const char *path; GVariant *entry;
    g_variant_iter_init(&it,objects);
    while(g_variant_iter_next(&it,"{&o@a{sa{sv}}}",&path,&entry)) {
        if(!strcmp(path,device)){ifs=entry;break;}
        g_variant_unref(entry);
    }
    if (!ifs) return 0;
    GVariant *p=g_variant_lookup_value(ifs,DEVICE_IF,G_VARIANT_TYPE("a{sv}"));
    gboolean paired=FALSE,connected=FALSE,resolved=FALSE;
    if (p) {
        g_variant_lookup(p,"Paired","b",&paired);
        g_variant_lookup(p,"Connected","b",&connected);
        g_variant_lookup(p,"ServicesResolved","b",&resolved);
        g_variant_unref(p);
    }
    g_variant_unref(ifs);
    return paired && connected && resolved;
}
static void gatt_signal(GDBusConnection *bus,const gchar *sender,const gchar *path,
                        const gchar *iface,const gchar *signal,GVariant *params,gpointer data) {
    struct gatt_input *g=data;
    const char *changed;
    GVariant *props,*invalid;
    (void)bus;(void)sender;(void)iface;(void)signal;
    g_variant_get(params,"(&s@a{sv}@as)",&changed,&props,&invalid);
    if (!strcmp(path,g->device) && !strcmp(changed,DEVICE_IF)) {
        gboolean b;
        if ((g_variant_lookup(props,"Connected","b",&b) && !b) ||
            (g_variant_lookup(props,"Paired","b",&b) && !b) ||
            (g_variant_lookup(props,"ServicesResolved","b",&b) && !b)) g->lost=1;
    }
    if (!g->lost && !strcmp(changed,GATT_CHAR)) {
        for (unsigned i=0;i<g->count;i++) if (!strcmp(path,g->paths[i])) {
            GVariant *v=g_variant_lookup_value(props,"Value",G_VARIANT_TYPE("ay"));
            if (v) {
                gsize n; const u8 *p=g_variant_get_fixed_array(v,&n,1);
                u8 keys[32]; unsigned media;
                if (n<=255 && keyboard_gatt_read(&g->link,g->ids[i],1,p,(int)n,keys,&media))
                    keyboard_output(&g->out,keys,media,now_ms());
                g_variant_unref(v);
            }
        }
    }
    g_variant_unref(props);g_variant_unref(invalid);
}
static int keyboard_gatt_run(const char *device) {
    struct gatt_input g={0};
    g.device=device;g.out.keyfd=g.out.wheelfd=-1;link_reset(&g.link);
    g.bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);
    if (!g.bus) return say("GATT: system bus unavailable"),1;
    GVariant *reply=gatt_call(g.bus,"/","org.freedesktop.DBus.ObjectManager","GetManagedObjects",
                              NULL,G_VARIANT_TYPE("(a{oa{sa{sv}}})"));
    GVariant *objects=reply?g_variant_get_child_value(reply,0):NULL;
    int status=1; guint sub=0; char *service=NULL; unsigned maps=0;
    GVariantIter it; const char *path; GVariant *ifs;
    if (!objects || !gatt_ready(objects,device)) {say("GATT: pair and connect keyboard first");goto done;}
    g_variant_iter_init(&it,objects);
    while(g_variant_iter_next(&it,"{&o@a{sa{sv}}}",&path,&ifs)) {
        GVariant *p=g_variant_lookup_value(ifs,"org.bluez.GattService1",G_VARIANT_TYPE("a{sv}"));
        const char *uuid=NULL;
        if(p && gatt_under(path,device) && g_variant_lookup(p,"UUID","&s",&uuid) &&
           !strcmp(uuid,"00001812-0000-1000-8000-00805f9b34fb") && !service) service=g_strdup(path);
        if(p)g_variant_unref(p);
        g_variant_unref(ifs);
    }
    if(!service)goto done;
    g_variant_iter_init(&it,objects);
    while(g_variant_iter_next(&it,"{&o@a{sa{sv}}}",&path,&ifs)) {
        GVariant *p=g_variant_lookup_value(ifs,GATT_CHAR,G_VARIANT_TYPE("a{sv}"));
        const char *uuid=NULL;
        if(p && gatt_under(path,service) && g_variant_lookup(p,"UUID","&s",&uuid) &&
           !strcmp(uuid,"00002a4b-0000-1000-8000-00805f9b34fb")) {
            u8 d[4096];int n=gatt_bytes(gatt_read(g.bus,path,GATT_CHAR),d,sizeof d);
            if(n>0){hid_parse(d,n,&g.link.hid);maps++;}
        }
        if(p)g_variant_unref(p);
        g_variant_unref(ifs);
    }
    if(maps!=1 || !g.link.hid.keyboard)goto done;
    sub=g_dbus_connection_signal_subscribe(g.bus,"org.bluez","org.freedesktop.DBus.Properties",
                   "PropertiesChanged",NULL,NULL,G_DBUS_SIGNAL_FLAGS_NONE,gatt_signal,&g,NULL);
    g_variant_iter_init(&it,objects);
    while(g_variant_iter_next(&it,"{&o@a{sa{sv}}}",&path,&ifs)) {
        GVariant *p=g_variant_lookup_value(ifs,GATT_DESC,G_VARIANT_TYPE("a{sv}"));
        const char *uuid=NULL,*ch=NULL;
        if(p && g.count<32 && gatt_under(path,service) &&
           g_variant_lookup(p,"UUID","&s",&uuid) &&
           !strcmp(uuid,"00002908-0000-1000-8000-00805f9b34fb") &&
           g_variant_lookup(p,"Characteristic","&o",&ch) && gatt_under(ch,service)) {
            u8 ref[2]; int n=gatt_bytes(gatt_read(g.bus,path,GATT_DESC),ref,sizeof ref);
            if(n==2 && ref[1]==1 && (g.link.hid.ids ? ref[0]!=0 : ref[0]==0)) {
                GVariant *r=gatt_call(g.bus,ch,GATT_CHAR,"StartNotify",NULL,NULL);
                if(r){g_variant_unref(r);g.paths[g.count]=g_strdup(ch);g.ids[g.count++]=ref[0];}
            }
        }
        if(p)g_variant_unref(p);
        g_variant_unref(ifs);
    }
    if(!g.count)goto done;
    say("GATT: subscribed to %u input reports",g.count);
    ufd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
    status=0;
    long verify_at=now_ms();
    while(!quit && !g.lost && !g_dbus_connection_is_closed(g.bus)) {
        for(int i=0;i<32 && g_main_context_pending(NULL);i++)g_main_context_iteration(NULL,FALSE);
        long now=now_ms();
        if(now>=verify_at) {
            GVariant *r=gatt_call(g.bus,device,"org.freedesktop.DBus.Properties","GetAll",
                                  g_variant_new("(s)",DEVICE_IF),G_VARIANT_TYPE("(a{sv})"));
            gboolean paired=FALSE,connected=FALSE,resolved=FALSE;
            if(r){GVariant *p=g_variant_get_child_value(r,0);
                g_variant_lookup(p,"Paired","b",&paired);
                g_variant_lookup(p,"Connected","b",&connected);
                g_variant_lookup(p,"ServicesResolved","b",&resolved);
                g_variant_unref(p);g_variant_unref(r);}
            if(!paired || !connected || !resolved)break;
            verify_at=now_ms()+2000;
        }
        wheel_run(&g.out,now_ms());
        usleep(10000);
    }
done:
    if(sub)g_dbus_connection_signal_unsubscribe(g.bus,sub);
    keyboard_virtual_close();
    if(g.count){const u8 empty[32]={0};keyboard_send(empty);out_release(&g.out);}
    for(unsigned i=0;i<g.count;i++){
        GVariant *r=gatt_call(g.bus,g.paths[i],GATT_CHAR,"StopNotify",NULL,NULL);
        if(r)g_variant_unref(r);
        g_free(g.paths[i]);
    }
    if(ufd>=0){close(ufd);ufd=-1;}
    if(g.out.keyfd>=0)close(g.out.keyfd);
    if(g.out.wheelfd>=0)close(g.out.wheelfd);
    if(objects)g_variant_unref(objects);
    if(reply)g_variant_unref(reply);
    g_free(service);g_object_unref(g.bus);
    return status;
}

/* Discover only already paired, connected HID peers. Do not initiate pairing,
 * or reconnect a device the user deliberately disconnected in Settings.
 * Retry subscriptions after BlueZ reconnects. */
static int keyboard_gatt_auto(void) {
    while(!quit) {
        GDBusConnection *bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,NULL);
        GVariant *reply=bus?gatt_call(bus,"/","org.freedesktop.DBus.ObjectManager",
                 "GetManagedObjects",NULL,G_VARIANT_TYPE("(a{oa{sa{sv}}})")):NULL;
        GVariant *objects=reply?g_variant_get_child_value(reply,0):NULL;
        if(objects) {
            GVariantIter it; const char *path; GVariant *ifs;
            g_variant_iter_init(&it,objects);
            while(!quit && g_variant_iter_next(&it,"{&o@a{sa{sv}}}",&path,&ifs)) {
                GVariant *p=g_variant_lookup_value(ifs,DEVICE_IF,G_VARIANT_TYPE("a{sv}"));
                gboolean hid=FALSE;
                if(p) {
                    GVariant *uuids=g_variant_lookup_value(p,"UUIDs",G_VARIANT_TYPE("as"));
                    if(uuids) {
                        GVariantIter ui;const char *uuid;
                        g_variant_iter_init(&ui,uuids);
                        while(g_variant_iter_next(&ui,"&s",&uuid))
                            if(!g_ascii_strcasecmp(uuid,"00001812-0000-1000-8000-00805f9b34fb"))hid=TRUE;
                        g_variant_unref(uuids);
                    }
                    g_variant_unref(p);
                }
                g_variant_unref(ifs);
                if(hid && gatt_ready(objects,path) && keyboard_gatt_run(path)==0)break;
            }
            g_variant_unref(objects);
        }
        if(reply)g_variant_unref(reply);
        if(bus)g_object_unref(bus);
        for(int i=0;i<20 && !quit;i++)usleep(100000);
    }
    return 0;
}
