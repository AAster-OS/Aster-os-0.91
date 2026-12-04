#include "kernel.h"

                                                               
                                       
                                             
                                            
                                                                  

#define PCI_CLASS_USB   0x0C03

                   
#define UHCI_CMD    0x00
#define UHCI_STS    0x02
#define UHCI_INTR   0x04
#define UHCI_FRNUM  0x06
#define UHCI_FLBASE 0x08
#define UHCI_PORTSC 0x10                            

#define UHCI_CMD_RS    0x01
#define UHCI_CMD_HCRESET 0x02
#define UHCI_STS_INT   0x01

                     
#define USB_REQ_GET_DESCRIPTOR 0x06
#define USB_REQ_SET_PROTOCOL   0x0B
#define USB_REQ_SET_IDLE       0x0A
#define USB_DT_DEVICE   0x01
#define USB_DT_CONFIG   0x02
#define USB_DT_HID      0x21
#define USB_DT_REPORT   0x22

                               
static u16 uhci_io = 0;
static int usb_found = 0;

static u32 pci_read(int bus, int dev, int fn, int reg) {
    outl(0xCF8, 0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    return inl(0xCFC);
}

static void pci_write(int bus, int dev, int fn, int reg, u32 v) {
    outl(0xCF8, 0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    outl(0xCFC, v);
}

                              
typedef struct {
    u32 link;
    u32 ctrl_sts;
    u32 token;
    u32 buffer;
} __attribute__((packed)) uhci_td_t;

                     
typedef struct {
    u32 head_link;
    u32 elem_link;
} __attribute__((packed)) uhci_qh_t;

static uhci_td_t td_pool[16] __attribute__((aligned(16)));
static uhci_qh_t qh_pool[4]  __attribute__((aligned(16)));
static u32 frame_list[1024]   __attribute__((aligned(4096)));
static u8  hid_buf[8]         __attribute__((aligned(4)));

                                   
static volatile int usb_dx, usb_dy, usb_btn;
static volatile int usb_mouse_ok;

                      
static void usb_delay(int ms) {
    u32 t = timer_ticks();
    while (timer_ticks() - t < (u32)ms/10 + 1) { }
}

                                      
static int uhci_control(u8 addr, u8 reqtype, u8 req, u16 val, u16 idx,
                         void *buf, int len) {
                      
    static u8 setup[8] __attribute__((aligned(4)));
    setup[0] = reqtype;
    setup[1] = req;
    setup[2] = val & 0xFF; setup[3] = val >> 8;
    setup[4] = idx & 0xFF; setup[5] = idx >> 8;
    setup[6] = len & 0xFF; setup[7] = len >> 8;

                    
    td_pool[0].link     = (u32)&td_pool[1] | 0x4;                  
    td_pool[0].ctrl_sts = (1<<23);             
    td_pool[0].token    = 0x00B40000u | addr;                     
    td_pool[0].buffer   = (u32)setup;

                                  
    int n_data = 0;
    if (buf && len > 0) {
        td_pool[1].link     = (u32)&td_pool[2] | 0x4;
        td_pool[1].ctrl_sts = (1<<23);
        td_pool[1].token    = 0x00690000u | ((u32)(len-1)<<21) | addr;         
        td_pool[1].buffer   = (u32)buf;
        n_data = 1;
    }

                                  
    int ti = n_data ? 2 : 1;
    td_pool[ti].link     = 1;                
    td_pool[ti].ctrl_sts = (1<<23);
    td_pool[ti].token    = 0x00E10000u | addr;                          
    td_pool[ti].buffer   = 0;

            
    qh_pool[0].head_link = 1;
    qh_pool[0].elem_link = (u32)&td_pool[0];

                         
    u32 t0 = timer_ticks();
    while (td_pool[ti].ctrl_sts & (1<<23)) {
        if (timer_ticks() - t0 > 100) return -1;
    }
    return (td_pool[ti].ctrl_sts & (1<<22)) ? -1 : 0;             
}

                                 
static int uhci_int_in(u8 addr, u8 ep, void *buf, int len) {
    td_pool[8].link     = 1;
    td_pool[8].ctrl_sts = (1<<23)|(1<<24);                   
    td_pool[8].token    = 0x00690000u | ((u32)(len-1)<<21) | ((u32)ep<<15) | addr;
    td_pool[8].buffer   = (u32)buf;

    u32 t0 = timer_ticks();
    while (td_pool[8].ctrl_sts & (1<<23)) {
        if (timer_ticks() - t0 > 50) return -1;
    }
    return (td_pool[8].ctrl_sts >> 21) & 0x7FF;
}

static int uhci_init(void) {
                          
    for (int bus = 0; bus < 4 && !uhci_io; bus++) {
        for (int dev = 0; dev < 32 && !uhci_io; dev++) {
            for (int fn = 0; fn < 8; fn++) {
                u32 id = pci_read(bus, dev, fn, 0);
                if (id == 0xFFFFFFFF) { if (!fn) break; continue; }
                u32 cls = pci_read(bus, dev, fn, 8) >> 8;
                if ((cls & 0xFFFF00) == 0x0C0300) {           
                    u32 bar4 = pci_read(bus, dev, fn, 0x20);
                    if (bar4 & 1) {
                        uhci_io = (u16)(bar4 & ~3u);
                        pci_write(bus, dev, fn, 4, 5);
                        break;
                    }
                }
            }
        }
    }
    if (!uhci_io) return 0;

               
    outw(uhci_io + UHCI_CMD, UHCI_CMD_HCRESET);
    usb_delay(50);
    outw(uhci_io + UHCI_CMD, 0);
    outw(uhci_io + UHCI_INTR, 0);
    outw(uhci_io + UHCI_STS, 0xFFFF);

                    
    for (int i = 0; i < 1024; i++) frame_list[i] = (u32)&qh_pool[0] | 0x2;
    qh_pool[0].head_link = 1;
    qh_pool[0].elem_link = 1;

    outl(uhci_io + UHCI_FLBASE, (u32)frame_list);
    outw(uhci_io + UHCI_FRNUM, 0);
    outw(uhci_io + UHCI_CMD, UHCI_CMD_RS);
    usb_delay(10);
    return 1;
}

static int uhci_find_mouse(void) {
                             
    for (int port = 0; port < 2; port++) {
        u16 sc = inw(uhci_io + UHCI_PORTSC + port*2);
        if (!(sc & 1)) continue;                     

                         
        outw(uhci_io + UHCI_PORTSC + port*2, sc | 0x200);
        usb_delay(50);
        outw(uhci_io + UHCI_PORTSC + port*2, sc & ~0x200u);
        usb_delay(10);
        outw(uhci_io + UHCI_PORTSC + port*2, sc | 0x4);             
        usb_delay(10);

                                            
        u8 dev_desc[18];
        memset(dev_desc, 0, sizeof(dev_desc));
        if (uhci_control(0, 0x80, USB_REQ_GET_DESCRIPTOR,
                         (USB_DT_DEVICE<<8), 0, dev_desc, 18) < 0) continue;

        u16 cls = dev_desc[4];
                                               
        if (cls != 0 && cls != 3) continue;

                                  
        u8 addr = (u8)(port + 1);
        if (uhci_control(0, 0x00, 5, addr, 0, 0, 0) < 0) continue;
        usb_delay(5);

                                   
        u8 cfg[64];
        memset(cfg, 0, sizeof(cfg));
        uhci_control(addr, 0x80, USB_REQ_GET_DESCRIPTOR,
                     (USB_DT_CONFIG<<8), 0, cfg, 64);

                               
        uhci_control(addr, 0x00, 9, cfg[5], 0, 0, 0);

                                                      
        uhci_control(addr, 0x21, USB_REQ_SET_PROTOCOL, 0, 0, 0, 0);
                          
        uhci_control(addr, 0x21, USB_REQ_SET_IDLE, 0, 0, 0, 0);

        usb_mouse_ok = 1;
        return addr;
    }
    return 0;
}

static int mouse_addr = 0;

void usb_mouse_poll(void) {
    if (!usb_mouse_ok || !mouse_addr) return;
    u8 buf[8];
    memset(buf, 0, sizeof(buf));
    int r = uhci_int_in((u8)mouse_addr, 1, buf, 4);
    if (r < 0) return;
                                                             
    usb_btn = buf[0] & 7;
    usb_dx  = (i8)buf[1];
    usb_dy  = (i8)buf[2];
}

void usb_get_mouse(int *dx, int *dy, int *btn) {
    *dx = usb_dx; *dy = usb_dy; *btn = usb_btn;
    usb_dx = usb_dy = 0;
}

int usb_mouse_present(void) { return usb_mouse_ok; }

void usb_init(void) {
    if (!uhci_init()) return;
    mouse_addr = uhci_find_mouse();
}
