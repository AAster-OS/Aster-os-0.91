#include "kernel.h"

                                                                                                   

#define RX_LEN 8192
static u8 rx_buf[RX_LEN + 16 + 1500] __attribute__((aligned(16)));
static u8 tx_buf[4][2048] __attribute__((aligned(16)));
static u16 io;
static int tx_cur;
static u32 rx_off;
static u8 mac_addr[6];

static u32 pci_read(int dev, int fn, int reg) {
    outl(0xCF8, 0x80000000u | ((u32)dev << 11) | ((u32)fn << 8) | ((u32)reg & 0xFC));
    return inl(0xCFC);
}

static void pci_write(int dev, int fn, int reg, u32 v) {
    outl(0xCF8, 0x80000000u | ((u32)dev << 11) | ((u32)fn << 8) | ((u32)reg & 0xFC));
    outl(0xCFC, v);
}

int nic_init(void) {
    int fdev = -1, ffn = 0;
    for (int dev = 0; dev < 32 && fdev < 0; dev++) {
        for (int fn = 0; fn < 8; fn++) {
            u32 id = pci_read(dev, fn, 0);
            if (id == 0xFFFFFFFFu) { if (fn == 0) break; continue; }
            if ((id & 0xFFFF) == 0x10EC && (id >> 16) == 0x8139) { fdev = dev; ffn = fn; break; }
        }
    }
    if (fdev < 0) return 0;

    u32 bar0 = pci_read(fdev, ffn, 0x10);
    if (!(bar0 & 1)) return 0;
    io = (u16)(bar0 & ~3u);

    u32 cmd = pci_read(fdev, ffn, 4);
    pci_write(fdev, ffn, 4, cmd | 5);                                          

    outb(io + 0x52, 0x00);                                               
    outb(io + 0x37, 0x10);                                                
    for (int i = 0; i < 1000000 && (inb(io + 0x37) & 0x10); i++) { }
                                                
    for (volatile int i = 0; i < 500000; i++) { }

    for (int i = 0; i < 6; i++) mac_addr[i] = inb(io + i);

    outl(io + 0x30, (u32)rx_buf);                                    
    outw(io + 0x3C, 0x0000);                                           
    outl(io + 0x44, 0x8E);                                                                        
    outb(io + 0x37, 0x0C);                                      
    rx_off = 0;
    tx_cur = 0;
    return 1;
}

void nic_mac(u8 *mac) { for (int i = 0; i < 6; i++) mac[i] = mac_addr[i]; }

int nic_send(const void *frame, int len) {
    if (len > 1792) return -1;
    memcpy(tx_buf[tx_cur], frame, (size_t)len);
    outl(io + 0x20 + tx_cur * 4, (u32)tx_buf[tx_cur]);
    outl(io + 0x10 + tx_cur * 4, (u32)len & 0x1FFF);
    for (int i = 0; i < 1000000; i++) {
        u32 st = inl(io + 0x10 + tx_cur * 4);
        if (st & ((1u << 15) | (1u << 14))) break;                    
    }
    tx_cur = (tx_cur + 1) & 3;
    return 0;
}

void nic_poll(void (*rx)(const u8 *, int)) {
    int guard = 64;
    while (!(inb(io + 0x37) & 1) && guard--) {                         
        u8 *p = rx_buf + rx_off;
        u16 status = (u16)(p[0] | (p[1] << 8));
        u16 len = (u16)(p[2] | (p[3] << 8));
        if (!(status & 1) || len < 4 || len > 1600) {                                 
            outb(io + 0x37, 0x04);
            outl(io + 0x30, (u32)rx_buf);
            outl(io + 0x44, 0x8E);
            outb(io + 0x37, 0x0C);
            rx_off = 0;
            return;
        }
        rx(p + 4, len - 4);
        rx_off = (rx_off + len + 4 + 3) & ~3u;
        outw(io + 0x38, (u16)(rx_off - 16));
        rx_off %= RX_LEN;
    }
}
