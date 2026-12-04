/* VGA + Sound Blaster test build (DJGPP, Mode 13h)
 * - 256-colour palette, animated bars + bouncing block, vsync
 * - Sound Blaster: BLASTER parse, DSP reset, 8-bit DMA blip on SPACE
 * - OPL2 FM: note on startup and on F
 * ESC quits.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <conio.h>
#include <pc.h>
#include <dpmi.h>
#include <go32.h>
#include <sys/nearptr.h>
#include <sys/movedata.h>
#include "pcx.h"

#define W 320
#define H 200

static unsigned char *vga;
static unsigned char back[W * H];

/* ---------- video ---------- */
static void set_mode(int m) { __dpmi_regs r; memset(&r, 0, sizeof r); r.x.ax = m; __dpmi_int(0x10, &r); }

static void set_color(int i, int r, int g, int b) {
    outportb(0x3C8, i); outportb(0x3C9, r); outportb(0x3C9, g); outportb(0x3C9, b);
}

static void wait_vsync(void) {
    while (inportb(0x3DA) & 8) ;
    while (!(inportb(0x3DA) & 8)) ;
}

static void make_palette(int shift) {
    outportb(0x3C8, 0);
    for (int i = 0; i < 256; i++) {
        int k = (i + shift) & 255;
        double t = k / 256.0 * 6.2831853;
        outportb(0x3C9, (int)(31 + 31 * sin(t)));
        outportb(0x3C9, (int)(31 + 31 * sin(t + 2.094)));
        outportb(0x3C9, (int)(31 + 31 * sin(t + 4.188)));
    }
    set_color(0, 0, 0, 0);       /* fixed black */
    set_color(255, 63, 63, 63);  /* fixed white */
}

/* 8x8 font copied from the VGA BIOS (int 10h AX=1130h, BH=3) */
static unsigned char font8[256 * 8];
static void load_font(void) {
    __dpmi_regs r; memset(&r, 0, sizeof r);
    r.x.ax = 0x1130; r.h.bh = 3; __dpmi_int(0x10, &r);
    dosmemget((unsigned long)r.x.es * 16 + r.x.bp, sizeof font8, font8);
}
static void draw_text(int x, int y, const char *s, unsigned char c) {
    for (; *s; s++, x += 8)
        for (int row = 0; row < 8; row++) {
            unsigned char bits = font8[(unsigned char)*s * 8 + row];
            for (int col = 0; col < 8; col++)
                if (bits & (0x80 >> col)) back[(y + row) * W + x + col] = c;
        }
}

/* ---------- Sound Blaster ---------- */
static int sb_base, sb_irq, sb_dma = -1, sb_ok;
static int dma_sel; static unsigned long dma_phys;

static void parse_blaster(void) {
    const char *b = getenv("BLASTER");
    if (!b) return;
    for (const char *p = b; *p; p++) {
        if (*p == 'A') sb_base = (int)strtol(p + 1, NULL, 16);
        if (*p == 'I') sb_irq = atoi(p + 1);
        if (*p == 'D') sb_dma = atoi(p + 1);
    }
}

static void dsp_write(int v) { int n = 65535; while ((inportb(sb_base + 0xC) & 0x80) && n--) ; outportb(sb_base + 0xC, v); }

static int dsp_reset(void) {
    outportb(sb_base + 6, 1);
    for (int i = 0; i < 100; i++) inportb(sb_base + 6);
    outportb(sb_base + 6, 0);
    for (int i = 0; i < 65535; i++)
        if ((inportb(sb_base + 0xE) & 0x80) && inportb(sb_base + 0xA) == 0xAA) return 1;
    return 0;
}

#define BLIP_LEN 6000
static void sb_init(void) {
    parse_blaster();
    if (!sb_base || sb_dma != 1) return;           /* this test uses 8-bit DMA ch 1 */
    if (!dsp_reset()) return;
    /* conventional memory for DMA, 2x size so a 64K-safe window always exists */
    int seg = __dpmi_allocate_dos_memory((BLIP_LEN * 2 + 15) / 16, &dma_sel);
    if (seg < 0) return;
    dma_phys = (unsigned long)seg * 16;
    if ((dma_phys >> 16) != ((dma_phys + BLIP_LEN - 1) >> 16))
        dma_phys = (dma_phys + 0xFFFF) & ~0xFFFFUL;
    /* build a falling chirp, 8-bit unsigned */
    static unsigned char s[BLIP_LEN];
    double ph = 0;
    for (int i = 0; i < BLIP_LEN; i++) {
        double f = 1200.0 - 900.0 * i / BLIP_LEN;
        ph += f / 22050.0;
        double env = 1.0 - (double)i / BLIP_LEN;
        s[i] = (unsigned char)(128 + 100 * env * ((ph - (int)ph) < 0.5 ? 1 : -1));
    }
    dosmemput(s, BLIP_LEN, dma_phys);
    dsp_write(0xD1);                                /* speaker on */
    sb_ok = 1;
}

static void sb_play_blip(void) {
    if (!sb_ok) return;
    inportb(sb_base + 0xE);                         /* ack any previous IRQ */
    unsigned len = BLIP_LEN - 1;
    outportb(0x0A, 0x05);                           /* mask ch1 */
    outportb(0x0C, 0x00);                           /* clear flip-flop */
    outportb(0x0B, 0x49);                           /* single, mem->dev, ch1 */
    outportb(0x02, dma_phys & 0xFF);
    outportb(0x02, (dma_phys >> 8) & 0xFF);
    outportb(0x83, (dma_phys >> 16) & 0xFF);        /* page reg ch1 */
    outportb(0x03, len & 0xFF);
    outportb(0x03, len >> 8);
    outportb(0x0A, 0x01);                           /* unmask ch1 */
    dsp_write(0x40); dsp_write(256 - 1000000 / 22050); /* time constant */
    dsp_write(0x14); dsp_write(len & 0xFF); dsp_write(len >> 8);
}

/* ---------- OPL2 FM ---------- */
static int opl_ok;
static void opl_w(int reg, int val) {
    outportb(0x388, reg); for (int i = 0; i < 6; i++) inportb(0x388);
    outportb(0x389, val); for (int i = 0; i < 35; i++) inportb(0x388);
}
static void opl_init(void) {
    opl_w(0x04, 0x60); opl_w(0x04, 0x80);
    int a = inportb(0x388);
    opl_w(0x02, 0xFF); opl_w(0x04, 0x21);
    for (int i = 0; i < 200; i++) inportb(0x388);
    int b = inportb(0x388);
    opl_w(0x04, 0x60); opl_w(0x04, 0x80);
    opl_ok = ((a & 0xE0) == 0x00) && ((b & 0xE0) == 0xC0);
    if (!opl_ok) return;
    opl_w(0x01, 0x20);
    opl_w(0x20, 0x01); opl_w(0x40, 0x10); opl_w(0x60, 0xF0); opl_w(0x80, 0x77);
    opl_w(0x23, 0x01); opl_w(0x43, 0x00); opl_w(0x63, 0xF0); opl_w(0x83, 0x77);
    opl_w(0xC0, 0x06);
}
static void opl_note(int fnum, int block, int on) {
    if (!opl_ok) return;
    opl_w(0xA0, fnum & 0xFF);
    opl_w(0xB0, ((fnum >> 8) & 3) | (block << 2) | (on ? 0x20 : 0));
}

/* ---------- main ---------- */
int main(int argc, char **argv) {
    int selftest = argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/');
    sb_init();
    opl_init();
    if (!__djgpp_nearptr_enable()) { puts("nearptr failed"); return 1; }
    vga = (unsigned char *)(0xA0000 + __djgpp_conventional_base);
    set_mode(0x13);
    load_font();

    /* PCX viewer: if IMAGE.PCX exists, show it with its own palette */
    unsigned char pcx_pal[768];
    if (pcx_load("IMAGE.PCX", back, W, H, pcx_pal) == 0) {
        wait_vsync();
        outportb(0x3C8, 0);
        for (int i = 0; i < 768; i++) outportb(0x3C9, pcx_pal[i]);
        memcpy(vga, back, sizeof back);
        if (selftest) {
            for (int i = 0; i < 35; i++) wait_vsync();
            unsigned char dac[768];               /* read back what the DAC holds */
            outportb(0x3C7, 0);
            for (int i = 0; i < 768; i++) dac[i] = inportb(0x3C9);
            FILE *f = fopen("SHOT.RAW", "wb");
            if (f) { fwrite(dac, 1, 768, f); fwrite(vga, 1, W * H, f); fclose(f); }
        } else {
            while (getch() != 27) ;
        }
        set_mode(0x03);
        __djgpp_nearptr_disable();
        puts("PCX shown.");
        return 0;
    }

    char l1[40], l2[40];
    if (sb_ok) snprintf(l1, sizeof l1, "SB OK A%X I%d D%d", sb_base, sb_irq, sb_dma);
    else       snprintf(l1, sizeof l1, "SB NOT FOUND");
    snprintf(l2, sizeof l2, "OPL %s", opl_ok ? "OK" : "NOT FOUND");

    int bx = 40, by = 60, dx = 2, dy = 1, frame = 0, note_off = 30;
    opl_note(0x241, 4, 1);                          /* A4 on start */
    for (;;) {
        if (kbhit()) {
            int k = getch();
            if (k == 27) break;
            if (k == ' ') sb_play_blip();
            if (k == 'f' || k == 'F') { opl_note(0x241, 4, 0); opl_note(0x2AE, 4, 1); note_off = frame + 20; }
        }
        if (selftest && frame == 90) sb_play_blip();
        if (selftest && frame == 140) {
            unsigned char pal[768]; outportb(0x3C7, 0);
            for (int i = 0; i < 768; i++) pal[i] = inportb(0x3C9);
            FILE *f = fopen("SHOT.RAW", "wb");
            if (f) { fwrite(pal, 1, 768, f); fwrite(vga, 1, W * H, f); fclose(f); }
            break;
        }
        if (frame == note_off) opl_note(0x241, 4, 0);

        for (int y = 0; y < H; y++)
            memset(back + y * W, 1 + ((y + frame) % 253), W);
        for (int y = 0; y < 24; y++) memset(back + (y + 4) * W + 4, 0, 200);
        draw_text(8, 6, l1, 255);
        draw_text(8, 18, l2, 255);
        for (int y = 0; y < 32; y++) memset(back + (by + y) * W + bx, 0, 32);
        for (int y = 2; y < 30; y++) memset(back + (by + y) * W + bx + 2, 128, 28);
        bx += dx; by += dy;
        if (bx < 1 || bx > W - 33) dx = -dx;
        if (by < 1 || by > H - 33) dy = -dy;

        wait_vsync();
        make_palette(frame);
        memcpy(vga, back, sizeof back);
        frame++;
    }
    opl_note(0, 0, 0);
    set_mode(0x03);
    __djgpp_nearptr_disable();
    puts("VGA test done.");
    return 0;
}
