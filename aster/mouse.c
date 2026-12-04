#include "kernel.h"

                                                               
                                                         
                                                  
                                                                  

#define QN 64
static mouse_ev_t q[QN];
static volatile int qh, qt;
static int bw = 640, bh = 480;
static volatile int mx, my, mb;
static int ps2_ok;
static int usb_prev_btn, xhci_prev_btn;
static u8 cycle;
static u8 pkt[3];

                                           
#define PS2_DATA  0x60
#define PS2_STS   0x64
#define PS2_CMD   0x64

static void ps2_wait_w(void) {
    for (int i = 0; i < 100000; i++) if (!(inb(PS2_STS) & 2)) return;
}
static void ps2_wait_r(void) {
    for (int i = 0; i < 100000; i++) if (inb(PS2_STS) & 1) return;
}
static void ps2_cmd(u8 c) { ps2_wait_w(); outb(PS2_CMD, c); }
static void ps2_write(u8 v) { ps2_wait_w(); outb(PS2_DATA, v); }
static u8   ps2_read(void)  { ps2_wait_r(); return inb(PS2_DATA); }

static void mouse_write_cmd(u8 cmd) {
    ps2_cmd(0xD4);                              
    ps2_write(cmd);
    ps2_read();               
}

static void push_event(int x, int y, int b) {
    if (x < 0) x = 0; if (x > bw-1) x = bw-1;
    if (y < 0) y = 0; if (y > bh-1) y = bh-1;
    mx = x; my = y; mb = b;
    int n = (qh + 1) % QN;
    if (n != qt) { q[qh].x = mx; q[qh].y = my; q[qh].b = mb; qh = n; }
}

static void ps2_handler(regs_t *r) {
    (void)r;
    if (!(inb(PS2_STS) & 1)) return;
    u8 d = inb(PS2_DATA);
    if (cycle == 0 && !(d & 8)) return;                      
    pkt[cycle++] = d;
    if (cycle < 3) return;
    cycle = 0;

    int dx = pkt[1], dy = pkt[2];
    if (pkt[0] & 0x10) dx -= 256;
    if (pkt[0] & 0x20) dy -= 256;
    push_event(mx + dx, my - dy, pkt[0] & 7);
}

                                                   
void mouse_init(int w, int h) {
    bw = w; bh = h; mx = w/2; my = h/2;

                                      
    for (int i = 0; i < 16; i++) {
        if (!(inb(PS2_STS) & 1)) break;
        inb(PS2_DATA);
    }

                                   
    ps2_cmd(0x20);
    u8 cfg = ps2_read();

                                                            
    cfg |= 0x02;               
    cfg &= ~0x20;                                       
    ps2_cmd(0x60);
    ps2_write(cfg);

                              
    ps2_cmd(0xA8);

                         
    ps2_cmd(0xD4); ps2_write(0xFF);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 100000 && !(inb(PS2_STS)&1); j++) { }
        if (inb(PS2_STS) & 1) inb(PS2_DATA);
    }

                                             
    mouse_write_cmd(0xF6);                         
    mouse_write_cmd(0xF3);                                                         
    ps2_cmd(0xD4); ps2_write(200); ps2_read();
    mouse_write_cmd(0xE8);                       
    ps2_cmd(0xD4); ps2_write(0x02); ps2_read();
    mouse_write_cmd(0xF4);               

    irq_install_handler(12, ps2_handler);

                              
    u8 mask = inb(0xA1);
    mask &= ~(1 << 4);                                   
    outb(0xA1, mask);

    ps2_ok = 1;
                                                                 
}

                                          
int mouse_poll(mouse_ev_t *e) {
                                                  
    if (usb_mouse_present()) {
        int dx, dy, btn;
        usb_mouse_poll();
        usb_get_mouse(&dx, &dy, &btn);
        if (dx || dy || btn != usb_prev_btn) push_event(mx+dx, my-dy, btn);
        usb_prev_btn = btn;
    }
                                                                             
    if (xhci_mouse_present()) {
        xhci_poll();
        int dx, dy, btn;
        xhci_get_mouse(&dx, &dy, &btn);
        if (dx || dy || btn != xhci_prev_btn) push_event(mx+dx, my-dy, btn);
        xhci_prev_btn = btn;
    }
    if (qh == qt) return 0;
    *e = q[qt];
    qt = (qt + 1) % QN;
    return 1;
}

int mouse_present(void) { return 1; }                       
