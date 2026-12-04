#include "kernel.h"

#define PAGE      4096u
#define MAX_MEM   0xE0000000u                                                               
#define MAX_PAGES (MAX_MEM / PAGE)

extern char kernel_end[];

static u32 bitmap[MAX_PAGES / 32];
static u32 total_pages, free_pages;
static u32 installed_mib;

static int  is_used(u32 p) { return bitmap[p / 32] & (1u << (p % 32)); }
static void mark_used(u32 p) { bitmap[p / 32] |= (1u << (p % 32)); }
static void mark_free(u32 p) { bitmap[p / 32] &= ~(1u << (p % 32)); }

static void free_region(u32 start, u32 end) {
    if (end > MAX_MEM) end = MAX_MEM;
    if (start >= end) return;
    for (u32 p = (start + PAGE - 1) / PAGE; p < end / PAGE; p++) {
        if (is_used(p)) { mark_free(p); free_pages++; total_pages++; }
    }
}

void pmm_init(multiboot_info_t *mbi) {
    for (u32 i = 0; i < MAX_PAGES / 32; i++) bitmap[i] = 0xFFFFFFFF;
    free_pages = total_pages = 0;
    installed_mib = 0;

    if (mbi->flags & (1u << 6)) {
        u64 installed = 0;
        u32 p = mbi->mmap_addr, end = p + mbi->mmap_length;
        while (p < end) {
            mmap_entry_t *e = (mmap_entry_t *)p;
            if (e->type == 1) {
                installed += e->len;
                if (e->addr < MAX_MEM) {
                    u64 e_end = e->addr + e->len;
                    if (e_end > MAX_MEM) e_end = MAX_MEM;
                    free_region((u32)e->addr, (u32)e_end);
                }
            }
            p += e->size + 4;
        }
        installed_mib = (u32)(installed / (1024u * 1024u));
    } else if (mbi->flags & 1u) {
        installed_mib = (mbi->mem_lower + mbi->mem_upper) / 1024;
        free_region(0x100000, 0x100000 + mbi->mem_upper * 1024);
    }

                                                                   
    u32 kend = ((u32)kernel_end + PAGE - 1) / PAGE;
    for (u32 pg = 0; pg < kend && pg < MAX_PAGES; pg++) {
        if (!is_used(pg)) { mark_used(pg); free_pages--; }
    }
}

u32 pmm_alloc_page(void) {
    for (u32 i = 0; i < MAX_PAGES / 32; i++) {
        if (bitmap[i] == 0xFFFFFFFF) continue;
        for (u32 b = 0; b < 32; b++) {
            u32 pg = i * 32 + b;
            if (!is_used(pg)) { mark_used(pg); free_pages--; return pg * PAGE; }
        }
    }
    return 0;
}

void pmm_free_page(u32 addr) {
    u32 pg = addr / PAGE;
    if (pg < MAX_PAGES && is_used(pg)) { mark_free(pg); free_pages++; }
}

u32 pmm_free_pages(void)  { return free_pages; }
u32 pmm_total_pages(void) { return total_pages; }
u32 pmm_installed_mib(void) { return installed_mib; }

                                                                                     
static u32 page_dir[1024] __attribute__((aligned(4096)));

void paging_init(u32 fb_addr, u32 fb_size) {
    for (int i = 0; i < 1024; i++) page_dir[i] = 0;
    for (u32 i = 0; i < MAX_MEM / 0x400000; i++)
        page_dir[i] = (i * 0x400000) | 0x83;                                    

                                                                                   
    if (fb_addr && fb_size) {
        for (u32 i = fb_addr >> 22; i <= (fb_addr + fb_size - 1) >> 22; i++)
            page_dir[i] = (i << 22) | 0x93;                                            
    }

                                                                      
                                                                  
                                                                       
                                                                     
                                                              
    for (u32 i = 0xE0000000u >> 22; i < 1024; i++)
        page_dir[i] = (i << 22) | 0x93;

    u32 cr4, cr0;
    __asm__ volatile("mov %0, %%cr3" :: "r"((u32)page_dir));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= 0x10;                                             
    __asm__ volatile("mov %0, %%cr4" :: "r"(cr4));
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;                                      
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0));
}
