#include "kernel.h"

static volatile u16 *const vga = (volatile u16 *)0xB8000;
static int row, col;

void vga_init(void) {
    for (int i = 0; i < 80 * 25; i++) vga[i] = (u16)' ' | (0x07 << 8);
    row = col = 0;
}

void vga_putc(char c) {
    if (c == '\n') { col = 0; row++; }
    else if ((u8)c >= 0x80) { }
    else { vga[row * 80 + col] = (u16)(u8)c | (0x07 << 8); if (++col >= 80) { col = 0; row++; } }
    if (row >= 25) {
        for (int i = 0; i < 80 * 24; i++) vga[i] = vga[i + 80];
        for (int i = 80 * 24; i < 80 * 25; i++) vga[i] = (u16)' ' | (0x07 << 8);
        row = 24;
    }
}

void vga_puts(const char *s) { while (*s) vga_putc(*s++); }
