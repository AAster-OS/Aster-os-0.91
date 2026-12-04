#include "kernel.h"

                                                               
                                                             
                                

                                                                   
                                                                   
                                                                  

#define MAXSLOTS 8
#define CMD_RING_SZ  16
#define EVT_RING_SZ  64
#define EP0_RING_SZ  16
#define INT_RING_SZ  16

                                                                    

typedef struct { u32 lo, hi; u32 status; u32 control; } __attribute__((packed, aligned(16))) trb_t;

typedef struct {
    u32 route_speed;                                             
    u32 misc;                                                                    
    u32 tt;
    u32 state;                                                          
} __attribute__((packed)) slot_ctx_t;

typedef struct {
    u32 info;                                            
    u32 info2;                                              
    u32 deq_lo, deq_hi;                          
    u32 tx_info;
} __attribute__((packed)) ep_ctx_t;

typedef struct {
    u32 drop_flags, add_flags;
    u32 rsvd[5];
    slot_ctx_t slot;
    ep_ctx_t   ep[31];
} __attribute__((packed, aligned(64))) input_ctx_t;

typedef struct {
    slot_ctx_t slot;
    ep_ctx_t   ep[31];
} __attribute__((packed, aligned(64))) device_ctx_t;

                                           
static volatile u8 *xhci_base;
static volatile u32 *xhci_op;                              
static volatile u32 *xhci_rt;                          
static volatile u32 *xhci_db;                       
static u32 xhci_max_slots, xhci_max_ports;

#define CAPLEN   (xhci_base[0])
#define HCIVER   (*(volatile u16*)(xhci_base+2))

static u32 mmio_r32(volatile void *a) { return *(volatile u32*)a; }
static void mmio_w32(volatile void *a, u32 v) { *(volatile u32*)a = v; }
static u64 mmio_r64(volatile void *a) {
    volatile u32 *p = (volatile u32*)a;
    return (u64)p[0] | ((u64)p[1] << 32);
}
static void mmio_w64(volatile void *a, u64 v) {
    volatile u32 *p = (volatile u32*)a;
    p[0] = (u32)(v & 0xFFFFFFFFu);
    p[1] = (u32)(v >> 32);
}

                                                            
static trb_t cmd_ring[CMD_RING_SZ]   __attribute__((aligned(64)));
static trb_t evt_ring[EVT_RING_SZ]   __attribute__((aligned(64)));
static trb_t ep0_ring[EP0_RING_SZ]   __attribute__((aligned(64)));
static trb_t int_ring[INT_RING_SZ]   __attribute__((aligned(64)));
static u64   erst[1]                 __attribute__((aligned(64)));                                

static u8  dcbaa_mem[2048 + 64]      __attribute__((aligned(64)));                                         
static u64 *dcbaa;
static device_ctx_t dev_ctx[MAXSLOTS] __attribute__((aligned(64)));
static input_ctx_t  in_ctx            __attribute__((aligned(64)));

static int cmd_enq, cmd_cycle = 1;
static int evt_deq, evt_cycle = 1;
static int ep0_enq, ep0_cycle = 1;
static int int_enq, int_cycle = 1;

static int hid_slot = 0;
static int hid_is_mouse = 0, hid_is_kbd = 0;
static u8  hid_ep_mouse = 0, hid_ep_kbd = 0;

static u8 mouse_report[8] __attribute__((aligned(16)));
static u8 kbd_report[8]   __attribute__((aligned(16)));
static volatile int mdx, mdy, mbtn;
static volatile int kbd_report_valid;
static volatile int mouse_report_pending;

                               
static u32 pci_read(int bus,int dev,int fn,int reg){
    outl(0xCF8,0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    return inl(0xCFC);
}
static void pci_write(int bus,int dev,int fn,int reg,u32 v){
    outl(0xCF8,0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    outl(0xCFC,v);
}

static void xdelay(int ms) {
    u32 t = timer_ticks();
    while (timer_ticks() - t < (u32)(ms/10)+1) { }
}

                                                                    
static int xhci_find_pci(void) {
    for (int bus=0; bus<4; bus++)
    for (int dev=0; dev<32; dev++)
    for (int fn=0; fn<8; fn++) {
        u32 id = pci_read(bus,dev,fn,0);
        if (id==0xFFFFFFFFu){ if(!fn) break; continue; }
        u32 cls = pci_read(bus,dev,fn,8) >> 8;
        if ((cls & 0xFFFFFF) == 0x0C0330) {                                  
            u32 bar0 = pci_read(bus,dev,fn,0x10);
            u32 bar1 = pci_read(bus,dev,fn,0x14);
            u64 phys = (bar0 & ~0xFu);
            if ((bar0 & 0x6) == 0x4) phys |= ((u64)bar1 << 32);                  
            pci_write(bus,dev,fn,4, pci_read(bus,dev,fn,4) | 0x06);                        
            xhci_base = (volatile u8*)(u32)phys;                                     
            return 1;
        }
    }
    return 0;
}

                                                                 
static void xhci_bios_handoff(void) {
    u32 hccp1 = *(volatile u32*)(xhci_base + 0x10 + 4*4);                                                                                                
    (void)hccp1;
                                                                                         
                                                                                            
                                                                                                    
}

                                                
static void ring_push(trb_t *ring, int *enq, int *cycle, int sz, u32 lo, u32 hi, u32 status, u32 control) {
    ring[*enq].lo = lo; ring[*enq].hi = hi; ring[*enq].status = status;
    ring[*enq].control = control | (*cycle);
    (*enq)++;
    if (*enq == sz - 1) {
                                                   
        ring[*enq].lo = (u32)(u32)(ring);
        ring[*enq].hi = 0;
        ring[*enq].status = 0;
        ring[*enq].control = (6u<<10)                     | (1u<<1)                    | (*cycle);
        *enq = 0;
        *cycle ^= 1;
    }
}

static void ring_doorbell(int slot, int target) {
    xhci_db[slot] = (u32)target;
}

                                                                            
static int xhci_wait_event(trb_t *out, int trb_type_filter, u32 timeout_ms) {
    u32 t0 = timer_ticks();
    while (timer_ticks() - t0 < (u32)(timeout_ms/10)+1) {
        trb_t *e = &evt_ring[evt_deq];
        if ((e->control & 1) == (u32)evt_cycle) {
            int type = (e->control >> 10) & 0x3F;
            *out = *e;
            evt_deq++;
            if (evt_deq == EVT_RING_SZ) { evt_deq = 0; evt_cycle ^= 1; }
                                
            mmio_w64(&xhci_rt[(0x20/4)+(0*8)], (u32)&evt_ring[evt_deq] | 8);
            if (!trb_type_filter || type == trb_type_filter) return type;
            continue;
        }
    }
    return -1;
}

static int xhci_cmd(u32 lo, u32 hi, u32 status, u32 control, trb_t *result) {
    trb_t *cmd_trb = &cmd_ring[cmd_enq];
    ring_push(cmd_ring, &cmd_enq, &cmd_cycle, CMD_RING_SZ, lo, hi, status, control);
    ring_doorbell(0, 0);
    u32 t0 = timer_ticks();
    while (timer_ticks() - t0 < 50) {
        trb_t *e = &evt_ring[evt_deq];
        if ((e->control & 1) == (u32)evt_cycle) {
            int type = (e->control >> 10) & 0x3F;
            if (type == 33                               ) {
                if (result) *result = *e;
                evt_deq++;
                if (evt_deq == EVT_RING_SZ) { evt_deq = 0; evt_cycle ^= 1; }
                mmio_w64((volatile void*)((u8*)xhci_rt+0x20), (u32)&evt_ring[evt_deq] | 8);
                (void)cmd_trb;
                return (int)((e->status >> 24) & 0xFF);                       
            }
            evt_deq++;
            if (evt_deq == EVT_RING_SZ) { evt_deq = 0; evt_cycle ^= 1; }
        }
    }
    return -1;
}

                                                                              
static u8 ctrl_buf[256] __attribute__((aligned(16)));

static int ep0_control(u32 slot, u8 reqtype, u8 req, u16 val, u16 idx,
                       u16 len, int data_in) {
                   
    u32 setup_lo = (u32)reqtype | ((u32)req<<8) | ((u32)val<<16);
    u32 setup_hi = (u32)idx | ((u32)len<<16);
    u32 trt = len ? (data_in ? 3u : 2u) : 0u;
    ring_push(ep0_ring, &ep0_enq, &ep0_cycle, EP0_RING_SZ,
              setup_lo, setup_hi, 8, (2u<<10)|(1u<<6)|(trt<<16));                  
    if (len) {
        u32 dir = data_in ? (1u<<16) : 0;
        ring_push(ep0_ring, &ep0_enq, &ep0_cycle, EP0_RING_SZ,
                  (u32)ctrl_buf, 0, len, (3u<<10)|(1u<<5)|dir);                 
    }
                                                                                  
    u32 status_in = (!len || !data_in) ? (1u<<16) : 0;
    ring_push(ep0_ring, &ep0_enq, &ep0_cycle, EP0_RING_SZ,
              0,0,0, (4u<<10)|(1u<<5)|status_in);

    ring_doorbell((int)slot, 1);                   

    trb_t ev;
    int type = xhci_wait_event(&ev, 32                     , 200);
    if (type != 32) return -1;
    return (int)((ev.status >> 24) & 0xFF);
}

                                                     
static int xhci_hw_init(void) {
    u8 caplen = xhci_base[0];
    xhci_op = (volatile u32*)(xhci_base + caplen);
    u32 hcsparams1 = *(volatile u32*)(xhci_base + 4);
    xhci_max_slots = hcsparams1 & 0xFF;
    xhci_max_ports = (hcsparams1 >> 24) & 0xFF;
    if (xhci_max_slots > MAXSLOTS) xhci_max_slots = MAXSLOTS;

    u32 dboff = *(volatile u32*)(xhci_base + 0x14) & ~3u;
    u32 rtsoff = *(volatile u32*)(xhci_base + 0x18) & ~0x1Fu;
    xhci_db = (volatile u32*)(xhci_base + dboff);
    xhci_rt = (volatile u32*)(xhci_base + rtsoff);

                                  
    xhci_op[0] &= ~1u;                                    
    u32 t0 = timer_ticks();
    while (!(xhci_op[1] & 1) && timer_ticks()-t0 < 100) { }                     
    xhci_op[0] |= (1u<<1);                           
    t0 = timer_ticks();
    while ((xhci_op[0] & (1u<<1)) && timer_ticks()-t0 < 200) { }
    t0 = timer_ticks();
    while ((xhci_op[1] & (1u<<11)) && timer_ticks()-t0 < 200) { }           

               
    dcbaa = (u64*)(((u32)dcbaa_mem + 63) & ~63u);
    for (u32 i = 0; i <= xhci_max_slots; i++) dcbaa[i] = 0;
    for (u32 i = 1; i <= xhci_max_slots; i++) dcbaa[i] = (u32)&dev_ctx[i-1];

    mmio_w32((volatile void*)((u8*)xhci_op+0x38), xhci_max_slots);                        
    mmio_w64((volatile void*)((u8*)xhci_op+0x30), (u32)dcbaa);                 

                      
    for (int i=0;i<CMD_RING_SZ;i++){cmd_ring[i].lo=0;cmd_ring[i].hi=0;cmd_ring[i].status=0;cmd_ring[i].control=0;}
    cmd_enq = 0; cmd_cycle = 1;
    mmio_w64((volatile void*)((u8*)xhci_op+0x18), ((u32)cmd_ring) | 1);                  

                    
    for (int i=0;i<EVT_RING_SZ;i++){evt_ring[i].lo=0;evt_ring[i].hi=0;evt_ring[i].status=0;evt_ring[i].control=0;}
    evt_deq = 0; evt_cycle = 1;
    erst[0] = (u32)evt_ring | ((u64)EVT_RING_SZ << 32);
    mmio_w32((volatile void*)((u8*)xhci_rt+0x28), 1);                              
    mmio_w64((volatile void*)((u8*)xhci_rt+0x30), (u32)erst);                    
    mmio_w64((volatile void*)((u8*)xhci_rt+0x38), (u32)evt_ring|8);            

                              
    xhci_op[0] |= 1u;              
    xdelay(10);
    return 1;
}

static int xhci_enable_slot(void) {
    trb_t res;
    ring_push(cmd_ring, &cmd_enq, &cmd_cycle, CMD_RING_SZ, 0,0,0, (9u<<10));                  
    ring_doorbell(0,0);
    u32 t0 = timer_ticks();
    while (timer_ticks()-t0 < 50) {
        trb_t *e = &evt_ring[evt_deq];
        if ((e->control & 1) == (u32)evt_cycle) {
            int type = (e->control>>10)&0x3F;
            res = *e;
            evt_deq++; if (evt_deq==EVT_RING_SZ){evt_deq=0;evt_cycle^=1;}
            mmio_w64((volatile void*)((u8*)xhci_rt+0x38), (u32)&evt_ring[evt_deq]|8);
            if (type == 33) return (int)((res.control>>24)&0xFF);
        }
    }
    return 0;
}

                                                                       
static int xhci_address_device(int slot, int port, int speed) {
    memset(&in_ctx, 0, sizeof(in_ctx));
    in_ctx.add_flags = 0x3;                            
    in_ctx.slot.route_speed = ((u32)speed << 20);
    in_ctx.slot.misc = (1u<<27) | ((u32)port << 16);                                        
    int max_pkt = (speed >= 4) ? 512 : (speed==3?64:8);                                     
    in_ctx.ep[0].info2 = (4u<<3) | ((u32)max_pkt<<16);                           
    in_ctx.ep[0].deq_lo = (u32)ep0_ring | 1;                         
    in_ctx.ep[0].tx_info = 8 << 16;

    int cc = xhci_cmd((u32)&in_ctx, 0, 0, (11u<<10)|((u32)slot<<24), 0);                     
    return cc == 1;               
}

                                                                          
static int xhci_probe_ports(void) {
    for (u32 port = 1; port <= xhci_max_ports; port++) {
        volatile u32 *portsc = (volatile u32*)((u8*)xhci_op + 0x400 + (port-1)*0x10);
        u32 sc = *portsc;
        if (!(sc & 1)) continue;                                        

                         
        *portsc = (sc & 0x0E00C3E0u) | (1u<<4);                                             
        xdelay(50);
        u32 t0 = timer_ticks();
        while (!((*portsc) & (1u<<21)) && timer_ticks()-t0<50) { }          
        *portsc |= (1u<<21);                

        sc = *portsc;
        int speed = (sc >> 10) & 0xF;

        int slot = xhci_enable_slot();
        if (!slot) continue;

        for (int i=0;i<EP0_RING_SZ;i++){ep0_ring[i].lo=0;ep0_ring[i].hi=0;ep0_ring[i].status=0;ep0_ring[i].control=0;}
        ep0_enq=0; ep0_cycle=1;

        if (!xhci_address_device(slot, (int)port, speed)) continue;

                                                                          
        if (ep0_control((u32)slot, 0x80, 6, (1<<8), 0, 8, 1) != 1) continue;
        if (ep0_control((u32)slot, 0x80, 6, (1<<8), 0, 18, 1) != 1) continue;

        u8 dev_class = ctrl_buf[4];

                                                                               
        if (ep0_control((u32)slot, 0x80, 6, (2<<8), 0, 9, 1) != 1) continue;
        u16 total_len = (u16)(ctrl_buf[2] | (ctrl_buf[3]<<8));
        if (total_len > 250) total_len = 250;
        if (ep0_control((u32)slot, 0x80, 6, (2<<8), 0, total_len, 1) != 1) continue;

                                                                       
        int found_hid = 0, is_mouse = 0;
        u8 ep_addr = 0, ep_interval = 0;
        u16 ep_maxpkt = 8;
        for (int i = 0; i + 2 < total_len; ) {
            u8 len = ctrl_buf[i], dtype = ctrl_buf[i+1];
            if (len == 0) break;
            if (dtype == 4 && i+8 <= total_len) {                                      
                u8 ifcls = ctrl_buf[i+5], ifsub = ctrl_buf[i+6], ifproto = ctrl_buf[i+7];
                                                                             
                                                                           
                if (ifcls == 3 && ifproto == 2) { found_hid = 1; is_mouse = 1; (void)ifsub; }
                else found_hid = 0;
            }
            if (dtype == 5 && found_hid && i+7 <= total_len) {                          
                u8 addr = ctrl_buf[i+2];
                if (addr & 0x80) {                    
                    ep_addr = addr;
                    ep_maxpkt = (u16)(ctrl_buf[i+4] | (ctrl_buf[i+5]<<8));
                    ep_interval = ctrl_buf[i+6];
                    break;
                }
            }
            i += len;
        }
        if (!ep_addr) continue;
        (void)dev_class;

                               
        if (ep0_control((u32)slot, 0x00, 9, ctrl_buf[5], 0, 0, 0) != 1) continue;                        
                                                
        if (ep0_control((u32)slot, 0x21, 0x0B, 0, 0, 0, 0) != 1) continue;

                                                                                
        int dci = ((ep_addr & 0xF) * 2) + 1;                           
        memset(&in_ctx, 0, sizeof(in_ctx));
        in_ctx.add_flags = (1u<<0) | (1u<<(u32)dci);
        in_ctx.slot = ((device_ctx_t*)&dev_ctx[slot-1])->slot;
        in_ctx.slot.misc = (in_ctx.slot.misc & ~(0x1Fu<<27)) | ((u32)dci<<27);
        for (int i=0;i<INT_RING_SZ;i++){int_ring[i].lo=0;int_ring[i].hi=0;int_ring[i].status=0;int_ring[i].control=0;}
        int_enq=0; int_cycle=1;
        in_ctx.ep[dci-1].info = (u32)ep_interval << 16;
        in_ctx.ep[dci-1].info2 = (3u<<3) | ((u32)ep_maxpkt<<16);                                                                       
        in_ctx.ep[dci-1].info2 = (7u<<3) | ((u32)ep_maxpkt<<16);                       
        in_ctx.ep[dci-1].deq_lo = (u32)int_ring | 1;
        in_ctx.ep[dci-1].tx_info = (u32)ep_maxpkt << 16;

        int cc = xhci_cmd((u32)&in_ctx, 0, 0, (12u<<10)|((u32)slot<<24), 0);                         
        if (cc != 1) continue;

                                                                          
        ring_push(int_ring, &int_enq, &int_cycle, INT_RING_SZ,
                  (u32)(is_mouse ? (void*)mouse_report : (void*)kbd_report), 0, 8,
                  (1u<<10)|(1u<<5));                      
        ring_doorbell(slot, dci);

        hid_slot = slot;
        if (is_mouse) { hid_is_mouse = 1; hid_ep_mouse = (u8)dci; }
        else          { hid_is_kbd  = 1; hid_ep_kbd  = (u8)dci; }

        return 1;                                                                        
    }
    return 0;
}

void xhci_init(void) {
    if (!xhci_find_pci()) return;
    xhci_bios_handoff();
    if (!xhci_hw_init()) return;
    xhci_probe_ports();
}

                                                                            
void xhci_poll(void) {
    if (!hid_slot) return;
    trb_t *e = &evt_ring[evt_deq];
    if ((e->control & 1) != (u32)evt_cycle) return;
    int type = (e->control >> 10) & 0x3F;
    if (type == 32) {                                                                   
        u32 buf_addr = e->lo;
        if (hid_is_mouse && buf_addr == (u32)mouse_report) {
            mbtn = mouse_report[0] & 7;
            mdx += (i8)mouse_report[1];
            mdy += (i8)mouse_report[2];
                                                                       
            ring_push(int_ring, &int_enq, &int_cycle, INT_RING_SZ,
                      (u32)mouse_report, 0, 8, (1u<<10)|(1u<<5));
            ring_doorbell(hid_slot, hid_ep_mouse);
        } else if (hid_is_kbd && buf_addr == (u32)kbd_report) {
            kbd_report_valid = 1;
            ring_push(int_ring, &int_enq, &int_cycle, INT_RING_SZ,
                      (u32)kbd_report, 0, 8, (1u<<10)|(1u<<5));
            ring_doorbell(hid_slot, hid_ep_kbd);
        }
    }
    evt_deq++;
    if (evt_deq == EVT_RING_SZ) { evt_deq = 0; evt_cycle ^= 1; }
    mmio_w64((volatile void*)((u8*)xhci_rt+0x38), (u32)&evt_ring[evt_deq]|8);
}

int xhci_mouse_present(void) { return hid_is_mouse; }
int xhci_kbd_present(void)   { return hid_is_kbd; }

void xhci_get_mouse(int *dx, int *dy, int *btn) {
    *dx = mdx; *dy = mdy; *btn = mbtn;
    mdx = 0; mdy = 0;
}
