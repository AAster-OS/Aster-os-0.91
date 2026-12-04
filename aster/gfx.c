#include "kernel.h"
#include "fontdata.h"

#define MAXW 1024
#define MAXH 768

int gfx_w, gfx_h, gfx_ready;
u32 gfx_blue, gfx_grey;

static u32 back[MAXW * MAXH];                            
static u8 *fbp;
static u32 fb_pitch;
static int fb_bpp = 32;
static int rpos, gpos, bpos;
static int clx0, cly0, clx1, cly1;                                              
static const u8 *glyph[256];
static int cur_x, cur_y, cur_drawn;

void gfx_init_raw(void *fb, int w, int h, int pitch, int rp, int gp, int bp) {
    fbp = fb;
    fb_pitch = (u32)pitch;
    gfx_w = w > MAXW ? MAXW : w;
    gfx_h = h > MAXH ? MAXH : h;
    rpos = rp; gpos = gp; bpos = bp;
    fb_bpp = 32;                             
    gfx_blue = gfx_rgb(0, 0, 170);
    gfx_grey = gfx_rgb(170, 170, 170);
    for (int i = 0; i < 256; i++) glyph[i] = 0;
    for (int i = 0; i < FONT_COUNT; i++) glyph[font_data[i][0]] = &font_data[i][1];
    gfx_clip_reset();
    gfx_ready = 1;
}

u32 gfx_rgb(u8 r, u8 g, u8 b) { return ((u32)r << rpos) | ((u32)g << gpos) | ((u32)b << bpos); }

void gfx_clip_reset(void) { clx0 = 0; cly0 = 0; clx1 = gfx_w; cly1 = gfx_h; }

void gfx_clip_set(int x, int y, int w, int h) {
    clx0 = x < 0 ? 0 : x;
    cly0 = y < 0 ? 0 : y;
    clx1 = x + w > gfx_w ? gfx_w : x + w;
    cly1 = y + h > gfx_h ? gfx_h : y + h;
}

void gfx_pixel(int x, int y, u32 c) {
    if (x < clx0 || x >= clx1 || y < cly0 || y >= cly1) return;
    back[y * gfx_w + x] = c;
}

void gfx_fill(int x, int y, int w, int h, u32 c) {
    int x0 = x < clx0 ? clx0 : x, y0 = y < cly0 ? cly0 : y;
    int x1 = x + w > clx1 ? clx1 : x + w, y1 = y + h > cly1 ? cly1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
        u32 *p = &back[yy * gfx_w];
        for (int xx = x0; xx < x1; xx++) p[xx] = c;
    }
}

void gfx_hline(int x, int y, int w, u32 c) { gfx_fill(x, y, w, 1, c); }
void gfx_vline(int x, int y, int h, u32 c) { gfx_fill(x, y, 1, h, c); }

void gfx_rect(int x, int y, int w, int h, u32 c) {
    gfx_hline(x, y, w, c);
    gfx_hline(x, y + h - 1, w, c);
    gfx_vline(x, y, h, c);
    gfx_vline(x + w - 1, y, h, c);
}

void gfx_line(int x0, int y0, int x1, int y1, u32 c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_disc(int cx, int cy, int r, u32 c) {
    for (int dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) dx++;
        gfx_hline(cx - dx, cy + dy, 2 * dx + 1, c);
    }
}

void gfx_circle(int cx, int cy, int r, u32 c) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_pixel(cx + x, cy + y, c); gfx_pixel(cx - x, cy + y, c);
        gfx_pixel(cx + x, cy - y, c); gfx_pixel(cx - x, cy - y, c);
        gfx_pixel(cx + y, cy + x, c); gfx_pixel(cx - y, cy + x, c);
        gfx_pixel(cx + y, cy - x, c); gfx_pixel(cx - y, cy - x, c);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

void gfx_invert(int x, int y, int w, int h) {
    int x0 = x < clx0 ? clx0 : x, y0 = y < cly0 ? cly0 : y;
    int x1 = x + w > clx1 ? clx1 : x + w, y1 = y + h > cly1 ? cly1 : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) back[yy * gfx_w + xx] ^= 0xFFFFFFu;
}

                                                              
void gfx_dither(int x, int y, int w, int h) {
    int x0 = x < clx0 ? clx0 : x, y0 = y < cly0 ? cly0 : y;
    int x1 = x + w > clx1 ? clx1 : x + w, y1 = y + h > cly1 ? cly1 : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            back[yy * gfx_w + xx] = ((xx + yy) & 1) ? GFX_WHITE : GFX_BLACK;
}

                                 
u8 gfx_cp866(u32 cp) {
    if (cp < 0x80) return (u8)cp;
    if (cp >= 0x410 && cp <= 0x42F) return (u8)(0x80 + (cp - 0x410));
    if (cp >= 0x430 && cp <= 0x43F) return (u8)(0xA0 + (cp - 0x430));
    if (cp >= 0x440 && cp <= 0x44F) return (u8)(0xE0 + (cp - 0x440));
    if (cp == 0x401) return 0xF0;
    if (cp == 0x451) return 0xF1;
    return '?';
}

                                                                        
                                                                  
                                                                        
                                                                           
void gfx_glyph(int x, int y, u8 code, u32 fg, u32 bg, int flags) {
    const u8 *g = glyph[code];
    if (!g) g = glyph['?'];
    int s = (flags & GT_SCALE2) ? 2 : 1;
    int bold = (flags & GT_BOLD) ? 1 : 0;
    int gw = 8 * s + bold, gh = 16 * s;

    if (flags & GT_BG) gfx_fill(x, y, gw, gh, bg);

                                                                   
    if (x + gw <= clx0 || y + gh <= cly0 || x >= clx1 || y >= cly1) return;

    for (int row = 0; row < 16; row++) {
        u8 b = g[row];
        if (!b) continue;
        int py = y + row * s;
        int ya = py < cly0 ? cly0 : py;
        int yb = py + s > cly1 ? cly1 : py + s;
        if (ya >= yb) continue;

        for (int col = 0; col < 8; col++) {
            if (!((b >> (7 - col)) & 1)) continue;
            int px = x + col * s;
            int pw = s + bold;
            int xa = px < clx0 ? clx0 : px;
            int xb = px + pw > clx1 ? clx1 : px + pw;
            if (xa >= xb) continue;
            for (int yy = ya; yy < yb; yy++) {
                u32 *row_ptr = &back[yy * gfx_w];
                for (int xx = xa; xx < xb; xx++) row_ptr[xx] = fg;
            }
        }
    }
}

int gfx_text(int x, int y, const char *str, u32 fg, u32 bg, int flags) {
    int adv = 8 * ((flags & GT_SCALE2) ? 2 : 1);
    u32 cp = 0;
    int need = 0;
    for (const u8 *s = (const u8 *)str; *s; s++) {
        u8 b = *s, code = 0;
        int have = 0;
        if (need && (b & 0xC0) == 0x80) {
            cp = (cp << 6) | (b & 0x3F);
            if (--need == 0) { code = gfx_cp866(cp); have = 1; }
        } else {
            need = 0;
            if (b >= 0xC0) {
                if ((b & 0xE0) == 0xC0)      { cp = b & 0x1F; need = 1; }
                else if ((b & 0xF0) == 0xE0) { cp = b & 0x0F; need = 2; }
                else                         { cp = b & 0x07; need = 3; }
            } else if (b >= 0x80) { code = '?'; have = 1; }
            else { code = b; have = 1; }
        }
        if (have) { gfx_glyph(x, y, code, fg, bg, flags); x += adv; }
    }
    return x;
}

int gfx_text_w(const char *s, int flags) {
    return (int)utf8_len(s) * 8 * ((flags & GT_SCALE2) ? 2 : 1);
}

                                          
                                                             
                                                                   
                                                                
#define CUR_W 11
#define CUR_H 16
static const char *cursor_img[CUR_H] = {
    "X          ",
    "XX         ",
    "X.X        ",
    "X..X       ",
    "X...X      ",
    "X....X     ",
    "X.....X    ",
    "X......X   ",
    "X.......X  ",
    "X........X ",
    "X.....XXXXX",
    "X..X..X    ",
    "X.X X..X   ",
    "XX  X..X   ",
    "X    X..X  ",
    "     XXXX  ",
};
static u32 cursor_save[CUR_W * CUR_H];

void gfx_flush(void) {
                                                                        
                                                                       
                                                                       
                                                                          
                                                                           
    int ccx = cur_drawn ? cur_x : -10000;
    int ccy = cur_drawn ? cur_y : -10000;

    for (int y = 0; y < gfx_h; y++) {
        const u32 *src = &back[y * gfx_w];
        u8 *dst = fbp + (u32)y * fb_pitch;
        int cursor_row = (y >= ccy && y < ccy + CUR_H) ? (y - ccy) : -1;

        if (fb_bpp == 32) {
            u32 *d = (u32 *)dst;
            for (int x = 0; x < gfx_w; x++) d[x] = src[x];
            if (cursor_row >= 0) {
                for (int i = 0; i < CUR_W; i++) {
                    int x = ccx + i;
                    if (x < 0 || x >= gfx_w) continue;
                    char c = cursor_img[cursor_row][i];
                    if (c == 'X') d[x] = GFX_BLACK;
                    else if (c == '.') d[x] = GFX_WHITE;
                }
            }
        } else {
            for (int x = 0; x < gfx_w; x++) {
                u32 c = src[x];
                dst[x*3+0] = (u8)(c & 0xFF);
                dst[x*3+1] = (u8)((c >> 8) & 0xFF);
                dst[x*3+2] = (u8)((c >> 16) & 0xFF);
            }
            if (cursor_row >= 0) {
                for (int i = 0; i < CUR_W; i++) {
                    int x = ccx + i;
                    if (x < 0 || x >= gfx_w) continue;
                    char cc = cursor_img[cursor_row][i];
                    if (cc != 'X' && cc != '.') continue;
                    u32 col = (cc == 'X') ? GFX_BLACK : GFX_WHITE;
                    dst[x*3+0] = (u8)(col & 0xFF);
                    dst[x*3+1] = (u8)((col >> 8) & 0xFF);
                    dst[x*3+2] = (u8)((col >> 16) & 0xFF);
                }
            }
        }
    }

                                                                    
                                                                      
                                                                     
    if (cur_drawn) {
        for (int j = 0; j < CUR_H; j++)
            for (int i = 0; i < CUR_W; i++) {
                int x = cur_x + i, y = cur_y + j;
                cursor_save[j * CUR_W + i] =
                    (x >= 0 && x < gfx_w && y >= 0 && y < gfx_h) ? back[y * gfx_w + x] : GFX_WHITE;
            }
    }
                                                                          
                                                                        
}

static void fb_put(int x, int y, u32 c) {
    if (x < 0 || x >= gfx_w || y < 0 || y >= gfx_h) return;
    *(u32 *)(fbp + (u32)y * fb_pitch + (u32)x * 4) = c;
}

static u32 fb_get(int x, int y) {
    if (x < 0 || x >= gfx_w || y < 0 || y >= gfx_h) return GFX_WHITE;
    return *(u32 *)(fbp + (u32)y * fb_pitch + (u32)x * 4);
}

                                                               
                                                          

                                                                   
                                                               
                                                                     
                                                                  

                                                                   
                                                               

                                       

                                                                      
                                                                     
                                                                    
                                                                 
                                                                  
static void cursor_hide(void) {
    if (!cur_drawn) return;
    for (int j = 0; j < CUR_H; j++)
        for (int i = 0; i < CUR_W; i++) {
            int x = cur_x + i, y = cur_y + j;
            if (x < 0 || x >= gfx_w || y < 0 || y >= gfx_h) continue;
            fb_put(x, y, cursor_save[j * CUR_W + i]);                                  
        }
    cur_drawn = 0;
}

void gfx_cursor_show_at(int x, int y) {
    if (cur_drawn && x == cur_x && y == cur_y) return;                                       
    cursor_hide();                                                                        
    cur_x = x; cur_y = y;
    for (int j = 0; j < CUR_H; j++)                                                         
        for (int i = 0; i < CUR_W; i++)
            cursor_save[j * CUR_W + i] = fb_get(x + i, y + j);
    for (int j = 0; j < CUR_H; j++) {                                             
        for (int i = 0; i < CUR_W; i++) {
            char c = cursor_img[j][i];
            if (c == 'X') fb_put(x + i, y + j, GFX_BLACK);
            else if (c == '.') fb_put(x + i, y + j, GFX_WHITE);
        }
    }
    cur_drawn = 1;
}

                                                               
void gfx_panic(const char *l1, const char *l2, const char *l3) {
    gfx_clip_reset();
    gfx_dither(0, 0, gfx_w, gfx_h);
    int w = 480, h = 170;
    int x = (gfx_w - w) / 2, y = (gfx_h - h) / 2;
    gfx_fill(x + 3, y + 3, w, h, GFX_BLACK);
    gfx_fill(x, y, w, h, GFX_WHITE);
    gfx_rect(x, y, w, h, GFX_BLACK);
    gfx_rect(x + 3, y + 3, w - 6, h - 6, GFX_BLACK);

    int bx = x + 40, by = y + 80;                               
    gfx_disc(bx, by, 18, GFX_BLACK);
    gfx_fill(bx - 6, by - 26, 12, 8, GFX_BLACK);
    gfx_line(bx + 4, by - 26, bx + 14, by - 38, GFX_BLACK);
    gfx_line(bx + 14, by - 38, bx + 22, by - 36, GFX_BLACK);
    gfx_line(bx + 22, by - 44, bx + 22, by - 30, GFX_BLACK);
    gfx_line(bx + 15, by - 37, bx + 29, by - 37, GFX_BLACK);
    gfx_fill(bx - 10, by - 10, 5, 5, GFX_WHITE);

    gfx_text(x + 90, y + 24, l1, GFX_BLACK, 0, GT_BOLD);
    gfx_text(x + 90, y + 64, l2, GFX_BLACK, 0, 0);
    gfx_text(x + 90, y + 88, l3, GFX_BLACK, 0, 0);
    gfx_text(x + 90, y + 130, tr(M_HALT), GFX_BLACK, 0, 0);
    gfx_flush();
}

                                           
static int boot_log_y = 0;

void boot_log(const char *msg) {
    if (!gfx_ready) { vga_puts(msg); vga_putc('\n'); return; }
    gfx_clip_reset();
    gfx_text(8, boot_log_y, msg, GFX_BLACK, GFX_WHITE, GT_BG);
    boot_log_y += 16;
    if (boot_log_y > gfx_h - 20) boot_log_y = 0;                                            
    gfx_flush();
}
