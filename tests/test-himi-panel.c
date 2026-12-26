/* Host test. Mock the wire at the GPIO boundary, decode it as an OLED. */
#define PANEL_TEST
#define ioctl panel_ioctl
#include "himi-panel.c"
#include <stdarg.h>
#include <assert.h>
static int idle=3,active,packets,bit,bytes,left,right,page,on;
static unsigned char payload[1030],ram[1024];
static void got_packet(void){
    assert(active && bytes>2 && payload[0]==0x78 && bit==1);
    active=0; packets++;
    if(payload[1]==0){
        if(payload[2]==0xae){on=0;left=0;right=127;page=0;}
        else if(payload[2]==0x21){
            assert(bytes==8 && payload[5]==0x22 && payload[6]==payload[7]);
            left=payload[3];right=payload[4];page=payload[6];
            assert(page<8 && left<=right && right<128);
        }else{assert(payload[bytes-1]==0xaf);on=1;}
    }else{
        assert(payload[1]==0x40);
        assert(bytes==1026 || bytes-2==right-left+1);
        assert(128*page+left+bytes-2<=1024);
        memcpy(ram+128*page+left,payload+2,bytes-2);
    }
}
int panel_ioctl(int f,unsigned long op,...){
    va_list a;va_start(a,op);
    struct gpio_v2_line_values *v=va_arg(a,struct gpio_v2_line_values *);
    va_end(a);
    assert(f==-1 && op==GPIO_V2_LINE_SET_VALUES_IOCTL && v->mask==3);
    int next=3^v->bits;
    if(idle==3 && next==1){
        assert(!active);active=1;bit=bytes=0;
    }else if(idle==1 && next==3)got_packet();
    else if(!(idle&1) && (next&1)){
        assert(active && bytes<(int)sizeof payload);
        if(bit==8){assert(next==3);bytes++;bit=0;}
        else{
            if(bit==0)payload[bytes]=0;
            payload[bytes]=(payload[bytes]<<1)|(next>>1);
            bit++;
        }
    }
    idle=next;
    return 0;
}
static void key(struct view *v,int val,int t){
    struct input_event e={.type=EV_KEY,.code=KEY_RESTART,.value=val};
    e.time.tv_sec=t/1000;e.time.tv_usec=t%1000*1000;
    handle_key(v,&e);
}
static FILE *mock(const char *str){
    FILE *f=fmemopen((void *)str,strlen(str),"r");assert(f);return f;
}
static void test_sources(void){
    struct status s={0};
    char cell[IF_NAMESIZE]="wwan0";int found=0;
    FILE *f=mock("wwan0 00000000 11111111 0003 0 0 700 00000000\n"
                 "wlan0 00000000 22222222 0003 0 0 110 00000000\n"
                 "usb1 0005A8C0 00000000 0001 0 0 0 00FFFFFF\n");
    assert(route_for(f,0,cell,&found)==WLAN && found);fclose(f);
    f=mock("wwan2 00000000 11111111 0003 0 0 700 00000000\n");
    found=0;assert(route_for(f,0,cell,&found)==CELL && !strcmp(cell,"wwan2"));fclose(f);
    f=mock("00000000000000000000000000000000 00 00000000000000000000000000000000 00 fe800000000000000000000000000001 00000258 00000005 00000000 00000003 wlan0\n");
    found=0;assert(route_for(f,1,cell,&found)==WLAN && found);fclose(f);
    f=mock("usb0 00000000 00000000 0001 0 0 10 00000000\n"
           "wwan2 00000000 11111111 0003 0 0 100 00000000\n");
    found=0;assert(route_for(f,0,cell,&found)==CELL && found);fclose(f);
    found=0;assert(route_for(NULL,0,cell,&found)==NONE && !found);
    f=mock("  wlan0: 5000000000 5 0 0 0 0 0 0 9000 0 0\n  usb1: 888888 5 0 0 0 0 0 0 1111 0\n"
           "wwan2: 100 10 1 0 0 0 0 0 190 0\n tailscale0: 555 5 0 0 0 0 0 0 1111 0\n");
    parse_bytes(&s,f,cell,SECOND);fclose(f);
    assert(!s.link[WLAN].valid && s.link[CELL].bytes[0]==100 && !s.link[NONE].when);
    f=mock("wlan0: 5003125000 40 1 2 3 4 5 6 259000 17\nwwan2: 125 0 0 0 0 0 0 0 190 0\n");
    parse_bytes(&s,f,cell,3*SECOND);fclose(f);
    struct counters *w=&s.link[WLAN];char num[8];const char *unit;
    assert(w->valid && w->bps[0]==12500000 && w->bps[1]==1000000);
    assert(s.link[CELL].bps[0]==100 && !s.link[CELL].bps[1]);
    rate_label(w,0,num,&unit);assert(!strcmp(num,"12.5") && !strcmp(unit,"Mb/s"));
    rate_label(&s.link[CELL],0,num,&unit);assert(!strcmp(num,"<1"));
    sample_link(w,"wlan0",4*SECOND,30,40);assert(!w->valid);
    sample_link(w,"wlan0",6*SECOND,30,40);assert(w->valid && !w->bps[0] && !w->bps[1]);
    sample_link(w,"wlan0",50*SECOND,50,60);assert(!w->valid);
    sample_link(w,"wwan1",52*SECOND,70,80);assert(!w->valid);
    f=mock("cpu  10 0 10 70 10 0 0 0 0 0\ncpu0  0 0 10 90 0 0 0 0\nintr 0\n");
    parse_cpu(&s,f);fclose(f);assert(s.cpu[0].percent==-1);
    f=mock("cpu  30 0 15 140 15 0 0 0 0 0\ncpu0  5 0 55 140 0 0 0 0\nintr 0\n");
    parse_cpu(&s,f);fclose(f);
    assert(s.cpu[0].percent==25 && s.cpu[1].percent==50 && s.cpu[4].percent==-1);
    f=mock("MemTotal: 325036 kB\nMemFree: 12345 kB\nMemAvailable: 216236 kB\nSwapTotal: 0 kB\nSwapFree: 0 kB\n");
    parse_memory(&s,f);fclose(f);assert(s.total-s.available==108800);
    parse_memory(&s,NULL);assert(s.total==0);
    assert(wifi_channel(2437)==6 && wifi_channel(5180)==36);
}
int main(void){
    test_sources();
    struct view v={0};
    key(&v,1,2000);key(&v,2,2021);key(&v,0,2110);
    assert(v.page==SPEED && v.expiry==22110000);
    key(&v,1,2140);key(&v,0,2170);assert(v.page==SPEED);
    key(&v,1,3000);key(&v,0,5000);assert(v.page==SPEED);
    for(int i=0;i<NPAGES-1;i++){
        key(&v,1,6000+i*1000);key(&v,0,6100+i*1000);
        assert(v.page==(unsigned)(2+i)%NPAGES);
    }
    assert(v.page==OVERVIEW && !v.expiry);
    advance(&v,SECOND);check_view(&v,20999999);assert(v.page==SPEED);
    check_view(&v,21000000);assert(v.page==OVERVIEW && !v.expiry);
    struct status st={.clock="11:57",.wifi="192.0.2.101",.usb="198.51.100.9",
        .mobile="203.0.113.5",.uptime="100:50",.wifi_q=100,.freq=2412,.temp=51,.mhz=998,
        .cpu_temp=70,.total=325036,.available=205333,.disk=3500000000ULL,.disk_avail=2600000000ULL,
        .active=WLAN,.carrier="MOBILE OPERATOR"};
    for(int i=0;i<5;i++)st.cpu[i].percent=i?i*25:50;
    st.link[WLAN]=(struct counters){.when=1333,.bytes={3999999999,123456789},.valid=1,.bps={12300000,870000}};
    st.link[CELL]=(struct counters){.when=122,.bytes={1234,5678}};
    cellular_state(&st,11,0,1U<<14,99);
    assert(!strcmp(st.state,"CONNECTED") && !strcmp(st.tech,"4G") && st.cell_q==99);
    assert(21+width(st.state,1)<76 && 76+width("100%",1)<125-width("51*C",1));
    for(int i=0;i<NPAGES*2;i++){
        if(i==NPAGES){strcpy(st.wifi,"-");st.active=NONE;st.wifi_q=-1;cellular_state(&st,0,0,0,-1);}
        paint(&st,i%NPAGES,i<NPAGES,i<NPAGES?3:0);
        transfer(i==0);
        assert(on && !memcmp(ram,image,sizeof image) && idle==3 && !active && !failed);
        for(int col=0;col<128;col++)assert(!(image[896+col]&0x80));
        for(int row=0;row<8;row++)assert(!image[128*row+127]);
        int n=packets;
        transfer(0);assert(packets==n);
    }
    const char *cases[]={"WAITING","STARTING","LOCKED","OFF","STOPPING","STARTING","OFFLINE","SEARCHING","ON NET","STOPPING","CONNECTING","CONNECTED"};
    for(int k=0;k<12;k++){
        cellular_state(&st,k,0,1U<<5,44);assert(!strcmp(st.state,cases[k]));
        if(k==8)assert(!strcmp(st.tech,"3G"));
    }
    cellular_state(&st,-1,2,0,0);assert(!strcmp(st.state,"MISSING"));
    for(int k=0;k<120;k++){
        for(int i=0;i<9;i++)image[(17*k+i*i*11)%1024]^=(uint8_t)(k+1);
        transfer(0);assert(!memcmp(image,ram,sizeof ram));
    }
    power_down();assert(!on);
    puts("PASS: 8 pages, timing, button, uplink routes, counters/reset, CPU, RAM, LTE, sparse OLED transfers");
}
