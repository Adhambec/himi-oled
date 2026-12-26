/* Read the already cached NM/MM properties. No shell, scans or modem commands.
 * Bind libsystemd at runtime so a missing library cannot take the display down. */
#pragma once
#include <dlfcn.h>
#include <ctype.h>
#define NM "org.freedesktop.NetworkManager"
#define NM_PATH "/org/freedesktop/NetworkManager"
#define MM "org.freedesktop.ModemManager1"
#define MODEM_PATH "/org/freedesktop/ModemManager1/Modem"
typedef struct sd_bus sd_bus;
typedef struct sd_bus_message sd_bus_message;
typedef struct sd_bus_error sd_bus_error;
struct radio {
    void *lib;
    sd_bus *bus;
    int (*open_system)(sd_bus **);
    int (*set_method_call_timeout)(sd_bus *,uint64_t);
    int (*call_method)(sd_bus *,const char *,const char *,const char *,const char *,
                       sd_bus_error *,sd_bus_message **,const char *,...);
    int (*get_property)(sd_bus *,const char *,const char *,const char *,const char *,
                        sd_bus_error *,sd_bus_message **,const char *);
    int (*message_read)(sd_bus_message *,const char *,...);
    sd_bus_message *(*message_unref)(sd_bus_message *);
    sd_bus *(*unref)(sd_bus *);
    char modem[96];
};
static struct radio r;
static void disconnect_bus(void){
    if(r.bus)r.bus=r.unref(r.bus);
    r.modem[0]=0;
}
static int connect_bus(void){
    if(!r.lib){
        r.lib=dlopen("libsystemd.so.0",RTLD_NOW|RTLD_LOCAL);
        if(!r.lib)return 0;
#define BIND(field) do { r.field=dlsym(r.lib,"sd_bus_"#field); \
    if(!r.field){dlclose(r.lib);memset(&r,0,sizeof r);return 0;} }while(0)
        BIND(open_system);BIND(set_method_call_timeout);BIND(call_method);
        BIND(get_property);BIND(message_read);BIND(message_unref);BIND(unref);
#undef BIND
    }
    if(!r.bus){
        if(r.open_system(&r.bus)<0)return 0;
        if(r.set_method_call_timeout(r.bus,120000)<0){disconnect_bus();return 0;}
    }
    return 1;
}
static int property(const char *dest,const char *path,const char *iface,
                    const char *name,const char *type,void *out,size_t cap){
    sd_bus_message *msg=NULL;
    int n=r.get_property(r.bus,dest,path,iface,name,NULL,&msg,type);
    if(n>=0){
        const char *str=NULL;
        if(*type=='s' || *type=='o'){
            n=r.message_read(msg,type,&str);
            if(n>0)snprintf(out,cap,"%s",str);
        }else if(*type=='y')n=r.message_read(msg,type,(uint8_t *)out);
        else if(*type=='i')n=r.message_read(msg,type,(int32_t *)out);
        else n=r.message_read(msg,type,(uint32_t *)out);
    }
    r.message_unref(msg);return n>0;
}
static int wifi_info(struct status *s){
    sd_bus_message *msg=NULL;
    int n=r.call_method(r.bus,NM,NM_PATH,NM,"GetDeviceByIpIface",NULL,&msg,"s","wlan0");
    const char *dev=NULL;char ap[160];
    int ok=n>=0 && r.message_read(msg,"o",&dev)>0 &&
        property(NM,dev,NM ".Device.Wireless","ActiveAccessPoint","o",ap,sizeof ap);
    r.message_unref(msg);
    if(!ok || !strcmp(ap,"/"))return ok;
    uint8_t q=0;uint32_t freq=0;
    if(!property(NM,ap,NM ".AccessPoint","Strength","y",&q,0))return 0;
    if(q<=100)s->wifi_q=q;
    if(property(NM,ap,NM ".AccessPoint","Frequency","u",&freq,0) && freq<8000)s->freq=(int)freq;
    return 1;
}
static int find_modem(void){
    if(r.modem[0])return 1;
    sd_bus_message *msg=NULL;
    int n=r.call_method(r.bus,MM,MODEM_PATH,"org.freedesktop.DBus.Introspectable",
                        "Introspect",NULL,&msg,"");
    const char *xml=NULL;
    if(n>=0 && r.message_read(msg,"s",&xml)>0){
        const char *start=strstr(xml,"<node name=\"");
        while(start){
            start+=strlen("<node name=\"");
            size_t len=strspn(start,"0123456789");
            if(len && len<10 && start[len]=='"'){
                snprintf(r.modem,sizeof r.modem,MODEM_PATH "/%.*s",(int)len,start);
                break;
            }
            start=strstr(start,"<node name=\"");
        }
    }
    r.message_unref(msg);return r.modem[0]!=0;
}
static void cellular_state(struct status *s,int state,unsigned reason,unsigned tech,int quality){
    static const char *const states[]={"WAITING","STARTING","LOCKED","OFF","STOPPING",
        "STARTING","OFFLINE","SEARCHING","ON NET","STOPPING","CONNECTING","CONNECTED"};
    const char *label="WAITING";
    if(state==-1)label=reason==2?"MISSING":"ERROR";
    else if(state>=0 && (unsigned)state<sizeof states/sizeof states[0])label=states[state];
    strcpy(s->state,label);
    const char *rat="SIM";
    if(state>=8){
        if(tech&(1u<<14))rat="4G";
        else if(tech&0x3e0u)rat="3G";
        else if(tech&0x1eu)rat="2G";
    }
    strcpy(s->tech,rat);
    s->cell_q=(state==8 || state==11) && quality>=0 && quality<=100?quality:-1;
}
static int mobile_info(struct status *s){
    int32_t state=0;
    uint32_t reason=0,tech=0,q=0;
    int recent=0;
    if(!find_modem() || !property(MM,r.modem,MM ".Modem","State","i",&state,0)){
        r.modem[0]=0;return 0;
    }
    if(state==-1)property(MM,r.modem,MM ".Modem","StateFailedReason","u",&reason,0);
    if(state>=8){
        property(MM,r.modem,MM ".Modem","AccessTechnologies","u",&tech,0);
        sd_bus_message *msg=NULL;
        if(r.get_property(r.bus,MM,r.modem,MM ".Modem","SignalQuality",NULL,&msg,"(ub)")>=0){
            if(r.message_read(msg,"(ub)",&q,&recent)<=0)recent=0;
        }
        r.message_unref(msg);
        if(property(MM,r.modem,MM ".Modem.Modem3gpp","OperatorName","s",s->carrier,sizeof s->carrier)){
            for(char *p=s->carrier;*p;p++){
                int ch=toupper((unsigned char)*p);
                *p=isalnum(ch)||ch=='-'?ch:' ';
            }
        }
    }
    cellular_state(s,state,reason,tech,recent && q<=100?(int)q:-1);
    return 1;
}
static void update_network(struct status *s){
    network_ips(s);
    s->wifi_q=-1;s->freq=0;s->carrier[0]=0;
    cellular_state(s,0,0,0,-1);
    if(!connect_bus())return;
    int wifi_ok=wifi_info(s);
    int mm_ok=mobile_info(s);
    if(!wifi_ok && !mm_ok)disconnect_bus();
}
