/* GFC.VGA demo: all examples in one program, switched with Tab.
 *
 * Scene 1, platformer: tilemap from a binary level file, animated sprite with
 *   jump physics, particle effects.
 * Scene 2, parallax: three tilemap layers scrolling at 1/4, 1/2 and full speed.
 * Scene 3, pad test: raw gameport values, buttons 1-4 and the last key scancode.
 *   The demo starts here, so the pad can be checked before anything else.
 *
 *   Arrows / pad      move (platformer) / scroll (parallax)
 *   Space / Up / 1    jump
 *   Ctrl / X / 2      sparks
 *   Tab / pad 3       next scene
 *   Esc               quit (not in the pad test, which only shows it)
 *
 * Pad buttons are gameport buttons 1-4 (MiSTer ao486: use the 4-button joystick mode).
 *
 * All maths is 16.16 fixed point, so it runs without an FPU (386, 486SX, ao486).
 * "DEMO.EXE -T" runs a scripted self-test through all three scenes and saves
 * SHOT1.RAW, SHOT2.RAW and SHOT3.RAW (palette + screen). */
#include <stdio.h>
#include "gfc.h"

#define DEMO_VERSION "v0.3"       /* raise with every change to the demo or the library */

#define TILE   16
#define MAP_Y  8               /* top 8 pixels hold the status line */
#define FRAME_DT GFC_FX(1.0 / 70)

enum { SCENE_PLATFORMER, SCENE_PARALLAX, SCENE_PADTEST, SCENE_COUNT, SCENE_QUIT = -1, SCENE_STAY = -2 };

static int selftest;

/* Frames per second, measured over the last second. Call once per frame. */
static int fps_update(void)
{
    static unsigned long start;
    static int frames, fps;
    unsigned long now = gfc_ms();
    frames++;
    if (now - start >= 1000) { fps = frames * 1000 / (int)(now - start); frames = 0; start = now; }
    return fps;
}

/* ----------------------------------------------------------------- common */

/* Scene change asked for this frame: Esc quits, Tab or pad button 3 go to the next scene. */
static int scene_request(int current)
{
    if (gfc_key_pressed(KEY_ESC) && current != SCENE_PADTEST) return SCENE_QUIT;
    if (gfc_key_pressed(KEY_TAB) || gfc_button_pressed(BTN_3)) return (current + 1) % SCENE_COUNT;
    return SCENE_STAY;
}

static void save_shot(const char *name)
{
    unsigned char pal[768];
    gfc_pal_get(pal);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fwrite(pal, 1, 768, f);
    fwrite(gfc_screen(), 1, GFC_W * GFC_H, f);
    fclose(f);
}

/* Fades to black, then shows the new scene's first frame and fades its palette in. */
static void fade_out(void)
{
    static const unsigned char black[768];
    gfc_pal_fade(black, 20);
}

/* ------------------------------------------------------- scene 1: platformer */

#define SOLID  7               /* tiles above 7 are walls */
#define SPEED    GFC_FX(90)    /* pixels per second */
#define JUMP     GFC_FX(230)
#define GRAVITY  GFC_FX(640)
#define JUMP_BUFFER 8          /* frames a jump press is remembered before landing */
#define COYOTE      6          /* frames a jump still works after walking off an edge */

/* hero frames on the sheet: row 2 = frames 40..47 */
static const unsigned char WALK_R[] = { 41, 40, 42, 40 };
static const unsigned char WALK_L[] = { 44, 43, 45, 43 };
#define STAND_R 40
#define STAND_L 43
#define JUMP_R  46
#define JUMP_L  47

#define SPARK_HOT  240
#define SPARK_COLD 255
#define DUST_HOT   31
#define DUST_COLD  30

/* Is any of the hero's box corners (inset by 2 px at the sides) inside a wall? */
static int hits_wall(const GfcTiledLayer *map, GfcFixed x, GfcFixed y)
{
    int l = GFC_FX_TO_INT(x) + 2, r = GFC_FX_TO_INT(x) + 13, t = GFC_FX_TO_INT(y), b = GFC_FX_TO_INT(y) + 15;
    return gfc_tile_solid(map, l, t, SOLID) || gfc_tile_solid(map, r, t, SOLID) ||
           gfc_tile_solid(map, l, b, SOLID) || gfc_tile_solid(map, r, b, SOLID);
}

static int run_platformer(GfcImage *sheet)
{
    GfcTiledLayer map;
    if (gfc_tiled_init(&map, 0, MAP_Y, 20, 12, sheet, TILE, TILE) != GFC_OK) gfc_error("Out of memory");
    if (gfc_tiled_load(&map, "DATA/LEVEL1.BIN") != GFC_OK) gfc_error("Cannot load DATA/LEVEL1.BIN");

    GfcSprite hero;
    gfc_sprite_init(&hero, 2 * TILE, MAP_Y + 9 * TILE, TILE, TILE, sheet);
    gfc_sprite_to_frame(&hero, STAND_R);
    hero.layer.z = 1;

    GfcLayerManager layers;
    gfc_layers_init(&layers);
    gfc_layers_add(&layers, &map.layer);
    gfc_layers_add(&layers, &hero.layer);

    GfcParticles fx;
    if (gfc_particles_init(&fx, &map, SOLID, 600) != GFC_OK) gfc_error("Out of memory");

    GfcFixed x = GFC_FX_FROM_INT(hero.layer.x), y = GFC_FX_FROM_INT(hero.layer.y), vy = 0;
    int on_ground = 0, facing = 1, walking = 0, next;
    int jump_buffer = 0, coyote = 0;

    for (int frame = 0; ; frame++) {
        gfc_wait_tick();
        gfc_input_update();
        next = selftest && frame == 84 ? SCENE_PARALLAX : scene_request(SCENE_PLATFORMER);
        if (next != SCENE_STAY) break;

        /* walking (self-test: walk right for the first 48 frames) */
        int dir = (gfc_key_down(KEY_RIGHT) || gfc_button_down(BTN_RIGHT) || (selftest && frame < 48))
                - (gfc_key_down(KEY_LEFT) || gfc_button_down(BTN_LEFT));
        if (dir) facing = dir;
        GfcFixed nx = x + dir * gfc_fx_mul(SPEED, FRAME_DT);
        if (!hits_wall(&map, nx, y)) x = nx;

        /* jumping: a press is remembered for a few frames, and works shortly after leaving an edge */
        if (gfc_key_pressed(KEY_SPACE) || gfc_key_pressed(KEY_UP) || gfc_button_pressed(BTN_1) ||
            (selftest && frame == 20))
            jump_buffer = JUMP_BUFFER;
        if (jump_buffer && coyote) { vy = -JUMP; jump_buffer = 0; coyote = 0; }

        /* gravity and vertical movement */
        vy += gfc_fx_mul(GRAVITY, FRAME_DT);
        GfcFixed ny = y + gfc_fx_mul(vy, FRAME_DT);
        if (hits_wall(&map, x, ny)) {
            if (vy > 0) {
                if (!on_ground && vy > GFC_FX(200))      /* landing dust */
                    gfc_particles_emit(&fx, x + GFC_FX(8), y + GFC_FX(15), 0, GFC_FX(-40), GFC_FX(1.4), 14,
                                       GFC_FX(0.5), GFC_FX(120), DUST_HOT, DUST_COLD);
                y &= ~(GFC_FX_ONE - 1);                     /* whole pixel, then settle on the floor */
                while (!hits_wall(&map, x, y + GFC_FX_ONE)) y += GFC_FX_ONE;
            }
            vy = 0;
        } else {
            y = ny;
        }

        /* standing = solid ground one pixel below the feet (not only in frames that hit it) */
        on_ground = vy >= 0 && hits_wall(&map, x, y + GFC_FX_ONE);
        if (on_ground) { vy = 0; coyote = COYOTE; } else if (coyote) coyote--;
        if (jump_buffer) jump_buffer--;
        hero.layer.x = GFC_FX_TO_INT(x);
        hero.layer.y = GFC_FX_TO_INT(y);

        /* animation */
        if (!on_ground) {
            gfc_sprite_stop_anim(&hero);
            gfc_sprite_to_frame(&hero, facing > 0 ? JUMP_R : JUMP_L);
            walking = 0;
        } else if (dir && walking != dir) {
            gfc_sprite_play_anim(&hero, dir > 0 ? WALK_R : WALK_L, 4, 110, 1);
            walking = dir;
        } else if (!dir) {
            gfc_sprite_stop_anim(&hero);
            gfc_sprite_to_frame(&hero, facing > 0 ? STAND_R : STAND_L);
            walking = 0;
        }

        /* particles: sparks from the hero, and a fountain on the right platform */
        int sparks = gfc_key_pressed(KEY_LCTRL) || gfc_key_pressed(KEY_X) || gfc_button_pressed(BTN_2) ||
                     (selftest && (frame == 62 || frame == 74));
        if (sparks)
            gfc_particles_emit(&fx, x + GFC_FX_FROM_INT(8 + facing * 6), y + GFC_FX(6), facing * GFC_FX(140),
                               GFC_FX(-120), GFC_FX(0.7), 50, GFC_FX(1.2), GFC_FX(300), SPARK_HOT, SPARK_COLD);
        gfc_particles_emit(&fx, GFC_FX(17 * TILE + 8), GFC_FX(MAP_Y + 8 * TILE - 1), 0, GFC_FX(-150),
                           GFC_FX(0.35), 2, GFC_FX(1.1), GFC_FX(260), SPARK_HOT, SPARK_COLD);

        gfc_layers_tick(&layers, 1000 / 70);
        gfc_particles_update(&fx, FRAME_DT);

        /* draw */
        gfc_rect(0, 0, GFC_W, MAP_Y, 0);
        gfc_layers_draw(&layers);
        gfc_particles_draw(&fx);
        gfc_printf(2, 0, 15, "1/3 Platformer  parts %3d  fps %2d  pad %c",
                   gfc_particles_alive(&fx), fps_update(), gfc_joy_present() ? 'Y' : 'N');
        gfc_print(24, MAP_Y + 20, 14, "Arrows/pad move, Space/1 jump");
        gfc_print(24, MAP_Y + 30, 14, "Ctrl/X/2 sparks, Esc quits");
        gfc_print(24, MAP_Y + 40, 14, "Tab/pad 3: next scene");
        gfc_print(GFC_W - 16 - 8 * 4 - 2, GFC_H - 10, 15, DEMO_VERSION);
        gfc_present();

        if (frame == 0) gfc_pal_fade(sheet->palette, 20);
        if (selftest && frame == 82) save_shot("SHOT1.RAW");
    }

    gfc_particles_free(&fx);
    gfc_tiled_free(&map);
    return next;
}

/* --------------------------------------------------------- scene 2: parallax */

#define SKY_TOP 64             /* sky gradient: palette 64..95 */
#define SCROLL  GFC_FX(120)    /* camera speed, pixels per second */

static void draw_sky(void)
{
    /* 32 bands of 6 pixels from palette 64 (top) to 95 (horizon) */
    for (int i = 0; i < 32; i++) gfc_rect(0, MAP_Y + i * 6, GFC_W, 6, (unsigned char)(SKY_TOP + i));
}

static int run_parallax(GfcImage *sheet)
{
    GfcTiledLayer far, near, level;
    if (gfc_tiled_init(&far, 0, 70, 20, 4, sheet, TILE, TILE) != GFC_OK ||
        gfc_tiled_init(&near, 0, 120, 20, 3, sheet, TILE, TILE) != GFC_OK ||
        gfc_tiled_init(&level, 0, MAP_Y, 60, 12, sheet, TILE, TILE) != GFC_OK)
        gfc_error("Out of memory");
    if (gfc_tiled_load(&far, "DATA/FAR.BIN") != GFC_OK ||
        gfc_tiled_load(&near, "DATA/NEAR.BIN") != GFC_OK ||
        gfc_tiled_load(&level, "DATA/LEVEL.BIN") != GFC_OK)
        gfc_error("Cannot load the parallax level files in DATA");

    far.masked = near.masked = level.masked = 1;
    far.wrap_x = near.wrap_x = 1;
    far.layer.z = 0;
    near.layer.z = 1;
    level.layer.z = 2;

    GfcLayerManager layers;
    gfc_layers_init(&layers);
    gfc_layers_add(&layers, &level.layer);
    gfc_layers_add(&layers, &near.layer);
    gfc_layers_add(&layers, &far.layer);

    GfcFixed cam = 0, cam_max = GFC_FX_FROM_INT(level.layer.width - GFC_W);
    int next;

    for (int frame = 0; ; frame++) {
        gfc_wait_tick();
        gfc_input_update();
        next = selftest && frame == 142 ? SCENE_PADTEST : scene_request(SCENE_PARALLAX);
        if (next != SCENE_STAY) break;

        int dir = (gfc_key_down(KEY_RIGHT) || gfc_button_down(BTN_RIGHT) || selftest)
                - (gfc_key_down(KEY_LEFT) || gfc_button_down(BTN_LEFT));
        cam += dir * (SCROLL / 70);
        if (cam < 0) cam = 0;
        if (cam > cam_max) cam = cam_max;

        level.layer.x = -GFC_FX_TO_INT(cam);
        near.layer.x  = -GFC_FX_TO_INT(cam / 2);
        far.layer.x   = -GFC_FX_TO_INT(cam / 4);

        gfc_rect(0, 0, GFC_W, MAP_Y, 0);
        draw_sky();
        gfc_layers_draw(&layers);
        gfc_printf(2, 0, 15, "2/3 Parallax  fps %2d   pad 3: next", fps_update());
        gfc_print(GFC_W - 16 - 8 * 4 - 2, GFC_H - 10, 15, DEMO_VERSION);
        gfc_present();

        if (frame == 0) gfc_pal_fade(sheet->palette, 20);
        if (selftest && frame == 140) save_shot("SHOT2.RAW");
    }

    gfc_tiled_free(&level);
    gfc_tiled_free(&near);
    gfc_tiled_free(&far);
    return next;
}

/* ---------------------------------------------------------- scene 3: pad test */

#define GREEN 17
#define GREY  29

/* A labelled box that lights up green while 'on' is set. */
static void lamp(int x, int y, int w, const char *label, int on)
{
    gfc_rect(x, y, w, 14, on ? GREEN : GREY);
    gfc_print(x + (w - gfc_text_width(label)) / 2, y + 3, on ? 15 : 0, label);
}

static int run_padtest(GfcImage *sheet)
{
    int next, presses[4] = { 0, 0, 0, 0 };
    for (int frame = 0; ; frame++) {
        gfc_wait_tick();
        gfc_input_update();
        next = selftest && frame == 60 ? SCENE_QUIT : scene_request(SCENE_PADTEST);
        if (next != SCENE_STAY) break;
        for (int b = 0; b < 4; b++) presses[b] += gfc_button_pressed(BTN_1 + b);

        int x, y, cx, cy, port;
        gfc_joy_raw(&x, &y, &cx, &cy, &port);

        gfc_clear(0);
        gfc_print(2, 0, 15, "3/3 Pad test    pad 3: next scene");
        gfc_printf(8, 18, 14, "Gameport: %s", gfc_joy_present() ? "found" : "not found");
        gfc_printf(8, 32, 15, "Port 201h: %02X = %c%c%c%c %c%c%c%c", port,
                   port & 0x80 ? '1' : '0', port & 0x40 ? '1' : '0', port & 0x20 ? '1' : '0', port & 0x10 ? '1' : '0',
                   port & 0x08 ? '1' : '0', port & 0x04 ? '1' : '0', port & 0x02 ? '1' : '0', port & 0x01 ? '1' : '0');
        gfc_print(8, 42, 15, "  buttons B2 B1 A2 A1, 0 = pressed");
        gfc_printf(8, 56, 15, "Stick X %5d   centre %5d", x, cx);
        gfc_printf(8, 66, 15, "Stick Y %5d   centre %5d", y, cy);

        gfc_print(8, 84, 14, "Directions");
        lamp(8, 96, 70, "Up", gfc_button_down(BTN_UP));
        lamp(82, 96, 70, "Down", gfc_button_down(BTN_DOWN));
        lamp(156, 96, 70, "Left", gfc_button_down(BTN_LEFT));
        lamp(230, 96, 70, "Right", gfc_button_down(BTN_RIGHT));

        gfc_print(8, 118, 14, "Buttons (times pressed)");
        char label[16];
        for (int b = 0; b < 4; b++) {
            sprintf(label, "%d (%d)", b + 1, presses[b]);
            lamp(8 + b * 74, 130, 70, label, gfc_button_down(BTN_1 + b));
        }

        gfc_printf(8, 154, 15, "Last key scancode: %02X", gfc_key_last());
        gfc_print(8, 168, 15, "Press each button once, photo");
        gfc_print(GFC_W - 16 - 8 * 4 - 2, GFC_H - 10, 15, DEMO_VERSION);
        gfc_present();

        if (frame == 0) gfc_pal_fade(sheet->palette, 20);
        if (selftest && frame == 58) save_shot("SHOT3.RAW");
    }
    return next;
}

/* ------------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    selftest = argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/');

    if (gfc_init() != GFC_OK) { puts("GFC.VGA: init failed"); return 1; }

    GfcImage *platformer = gfc_pcx_load("DATA/SHEET.PCX");
    GfcImage *parallax = gfc_pcx_load("DATA/PARALLAX.PCX");
    if (!platformer) gfc_error("Cannot load DATA/SHEET.PCX");
    if (!parallax) gfc_error("Cannot load DATA/PARALLAX.PCX");

    int scene = selftest ? SCENE_PLATFORMER : SCENE_PADTEST;
    while (scene != SCENE_QUIT) {
        fade_out();
        if (scene == SCENE_PLATFORMER)    scene = run_platformer(platformer);
        else if (scene == SCENE_PARALLAX) scene = run_parallax(parallax);
        else                              scene = run_padtest(platformer);
    }

    gfc_image_free(parallax);
    gfc_image_free(platformer);
    gfc_shutdown();
    printf("GFC.VGA demo " DEMO_VERSION ": quit with Esc (last key scancode %02X).\n", gfc_key_last());
    return 0;
}
