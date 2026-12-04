#include "kernel.h"

#define BR_BODY   28672
#define BR_COLS   90
#define HIST      16

int  http_get(const char *url, char *title, char *body, int body_max);
void tcp_rx_hook(u32, const u8 *, int);

                                                         
#define PROXY_HOST "10.0.2.100"
#define PROXY_PORT 8888

typedef struct {
    char  url[256];
    char  title[128];
    char  body[BR_BODY];
    int   body_len;
    int   scroll;
    int   nlines;
    char  url_edit[256];
    int   url_focus;
    int   loading;
    int   error;
    char  history[HIST][256];
    int   hist_n, hist_pos;
                            
    char  links[32][256];
    int   link_row[32];
    int   nlinks;
    int   hover_link;
} BrData;

#define MAX_LINES 1024
static int line_off[MAX_LINES];
static int line_len[MAX_LINES];
static int line_link[MAX_LINES];                            

static int br_layout(BrData *d) {
    int n = 0, col = 0, lstart = 0, cur_link = -1;
    const char *body = d->body;
    int blen = d->body_len;

                        
    d->nlinks = 0;
    for (int i = 0; i < MAX_LINES; i++) line_link[i] = -1;

    for (int i = 0; i <= blen && n < MAX_LINES - 1; i++) {
        char c = (i < blen) ? body[i] : '\n';

                                                                              
        if (c == '\x01' && d->nlinks < 32) {
            int li = d->nlinks++;
            int ui = 0;
            i++;
            while (i < blen && body[i] != '\x02' && ui < 255)
                d->links[li][ui++] = body[i++];
            d->links[li][ui] = 0;
            d->link_row[li] = n;
            cur_link = li;
            continue;
        }
        if (c == '\x03') { cur_link = -1; continue; }
        if (c == '\x02') continue;

        if (c == '\n') {
            line_off[n] = lstart; line_len[n] = i - lstart;
            line_link[n] = cur_link;
            n++; lstart = i + 1; col = 0;
        } else {
            col++;
            if (col >= BR_COLS) {
                int bp = i;
                while (bp > lstart && body[bp] != ' ') bp--;
                if (bp <= lstart) bp = i;
                line_off[n] = lstart; line_len[n] = bp - lstart;
                line_link[n] = cur_link;
                n++; i = bp;
                while (i < blen && body[i] == ' ') i++;
                i--; lstart = i + 1; col = 0;
            }
        }
    }
    return n;
}

                                     
static void strip_html(const char *in, int ilen,
                       char *out, int *olen, int maxout, char *title) {
    int tag = 0, in_title = 0, in_script = 0, in_style = 0;
    int ti = 0, o = 0;
    char cur_href[256]; cur_href[0] = 0;
    int in_a = 0;
    title[0] = 0;

    for (int i = 0; i < ilen && o < maxout - 4; i++) {
        char c = in[i];

        if (c == '<') {
            const char *t = in + i + 1;
            int tlen = 0;
            while (i + 1 + tlen < ilen && in[i+1+tlen] != '>') tlen++;

                                                      
            if (tlen >= 6 && (t[0]=='s'||t[0]=='S') && (t[1]=='c'||t[1]=='C')) in_script = 1;
            if (tlen >= 5 && (t[0]=='s'||t[0]=='S') && (t[1]=='t'||t[1]=='T')) in_style = 1;
            if (tlen >= 7 && t[0]=='/' && (t[1]=='s'||t[1]=='S') && (t[2]=='c'||t[2]=='C')) in_script = 0;
            if (tlen >= 6 && t[0]=='/' && (t[1]=='s'||t[1]=='S') && (t[2]=='t'||t[2]=='T')) in_style = 0;

                       
            if (tlen>=5 && (t[0]=='t'||t[0]=='T') && (t[1]=='i'||t[1]=='I')) in_title=1;
            if (tlen>=6 && t[0]=='/' && (t[1]=='t'||t[1]=='T') && (t[2]=='i'||t[2]=='I')) { in_title=0; title[ti]=0; }

                                       
            if ((t[0]=='a'||t[0]=='A') && (t[1]==' '||t[1]=='\t')) {
                                
                const char *h = t+2;
                while (*h && *h != '>') {
                    if ((*h=='h'||*h=='H') && h[1]=='r' && h[2]=='e' && h[3]=='f' && h[4]=='=') {
                        h += 5;
                        char q = (*h=='"'||*h=='\'') ? *h++ : 0;
                        int ui = 0;
                        while (*h && *h != (q?q:' ') && *h != '>' && ui < 255)
                            cur_href[ui++] = *h++;
                        cur_href[ui] = 0;
                        break;
                    }
                    h++;
                }
                if (cur_href[0] && o < maxout - 2) {
                    out[o++] = '\x01';
                    for (int j = 0; cur_href[j] && o < maxout-2; j++) out[o++] = cur_href[j];
                    out[o++] = '\x02';
                    in_a = 1;
                }
            }
            if (t[0]=='/' && (t[1]=='a'||t[1]=='A') && (t[2]=='>'||t[2]==' ')) {
                if (in_a && o < maxout-1) { out[o++] = '\x03'; in_a = 0; cur_href[0] = 0; }
            }

                                                      
            if (!in_script && !in_style) {
                char tl = t[0]|0x20;
                if (tl=='p'&&(t[1]=='>'||t[1]==' '||t[1]=='/')) { if(o&&out[o-1]!='\n')out[o++]='\n'; out[o++]='\n'; }
                if (tl=='b'&&t[1]=='r') { out[o++]='\n'; }
                if (tl=='h'&&t[1]>='1'&&t[1]<='6') { if(o&&out[o-1]!='\n')out[o++]='\n'; out[o++]='\n'; }
                if (tl=='/'&&(t[1]|0x20)=='h'&&t[2]>='1'&&t[2]<='6') out[o++]='\n';
                if (tl=='l'&&t[1]=='i') { if(o&&out[o-1]!='\n')out[o++]='\n'; out[o++]='-'; out[o++]=' '; }
                if (tl=='t'&&t[1]=='r') { if(o&&out[o-1]!='\n')out[o++]='\n'; }
                if (tl=='t'&&(t[1]=='d'||t[1]=='h')) { out[o++]=' '; out[o++]='|'; out[o++]=' '; }
                if (tl=='/'&&(t[1]|0x20)=='p') { if(o&&out[o-1]!='\n')out[o++]='\n'; }
                if (tl=='d'&&t[1]=='i'&&t[2]=='v') { if(o&&out[o-1]!='\n')out[o++]='\n'; }
            }

            tag = 1;
            while (i < ilen && in[i] != '>') i++;
            tag = 0;
            continue;
        }

        if (in_script || in_style) continue;

        if (in_title && ti < 127) title[ti++] = c;

        if (c == '&') {
            if (i+4<ilen && in[i+1]=='a'&&in[i+2]=='m'&&in[i+3]=='p'&&in[i+4]==';'){out[o++]='&';i+=4;continue;}
            if (i+3<ilen && in[i+1]=='l'&&in[i+2]=='t'&&in[i+3]==';'){out[o++]='<';i+=3;continue;}
            if (i+3<ilen && in[i+1]=='g'&&in[i+2]=='t'&&in[i+3]==';'){out[o++]='>';i+=3;continue;}
            if (i+5<ilen && in[i+1]=='n'&&in[i+2]=='b'&&in[i+3]=='s'&&in[i+4]=='p'&&in[i+5]==';'){out[o++]=' ';i+=5;continue;}
            if (i+5<ilen && in[i+1]=='q'&&in[i+2]=='u'&&in[i+3]=='o'&&in[i+4]=='t'&&in[i+5]==';'){out[o++]='"';i+=5;continue;}
        }
        if (c == '\r') continue;
        if (c == '\t') c = ' ';
        if (c == '\n') { if (o>0 && out[o-1]=='\n') continue; }
        out[o++] = c;
    }
    out[o] = 0; *olen = o;
    if (!title[0]) ksnprintf(title, 128, "(no title)");
}

                           
static void make_proxy_url(const char *url, char *out, int sz) {
                                                  
    if (url[0]=='h'&&url[1]=='t'&&url[2]=='t'&&url[3]=='p'&&url[4]==':') {
        ksnprintf(out, (size_t)sz, "%s", url);
    } else {
                                                      
        ksnprintf(out, (size_t)sz, "http://" PROXY_HOST ":%u/%s",
                  (u32)PROXY_PORT, url);
    }
}

static void br_load(BrData *d) {
    d->loading = 1; d->error = 0; d->body_len = 0;
    d->scroll = 0; d->nlinks = 0; d->hover_link = -1;
    gui_dirty = 1;

    if (!net_present()) { d->error = -1; d->loading = 0; return; }
    if (!net_ip)        { d->error = -6; d->loading = 0; return; }

    char fetch_url[300];
    make_proxy_url(d->url, fetch_url, sizeof(fetch_url));

    int r = http_get(fetch_url, d->title, d->body, BR_BODY - 1);
    d->loading = 0;
    if (r < 0) { d->error = r; return; }
    d->body_len = r;
    d->nlines = br_layout(d);
}

static void hist_push(BrData *d, const char *url) {
    if (d->hist_n > 0 && !strcmp(d->history[(d->hist_pos) % HIST], url)) return;
    d->hist_pos = (d->hist_pos + 1) % HIST;
    ksnprintf(d->history[d->hist_pos], 256, "%s", url);
    if (d->hist_n < HIST) d->hist_n++;
}

static void go_url(Window *w) {
    BrData *d = w->data;
    if (d->url_focus) ksnprintf(d->url, sizeof(d->url), "%s", d->url_edit);
                                         
    if (d->url[0] && d->url[0]!='h') {
        char tmp[256];
        ksnprintf(tmp, sizeof(tmp), "https://%s", d->url);
        ksnprintf(d->url, sizeof(d->url), "%s", tmp);
    }
    d->url_focus = 0;
    hist_push(d, d->url);
    br_load(d);
    gui_dirty = 1;
}

                                     
#define TB 30                     
#define SB 12                         

static void br_draw(Window *w, int cx, int cy, int cw, int ch) {
    BrData *d = w->data;

                             
    gfx_fill(cx, cy, cw, TB, gfx_grey);
    gfx_hline(cx, cy + TB - 1, cw, GFX_BLACK);

                      
    int bx = cx + 4;
    const char *btns[] = {"<", ">", "R"};
    for (int i = 0; i < 3; i++) {
        int bw = 24;
        int active = (i==0 && d->hist_n>1) || i==2 || (i==1);
        if (active) gfx_fill(bx+1, cy+5, bw-2, 20, GFX_WHITE);
        gfx_rect(bx, cy+4, bw, 22, GFX_BLACK);
        gfx_text(bx + (bw - gfx_text_w(btns[i], 0))/2, cy+7,
                 btns[i], GFX_BLACK, 0, 0);
        bx += bw + 3;
    }

                         
    int aw = cw - (bx - cx) - 6;
    gfx_fill(bx, cy+4, aw, 22, GFX_WHITE);
    gfx_rect(bx, cy+4, aw, 22, GFX_BLACK);
    const char *shown = d->url_focus ? d->url_edit : d->url;
                                  
    int max_chars = (aw - 8) / 8;
    char short_url[200];
    int slen = (int)strlen(shown);
    if (slen > max_chars && max_chars > 4) {
        ksnprintf(short_url, sizeof(short_url), "%s", shown + slen - max_chars + 3);
        short_url[0] = short_url[1] = short_url[2] = '.';
        shown = short_url;
    }
    gfx_text(bx+4, cy+7, shown, GFX_BLACK, 0, 0);
    if (d->url_focus && (timer_ticks()/50)%2==0) {
        int ex = bx+4+gfx_text_w(shown, 0);
        if (ex < bx+aw-4) gfx_fill(ex, cy+8, 1, 14, GFX_BLACK);
    }

    int body_y  = cy + TB;
    int body_h  = ch - TB;
    int body_w  = cw - SB;
    int rows    = body_h / 16;
    if (rows < 1) rows = 1;

                
    if (d->loading) {
        u32 t = (timer_ticks()/25) % 4;
        const char *dots[] = {"Loading.  ","Loading.. ","Loading...","Loading   "};
        gfx_text(cx+8, body_y+8, dots[t], GFX_BLACK, 0, 0);
        return;
    }
    if (d->error) {
        char em[80];
        const char *reasons[] = {"","No network card","DNS failed","TCP failed",
                                  "No data","Parse error","No IP (run dhcp first)"};
        int idx = (-d->error < 7) ? -d->error : 0;
        ksnprintf(em, sizeof(em), "Cannot load page  (error %d: %s)", d->error, reasons[idx]);
        gfx_text(cx+8, body_y+8, em, GFX_BLACK, 0, GT_BOLD);
        gfx_text(cx+8, body_y+32, "Check: 1) run 'dhcp' in terminal  2) start proxy: make proxy", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+52, "       3) use 'make run-https' to launch QEMU with proxy", GFX_BLACK, 0, 0);
        return;
    }
    if (!d->body_len) {
        gfx_text(cx+8, body_y+8, "Enter a URL above and press Enter", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+28, "HTTP sites work directly.", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+48, "For HTTPS: open a terminal and run 'make proxy',", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+64, "then launch QEMU with 'make run-https'.", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+96, "Example sites:", GFX_BLACK, 0, GT_BOLD);
        gfx_text(cx+8, body_y+116, "http://info.cern.ch", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+132, "http://example.com", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+148, "https://google.com  (needs proxy)", GFX_BLACK, 0, 0);
        gfx_text(cx+8, body_y+164, "https://wikipedia.org  (needs proxy)", GFX_BLACK, 0, 0);
        return;
    }

                            
    if (d->title[0]) {
        gfx_fill(cx, body_y, cw, 18, gfx_grey);
        gfx_hline(cx, body_y+17, cw, GFX_BLACK);
        gfx_text(cx+4, body_y+2, d->title, GFX_BLACK, 0, GT_BOLD);
        body_y += 18; body_h -= 18;
        rows = body_h / 16;
    }

               
    gfx_clip_set(cx, body_y, body_w, rows*16);
    for (int r = 0; r < rows && r + d->scroll < d->nlines; r++) {
        int li = r + d->scroll;
        int lo = line_off[li], ll = line_len[li];
        u32 fg = GFX_BLACK;
        int is_link = line_link[li] >= 0;
        if (is_link) {
            fg = gfx_rgb(0, 0, 180);
            if (line_link[li] == d->hover_link)
                gfx_fill(cx, body_y + r*16, body_w, 16, gfx_rgb(220,220,255));
        }
        for (int cc = 0; cc < ll && cc < BR_COLS; cc++) {
            u8 ch2 = (u8)d->body[lo+cc];
            if (ch2 >= 0x20 && ch2 < 0x80)
                gfx_glyph(cx + cc*8, body_y + r*16, ch2, fg, 0, 0);
        }
        if (is_link)
            gfx_hline(cx, body_y + r*16 + 15, ll*8, fg);
    }
    gfx_clip_reset();

                   
    if (d->nlines > rows) {
        gfx_fill(cx+cw-SB, body_y, SB, rows*16, gfx_grey);
        gfx_rect(cx+cw-SB, body_y, SB, rows*16, GFX_BLACK);
        int th = rows*16*rows/d->nlines; if(th<16)th=16;
        int ty2 = body_y + d->scroll*(rows*16-th)/(d->nlines-rows);
        gfx_fill(cx+cw-SB+1, ty2, SB-2, th, GFX_BLACK);
    }
}

                                   
static void br_click(Window *w, int x, int y, int btn) {
    BrData *d = w->data; (void)btn;
    if (y < TB) {
        int bx = 4;
               
        if (x>=bx&&x<bx+24&&y>=4&&y<26) {
            if (d->hist_n > 1) {
                d->hist_pos = (d->hist_pos - 1 + HIST) % HIST;
                d->hist_n--;
                ksnprintf(d->url,256,"%s",d->history[d->hist_pos]);
                br_load(d);
            }
            return;
        }
        bx += 27;
                        
        bx += 27;
                        
        if (x>=bx&&x<bx+24&&y>=4&&y<26) { br_load(d); return; }
        bx += 27;
                             
        if (x >= bx) {
            d->url_focus = 1;
            ksnprintf(d->url_edit, 256, "%s", d->url);
        }
        return;
    }
    d->url_focus = 0;
                        
    if (d->hover_link >= 0 && d->hover_link < d->nlinks) {
        const char *href = d->links[d->hover_link];
        if (href[0]=='/'||href[0]=='.') {
                                                          
            char base[256]; ksnprintf(base, 256, "%s", d->url);
            char *sl = base; char *last = base;
            for (char *p = base; *p; p++) if (*p=='/') last = p;
            if (last > base+7) { *last = 0; }
            char full[256];
            ksnprintf(full, 256, "%s%s", base, href);
            ksnprintf(d->url, 256, "%s", full);
        } else if (href[0]=='h') {
            ksnprintf(d->url, 256, "%s", href);
        }
        hist_push(d, d->url);
        br_load(d);
    }
}

static void br_move(Window *w, int x, int y, int btn) {
    BrData *d = w->data; (void)btn;
    if (y < TB) { d->hover_link = -1; return; }
    int body_y = TB + (d->title[0] ? 18 : 0);
    int row = (y - body_y) / 16;
    int li = row + d->scroll;
    if (li >= 0 && li < d->nlines) d->hover_link = line_link[li];
    else d->hover_link = -1;
    gui_dirty = 1;
    (void)x;
}

static void br_key(Window *w, int k) {
    BrData *d = w->data;
    int rows = ((w->h - WIN_TB - 3) - TB - (d->title[0]?18:0)) / 16;
    if (k==KEY_DOWN) { if (d->scroll+rows<d->nlines) d->scroll++; return; }
    if (k==KEY_UP)   { if (d->scroll>0) d->scroll--; return; }
    if (k==KEY_RIGHT||k==0x0E) {                
        d->scroll += rows - 1;
        if (d->scroll > d->nlines - rows) d->scroll = d->nlines - rows;
        if (d->scroll < 0) d->scroll = 0;
        return;
    }
    if (k==KEY_LEFT) { d->scroll -= rows-1; if(d->scroll<0)d->scroll=0; return; }
    if (!d->url_focus) {
        if (k=='\n'||k=='g') { d->url_focus=1; d->url_edit[0]=0; return; }
        return;
    }
    if (k=='\n') { go_url(w); return; }
    if (k==27)   { d->url_focus=0; return; }
    if (k=='\b') { int n=(int)strlen(d->url_edit); if(n>0) d->url_edit[n-1]=0; return; }
    if (k>=32&&k<127) {
        int n=(int)strlen(d->url_edit);
        if (n<254) { d->url_edit[n]=(char)k; d->url_edit[n+1]=0; }
    }
}

static BrData br_pool[3];
static int    br_used[3];
static void br_close(Window *w) { BrData *d=w->data; if(d) br_used[d-br_pool]=0; }

const AppOps browser_ops_obj = {
    G_APP_BROWSER, br_draw, br_click, br_move, 0, br_key, br_close
};

void browser_open(const char *url) {
    int i; for (i=0;i<3;i++) if(!br_used[i]) break;
    if (i==3) i=0;
    BrData *d = &br_pool[i];
    memset(d, 0, sizeof(*d));
    br_used[i]=1; d->hover_link=-1;
    if (url && url[0]) ksnprintf(d->url, sizeof(d->url), "%s", url);
    Window *w = wm_open(&browser_ops_obj, 760, 520, i+1, d);
    if (!w) { br_used[i]=0; return; }
    if (url && strlen(url)>3) { hist_push(d,url); br_load(d); }
}
