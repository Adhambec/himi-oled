/* Build sample screens from deterministic data, without opening any devices. */
#define PANEL_TEST
#include "himi-panel.c"

int main(void) {
    struct status s = {
        .clock="12:48", .wifi="192.0.2.10", .usb="198.51.100.1",
        .mobile="203.0.113.7", .uptime="05:42", .wifi_q=83, .freq=2437,
        .temp=49, .mhz=998, .cpu_temp=52, .total=325632, .available=194560,
        .disk=3500000000ULL, .disk_avail=1760000000ULL,
        .active=CELL, .carrier="EXAMPLE"
    };
    int load[]={23,48,9,16,19};
    for(int i=0;i<5;i++)s.cpu[i].percent=load[i];
    s.link[WLAN]=(struct counters){.when=1,.bytes={235600000,41200000}};
    s.link[CELL]=(struct counters){.when=1,.bytes={2370000000ULL,120300000},
        .valid=1,.bps={16800000,3400000}};
    cellular_state(&s,11,0,1U<<14,76);
    preview(&s);
    return 0;
}
