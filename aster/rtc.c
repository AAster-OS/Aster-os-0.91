#include "kernel.h"

static u8 cmos(u8 reg) { outb(0x70, reg); return inb(0x71); }
static int bcd(int v) { return (v & 0x0F) + (v >> 4) * 10; }

void rtc_read(int *year, int *mon, int *day, int *hour, int *min, int *sec) {
    int guard = 100000;
    while ((cmos(0x0A) & 0x80) && guard--) { }
    int s = cmos(0x00), m = cmos(0x02), h = cmos(0x04);
    int d = cmos(0x07), mo = cmos(0x08), y = cmos(0x09);
    int b = cmos(0x0B);
    int pm = h & 0x80;
    h &= 0x7F;
    if (!(b & 4)) { s = bcd(s); m = bcd(m); h = bcd(h); d = bcd(d); mo = bcd(mo); y = bcd(y); }
    if (!(b & 2)) { if (h == 12) h = 0; if (pm) h += 12; }
    int year_value = 2000 + y;
                                                                              
    h += 3;
    if (h >= 24) {
        h -= 24;
        static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
        int lim = (mo >= 1 && mo <= 12) ? mdays[mo-1] : 31;
        if (mo == 2 && ((year_value % 4 == 0 && year_value % 100 != 0) || year_value % 400 == 0)) lim++;
        if (++d > lim) { d = 1; if (++mo > 12) { mo = 1; year_value++; } }
    }
    *year = year_value; *mon = mo; *day = d; *hour = h; *min = m; *sec = s;
}
