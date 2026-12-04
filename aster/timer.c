#include "kernel.h"

static volatile u32 ticks;
static u32 freq;

static void timer_handler(regs_t *r) { (void)r; ticks++; }

void timer_init(u32 hz) {
    freq = hz;
    u32 div = 1193180 / hz;
    outb(0x43, 0x36);
    outb(0x40, div & 0xFF);
    outb(0x40, (div >> 8) & 0xFF);
    irq_install_handler(0, timer_handler);
}

u32 timer_ticks(void) { return ticks; }
u32 timer_hz(void) { return freq; }
