#include "kernel.h"

#ifndef HOST_TEST
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (u8)*a - (u8)*b;
}

void *memset(void *d, int c, size_t n) {
    u8 *p = d;
    while (n--) *p++ = (u8)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n) {
    u8 *dp = d; const u8 *sp = s;
    while (n--) *dp++ = *sp++;
    return d;
}
#endif

u32 utf8_len(const char *s) {
    u32 n = 0;
    for (; *s; s++) if (((u8)*s & 0xC0) != 0x80) n++;
    return n;
}

int utf8_encode(u32 cp, char *out) {
    if (cp < 0x80)  { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    out[0] = '?'; return 1;
}

                                                 
typedef void (*putc_fn)(char, void *);

static void put_num(putc_fn pf, void *cx, u32 v, u32 base, int width, char pad, int neg) {
    char buf[34];
    int i = 0;
    if (v == 0) buf[i++] = '0';
    while (v) { buf[i++] = "0123456789abcdef"[v % base]; v /= base; }
    int len = i + (neg ? 1 : 0);
    if (pad == '0') {
        if (neg) pf('-', cx);
        while (len < width) { pf('0', cx); len++; }
    } else {
        while (len < width) { pf(' ', cx); len++; }
        if (neg) pf('-', cx);
    }
    while (i--) pf(buf[i], cx);
}

static void kv(putc_fn pf, void *cx, const char *fmt, va_list ap) {
    for (; *fmt; fmt++) {
        if (*fmt != '%') { pf(*fmt, cx); continue; }
        fmt++;
        char pad = ' ';
        int width = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        switch (*fmt) {
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; while (*s) pf(*s++, cx); break; }
        case 'c': pf((char)va_arg(ap, int), cx); break;
        case 'd': { int v = va_arg(ap, int); u32 u = v < 0 ? 0u - (u32)v : (u32)v; put_num(pf, cx, u, 10, width, pad, v < 0); break; }
        case 'u': put_num(pf, cx, va_arg(ap, u32), 10, width, pad, 0); break;
        case 'x': put_num(pf, cx, va_arg(ap, u32), 16, width, pad, 0); break;
        case 'p': pf('0', cx); pf('x', cx); put_num(pf, cx, va_arg(ap, u32), 16, 0, ' ', 0); break;
        case '%': pf('%', cx); break;
        case 0:   fmt--; break;
        default:  pf('%', cx); pf(*fmt, cx); break;
        }
    }
}

static void (*kputc_fn)(char) = vga_putc;
static void sink_put(char c, void *cx) { (void)cx; if (kputc_fn) kputc_fn(c); }

void kprintf_set_sink(void (*f)(char)) { kputc_fn = f; }

void kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    kv(sink_put, 0, fmt, ap);
    va_end(ap);
}

struct sbuf { char *b; size_t n, len; };
static void sb_put(char c, void *cx) {
    struct sbuf *s = cx;
    if (s->len + 1 < s->n) s->b[s->len] = c;
    s->len++;
}

int ksnprintf(char *buf, size_t n, const char *fmt, ...) {
    struct sbuf s = { buf, n, 0 };
    va_list ap;
    va_start(ap, fmt);
    kv(sb_put, &s, fmt, ap);
    va_end(ap);
    if (n) buf[s.len < n ? s.len : n - 1] = 0;
    return (int)s.len;
}
