#include "kernel.h"
#include "keymap.h"

#define BUF 256
static volatile u16 buf[BUF];
static volatile u32 head, tail;
static int shift, ctrl, alt, caps, ext, layout;

static void push(u16 k) {
    u32 n = (head + 1) % BUF;
    if (n != tail) { buf[head] = k; head = n; }
}

static int is_letter(u16 c) {
    return (c >= 'a' && c <= 'z') || (c >= 0x430 && c <= 0x44F) || c == 0x451;
}

static void toggle_layout(void) {
    layout ^= 1;
    gui_dirty = 1;
}

static void kb_handler(regs_t *r) {
    (void)r;
    u8 sc = inb(0x60);

    if (sc == 0xE0) { ext = 1; return; }
    int release = sc & 0x80;
    sc &= 0x7F;

    if (ext) {                                                
        ext = 0;
        if (!release) {
            if (sc == 0x48) push(KEY_UP);
            else if (sc == 0x50) push(KEY_DOWN);
            else if (sc == 0x4B) push(KEY_LEFT);
            else if (sc == 0x4D) push(KEY_RIGHT);
            else if (sc == 0x49) push(KEY_PGUP);                
            else if (sc == 0x51) push(KEY_PGDN);                  
        }
        return;
    }

                                                              
    if (sc == 0x2A || sc == 0x36) { shift = !release; if (!release && (ctrl || alt)) toggle_layout(); return; }
    if (sc == 0x1D) { ctrl = !release; if (!release && shift) toggle_layout(); return; }
    if (sc == 0x38) { alt = !release;  if (!release && shift) toggle_layout(); return; }
    if (sc == 0x32 && alt && !release) { push(0x100D); return; }            

    if (release) return;
    if (sc == 0x3A) { caps ^= 1; return; }
    if (sc >= KM_SIZE) return;

    u16 base = km[layout][0][sc];
    if (!base) return;
    int s = shift;
    if (caps && is_letter(base)) s ^= 1;
    push(km[layout][s][sc]);
}

                                                
static int kb_mouse_mode = 0;

void kb_mouse_toggle(void) { kb_mouse_mode ^= 1; }
int  kb_mouse_active(void) { return kb_mouse_mode; }

void keyboard_init(void) { irq_install_handler(1, kb_handler); }

int kb_poll(void) {
    if (head == tail) return -1;
    int k = buf[tail];
    tail = (tail + 1) % BUF;
    return k;
}

int kb_getkey(void) {
    while (head == tail) __asm__ volatile("hlt");
    return kb_poll();
}

int kb_layout(void) { return layout; }
