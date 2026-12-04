#include "kernel.h"

                                                               
                                                              
                                                                  

u32 net_ip, net_mask, net_gw, net_dns;
u8  net_mac[6];

static int nic_ok;
static int ip_ok;
static int using_real_nic;                                                          

                                   
static u16 htons16(u16 v) { return (v >> 8) | (v << 8); }
static u32 htons32(u32 v) { return ((v & 0xFF) << 24) | ((v >> 8 & 0xFF) << 16) | ((v >> 16 & 0xFF) << 8) | (v >> 24); }

void net_ip_str(u32 ip, char *buf) {
    ksnprintf(buf, 16, "%u.%u.%u.%u",
              (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
}

int net_parse_ip(const char *s, u32 *ip) {
    u32 out = 0;
    for (int i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9') return 0;
        u32 n = 0;
        while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
        if (n > 255) return 0;
        out = (out << 8) | n;
        if (i < 3) { if (*s != '.') return 0; s++; }
    }
    *ip = out;
    return 1;
}

static u16 checksum(const void *data, int len) {
    const u16 *p = data;
    u32 sum = 0;
    while (len > 1) { sum += *p++; len -= 2; }
    if (len) sum += *(const u8 *)p;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}

                                    
#define ET_ARP  0x0806
#define ET_IP   0x0800

typedef struct {
    u8  dst[6], src[6];
    u16 type;
} __attribute__((packed)) eth_hdr_t;

static u8 bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

static void eth_send(const u8 *dst, u16 type, const void *pay, int plen) {
    u8 frame[1514];
    eth_hdr_t *h = (eth_hdr_t *)frame;
    for (int i = 0; i < 6; i++) { h->dst[i] = dst[i]; h->src[i] = net_mac[i]; }
    h->type = htons16(type);
    memcpy(frame + 14, pay, (size_t)plen);
    int len = plen + 14;
    if (len < 60) { for (int i = len; i < 60; i++) frame[i] = 0; len = 60; }
    if (using_real_nic) rtl8168_send(frame, len);
    else                nic_send(frame, len);
}

                               
typedef struct {
    u16 hw, proto;
    u8  hwlen, plen;
    u16 op;
    u8  sha[6]; u32 spa;
    u8  tha[6]; u32 tpa;
} __attribute__((packed)) arp_t;

static u8  arp_mac[6];
static u32 arp_ip_target;
static int arp_resolved;

static void arp_request(u32 ip) {
    arp_t a;
    a.hw = htons16(1); a.proto = htons16(0x0800);
    a.hwlen = 6; a.plen = 4; a.op = htons16(1);
    for (int i = 0; i < 6; i++) { a.sha[i] = net_mac[i]; a.tha[i] = 0; }
    a.spa = htons32(net_ip); a.tpa = htons32(ip);
    eth_send(bcast, ET_ARP, &a, sizeof(a));
}

static void arp_rx(const arp_t *a) {
    if (htons16(a->op) != 2) return;
    u32 sender = htons32(a->spa);
    if (sender == arp_ip_target && !arp_resolved) {
        for (int i = 0; i < 6; i++) arp_mac[i] = a->sha[i];
        arp_resolved = 1;
    }
                                   
}

static int arp_resolve(u32 ip, u8 *mac, u32 timeout_ticks) {
    arp_ip_target = ip; arp_resolved = 0;
    u32 t0 = timer_ticks();
    while (!arp_resolved && timer_ticks() - t0 < timeout_ticks) {
        arp_request(ip);
        u32 t1 = timer_ticks();
        while (timer_ticks() - t1 < 15 && !arp_resolved) net_poll();
    }
    if (!arp_resolved) return 0;
    for (int i = 0; i < 6; i++) mac[i] = arp_mac[i];
    return 1;
}

                              
typedef struct {
    u8  ihl_ver, tos;
    u16 len, id, frag;
    u8  ttl, proto;
    u16 csum;
    u32 src, dst;
} __attribute__((packed)) ip_hdr_t;

#define IP_ICMP 1
#define IP_UDP  17

static u16 ip_id;

static void ip_send(u32 dst_ip, u8 proto, const void *pay, int plen) {
    u8 pkt[1480];
    ip_hdr_t *h = (ip_hdr_t *)pkt;
    h->ihl_ver = 0x45; h->tos = 0;
    h->len = htons16((u16)(20 + plen));
    h->id = htons16(ip_id++);
    h->frag = 0; h->ttl = 64; h->proto = proto; h->csum = 0;
    h->src = htons32(net_ip); h->dst = htons32(dst_ip);
    h->csum = checksum(h, 20);
    memcpy(pkt + 20, pay, (size_t)plen);

    u8 dst_mac[6];
    u32 next = (dst_ip & net_mask) == (net_ip & net_mask) ? dst_ip : net_gw;
    if (!arp_resolve(next, dst_mac, 200)) return;
    eth_send(dst_mac, ET_IP, pkt, 20 + plen);
}

                                
typedef struct {
    u8 type, code;
    u16 csum;
    u16 id, seq;
} __attribute__((packed)) icmp_hdr_t;

static volatile int ping_seq, ping_ok;
static volatile u32 ping_time;

static void icmp_rx(u32 src_ip, const u8 *data, int len) {
    if (len < 8) return;
    const icmp_hdr_t *h = (const icmp_hdr_t *)data;
    if (h->type == 0) {                                          
        if (htons16(h->seq) == ping_seq) {
            ping_time = timer_ticks() - ping_time;
            ping_ok = 1;
        }
    } else if (h->type == 8) {                                               
        u8 rep[1024];
        memcpy(rep, data, (size_t)len);
        ((icmp_hdr_t *)rep)->type = 0;
        ((icmp_hdr_t *)rep)->csum = 0;
        ((icmp_hdr_t *)rep)->csum = checksum(rep, len);
        ip_send(src_ip, IP_ICMP, rep, len);
    }
}

int net_ping(u32 ip, int seq, int *ms) {
    u8 pkt[64];
    icmp_hdr_t *h = (icmp_hdr_t *)pkt;
    h->type = 8; h->code = 0; h->csum = 0;
    h->id = 0x1234; h->seq = htons16((u16)seq);
    for (int i = 8; i < 64; i++) pkt[i] = (u8)i;
    h->csum = checksum(pkt, 64);

    ping_seq = seq; ping_ok = 0;
    ping_time = timer_ticks();
    ip_send(ip, IP_ICMP, pkt, 64);

    u32 t0 = timer_ticks();
    while (!ping_ok && timer_ticks() - t0 < 300) net_poll();
    if (!ping_ok) return 0;
    *ms = (int)(ping_time * 1000 / timer_hz());
    if (*ms < 1) *ms = 1;
    return 1;
}

                               
typedef struct {
    u16 sport, dport, len, csum;
} __attribute__((packed)) udp_hdr_t;

static void udp_send(u32 dst_ip, u16 sport, u16 dport, const void *pay, int plen) {
    u8 seg[1460];
    udp_hdr_t *h = (udp_hdr_t *)seg;
    h->sport = htons16(sport);
    h->dport = htons16(dport);
    h->len   = htons16((u16)(8 + plen));
    h->csum  = 0;
    memcpy(seg + 8, pay, (size_t)plen);
    ip_send(dst_ip, IP_UDP, seg, 8 + plen);
}

typedef void (*udp_rx_fn)(u32, u16, const u8 *, int);
static udp_rx_fn udp_handlers[4];
static u16       udp_ports[4];
static int       udp_nhandlers;

static void udp_register(u16 port, udp_rx_fn fn) {
    if (udp_nhandlers < 4) {
        udp_ports[udp_nhandlers]    = port;
        udp_handlers[udp_nhandlers] = fn;
        udp_nhandlers++;
    }
}

static void udp_rx(u32 src_ip, const u8 *data, int len) {
    if (len < 8) return;
    const udp_hdr_t *h = (const udp_hdr_t *)data;
    u16 dport = htons16(h->dport);
    for (int i = 0; i < udp_nhandlers; i++)
        if (udp_ports[i] == dport)
            udp_handlers[i](src_ip, htons16(h->sport), data + 8, len - 8);
}

                                
#define DHCP_MAGIC 0x63825363u
typedef struct {
    u8  op, htype, hlen, hops;
    u32 xid;
    u16 secs, flags;
    u32 ciaddr, yiaddr, siaddr, giaddr;
    u8  chaddr[16];
    u8  sname[64], file[128];
    u32 magic;
    u8  opts[308];
} __attribute__((packed)) dhcp_t;

static u32 dhcp_xid;
static int dhcp_done, dhcp_got;
static u32 dhcp_server;

static void dhcp_send(u8 msg_type, u32 requested_ip, u32 server) {
    dhcp_t d;
    memset(&d, 0, sizeof(d));
    d.op = 1; d.htype = 1; d.hlen = 6; d.xid = dhcp_xid;
    for (int i = 0; i < 6; i++) d.chaddr[i] = net_mac[i];
    d.magic = htons32(DHCP_MAGIC);
    u8 *o = d.opts;
                       
    *o++ = 53; *o++ = 1; *o++ = msg_type;
                       
    *o++ = 61; *o++ = 7; *o++ = 1;
    for (int i = 0; i < 6; i++) *o++ = net_mac[i];
    if (requested_ip) {
        *o++ = 50; *o++ = 4;
        *o++ = (requested_ip >> 24) & 0xFF; *o++ = (requested_ip >> 16) & 0xFF;
        *o++ = (requested_ip >> 8) & 0xFF;  *o++ = requested_ip & 0xFF;
    }
    if (server) {
        *o++ = 54; *o++ = 4;
        *o++ = (server >> 24) & 0xFF; *o++ = (server >> 16) & 0xFF;
        *o++ = (server >> 8) & 0xFF;  *o++ = server & 0xFF;
    }
                                   
    *o++ = 55; *o++ = 3; *o++ = 1; *o++ = 3; *o++ = 6;
    *o++ = 255;
    udp_send(0xFFFFFFFF, 68, 67, &d, sizeof(d));
}

static u32 dhcp_opt32(const u8 *data, int len, u8 tag) {
    for (int i = 0; i < len; ) {
        if (data[i] == 255) break;
        if (data[i] == 0) { i++; continue; }
        u8 t = data[i], l = data[i + 1];
        if (t == tag && l >= 4)
            return ((u32)data[i+2]<<24)|((u32)data[i+3]<<16)|((u32)data[i+4]<<8)|data[i+5];
        i += 2 + l;
    }
    return 0;
}

static void dhcp_rx(u32 src_ip, u16 sport, const u8 *data, int len) {
    (void)sport;
    if (len < (int)sizeof(dhcp_t)) return;
    const dhcp_t *d = (const dhcp_t *)data;
    if (htons32(d->xid) != dhcp_xid) return;
    int olen = len - (int)((const u8 *)d->opts - (const u8 *)d);
    u8 mtype = (u8)dhcp_opt32(d->opts, olen, 53);
    if (mtype == 2 && !dhcp_got) {                          
        dhcp_server = src_ip;
        dhcp_send(3, htons32(d->yiaddr), src_ip);              
    } else if (mtype == 5) {                              
        net_ip   = htons32(d->yiaddr);
        net_mask = dhcp_opt32(d->opts, olen, 1);
        net_gw   = dhcp_opt32(d->opts, olen, 3);
        net_dns  = dhcp_opt32(d->opts, olen, 6);
        if (!net_mask) net_mask = 0xFFFFFF00u;
        if (!net_dns)  net_dns  = net_gw;
        dhcp_done = 1; dhcp_got = 1;
    }
}

static void dhcp_start(void) {
    dhcp_xid = timer_ticks() ^ 0xDEADBEEFu;
    dhcp_done = 0;
    dhcp_send(1, 0, 0);                             
}

                                                     
                                                       
int net_dhcp_wait(u32 total_ticks) {
    u32 t0 = timer_ticks();
    dhcp_done = 0; dhcp_got = 0;
    int attempt = 0;
    while (!dhcp_done && timer_ticks() - t0 < total_ticks) {
        dhcp_xid = (timer_ticks() ^ 0xDEADBEEFu) + (u32)attempt;
        dhcp_send(1, 0, 0);
        attempt++;
        u32 t1 = timer_ticks();
        while (!dhcp_done && timer_ticks() - t1 < 200
               && timer_ticks() - t0 < total_ticks) {
            net_poll();
            for (volatile int i = 0; i < 10000; i++) { }
        }
    }
                                                                           
                                                                         
                                                                       
                                    
    if (!dhcp_done && !using_real_nic) {
        net_ip   = (10u<<24)|(0u<<16)|(2u<<8)|15u;                  
        net_mask = (255u<<24)|(255u<<16)|(255u<<8)|0u;                    
        net_gw   = (10u<<24)|(0u<<16)|(2u<<8)|2u;                  
        net_dns  = (10u<<24)|(0u<<16)|(2u<<8)|3u;                  
        dhcp_done = 1;
    }
    return dhcp_done;
}

void net_dhcp_restart(void) { dhcp_got = 0; net_dhcp_wait(1000); }

                               
#define DNS_PORT 53
#define DNS_LOCAL 5353                  

static u16 dns_txid;
static u32 dns_answer;
static int dns_done;

typedef struct {
    u16 id, flags, qdcount, ancount, nscount, arcount;
} __attribute__((packed)) dns_hdr_t;

static int dns_encode_name(const char *name, u8 *buf) {
    u8 *p = buf;
    while (*name) {
        const char *dot = name;
        while (*dot && *dot != '.') dot++;
        int l = (int)(dot - name);
        *p++ = (u8)l;
        for (int i = 0; i < l; i++) *p++ = (u8)name[i];
        name = *dot ? dot + 1 : dot;
    }
    *p++ = 0;
    return (int)(p - buf);
}

static void dns_query(const char *name) {
    u8 pkt[512];
    dns_hdr_t *h = (dns_hdr_t *)pkt;
    h->id = htons16(dns_txid); h->flags = htons16(0x0100);
    h->qdcount = htons16(1); h->ancount = 0; h->nscount = 0; h->arcount = 0;
    int off = 12;
    off += dns_encode_name(name, pkt + off);
    pkt[off++] = 0; pkt[off++] = 1;                 
    pkt[off++] = 0; pkt[off++] = 1;                   
    udp_send(net_dns, 1024, DNS_PORT, pkt, off);
}

static void dns_rx(u32 src_ip, u16 sport, const u8 *data, int len) {
    (void)src_ip; (void)sport;
    if (len < 12) return;
    const dns_hdr_t *h = (const dns_hdr_t *)data;
    if (htons16(h->id) != dns_txid) return;
    if (!(htons16(h->flags) & 0x8000)) return;                  
    int ancount = htons16(h->ancount);
    if (!ancount) return;

    const u8 *p = data + 12;
                           
    while (p < data + len && *p) {
        if ((*p & 0xC0) == 0xC0) { p += 2; break; }
        p += *p + 1;
    }
    if (*p == 0) p++;
    p += 4;                                                  

    for (int i = 0; i < ancount && p + 12 <= data + len; i++) {
                                   
        if ((*p & 0xC0) == 0xC0) p += 2;
        else { while (*p && p < data + len) p += *p + 1; if (p < data + len) p++; }
        u16 rtype = (u16)((p[0] << 8) | p[1]);
        u16 rdlen = (u16)((p[8] << 8) | p[9]);
        p += 10;
        if (rtype == 1 && rdlen == 4 && p + 4 <= data + len) {
            dns_answer = ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];
            dns_done = 1;
            return;
        }
        p += rdlen;
    }
}

int dns_resolve(const char *name, u32 *ip) {
    if (net_parse_ip(name, ip)) return 1;
    if (!net_ip || !net_dns) return 0;
    dns_txid++; dns_done = 0; dns_answer = 0;
    dns_query(name);
    u32 t0 = timer_ticks();
    while (!dns_done && timer_ticks() - t0 < 500) net_poll();
    if (dns_done) { *ip = dns_answer; return 1; }
    return 0;
}

                                           
static void rx_handler(const u8 *frame, int len) {
    if (len < 14) return;
    const eth_hdr_t *eh = (const eth_hdr_t *)frame;
    u16 etype = htons16(eh->type);
    const u8 *pay = frame + 14;
    int plen = len - 14;

    if (etype == ET_ARP && plen >= (int)sizeof(arp_t)) {
        arp_rx((const arp_t *)pay);
        return;
    }
    if (etype != ET_IP || plen < 20) return;
    const ip_hdr_t *ih = (const ip_hdr_t *)pay;
    int ihl = (ih->ihl_ver & 0xF) * 4;
    if (ihl < 20 || checksum(ih, ihl)) return;
    u32 src = htons32(ih->src);
    const u8 *ipay = pay + ihl;
    int iplen = htons16(ih->len) - ihl;
    if (iplen < 0) return;

    extern void tcp_rx_hook(u32, const u8 *, int);
    if (ih->proto == IP_ICMP) icmp_rx(src, ipay, iplen);
    else if (ih->proto == IP_UDP) udp_rx(src, ipay, iplen);
    else if (ih->proto == 6)  tcp_rx_hook(src, ipay, iplen);
}

                                             
int net_present(void) { return nic_ok; }
int net_is_real_nic(void) { return using_real_nic; }
int net_link_up(void) { return using_real_nic ? rtl8168_link_up() : 1; }

void net_poll(void) {
    if (!nic_ok) return;
    if (using_real_nic) rtl8168_poll(rx_handler);
    else                nic_poll(rx_handler);
}

void net_init(void) {
                                                                    
                                                                             
    if (rtl8168_init()) {
        nic_ok = 1; using_real_nic = 1;
        rtl8168_mac(net_mac);
        udp_register(68, dhcp_rx);
        udp_register(DNS_PORT, dns_rx);
        net_ip = net_mask = net_gw = net_dns = 0;
        return;
    }
    nic_ok = nic_init();
    using_real_nic = 0;
    if (!nic_ok) return;
    nic_mac(net_mac);
    udp_register(68, dhcp_rx);
    udp_register(DNS_PORT, dns_rx);
    net_ip = net_mask = net_gw = net_dns = 0;
    ip_ok = 0;
}

int arp_resolve_pub(u32 ip, u8 *mac, u32 ticks) { return arp_resolve(ip, mac, ticks); }
