#include "kernel.h"

#define COLS 76
#define ROWS 30
#define HISTROWS 300
#define SBW 14                                                     

static u8 grid[HISTROWS][COLS];
static int tcx, tcy;                                                                
static int scroll_off;                                                                  
static int sb_dragging;                                            
static char line[200];
static int llen, lchars;
static u32 ucp; static int uneed;

static void null_sink(char c) { (void)c; }

static void clear_grid(void) {
    for (int r = 0; r < HISTROWS; r++) for (int c = 0; c < COLS; c++) grid[r][c] = ' ';
    tcx = tcy = 0; scroll_off = 0;
}

static void scroll(void) {
    if (tcy < HISTROWS - 1) { tcy++; return; }                                                      
    for (int r = 0; r < HISTROWS - 1; r++) for (int c = 0; c < COLS; c++) grid[r][c] = grid[r + 1][c];
    for (int c = 0; c < COLS; c++) grid[HISTROWS - 1][c] = ' ';
    tcy = HISTROWS - 1;
}

static void put_cell(u8 code) {
    grid[tcy][tcx++] = code;
    if (tcx >= COLS) { tcx = 0; tcy++; }
    if (tcy >= HISTROWS) scroll();
}

static void term_putc(char ch) {
    u8 c = (u8)ch;
    gui_dirty = 1;
    if (uneed) {
        if ((c & 0xC0) == 0x80) {
            ucp = (ucp << 6) | (c & 0x3F);
            if (--uneed == 0) put_cell(gfx_cp866(ucp));
            return;
        }
        uneed = 0;
    }
    if (c >= 0xC0) {
        if ((c & 0xE0) == 0xC0) { ucp = c & 0x1F; uneed = 1; }
        else if ((c & 0xF0) == 0xE0) { ucp = c & 0x0F; uneed = 2; }
        else { ucp = c & 7; uneed = 3; }
        return;
    }
    if (c >= 0x80) { put_cell('?'); return; }
    if (c == '\n') { tcx = 0; tcy++; if (tcy >= HISTROWS) scroll(); }
    else if (c == '\t') { int n = 4 - (tcx % 4); while (n--) put_cell(' '); }
    else if (c >= 0x20) put_cell(c);
}

static void say(int id) { kprintf("%s\n", tr(id)); }

                                   
static void help_line(const char *cmd, int msg) {
    kprintf("  %s", cmd);
    for (size_t i = strlen(cmd); i < 10; i++) term_putc(' ');
    kprintf("%s\n", tr(msg));
}

static void cmd_help(void) {
    say(M_HELP_TITLE);
    help_line("help",   M_H_HELP);   help_line("clear",  M_H_CLEAR);
    help_line("echo",   M_H_ECHO);   help_line("whoami", M_H_WHOAMI);
    help_line("lang",   M_H_LANG);   help_line("uptime", M_H_UPTIME);
    help_line("time",   M_H_TIME);   help_line("mem",    M_H_MEM);
    help_line("alloc",  M_H_ALLOC);  help_line("cpu",    M_H_CPU);
    help_line("calc",   M_H_CALC);
    help_line("open",   M_H_OPEN);
    help_line("net",    M_H_NET);    help_line("dhcp",   M_H_DHCP);
    help_line("ping",   M_H_PING);   help_line("nslookup", M_H_NSLOOKUP);
    kprintf("  sysinfo   CPU, RAM and PCI hardware summary\n");
    help_line("about",  M_H_ABOUT);  help_line("crash",  M_H_CRASH);
    help_line("reboot", M_H_REBOOT); help_line("halt",   M_H_HALT);
}

static const char *skip_sp(const char *s) { while (*s == ' ') s++; return s; }

static int parse_int(const char **pp, int *out) {
    const char *p = skip_sp(*pp);
    int neg = 0, v = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p < '0' || *p > '9') return 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    *out = neg ? -v : v;
    *pp = p;
    return 1;
}

static void cmd_calc(const char *arg) {
    const char *p = arg;
    int a, b;
    if (!parse_int(&p, &a)) { say(M_CALC_USAGE); return; }
    p = skip_sp(p);
    char op = *p;
    if (!op) { say(M_CALC_USAGE); return; }
    p++;
    if (!parse_int(&p, &b)) { say(M_CALC_USAGE); return; }
    switch (op) {
    case '+': kprintf("= %d\n", a + b); break;
    case '-': kprintf("= %d\n", a - b); break;
    case '*': kprintf("= %d\n", a * b); break;
    case '/': if (b == 0) say(M_CALC_DIV0); else kprintf("= %d\n", a / b); break;
    case '%': if (b == 0) say(M_CALC_DIV0); else kprintf("= %d\n", a % b); break;
    default:  say(M_CALC_USAGE); break;
    }
}

static void cpuid(u32 leaf, u32 *a, u32 *b, u32 *c, u32 *d) {
    __asm__ volatile("cpuid" : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d) : "a"(leaf), "c"(0));
}

static void cmd_cpu(void) {
    u32 a, b, c, d;
    char vendor[13];
    cpuid(0, &a, &b, &c, &d);
    memcpy(vendor, &b, 4); memcpy(vendor + 4, &d, 4); memcpy(vendor + 8, &c, 4);
    vendor[12] = 0;
    kprintf(tr(M_CPU_VENDOR), vendor); kprintf("\n");
    cpuid(0x80000000, &a, &b, &c, &d);
    if (a >= 0x80000004) {
        char brand[49];
        for (u32 i = 0; i < 3; i++) {
            u32 r[4];
            cpuid(0x80000002 + i, &r[0], &r[1], &r[2], &r[3]);
            memcpy(brand + i * 16, r, 16);
        }
        brand[48] = 0;
        const char *p = brand;
        while (*p == ' ') p++;
        kprintf(tr(M_CPU_BRAND), p); kprintf("\n");
    }
}


static void cmd_net(void) {
    if (!net_present()) { say(M_NET_NONE); return; }
    char ms[16];
    ksnprintf(ms, sizeof(ms), "%02x:%02x:%02x:%02x:%02x:%02x",
              net_mac[0],net_mac[1],net_mac[2],net_mac[3],net_mac[4],net_mac[5]);
    kprintf(tr(M_NET_CARD), ms); kprintf("\n");
    if (net_is_real_nic())
        kprintf(net_link_up() ? "Link: UP (cable connected)\n" : "Link: DOWN (check cable!)\n");
    if (!net_ip) { say(M_NET_NOIP); return; }
    char sip[16], smask[16], sgw[16], sdns[16];
    net_ip_str(net_ip, sip); net_ip_str(net_mask, smask);
    net_ip_str(net_gw, sgw); net_ip_str(net_dns, sdns);
    kprintf(tr(M_NET_IP), sip, smask, sgw, sdns); kprintf("\n");
}

static void cmd_dhcp(void) {
    if (!net_present()) { say(M_NET_NONE); return; }
    say(M_DHCP_WAIT);
    if (!net_dhcp_wait(500)) say(M_DHCP_FAIL);
    else cmd_net();
}

static void cmd_ping(const char *arg) {
    if (!arg || !*arg) { say(M_PING_USAGE); return; }
    if (!net_present()) { say(M_NET_NONE); return; }
    if (!net_ip) { say(M_NET_NOIP); return; }
    u32 ip;
    if (!dns_resolve(arg, &ip)) { kprintf(tr(M_DNS_FAIL), arg); kprintf("\n"); return; }
    char sip[16]; net_ip_str(ip, sip);
    kprintf(tr(M_PING_START), arg, sip); kprintf("\n");
    u32 sent = 0, recvd = 0;
    for (int seq = 1; seq <= 4; seq++) {
        int ms = 0;
        sent++;
        if (net_ping(ip, seq, &ms)) {
            recvd++;
            kprintf(tr(M_PING_REPLY), sip, ms); kprintf("\n");
        } else {
            kprintf(tr(M_PING_TIMEOUT), sip); kprintf("\n");
        }
    }
    kprintf(tr(M_PING_DONE), sent, recvd); kprintf("\n");
}

static void cmd_nslookup(const char *arg) {
    if (!arg || !*arg) { say(M_NS_USAGE); return; }
    if (!net_present()) { say(M_NET_NONE); return; }
    u32 ip; char sip[16];
    if (!dns_resolve(arg, &ip)) { kprintf(tr(M_DNS_FAIL), arg); kprintf("\n"); return; }
    net_ip_str(ip, sip);
    kprintf("%s -> %s\n", arg, sip);
}

static void cmd_open(const char *arg) {
    if (!arg || !*arg) { say(M_OPEN_USAGE); return; }
    if (!strcmp(arg, "notepad"))        app_launch(APP_NOTES);
    else if (!strcmp(arg, "calculator")) app_launch(APP_CALC);
    else if (!strcmp(arg, "canvas") || !strcmp(arg, "paint")) app_launch(APP_PAINT);
    else if (!strcmp(arg, "terminal"))  app_launch(APP_TERM);
    else if (!strcmp(arg, "clock"))     app_launch(APP_CLOCK);
    else if (!strcmp(arg, "browser"))   browser_open("");
    else if (!strcmp(arg, "mines")) app_launch(APP_MINES);
    else say(M_OPEN_USAGE);
}

static void execute(char *ln) {
    while (*ln == ' ') ln++;
    if (!*ln) return;
    char *arg = ln;
    while (*arg && *arg != ' ') arg++;
    if (*arg) { *arg++ = 0; while (*arg == ' ') arg++; }

    if      (!strcmp(ln, "help"))   cmd_help();
    else if (!strcmp(ln, "clear"))  clear_grid();
    else if (!strcmp(ln, "echo"))   kprintf("%s\n", arg);
    else if (!strcmp(ln, "whoami")) { kprintf(tr(M_WHOAMI), gui_nick); kprintf("\n"); }
    else if (!strcmp(ln, "lang")) {
        if (!strcmp(arg, "en")) lang_set(LANG_EN);
        else if (!strcmp(arg, "ru")) lang_set(LANG_RU);
        else { say(M_LANG_USAGE); return; }
        say(M_LANG_SET);
    }
    else if (!strcmp(ln, "uptime")) {
        u32 s = timer_ticks() / timer_hz();
        kprintf(tr(M_UPTIME), s / 3600, (s / 60) % 60, s % 60); kprintf("\n");
    }
    else if (!strcmp(ln, "time")) {
        int y, mo, d, h, mi, s;
        rtc_read(&y, &mo, &d, &h, &mi, &s);
        kprintf(tr(M_TIME), (u32)y, (u32)mo, (u32)d, (u32)h, (u32)mi, (u32)s); kprintf("\n");
    }
    else if (!strcmp(ln, "mem")) {
        u32 t = pmm_total_pages(), f = pmm_free_pages();
        kprintf(tr(M_MEM_PAGES), t, f, t - f); kprintf("\n");
        kprintf(tr(M_MEM_FREE), f * 4, f * 4 / 1024); kprintf("\n");
    }
    else if (!strcmp(ln, "alloc")) {
        u32 a = pmm_alloc_page();
        if (a) { kprintf(tr(M_ALLOC_OK), a); kprintf("\n"); } else say(M_ALLOC_FAIL);
    }
    else if (!strcmp(ln, "cpu"))    cmd_cpu();
    else if (!strcmp(ln, "calc"))   cmd_calc(arg);
    else if (!strcmp(ln, "open"))   cmd_open(arg);
    else if (!strcmp(ln, "net"))    cmd_net();
    else if (!strcmp(ln, "dhcp"))   cmd_dhcp();
    else if (!strcmp(ln, "ping"))   cmd_ping(arg);
    else if (!strcmp(ln, "nslookup")) cmd_nslookup(arg);
    else if (!strcmp(ln, "sysinfo")) { cmd_cpu(); kprintf("RAM: %u MiB detected; %u MiB managed by Aster; %u MiB free\n", pmm_installed_mib(), pmm_total_pages()*4/1024, pmm_free_pages()*4/1024); pci_scan_print(); }
    else if (!strcmp(ln, "about"))  kprintf("Aster OS v%s\n%s\n", ASTER_VERSION, tr(M_ABOUT_DESC));
    else if (!strcmp(ln, "crash")) {
        volatile u32 *p = (volatile u32 *)0xF0000000u;
        kprintf(tr(M_CRASH), (u32)0xF0000000u); kprintf("\n");
        gfx_clip_reset();
        (void)*p;
    }
    else if (!strcmp(ln, "reboot")) system_restart();
    else if (!strcmp(ln, "halt"))   system_shutdown();
    else { kprintf(tr(M_UNKNOWN), ln); kprintf("\n"); }
}

static void prompt(void) { kprintf("%s@aster> ", gui_nick); llen = 0; lchars = 0; }

                                
                                                                        
                                                                               
                                                                     
                                                                   
                                                       
static int term_vrows(int ch) {
    int r = (ch - 8) / 16;
    if (r < 1) r = 1;
    if (r > HISTROWS - 1) r = HISTROWS - 1;
    return r;
}

static int term_max_off(int vrows) { int m = tcy - vrows + 1; return m < 0 ? 0 : m; }

                                                                         
static void term_thumb(int vrows, int track_y, int track_h, int *ty, int *th) {
    int total = tcy + 1; if (total < vrows) total = vrows;
    int h = track_h * vrows / total;
    if (h < 16) h = 16;
    if (h > track_h) h = track_h;
    int max_off = term_max_off(vrows);
    int y;
    if (max_off <= 0) y = track_y;
    else {
        int frac1000 = 1000 - (scroll_off * 1000 / max_off);                                            
        y = track_y + (track_h - h) * frac1000 / 1000;
    }
    *ty = y; *th = h;
}

static void term_draw(Window *w, int cx, int cy, int cw, int ch) {
    (void)w; (void)cw;
    int vrows = term_vrows(ch);                                                                                   
    int max_off = term_max_off(vrows);
    if (scroll_off > max_off) scroll_off = max_off;
    int base = tcy - vrows + 1 - scroll_off;
    if (base < 0) base = 0;

    int tx0 = cx + SBW;                                                      

    for (int r = 0; r < vrows; r++) {
        int gr = base + r;
        if (gr < 0 || gr > tcy) continue;
        for (int c = 0; c < COLS; c++)
            if (grid[gr][c] != ' ') gfx_glyph(tx0 + 4 + c * 8, cy + 4 + r * 16, grid[gr][c], GFX_BLACK, 0, 0);
    }
    if (scroll_off == 0 && (timer_ticks() / 50) % 2 == 0) {
        int cur_row = tcy - base;
        if (cur_row >= 0 && cur_row < vrows)
            gfx_invert(tx0 + 4 + tcx * 8, cy + 4 + cur_row * 16, 8, 16);
    }

                                                                                    
    gfx_fill(cx, cy, SBW, ch, gfx_grey);
    gfx_vline(cx + SBW - 1, cy, ch, GFX_BLACK);
    if (max_off > 0) {
        int ty, th;
        term_thumb(vrows, cy + 2, ch - 4, &ty, &th);
        gfx_fill(cx + 2, ty, SBW - 4, th, GFX_WHITE);
        gfx_rect(cx + 2, ty, SBW - 4, th, GFX_BLACK);
    }
}

                                                                              
static void sb_set_from_mouse(int vrows, int y, int track_y, int track_h, int th) {
    int max_off = term_max_off(vrows);
    if (max_off <= 0) { scroll_off = 0; return; }
    int usable = track_h - th;
    if (usable <= 0) { scroll_off = 0; return; }
    int rel = y - track_y - th / 2;
    if (rel < 0) rel = 0;
    if (rel > usable) rel = usable;
    int frac1000 = 1000 - (rel * 1000 / usable);                                          
    scroll_off = max_off * frac1000 / 1000;
    if (scroll_off < 0) scroll_off = 0;
    if (scroll_off > max_off) scroll_off = max_off;
}

                                                                              
                                                        
static int term_content_h(Window *w) { return w->h - WIN_TB - 3; }

static void term_click(Window *w, int x, int y, int btn) {
    (void)btn;
    if (x < 0 || x >= SBW) return;                                                              
    int ch = term_content_h(w);
    int vrows = term_vrows(ch);
    int ty, th;
    term_thumb(vrows, 2, ch - 4, &ty, &th);
    sb_dragging = 1;
    sb_set_from_mouse(vrows, y, 2, ch - 4, th);
    gui_dirty = 1;
}

static void term_move(Window *w, int x, int y, int btn) {
    (void)x;
    if (!sb_dragging || !btn) return;
    int ch = term_content_h(w);
    int vrows = term_vrows(ch);
    int ty, th;
    term_thumb(vrows, 2, ch - 4, &ty, &th);
    sb_set_from_mouse(vrows, y, 2, ch - 4, th);
    gui_dirty = 1;
}

static void term_release(Window *w, int x, int y) {
    (void)w; (void)x; (void)y;
    sb_dragging = 0;
}

static void term_key(Window *w, int k) {
    (void)w;
    if (k == KEY_PGUP) { scroll_off += ROWS / 2; gui_dirty = 1; return; }
    if (k == KEY_PGDN) { scroll_off -= ROWS / 2; if (scroll_off < 0) scroll_off = 0; gui_dirty = 1; return; }
    scroll_off = 0;                                                       
    if (k == '\n') {
        term_putc('\n');
        line[llen] = 0;
        char tmp[200];
        for (int i = 0; i <= llen; i++) tmp[i] = line[i];
        execute(tmp);
        if (tcx != 0) term_putc('\n');
        prompt();
    } else if (k == '\b') {
        if (llen > 0 && tcx > 0) {
            while (llen > 0 && ((u8)line[llen - 1] & 0xC0) == 0x80) llen--;
            llen--; lchars--;
            tcx--; grid[tcy][tcx] = ' ';
        }
    } else if (k >= 32 && k < 0x1000 && k != 127) {
        char tmp[4];
        int l = utf8_encode((u32)k, tmp);
        if (llen + l >= (int)sizeof(line) - 1 || tcx >= COLS - 1) return;
        for (int i = 0; i < l; i++) { line[llen++] = tmp[i]; term_putc(tmp[i]); }
        lchars++;
    }
}

static void term_close(Window *w) { (void)w; kprintf_set_sink(null_sink); }

const AppOps term_ops = { G_APP_TERM, term_draw, term_click, term_move, term_release, term_key, term_close, 1 };

void term_create(void) {
    clear_grid();
    uneed = 0;
    kprintf_set_sink(term_putc);
    wm_open(&term_ops, COLS * 8 + 8 + SBW, ROWS * 16 + 8, 1, 0);
    say(M_WELCOME);
    say(M_HINT);
    kprintf("\n");
    prompt();
}
