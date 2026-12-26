/* Small read-only samples from Linux. No sockets to the outside world. */
#pragma once
#include <inttypes.h>
#include <limits.h>
#include <sys/statvfs.h>
#include <net/if.h>
#include "panel-meter.h"

enum link_id { NONE, WLAN, CELL, LINKS };
struct usage {
    uint64_t total, busy;
    int percent;
};
struct counters {
    uint64_t bytes[2], bps[2], when;
    int valid;
    char name[IF_NAMESIZE];
};
struct status {
    char wifi[16],usb[16],mobile[16],clock[6],uptime[16],state[16],tech[6],carrier[20];
    int wifi_q,cell_q,temp,freq,cpu_temp,mhz;
    struct usage cpu[5]; /* all, then cpu0..3 */
    uint64_t total,available,swap,swap_free,disk,disk_avail;
    struct counters link[LINKS];
    enum link_id active;
};
static enum link_id identify(const char *dev){
    if(!strcmp(dev,"wlan0"))return WLAN;
    if(!strncmp(dev,"wwan",4) && dev[4]>='0' && dev[4]<='7' && !dev[5])return CELL;
    return NONE;
}
/* Use the lowest metric on the physical default route. Exclude USB, loopback
 * and virtual devices to avoid counting a forwarded packet more than once. */
static enum link_id route_for(FILE *f,int ipv6,char cell[IF_NAMESIZE],int *found){
    char line[512],dev[IF_NAMESIZE];
    unsigned best=UINT_MAX,cell_best=UINT_MAX;
    enum link_id result=NONE;
    while(f && fgets(line,sizeof line,f)){
        unsigned metric,flags;
        if(ipv6){
            if(strncmp(line,"00000000000000000000000000000000 00 ",36))continue;
            if(sscanf(line,"%*s %*s %*s %*s %*s %x %*s %*s %x %15s",&metric,&flags,dev)!=3)continue;
        }else{
            unsigned dst,mask;
            if(sscanf(line,"%15s %x %*s %x %*s %*s %u %x",dev,&dst,&flags,&metric,&mask)!=5 || dst || mask)continue;
        }
        if(!(flags&1) || (flags&0x200) || !strcmp(dev,"lo"))continue;
        enum link_id id=identify(dev);
        if(id==NONE)continue;
        if(id==CELL && metric<cell_best){strcpy(cell,dev);cell_best=metric;}
        if(metric<best){best=metric;result=id;*found=1;}
    }
    return result;
}
static void sample_link(struct counters *c,const char *name,uint64_t now,uint64_t rx,uint64_t tx){
    uint64_t dt=now-c->when;
    if(c->when && now>=c->when && dt<250000 && !strcmp(c->name,name) &&
       rx>=c->bytes[0] && tx>=c->bytes[1])return;
    c->valid=c->when && now>c->when && dt<=30*SECOND && !strcmp(c->name,name) &&
             rx>=c->bytes[0] && tx>=c->bytes[1];
    uint64_t bytes[]={rx,tx};
    for(int j=0;j<2;j++){
        uint64_t delta=bytes[j]-c->bytes[j];
        c->bps[j]=c->valid?(uint64_t)(((__uint128_t)delta*8*SECOND+dt/2)/dt):0;
        c->bytes[j]=bytes[j];
    }
    strcpy(c->name,name);c->when=now;
}
static void parse_bytes(struct status *s,FILE *src,const char *cell,uint64_t now){
    int seen[LINKS]={0};
    char line[384];
    while(src && fgets(line,sizeof line,src)){
        char dev[IF_NAMESIZE];uint64_t rx,tx;
        if(sscanf(line," %15[^:]: %"SCNu64" %*s %*s %*s %*s %*s %*s %*s %"SCNu64,dev,&rx,&tx)!=3)continue;
        enum link_id id=identify(dev);
        if(id==NONE || (id==CELL && strcmp(dev,cell)))continue;
        if(id==CELL && !strcmp(dev,"wwan0") && !rx && !tx){
            if(!mobile_meter(&rx,&tx))continue;
        }
        sample_link(&s->link[id],dev,now,rx,tx);
        seen[id]=1;
    }
    for(int i=WLAN;i<LINKS;i++)if(!seen[i])memset(&s->link[i],0,sizeof s->link[i]);
}
static void sample_net(struct status *s){
    char cell[IF_NAMESIZE]="wwan0";int found=0;
    FILE *f=fopen("/proc/net/route","re");
    s->active=route_for(f,0,cell,&found);if(f)fclose(f);
    if(!found){
        f=fopen("/proc/net/ipv6_route","re");
        s->active=route_for(f,1,cell,&found);if(f)fclose(f);
    }
    f=fopen("/proc/net/dev","re");
    parse_bytes(s,f,cell,micros());if(f)fclose(f);
    if(!s->link[s->active].when)s->active=NONE;
}
static void parse_cpu(struct status *s,FILE *src){
    char line[320],label[12];
    int seen[5]={0};
    while(src && fgets(line,sizeof line,src) && !strncmp(line,"cpu",3)){
        uint64_t a,b,c,d,e,f,g,h;
        if(sscanf(line,"%11s %"SCNu64" %"SCNu64" %"SCNu64" %"SCNu64" %"SCNu64" %"SCNu64" %"SCNu64" %"SCNu64,
                  label,&a,&b,&c,&d,&e,&f,&g,&h)!=9)continue;
        int id=0;
        if(label[3]){
            if(label[4] || label[3]<'0'||label[3]>'3')continue;
            id=1+label[3]-'0';
        }
        uint64_t busy=a+b+c+f+g+h,total=busy+d+e;
        struct usage *u=&s->cpu[id];
        int pct=-1;
        if(u->total && total>u->total && busy>=u->busy){
            uint64_t dt=total-u->total,db=busy-u->busy;
            pct=db>dt?100:(int)((100*db+dt/2)/dt);
        }
        *u=(struct usage){total,busy,pct};seen[id]=1;
    }
    for(int i=0;i<5;i++)if(!seen[i])s->cpu[i]=(struct usage){0,0,-1};
}
static void sample_cpu(struct status *s){
    FILE *src=fopen("/proc/stat","re");parse_cpu(s,src);if(src)fclose(src);
}
static void parse_memory(struct status *s,FILE *src){
    char line[160];
    uint64_t total=0,avail=UINT64_MAX,sw=0,free_sw=0;
    while(src && fgets(line,sizeof line,src)){
        if(sscanf(line,"MemTotal: %"SCNu64,&total)==1)continue;
        if(sscanf(line,"MemAvailable: %"SCNu64,&avail)==1)continue;
        if(sscanf(line,"SwapTotal: %"SCNu64,&sw)==1)continue;
        if(sscanf(line,"SwapFree: %"SCNu64,&free_sw)==1)break;
    }
    s->total=(avail<=total)?total:0;s->available=s->total?avail:0;
    s->swap=sw;s->swap_free=free_sw<=sw?free_sw:sw;
}
static void sample_memory(struct status *s){
    FILE *src=fopen("/proc/meminfo","re");parse_memory(s,src);if(src)fclose(src);
    struct statvfs v;
    s->disk=s->disk_avail=0;
    if(!statvfs("/",&v)){
        s->disk=(uint64_t)v.f_blocks*v.f_frsize;
        s->disk_avail=(uint64_t)v.f_bavail*v.f_frsize;
    }
}
static int read_value(const char *p,int bad){
    FILE *f=fopen(p,"re");int value;
    if(!f)return bad;
    if(fscanf(f,"%d",&value)!=1)value=bad;
    fclose(f);return value;
}
static int read_zone(int n,const char *expected){
    char file[96],name[64];
    snprintf(file,sizeof file,"/sys/class/thermal/thermal_zone%d/type",n);
    FILE *f=fopen(file,"re");
    if(!f)return -999;
    int ok=fscanf(f,"%63s",name)==1 && !strcmp(name,expected);fclose(f);
    if(!ok)return -999;
    snprintf(file,sizeof file,"/sys/class/thermal/thermal_zone%d/temp",n);
    int t=read_value(file,INT_MIN);
    return t>-80000 && t<180000?t/1000:-999;
}
/* Probe by label when another kernel lists the sensors in a different order. */
static int temperature(int hint, const char *expected){
    int value=read_zone(hint,expected);
    if(value!=-999)return value;
    for(int i=0;i<32;i++){
        if(i==hint)continue;
        value=read_zone(i,expected);
        if(value!=-999)return value;
    }
    return -999;
}
static void cpu_details(struct status *s){
    int a=temperature(3,"cpu2-3-thermal"),b=temperature(4,"cpu0-1-thermal");
    s->cpu_temp=a>b?a:b;
    int khz=read_value("/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq",0);
    s->mhz=khz>0?(khz+500)/1000:0;
}
static void update_time(struct status *s){
    time_t utc=time(NULL);struct tm local;
    strcpy(s->clock,"--:--");
    if(utc>1735689600 && localtime_r(&utc,&local))strftime(s->clock,6,"%H:%M",&local);
    struct sysinfo si;
    strcpy(s->uptime,"--:--");
    if(!sysinfo(&si))snprintf(s->uptime,sizeof s->uptime,"%02u:%02u",(unsigned)(si.uptime/3600)%100000,(unsigned)(si.uptime/60)%60);
    s->temp=temperature(0,"modem-thermal");
}
static void network_ips(struct status *s){
    struct ifaddrs *all=NULL;
    strcpy(s->wifi,"-");strcpy(s->usb,"-");strcpy(s->mobile,"-");
    if(getifaddrs(&all))return;
    for(struct ifaddrs *p=all;p;p=p->ifa_next){
        if(!p->ifa_addr || p->ifa_addr->sa_family!=AF_INET || !(p->ifa_flags&IFF_UP))continue;
        const char *dev=p->ifa_name;
        char *out=!strcmp(dev,"wlan0")?s->wifi:!strcmp(dev,s->link[CELL].name)?s->mobile:
                  (!strcmp(dev,"usb1") || !strcmp(dev,"usb0"))?s->usb:NULL;
        if(out)inet_ntop(AF_INET,&((struct sockaddr_in*)p->ifa_addr)->sin_addr,out,16);
    }
    freeifaddrs(all);
}
