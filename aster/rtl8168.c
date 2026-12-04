#include "kernel.h"

                                                               
                                                              
                                                            
                                                                  
                                                              

                                                                
                                                                   
                                                                      
                                                           
                                                                  

#define RTL_VENDOR 0x10EC
#define RTL8168_DEVICE 0x8168

                                                           
typedef struct {
    u32 opts1;                                          
    u32 opts2;                                        
    u32 addr_lo;
    u32 addr_hi;
} __attribute__((packed, aligned(8))) rtl_desc_t;

#define RX_DESCS 32
#define TX_DESCS 16
#define RX_BUF_SZ 1536

static rtl_desc_t rx_ring[RX_DESCS] __attribute__((aligned(256)));
static rtl_desc_t tx_ring[TX_DESCS] __attribute__((aligned(256)));
static u8 rx_buf[RX_DESCS][RX_BUF_SZ] __attribute__((aligned(16)));
static u8 tx_buf[TX_DESCS][1536] __attribute__((aligned(16)));

static volatile u32 *mmio;                                            
static int rx_cur, tx_cur;
static int rtl_found;
static int link_up;
static u8 rtl_mac[6];

                                                
#define REG_IDR0    0x00                          
#define REG_TNPDS   0x20                                                     
#define REG_CR      0x37                            
#define REG_9346CR  0x50                                                    
#define REG_PHYSTAT 0x6C                                                  
#define REG_RDSAR   0xE4                            
#define REG_CPCR    0xE0                            

static u32 pci_read(int bus,int dev,int fn,int reg){
    outl(0xCF8,0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    return inl(0xCFC);
}
static void pci_write(int bus,int dev,int fn,int reg,u32 v){
    outl(0xCF8,0x80000000u|((u32)bus<<16)|((u32)dev<<11)|((u32)fn<<8)|(reg&0xFC));
    outl(0xCFC,v);
}

static u8  mmio_r8 (u32 off) { return *(volatile u8 *)((u8*)mmio + off); }
static void mmio_w8 (u32 off, u8  v) { *(volatile u8 *)((u8*)mmio + off) = v; }
static u32 mmio_r32(u32 off) { return *(volatile u32*)((u8*)mmio + off); }
static void mmio_w32(u32 off, u32 v) { *(volatile u32*)((u8*)mmio + off) = v; }

static void rdelay(int ms) {
    u32 t = timer_ticks();
    while (timer_ticks() - t < (u32)(ms/10)+1) { }
}

static int rtl_find_pci(int *obus,int *odev,int *ofn) {
    for (int bus=0; bus<256; bus++)
    for (int dev=0; dev<32; dev++)
    for (int fn=0; fn<8; fn++) {
        u32 id = pci_read(bus,dev,fn,0);
        if (id==0xFFFFFFFFu){ if(!fn) break; continue; }
        if ((id & 0xFFFF)==RTL_VENDOR && (id>>16)==RTL8168_DEVICE) {
            *obus=bus; *odev=dev; *ofn=fn; return 1;
        }
    }
    return 0;
}

static void rtl_init_rings(void) {
    for (int i = 0; i < RX_DESCS; i++) {
        rx_ring[i].addr_lo = (u32)rx_buf[i];
        rx_ring[i].addr_hi = 0;
        u32 opts = (u32)RX_BUF_SZ | (1u<<31)          ;
        if (i == RX_DESCS - 1) opts |= (1u<<30);                         
        rx_ring[i].opts1 = opts;
        rx_ring[i].opts2 = 0;
    }
    for (int i = 0; i < TX_DESCS; i++) {
        tx_ring[i].addr_lo = (u32)tx_buf[i];
        tx_ring[i].addr_hi = 0;
        tx_ring[i].opts1 = (i == TX_DESCS - 1) ? (1u<<30) : 0;
        tx_ring[i].opts2 = 0;
    }
    rx_cur = 0; tx_cur = 0;
}

int rtl8168_init(void) {
    int bus,dev,fn;
    if (!rtl_find_pci(&bus,&dev,&fn)) return 0;

                                                                           
    u32 bar2 = pci_read(bus,dev,fn,0x18);
    if (bar2 & 1) return 0;                                                                 
    mmio = (volatile u32*)(bar2 & ~0xFu);

    pci_write(bus,dev,fn,4, pci_read(bus,dev,fn,4) | 0x06);                        

                                                 
    for (int i = 0; i < 6; i++) rtl_mac[i] = mmio_r8(REG_IDR0 + (u32)i);

                     
    mmio_w8(REG_CR, 0x10);                
    u32 t0 = timer_ticks();
    while ((mmio_r8(REG_CR) & 0x10) && timer_ticks()-t0 < 100) { }

    rtl_init_rings();

                                                                     
                                                                    
                                                                   
                                                                     
                                                                    
    mmio_w8(REG_9346CR, 0xC0);                                           

                                  
    mmio_w32(REG_RDSAR, (u32)rx_ring);
    mmio_w32(REG_RDSAR + 4, 0);
    mmio_w32(REG_TNPDS, (u32)tx_ring);
    mmio_w32(REG_TNPDS + 4, 0);

                                                                         
                                                               
    mmio_w32(0x44, 0x0000000Fu | (1u<<28) | (1u<<3));                              

                                   
    mmio_w8(REG_CR, 0x0C);                

    mmio_w8(REG_9346CR, 0x00);                                         

                                                                   
                                                               
                                                                     
                                                                 
                                                
    link_up = 0;
    t0 = timer_ticks();
    while (timer_ticks() - t0 < 300) {
        if (mmio_r8(REG_PHYSTAT) & 0x02) { link_up = 1; break; }
        rdelay(10);
    }

    rtl_found = 1;
    return 1;
}

int  rtl8168_present(void) { return rtl_found; }
int  rtl8168_link_up(void) { return link_up; }
void rtl8168_mac(u8 *mac) { for (int i=0;i<6;i++) mac[i]=rtl_mac[i]; }

int rtl8168_send(const void *frame, int len) {
    if (!rtl_found || len > 1536) return -1;
    memcpy(tx_buf[tx_cur], frame, (size_t)len);
    u32 opts = (u32)len | (1u<<31)           | (1u<<29)                        | (1u<<28)                      ;
    if (tx_cur == TX_DESCS - 1) opts |= (1u<<30);
    tx_ring[tx_cur].opts1 = opts;
    mmio_w8(0x38, 0x40);                                          

    u32 t0 = timer_ticks();
    while ((tx_ring[tx_cur].opts1 & (1u<<31)) && timer_ticks()-t0 < 50) { }
    tx_cur = (tx_cur + 1) % TX_DESCS;
    return 0;
}

void rtl8168_poll(void (*rx)(const u8*, int)) {
    if (!rtl_found) return;
    int guard = 32;
    while (guard--) {
        u32 opts = rx_ring[rx_cur].opts1;
        if (opts & (1u<<31)) break;                                                      
        int len = (int)(opts & 0x3FFF) - 4;                 
        if (len > 0 && len <= RX_BUF_SZ) rx(rx_buf[rx_cur], len);

        u32 new_opts = (u32)RX_BUF_SZ | (1u<<31);
        if (rx_cur == RX_DESCS - 1) new_opts |= (1u<<30);
        rx_ring[rx_cur].opts1 = new_opts;
        rx_cur = (rx_cur + 1) % RX_DESCS;
    }
}
