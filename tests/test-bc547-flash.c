/* Host-only waveform check. All GPIO operations are intercepted. */
#define BUS_TEST
#define ioctl gpio_stub
#include "bc547-flash.c"
#include <assert.h>
#include <stdarg.h>
static int prev=3,nbit,nbytes,active,frames,lights;
static unsigned char packet[1040];
int gpio_stub(int fd,unsigned long op,...){
    assert(fd==-1 && op==GPIO_V2_LINE_SET_VALUES_IOCTL);
    va_list a; va_start(a,op);
    struct gpio_v2_line_values *v=va_arg(a,struct gpio_v2_line_values *);
    va_end(a);
    assert(v->mask==3);
    int raw=3^v->bits, scl=raw&1,sda=(raw>>1)&1;
    if(prev==3 && raw==1){assert(!active);active=1;nbit=nbytes=0;}
    else if(prev==1 && raw==3){
        assert(active && nbit==1 && nbytes>=3 && packet[0]==0x78);active=0;
        if(frames==0)assert(packet[1]==0 && packet[2]==0xae);
        if(frames==1){
           assert(nbytes==1026 && packet[1]==0x40);
           for(int j=2;j<nbytes;j++)lights+=__builtin_popcount(packet[j]);
           assert(lights>0 && lights<200);
        }
        if(frames==2)assert(packet[nbytes-1]==0xaf);
        if(frames==3)assert(packet[2]==0xae && packet[nbytes-1]==0x10);
        frames++;
    }else if(!(prev&1)&&scl){
        assert(active);
        if(nbit==8){assert(sda==1);nbytes++;nbit=0;}
        else {if(!nbit)packet[nbytes]=0;packet[nbytes]=(packet[nbytes]<<1)|sda;nbit++;}
    }
    prev=raw;return 0;
}
int main(void){
    test_frame(); power_up();
    assert(frames==3 && !active && !failed && prev==3);
    power_down();
    assert(frames==4 && !active && !failed && prev==3);
    printf("PASS GPIO0=SCL GPIO1=SDA inverted: %d packets, 0x3c, 1024 bytes, %d/8192 pixels, ON then OFF\n",frames,lights);
}
