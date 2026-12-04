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
void gfc_particles_emit(GfcParticles *p, float x, float y, float vx, float vy,
                        float spread, int count, float life, float gravity,
                        unsigned char hot, unsigned char cold);
void gfc_particles_update(GfcParticles *p, float seconds);
void gfc_particles_draw(GfcParticles *p);
void gfc_particles_clear(GfcParticles *p);
int  gfc_particles_alive(const GfcParticles *p);

/* ---------- input ---------- */
enum {
    KEY_ESC = 0x01, KEY_1 = 0x02, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,
    KEY_ENTER = 0x1C, KEY_LCTRL = 0x1D, KEY_LSHIFT = 0x2A, KEY_LALT = 0x38, KEY_SPACE = 0x39,
    KEY_Q = 0x10, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,
    KEY_A = 0x1E, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K, KEY_L,
    KEY_Z = 0x2C, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M,
    KEY_F1 = 0x3B, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10,
    KEY_UP = 0x48, KEY_LEFT = 0x4B, KEY_RIGHT = 0x4D, KEY_DOWN = 0x50
};

enum { BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_A, BTN_B, BTN_X, BTN_Y, BTN_COUNT };

void gfc_input_update(void);
int  gfc_key_down(int key);
int  gfc_key_pressed(int key);
int  gfc_key_released(int key);
int  gfc_button_down(int button);
int  gfc_button_pressed(int button);
int  gfc_button_released(int button);
int  gfc_joy_present(void);
void gfc_joy_calibrate(void);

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
