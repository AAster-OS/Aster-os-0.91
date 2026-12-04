#include "kernel.h"

void kmain(u32 magic, u32 mbi_addr) {
    vga_init();

    if (magic != 0x2BADB002) {
        vga_puts("Error: not loaded by Multiboot\n");
        cpu_stop();
    }

    multiboot_info_t *mbi = (multiboot_info_t *)mbi_addr;

    vga_puts("[1] GDT...\n");       gdt_init();
    vga_puts("[2] IDT...\n");       idt_init();
    vga_puts("[3] PMM...\n");       pmm_init(mbi);

    if (!(mbi->flags & (1u << 12)) || mbi->fb_type != 1) {
        vga_puts("No framebuffer from GRUB.\n");
        vga_puts("Try another menu entry or check BIOS video settings.\n");
        cpu_stop();
    }
    if (mbi->fb_bpp != 32 && mbi->fb_bpp != 24) {
        vga_puts("Need 32 or 24 bpp framebuffer.\n");
        cpu_stop();
    }

    u32 fb       = (u32)mbi->fb_addr;
    u32 fb_w     = mbi->fb_width;
    u32 fb_h     = mbi->fb_height;
    u32 fb_pitch = mbi->fb_pitch;
    u8  fb_bpp   = mbi->fb_bpp;

    vga_puts("[4] Paging (RAM + MMIO + framebuffer)...\n");
    paging_init(fb, fb_pitch * fb_h + 0x400000u);

    int rpos = mbi->color_info[0];
    int gpos = mbi->color_info[2];
    int bpos = mbi->color_info[4];
    if (fb_bpp == 24 && rpos == 0 && gpos == 0 && bpos == 0) {
        rpos = 16; gpos = 8; bpos = 0;
    }

    vga_puts("[5] Graphics init...\n");
    gfx_init_raw((void *)fb, (int)fb_w, (int)fb_h, (int)fb_pitch, rpos, gpos, bpos);

                                                                           
                                                                                
    boot_log("Aster OS booting...");
    boot_log("[ok] Graphics");

    boot_log("Starting: Timer...");
    timer_init(100);
    boot_log("[ok] Timer");

    boot_log("Starting: Keyboard...");
    keyboard_init();
    boot_log("[ok] Keyboard");

    boot_log("Starting: PS/2 mouse...");
    mouse_init((int)fb_w, (int)fb_h);
    boot_log("[ok] PS/2 mouse");

    boot_log("Starting: ACPI tables...");
    acpi_init();
    boot_log("[ok] ACPI (or not found, non-fatal)");

                                                                        
                                                                             
    boot_log("Enabling interrupts (sti)...");
    __asm__ volatile("sti");
    boot_log("[ok] Interrupts enabled");

    boot_log("Starting: Network card...");
    net_init();
    boot_log("[ok] Network card");

    boot_log("Starting: USB (UHCI)...");
    usb_init();
    boot_log("[ok] USB (UHCI) done");

    boot_log("Starting: USB (xHCI) -- experimental...");
    xhci_init();
    boot_log("[ok] USB (xHCI) done");

    if (net_present() && net_is_real_nic()) {
                                                                      
                                                                   
                                                                     
        boot_log("Real NIC (RTL8168) found. Requesting IP via DHCP...");
        if (net_dhcp_wait(600)) boot_log("[ok] Got IP from router");
        else boot_log("[!] DHCP timeout - no IP (try 'dhcp' command later)");
    } else if (net_present()) {
                                                                     
                                                                          
        boot_log("Virtual NIC (QEMU) found. Using static IP...");
        net_ip   = (10u<<24)|(0u<<16)|(2u<<8)|15u;
        net_mask = (255u<<24)|(255u<<16)|(255u<<8)|0u;
        net_gw   = (10u<<24)|(0u<<16)|(2u<<8)|2u;
        net_dns  = (10u<<24)|(0u<<16)|(2u<<8)|3u;
        boot_log("[ok] Network configured");
    } else {
        boot_log("No network card found.");
    }

    boot_log("All drivers OK. Starting setup screen...");

    static char nick[40];
    setup_run(nick, sizeof(nick));
    gui_run(nick);
}
