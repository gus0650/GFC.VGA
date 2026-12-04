/* GFC.VGA - system, video, palette, text, timer, input, files */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <pc.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <sys/nearptr.h>
#include <sys/movedata.h>
#include <sys/farptr.h>
#include "gfc.h"
#include "gfc_internal.h"

static unsigned char back[GFC_W * GFC_H];
static unsigned char *vga;
static unsigned char font8[256 * 8];
static int started;

/* The PIT (channel 0) is set to TIMER_HZ by gfc_init; our own interrupt handler counts it. */
#define TIMER_HZ 140
#define PIT_DIV  (1193182 / TIMER_HZ)    /* 8522 PIT steps per timer tick */

/* ======================= keyboard (int 9) ======================= */

static volatile unsigned char key_live[128];
static volatile unsigned char key_hit[128];
static volatile unsigned char key_last;            /* last key-down scancode, for diagnostics */        /* set on every key-down, cleared by gfc_input_update() */
static unsigned char key_now[128], key_prev[128], key_tap[128];
static _go32_dpmi_seginfo kb_old, kb_new;

static void kb_handler(void)
{
    unsigned char sc = inportb(0x60);
    if (sc != 0xE0) {                    /* extended prefix: next byte is the key */
        if (sc & 0x80) key_live[sc & 0x7F] = 0;
        else { if (!key_live[sc]) key_hit[sc] = 1; key_live[sc] = 1; key_last = sc; }   /* ignore typematic repeats */
    }
    outportb(0x20, 0x20);
}
static void kb_handler_end(void) { }

static void kb_install(void)
{
    _go32_dpmi_lock_data((void *)key_live, sizeof key_live);
    _go32_dpmi_lock_data((void *)key_hit, sizeof key_hit);
    _go32_dpmi_lock_data((void *)&key_last, sizeof key_last);
    _go32_dpmi_lock_code(kb_handler, (char *)kb_handler_end - (char *)kb_handler);
    _go32_dpmi_get_protected_mode_interrupt_vector(9, &kb_old);
    kb_new.pm_offset = (unsigned long)kb_handler;
    kb_new.pm_selector = _go32_my_cs();
    _go32_dpmi_allocate_iret_wrapper(&kb_new);
    _go32_dpmi_set_protected_mode_interrupt_vector(9, &kb_new);
}

static void kb_remove(void)
{
    _go32_dpmi_set_protected_mode_interrupt_vector(9, &kb_old);
    _go32_dpmi_free_iret_wrapper(&kb_new);
}

/* ======================= gameport (port 201h) ======================= */

static int joy_ok, joy_axes_ok, joy_cx, joy_cy, joy_x, joy_y, joy_port = 0xFF;
static unsigned char btn_now[BTN_COUNT], btn_prev[BTN_COUNT];

/* PIT channel 0 counter. It counts down at 1.193 MHz whatever the CPU speed, from PIT_DIV
 * to 1 and again (mode 2, set by the timer code in gfc_init). */
static unsigned pit_read(void)
{
    outportb(0x43, 0x00);                /* latch channel 0 */
    unsigned lo = inportb(0x40);
    unsigned hi = inportb(0x40);
    return lo | hi << 8;
}

#define JOY_TIMEOUT 8000                 /* PIT steps, about 7 ms */

/* Reads both axes of stick 1: time from the trigger until bits 0 and 1 drop, in PIT steps.
 * Timing with the PIT instead of loop passes keeps the values independent of CPU speed.
 * Returns 0 if an axis never settles, e.g. no stick connected. */
static int joy_read(int *x, int *y)
{
    int tx = -1, ty = -1, elapsed = 0;
    unsigned prev = pit_read();
    outportb(0x201, 0);
    for (;;) {
        unsigned char v = inportb(0x201);
        unsigned now = pit_read();
        elapsed += now <= prev ? (int)(prev - now) : (int)(prev + PIT_DIV - now);   /* counter wrapped */
        prev = now;
        if (tx < 0 && !(v & 1)) tx = elapsed;
        if (ty < 0 && !(v & 2)) ty = elapsed;
        if (tx >= 0 && ty >= 0) break;
        if (elapsed > JOY_TIMEOUT) return 0;
    }
    *x = tx > 0 ? tx : 1;
    *y = ty > 0 ? ty : 1;
    return 1;
}

void gfc_joy_calibrate(void)
{
    joy_port = inportb(0x201);
    joy_axes_ok = joy_read(&joy_cx, &joy_cy);
    joy_ok = joy_axes_ok || joy_port != 0xFF;    /* no gameport reads as 0xFF */
}

int gfc_joy_present(void) { return joy_ok; }

void gfc_joy_raw(int *x, int *y, int *cx, int *cy, int *port)
{
    *x = joy_x; *y = joy_y; *cx = joy_cx; *cy = joy_cy; *port = joy_port;
}

static void joy_update(void)
{
    memset(btn_now, 0, sizeof btn_now);
    if (!joy_ok) return;

    /* buttons: bits 4-7, 0 = pressed; read on their own so a failed axis read cannot hide them */
    unsigned char b = inportb(0x201);
    joy_port = b;
    btn_now[BTN_1] = !(b & 0x10);
    btn_now[BTN_2] = !(b & 0x20);
    btn_now[BTN_3] = !(b & 0x40);
    btn_now[BTN_4] = !(b & 0x80);

    if (joy_axes_ok && joy_read(&joy_x, &joy_y)) {
        btn_now[BTN_LEFT]  = joy_x < joy_cx / 2;
        btn_now[BTN_RIGHT] = joy_x > joy_cx * 3 / 2;
        btn_now[BTN_UP]    = joy_y < joy_cy / 2;
        btn_now[BTN_DOWN]  = joy_y > joy_cy * 3 / 2;
    }
}

void gfc_input_update(void)
{
    memcpy(key_prev, key_now, sizeof key_now);
    for (int i = 0; i < 128; i++) {
        key_now[i] = key_live[i];
        key_tap[i] = key_hit[i];         /* catches taps shorter than one frame */
        key_hit[i] = 0;
    }
    memcpy(btn_prev, btn_now, sizeof btn_now);
    joy_update();
}

int gfc_key_last(void)         { return key_last; }
int gfc_key_down(int k)        { return k >= 0 && k < 128 && key_now[k]; }
int gfc_key_pressed(int k)     { return k >= 0 && k < 128 && (key_tap[k] || (key_now[k] && !key_prev[k])); }
int gfc_key_released(int k)    { return k >= 0 && k < 128 && !key_now[k] && key_prev[k]; }
int gfc_button_down(int b)     { return b >= 0 && b < BTN_COUNT && btn_now[b]; }
int gfc_button_pressed(int b)  { return b >= 0 && b < BTN_COUNT && btn_now[b] && !btn_prev[b]; }
int gfc_button_released(int b) { return b >= 0 && b < BTN_COUNT && !btn_now[b] && btn_prev[b]; }

/* ======================= timer ======================= */

/* Own timer interrupt at TIMER_HZ instead of uclock(), which miscounts on some machines
 * (MiSTer ao486). The handler also advances the BIOS tick count at 18.2 Hz, so the DOS
 * clock stays right without calling the old handler. */
static volatile unsigned long timer_count, pit_accum;
static _go32_dpmi_seginfo timer_old, timer_new;
static unsigned long next_tick;

static void timer_handler(void)
{
    timer_count++;
    pit_accum += PIT_DIV;
    if (pit_accum >= 65536) {
        pit_accum -= 65536;
        unsigned long t = _farpeekl(_dos_ds, 0x46C) + 1;
        if (t >= 0x1800B0) { t = 0; _farpokeb(_dos_ds, 0x470, 1); }   /* midnight */
        _farpokel(_dos_ds, 0x46C, t);
    }
    outportb(0x20, 0x20);
}
static void timer_handler_end(void) { }

static void pit_set(unsigned div)
{
    outportb(0x43, 0x34);                /* channel 0, low+high byte, mode 2 */
    outportb(0x40, div & 0xFF);
    outportb(0x40, div >> 8);
}

static void timer_install(void)
{
    _go32_dpmi_lock_code(timer_handler, (char *)timer_handler_end - (char *)timer_handler);
    _go32_dpmi_lock_data((void *)&timer_count, sizeof timer_count);
    _go32_dpmi_lock_data((void *)&pit_accum, sizeof pit_accum);
    _go32_dpmi_lock_data((void *)&_go32_info_block, sizeof _go32_info_block);   /* _dos_ds */
    _go32_dpmi_get_protected_mode_interrupt_vector(8, &timer_old);
    timer_new.pm_offset = (unsigned long)timer_handler;
    timer_new.pm_selector = _go32_my_cs();
    _go32_dpmi_allocate_iret_wrapper(&timer_new);
    disable();
    _go32_dpmi_set_protected_mode_interrupt_vector(8, &timer_new);
    pit_set(PIT_DIV);
    enable();
}

static void timer_remove(void)
{
    disable();
    pit_set(0);                          /* 0 = 65536: the normal 18.2 Hz */
    _go32_dpmi_set_protected_mode_interrupt_vector(8, &timer_old);
    enable();
    _go32_dpmi_free_iret_wrapper(&timer_new);
}

/* 70 Hz ticks and milliseconds since gfc_init() */
unsigned long gfc_ticks(void) { return timer_count / 2; }
unsigned long gfc_ms(void)    { return timer_count * 1000 / TIMER_HZ; }

void gfc_wait_tick(void)
{
    unsigned long now = timer_count;
    if ((long)(now - next_tick) > 20) next_tick = now;   /* resync after a stall (signed: next_tick may be ahead) */
    while ((long)(timer_count - next_tick) < 0) ;
    next_tick += 2;                              /* 2 timer ticks = 1/70 s */
}

/* ======================= system ======================= */

static void set_mode(int m)
{
    __dpmi_regs r;
    memset(&r, 0, sizeof r);
    r.x.ax = m;
    __dpmi_int(0x10, &r);
}

static void load_font(void)
{
    __dpmi_regs r;
    memset(&r, 0, sizeof r);
    r.x.ax = 0x1130;
    r.h.bh = 3;                          /* 8x8 font */
    __dpmi_int(0x10, &r);
    dosmemget((unsigned long)r.x.es * 16 + r.x.bp, sizeof font8, font8);
}

int gfc_init(void)
{
    if (started) return GFC_OK;
    if (!__djgpp_nearptr_enable()) return GFC_ERR_MEMORY;
    vga = (unsigned char *)(0xA0000 + __djgpp_conventional_base);
    set_mode(0x13);
    load_font();
    kb_install();
    timer_install();                     /* also puts the PIT in mode 2, used by joy_read */
    gfc_joy_calibrate();
    gfc_audio_init();
    next_tick = timer_count;
    memset(back, 0, sizeof back);
    started = 1;
    return GFC_OK;
}

void gfc_shutdown(void)
{
    if (!started) return;
    gfc_audio_shutdown();
    timer_remove();
    kb_remove();
    set_mode(0x03);
    __djgpp_nearptr_disable();
    started = 0;
}

void gfc_error(const char *fmt, ...)
{
    va_list ap;
    gfc_shutdown();
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

int gfc_has(int device)
{
    if (device == GFC_DEV_JOY) return joy_ok;
    return gfc_audio_has(device);
}

/* ======================= video ======================= */

unsigned char *gfc_screen(void) { return back; }
void gfc_clear(unsigned char c) { memset(back, c, sizeof back); }

void gfc_vsync(void)
{
    while (inportb(0x3DA) & 8) ;
    while (!(inportb(0x3DA) & 8)) ;
}

void gfc_present(void)
{
    gfc_vsync();
    memcpy(vga, back, sizeof back);
    gfc_audio_update();                  /* keeps the sound mixer and the music going */
}

void gfc_pixel(int x, int y, unsigned char c)
{
    if ((unsigned)x < GFC_W && (unsigned)y < GFC_H) back[y * GFC_W + x] = c;
}

void gfc_rect(int x, int y, int w, int h, unsigned char c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GFC_W) w = GFC_W - x;
    if (y + h > GFC_H) h = GFC_H - y;
    for (int j = 0; j < h; j++) memset(back + (y + j) * GFC_W + x, c, w > 0 ? w : 0);
}

/* ======================= palette ======================= */

void gfc_pal_set(const unsigned char pal[768])
{
    outportb(0x3C8, 0);
    for (int i = 0; i < 768; i++) outportb(0x3C9, pal[i]);
}

void gfc_pal_get(unsigned char pal[768])
{
    outportb(0x3C7, 0);
    for (int i = 0; i < 768; i++) pal[i] = inportb(0x3C9);
}

void gfc_pal_set_colour(int i, int r, int g, int b)
{
    outportb(0x3C8, i);
    outportb(0x3C9, r); outportb(0x3C9, g); outportb(0x3C9, b);
}

void gfc_pal_fade(const unsigned char target[768], int frames)
{
    unsigned char from[768], cur[768];
    gfc_pal_get(from);
    for (int f = 1; f <= frames; f++) {
        for (int i = 0; i < 768; i++) cur[i] = from[i] + (target[i] - from[i]) * f / frames;
        gfc_vsync();
        gfc_pal_set(cur);
    }
}

/* ======================= text ======================= */

void gfc_print(int x, int y, unsigned char c, const char *s)
{
    for (; *s; s++, x += 8) {
        if (x >= GFC_W || y >= GFC_H || y <= -8) break;
        if (x <= -8 || *s == ' ') continue;
        const unsigned char *glyph = font8 + (unsigned char)*s * 8;
        if (x >= 0 && x <= GFC_W - 8 && y >= 0 && y <= GFC_H - 8) {
            /* whole character on screen: write straight into the back buffer */
            unsigned char *d = back + y * GFC_W + x;
            for (int row = 0; row < 8; row++, d += GFC_W) {
                unsigned bits = glyph[row];
                if (!bits) continue;
                if (bits & 0x80) d[0] = c;
                if (bits & 0x40) d[1] = c;
                if (bits & 0x20) d[2] = c;
                if (bits & 0x10) d[3] = c;
                if (bits & 0x08) d[4] = c;
                if (bits & 0x04) d[5] = c;
                if (bits & 0x02) d[6] = c;
                if (bits & 0x01) d[7] = c;
            }
        } else {
            /* partly off screen: clip each pixel */
            for (int row = 0; row < 8; row++)
                for (int col = 0; col < 8; col++)
                    if (glyph[row] & (0x80 >> col)) gfc_pixel(x + col, y + row, c);
        }
    }
}

void gfc_printf(int x, int y, unsigned char c, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    gfc_print(x, y, c, buf);
}

int gfc_text_width(const char *s) { return (int)strlen(s) * 8; }

/* ======================= files ======================= */

long gfc_load(const char *path, void *buffer, long max)
{
    FILE *f = fopen(path, "rb");
    if (!f) return GFC_ERR_FILE;
    long n = (long)fread(buffer, 1, max, f);
    fclose(f);
    return n;
}

long gfc_file_size(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return GFC_ERR_FILE;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

int gfc_save(const char *path, const void *data, long size)
{
    FILE *f = fopen(path, "wb");
    if (!f) return GFC_ERR_FILE;
    long n = (long)fwrite(data, 1, size, f);
    fclose(f);
    return n == size ? GFC_OK : GFC_ERR_FILE;
}
