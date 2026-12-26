/* Write-only SSD1306 driver for HMUF02.
 * Both BC547B bases MUST have 10k series resistors. No direct I2C wiring.
 * GPIO0 / TX1 sinks SCL via Q1, GPIO1 / RX1 sinks SDA via Q2.
 * A high GPIO drives its collector LOW. Neither ACK nor stretching is visible.
 */
#pragma once
#include <fcntl.h>
#include <linux/gpio.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum { CLOCK_BASE = 1, DATA_BASE = 2, BOTH_BASES = 3 };
static int lines = -1, failed;
static volatile sig_atomic_t stop;
static void finish(int sig) { (void)sig; stop = 1; }
static int dt_is(const char *name, const char *expected) {
    char s[128];
    int f = open(name, O_RDONLY|O_CLOEXEC);
    if (f < 0) return 0;
    ssize_t n = read(f,s,sizeof s);
    close(f);
    return n == (ssize_t)strlen(expected)+1 && !memcmp(s,expected,n);
}
/* The same checks apply to an offline preflight and the real line request.
 * The installer separately binds autostart to the local device. */
static int checked_chip(void) {
    if (!dt_is("/sys/firmware/devicetree/base/model","HMUF02 4G Modem Stick")) {
        fputs("Expected HMUF02 4G Modem Stick. GPIO untouched.\n", stderr);
        return -1;
    }
    if (!dt_is("/sys/firmware/devicetree/base/soc@0/serial@78af000/status","disabled")) {
        fputs("UART is missing or enabled. GPIO untouched.\n", stderr);
        return -1;
    }
    int chip = open("/dev/gpiochip0",O_RDONLY|O_CLOEXEC);
    if (chip < 0) { perror("/dev/gpiochip0"); return -1; }
    struct gpiochip_info info={0};
    if (ioctl(chip,GPIO_GET_CHIPINFO_IOCTL,&info) || info.lines!=122 ||
        strcmp(info.label,"1000000.pinctrl")) {
        fputs("Unexpected GPIO controller.\n", stderr);
        close(chip);
        return -1;
    }
    for (unsigned i=0; i<2; ++i) {
        struct gpio_v2_line_info li={.offset=i};
        if (ioctl(chip,GPIO_V2_GET_LINEINFO_IOCTL,&li) || (li.flags & GPIO_V2_LINE_FLAG_USED)) {
            fprintf(stderr, "GPIO%u busy or GPIO v2 unavailable.\n", i);
            close(chip);
            return -1;
        }
    }
    return chip;
}
static int claim(void) {
    int chip=checked_chip();
    if (chip < 0) return -1;
    struct gpio_v2_line_request req={
        .offsets={0,1},.consumer="himi-bc547",.num_lines=2,
        .config.flags=GPIO_V2_LINE_FLAG_INPUT
    };
    if (!ioctl(chip,GPIO_V2_GET_LINE_IOCTL,&req))
        lines=req.fd;
    close(chip);
    if (lines<0) return -1;
    struct gpio_v2_line_values pins={.mask=BOTH_BASES};
    if (ioctl(lines,GPIO_V2_LINE_GET_VALUES_IOCTL,&pins) || pins.bits) return -1;
    struct gpio_v2_line_config c={.flags=GPIO_V2_LINE_FLAG_OUTPUT,.num_attrs=1};
    c.attrs[0].attr.id=GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    c.attrs[0].attr.values=0;
    c.attrs[0].mask=BOTH_BASES;
    return ioctl(lines,GPIO_V2_LINE_SET_CONFIG_IOCTL,&c);
}
static uint64_t micros(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000+t.tv_nsec/1000;
}
static void drive(int bases) {
    if (failed) return;
    struct gpio_v2_line_values v={.mask=BOTH_BASES,.bits=(unsigned)bases};
    if (ioctl(lines,GPIO_V2_LINE_SET_VALUES_IOCTL,&v)) {failed=1;return;}
    uint64_t end=micros()+11;
    while(micros()<end) {}
}
static void octet(uint8_t b) {
    for(int i=7;i>=0;i--){
        int s=(b&(1u<<i)) ? 0 : DATA_BASE;
        drive(CLOCK_BASE|s); drive(s); drive(CLOCK_BASE|s);
    }
    drive(CLOCK_BASE); drive(0); drive(CLOCK_BASE); /* release SDA on ninth clock */
}
static void send_block(int data,const uint8_t *p,size_t n) {
    drive(0); drive(DATA_BASE); drive(BOTH_BASES);
    octet(0x78); octet(data ? 0x40 : 0);
    for(size_t k=0;k<n && !failed;k++) octet(p[k]);
    drive(BOTH_BASES); drive(DATA_BASE); drive(0);
}
static void power_down(void) {
    const uint8_t off[]={0xae,0x8d,0x10};
    send_block(0,off,sizeof off);
    usleep(105000);
}
static void power_up(void) {
    const uint8_t on[]={0x8d,0x14,0xaf};
    send_block(0,on,sizeof on);
}
