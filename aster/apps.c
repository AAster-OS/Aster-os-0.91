#include "kernel.h"
#include "sin60.h"

                                                                             
#define NOTE_MAX 4096
typedef struct { char buf[NOTE_MAX]; int len; } Note;
static Note notes[3];
static int note_used[3];

                                                            
static int note_layout(const char *s, int len, int cols, int rows, int skip, int draw,
                       int x0, int y0, int *ecol) {
    int line = 0, col = 0;
    u32 cp = 0; int need = 0;
    for (int i = 0; i < len; i++) {
        u8 b = (u8)s[i];
        u8 code = 0; int have = 0;
        if (need && (b & 0xC0) == 0x80) {
            cp = (cp << 6) | (b & 0x3F);
            if (--need == 0) { code = gfx_cp866(cp); have = 1; }
        } else {
            need = 0;
            if (b >= 0xC0) { if ((b & 0xE0) == 0xC0) { cp = b & 0x1F; need = 1; } else { cp = b & 7; need = 3; } }
            else if (b == '\n') { line++; col = 0; }
            else if (b >= 0x20 && b < 0x80) { code = b; have = 1; }
        }
        if (!have) continue;
        if (col >= cols) { line++; col = 0; }
        if (draw && line >= skip && line - skip < rows)
            gfx_glyph(x0 + col * 8, y0 + (line - skip) * 16, code, GFX_BLACK, 0, 0);
        col++;
    }
    *ecol = col;
    return line + 1;
}

#define NOTES_W 400
#define NOTES_H 300
static void notes_draw(Window *w, int cx, int cy, int cw, int ch) {
    Note *n = w->data;
    int ox = cw > NOTES_W ? (cw - NOTES_W) / 2 : 0;
    int oy = ch > NOTES_H ? (ch - NOTES_H) / 2 : 0;
    cx += ox; cy += oy; cw = NOTES_W; ch = NOTES_H;
    int cols = (cw - 12) / 8, rows = (ch - 12) / 16, ecol;
    int total = note_layout(n->buf, n->len, cols, rows, 0, 0, 0, 0, &ecol);
    int skip = total > rows ? total - rows : 0;
    note_layout(n->buf, n->len, cols, rows, skip, 1, cx + 6, cy + 6, &ecol);
    int line = total - 1 - skip;
    if ((timer_ticks() / 50) % 2 == 0)
        gfx_fill(cx + 6 + ecol * 8, cy + 6 + line * 16 + 1, 8, 14, GFX_BLACK);
}

static void notes_key(Window *w, int k) {
    Note *n = w->data;
    if (k == '\b') {
        if (n->len > 0) {
            while (n->len > 0 && ((u8)n->buf[n->len - 1] & 0xC0) == 0x80) n->len--;
            n->len--;
        }
    } else if (k == '\n' || (k >= 32 && k < 0x1000 && k != 127)) {
        char tmp[4];
        int l = (k == '\n') ? (tmp[0] = '\n', 1) : utf8_encode((u32)k, tmp);
        if (n->len + l < NOTE_MAX) { for (int i = 0; i < l; i++) n->buf[n->len++] = tmp[i]; }
    }
}

static void notes_close(Window *w) { note_used[w->inst - 1] = 0; }

const AppOps notes_ops = { G_APP_NOTES, notes_draw, 0, 0, 0, notes_key, notes_close };

                                                                                 
static int c_acc, c_cur, c_fresh = 1, c_err;
static char c_op;

static int calc_apply(int a, int b, char op) {
    switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': if (b == 0) { c_err = 1; return 0; } return a / b;
    }
    return b;
}

static void calc_press(int ch) {
    if (ch >= '0' && ch <= '9') {
        if (c_err) { c_acc = c_cur = 0; c_op = 0; c_err = 0; }
        if (c_fresh) { c_cur = 0; c_fresh = 0; }
        if (c_cur < 100000000) c_cur = c_cur * 10 + (ch - '0');
    } else if (ch == 'C') {
        c_acc = c_cur = 0; c_op = 0; c_err = 0; c_fresh = 1;
    } else if (ch == '+' || ch == '-' || ch == '*' || ch == '/' || ch == '=') {
        if (c_err) return;
        if (c_op && !c_fresh) c_cur = calc_apply(c_acc, c_cur, c_op);
        c_acc = c_cur; c_fresh = 1;
        c_op = (ch == '=') ? 0 : (char)ch;
    }
}

static const char calc_keys[16] = {'7','8','9','/', '4','5','6','*', '1','2','3','-', 'C','0','=','+'};

#define CALC_W 240
#define CALC_H 256
static void calc_offset(int ww, int wh, int *ox, int *oy) {
    *ox = ww > CALC_W ? (ww - CALC_W) / 2 : 0;
    *oy = wh > CALC_H ? (wh - CALC_H) / 2 : 0;
}

static void calc_draw(Window *w, int cx, int cy, int cw, int ch) {
    (void)w;
    int ox, oy; calc_offset(cw, ch, &ox, &oy);
    cx += ox; cy += oy; cw = CALC_W; ch = CALC_H;
    gfx_rect(cx + 8, cy + 8, cw - 16, 40, GFX_BLACK);
    gfx_rect(cx + 10, cy + 10, cw - 20, 36, GFX_BLACK);
    char t[16];
    if (c_err) ksnprintf(t, sizeof(t), "Error");
    else ksnprintf(t, sizeof(t), "%d", c_cur);
    int tw = gfx_text_w(t, GT_SCALE2);
    gfx_text(cx + cw - 16 - tw, cy + 16, t, GFX_BLACK, 0, GT_SCALE2);

    for (int i = 0; i < 16; i++) {
        int bx = cx + 8 + (i % 4) * 56, by = cy + 56 + (i / 4) * 48;
        char k = calc_keys[i];
        int op = (k == '+' || k == '-' || k == '*' || k == '/' || k == '=');
        char s[2] = {k, 0};
        gfx_rect(bx, by, 52, 44, GFX_BLACK);
        gfx_rect(bx + 1, by + 1, 50, 42, GFX_BLACK);
        if (op) gfx_fill(bx + 3, by + 3, 46, 38, GFX_BLACK);
        gfx_text(bx + 26 - 4, by + 14, s, op ? GFX_WHITE : GFX_BLACK, 0, GT_BOLD);
    }
}

static void calc_click(Window *w, int x, int y, int btn) {
    (void)btn;
    int ox, oy; calc_offset(w->w - 2, w->h - WIN_TB - 3, &ox, &oy);
    x -= ox; y -= oy;
    int c = (x - 8) / 56, r = (y - 56) / 48;
    if (x < 8 || y < 56 || c < 0 || c > 3 || r < 0 || r > 3) return;
    if ((x - 8) % 56 > 52 || (y - 56) % 48 > 44) return;
    calc_press(calc_keys[r * 4 + c]);
}

static void calc_key(Window *w, int k) {
    (void)w;
    if (k == '\n') k = '=';
    if (k == 27 || k == 'c' || k == 'C') k = 'C';
    if (k == '\b') { if (!c_fresh) c_cur /= 10; return; }
    calc_press(k);
}

const AppOps calc_ops = { G_APP_CALC, calc_draw, calc_click, 0, 0, calc_key, 0 };

                                                                               
#define PW 480
#define PH 300
#define PT 28
static u8 canvas[PW * PH];
static int brush = 1, pdown, plx, ply, pcol = 1;
static const int radii[3] = {1, 3, 6};

static void stamp(int x, int y, int c) {
    int r = radii[brush];
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy > r * r + r) continue;
            int px = x + dx, py = y + dy;
            if (px >= 0 && px < PW && py >= 0 && py < PH) canvas[py * PW + px] = (u8)c;
        }
}

static void stroke(int x0, int y0, int x1, int y1, int c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        stamp(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

#define PAINT_W PW
#define PAINT_H (PT + PH)
static void paint_offset(int ww, int wh, int *ox, int *oy) {
    *ox = ww > PAINT_W ? (ww - PAINT_W) / 2 : 0;
    *oy = wh > PAINT_H ? (wh - PAINT_H) / 2 : 0;
}

static void paint_draw(Window *w, int cx, int cy, int cw, int ch) {
    (void)w;
    int ox, oy; paint_offset(cw, ch, &ox, &oy);
    cx += ox; cy += oy; cw = PAINT_W; ch = PAINT_H;
    gfx_hline(cx, cy + PT - 1, cw, GFX_BLACK);
    gfx_rect(cx + 8, cy + 4, 88, 20, GFX_BLACK);
    const char *s = tr(G_CLEAR);
    gfx_text(cx + 8 + (88 - gfx_text_w(s, 0)) / 2, cy + 6, s, GFX_BLACK, 0, 0);
    for (int i = 0; i < 3; i++) {
        int bx = cx + 112 + i * 36;
        gfx_rect(bx, cy + 4, 32, 20, GFX_BLACK);
        gfx_disc(bx + 16, cy + 14, radii[i], GFX_BLACK);
        if (i == brush) gfx_invert(bx, cy + 4, 32, 20);
    }
    for (int y = 0; y < PH; y++) {
        int x = 0;
        while (x < PW) {
            if (!canvas[y * PW + x]) { x++; continue; }
            int x0 = x;
            while (x < PW && canvas[y * PW + x]) x++;
            gfx_hline(cx + x0, cy + PT + y, x - x0, GFX_BLACK);
        }
    }
}

static void paint_click(Window *w, int x, int y, int btn) {
    int ox, oy; paint_offset(w->w - 2, w->h - WIN_TB - 3, &ox, &oy);
    x -= ox; y -= oy;
    if (y < PT) {
        if (x >= 8 && x < 96 && y >= 4 && y < 24) { for (int i = 0; i < PW * PH; i++) canvas[i] = 0; }
        for (int i = 0; i < 3; i++) {
            int bx = 112 + i * 36;
            if (x >= bx && x < bx + 32 && y >= 4 && y < 24) brush = i;
        }
        return;
    }
    pdown = 1;
    pcol = (btn & 2) ? 0 : 1;
    plx = x; ply = y - PT;
    stamp(plx, ply, pcol);
}

static void paint_move(Window *w, int x, int y, int btn) {
    (void)btn;
    int ox, oy; paint_offset(w->w - 2, w->h - WIN_TB - 3, &ox, &oy);
    x -= ox; y -= oy;
    if (!pdown) return;
    int ny = y - PT;
    stroke(plx, ply, x, ny, pcol);
    plx = x; ply = ny;
}

static void paint_release(Window *w, int x, int y) { (void)w; (void)x; (void)y; pdown = 0; }

const AppOps paint_ops = { G_APP_PAINT, paint_draw, paint_click, paint_move, paint_release, 0, 0 };

                                                                          
static void hand(int cx, int cy, int idx, int len, int thick) {
    int sx = sin60[idx % 60], sy = sin60[(idx + 15) % 60];
    int ex = cx + len * sx / 1000, ey = cy - len * sy / 1000;
    gfx_line(cx, cy, ex, ey, GFX_BLACK);
    if (thick) { gfx_line(cx + 1, cy, ex + 1, ey, GFX_BLACK); gfx_line(cx, cy + 1, ex, ey + 1, GFX_BLACK); }
}

#define CLOCK_W 240
#define CLOCK_H 292
static void clock_draw(Window *w, int x0, int y0, int cw, int ch) {
    (void)w;
    int ox = cw > CLOCK_W ? (cw - CLOCK_W) / 2 : 0;
    int oy = ch > CLOCK_H ? (ch - CLOCK_H) / 2 : 0;
    x0 += ox; y0 += oy; cw = CLOCK_W;
    int y, mo, d, h, mi, s;
    rtc_read(&y, &mo, &d, &h, &mi, &s);
    int cx = x0 + cw / 2, cy = y0 + 112;
    gfx_circle(cx, cy, 100, GFX_BLACK);
    gfx_circle(cx, cy, 101, GFX_BLACK);
    for (int i = 0; i < 60; i++) {
        int sx = sin60[i], sy = sin60[(i + 15) % 60];
        if (i % 5 == 0) {
            gfx_line(cx + 86 * sx / 1000, cy - 86 * sy / 1000, cx + 97 * sx / 1000, cy - 97 * sy / 1000, GFX_BLACK);
            gfx_line(cx + 86 * sx / 1000 + 1, cy - 86 * sy / 1000, cx + 97 * sx / 1000 + 1, cy - 97 * sy / 1000, GFX_BLACK);
        } else {
            gfx_pixel(cx + 95 * sx / 1000, cy - 95 * sy / 1000, GFX_BLACK);
        }
    }
    hand(cx, cy, (h % 12) * 5 + mi / 12, 52, 1);
    hand(cx, cy, mi, 78, 1);
    hand(cx, cy, s, 88, 0);
    gfx_fill(cx - 3, cy - 3, 7, 7, GFX_BLACK);

    char t[32];
    ksnprintf(t, sizeof(t), "%02u:%02u:%02u", (u32)h, (u32)mi, (u32)s);
    gfx_text(cx - gfx_text_w(t, GT_SCALE2) / 2, y0 + 228, t, GFX_BLACK, 0, GT_SCALE2);
    ksnprintf(t, sizeof(t), "%u-%02u-%02u", (u32)y, (u32)mo, (u32)d);
    gfx_text(cx - gfx_text_w(t, 0) / 2, y0 + 268, t, GFX_BLACK, 0, 0);
}

const AppOps clock_ops = { G_APP_CLOCK, clock_draw, 0, 0, 0, 0, 0 };

                                                                            
void app_launch(int app) {
    const AppOps *ops = 0;
    Window *w;
    switch (app) {
    case APP_NOTES:
        for (int i = 0; i < 3; i++) {
            if (note_used[i]) continue;
            note_used[i] = 1; notes[i].len = 0;
            wm_open(&notes_ops, 400, 300, i + 1, &notes[i]);
            return;
        }
        w = wm_find(&notes_ops);
        if (w) wm_raise_win(w);
        return;
    case APP_CALC:  ops = &calc_ops; break;
    case APP_PAINT: ops = &paint_ops; break;
    case APP_TERM:  ops = &term_ops; break;
    case APP_CLOCK: ops = &clock_ops; break;
    case APP_MINES: ops = &mines_ops; break;
    default: return;
    }
    w = wm_find(ops);
    if (w) { wm_raise_win(w); return; }
    switch (app) {
    case APP_CALC:  wm_open(ops, 240, 256, 1, 0); break;
    case APP_PAINT: wm_open(ops, PW, PT + PH, 1, 0); break;
    case APP_TERM:  term_create(); break;
    case APP_CLOCK: wm_open(ops, 240, 292, 1, 0); break;
    case APP_MINES: wm_open(ops, 260, 310, 1, 0); break;
    }
}
