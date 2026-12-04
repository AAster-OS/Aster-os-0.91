#include "kernel.h"

                                                  
                                                 
                                   

#define HTTP_BUF  32768
#define TCP_SPORT 49152
#define MAX_FRAG  1460

                                                   
#define TCP_SYN  0x02
#define TCP_ACK  0x10
#define TCP_PSH  0x08
#define TCP_FIN  0x01
#define TCP_RST  0x04

typedef struct {
    u16 sport, dport;
    u32 seq, ack;
    u8  doff, flags;
    u16 wnd, csum, urg;
} __attribute__((packed)) tcp_hdr_t;

typedef struct {
    u32 src, dst;
    u8  zero, proto;
    u16 len;
} __attribute__((packed)) tcp_pseudo_t;

static u16 htons16(u16 v) { return (v >> 8) | (v << 8); }
static u32 htons32(u32 v) { return ((v & 0xFF) << 24) | ((v >> 8 & 0xFF) << 16) | ((v >> 16 & 0xFF) << 8) | (v >> 24); }

static u16 checksum(const void *data, int len) {
    const u16 *p = data;
    u32 sum = 0;
    while (len > 1) { sum += *p++; len -= 2; }
    if (len) sum += *(const u8 *)p;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}

static u16 tcp_checksum(u32 sip, u32 dip, const void *seg, int len) {
    tcp_pseudo_t ph;
    ph.src = htons32(sip); ph.dst = htons32(dip);
    ph.zero = 0; ph.proto = 6; ph.len = htons16((u16)len);
    u8 buf[1600];
    memcpy(buf, &ph, 12);
    memcpy(buf + 12, seg, (size_t)len);
    return checksum(buf, 12 + len);
}

                                     
typedef struct {
    u32 dst_ip;
    u16 dst_port, src_port;
    u32 seq, ack, isn_remote;
    int state;                                                                 
    int rx_len;
    u8  rx_buf[HTTP_BUF];
    int fin_recv;
} tcp_conn_t;

static tcp_conn_t conn;

#define TS_CLOSED 0
#define TS_SYN    1
#define TS_OPEN   2
#define TS_FIN    3

static u8 dst_mac[6];

static void tcp_send_raw(u8 flags, const void *data, int dlen) {
    u8 seg[1500];
    tcp_hdr_t *h = (tcp_hdr_t *)seg;
    h->sport  = htons16(conn.src_port);
    h->dport  = htons16(conn.dst_port);
    h->seq    = htons32(conn.seq);
    h->ack    = (flags & TCP_ACK) ? htons32(conn.ack) : 0;
    h->doff   = 0x50;
    h->flags  = flags;
    h->wnd    = htons16(8192);
    h->csum   = 0;
    h->urg    = 0;
    if (data && dlen > 0) memcpy(seg + 20, data, (size_t)dlen);
    int total = 20 + dlen;
    h->csum = tcp_checksum(net_ip, conn.dst_ip, seg, total);

            
    u8 pkt[1520];
    typedef struct {
        u8 ihl_ver, tos; u16 len, id, frag;
        u8 ttl, proto; u16 csum; u32 src, dst;
    } __attribute__((packed)) ip_h;
    ip_h *ih = (ip_h *)pkt;
    static u16 ip_id;
    ih->ihl_ver = 0x45; ih->tos = 0;
    ih->len = htons16((u16)(20 + total));
    ih->id = htons16(ip_id++); ih->frag = 0;
    ih->ttl = 64; ih->proto = 6; ih->csum = 0;
    ih->src = htons32(net_ip); ih->dst = htons32(conn.dst_ip);
    ih->csum = checksum(ih, 20);
    memcpy(pkt + 20, seg, (size_t)total);

                  
    u8 frame[1560];
    memcpy(frame, dst_mac, 6);
    memcpy(frame + 6, net_mac, 6);
    frame[12] = 0x08; frame[13] = 0x00;
    memcpy(frame + 14, pkt, (size_t)(20 + total));
    int flen = 14 + 20 + total;
    if (flen < 60) { for (int i = flen; i < 60; i++) frame[i] = 0; flen = 60; }
    nic_send(frame, flen);
    if (dlen > 0) conn.seq += (u32)dlen;
}

                                                                       
void tcp_rx_hook(u32 src_ip, const u8 *seg, int len) {
    if (src_ip != conn.dst_ip) return;
    if (len < 20) return;
    const tcp_hdr_t *h = (const tcp_hdr_t *)seg;
    if (htons16(h->dport) != conn.src_port) return;
    if (htons16(h->sport) != conn.dst_port) return;

    u8 flags = h->flags;
    u32 remote_seq = htons32(h->seq);
    int doff = (h->doff >> 4) * 4;
    const u8 *data = seg + doff;
    int dlen = len - doff;
    if (dlen < 0) dlen = 0;

    if (conn.state == TS_SYN && (flags & (TCP_SYN | TCP_ACK)) == (TCP_SYN | TCP_ACK)) {
        conn.isn_remote = remote_seq;
        conn.ack = remote_seq + 1;
        conn.seq = htons32(h->ack);
        conn.state = TS_OPEN;
        tcp_send_raw(TCP_ACK, 0, 0);
        return;
    }
    if (conn.state == TS_OPEN || conn.state == TS_FIN) {
        if (dlen > 0 && remote_seq == conn.ack) {
            int room = HTTP_BUF - conn.rx_len;
            int copy = dlen < room ? dlen : room;
            memcpy(conn.rx_buf + conn.rx_len, data, (size_t)copy);
            conn.rx_len += copy;
            conn.ack += (u32)dlen;
            tcp_send_raw(TCP_ACK, 0, 0);
        }
        if (flags & TCP_FIN) {
            conn.ack++;
            tcp_send_raw(TCP_ACK, 0, 0);
            conn.fin_recv = 1;
            conn.state = TS_CLOSED;
        }
        if (flags & TCP_RST) conn.state = TS_CLOSED;
    }
}

static int tcp_connect(u32 ip, u16 port) {
    conn.dst_ip = ip; conn.dst_port = port;
    conn.src_port = TCP_SPORT;
    conn.seq = timer_ticks() * 12345 + 0xABCD0000u;
    conn.ack = 0; conn.rx_len = 0; conn.fin_recv = 0;
    conn.state = TS_SYN;

                                 
    u32 next = (ip & net_mask) == (net_ip & net_mask) ? ip : net_gw;
    for (int i = 0; i < 6; i++) dst_mac[i] = 0;
                                                                   
                                             
                                        
    extern int arp_resolve_pub(u32, u8 *, u32);
    if (!arp_resolve_pub(next, dst_mac, 300)) return 0;

    tcp_send_raw(TCP_SYN, 0, 0);
    conn.seq++;

    u32 t0 = timer_ticks();
    while (conn.state == TS_SYN && timer_ticks() - t0 < 500) net_poll();
    return conn.state == TS_OPEN;
}

static void tcp_send_data(const void *data, int len) {
    const u8 *p = data;
    while (len > 0) {
        int chunk = len > MAX_FRAG ? MAX_FRAG : len;
        tcp_send_raw(TCP_PSH | TCP_ACK, p, chunk);
        p += chunk; len -= chunk;
    }
}

static void tcp_close(void) {
    if (conn.state == TS_OPEN) {
        tcp_send_raw(TCP_FIN | TCP_ACK, 0, 0);
        conn.seq++;
        conn.state = TS_FIN;
        u32 t0 = timer_ticks();
        while (!conn.fin_recv && timer_ticks() - t0 < 300) net_poll();
    }
    conn.state = TS_CLOSED;
}

                                                           
static char http_status[64];
static char http_title[128];
static char http_body[HTTP_BUF];
static int  http_body_len;

static int parse_url(const char *url, char *host, int hsz, char *path, int psz, u16 *port) {
    if (strlen(url) > 7 && url[0]=='h' && url[4]==':') url += 7;                   
    const char *h = url;
    const char *slash = url;
    while (*slash && *slash != '/' && *slash != ':') slash++;
    int hlen = (int)(slash - h);
    if (hlen <= 0 || hlen >= hsz) return 0;
    memcpy(host, h, (size_t)hlen); host[hlen] = 0;
    *port = 80;
    if (*slash == ':') {
        slash++;
        u16 p = 0;
        while (*slash >= '0' && *slash <= '9') p = p * 10 + (*slash++ - '0');
        *port = p;
    }
    ksnprintf(path, (size_t)psz, "%s", *slash ? slash : "/");
    return 1;
}

static void strip_html(const char *in, int ilen, char *out, int *olen, int maxout, char *title) {
    int tag = 0, head = 0, in_title = 0, ti = 0;
    int o = 0;
    title[0] = 0;
    for (int i = 0; i < ilen && o < maxout - 1; i++) {
        char c = in[i];
        if (c == '<') {
            tag = 1;
                               
            const char *t = in + i + 1;
            if ((t[0]=='t'||t[0]=='T') && (t[1]=='i'||t[1]=='I') && (t[2]=='t'||t[2]=='T') && (t[3]=='l'||t[3]=='L') && (t[4]=='e'||t[4]=='E')) in_title = 1;
            else if (t[0]=='/' && (t[1]=='t'||t[1]=='T')) { in_title = 0; if (title[ti-1]) title[ti] = 0; }
            else if ((t[0]=='b'||t[0]=='B') && (t[1]=='r'||t[1]=='R')) { out[o++] = '\n'; }
            else if ((t[0]=='p'||t[0]=='P') && (t[1]=='>'||t[1]==' '||t[1]=='/')) { if (o && out[o-1] != '\n') out[o++] = '\n'; out[o++] = '\n'; }
            else if (t[0]=='/' && (t[1]=='p'||t[1]=='P')) { if (o && out[o-1] != '\n') out[o++] = '\n'; }
            else if ((t[0]=='h'||t[0]=='H') && t[1] >= '1' && t[1] <= '6') { if (o && out[o-1] != '\n') out[o++] = '\n'; }
            else if (t[0]=='/' && (t[1]=='h'||t[1]=='H') && t[2] >= '1' && t[2] <= '6') { out[o++] = '\n'; }
            else if ((t[0]=='l'||t[0]=='L') && (t[1]=='i'||t[1]=='I')) { if (o && out[o-1] != '\n') out[o++] = '\n'; out[o++] = '-'; out[o++] = ' '; }
            continue;
        }
        if (c == '>') { tag = 0; continue; }
        if (tag) continue;
        if (in_title && ti < 127) title[ti++] = c;
        if (c == '&') {
                                       
            if (i + 4 < ilen) {
                if (in[i+1]=='a'&&in[i+2]=='m'&&in[i+3]=='p'&&in[i+4]==';') { out[o++]='&'; i+=4; continue; }
                if (in[i+1]=='l'&&in[i+2]=='t'&&in[i+3]==';') { out[o++]='<'; i+=3; continue; }
                if (in[i+1]=='g'&&in[i+2]=='t'&&in[i+3]==';') { out[o++]='>'; i+=3; continue; }
                if (in[i+1]=='n'&&in[i+2]=='b'&&in[i+3]=='s'&&in[i+4]=='p'&&in[i+5]==';') { out[o++]=' '; i+=5; continue; }
            }
        }
        if (c == '\r') continue;
        if (c == '\t') c = ' ';
        if (c == '\n') {
            if (o > 0 && out[o-1] == '\n') continue;                          
        }
        out[o++] = c;
    }
    out[o] = 0; *olen = o;
}

int http_get(const char *url, char *title_out, char *body_out, int body_max) {
    char host[128], path[256];
    u16 port;
    if (!parse_url(url, host, sizeof(host), path, sizeof(path), &port)) return -1;

    u32 ip;
    if (!dns_resolve(host, &ip)) return -2;

    if (!tcp_connect(ip, port)) return -3;

    char req[512];
    ksnprintf(req, sizeof(req),
        "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: AsterOS/0.80\r\nConnection: close\r\n\r\n",
        path, host);
    tcp_send_data(req, (int)strlen(req));

                     
    u32 t0 = timer_ticks();
    while (!conn.fin_recv && conn.state != TS_CLOSED && timer_ticks() - t0 < 3000)
        net_poll();
    tcp_close();

    if (conn.rx_len < 12) return -4;

                
    const char *r = (char *)conn.rx_buf;
    ksnprintf(http_status, sizeof(http_status), "%.63s", r + 9);
    for (int i = 0; i < 3 && http_status[i]; i++) ;

                                    
    const char *body = 0;
    for (int i = 0; i < conn.rx_len - 3; i++) {
        if (r[i]=='\r'&&r[i+1]=='\n'&&r[i+2]=='\r'&&r[i+3]=='\n') {
            body = r + i + 4; break;
        }
    }
    if (!body) return -5;

    int blen = conn.rx_len - (int)(body - r);
    strip_html(body, blen, http_body, &http_body_len, HTTP_BUF - 1, http_title);

    if (title_out) ksnprintf(title_out, 128, "%s", http_title[0] ? http_title : host);
    if (body_out) {
        int n = http_body_len < body_max - 1 ? http_body_len : body_max - 1;
        memcpy(body_out, http_body, (size_t)n);
        body_out[n] = 0;
    }
    return http_body_len;
}
