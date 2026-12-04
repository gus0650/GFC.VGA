/* GFC.VGA - Sound Blaster digital sound and OPL FM music.
 *
 * Sound Blaster: 8-bit mono auto-init DMA into a ring buffer in conventional memory.
 * The mixer runs in the main loop (gfc_present calls gfc_audio_update once per frame) and
 * keeps the buffer filled a little ahead of the play position, which it reads from the DMA
 * controller. The interrupt handler only acknowledges the card. No floating point.
 *
 * OPL2/OPL3: notes on the 9 FM channels with a few built-in instruments, and a player for
 * GFM songs (format described in docs/API.md), timed in milliseconds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pc.h>
#include <dpmi.h>
#include <go32.h>
#include <sys/nearptr.h>
#include "gfc.h"
#include "gfc_internal.h"

#define RATE       11025       /* output sample rate */
#define DMA_BUF    2048        /* ring buffer size in bytes (power of two) */
#define AHEAD      640         /* samples mixed ahead of the play position, about 58 ms */
#define VOICES     8
#define MAX_SOUNDS 32

/* ============================================================ Sound Blaster */

typedef struct {
    unsigned char *data;       /* 8-bit unsigned samples */
    long len;                  /* samples */
    unsigned long step;        /* source samples per output sample, 24.8 fixed point */
} Sound;

typedef struct {
    int sound, volume, loop, active;
    unsigned long pos;         /* 24.8 fixed point */
} Voice;

static Sound sounds[MAX_SOUNDS];
static Voice voices[VOICES];
static int next_voice;

static int sb_ok, sb_base, sb_irq, sb_dma;
static int dma_sel;
static unsigned long dma_phys;
static unsigned char *dma_buf;
static int write_pos;

static volatile int irq_base, irq_num;
static _go32_dpmi_seginfo irq_old, irq_new;
static int irq_vector, pic_port, pic_bit, pic_old;

static void dsp_write(int v)
{
    for (int n = 0; n < 65536 && (inportb(sb_base + 0xC) & 0x80); n++) ;
    outportb(sb_base + 0xC, v);
}

static int dsp_read(void)
{
    for (int n = 0; n < 65536; n++)
        if (inportb(sb_base + 0xE) & 0x80) return inportb(sb_base + 0xA);
    return -1;
}

static int dsp_reset(void)
{
    outportb(sb_base + 6, 1);
    for (int i = 0; i < 100; i++) inportb(sb_base + 6);
    outportb(sb_base + 6, 0);
    for (int i = 0; i < 1000; i++)
        if (dsp_read() == 0xAA) return 1;
    return 0;
}

static int mixer_read(int reg)
{
    outportb(sb_base + 4, reg);
    return inportb(sb_base + 5);
}

/* Interrupt: acknowledge the card and the interrupt controller, nothing else. */
static void sb_irq_handler(void)
{
    inportb(irq_base + 0xE);
    if (irq_num >= 8) outportb(0xA0, 0x20);
    outportb(0x20, 0x20);
}
static void sb_irq_handler_end(void) { }

static void parse_blaster(void)
{
    const char *b = getenv("BLASTER");
    sb_base = 0x220; sb_irq = 5; sb_dma = 1;            /* defaults if BLASTER is missing */
    if (!b) return;
    for (const char *p = b; *p; p++) {
        if (*p == 'A' || *p == 'a') sb_base = (int)strtol(p + 1, NULL, 16);
        if (*p == 'I' || *p == 'i') sb_irq = atoi(p + 1);
        if (*p == 'D' || *p == 'd') sb_dma = atoi(p + 1);
    }
}

static void dma_start(void)
{
    static const int page_port[4] = { 0x87, 0x83, 0x81, 0x82 };
    int ch = sb_dma, len = DMA_BUF - 1;
    outportb(0x0A, 4 | ch);                             /* mask */
    outportb(0x0C, 0);                                  /* clear flip-flop */
    outportb(0x0B, 0x58 | ch);                          /* single, auto-init, memory to card */
    outportb(ch * 2, dma_phys & 0xFF);
    outportb(ch * 2, (dma_phys >> 8) & 0xFF);
    outportb(page_port[ch], (dma_phys >> 16) & 0xFF);
    outportb(ch * 2 + 1, len & 0xFF);
    outportb(ch * 2 + 1, len >> 8);
    outportb(0x0A, ch);                                 /* unmask */
}

static int dma_play_pos(void)
{
    int ch = sb_dma;
    outportb(0x0C, 0);
    int lo = inportb(ch * 2 + 1), hi = inportb(ch * 2 + 1);
    int left = ((hi << 8) | lo) & 0xFFFF;               /* transfers left - 1 */
    return (DMA_BUF - 1 - left) & (DMA_BUF - 1);
}

static void sb_init(void)
{
    parse_blaster();
    if (sb_dma < 0 || sb_dma > 3) return;               /* 8-bit DMA channels only */
    if (!dsp_reset()) return;

    dsp_write(0xE1);                                    /* DSP version */
    int major = dsp_read();
    dsp_read();
    if (major >= 4) {                                   /* SB16: ask the card for its IRQ and DMA */
        int irq = mixer_read(0x80), dma = mixer_read(0x81);
        if (irq & 0x02) sb_irq = 5; else if (irq & 0x04) sb_irq = 7; else if (irq & 0x08) sb_irq = 10;
        else if (irq & 0x01) sb_irq = 2;
        if (dma & 0x02) sb_dma = 1; else if (dma & 0x01) sb_dma = 0; else if (dma & 0x08) sb_dma = 3;
    }

    /* DMA buffer in conventional memory, not crossing a 64 KB boundary */
    int seg = __dpmi_allocate_dos_memory((DMA_BUF * 2 + 15) / 16, &dma_sel);
    if (seg < 0) return;
    dma_phys = (unsigned long)seg * 16;
    if ((dma_phys >> 16) != ((dma_phys + DMA_BUF - 1) >> 16)) dma_phys = (dma_phys + 0xFFFF) & ~0xFFFFUL;
    dma_buf = (unsigned char *)(dma_phys + __djgpp_conventional_base);
    memset(dma_buf, 128, DMA_BUF);

    /* interrupt handler */
    irq_base = sb_base;
    irq_num = sb_irq;
    _go32_dpmi_lock_code(sb_irq_handler, (char *)sb_irq_handler_end - (char *)sb_irq_handler);
    _go32_dpmi_lock_data((void *)&irq_base, sizeof irq_base);
    _go32_dpmi_lock_data((void *)&irq_num, sizeof irq_num);
    irq_vector = sb_irq < 8 ? 8 + sb_irq : 0x70 + sb_irq - 8;
    _go32_dpmi_get_protected_mode_interrupt_vector(irq_vector, &irq_old);
    irq_new.pm_offset = (unsigned long)sb_irq_handler;
    irq_new.pm_selector = _go32_my_cs();
    _go32_dpmi_allocate_iret_wrapper(&irq_new);
    _go32_dpmi_set_protected_mode_interrupt_vector(irq_vector, &irq_new);
    pic_port = sb_irq < 8 ? 0x21 : 0xA1;
    pic_bit = 1 << (sb_irq & 7);
    pic_old = inportb(pic_port);
    outportb(pic_port, pic_old & ~pic_bit);

    /* start: speaker on, sample rate, block size, 8-bit auto-init output */
    dsp_write(0xD1);
    dsp_write(0x40);
    dsp_write(256 - 1000000 / RATE);
    dsp_write(0x48);
    dsp_write((DMA_BUF / 2 - 1) & 0xFF);
    dsp_write((DMA_BUF / 2 - 1) >> 8);
    dma_start();
    dsp_write(0x1C);
    write_pos = 0;
    sb_ok = 1;
}

static void sb_shutdown(void)
{
    if (!sb_ok) return;
    dsp_write(0xD0);                                    /* pause */
    dsp_write(0xDA);                                    /* leave auto-init */
    dsp_write(0xD3);                                    /* speaker off */
    outportb(0x0A, 4 | sb_dma);
    dsp_reset();
    outportb(pic_port, (inportb(pic_port) & ~pic_bit) | (pic_old & pic_bit));
    _go32_dpmi_set_protected_mode_interrupt_vector(irq_vector, &irq_old);
    _go32_dpmi_free_iret_wrapper(&irq_new);
    __dpmi_free_dos_memory(dma_sel);
    sb_ok = 0;
}

/* Mixes 'n' samples into the ring buffer at write_pos. */
static void mix(int n)
{
    for (int i = 0; i < n; i++) {
        int acc = 0;
        for (int v = 0; v < VOICES; v++) {
            Voice *vo = &voices[v];
            if (!vo->active) continue;
            Sound *s = &sounds[vo->sound];
            acc += (s->data[vo->pos >> 8] - 128) * vo->volume;
            vo->pos += s->step;
            if ((long)(vo->pos >> 8) >= s->len) {
                if (vo->loop) vo->pos -= (unsigned long)s->len << 8;
                else vo->active = 0;
            }
        }
        acc = 128 + (acc >> 6);
        dma_buf[write_pos] = (unsigned char)(acc < 0 ? 0 : acc > 255 ? 255 : acc);
        write_pos = (write_pos + 1) & (DMA_BUF - 1);
    }
}

static void sb_update(void)
{
    if (!sb_ok) return;
    int play = dma_play_pos();
    int ahead = (write_pos - play) & (DMA_BUF - 1);
    if (ahead > AHEAD + 256) {                          /* fell behind (a long frame): restart just ahead */
        write_pos = (play + 32) & (DMA_BUF - 1);
        ahead = 32;
    }
    if (ahead < AHEAD) mix(AHEAD - ahead);
}

/* ---------------------------------------------------------------- WAV files */

static unsigned long rd32(const unsigned char *p) { return p[0] | p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24; }
static unsigned rd16(const unsigned char *p) { return p[0] | p[1] << 8; }

int gfc_snd_load(const char *path)
{
    int id;
    for (id = 0; id < MAX_SOUNDS && sounds[id].data; id++) ;
    if (id == MAX_SOUNDS) return GFC_ERR_FULL;

    long size = gfc_file_size(path);
    if (size < 44) return size < 0 ? GFC_ERR_FILE : GFC_ERR_FORMAT;
    unsigned char *f = malloc(size);
    if (!f) return GFC_ERR_MEMORY;
    gfc_load(path, f, size);
    if (memcmp(f, "RIFF", 4) || memcmp(f + 8, "WAVE", 4)) { free(f); return GFC_ERR_FORMAT; }

    unsigned rate = 0, channels = 0, bits = 0;
    const unsigned char *data = NULL;
    long data_len = 0;
    for (long p = 12; p + 8 <= size; ) {
        unsigned long len = rd32(f + p + 4);
        if (!memcmp(f + p, "fmt ", 4) && len >= 16) {
            if (rd16(f + p + 8) != 1) break;             /* PCM only */
            channels = rd16(f + p + 10);
            rate = rd32(f + p + 12);
            bits = rd16(f + p + 22);
        } else if (!memcmp(f + p, "data", 4)) {
            data = f + p + 8;
            data_len = (long)len;
            if (data + data_len > f + size) data_len = f + size - data;
        }
        p += 8 + len + (len & 1);
    }
    if (!data || channels != 1 || (bits != 8 && bits != 16) || rate == 0) { free(f); return GFC_ERR_FORMAT; }

    long n = bits == 8 ? data_len : data_len / 2;
    unsigned char *pcm = malloc(n > 0 ? n : 1);
    if (!pcm) { free(f); return GFC_ERR_MEMORY; }
    for (long i = 0; i < n; i++)                        /* 16-bit signed -> 8-bit unsigned */
        pcm[i] = bits == 8 ? data[i] : (unsigned char)(data[i * 2 + 1] ^ 0x80);
    free(f);

    sounds[id].data = pcm;
    sounds[id].len = n;
    sounds[id].step = ((unsigned long)rate << 8) / RATE;
    return n > 0 ? id : (gfc_snd_free(id), GFC_ERR_FORMAT);
}

void gfc_snd_free(int sound)
{
    if (sound < 0 || sound >= MAX_SOUNDS || !sounds[sound].data) return;
    for (int v = 0; v < VOICES; v++)
        if (voices[v].active && voices[v].sound == sound) voices[v].active = 0;
    free(sounds[sound].data);
    sounds[sound].data = NULL;
}

int gfc_snd_play_ex(int sound, int volume, int loop)
{
    if (sound < 0 || sound >= MAX_SOUNDS || !sounds[sound].data) return GFC_ERR_FORMAT;
    if (!sb_ok) return 0;                               /* no card: succeed silently */
    int v;
    for (v = 0; v < VOICES && voices[v].active; v++) ;
    if (v == VOICES) { v = next_voice; next_voice = (next_voice + 1) % VOICES; }   /* all busy: reuse one */
    voices[v].active = 0;
    voices[v].sound = sound;
    voices[v].pos = 0;
    voices[v].volume = volume < 0 ? 0 : volume > 64 ? 64 : volume;
    voices[v].loop = loop;
    voices[v].active = 1;
    return v;
}

int  gfc_snd_play(int sound) { return gfc_snd_play_ex(sound, 64, 0); }
void gfc_snd_stop(int voice) { if (voice >= 0 && voice < VOICES) voices[voice].active = 0; }
void gfc_snd_stop_all(void)  { for (int v = 0; v < VOICES; v++) voices[v].active = 0; }

/* ======================================================================= OPL */

static int opl_ok, music_volume = 64;

static void opl_w(int reg, int val)
{
    outportb(0x388, reg);
    for (int i = 0; i < 6; i++) inportb(0x388);
    outportb(0x389, val);
    for (int i = 0; i < 35; i++) inportb(0x388);
}

static void opl_init(void)
{
    opl_w(0x04, 0x60);
    opl_w(0x04, 0x80);
    int a = inportb(0x388);
    opl_w(0x02, 0xFF);
    opl_w(0x04, 0x21);
    for (int i = 0; i < 400; i++) inportb(0x388);
    int b = inportb(0x388);
    opl_w(0x04, 0x60);
    opl_w(0x04, 0x80);
    opl_ok = (a & 0xE0) == 0x00 && (b & 0xE0) == 0xC0;
    if (!opl_ok) return;
    for (int r = 0x20; r <= 0xF5; r++) opl_w(r, 0);
    opl_w(0x01, 0x20);                                  /* allow waveform select */
}

/* modulator 20 40 60 80 E0, carrier 20 40 60 80 E0, feedback/connection C0 */
static const unsigned char INSTRUMENTS[][11] = {
    { 0x01, 0x10, 0xF0, 0x77, 0x00,  0x01, 0x00, 0xF0, 0x77, 0x00,  0x07 },   /* 0 organ */
    { 0x01, 0x16, 0xF4, 0xF5, 0x00,  0x01, 0x00, 0xF4, 0xF5, 0x00,  0x0C },   /* 1 bass */
    { 0x22, 0x1A, 0xF1, 0x52, 0x01,  0x21, 0x00, 0xF3, 0x53, 0x00,  0x0E },   /* 2 lead */
    { 0x07, 0x24, 0xF6, 0x45, 0x00,  0x01, 0x00, 0xF4, 0x35, 0x00,  0x04 },   /* 3 bell */
};
#define INSTRUMENT_COUNT ((int)(sizeof INSTRUMENTS / sizeof INSTRUMENTS[0]))

static const unsigned char OP_OFFSET[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static const unsigned short FNUM[12] = { 0x157, 0x16B, 0x181, 0x198, 0x1B0, 0x1CA,
                                         0x1E5, 0x202, 0x220, 0x241, 0x263, 0x287 };
static int channel_instrument[9] = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };

static void set_instrument(int ch, int ins)
{
    if (ins < 0 || ins >= INSTRUMENT_COUNT) ins = 0;
    const unsigned char *d = INSTRUMENTS[ins];
    int m = OP_OFFSET[ch], c = m + 3;
    int tl = d[6] & 0x3F;                               /* carrier level, scaled by the music volume */
    tl = tl + (63 - tl) * (64 - music_volume) / 64;
    opl_w(0x20 + m, d[0]); opl_w(0x40 + m, d[1]); opl_w(0x60 + m, d[2]); opl_w(0x80 + m, d[3]); opl_w(0xE0 + m, d[4]);
    opl_w(0x20 + c, d[5]); opl_w(0x40 + c, (d[6] & 0xC0) | tl); opl_w(0x60 + c, d[7]); opl_w(0x80 + c, d[8]);
    opl_w(0xE0 + c, d[9]);
    opl_w(0xC0 + ch, d[10]);
    channel_instrument[ch] = ins;
}

void gfc_fm_note(int channel, int note, int instrument, int on)
{
    if (!opl_ok || channel < 0 || channel > 8) return;
    opl_w(0xB0 + channel, 0);                           /* key off first, so a new note restarts */
    if (!on) return;
    if (channel_instrument[channel] != instrument) set_instrument(channel, instrument);
    int block = note / 12 - 1, fnum = FNUM[note % 12];
    if (block < 0) block = 0;
    if (block > 7) block = 7;
    opl_w(0xA0 + channel, fnum & 0xFF);
    opl_w(0xB0 + channel, 0x20 | block << 2 | (fnum >> 8));
}

static void fm_all_off(void)
{
    if (!opl_ok) return;
    for (int ch = 0; ch < 9; ch++) opl_w(0xB0 + ch, 0);
}

/* ------------------------------------------------------------------ GFM songs */

static unsigned char *song;
static int song_channels, song_steps, song_step_ms, song_step, song_loop, song_playing;
static const unsigned char *song_instruments, *song_data;
static unsigned long song_next_ms;

int gfc_music_play(const char *path, int loop)
{
    gfc_music_stop();
    long size = gfc_file_size(path);
    if (size < 10) return size < 0 ? GFC_ERR_FILE : GFC_ERR_FORMAT;
    unsigned char *f = malloc(size);
    if (!f) return GFC_ERR_MEMORY;
    gfc_load(path, f, size);
    int ch = f[4], step_ms = rd16(f + 5), steps = rd16(f + 7);
    if (memcmp(f, "GFM1", 4) || ch < 1 || ch > 9 || step_ms < 1 || 9 + ch + (long)steps * ch > size) {
        free(f);
        return GFC_ERR_FORMAT;
    }
    free(song);
    song = f;
    song_channels = ch;
    song_step_ms = step_ms;
    song_steps = steps;
    song_instruments = f + 9;
    song_data = f + 9 + ch;
    song_step = 0;
    song_loop = loop;
    song_next_ms = gfc_ms();
    song_playing = 1;
    return GFC_OK;
}

void gfc_music_stop(void)
{
    song_playing = 0;
    fm_all_off();
}

void gfc_music_volume(int volume)
{
    music_volume = volume < 0 ? 0 : volume > 64 ? 64 : volume;
    for (int ch = 0; ch < 9; ch++) channel_instrument[ch] = -1;   /* reload with the new level */
}

static void music_update(void)
{
    if (!song_playing || !opl_ok) return;
    unsigned long now = gfc_ms();
    if ((long)(now - song_next_ms) > 2000) song_next_ms = now;   /* long stall: don't race to catch up
                                                                   (signed: the next step is usually still ahead) */
    while (song_playing && (long)(now - song_next_ms) >= 0) {
        const unsigned char *row = song_data + (long)song_step * song_channels;
        for (int ch = 0; ch < song_channels; ch++) {
            if (row[ch] == 128) gfc_fm_note(ch, 0, 0, 0);
            else if (row[ch]) gfc_fm_note(ch, row[ch], song_instruments[ch], 1);
        }
        song_next_ms += song_step_ms;
        if (++song_step >= song_steps) {
            if (song_loop) song_step = 0;
            else gfc_music_stop();
        }
    }
}

/* ================================================================= module */

void gfc_audio_init(void)
{
    opl_init();
    sb_init();
}

void gfc_audio_shutdown(void)
{
    gfc_music_stop();
    gfc_snd_stop_all();
    sb_shutdown();
}

void gfc_audio_update(void)
{
    sb_update();
    music_update();
}

int gfc_audio_has(int device)
{
    if (device == GFC_DEV_SB) return sb_ok;
    if (device == GFC_DEV_OPL) return opl_ok;
    return 0;
}
