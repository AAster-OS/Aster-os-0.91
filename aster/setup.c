#include "kernel.h"

static void bg(void) {
    gfx_clip_reset();
    gfx_fill(0, 0, gfx_w, gfx_h, gfx_blue);
    gfx_text(16, 8, "Aster OS Setup", GFX_WHITE, 0, GT_BOLD);
    gfx_fill(0, 30, gfx_w, 2, GFX_WHITE);
}

static void status(const char *s) {
    gfx_fill(0, gfx_h - 24, gfx_w, 24, gfx_grey);
    gfx_text(12, gfx_h - 20, s, GFX_BLACK, 0, 0);
    const char *lay = kb_layout() ? "[RU]" : "[EN]";
    gfx_text(gfx_w - 12 - gfx_text_w(lay, 0), gfx_h - 20, lay, GFX_BLACK, 0, GT_BOLD);
}

static void center(int y, const char *s, u32 c, int flags) {
    gfx_text((gfx_w - gfx_text_w(s, flags)) / 2, y, s, c, 0, flags);
}

void setup_screen_nick(const char *text) {
    bg();
    status("ENTER = Continue    ALT+SHIFT = Switch keyboard layout");
    center(gfx_h / 3 - 16, "Hello, this is Aster OS", GFX_WHITE, GT_SCALE2);
    center(gfx_h / 3 + 50, "Enter your nickname:", GFX_WHITE, 0);
    int fw = 300, fx = (gfx_w - fw) / 2, fy = gfx_h / 3 + 84;
    gfx_fill(fx, fy, fw, 30, gfx_grey);
    gfx_rect(fx - 1, fy - 1, fw + 2, 32, GFX_WHITE);
    int ex = gfx_text(fx + 8, fy + 7, text, GFX_BLACK, 0, 0);
    gfx_fill(ex, fy + 7, 8, 16, GFX_BLACK);
    gfx_flush();
}

void setup_screen_lang(int sel) {
    static const char *names[2] = {"English", "Русский"};
    bg();
    status("UP/DOWN = Select    ENTER = Confirm");
    center(gfx_h / 3 - 16, "Select language", GFX_WHITE, GT_SCALE2);
    for (int i = 0; i < 2; i++) {
        int w = 260, x = (gfx_w - w) / 2, y = gfx_h / 3 + 60 + i * 44;
        if (i == sel) gfx_fill(x, y, w, 34, gfx_grey);
        else gfx_rect(x, y, w, 34, GFX_WHITE);
        gfx_text(x + (w - gfx_text_w(names[i], GT_BOLD)) / 2, y + 9, names[i],
                 i == sel ? GFX_BLACK : GFX_WHITE, 0, GT_BOLD);
    }
    gfx_flush();
}

void setup_run(char *nick, int size) {
    u8 ends[40];
    int n = 0, len = 0;
    nick[0] = 0;

    for (;;) {
        setup_screen_nick(nick);
        gui_dirty = 0;
        int k;
        while ((k = kb_poll()) == -1 && !gui_dirty) cpu_wait();
        gui_dirty = 0;
        if (k == -1) continue;
        if (k == '\n') break;
        if (k == '\b') { if (n > 0) { n--; len = n ? ends[n - 1] : 0; nick[len] = 0; } continue; }
        if (k >= 32 && k < 0x1000 && k != 127 && n < 20) {
            char tmp[4];
            int l = utf8_encode((u32)k, tmp);
            if (len + l >= size) continue;
            for (int i = 0; i < l; i++) nick[len + i] = tmp[i];
            len += l; nick[len] = 0; ends[n++] = (u8)len;
        }
    }
    if (len == 0) { const char *d = "user"; int i = 0; while (d[i] && i < size - 1) { nick[i] = d[i]; i++; } nick[i] = 0; }

    int sel = 0;
    for (;;) {
        setup_screen_lang(sel);
        gui_dirty = 0;
        int k;
        while ((k = kb_poll()) == -1 && !gui_dirty) cpu_wait();
        gui_dirty = 0;
        if (k == KEY_UP || k == '1') sel = 0;
        else if (k == KEY_DOWN || k == '2') sel = 1;
        else if (k == '\n') break;
    }
    lang_set(sel == 1 ? LANG_RU : LANG_EN);
}
