#include "kernel.h"

                                                               
                                                                 
                                                                   
                                                                   
                                                         
                                                                    
                                                                  

typedef struct {
    char sig[8];
    u8 checksum;
    char oemid[6];
    u8 revision;
    u32 rsdt_addr;
                                              
} __attribute__((packed)) rsdp_t;

typedef struct {
    char sig[4];
    u32 length;
    u8 revision;
    u8 checksum;
    char oemid[6];
    char oemtableid[8];
    u32 oemrevision;
    u32 creatorid;
    u32 creatorrevision;
} __attribute__((packed)) sdt_hdr_t;

static u16 pm1a_cnt, pm1b_cnt;
static u16 slp_typa, slp_typb;
static int acpi_found;

                                                                   
                                                                        
                                                                         
                                                            
#define SAFE_RAM_TOP (128u*1024*1024)
static int addr_is_safe(u32 addr) {
    if (addr < SAFE_RAM_TOP) return 1;
    if (addr >= 0xE0000000u) return 1;
    return 0;
}

static int checksum_ok(const u8 *p, int len) {
    u8 sum = 0;
    for (int i = 0; i < len; i++) sum += p[i];
    return sum == 0;
}

static int memcmp_eq(const void *a, const void *b, int n) {
    const u8 *pa=a, *pb=b;
    for (int i=0;i<n;i++) if (pa[i]!=pb[i]) return 0;
    return 1;
}

static rsdp_t *find_rsdp(void) {
                                             
    u16 ebda_seg = *(volatile u16*)0x40E;
    if (ebda_seg) {
        u8 *p = (u8*)((u32)ebda_seg << 4);
        for (u32 off = 0; off < 1024; off += 16) {
            if (memcmp_eq(p+off, "RSD PTR ", 8) && checksum_ok(p+off, 20))
                return (rsdp_t*)(p+off);
        }
    }
                                   
    for (u32 addr = 0xE0000; addr < 0x100000; addr += 16) {
        u8 *p = (u8*)addr;
        if (memcmp_eq(p, "RSD PTR ", 8) && checksum_ok(p, 20))
            return (rsdp_t*)p;
    }
    return 0;
}

                                                                   
                                                       
static int parse_s5(const u8 *dsdt, u32 len) {
    for (u32 i = 0; i + 9 < len; i++) {
        if (dsdt[i]=='_' && dsdt[i+1]=='S' && dsdt[i+2]=='5' && dsdt[i+3]=='_') {
            const u8 *p = dsdt + i + 4;
                                            
            if (*p == 0x12) {                 
                p++;
                                                                                     
                u8 lb = *p;
                int extra = (lb >> 6) & 3;
                p += 1 + extra;
                p++;                             
                                     
                if (*p == 0x0A) { p++; slp_typa = *p; p++; }
                else { slp_typa = *p; p++; }
                                     
                if (*p == 0x0A) { p++; slp_typb = *p; }
                else { slp_typb = *p; }
                return 1;
            }
        }
    }
    return 0;
}

void acpi_init(void) {
    rsdp_t *rsdp = find_rsdp();
    if (!rsdp) return;

    if (!addr_is_safe(rsdp->rsdt_addr)) return;
    sdt_hdr_t *rsdt = (sdt_hdr_t*)rsdp->rsdt_addr;
    if (!memcmp_eq(rsdt->sig, "RSDT", 4)) return;
    if (!checksum_ok((u8*)rsdt, (int)rsdt->length)) return;

    u32 *entries = (u32*)((u8*)rsdt + sizeof(sdt_hdr_t));
    int n = (int)((rsdt->length - sizeof(sdt_hdr_t)) / 4);

    if (n < 0 || n > 64) return;                                                    
    sdt_hdr_t *fadt = 0;
    for (int i = 0; i < n; i++) {
        if (!addr_is_safe(entries[i])) continue;
        sdt_hdr_t *t = (sdt_hdr_t*)entries[i];
        if (memcmp_eq(t->sig, "FACP", 4)) { fadt = t; break; }
    }
    if (!fadt) return;

    u8 *fb = (u8*)fadt;
    u32 dsdt_addr = *(u32*)(fb + 40);
    pm1a_cnt = (u16)(*(u32*)(fb + 64));
    pm1b_cnt = (u16)(*(u32*)(fb + 68));

    if (!dsdt_addr || !addr_is_safe(dsdt_addr)) return;
    sdt_hdr_t *dsdt = (sdt_hdr_t*)dsdt_addr;
    if (!memcmp_eq(dsdt->sig, "DSDT", 4)) return;
    if (dsdt->length < sizeof(sdt_hdr_t) || dsdt->length > 1024*1024) return;

    if (parse_s5((u8*)dsdt + sizeof(sdt_hdr_t), dsdt->length - sizeof(sdt_hdr_t)))
        acpi_found = 1;
}

                                                                        
                                                                             
int acpi_poweroff(void) {
    if (!acpi_found) return 0;
    if (pm1a_cnt) {
        u16 v = inw(pm1a_cnt);
        v = (u16)((v & ~(7u<<10)) | ((slp_typa & 7u)<<10) | (1u<<13));
        outw(pm1a_cnt, v);
    }
    if (pm1b_cnt) {
        u16 v = inw(pm1b_cnt);
        v = (u16)((v & ~(7u<<10)) | ((slp_typb & 7u)<<10) | (1u<<13));
        outw(pm1b_cnt, v);
    }
                                                   
    for (volatile int i=0;i<1000000;i++) { }
    return 0;
}
