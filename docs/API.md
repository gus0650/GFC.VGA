# GFC.VGA API reference

Version 0.1 (proposal). Everything is declared in `gfc.h`.

## Conventions

- All functions start with `gfc_`, all types with `Gfc`, all constants with `GFC_`, `KEY_` or `BTN_`.
- Coordinates and sizes are in screen pixels (`int`). The screen is `GFC_W` × `GFC_H` = 320 × 200.
- Colours are palette indices 0–255. Palette entries are 6-bit VGA values (0–63) as R, G, B.
- Functions that can fail return `0` on success and a negative `GFC_ERR_*` code on failure. Functions that return a pointer return `NULL` on failure.
- `*_init()` functions fill a struct the game owns. Functions that allocate memory (`gfc_pcx_load`, `gfc_tiled_init`, `gfc_particles_init`, `gfc_snd_load`) have a matching `*_free()`.
- Colour index 0 is transparent in masked drawing.
- The library is single-threaded. Interrupt handlers (keyboard, timer, Sound Blaster) are installed by `gfc_init()` and removed by `gfc_shutdown()`.

| GFC.XNA | GFC.VGA |
| --- | --- |
| `Layer` | `GfcLayer` |
| `Sprite` | `GfcSprite` |
| `TiledLayer` | `GfcTiledLayer` |
| `LayerManager` | `GfcLayerManager` |
| `ParticleSystem` | `GfcParticles` |
| `CollisionTool` | `gfc_collide()`, `gfc_tile_solid()` |
| `Input` | `gfc_input_update()`, `gfc_key_*()`, `gfc_button_*()` |
| `float` | `GfcFixed` (16.16 fixed point) |

## Fixed point

GFC.VGA uses no floating point, so it runs on machines without an FPU (386, 486SX, the MiSTer ao486 core). Fractional values are 16.16 fixed point:

```c
typedef long GfcFixed;                     /* 16 bits whole number, 16 bits fraction */

#define GFC_FX_ONE           65536L        /* 1.0 */
#define GFC_FX(v)            ...           /* constant to fixed: GFC_FX(0.5), GFC_FX(-120) */
#define GFC_FX_FROM_INT(i)   ...           /* int variable to fixed */
#define GFC_FX_TO_INT(f)     ...           /* fixed to int, rounds down */

GfcFixed gfc_fx_mul(GfcFixed a, GfcFixed b);
GfcFixed gfc_fx_div(GfcFixed a, GfcFixed b);
```

- Add and subtract fixed values with `+` and `-`; multiply or divide by an `int` with `*` and `/`.
- Use `GFC_FX()` only with constants. The compiler turns those into integers; with a variable it would need the FPU.
- Games should avoid `float` and `double` too, or link DJGPP's FPU emulator (`-lemu`), which is slow.

## Constants and error codes

```c
#define GFC_W 320
#define GFC_H 200

#define GFC_OK          0
#define GFC_ERR_FILE   -1   /* file not found or not readable */
#define GFC_ERR_FORMAT -2   /* file has the wrong format */
#define GFC_ERR_MEMORY -3   /* out of memory */
#define GFC_ERR_FULL   -4   /* no free slot (layers, sounds) */
#define GFC_ERR_NODEV  -5   /* device not present (Sound Blaster, gameport) */
```

---

## System

```c
int  gfc_init(void);
void gfc_shutdown(void);
void gfc_error(const char *fmt, ...);
int  gfc_has(int device);          /* GFC_DEV_SB, GFC_DEV_OPL, GFC_DEV_JOY */
```

- `gfc_init()` switches to Mode 13h, loads the 8×8 font, installs the keyboard and timer handlers, and detects the Sound Blaster (from `BLASTER`), the OPL chip and the gameport. Missing sound or controller hardware is not an error; check with `gfc_has()`. Returns `GFC_OK` or a negative code if graphics or memory setup fails.
- `gfc_shutdown()` stops sound, removes all handlers and returns to text mode. Safe to call more than once.
- `gfc_error()` calls `gfc_shutdown()`, prints the message in text mode and exits with code 1.

## Video

```c
unsigned char *gfc_screen(void);     /* back buffer, GFC_W * GFC_H bytes */
void gfc_clear(unsigned char colour);
void gfc_vsync(void);
void gfc_present(void);              /* wait for vsync, copy back buffer to VGA memory */
void gfc_pixel(int x, int y, unsigned char colour);
void gfc_rect(int x, int y, int w, int h, unsigned char colour);   /* filled, clipped */
```

All drawing goes to the back buffer. Nothing appears until `gfc_present()`. Double buffering stays with the game: it decides when to clear, draw and present.

## Palette

```c
void gfc_pal_set(const unsigned char pal[768]);
void gfc_pal_get(unsigned char pal[768]);
void gfc_pal_set_colour(int index, int r, int g, int b);
void gfc_pal_fade(const unsigned char target[768], int frames);   /* blocks for 'frames' vsyncs */
```

## Images (PCX)

```c
typedef struct {
    int width, height;
    unsigned char *pixels;           /* width * height bytes */
    unsigned char palette[768];      /* 6-bit VGA values */
} GfcImage;

GfcImage *gfc_pcx_load(const char *path);
void      gfc_image_free(GfcImage *img);
void      gfc_blit(const GfcImage *img, int x, int y);                 /* opaque, clipped */
void      gfc_blit_masked(const GfcImage *img, int x, int y);          /* colour 0 transparent */
void      gfc_blit_part(const GfcImage *img, int sx, int sy, int w, int h,
                        int x, int y, int masked);                     /* part of a sheet */
```

`gfc_pcx_load()` reads 8-bit, 1-plane, RLE PCX files with a 256-colour palette at the end (marker `0x0C`). The palette is converted from 8-bit to 6-bit. Returns `NULL` if the file is missing or not in that format.

## Layer

The base of sprites and tilemaps, like `Layer` in GFC.XNA.

```c
typedef struct GfcLayer {
    int x, y;
    int width, height;
    int z;                           /* lower z is drawn first */
    int visible;
    void (*draw)(struct GfcLayer *);  /* set by gfc_sprite_init / gfc_tiled_init */
    void (*tick)(struct GfcLayer *, int ms);
} GfcLayer;

void gfc_layer_move(GfcLayer *l, int dx, int dy);
int  gfc_layer_in_bounds(const GfcLayer *l);   /* 1 if fully on screen */
```

## Sprites

```c
typedef struct {
    GfcLayer layer;                  /* first member: a GfcSprite* can be used as a GfcLayer* */
    const GfcImage *sheet;           /* frames of width x height, left to right, then down */
    int frame;
    /* animation state (read-only for the game) */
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
void gfc_sprite_tick(GfcSprite *s, int ms);    /* advances the animation */
void gfc_sprite_draw(GfcSprite *s);            /* masked and clipped */
```

## Tilemaps

```c
typedef struct {
    GfcLayer layer;
    int cols, rows;
    int tw, th;                      /* tile size in pixels */
    unsigned char *cells;            /* cols * rows bytes, row by row */
    const GfcImage *sheet;           /* tiles left to right, then down */
    int masked;                      /* 1: colour 0 in tiles is transparent */
    int wrap_x, wrap_y;              /* 1: the map repeats endlessly in that direction */
} GfcTiledLayer;

int           gfc_tiled_init(GfcTiledLayer *m, int x, int y, int cols, int rows,
                             const GfcImage *sheet, int tw, int th);   /* allocates cells */
void          gfc_tiled_free(GfcTiledLayer *m);
void          gfc_tiled_set_cell(GfcTiledLayer *m, int cx, int cy, unsigned char tile);
unsigned char gfc_tiled_get_cell(const GfcTiledLayer *m, int cx, int cy);
void          gfc_tiled_draw(GfcTiledLayer *m);                       /* clipped to the screen */
```

Cells outside the map read as `0` and writes outside the map are ignored.

`gfc_tiled_draw()` draws only the tiles that touch the screen. On a masked layer it sorts the sheet's tiles once into empty, solid and mixed: empty tiles are skipped, solid ones copied whole, and only mixed ones checked pixel by pixel. It also means a map can be much wider or taller than 320 × 200. To scroll, move `layer.x` / `layer.y` (negative values move the map left / up).

### Parallax

Use one tilemap per depth and move each by a fraction of the camera position. Set `masked = 1` on every layer in front of another, so colour 0 lets the layers behind show through, and `wrap_x = 1` on background layers that should repeat endlessly:

```c
far.masked = near.masked = level.masked = 1;
far.wrap_x = near.wrap_x = 1;
...
level.layer.x = -cam;           /* full speed */
near.layer.x  = -cam / 2;       /* half speed */
far.layer.x   = -cam / 4;       /* quarter speed */
```

Mode 13h has no hardware scrolling, so every layer is redrawn each frame. Two or three full-screen layers should keep 70 fps on a 486 and may drop frames on a slow 386 (not measured on real hardware yet).

## Level files

```c
int gfc_tiled_load(GfcTiledLayer *m, const char *filename);
```

Reads exactly `cols * rows` bytes into `m->cells`, the same as `TiledLayer.Load()` in GFC.XNA.
The file has no header: one byte per cell, row by row, width and height come from `gfc_tiled_init()`.
Returns `GFC_ERR_FILE` if the file is missing and `GFC_ERR_FORMAT` if it is shorter than `cols * rows`.

## Collision

```c
int gfc_collide(const GfcLayer *a, const GfcLayer *b);                  /* bounding boxes overlap */
int gfc_tile_solid(const GfcTiledLayer *m, int px, int py, int solid);  /* tile at pixel > solid */
int gfc_box_solid(const GfcTiledLayer *m, int x, int y, int w, int h, int solid);  /* any tile under the box, map pixels */
```

`gfc_tile_solid()` uses the same rule as GFC.XNA: tiles with a number above `solid` are walls. Pixels outside the map count as solid.

## Bodies

A body is a box that moves through a tilemap: hero, enemies, items. The library does the moving and the collisions; gravity, jumping and controls stay in the game.

```c
typedef struct {
    GfcFixed x, y;          /* top left, in map pixels */
    GfcFixed vx, vy;        /* pixels per second */
    int w, h;               /* box size in pixels */
    int mass;               /* for gfc_body_bounce; 0 = immovable */
} GfcBody;

int gfc_body_move(GfcBody *b, const GfcTiledLayer *map, int solid, GfcFixed dt);  /* GFC_HIT_... flags */
int gfc_body_on_ground(const GfcBody *b, const GfcTiledLayer *map, int solid);
int gfc_body_bounce(GfcBody *a, GfcBody *b, const GfcTiledLayer *map, int solid);
```

- `gfc_body_move()` moves by velocity × dt, first along x, then along y, in steps of at most 8 pixels so fast bodies cannot pass through a tile. At a wall it stops flush and reports the side: `GFC_HIT_LEFT`, `GFC_HIT_RIGHT`, `GFC_HIT_TOP`, `GFC_HIT_BOTTOM`. The velocity is left alone; the game decides: stop (`vy = 0` on landing), bounce (`vx = -vx`) or anything else.
- `gfc_body_on_ground()`: solid tile right below the box.
- `gfc_body_bounce()`: if the boxes overlap, pushes them apart along the axis with the smaller overlap and bounces them on that axis like billiard balls (elastic, by mass). Equal masses swap their speed; a body with mass 0 pushes the other one and keeps going. The map keeps pushed bodies out of walls (may be NULL). Returns 1 if they touched. Boxes, not circles: simple and fast, good enough for small objects.

A platform hero:

```c
hero.vx = dir * SPEED;
hero.vy += gfc_fx_mul(GRAVITY, dt);
int hit = gfc_body_move(&hero, &level, SOLID, dt);
if (hit & (GFC_HIT_TOP | GFC_HIT_BOTTOM)) hero.vy = 0;
if (jump_pressed && gfc_body_on_ground(&hero, &level, SOLID)) hero.vy = -JUMP;
```

## Layer manager

```c
#define GFC_MAX_LAYERS 64

typedef struct {
    GfcLayer *layers[GFC_MAX_LAYERS];
    int count;
} GfcLayerManager;

void gfc_layers_init(GfcLayerManager *lm);
int  gfc_layers_add(GfcLayerManager *lm, GfcLayer *l);     /* GFC_ERR_FULL when full */
void gfc_layers_remove(GfcLayerManager *lm, GfcLayer *l);
void gfc_layers_tick(GfcLayerManager *lm, int ms);         /* calls each layer's tick */
void gfc_layers_draw(GfcLayerManager *lm);                 /* visible layers, sorted by z */
```

## Particle system

Pixel particles with velocity, gravity and drag that bounce off solid tiles and fade from a hot to a cold colour, like `ParticleSystem` in GFC.XNA.

```c
typedef struct {
    const GfcTiledLayer *map;
    int solid, max, next;
    struct GfcParticle *slots;      /* private: max particles */
} GfcParticles;

int  gfc_particles_init(GfcParticles *p, const GfcTiledLayer *map, int solid, int max);
void gfc_particles_free(GfcParticles *p);
void gfc_particles_emit(GfcParticles *p, GfcFixed x, GfcFixed y, GfcFixed vx, GfcFixed vy,
                        GfcFixed spread, int count, GfcFixed life, GfcFixed gravity,
                        unsigned char hot, unsigned char cold);
void gfc_particles_update(GfcParticles *p, GfcFixed seconds);
void gfc_particles_draw(GfcParticles *p);
void gfc_particles_clear(GfcParticles *p);
```

- With a `map`, particle positions are **map coordinates** (0, 0 = the map's top left corner): they bounce off the map's solid tiles and scroll with it, because drawing adds the map's current `layer.x` / `layer.y`.
- `map` may be `NULL` for particles that do not collide; their positions are then screen coordinates.
- All values except `count`, `hot` and `cold` are 16.16 fixed point, for example `gfc_particles_emit(&p, x, y, 0, GFC_FX(-150), GFC_FX(0.35), 2, GFC_FX(1.1), GFC_FX(260), 240, 255)`.
- `emit` starts `count` particles at `x, y`, moving with `vx, vy` (pixels per second) turned by a random angle of up to ±`spread` radians, at 50–100 % of that speed. Each lives about `life` seconds (60–100 %).
- `update` advances all particles by `seconds`, for example `GFC_FX(1.0 / 70)` per frame.
- When all slots are used, the oldest particle is reused.
- Colour fade: a particle walks the palette from index `hot` to index `cold` over its life, so the game keeps a colour ramp between those two indices in its palette (for example 240–255).

## Input

Keyboard through the library's own int 9 handler; game controller through the PC gameport (port 201h), read once per `gfc_input_update()`.

```c
void gfc_input_update(void);              /* call once per frame, before reading input */

int  gfc_key_down(int key);               /* held now */
int  gfc_key_pressed(int key);            /* went down since the last update (WasPressedThisFrame) */
int  gfc_key_released(int key);

int  gfc_button_down(int button);         /* BTN_UP ... BTN_4 */
int  gfc_button_pressed(int button);
int  gfc_button_released(int button);

int  gfc_joy_present(void);
void gfc_joy_calibrate(void);             /* takes the current stick position as centre */

/* diagnostics */
void gfc_joy_raw(int *x, int *y, int *cx, int *cy, int *port);  /* stick timing, centre, port 201h */
int  gfc_key_last(void);                                          /* last key-down scancode */
```

Keys are PC scancodes: `KEY_ESC`, `KEY_TAB`, `KEY_ENTER`, `KEY_SPACE`, `KEY_UP`, `KEY_DOWN`, `KEY_LEFT`, `KEY_RIGHT`, `KEY_A` … `KEY_Z`, `KEY_0` … `KEY_9`, `KEY_F1` … `KEY_F10`, `KEY_LCTRL`, `KEY_LALT`, `KEY_LSHIFT`.

Buttons: `BTN_UP`, `BTN_DOWN`, `BTN_LEFT`, `BTN_RIGHT` (stick 1 read as a D-pad), `BTN_1`, `BTN_2` (stick 1 buttons), `BTN_3`, `BTN_4` (stick 2 buttons, used by 4-button pads). `BTN_A`, `BTN_B`, `BTN_X`, `BTN_Y` are aliases for `BTN_1` … `BTN_4`.

On the MiSTer ao486 core, set the joystick mode to **4 buttons**: the core's buttons 1–4 are then `BTN_1` … `BTN_4`. In 2-button mode only `BTN_1` and `BTN_2` exist; the Gravis mode is not supported. Leave the stick centred while the program starts, because `gfc_init()` calibrates the centre. Stick positions are timed with the PIT (1.193 MHz), so they do not depend on CPU speed.

## Text

```c
void gfc_print(int x, int y, unsigned char colour, const char *text);
void gfc_printf(int x, int y, unsigned char colour, const char *fmt, ...);
int  gfc_text_width(const char *text);    /* 8 pixels per character */
```

Uses the 8×8 font from the VGA BIOS, all 256 characters. Text is drawn with a transparent background and clipped.

## Timer

```c
unsigned long gfc_ticks(void);            /* 70 Hz ticks since gfc_init() */
unsigned long gfc_ms(void);               /* milliseconds since gfc_init() */
void          gfc_wait_tick(void);        /* sleeps until the next 70 Hz tick */
```

`gfc_init()` sets the PIT to 140 Hz and installs its own timer interrupt, which counts these ticks; `gfc_shutdown()` restores the normal 18.2 Hz. The handler also advances the BIOS tick count at the normal rate, so the DOS clock stays correct. (DJGPP's `uclock()` is not used: it miscounted on the MiSTer ao486.)

Games should move things by the time that passed, not by a fixed step per frame, so they keep their speed when the frame rate drops:

```c
unsigned long now = gfc_ms();
int ms = (int)(now - last); last = now;
if (ms > 50) ms = 50;                       /* cap after a stall */
GfcFixed dt = (GfcFixed)ms * 65536 / 1000;  /* seconds, 16.16 */
x += gfc_fx_mul(speed, dt);
```

## Sound (Sound Blaster)

```c
int  gfc_snd_load(const char *path);      /* WAV, mono, 8 or 16 bit, any rate; returns a sound id or an error */
void gfc_snd_free(int sound);
int  gfc_snd_play(int sound);             /* returns a voice number */
int  gfc_snd_play_ex(int sound, int volume, int loop);   /* volume 0-64 */
void gfc_snd_stop(int voice);
void gfc_snd_stop_all(void);
```

- Output is 8-bit mono at 11,025 Hz through auto-init DMA, with up to 8 voices mixed in software. WAV files at other rates are resampled while mixing.
- The mixer runs in `gfc_present()`, once per frame: it keeps the DMA buffer filled about 60 ms ahead of what the card plays. A game that stops calling `gfc_present()` for longer than that hears a gap, never garbage.
- When all 8 voices are busy, a new sound replaces the oldest one.
- The card is found from the `BLASTER` variable (`A`, `I`, `D`; defaults A220 I5 D1). On a Sound Blaster 16 the IRQ and DMA channel are read from the card itself, so a wrong `I` in `BLASTER` does no harm (DOSBox uses IRQ 7, the MiSTer ao486 IRQ 5).
- Without a Sound Blaster every call succeeds and plays nothing; `gfc_has(GFC_DEV_SB)` tells whether a card was found.

## Music (OPL FM)

```c
void gfc_fm_note(int channel, int note, int instrument, int on);   /* channel 0-8, MIDI note number */
int  gfc_music_play(const char *path, int loop);                    /* GFM song file */
void gfc_music_stop(void);
void gfc_music_volume(int volume);                                  /* 0-64 */
```

- Built-in instruments: 0 organ, 1 bass, 2 lead, 3 bell.
- The music player also runs in `gfc_present()` and is timed in milliseconds, so the tempo stays right when the frame rate drops.
- `gfc_has(GFC_DEV_OPL)` tells whether an OPL2/OPL3 chip answered at port 388h.

**GFM song format** (all numbers little endian):

| Offset | Size | Content |
| --- | --- | --- |
| 0 | 4 | `GFM1` |
| 4 | 1 | channels, 1–9 |
| 5 | 2 | milliseconds per step |
| 7 | 2 | number of steps |
| 9 | channels | instrument per channel (0–3) |
| 9 + channels | steps × channels | one byte per channel and step: 0 = keep, 1–127 = note on (MIDI number), 128 = note off |

`tools/make_world_assets.py` shows how to write one from Python.

## Files

```c
long gfc_load(const char *path, void *buffer, long max_size);   /* returns bytes read or an error */
long gfc_file_size(const char *path);
int  gfc_save(const char *path, const void *data, long size);
```

Paths are relative to the game's folder, for example `DATA/LEVEL.BIN`.

---

## Open points

- Music file format (own, IMF or RAD).
- Whether level files get an optional header with cols and rows.
- Whether `LayerPath` / `FollowPath` from GFC.XNA is needed.
- Naming: `gfc_tiled_*` as above, or closer to the C# names.
