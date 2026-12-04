#include "kernel.h"

#define MW 8
#define MINES 10
#define CELL_MIN 14
#define CELL_MAX 56
#define BOARD_TOP 48
#define cells_count (MW * MW)
static u8 cells[cells_count];                                      
static int initialized, first_open, ended, won, exploded;
static u32 rng, start_tick;

static u32 rand_next(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}
static void game_reset(void) {
    memset(cells, 0, sizeof(cells));
    rng = timer_ticks() ^ 0xA53E71u;
    if (!rng) rng = 1;
    int placed = 0;
    while (placed < MINES) {
        int p = (int)(rand_next() % cells_count);
        if (!(cells[p] & 1)) { cells[p] |= 1; placed++; }
    }
    initialized = 1; first_open = 0; ended = won = 0; exploded = -1; start_tick = 0;
}
static int neighbors(int x, int y) {
    int n = 0;
    for (int dy=-1; dy<=1; dy++) for (int dx=-1; dx<=1; dx++) {
        int xx=x+dx, yy=y+dy;
        if ((dx || dy) && xx>=0 && xx<MW && yy>=0 && yy<MW && (cells[yy*MW+xx]&1)) n++;
    }
    return n;
}
static void reveal(int x, int y) {
    int p = y*MW+x;
    if (cells[p] & 6) return;
    if (!first_open) {
        first_open = 1; start_tick = timer_ticks();
                                                                                
        if (cells[p] & 1) {
            cells[p] &= (u8)~1u;
            for (int q=0; q<cells_count; q++)
                if (q != p && !(cells[q]&1)) { cells[q] |= 1; break; }
        }
    }
    cells[p] |= 2;
    if (cells[p] & 1) { ended=1; won=0; exploded=p; return; }
    if (neighbors(x,y)==0) for (int dy=-1;dy<=1;dy++) for(int dx=-1;dx<=1;dx++) {
        int xx=x+dx, yy=y+dy;
        if(xx>=0&&xx<MW&&yy>=0&&yy<MW) reveal(xx,yy);
    }
}
static int cell_size(int cw, int ch) {
    int a=(cw-16)/MW, b=(ch-106)/MW;
    int s=a<b?a:b;
    if(s>CELL_MAX)s=CELL_MAX;
    if(s<CELL_MIN)s=CELL_MIN;
    return s;
}
static int board_x(int cw,int cell) { return (cw-MW*cell)/2; }
static int flag_count(void) {
    int n=0; for(int i=0;i<cells_count;i++) if(cells[i]&4)n++; return n;
}
static u32 number_color(int n) {
    static const u32 c[9]={0,0x1649B8,0x16833A,0xD32F2F,0x6B3193,0x8A4B20,0x148C98,0x303030,0x707070};
    return c[n<0||n>8?0:n];
}
static void draw_restart(int cx,int cy) {
    const u32 rim=0x174A72u, face=0xF8FBFFu, ink=0x13334Du;
    gfx_disc(cx,cy,16,rim); gfx_disc(cx,cy,13,face); gfx_circle(cx,cy,16,GFX_BLACK);
                                                      
    gfx_circle(cx,cy,8,ink);
    gfx_fill(cx-3,cy-6,8,5,face);                                       
    gfx_line(cx+3,cy-12,cx+11,cy-10,ink);
    gfx_line(cx+11,cy-10,cx+7,cy-4,ink);
    gfx_line(cx+11,cy-10,cx+4,cy-10,ink);
}
static void mines_draw(Window *w,int cx,int cy,int cw,int ch) {
    if(!initialized)game_reset();
    int cell=cell_size(cw,ch), bx=board_x(cw,cell), by=cy+BOARD_TOP;
    int flags=flag_count(), seconds=first_open?(int)((timer_ticks()-start_tick)/timer_hz()):0;
    if(ended) seconds=(int)((timer_ticks()-start_tick)/timer_hz());
    gfx_fill(cx,cy,cw,ch,0xF3F6FAu);
    gfx_fill(cx,cy,cw,38,0xDCE8F1u);
    gfx_hline(cx,cy+37,cw,0x7893A8u);
    gfx_text(cx+10,cy+13,"MINES",0x17374Du,0,GT_BOLD);
    char t[24];
    ksnprintf(t,sizeof(t),"%02u",(u32)(MINES-flags));
    gfx_fill(cx+58,cy+7,40,24,0x263746u); gfx_rect(cx+58,cy+7,40,24,0x7290A5u);
    gfx_text(cx+65,cy+11,t,0xE8F4FFu,0,GT_BOLD);
    draw_restart(cx+cw/2,cy+19);
    ksnprintf(t,sizeof(t),"%03u",(u32)(seconds>999?999:seconds));
    gfx_fill(cx+cw-50,cy+7,40,24,0x263746u); gfx_rect(cx+cw-50,cy+7,40,24,0x7290A5u);
    gfx_text(cx+cw-44,cy+11,t,0xE8F4FFu,0,GT_BOLD);
                             
    gfx_fill(cx+bx-5,by-5,MW*cell+10,MW*cell+10,0x7893A8u);
    gfx_rect(cx+bx-5,by-5,MW*cell+10,MW*cell+10,0x294B62u);
    for(int y=0;y<MW;y++) for(int x=0;x<MW;x++) {
        int p=y*MW+x, px=cx+bx+x*cell, py=by+y*cell;
        int opened=(cells[p]&2)!=0, mine=(cells[p]&1)!=0;
        if(ended && !won && p==exploded) gfx_fill(px,py,cell,cell,0xF2B4A7u);
        if(opened) {
            gfx_fill(px+1,py+1,cell-2,cell-2,0xE8E3D8u);
            gfx_rect(px,py,cell,cell,0xB3AA9Au);
        } else {
            gfx_fill(px+1,py+1,cell-2,cell-2,0xC8D6E0u);
            gfx_hline(px,py,cell-1,0xFFFFFFu); gfx_vline(px,py,cell-1,0xFFFFFFu);
            gfx_hline(px,py+cell-1,cell,0x647C8Bu); gfx_vline(px+cell-1,py,cell,0x647C8Bu);
        }
        if((cells[p]&4) && !opened) {
            gfx_vline(px+cell/2,py+5,cell-10,0x34495Au);
            gfx_fill(px+cell/2+1,py+6,cell/3,cell/4,0xD74343u);
            gfx_line(px+cell/2,py+cell-5,px+cell/2+6,py+cell-5,0x34495Au);
        } else if(opened && mine && (ended || (cells[p]&2))) {
            gfx_disc(px+cell/2,py+cell/2,cell/5,0x303942u);
            gfx_line(px+cell/2,py+4,px+cell/2,py+cell-5,0x303942u);
            gfx_line(px+4,py+cell/2,px+cell-5,py+cell/2,0x303942u);
        } else if(opened) {
            int n=neighbors(x,y);
            if(n) { char s[2]={(char)('0'+n),0}; gfx_text(px+cell/2-4,py+cell/2-7,s,number_color(n),0,GT_BOLD); }
        }
    }
    const char *msg;
    if (lang_get() == LANG_RU) {
        msg = ended ? (won ? "Победа! Поле очищено" : "Мина! Нажми повтор") :
                      (first_open ? "Открой безопасные клетки" : "Первый ход безопасен");
    } else {
        msg = ended ? (won ? "You win! Board cleared" : "Boom! Click restart") :
                      (first_open ? "Find all safe cells" : "First click is safe");
    }
    int bar_y=by+MW*cell+8, bar_h=24;
    gfx_fill(cx+8,bar_y,cw-16,bar_h,ended?(won?0xD7F0E0u:0xF6DFDAu):0xE5EDF3u);
    int msg_w=gfx_text_w(msg,GT_BOLD), msg_x=cx+(cw-msg_w)/2;
    gfx_text(msg_x,bar_y+5,msg,ended?(won?0x17643Au:0x9B302Au):0x36556Au,0,GT_BOLD);
    (void)w;
}
static void mines_click(Window *w,int x,int y,int btn) {
    int cw=w->w-2, ch=w->h-WIN_TB-3;
    int cell=cell_size(cw,ch), bx=board_x(cw,cell), by=BOARD_TOP;
    int dx=x-cw/2, dy=y-19;
    if(dx*dx+dy*dy<=18*18) { game_reset(); gui_dirty=1; return; }
    if(ended || x<bx || x>=bx+MW*cell || y<by || y>=by+MW*cell) return;
    int gx=(x-bx)/cell, gy=(y-by)/cell, p=gy*MW+gx;
    if(btn&2) { if(!(cells[p]&2)) cells[p]^=4; }
    else reveal(gx,gy);
    int safe=0;
    for(int i=0;i<cells_count;i++) if(!(cells[i]&1)&&(cells[i]&2))safe++;
    if(safe==cells_count-MINES){ended=1;won=1;}
    gui_dirty=1;
}
const AppOps mines_ops = { G_APP_MINES, mines_draw, mines_click, 0, 0, 0, 0, 0 };
