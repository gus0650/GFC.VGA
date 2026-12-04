/* GFC.VGA - DOS VGA game library (DJGPP, Mode 13h)
 * API reference: docs/API.md */
#ifndef GFC_VGA_H
#define GFC_VGA_H

#define GFC_W 320
#define GFC_H 200

#define GFC_OK          0
#define GFC_ERR_FILE   -1
#define GFC_ERR_FORMAT -2
#define GFC_ERR_MEMORY -3
#define GFC_ERR_FULL   -4
#define GFC_ERR_NODEV  -5

/* ---------- fixed point (16.16) ----------
 * GFC.VGA uses no floating point, so it runs on 386 and 486SX machines without an FPU. */
typedef long GfcFixed;

#define GFC_FX_ONE        65536L
#define GFC_FX(v)         ((GfcFixed)((v) * 65536.0))   /* constants only: folded by the compiler */
#define GFC_FX_FROM_INT(i) ((GfcFixed)(i) * 65536L)
#define GFC_FX_TO_INT(f)  ((int)((f) >> 16))           /* rounds down */

static inline GfcFixed gfc_fx_mul(GfcFixed a, GfcFixed b) { return (GfcFixed)(((long long)a * b) >> 16); }
static inline GfcFixed gfc_fx_div(GfcFixed a, GfcFixed b) { return (GfcFixed)(((long long)a * 65536) / b); }

#define GFC_DEV_SB  1
#define GFC_DEV_OPL 2
#define GFC_DEV_JOY 3

/* ---------- system ---------- */
int  gfc_init(void);
void gfc_shutdown(void);
void gfc_error(const char *fmt, ...);
int  gfc_has(int device);

/* ---------- video ---------- */
unsigned char *gfc_screen(void);
void gfc_clear(unsigned char colour);
void gfc_vsync(void);
void gfc_present(void);
void gfc_pixel(int x, int y, unsigned char colour);
void gfc_rect(int x, int y, int w, int h, unsigned char colour);

/* ---------- palette ---------- */
void gfc_pal_set(const unsigned char pal[768]);
void gfc_pal_get(unsigned char pal[768]);
void gfc_pal_set_colour(int index, int r, int g, int b);
void gfc_pal_fade(const unsigned char target[768], int frames);

/* ---------- images ---------- */
typedef struct {
    int width, height;
    unsigned char *pixels;
    unsigned char palette[768];
} GfcImage;

GfcImage *gfc_pcx_load(const char *path);
void gfc_image_free(GfcImage *img);
void gfc_blit(const GfcImage *img, int x, int y);
void gfc_blit_masked(const GfcImage *img, int x, int y);
void gfc_blit_part(const GfcImage *img, int sx, int sy, int w, int h,
                   int x, int y, int masked);

/* ---------- layer ---------- */
typedef struct GfcLayer {
    int x, y;
    int width, height;
    int z;
    int visible;
    void (*draw)(struct GfcLayer *);
    void (*tick)(struct GfcLayer *, int ms);
} GfcLayer;

void gfc_layer_move(GfcLayer *l, int dx, int dy);
int  gfc_layer_in_bounds(const GfcLayer *l);

/* ---------- sprites ---------- */
typedef struct {
    GfcLayer layer;
    const GfcImage *sheet;
    int frame;
    const unsigned char *anim;
    int anim_len, anim_pos, anim_ms, anim_timer, anim_loop;
} GfcSprite;

void gfc_sprite_init(GfcSprite *s, int x, int y, int w, int h, const GfcImage *sheet);
void gfc_sprite_next_frame(GfcSprite *s);
void gfc_sprite_to_frame(GfcSprite *s, int frame);
void gfc_sprite_play_anim(GfcSprite *s, const unsigned char *frames, int count,
                          int ms_per_frame, int loop);
void gfc_sprite_stop_anim(GfcSprite *s);
int  gfc_sprite_anim_playing(const GfcSprite *s);
void gfc_sprite_tick(GfcSprite *s, int ms);
void gfc_sprite_draw(GfcSprite *s);

/* ---------- tilemaps ---------- */
typedef struct {
    GfcLayer layer;
    int cols, rows;
    int tw, th;
    unsigned char *cells;
    const GfcImage *sheet;
    int masked;                      /* 1: colour 0 in tiles is transparent */
    int wrap_x, wrap_y;              /* 1: the map repeats endlessly in that direction */
    unsigned char *tile_kind;        /* private: per sheet tile 0 empty, 1 solid, 2 mixed */
} GfcTiledLayer;

int           gfc_tiled_init(GfcTiledLayer *m, int x, int y, int cols, int rows,
                             const GfcImage *sheet, int tw, int th);
void          gfc_tiled_free(GfcTiledLayer *m);
void          gfc_tiled_set_cell(GfcTiledLayer *m, int cx, int cy, unsigned char tile);
unsigned char gfc_tiled_get_cell(const GfcTiledLayer *m, int cx, int cy);
void          gfc_tiled_draw(GfcTiledLayer *m);
int           gfc_tiled_load(GfcTiledLayer *m, const char *filename);

/* ---------- collision ---------- */
int gfc_collide(const GfcLayer *a, const GfcLayer *b);
int gfc_tile_solid(const GfcTiledLayer *m, int px, int py, int solid);
int gfc_box_solid(const GfcTiledLayer *m, int x, int y, int w, int h, int solid);

/* ---------- bodies: boxes that move through a tilemap ---------- */
typedef struct {
    GfcFixed x, y;          /* top left, in map pixels */
    GfcFixed vx, vy;        /* pixels per second */
    int w, h;               /* box size in pixels */
    int mass;               /* for gfc_body_bounce; 0 = immovable (pushes, is not pushed) */
} GfcBody;

#define GFC_HIT_LEFT   1
#define GFC_HIT_RIGHT  2
#define GFC_HIT_TOP    4
#define GFC_HIT_BOTTOM 8

int gfc_body_move(GfcBody *b, const GfcTiledLayer *map, int solid, GfcFixed dt);
int gfc_body_on_ground(const GfcBody *b, const GfcTiledLayer *map, int solid);
int gfc_body_bounce(GfcBody *a, GfcBody *b, const GfcTiledLayer *map, int solid);

/* ---------- layer manager ---------- */
#define GFC_MAX_LAYERS 64

typedef struct {
    GfcLayer *layers[GFC_MAX_LAYERS];
    int count;
} GfcLayerManager;

void gfc_layers_init(GfcLayerManager *lm);
int  gfc_layers_add(GfcLayerManager *lm, GfcLayer *l);
void gfc_layers_remove(GfcLayerManager *lm, GfcLayer *l);
void gfc_layers_tick(GfcLayerManager *lm, int ms);
void gfc_layers_draw(GfcLayerManager *lm);

/* ---------- particles ---------- */
struct GfcParticle;

typedef struct {
    const GfcTiledLayer *map;
    int solid, max, next;
    struct GfcParticle *slots;
} GfcParticles;

int  gfc_particles_init(GfcParticles *p, const GfcTiledLayer *map, int solid, int max);
void gfc_particles_free(GfcParticles *p);
void gfc_particles_emit(GfcParticles *p, GfcFixed x, GfcFixed y, GfcFixed vx, GfcFixed vy,
                        GfcFixed spread, int count, GfcFixed life, GfcFixed gravity,
                        unsigned char hot, unsigned char cold);
void gfc_particles_update(GfcParticles *p, GfcFixed seconds);
void gfc_particles_draw(GfcParticles *p);
void gfc_particles_clear(GfcParticles *p);
int  gfc_particles_alive(const GfcParticles *p);

/* ---------- input ---------- */
enum {
    KEY_ESC = 0x01, KEY_1 = 0x02, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,
    KEY_TAB = 0x0F, KEY_ENTER = 0x1C, KEY_LCTRL = 0x1D, KEY_LSHIFT = 0x2A, KEY_LALT = 0x38, KEY_SPACE = 0x39,
    KEY_Q = 0x10, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,
    KEY_A = 0x1E, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K, KEY_L,
    KEY_Z = 0x2C, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M,
    KEY_F1 = 0x3B, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10,
    KEY_UP = 0x48, KEY_LEFT = 0x4B, KEY_RIGHT = 0x4D, KEY_DOWN = 0x50
};

enum { BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_1, BTN_2, BTN_3, BTN_4, BTN_COUNT };
/* gameport buttons: 1, 2 = joystick 1 buttons, 3, 4 = joystick 2 buttons (4-button pads) */
#define BTN_A BTN_1
#define BTN_B BTN_2
#define BTN_X BTN_3
#define BTN_Y BTN_4

void gfc_input_update(void);
int  gfc_key_down(int key);
int  gfc_key_pressed(int key);
int  gfc_key_released(int key);
int  gfc_button_down(int button);
int  gfc_button_pressed(int button);
int  gfc_button_released(int button);
int  gfc_joy_present(void);
void gfc_joy_raw(int *x, int *y, int *cx, int *cy, int *port);   /* diagnostics: axis counts, centre, port 201h */
int  gfc_key_last(void);                                           /* diagnostics: last key-down scancode */
void gfc_joy_calibrate(void);

/* ---------- sound (Sound Blaster) ----------
 * 8-bit mono, 11025 Hz, 8 voices mixed in software. Without a card every call succeeds silently. */
int  gfc_snd_load(const char *path);            /* WAV, mono, 8 or 16 bit, any rate; returns a sound id */
void gfc_snd_free(int sound);
int  gfc_snd_play(int sound);                   /* returns a voice number */
int  gfc_snd_play_ex(int sound, int volume, int loop);   /* volume 0-64 */
void gfc_snd_stop(int voice);
void gfc_snd_stop_all(void);

/* ---------- music (OPL FM) ---------- */
void gfc_fm_note(int channel, int note, int instrument, int on);   /* channel 0-8, MIDI note, instrument 0-3 */
int  gfc_music_play(const char *path, int loop);                    /* GFM song file */
void gfc_music_stop(void);
void gfc_music_volume(int volume);                                  /* 0-64 */

/* ---------- text ---------- */
void gfc_print(int x, int y, unsigned char colour, const char *text);
void gfc_printf(int x, int y, unsigned char colour, const char *fmt, ...);
int  gfc_text_width(const char *text);

/* ---------- timer ---------- */
unsigned long gfc_ticks(void);
unsigned long gfc_ms(void);
void          gfc_wait_tick(void);

/* ---------- files ---------- */
long gfc_load(const char *path, void *buffer, long max_size);
long gfc_file_size(const char *path);
int  gfc_save(const char *path, const void *data, long size);

#endif
