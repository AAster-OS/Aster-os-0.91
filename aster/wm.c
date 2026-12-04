#include "kernel.h"

#define MB_H 20

volatile int gui_dirty = 1;
const char *gui_nick = "user";

static Window wins[MAXWIN];
static int order[MAXWIN];
static int nord;

static int mx, my, cur_b, prev_b;
static int drag = -1, drag_dx, drag_dy;
static int capture = -1;
static int menu_open = -1;
static int net_popup = 0;
static int sel_icon = -1, last_icon = -1;
static u32 last_click_tick;
static int casc;
static u32 last_blink = 0xFFFFFFFF;

                                                              
Window *wm_open(const AppOps *ops, int cw, int ch, int inst, void *data) {
    int i;
    for (i = 0; i < MAXWIN; i++) if (!wins[i].used) break;
    if (i == MAXWIN) return 0;
    Window *w = &wins[i];
    w->used = 1; w->ops = ops; w->inst = inst; w->data = data;
                                                                             
                                                                         
                                                                        
                                  
    w->maxed = 0; w->sx = 0; w->sy = 0; w->sw = 0; w->sh = 0;
    w->w = cw + 2;
    w->h = ch + WIN_TB + 3;
    w->x = 40 + (casc % 6) * 28;
    w->y = MB_H + 16 + (casc % 6) * 28;
    casc++;
    if (w->x + w->w > gfx_w - 8) w->x = gfx_w - 8 - w->w;
    if (w->y + w->h > gfx_h - 8) w->y = gfx_h - 8 - w->h;
    if (w->x < 0) w->x = 0;
    if (w->y < MB_H) w->y = MB_H;
    order[nord++] = i;
    gui_dirty = 1;
    return w;
}

static void raise_idx(int idx) {
    int k;
    for (k = 0; k < nord; k++) if (order[k] == idx) break;
    if (k == nord) return;
    for (; k < nord - 1; k++) order[k] = order[k + 1];
    order[nord - 1] = idx;
    gui_dirty = 1;
}

void wm_raise_win(Window *w) { raise_idx((int)(w - wins)); }

void wm_toggle_maximize(Window *w) {
    if (!w->maxed) {
        w->sx = w->x; w->sy = w->y; w->sw = w->w; w->sh = w->h;
                                                                            
                                                                          
                                                                             
                                                                      
        w->x = 4; w->y = MB_H + 2;
        w->w = gfx_w - 8;
        w->h = gfx_h - MB_H - 6;
        w->maxed = 1;
    } else {
        w->x = w->sx; w->y = w->sy; w->w = w->sw; w->h = w->sh;
        w->maxed = 0;
    }
    gui_dirty = 1;
}

void wm_close(Window *w) {
    int idx = (int)(w - wins);
    if (!w->used) return;
    if (w->ops->close) w->ops->close(w);
    w->used = 0;
    int k;
    for (k = 0; k < nord; k++) if (order[k] == idx) break;
    for (; k < nord - 1; k++) order[k] = order[k + 1];
    if (nord > 0) nord--;
    if (drag == idx) drag = -1;
    if (capture == idx) capture = -1;
    gui_dirty = 1;
}

Window *wm_find(const AppOps *ops) {
    for (int k = nord - 1; k >= 0; k--)
        if (wins[order[k]].ops == ops) return &wins[order[k]];
    return 0;
}

static int hit_window(int x, int y) {
    for (int k = nord - 1; k >= 0; k--) {
        Window *w = &wins[order[k]];
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) return order[k];
    }
    return -1;
}

static void win_title(Window *w, char *buf, int n) {
    const char *t = tr(w->ops->title_id);
    if (w->inst > 1) ksnprintf(buf, (size_t)n, "%s %u", t, (u32)w->inst);
    else ksnprintf(buf, (size_t)n, "%s", t);
}

static void draw_window(Window *w, int active) {
    int x = w->x, y = w->y, ww = w->w, hh = w->h;

    gfx_fill(x + 2, y + hh, ww, 2, GFX_BLACK);                        
    gfx_fill(x + ww, y + 2, 2, hh, GFX_BLACK);
    gfx_fill(x, y, ww, hh, GFX_WHITE);
    gfx_rect(x, y, ww, hh, GFX_BLACK);

    if (active) {                                                                                        
        for (int r = y + 4; r <= y + 16; r += 2) gfx_hline(x + 1, r, ww - 2, GFX_BLACK);
    } else {
                                                                          
                                                                                
    }
    gfx_hline(x, y + WIN_TB + 1, ww, GFX_BLACK);

    char title[64];
    win_title(w, title, sizeof(title));
    int tw = gfx_text_w(title, active ? GT_BOLD : 0) + (active ? 1 : 0);
    int tx = x + (ww - tw) / 2;
    if (active) gfx_fill(tx - 8, y + 1, tw + 16, WIN_TB, GFX_WHITE);
    gfx_text(tx, y + 3, title, GFX_BLACK, 0, active ? GT_BOLD : 0);

                                                                           
                                                                       
                                                                         
                                                 
    if (active) {
        gfx_fill(x + 8, y + 4, 13, 13, GFX_WHITE);
        gfx_rect(x + 9, y + 5, 11, 11, GFX_BLACK);
    } else {
        gfx_fill(x + 8, y + 4, 13, 13, gfx_grey);
        gfx_rect(x + 9, y + 5, 11, 11, gfx_grey);
        gfx_pixel(x + 9, y + 5, GFX_BLACK);
        gfx_pixel(x + 19, y + 5, GFX_BLACK);
        gfx_pixel(x + 9, y + 15, GFX_BLACK);
        gfx_pixel(x + 19, y + 15, GFX_BLACK);
    }

                                                                          
                                                                       
    int zx = x + ww - 21;
    if (active) {
        gfx_fill(zx, y + 4, 13, 13, GFX_WHITE);
        gfx_rect(zx + 1, y + 5, 11, 11, GFX_BLACK);
        gfx_rect(zx + 3, y + 7, 7, 7, GFX_BLACK);
    } else {
        gfx_fill(zx, y + 4, 13, 13, gfx_grey);
        gfx_pixel(zx + 1, y + 5, GFX_BLACK);
        gfx_pixel(zx + 11, y + 5, GFX_BLACK);
        gfx_pixel(zx + 1, y + 15, GFX_BLACK);
        gfx_pixel(zx + 11, y + 15, GFX_BLACK);
    }

    int cx = WIN_CX(w), cy = WIN_CY(w), cw = ww - 2, ch = hh - WIN_TB - 3;
    gfx_clip_set(cx, cy, cw, ch);
    if (w->ops->draw) w->ops->draw(w, cx, cy, cw, ch);
    gfx_clip_reset();
}

                                                              
typedef struct { const char *label; int act; } MItem;

#define A_RESTART  1
#define A_SHUTDOWN 2
#define A_CLOSE    3
#define A_APP      100

static int menu_items(int m, MItem *it) {
    int n = 0;
    if (m == 0) {
        it[n].label = tr(G_RESTART);    it[n++].act = A_RESTART;
        it[n].label = tr(G_SHUTDOWN);   it[n++].act = A_SHUTDOWN;
    } else if (m == 1) {
        it[n].label = tr(G_NEW_NOTE);   it[n++].act = A_APP + APP_NOTES;
        it[n].label = tr(G_CLOSE);      it[n++].act = A_CLOSE;
    } else {
        it[n].label = tr(G_APP_NOTES);  it[n++].act = A_APP + APP_NOTES;
        it[n].label = tr(G_APP_CALC);   it[n++].act = A_APP + APP_CALC;
        it[n].label = tr(G_APP_PAINT);  it[n++].act = A_APP + APP_PAINT;
        it[n].label = tr(G_APP_TERM);   it[n++].act = A_APP + APP_TERM;
        it[n].label = tr(G_APP_CLOCK);  it[n++].act = A_APP + APP_CLOCK;
        it[n].label = tr(G_APP_MINES);  it[n++].act = A_APP + APP_MINES;
    }
    return n;
}

static void menu_geom(int m, int *x, int *w) {
    int px = 6;
    for (int i = 0; i <= m; i++) {
        int tw;
        if (i == 0) tw = 28;
        else if (i == 1) tw = gfx_text_w(tr(G_MENU_FILE), 0) + 20;
        else tw = gfx_text_w(tr(G_MENU_APPS), 0) + 20;
        if (i == m) { *x = px; *w = tw; return; }
        px += tw;
    }
}

static int menu_title_hit(void) {
    if (my >= MB_H - 1) return -1;
    for (int m = 0; m < 3; m++) {
        int x, w;
        menu_geom(m, &x, &w);
        if (mx >= x && mx < x + w) return m;
    }
    return -1;
}

static void dropdown_rect(int m, int *x, int *y, int *w, int *h) {
    MItem it[8];
    int n = menu_items(m, it), mw = 0, mh = 0, tx, tw;
    for (int i = 0; i < n; i++) {
        if (it[i].act < 0) { mh += 8; continue; }
        int lw = gfx_text_w(it[i].label, 0);
        if (lw > mw) mw = lw;
        mh += 20;
    }
    menu_geom(m, &tx, &tw);
    *x = tx; *y = MB_H - 1; *w = mw + 32; *h = mh + 4;
}

                                                  
static int dropdown_hit(int m, int *act) {
    MItem it[8];
    int n = menu_items(m, it), x, y, w, h;
    dropdown_rect(m, &x, &y, &w, &h);
    if (mx < x || mx >= x + w || my < y || my >= y + h) return -1;
    int yy = y + 2;
    for (int i = 0; i < n; i++) {
        int ih = it[i].act < 0 ? 8 : 20;
        if (my >= yy && my < yy + ih) { if (it[i].act < 0) return -1; *act = it[i].act; return i; }
        yy += ih;
    }
    return -1;
}

static void draw_logo(int x, int y, int s, u32 c) {                                          
    int cx = x + s / 2, cy = y + s / 2, r = s / 2;
    gfx_vline(cx, y, s, c);
    gfx_hline(x, cy, s, c);
    gfx_line(x, y, x + s - 1, y + s - 1, c);
    gfx_line(x + s - 1, y, x, y + s - 1, c);
    gfx_vline(cx + 1, y, s, c);
    gfx_hline(x, cy + 1, s, c);
    (void)r;
}

static void draw_menubar(void) {
    int sw = gfx_w;
    gfx_fill(0, 0, sw, MB_H, GFX_WHITE);
    gfx_hline(0, MB_H - 1, sw, GFX_BLACK);

    for (int m = 0; m < 3; m++) {
        int x, w;
        menu_geom(m, &x, &w);
        u32 fg = GFX_BLACK;
        if (menu_open == m) { gfx_fill(x, 0, w, MB_H - 1, GFX_BLACK); fg = GFX_WHITE; }
        if (m == 0) draw_logo(x + 7, 2, 14, fg);
        else gfx_text(x + 10, 2, tr(m == 1 ? G_MENU_FILE : G_MENU_APPS), fg, 0, 0);
    }

    int y, mo, d, h, mi, s;
    rtc_read(&y, &mo, &d, &h, &mi, &s);
    char t[16];
    ksnprintf(t, sizeof(t), "%02u:%02u", (u32)h, (u32)mi);
    int tw = gfx_text_w(t, 0);
    gfx_text(sw - tw - 14, 2, t, GFX_BLACK, 0, 0);
    const char *lay = kb_layout() ? "RU" : "EN";
    int lw = gfx_text_w(lay, GT_BOLD) + 1;
    gfx_text(sw - tw - 14 - lw - 16, 2, lay, GFX_BLACK, 0, GT_BOLD);

                     
    int nx = sw - tw - 14 - lw - 16 - 28;
    if (net_present() && net_ip) {
                                             
        gfx_circle(nx + 9, 10, 7, GFX_BLACK);
        gfx_vline(nx + 9, 3, 14, GFX_BLACK);
        gfx_hline(nx + 2, 10, 14, GFX_BLACK);
        gfx_hline(nx + 4, 6, 10, GFX_BLACK);
        gfx_hline(nx + 4, 14, 10, GFX_BLACK);
    } else if (net_present()) {
                                    
        gfx_circle(nx + 9, 10, 7, GFX_BLACK);
        gfx_vline(nx + 9, 3, 14, GFX_BLACK);
        gfx_hline(nx + 2, 10, 14, GFX_BLACK);
    } else {
                               
        gfx_line(nx + 4, 4, nx + 14, 16, GFX_BLACK);
        gfx_line(nx + 14, 4, nx + 4, 16, GFX_BLACK);
    }
}

static void draw_dropdown(void) {
    MItem it[8];
    int m = menu_open, n = menu_items(m, it), x, y, w, h;
    dropdown_rect(m, &x, &y, &w, &h);
    gfx_fill(x + 2, y + h, w, 2, GFX_BLACK);
    gfx_fill(x + w, y + 2, 2, h, GFX_BLACK);
    gfx_fill(x, y, w, h, GFX_WHITE);
    gfx_rect(x, y, w, h, GFX_BLACK);
    int yy = y + 2, act = -1;
    int hov = dropdown_hit(m, &act);
    for (int i = 0; i < n; i++) {
        if (it[i].act < 0) {
            for (int px = x + 2; px < x + w - 2; px += 2) gfx_pixel(px, yy + 4, GFX_BLACK);
            yy += 8;
            continue;
        }
        if (i == hov) {
            gfx_fill(x + 1, yy, w - 2, 20, GFX_BLACK);
            gfx_text(x + 16, yy + 2, it[i].label, GFX_WHITE, 0, 0);
        } else {
            gfx_text(x + 16, yy + 2, it[i].label, GFX_BLACK, 0, 0);
        }
        yy += 20;
    }
}

                                                                               
#define NICONS 7
static const struct { int app, label; } icons[NICONS] = {
    {APP_NOTES, G_APP_NOTES}, {APP_CALC, G_APP_CALC},
    {APP_PAINT, G_APP_PAINT}, {APP_TERM, G_APP_TERM}, {APP_CLOCK, G_APP_CLOCK},
    {APP_BROWSER, G_APP_BROWSER}, {APP_MINES, G_APP_MINES},
};

static int icon_cx(void) { return gfx_w - 60; }
static int icon_y(int i) {
    int spacing = (gfx_h - MB_H - 62) / NICONS;
    if (spacing > 84) spacing = 84;
    if (spacing < 58) spacing = 58;
    return MB_H + 8 + i * spacing;
}

static void draw_icon_art(int app, int x, int y) {
    const u32 K = GFX_BLACK, W = GFX_WHITE;
    switch (app) {
    case APP_NOTES:                                              
        gfx_fill(x + 5, y + 1, 22, 30, W); gfx_rect(x + 5, y + 1, 22, 30, K);
        gfx_fill(x + 20, y + 2, 6, 6, K);
        gfx_fill(x + 20, y + 2, 5, 5, W);
        gfx_line(x + 20, y + 1, x + 26, y + 7, K);
        gfx_hline(x + 20, y + 7, 7, K); gfx_vline(x + 20, y + 1, 7, K);
        for (int i = 0; i < 4; i++) gfx_hline(x + 9, y + 12 + i * 4, i == 3 ? 8 : 14, K);
        break;
    case APP_CALC:                                                    
        gfx_fill(x + 5, y + 1, 22, 30, W); gfx_rect(x + 5, y + 1, 22, 30, K);
        gfx_rect(x + 8, y + 4, 16, 7, K);
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++)
            gfx_fill(x + 9 + c * 6, y + 14 + r * 5, 3, 3, K);
        break;
    case APP_PAINT:                                                        
        gfx_fill(x + 2, y + 2, 28, 28, W); gfx_rect(x + 2, y + 2, 28, 28, K);
        gfx_line(x + 7, y + 25, x + 23, y + 9, K);
        gfx_line(x + 8, y + 25, x + 24, y + 9, K);
        gfx_line(x + 7, y + 24, x + 23, y + 8, K);
        gfx_line(x + 5, y + 27, x + 8, y + 24, K);
        gfx_fill(x + 22, y + 6, 4, 4, K);
        break;
    case APP_TERM:                                                    
        gfx_fill(x + 1, y + 3, 30, 24, W); gfx_rect(x + 1, y + 3, 30, 24, K);
        gfx_fill(x + 4, y + 6, 24, 18, K);
        gfx_glyph(x + 7, y + 6, '>', W, 0, 0);
        gfx_glyph(x + 15, y + 6, '_', W, 0, 0);
        gfx_fill(x + 10, y + 27, 12, 3, K);
        break;
    case APP_BROWSER:                                                     
        gfx_circle(x + 16, y + 16, 14, K);
        gfx_vline(x + 16, y + 2, 28, K);
        gfx_hline(x + 2, y + 16, 28, K);
        gfx_circle(x + 16, y + 16, 8, K);
        gfx_hline(x + 3, y + 10, 26, K);
        gfx_hline(x + 3, y + 22, 26, K);
        break;
    case APP_MINES:                                                    
        gfx_fill(x + 2, y + 2, 28, 28, W); gfx_rect(x + 2, y + 2, 28, 28, K);
        gfx_hline(x + 2, y + 11, 28, K); gfx_hline(x + 2, y + 20, 28, K);
        gfx_vline(x + 11, y + 2, 28, K); gfx_vline(x + 20, y + 2, 28, K);
        gfx_disc(x + 16, y + 16, 4, K);
        gfx_line(x + 16, y + 8, x + 16, y + 11, K);
        gfx_line(x + 16, y + 21, x + 16, y + 24, K);
        gfx_line(x + 8, y + 16, x + 11, y + 16, K);
        gfx_line(x + 21, y + 16, x + 24, y + 16, K);
        break;
    case APP_CLOCK:                                            
        gfx_disc(x + 16, y + 16, 14, W); gfx_circle(x + 16, y + 16, 14, K); gfx_circle(x + 16, y + 16, 13, K);
        gfx_line(x + 16, y + 16, x + 16, y + 6, K);
        gfx_line(x + 16, y + 16, x + 23, y + 16, K);
        gfx_fill(x + 15, y + 15, 3, 3, K);
        break;
    }
}

static void icon_rects(int i, int *ix, int *iy, int *lx, int *lw) {
    int tw = gfx_text_w(tr(icons[i].label), 0);
    *ix = icon_cx() - 16;
    *iy = icon_y(i);
    *lw = tw + 8;
    *lx = icon_cx() - *lw / 2;
}

static void draw_icons(void) {
    for (int i = 0; i < NICONS; i++) {
        int ix, iy, lx, lw;
        icon_rects(i, &ix, &iy, &lx, &lw);
        draw_icon_art(icons[i].app, ix, iy);
        gfx_fill(lx, iy + 36, lw, 18, GFX_WHITE);
        gfx_text(lx + 4, iy + 37, tr(icons[i].label), GFX_BLACK, 0, 0);
        if (i == sel_icon) {
            gfx_invert(ix - 3, iy - 3, 38, 38);
            gfx_invert(lx, iy + 36, lw, 18);
        }
    }
}

static int icon_hit(void) {
    for (int i = 0; i < NICONS; i++) {
        int ix, iy, lx, lw;
        icon_rects(i, &ix, &iy, &lx, &lw);
        int x0 = lx < ix - 3 ? lx : ix - 3, x1 = (lx + lw) > (ix + 35) ? lx + lw : ix + 35;
        if (mx >= x0 && mx < x1 && my >= iy - 3 && my < iy + 54) return i;
    }
    return -1;
}

                                                                         
static void round_corners(void) {
    for (int y = 0; y < 6; y++)
        for (int x = 0; x < 6; x++) {
            int dx = 2 * (6 - x) - 1, dy = 2 * (6 - y) - 1;
            if (dx * dx + dy * dy > 144) {
                gfx_pixel(x, y, GFX_BLACK);
                gfx_pixel(gfx_w - 1 - x, y, GFX_BLACK);
                gfx_pixel(x, gfx_h - 1 - y, GFX_BLACK);
                gfx_pixel(gfx_w - 1 - x, gfx_h - 1 - y, GFX_BLACK);
            }
        }
}

static void draw_net_popup(void) {
    int pw = 280, ph = net_present() ? 120 : 60;
    int px = gfx_w - pw - 4, py = MB_H;
    gfx_fill(px+2, py+ph, pw, 2, GFX_BLACK);
    gfx_fill(px+pw, py+2, 2, ph, GFX_BLACK);
    gfx_fill(px, py, pw, ph, GFX_WHITE);
    gfx_rect(px, py, pw, ph, GFX_BLACK);

    if (!net_present()) {
        gfx_text(px+12, py+10, tr(G_NET_NONE), GFX_BLACK, 0, 0);
        return;
    }
    char buf[64];
    ksnprintf(buf, sizeof(buf), "MAC: %02x:%02x:%02x:%02x:%02x:%02x",
              net_mac[0],net_mac[1],net_mac[2],net_mac[3],net_mac[4],net_mac[5]);
    gfx_text(px+12, py+10, buf, GFX_BLACK, 0, 0);

    if (net_ip) {
        char sip[16], sgw[16], sdns[16];
        net_ip_str(net_ip, sip);
        net_ip_str(net_gw, sgw);
        net_ip_str(net_dns, sdns);
        ksnprintf(buf, sizeof(buf), "IP:  %s", sip);
        gfx_text(px+12, py+30, buf, GFX_BLACK, 0, 0);
        ksnprintf(buf, sizeof(buf), "GW:  %s", sgw);
        gfx_text(px+12, py+50, buf, GFX_BLACK, 0, 0);
        ksnprintf(buf, sizeof(buf), "DNS: %s", sdns);
        gfx_text(px+12, py+70, buf, GFX_BLACK, 0, 0);
                                           
        gfx_rect(px+12, py+95, 80, 18, GFX_BLACK);
        gfx_text(px+12+8, py+97, "Reconnect", GFX_BLACK, 0, 0);
    } else {
        gfx_text(px+12, py+30, tr(M_NET_NOIP), GFX_BLACK, 0, 0);
        gfx_rect(px+12, py+55, 60, 18, GFX_BLACK);
        gfx_text(px+12+8, py+57, "Connect", GFX_BLACK, 0, 0);
    }
}

static void render(void) {
    gfx_clip_reset();
    gfx_dither(0, 0, gfx_w, gfx_h);
                                                                  
                                               
    {
        char build[40];
        ksnprintf(build, sizeof(build), "Aster OS v%s build %s", ASTER_VERSION, __TIME__);
        gfx_fill(2, gfx_h - 16, gfx_text_w(build,0)+6, 14, GFX_WHITE);
        gfx_text(4, gfx_h - 15, build, GFX_BLACK, 0, 0);
    }
    draw_icons();
    for (int k = 0; k < nord; k++) draw_window(&wins[order[k]], k == nord - 1);
    draw_menubar();
    if (menu_open >= 0) draw_dropdown();
    if (net_popup) draw_net_popup();
    round_corners();
}

                                                                  
void system_restart(void) {
    outb(0x64, 0xFE);
    cpu_stop();
}

void system_shutdown(void) {
                                                                     
                                                                  
                                                                   
    outw(0x604, 0x2000);                                
    outw(0xB004, 0x2000);                               
    acpi_poweroff();                                                     

                                                                      
                                                                            
    gfx_clip_reset();
    gfx_fill(0, 0, gfx_w, gfx_h, GFX_BLACK);
    gfx_flush();
    cpu_stop();
}

static void do_action(int act) {
    if (act == A_RESTART) system_restart();
    else if (act == A_SHUTDOWN) system_shutdown();
    else if (act == A_CLOSE) { if (nord > 0) wm_close(&wins[order[nord - 1]]); }
    else if (act >= A_APP) app_launch(act - A_APP);
    gui_dirty = 1;
}

                                                                           
static void on_press(void) {
    if (menu_open >= 0) {
        int act = -1;
        if (dropdown_hit(menu_open, &act) >= 0) { menu_open = -1; do_action(act); return; }
        int m = menu_title_hit();
        menu_open = (m >= 0 && m != menu_open) ? m : -1;
        gui_dirty = 1;
        return;
    }
    if (my < MB_H) {
                                          
        {
            int sw = gfx_w;
            int y2, mo, d, hh, mi, ss;
            rtc_read(&y2, &mo, &d, &hh, &mi, &ss);
            char t[16]; ksnprintf(t, sizeof(t), "%02u:%02u", (u32)hh, (u32)mi);
            int tw = gfx_text_w(t, 0);
            const char *lay = kb_layout() ? "RU" : "EN";
            int lw = gfx_text_w(lay, GT_BOLD) + 1;
            int nx = sw - tw - 14 - lw - 16 - 28;
            if (mx >= nx && mx < nx + 20) {
                net_popup ^= 1;
                menu_open = -1;
                gui_dirty = 1;
                return;
            }
        }
        int m = menu_title_hit();
        if (m >= 0) { menu_open = m; net_popup = 0; }
        gui_dirty = 1;
        return;
    }
    net_popup = 0;

    int wi = hit_window(mx, my);
    if (wi >= 0) {
        Window *w = &wins[wi];
        raise_idx(wi);
        sel_icon = -1;
        int rx = mx - w->x, ry = my - w->y;
        if (ry <= WIN_TB + 1) {
            if (rx >= 8 && rx < 21 && ry >= 4 && ry < 17) { wm_close(w); return; }
            int zx_rel = w->w - 21;
            if (rx >= zx_rel && rx < zx_rel + 13 && ry >= 4 && ry < 17) {
                wm_toggle_maximize(w);
                return;
            }
            if (w->maxed) return;                                                 
            drag = wi; drag_dx = rx; drag_dy = ry;
            return;
        }
        capture = wi;
        if (w->ops->click) w->ops->click(w, mx - WIN_CX(w), my - WIN_CY(w), cur_b);
        gui_dirty = 1;
        return;
    }

    int ic = icon_hit();
    u32 now = timer_ticks();
    if (ic >= 0) {
        if (ic == last_icon && now - last_click_tick < 60) {
            last_icon = -1;
            app_launch(icons[ic].app);
        } else {
            last_icon = ic;
            last_click_tick = now;
        }
    } else {
        last_icon = -1;
    }
    sel_icon = ic;
    gui_dirty = 1;
}

static void on_drag(void) {
    if (drag >= 0) {
        Window *w = &wins[drag];
        int nx = mx - drag_dx, ny = my - drag_dy;
        if (ny < MB_H) ny = MB_H;
        if (ny > gfx_h - 24) ny = gfx_h - 24;
        if (nx < 60 - w->w) nx = 60 - w->w;
        if (nx > gfx_w - 60) nx = gfx_w - 60;
        w->x = nx; w->y = ny;
        gui_dirty = 1;
    } else if (capture >= 0) {
        Window *w = &wins[capture];
        if (w->ops->move) w->ops->move(w, mx - WIN_CX(w), my - WIN_CY(w), cur_b);
        gui_dirty = 1;
    }
}

static void on_release(void) {
    if (capture >= 0) {
        Window *w = &wins[capture];
        if (w->ops->release) w->ops->release(w, mx - WIN_CX(w), my - WIN_CY(w));
        gui_dirty = 1;
    }
                                    
    if (net_popup && prev_b) {
        int pw = 280;
        int px = gfx_w - pw - 4, py = MB_H;
        int bx = px+12, by = net_ip ? py+95 : py+55;
        if (mx >= bx && mx < bx+80 && my >= by && my < by+18) {
            net_popup = 0;
            net_dhcp_restart();
            gui_dirty = 1;
        }
    }
    capture = -1;
    drag = -1;
}

void gui_mouse(int x, int y, int b) {
    int moved = (x != mx || y != my);
    mx = x; my = y; cur_b = b;
    if (b && !prev_b) on_press();
    else if (b) on_drag();
    else if (!b && prev_b) on_release();
    else if (moved && menu_open >= 0) {
        int m = menu_title_hit();
        if (m >= 0 && m != menu_open) menu_open = m;
        gui_dirty = 1;
    }
    prev_b = b;
}

void gui_key(int k) {
                                                                 
                                                                            
    static int kb_step = 10;
    int moved = 0;
    if (k == KEY_UP)    { gui_mouse(mx, my - kb_step, cur_b); moved=1; gui_dirty=1; }
    if (k == KEY_DOWN)  { gui_mouse(mx, my + kb_step, cur_b); moved=1; gui_dirty=1; }
    if (k == KEY_LEFT)  { gui_mouse(mx - kb_step, my, cur_b); moved=1; gui_dirty=1; }
    if (k == KEY_RIGHT) { gui_mouse(mx + kb_step, my, cur_b); moved=1; gui_dirty=1; }
    if (moved) return;
    if (menu_open >= 0) {
        if (k == 27) menu_open = -1;
        gui_dirty = 1;
        return;
    }
    if (nord > 0) {
        Window *w = &wins[order[nord - 1]];
        if (w->ops->key) w->ops->key(w, k);
    }
    gui_dirty = 1;
}

                                                                       
                                                                            
                                                                     
                                                                   
                                                      
static int someone_needs_blink(void) {
    for (int k = 0; k < nord; k++) {
        const AppOps *o = wins[order[k]].ops;
        if (o == &term_ops || o == &notes_ops || o == &clock_ops) return 1;
    }
    return 0;
}

void gui_frame(void) {
    if (someone_needs_blink()) {
        u32 t = timer_ticks() / 50;                                                                    
        if (t != last_blink) { last_blink = t; gui_dirty = 1; }
    }
    if (gui_dirty) {
        gui_dirty = 0;
        render();
        gfx_flush();                                                                   
    }
                                                                        
                                                                       
                                                                   
                                                                       
    gfx_cursor_show_at(mx, my);
}

void gui_init(const char *nick) {
    gui_nick = nick;
    mx = gfx_w / 2; my = gfx_h / 2;
    gui_dirty = 1;
}

void gui_run(const char *nick) {
    gui_init(nick);
    mouse_ev_t e;
    while (mouse_poll(&e)) { }
    for (;;) {
        while (mouse_poll(&e)) gui_mouse(e.x, e.y, e.b);
                                                                        
        for (int i = 0; i < 8; i++) xhci_poll();
        if (xhci_mouse_present()) {
            int dx, dy, btn;
            xhci_get_mouse(&dx, &dy, &btn);
            if (dx || dy || btn != cur_b) {
                int nx = mx + dx, ny = my + dy;
                if (nx < 0) nx = 0;
                if (nx >= gfx_w) nx = gfx_w - 1;
                if (ny < 0) ny = 0;
                if (ny >= gfx_h) ny = gfx_h - 1;
                gui_mouse(nx, ny, btn);
            }
        }
        int k;
        while ((k = kb_poll()) != -1) gui_key(k);
        gui_frame();
        cpu_wait();
    }
}
