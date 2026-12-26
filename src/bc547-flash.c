#define _GNU_SOURCE
#include "bc547-bus.h"

static void test_frame(void) {
    /* Keep the pump off until all of the display RAM has been initialized. */
    const uint8_t init[]={0xae,0x8d,0x10,0xd5,0x80,0xa8,63,0xd3,0,0x40,0x20,0,
        0xa1,0xc8,0xda,0x12,0x81,0x0a,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0x2e,
        0x21,0,127,0x22,0,7};
    send_block(0,init,sizeof init);
    uint8_t image[1024]={0};
    const uint8_t hi[]={127,8,8,8,127,0,65,65,127,65,65};
    for(unsigned x=0;x<sizeof hi;x++)
        for(int y=0;y<7;y++) if(hi[x]&(1<<y))
            for(int i=0;i<2;i++) for(int j=0;j<2;j++) {
                int row=25+2*y+j;
                image[128*(row/8)+53+2*x+i]|=1u<<(row%8);
            }
    send_block(1,image,sizeof image);
}
#ifndef BUS_TEST
int main(int argc,char **argv) {
    if(argc!=2) return 64;
    int seconds=!strcmp(argv[1],"--brief-bc547") ? 4 :
                !strcmp(argv[1],"--meter-bc547") ? 20 : 0;
    int leave_on=!strcmp(argv[1],"--on-bc547");
    int off_only=!strcmp(argv[1],"--off-bc547");
    if(!seconds && !leave_on && !off_only) return 64;
    signal(SIGINT,finish);signal(SIGHUP,finish);signal(SIGTERM,finish);
    if (claim()) {
        fputs("Board, UART, GPIO availability or idle check failed.\n",stderr);
        if(lines>=0)close(lines);
        return 1;
    }
    usleep(10000);
    if(!stop && !off_only) test_frame();
    if(!stop && !off_only && !failed) {
        power_up();
        for(int i=0;i<10*seconds && !stop && !failed;i++) usleep(100000);
    }
    int previous=failed;
    failed=0;
    /* After STOP both bases are low. The panel refreshes its own RAM. */
    if(!leave_on || previous || stop) power_down();
    struct gpio_v2_line_config input={.flags=GPIO_V2_LINE_FLAG_INPUT};
    if(ioctl(lines,GPIO_V2_LINE_SET_CONFIG_IOCTL,&input))failed=1;
    close(lines);
    if(previous||failed||stop){fputs("Test incomplete\n",stderr);return 1;}
    if (leave_on) puts("GPIO sent 0x3C HI, ON. Inputs restored. No ACK feedback.");
    else if (off_only) puts("GPIO sent 0x3C OFF. Inputs restored. No ACK feedback.");
    else printf("GPIO sent 0x3C HI, %d s, OFF. Inputs restored. No ACK feedback.\n",seconds);
    return 0;
}
#endif
