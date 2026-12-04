#ifndef KERNEL_H
#define KERNEL_H

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

#define ASTER_VERSION "0.89"

typedef int8_t   i8;
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

                                 
static inline void outb(u16 p, u8 v)  { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }
static inline void outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline u8   inb(u16 p) { u8 v;  __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline u16  inw(u16 p) { u16 v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline u32  inl(u16 p) { u32 v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p)); return v; }

#ifdef HOST_TEST
static inline void cpu_wait(void) {}
static inline void cpu_stop(void) {}
#else
static inline void cpu_wait(void) { __asm__ volatile("hlt"); }
static inline void cpu_stop(void) { for(;;) __asm__ volatile("cli;hlt"); }
#endif

                                     
typedef struct {
    u32 flags, mem_lower, mem_upper, boot_device, cmdline;
    u32 mods_count, mods_addr, syms[4];
    u32 mmap_length, mmap_addr;
    u32 drives_length, drives_addr, config_table, boot_loader_name, apm_table;
    u32 vbe_control_info, vbe_mode_info;
    u16 vbe_mode, vbe_interface_seg, vbe_interface_off, vbe_interface_len;
    u64 fb_addr;
    u32 fb_pitch, fb_width, fb_height;
    u8  fb_bpp, fb_type;
    u8  color_info[6];
} __attribute__((packed)) multiboot_info_t;

typedef struct {
    u32 size; u64 addr; u64 len; u32 type;
} __attribute__((packed)) mmap_entry_t;

typedef struct {
    u32 ds, edi, esi, ebp, esp, ebx, edx, ecx, eax;
    u32 int_no, err_code, eip, cs, eflags;
} regs_t;

                                   
#define KEY_UP    0x1001
#define KEY_DOWN  0x1002
#define KEY_LEFT  0x1003
#define KEY_RIGHT 0x1004
#define KEY_PGUP  0x1005
#define KEY_PGDN  0x1006

                                 
enum { LANG_EN=0, LANG_RU=1 };

enum {
    M_WELCOME, M_HINT, M_HELP_TITLE,
    M_H_HELP, M_H_CLEAR, M_H_ECHO, M_H_WHOAMI, M_H_LANG, M_H_UPTIME, M_H_TIME,
    M_H_MEM, M_H_ALLOC, M_H_CPU, M_H_CALC, M_H_OPEN, M_H_ABOUT,
    M_H_CRASH, M_H_REBOOT, M_H_HALT,
    M_H_NET, M_H_DHCP, M_H_PING, M_H_NSLOOKUP,
    M_UNKNOWN, M_UPTIME, M_TIME, M_MEM_PAGES, M_MEM_FREE, M_ALLOC_OK, M_ALLOC_FAIL,
    M_CRASH, M_HALT, M_WHOAMI, M_LANG_USAGE, M_LANG_SET, M_ABOUT_DESC,
    M_CPU_VENDOR, M_CPU_BRAND, M_CALC_USAGE, M_CALC_DIV0, M_OPEN_USAGE,
    M_NET_NONE, M_NET_CARD, M_NET_IP, M_NET_NOIP,
    M_DHCP_WAIT, M_DHCP_FAIL,
    M_PING_USAGE, M_PING_START, M_PING_REPLY, M_PING_TIMEOUT, M_PING_DONE,
    M_DNS_FAIL, M_NS_USAGE,
    G_MENU_FILE, G_MENU_APPS, G_RESTART, G_SHUTDOWN,
    G_NEW_NOTE, G_CLOSE,
    G_APP_NOTES, G_APP_CALC, G_APP_PAINT, G_APP_TERM, G_APP_CLOCK,
    G_APP_BROWSER, G_APP_MINES,
    G_CLEAR, G_VERSION, G_USER, G_MEMFREE, G_UPTIME,
    G_SAFE, G_PANIC_TITLE, G_NET_IP, G_NET_NONE,
    M_COUNT
};

                                   
#define GFX_BLACK 0x000000u
#define GFX_WHITE 0xFFFFFFu
#define GT_BOLD   1
#define GT_SCALE2 2
#define GT_BG     4

extern int gfx_w, gfx_h, gfx_ready;
extern u32 gfx_blue, gfx_grey;

void gfx_init_raw(void *fb,int w,int h,int pitch,int rp,int gp,int bp);
u32  gfx_rgb(u8 r,u8 g,u8 b);
void gfx_clip_set(int x,int y,int w,int h);
void gfx_clip_reset(void);
void gfx_fill(int x,int y,int w,int h,u32 c);
void gfx_rect(int x,int y,int w,int h,u32 c);
void gfx_hline(int x,int y,int w,u32 c);
void gfx_vline(int x,int y,int h,u32 c);
void gfx_pixel(int x,int y,u32 c);
void gfx_line(int x0,int y0,int x1,int y1,u32 c);
void gfx_circle(int cx,int cy,int r,u32 c);
void gfx_disc(int cx,int cy,int r,u32 c);
void gfx_invert(int x,int y,int w,int h);
void gfx_dither(int x,int y,int w,int h);
u8   gfx_cp866(u32 cp);
void gfx_glyph(int x,int y,u8 code,u32 fg,u32 bg,int flags);
int  gfx_text(int x,int y,const char *s,u32 fg,u32 bg,int flags);
int  gfx_text_w(const char *s,int flags);
void gfx_flush(void);
void gfx_cursor_show_at(int x,int y);
void gfx_panic(const char *l1,const char *l2,const char *l3);
void boot_log(const char *msg);

                                
#define MAXWIN 12
#define WIN_TB 20
#define WIN_CX(w) ((w)->x+1)
#define WIN_CY(w) ((w)->y+WIN_TB+2)

enum { APP_NOTES,APP_CALC,APP_PAINT,APP_TERM,APP_CLOCK,APP_BROWSER,APP_MINES,APP_COUNT };

typedef struct Window Window;
typedef struct {
    int title_id;
    void (*draw)(Window*,int,int,int,int);
    void (*click)(Window*,int,int,int);
    void (*move)(Window*,int,int,int);
    void (*release)(Window*,int,int);
    void (*key)(Window*,int);
    void (*close)(Window*);
    int resizable;                                                         
                                                                        
                                                                       
                                                             
} AppOps;

struct Window {
    int used,x,y,w,h,inst;
    int maxed;                                                
    int sx,sy,sw,sh;                                                        
    const AppOps *ops;
    void *data;
};

extern volatile int gui_dirty;
extern const char  *gui_nick;

Window *wm_open(const AppOps*,int,int,int,void*);
void    wm_close(Window*);
Window *wm_find(const AppOps*);
void    wm_raise_win(Window*);
void    wm_toggle_maximize(Window*);
void    gui_init(const char*);
void    gui_mouse(int,int,int);
void    gui_key(int);
void    gui_frame(void);
void    gui_run(const char*);
void    system_restart(void);
void    system_shutdown(void);

                                      
void app_launch(int app);
void browser_open(const char *url);
void term_create(void);
extern const AppOps notes_ops,calc_ops,paint_ops,clock_ops,about_ops,term_ops,browser_ops_obj,mines_ops;

                                 
void setup_screen_nick(const char*);
void setup_screen_lang(int);
void setup_run(char*,int);

                               
void vga_init(void);
void vga_putc(char);
void vga_puts(const char*);

                               
size_t strlen(const char*);
int    strcmp(const char*,const char*);
void  *memset(void*,int,size_t);
void  *memcpy(void*,const void*,size_t);
void   kprintf(const char*,...);
int    ksnprintf(char*,size_t,const char*,...);
void   kprintf_set_sink(void(*)(char));
u32    utf8_len(const char*);
int    utf8_encode(u32,char*);

                                
void        lang_set(int);
int         lang_get(void);
const char *tr(int);

                               
void gdt_init(void);
void idt_init(void);
void irq_install_handler(int,void(*)(regs_t*));

                                      
typedef struct { int x,y,b; } mouse_ev_t;

void timer_init(u32);
u32  timer_ticks(void);
u32  timer_hz(void);
void keyboard_init(void);
int  kb_getkey(void);
int  kb_poll(void);
int  kb_layout(void);
void mouse_init(int,int);
int  mouse_present(void);
int  mouse_poll(mouse_ev_t*);
void rtc_read(int*,int*,int*,int*,int*,int*);

                               
void pmm_init(multiboot_info_t*);
u32  pmm_alloc_page(void);
void pmm_free_page(u32);
u32  pmm_free_pages(void);
u32  pmm_total_pages(void);
u32  pmm_installed_mib(void);
void paging_init(u32,u32);

                                
extern u32 net_ip,net_mask,net_gw,net_dns;
extern u8  net_mac[6];
void net_init(void);
void net_poll(void);
int  net_present(void);
int  net_is_real_nic(void);
int  net_link_up(void);
void net_ip_str(u32,char*);
int  net_parse_ip(const char*,u32*);
void net_dhcp_restart(void);
int  net_dhcp_wait(u32);
int  net_ping(u32,int,int*);
int  dns_resolve(const char*,u32*);
int  arp_resolve_pub(u32,u8*,u32);
void tcp_rx_hook(u32,const u8*,int);
int  http_get(const char*,char*,char*,int);

                               
void usb_init(void);
void usb_mouse_poll(void);
void usb_get_mouse(int *dx, int *dy, int *btn);
int  usb_mouse_present(void);

                                                             
void pci_scan_print(void);
void acpi_init(void);
int  acpi_poweroff(void);
void xhci_init(void);
void xhci_poll(void);
int  xhci_mouse_present(void);
int  xhci_kbd_present(void);
void xhci_get_mouse(int *dx, int *dy, int *btn);

                                                       
int  rtl8168_init(void);
int  rtl8168_present(void);
void rtl8168_mac(u8*);
int  rtl8168_link_up(void);
int  rtl8168_send(const void*,int);
void rtl8168_poll(void(*)(const u8*,int));

                               
int  nic_init(void);
void nic_mac(u8*);
int  nic_send(const void*,int);
void nic_poll(void(*)(const u8*,int));

#endif
