/* HiMI HMUF02, two inverting BC547B collectors. See bc547-bus.h for wiring. */
#define _GNU_SOURCE
#include "bc547-bus.h"
#include "oled-font.h"
#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <linux/input.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/sysinfo.h>

#define SECOND 1000000ULL
#define TIMEOUT_US (20 * SECOND)
#define DT "/sys/firmware/devicetree/base/"
#define KEYS "/dev/input/by-path/platform-gpio-keys-event"
#include "panel-stats.h"
#include "panel-radio.h"
enum page { OVERVIEW, SPEED, PROCESSOR, MEMORY, TRAFFIC, WIFI, MOBILE, DEVICE, NPAGES };
static const char *page_names[] = {"overview","speed","cpu","memory","traffic","wifi","mobile","device"};
struct view {
    enum page page;
    int pressed;
    uint64_t expiry, down, last_press;
};
static volatile sig_atomic_t next_page, go_home, speed_test;
static void control(int sig){
    if(sig==SIGUSR1) next_page=1;
    else if(sig==SIGUSR2) go_home=1;
    else if(sig==SIGRTMIN) speed_test=1;
    else finish(sig);
}

static uint8_t image[1024];
static int ox,oy;
static void pixel(int x,int y){
    x+=ox;y+=oy;
    if((unsigned)x<128 && (unsigned)y<64)image[x+(y/8)*128]|=1u<<(y%8);
}
static void rect(int x,int y,int w,int h){
    for(int a=0;a<w;a++)for(int b=0;b<h;b++)pixel(x+a,y+b);
}
static int width(const char *s,int scale){return *s?((int)strlen(s)*6-1)*scale:0;}
static void text(int x,int y,int scale,const char *s){
    for(;*s;s++,x+=6*scale){
        unsigned c=(unsigned char)*s;
        if(c>=sizeof font/sizeof font[0])continue;
        for(int i=0;i<5;i++)for(int j=0;j<7;j++)
            if(font[c][i]&(1<<j))rect(x+i*scale,y+j*scale,scale,scale);
    }
}
static void center(int y,int scale,const char *s){
    while(scale>1 && width(s,scale)>124)scale--;
    text((126-width(s,scale))/2,y,scale,s);
}
static void bars(int x,int y,int q){
    for(int i=0;i<4;i++){
        int h=3*(i+1);
        if(q>25*i)rect(x+i*4,y+12-h,3,h);
        else rect(x+i*4,y+11,3,1);
    }
}
/* Compact double-height numerals keep even 255.255.255.255 on one line. */
static void big_ip(const char *ip,int y){
    static const unsigned char digits[][3]={
        {127,65,127},{66,127,64},{121,73,79},{73,73,127},{15,8,127},
        {79,73,121},{127,73,121},{1,1,127},{127,73,127},{79,73,127}};
    if(!strcmp(ip,"-")){center(y,2,"NO IP");return;}
    if(width(ip,2)<=124){center(y,2,ip);return;}
    int count=(int)strlen(ip);
    int x=(126-((count-3)*8+3*4-2))/2;
    for(;*ip;ip++){
        if(*ip=='.'){rect(x,y+12,2,2);x+=4;continue;}
        if(*ip<'0'||*ip>'9')return;
        for(int c=0;c<3;c++)for(int j=0;j<7;j++)
            if(digits[*ip-'0'][c]&(1<<j))rect(x+2*c,y+2*j,2,2);
        x+=8;
    }
}
static void zoom_icon(int x,int y){
    rect(x+1,y,9,1);rect(x+1,y+10,9,1);
    rect(x,y+1,1,9);rect(x+10,y+1,1,9);
    rect(x+3,y+5,5,1);rect(x+5,y+3,1,5);
}
static void pct(char out[8],int q) {
    if(q>=0&&q<=100)snprintf(out,8,"%d%%",q);else strcpy(out,"--");
}
static void right_text(int edge,int y,int scale,const char *str){
    text(edge-width(str,scale),y,scale,str);
}
static void arrow(int x,int y,int up){
    rect(x+3,y,1,7);
    for(int j=1;j<=3;j++){
        int h=up?y+j:y+6-j;
        pixel(x+3-j,h);pixel(x+3+j,h);
    }
}
/* SI bits/second. Use at most four large characters and round at boundaries. */
static void rate_label(const struct counters *c,int dir,char num[8],const char **unit){
    uint64_t b=c->bps[dir];
    *unit="kb/s";
    if(!c->valid){strcpy(num,"--");return;}
    if(b==0){strcpy(num,"0");return;}
    if(b<1000){strcpy(num,"<1");return;}
    if(b<999500){snprintf(num,8,"%u",(unsigned)((b+500)/1000));return;}
    *unit="Mb/s";
    uint64_t div=1000000;
    if(b>=999500000){div=1000000000;*unit="Gb/s";}
    if(b/div>=1000){strcpy(num,"999+");return;}
    unsigned t=(unsigned)((b+div/20)/(div/10));
    if(t<1000)snprintf(num,8,"%u.%u",t/10,t%10);
    else snprintf(num,8,"%u",(unsigned)((b+div/2)/div));
}
static void format_volume(char out[12],const struct counters *c,int dir){
    if(!c->when){strcpy(out,"--");return;}
    static const char *units[]={"B","KB","MB","GB","TB","PB","EB"};
    uint64_t b=c->bytes[dir],d=1;
    int j=0;
    while(j<6 && b/d>=1000){d*=1000;j++;}
    unsigned whole=(unsigned)(b/d);
    if(j && whole<100){
        unsigned tenths=(unsigned)((b%d)/(d/10));
        snprintf(out,12,"%u.%u%s",whole,tenths,units[j]);
    }else snprintf(out,12,"%u%s",whole,units[j]);
}
static const char *uplink(const struct status *s){
    return s->active==WLAN?"WI-FI":s->active==CELL?"MOBILE":"NO ROUTE";
}
static void draw_rate(const struct counters *c,int dir,int large){
    char num[8];const char *unit;
    rate_label(c,dir,num,&unit);
    if(!large){
        int x=dir?66:1;
        arrow(x,24,dir);
        right_text(x+34,24,1,num);
        text(x+37,24,1,unit);
    }else{
        int y=dir?40:16;
        arrow(1,y+4,dir);text(12,y+4,1,dir?"UP":"DOWN");
        right_text(95,y,2,num);
        text(101,y+6,1,unit);
    }
}
static void draw_bar(int x,int y,int w,int q){
    for(int i=0;i<w;i+=3)pixel(x+i,y+1);
    if(q>=0)rect(x,y,(w*q+50)/100,3);
}
static void draw_cpu(const struct status *s){
    char buf[40],p[8];pct(p,s->cpu[0].percent);
    text(1,16,2,p);
    if(s->mhz)snprintf(buf,sizeof buf,"%dMHz",s->mhz);else strcpy(buf,"--MHz");
    right_text(94,20,1,buf);
    if(s->cpu_temp!=-999)snprintf(buf,sizeof buf,"%d*C",s->cpu_temp);else strcpy(buf,"--");
    right_text(125,20,1,buf);
    for(int j=0;j<4;j++){
        int x=1+(j%2)*65,y=32+(j/2)*16;
        int q=s->cpu[j+1].percent;
        snprintf(buf,sizeof buf,"CPU%d",j);text(x,y,1,buf);
        pct(p,q);right_text(x+59,y,1,p);
        draw_bar(x,y+10,59,q);
    }
}
static void draw_memory(const struct status *s){
    char buf[52];
    if(!s->total){center(21,1,"MEMORY UNAVAILABLE");return;}
    uint64_t used=s->total-s->available;
    unsigned percent=(unsigned)((used*100+s->total/2)/s->total);
    snprintf(buf,sizeof buf,"%u%%",percent);
    text(1,16,2,buf);
    snprintf(buf,sizeof buf,"%u MiB TOTAL",(unsigned)(s->total/1024));
    right_text(125,20,1,buf);
    draw_bar(1,32,124,(int)percent);
    snprintf(buf,sizeof buf,"USED %u",(unsigned)(used/1024));text(1,40,1,buf);
    snprintf(buf,sizeof buf,"AVAIL %u",(unsigned)(s->available/1024));right_text(125,40,1,buf);
    if(s->disk){
        unsigned t=(unsigned)((s->disk_avail*10+(1ULL<<29))>>30);
        snprintf(buf,sizeof buf,"DISK FREE %u.%u GiB",t/10,t%10);
        center(54,1,buf);
    }else center(54,1,"DISK FREE --");
}
static void draw_totals(const struct status *s){
    char buf[12];
    right_text(78,15,1,"DOWN");right_text(125,15,1,"UP");
    for(int i=0;i<2;i++){
        int y=26+13*i;
        text(1,y,1,i?"SIM":"WI-FI");
        for(int dir=0;dir<2;dir++){
            format_volume(buf,&s->link[i?CELL:WLAN],dir);
            right_text(dir?125:78,y,1,buf);
        }
    }
    rect(1,50,124,1);center(54,1,"INTERFACE TOTALS");
}
static int wifi_channel(int f){
    if(f==2484)return 14;
    if(f>=2412 && f<=2472)return (f-2407)/5;
    if(f>5000 && f<5900)return (f-5000)/5;
    return 0;
}
static void paint(const struct status *st,enum page page,int button,int shift){
    ox=shift&1;oy=(shift>>1)&1;
    memset(image,0,sizeof image);
    char wifi[8],cell[8],temp[12],buf[52];
    pct(wifi,st->wifi_q);pct(cell,st->cell_q);
    if(st->temp!=-999)snprintf(temp,sizeof temp,"%d*C",st->temp);
    else strcpy(temp,"--");
    if(page==OVERVIEW){
        text(1,1,2,st->clock);
        bars(65,2,st->wifi_q);text(84,5,1,wifi);
        if(button)zoom_icon(114,3);
        rect(1,18,124,1);
        draw_rate(&st->link[st->active],0,0);
        draw_rate(&st->link[st->active],1,0);
        text(1,35,1,"WI-FI");text(33,35,1,st->wifi);
        text(1,44,1,"USB");text(33,44,1,st->usb);
        text(1,55,1,st->tech);text(21,55,1,st->state);
        if(st->cell_q>=0 && width(temp,1)<=23)text(76,55,1,cell);
        right_text(125,55,1,temp);
        return;
    }
    static const char *title[NPAGES]={"HOME","SPEED","CPU LOAD","RAM / STORAGE",
                                      "DATA USAGE","WI-FI","MOBILE","MODEM"};
    if(page==SPEED)snprintf(buf,sizeof buf,"SPEED  %s",uplink(st));
    else if(page==MOBILE && *st->carrier)snprintf(buf,sizeof buf,"MOBILE  %.8s",st->carrier);
    else if(page==WIFI && st->freq>0)snprintf(buf,sizeof buf,"WI-FI  %s",st->freq>=4900?"5 GHz":"2.4 GHz");
    else snprintf(buf,sizeof buf,"%s",title[page]);
    text(1,2,1,buf);
    snprintf(buf,sizeof buf,"%u/%u",page+1,NPAGES);right_text(125,2,1,buf);
    rect(1,12,124,1);
    switch(page){
    case SPEED:
        draw_rate(&st->link[st->active],0,1);
        draw_rate(&st->link[st->active],1,1);
        break;
    case PROCESSOR:draw_cpu(st);break;
    case MEMORY:draw_memory(st);break;
    case TRAFFIC:draw_totals(st);break;
    case WIFI:{
        int ch=wifi_channel(st->freq);
        if(st->wifi_q<0)center(16,2,!strcmp(st->wifi,"-")?"OFFLINE":"WI-FI");
        else if(ch){
            snprintf(buf,sizeof buf,"CH %d",ch);
            text(1,16,2,wifi);right_text(125,16,2,buf);
        }else center(16,2,wifi);
        big_ip(st->wifi,36);center(55,1,"WI-FI IP");break;
    }
    case MOBILE:
        if(!strcmp(st->state,"MISSING"))strcpy(buf,"NO SIM");
        else if(st->cell_q<0)snprintf(buf,sizeof buf,"%s",st->state);
        else snprintf(buf,sizeof buf,"%s %s",st->tech,cell);
        center(15,strlen(buf)<=7?3:2,buf);
        if(st->cell_q>=0){
            center(39,1,st->state);
            if(strcmp(st->mobile,"-"))center(53,1,st->mobile);
        }else center(46,1,!strcmp(st->state,"MISSING")?"CARD NOT DETECTED":"SIGNAL UNAVAILABLE");
        break;
    case DEVICE:
        center(15,3,st->clock);
        text(11,39,1,"UPTIME");text(85,39,1,"TEMP");
        text(1,48,strlen(st->uptime)<=5?2:1,st->uptime);
        right_text(125,48,2,temp);break;
    default:break;
    }
}
static uint8_t previous[1024];
static void transfer(int first){
    if(first){
        const uint8_t init[]={0xae,0x8d,0x10,0xd5,0x80,0xa8,63,0xd3,0,0x40,0x20,0,
          0xa1,0xc8,0xda,0x12,0x81,0x12,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0x2e,
          0x21,0,127,0x22,0,7};
        send_block(0,init,sizeof init);
        send_block(1,image,sizeof image);
        power_up();
    }else{
        for(int p=0;p<8 && !failed;p++){
            int k=p*128;
            /* A new address window costs ten octets. Skip wider unchanged
             * gaps, including the space between the download and upload rates. */
            for(int x=0;x<128 && !failed;){
                while(x<128 && previous[k+x]==image[k+x])x++;
                if(x==128)break;
                int l=x,r=x++;
                while(x<128 && x-r<=11){
                    if(previous[k+x]!=image[k+x])r=x;
                    x++;
                }
                const uint8_t window[]={0x21,l,r,0x22,p,p};
                send_block(0,window,sizeof window);
                send_block(1,image+k+l,r-l+1);
            }
        }
    }
    if(!failed)memcpy(previous,image,sizeof previous);
}

/* Use only this board's GPIO37 KEY_RESTART device. Never grab the PMIC
 * power key or a keyboard. Closing the descriptor releases the grab. */
static int grab_button(void){
    uint32_t spec[3]={0};
    int meta=open(DT "gpio-keys/button-restart/gpios",O_RDONLY|O_CLOEXEC);
    if(meta<0)return -1;
    ssize_t n=read(meta,spec,sizeof spec);
    close(meta);
    /* The GPIO keys driver reports logical press/release on both DTBs.
     * Accept the original active-low and corrected active-high flags only. */
    if(n!=(ssize_t)sizeof spec || ntohl(spec[1])!=37 || ntohl(spec[2])>1)return -1;
    int fd=open(KEYS,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return -1;
    char name[96]={0};uint8_t bits[(KEY_CNT+7)/8]={0};
    int clockid=CLOCK_MONOTONIC;
    if(ioctl(fd,EVIOCGNAME(sizeof name),name)<0 || strcmp(name,"GPIO Buttons") ||
       ioctl(fd,EVIOCGBIT(EV_KEY,sizeof bits),bits)<0)goto reject;
    for(int i=0;i<KEY_CNT;i++)
        if(((bits[i/8]>>(i%8))&1)!=(i==KEY_RESTART))goto reject;
    if(ioctl(fd,EVIOCSCLOCKID,&clockid)<0 || ioctl(fd,EVIOCGRAB,1)<0)goto reject;
    return fd;
reject:
    close(fd);return -1;
}
static void advance(struct view *v,uint64_t now) {
    v->page=(v->page+1)%NPAGES;
    v->expiry=v->page==OVERVIEW?0:now+TIMEOUT_US;
}
static void home(struct view *v){v->expiry=0;v->page=OVERVIEW;}
static void handle_key(struct view *v, const struct input_event *e){
    if(e->type==EV_SYN && e->code==SYN_DROPPED){v->pressed=0;return;}
    if(e->type!=EV_KEY || e->code!=KEY_RESTART)return;
    uint64_t ts=(uint64_t)e->time.tv_sec*SECOND+e->time.tv_usec;
    if(e->value==1 && !v->pressed){v->pressed=1;v->down=ts;}
    if(e->value==0 && v->pressed){
        v->pressed=0;
        if(ts-v->down<12000 || ts-v->down>1500000 || ts-v->last_press<140000){
            printf("Ignored button pulse, %llu ms\n",(unsigned long long)((ts-v->down)/1000));
            return;
        }
        v->last_press=ts;advance(v,ts);
        printf("Button: %s\n",page_names[v->page]);
    }
}
static int check_input(int fd,struct view *v){
    struct input_event ev[16];
    for(;;){
        ssize_t len=read(fd,ev,sizeof ev);
        if(len<0 && (errno==EAGAIN || errno==EINTR))return 0;
        if(len<=0)return -1;
        for(size_t i=0;i<(size_t)len/sizeof *ev;i++)handle_key(v,&ev[i]);
    }
}
static void preview(const struct status *st){
    const struct counters *c=&st->link[st->active];
    printf("clock=%s wifi=%s quality=%d band=%d usb=%s cell=%s %s cellQuality=%d temp=%d uptime=%s "
           "route=%s ready=%d rx=%"PRIu64" tx=%"PRIu64" down_bps=%"PRIu64" up_bps=%"PRIu64" "
           "cores=%d,%d,%d,%d cpu=%d mhz=%d cpuTemp=%d ramKiB=%"PRIu64" availableKiB=%"PRIu64" freeDisk=%"PRIu64"\n",
           st->clock,st->wifi,st->wifi_q,st->freq,st->usb,st->tech,st->state,st->cell_q,st->temp,st->uptime,
           uplink(st),c->valid,c->bytes[0],c->bytes[1],c->bps[0],c->bps[1],st->cpu[1].percent,
           st->cpu[2].percent,st->cpu[3].percent,st->cpu[4].percent,st->cpu[0].percent,st->mhz,
           st->cpu_temp,st->total,st->available,st->disk_avail);
    for(int k=0;k<NPAGES;k++){
        paint(st,k,1,0);
        for(unsigned i=0;i<sizeof image;i++)printf("%02x",image[i]);
        puts("");
    }
}
static uint64_t earlier(uint64_t a,uint64_t b){return a<b?a:b;}
static void check_view(struct view *v,uint64_t now){
    if(speed_test){speed_test=0;v->page=SPEED;v->expiry=now+40*SECOND;puts("Test: speed");}
    if(next_page){next_page=0;advance(v,now);printf("Control: %s\n",page_names[v->page]);}
    if(go_home){go_home=0;home(v);puts("Control: overview");}
    if(v->expiry && now>=v->expiry){home(v);puts("Timeout: overview");}
}
static int serve(void){
    if(claim()){
        if(lines>=0)close(lines);
        fputs("Board ID, serial port or idle GPIO check failed\n",stderr);
        return 1;
    }
    struct status st={0};struct view v={0};
    int button=-1,first=1;
    uint64_t net=0,clock=0,retry=0,stats=0;
    enum page displayed=NPAGES;
    int prior_button=-1,prior_shift=-1;
    while(!stop && !failed){
        uint64_t now=micros();
        if(now>=retry && button<0){
            button=grab_button();
            if(button>=0)puts("GPIO37 KEY_RESTART grabbed for OLED");
            else if(!retry)puts("Button not ready, retrying");
            retry=now+5*SECOND;
        }
        check_view(&v,now);
        int changed=v.page!=displayed;
        int shift=(int)((now/(60*SECOND))%4);
        int dirty=first||changed||button!=prior_button||shift!=prior_shift;
        if(changed && (v.page==SPEED || v.page==PROCESSOR))stats=earlier(stats,now+SECOND);
        if(now>=stats){
            enum link_id old=st.active;
            sample_net(&st);sample_cpu(&st);
            if(old!=st.active)net=0;
            stats=now+(v.page==SPEED?1:v.page==PROCESSOR?2:4)*SECOND;
            dirty=1;
        }
        if(now>=net){
            update_network(&st);
            net=now+(!strcmp(st.state,"WAITING")?5:15)*SECOND;
            dirty=1;
        }
        if(now>=clock){update_time(&st);clock=now+5*SECOND;dirty=1;}
        if(stop)break;
        if(dirty){
            if(v.page==MEMORY)sample_memory(&st);
            if(v.page==PROCESSOR)cpu_details(&st);
            paint(&st,v.page,button>=0,shift);
            transfer(first);
            if(first && !failed)puts("OLED overview sent, 0x3c, write only");
            first=0;displayed=v.page;prior_button=button;prior_shift=shift;
        }
        if(failed)break;
        uint64_t due=earlier(earlier(stats,net),clock);
        if(button<0)due=earlier(due,retry);
        if(v.expiry)due=earlier(due,v.expiry);
        now=micros();
        if(due<=now || next_page || go_home)continue;
        struct pollfd p={.fd=button,.events=POLLIN};
        int result=poll(&p,1,(int)earlier(1000,(due-now+999)/1000));
        if(result<0 && errno!=EINTR){failed=1;break;}
        if(result>0 && ((p.revents&(POLLERR|POLLHUP|POLLNVAL))||check_input(button,&v))){
            close(button);button=-1;v.pressed=0;home(&v);
            puts("Button disconnected");
        }
    }
    disconnect_bus();
    int bad=failed;
    failed=0;
    power_down();
    struct gpio_v2_line_config input={.flags=GPIO_V2_LINE_FLAG_INPUT};
    if(ioctl(lines,GPIO_V2_LINE_SET_CONFIG_IOCTL,&input))bad=1;
    close(lines);if(button>=0)close(button);
    return bad||failed;
}
#ifndef PANEL_TEST
int main(int argc,char **argv){
    tzset();
    setvbuf(stdout,NULL,_IOLBF,0);
    if(argc==2 && !strcmp(argv[1],"--check")){
        int fd=checked_chip();
        if(fd<0)return 1;
        close(fd);
        puts("HMUF02, disabled UART and free GPIO0/1 detected. Wiring and supply still need verification.");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--preview")){
        struct status st={0};
        sample_net(&st);sample_cpu(&st);
        update_network(&st);update_time(&st);sample_memory(&st);cpu_details(&st);
        usleep(600000);sample_net(&st);sample_cpu(&st);
        preview(&st);disconnect_bus();return 0;
    }
    if(argc!=2 || strcmp(argv[1],"--bc547")){
        puts("himi-panel --check | --preview | --bc547");
        puts("Only --bc547 drives GPIO. It requires two inverting NPN stages.");
        return argc==2 && !strcmp(argv[1],"--help") ? 0 : 64;
    }
    struct sigaction sa={.sa_handler=control};
    sigemptyset(&sa.sa_mask);
    const int sigs[]={SIGTERM,SIGINT,SIGHUP,SIGUSR1,SIGUSR2,SIGRTMIN};
    for(unsigned i=0;i<sizeof sigs/sizeof *sigs;i++)sigaction(sigs[i],&sa,NULL);
    return serve();
}
#endif
