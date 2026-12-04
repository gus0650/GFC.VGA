/* GFC.VGA demo: one scrolling world that shows the whole library.
 *
 * Scene 1, world: a 60 x 24 tile level loaded from a binary file, scrolling in 4 directions
 *   over a parallax hill layer at 1/2 speed and a sky gradient. An
 *   animated hero runs and jumps; the camera follows him. Particles: sparks, landing dust
 *   and spark fountains on some platforms. Flying blobs bounce off walls, each other and the hero. Sound Blaster effects and OPL music.
 * Scene 2, pad test: raw gameport values, buttons 1-4 and the last key scancode.
 *
 *   Stick / arrows    run, look around
 *   Pad 1 / Space     jump
 *   Pad 2 / Ctrl      sparks
 *   Pad 3 / Tab       next scene
 *   Esc               quit (not in the pad test, which only shows it)
 *
 * Pad buttons are gameport buttons 1-4 (MiSTer ao486: use the 4-button joystick mode).
 * All maths is 16.16 fixed point, so it runs without an FPU (386, 486SX, ao486).
 * Movement uses the real time per frame, so the game keeps its speed when the frame rate drops.
 * "DEMO.EXE -T" runs a scripted self-test through both scenes and saves
 * SHOT1.RAW (world, looking up) and SHOT2.RAW (pad test), each palette + screen. */
#include <stdio.h>
#include <bios.h>
#include "gfc.h"

#define DEMO_VERSION "v0.10"       /* raise with every change to the demo or the library */

#define TILE     16
#define MAP_Y    8                /* top 8 pixels hold the status line */
#define VIEW_H   (GFC_H - MAP_Y)

enum { SCENE_WORLD, SCENE_PADTEST, SCENE_COUNT, SCENE_QUIT = -1, SCENE_STAY = -2 };

static int selftest;

/* ----------------------------------------------------------------- common */

/* Scene change asked for this frame: Esc quits, Tab or pad button 3 go to the next scene. */
static int scene_request(int current)
{
    if (gfc_key_pressed(KEY_ESC) && current != SCENE_PADTEST) return SCENE_QUIT;
    if (gfc_key_pressed(KEY_TAB) || gfc_button_pressed(BTN_3)) return (current + 1) % SCENE_COUNT;
    return SCENE_STAY;
}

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

static void fade_out(void)
{
    static const unsigned char black[768];
    gfc_pal_fade(black, 20);
}

/* ------------------------------------------------------------ scene 1: world */

#define SPEED    GFC_FX(90)       /* pixels per second */
#define JUMP     GFC_FX(260)
#define GRAVITY  GFC_FX(640)
#define MAX_FALL GFC_FX(400)      /* pixels per second */
#define JUMP_BUFFER 8             /* frames a jump press is remembered before landing */
#define COYOTE      6             /* frames a jump still works after walking off an edge */

/* WORLD.PCX: tiles 1-4 are the level's solid ground, hero frames start at 80 */
#define SOLID    0                /* tiles above 0 are walls */
#define HERO     80
static const unsigned char WALK_R[] = { HERO + 1, HERO, HERO + 2, HERO };
static const unsigned char WALK_L[] = { HERO + 4, HERO + 3, HERO + 5, HERO + 3 };
#define STAND_R  HERO
#define STAND_L  (HERO + 3)
#define JUMP_R   (HERO + 6)
#define JUMP_L   (HERO + 7)
#define BLOB     (HERO + 8)       /* 2 frames */
static const unsigned char BLOB_ANIM[] = { BLOB, BLOB + 1 };
#define BLOBS    7
#define BLOB_MAX GFC_FX(150)      /* speed limit after a push from the hero */

/* blob start positions (level pixels) and speeds (pixels per second) */
static const int BLOB_START[BLOBS][4] = { { 120, 260, 50, -35 }, { 300, 300, -60, 30 }, { 420, 120, 45, 55 },
    { 600, 220, -40, -50 }, { 760, 280, 65, 25 }, { 860, 100, -55, 40 }, { 200, 60, 35, 60 } };

#define SKY_TOP    64             /* sky gradient: palette 64..95 */
#define SPARK_HOT  240
#define SPARK_COLD 255
#define DUST_HOT   31
#define DUST_COLD  30

/* spark fountains on platforms, in level pixels */
static const int FOUNTAINS[][2] = { { 53 * TILE + 8, 20 * TILE - 1 }, { 15 * TILE + 8, 17 * TILE - 1 },
                                    { 43 * TILE + 8, 4 * TILE - 1 }, { 30 * TILE + 8, 11 * TILE - 1 } };

/* 32 bands of 6 pixels from palette 64 (top) to 95 (horizon), moved down by 'shift' pixels.
 * Only down to 'bottom': below that the hills' solid body hides the sky anyway. */
static void draw_sky(int shift, int bottom)
{
    gfc_rect(0, MAP_Y, GFC_W, shift, SKY_TOP);
    for (int i = 0; i < 32; i++) {
        int y = MAP_Y + shift + i * 6;
        if (y >= bottom) break;
        gfc_rect(0, y, GFC_W, y + 6 > bottom ? bottom - y : 6, (unsigned char)(SKY_TOP + i));
    }
}

static int run_world(GfcImage *sheet, const int *sfx)
{
    enum { SFX_JUMP, SFX_LAND, SFX_SPARK };

    GfcTiledLayer near, level;            /* 2 layers plus sky: a budget a 486 manages at 60 fps */
    if (gfc_tiled_init(&near, 0, 0, 20, 6, sheet, TILE, TILE) != GFC_OK ||
        gfc_tiled_init(&level, 0, 0, 60, 24, sheet, TILE, TILE) != GFC_OK)
        gfc_error("Out of memory");
    if (gfc_tiled_load(&near, "DATA/NEAR.BIN") != GFC_OK ||
        gfc_tiled_load(&level, "DATA/LEVEL.BIN") != GFC_OK)
        gfc_error("Cannot load the level files in DATA");
    near.masked = level.masked = 1;
    near.wrap_x = 1;

    GfcSprite hero;
    gfc_sprite_init(&hero, 0, 0, TILE, TILE, sheet);
    gfc_sprite_to_frame(&hero, STAND_R);

    /* blobs: a body for the physics, a sprite for the picture */
    GfcBody blob[BLOBS];
    GfcSprite blob_spr[BLOBS];
    int blob_touch[BLOBS];
    for (int i = 0; i < BLOBS; i++) {
        GfcBody *b = &blob[i];
        b->x = GFC_FX_FROM_INT(BLOB_START[i][0]);
        b->y = GFC_FX_FROM_INT(BLOB_START[i][1]);
        b->vx = GFC_FX_FROM_INT(BLOB_START[i][2]);
        b->vy = GFC_FX_FROM_INT(BLOB_START[i][3]);
        b->w = 14; b->h = 12; b->mass = 1;
        while (gfc_box_solid(&level, GFC_FX_TO_INT(b->x), GFC_FX_TO_INT(b->y), b->w, b->h, SOLID))
            b->y -= GFC_FX(4);                              /* start in the air */
        gfc_sprite_init(&blob_spr[i], 0, 0, TILE, TILE, sheet);
        gfc_sprite_play_anim(&blob_spr[i], BLOB_ANIM, 2, 200 + 30 * i, 1);
        blob_spr[i].layer.z = 3;
        blob_touch[i] = 0;
    }

    near.layer.z = 1;
    level.layer.z = 2;
    hero.layer.z = 4;
    GfcLayerManager layers;
    gfc_layers_init(&layers);
    gfc_layers_add(&layers, &near.layer);
    gfc_layers_add(&layers, &level.layer);
    for (int i = 0; i < BLOBS; i++) gfc_layers_add(&layers, &blob_spr[i].layer);
    gfc_layers_add(&layers, &hero.layer);

    /* particles live in level coordinates and bounce off the level's solid tiles */
    GfcParticles fx;
    if (gfc_particles_init(&fx, &level, SOLID, 500) != GFC_OK) gfc_error("Out of memory");

    /* hero: a 12 x 16 body in level pixels, 2 px in from the sprite's left edge;
     * mass 0: he pushes blobs and is not pushed */
    GfcBody hb = { GFC_FX(3 * TILE + 2), GFC_FX(21 * TILE), 0, 0, 12, 16, 0 };
    int on_ground = 0, facing = 1, walking = 0, jump_buffer = 0, coyote = 0, next;

    /* camera: top left of the view in level pixels */
    int cam_x_max = level.layer.width - GFC_W, cam_y_max = level.layer.height - VIEW_H;
    GfcFixed cam_x = 0, cam_y = GFC_FX_FROM_INT(cam_y_max);

    unsigned long last_ms = gfc_ms();

    for (int frame = 0; ; frame++) {
        gfc_wait_tick();
        gfc_input_update();
        next = selftest && frame == 110 ? SCENE_PADTEST : scene_request(SCENE_WORLD);
        if (next != SCENE_STAY) break;

        /* time since the last frame: 14 ms at 70 fps, 28 ms at 35 fps; capped so a stall
         * (loading, a slow frame) cannot make the hero jump through walls */
        unsigned long now_ms = gfc_ms();
        int ms = (int)(now_ms - last_ms);
        last_ms = now_ms;
        if (ms < 1) ms = 1;
        if (ms > 50) ms = 50;
        if (selftest) ms = 14;                              /* self-test: same steps on every machine */
        GfcFixed dt = (GfcFixed)ms * 65536 / 1000;

        /* running (self-test: run right for 70 frames) */
        int dir = (gfc_key_down(KEY_RIGHT) || gfc_button_down(BTN_RIGHT) || (selftest && frame < 70))
                - (gfc_key_down(KEY_LEFT) || gfc_button_down(BTN_LEFT));
        if (dir) facing = dir;
        hb.vx = dir * SPEED;

        /* jumping: a press is remembered for a few frames, and works shortly after leaving an edge */
        if (gfc_key_pressed(KEY_SPACE) || gfc_button_pressed(BTN_1) || (selftest && frame == 30))
            jump_buffer = JUMP_BUFFER;
        if (jump_buffer && coyote) {
            hb.vy = -JUMP;
            jump_buffer = coyote = 0;
            gfc_snd_play(sfx[SFX_JUMP]);
        }

        /* gravity, then move through the level */
        hb.vy += gfc_fx_mul(GRAVITY, dt);
        if (hb.vy > MAX_FALL) hb.vy = MAX_FALL;
        GfcFixed fall = hb.vy;
        int hit = gfc_body_move(&hb, &level, SOLID, dt);
        if (hit & (GFC_HIT_TOP | GFC_HIT_BOTTOM)) hb.vy = 0;
        if ((hit & GFC_HIT_BOTTOM) && !on_ground && fall > GFC_FX(200)) {     /* hard landing */
            gfc_particles_emit(&fx, hb.x + GFC_FX(6), hb.y + GFC_FX(15), 0, GFC_FX(-40), GFC_FX(1.4), 14,
                               GFC_FX(0.5), GFC_FX(120), DUST_HOT, DUST_COLD);
            gfc_snd_play_ex(sfx[SFX_LAND], 48, 0);
        }
        on_ground = hb.vy >= 0 && gfc_body_on_ground(&hb, &level, SOLID);
        if (on_ground) { hb.vy = 0; coyote = COYOTE; } else if (coyote) coyote--;
        if (jump_buffer) jump_buffer--;
        GfcFixed x = hb.x - GFC_FX(2), y = hb.y;            /* the sprite's top left */

        /* blobs: fly, bounce off walls, each other and the hero */
        for (int i = 0; i < BLOBS; i++) {
            GfcBody *b = &blob[i];
            int h = gfc_body_move(b, &level, SOLID, dt);
            if (h & (GFC_HIT_LEFT | GFC_HIT_RIGHT)) b->vx = -b->vx;
            if (h & (GFC_HIT_TOP | GFC_HIT_BOTTOM)) b->vy = -b->vy;
        }
        for (int i = 0; i < BLOBS; i++)
            for (int j = i + 1; j < BLOBS; j++) gfc_body_bounce(&blob[i], &blob[j], &level, SOLID);
        for (int i = 0; i < BLOBS; i++) {
            GfcBody *b = &blob[i];
            int touch = gfc_body_bounce(&hb, b, &level, SOLID);
            if (touch && !blob_touch[i]) gfc_snd_play_ex(sfx[SFX_LAND], 40, 0);
            blob_touch[i] = touch;
            if (b->vx > BLOB_MAX) b->vx = BLOB_MAX;
            if (b->vx < -BLOB_MAX) b->vx = -BLOB_MAX;
            if (b->vy > BLOB_MAX) b->vy = BLOB_MAX;
            if (b->vy < -BLOB_MAX) b->vy = -BLOB_MAX;
        }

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

        /* sparks from the hero */
        if (gfc_key_pressed(KEY_LCTRL) || gfc_button_pressed(BTN_2) || (selftest && (frame == 80 || frame == 95))) {
            gfc_particles_emit(&fx, x + GFC_FX_FROM_INT(8 + facing * 6), y + GFC_FX(6), facing * GFC_FX(140),
                               GFC_FX(-120), GFC_FX(0.7), 50, GFC_FX(1.2), GFC_FX(300), SPARK_HOT, SPARK_COLD);
            gfc_snd_play(sfx[SFX_SPARK]);
        }

        /* camera follows the hero (an eighth of the distance per frame), within the level;
         * up/down on the stick looks further up or down */
        int look = (gfc_key_down(KEY_DOWN) || gfc_button_down(BTN_DOWN))
                 - (gfc_key_down(KEY_UP) || gfc_button_down(BTN_UP) || (selftest && frame > 70));
        int tx = GFC_FX_TO_INT(x) + 8 - GFC_W / 2, ty = GFC_FX_TO_INT(y) + 8 - VIEW_H / 2;
        if (tx < 0) tx = 0;
        if (tx > cam_x_max) tx = cam_x_max;
        if (ty > cam_y_max) ty = cam_y_max;
        ty += look * 64;                                    /* look from where the camera would rest */
        if (ty < 0) ty = 0;
        if (ty > cam_y_max) ty = cam_y_max;
        GfcFixed follow = ms >= 114 ? GFC_FX_ONE : (GfcFixed)ms * 65536 / 114;   /* 1/8 per 1/70 s */
        cam_x += gfc_fx_mul(GFC_FX_FROM_INT(tx) - cam_x, follow);
        cam_y += gfc_fx_mul(GFC_FX_FROM_INT(ty) - cam_y, follow);
        int cx = GFC_FX_TO_INT(cam_x), cy = GFC_FX_TO_INT(cam_y), up = cam_y_max - cy;

        /* fountains, only while on screen */
        for (unsigned i = 0; i < sizeof FOUNTAINS / sizeof FOUNTAINS[0]; i++) {
            int fxp = FOUNTAINS[i][0] - cx, fyp = FOUNTAINS[i][1] - cy;
            if (fxp > -16 && fxp < GFC_W + 16 && fyp > -40 && fyp < VIEW_H + 16)
                gfc_particles_emit(&fx, GFC_FX_FROM_INT(FOUNTAINS[i][0]), GFC_FX_FROM_INT(FOUNTAINS[i][1]), 0,
                                   GFC_FX(-150), GFC_FX(0.35), (ms + 3) / 7, GFC_FX(1.1), GFC_FX(260),
                                   SPARK_HOT, SPARK_COLD);                  /* 2 per 1/70 s */
        }

        /* positions on screen: level and hero with the camera, backgrounds at 1/2 and 1/4,
         * the sky gradient at 1/8 */
        level.layer.x = -cx;
        level.layer.y = MAP_Y - cy;
        near.layer.x = -cx / 2;
        near.layer.y = 120 + up / 2;
        hero.layer.x = GFC_FX_TO_INT(x) - cx;
        hero.layer.y = GFC_FX_TO_INT(y) + MAP_Y - cy;
        for (int i = 0; i < BLOBS; i++) {                   /* box is at (1, 2) in the 16 x 16 frame */
            blob_spr[i].layer.x = GFC_FX_TO_INT(blob[i].x) - 1 - cx;
            blob_spr[i].layer.y = GFC_FX_TO_INT(blob[i].y) - 2 + MAP_Y - cy;
        }

        gfc_layers_tick(&layers, ms);
        gfc_particles_update(&fx, dt);

        /* draw */
        draw_sky(up / 8, near.layer.y + 3 * TILE);             /* near rows 3-5 are solid */
        gfc_layers_draw(&layers);
        gfc_particles_draw(&fx);
        gfc_rect(0, 0, GFC_W, MAP_Y, 0);
        gfc_printf(2, 0, 15, "1/2 World  fps %2d  parts %3d  SB %c FM %c", fps_update(), gfc_particles_alive(&fx),
                   gfc_has(GFC_DEV_SB) ? 'Y' : 'N', gfc_has(GFC_DEV_OPL) ? 'Y' : 'N');
        if (frame < 70 * 6) {
            gfc_print(8, MAP_Y + 6, 14, "Pad: run, 1 jump, 2 sparks, 3 next");
            gfc_print(8, MAP_Y + 16, 14, "Up/down: look around");
        }
        gfc_print(GFC_W - 16 - 8 * 4 - 2, GFC_H - 10, 15, DEMO_VERSION);
        gfc_present();

        if (frame == 0) gfc_pal_fade(sheet->palette, 20);
        if (selftest && frame == 100) save_shot("SHOT1.RAW");
    }

    gfc_particles_free(&fx);
    gfc_tiled_free(&level);
    gfc_tiled_free(&near);
    return next;
}

/* ---------------------------------------------------------- scene 2: pad test */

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
        gfc_print(2, 0, 15, "2/2 Pad test    pad 3: next scene");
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
        gfc_printf(8, 168, 15, "Sound Blaster: %s   OPL: %s", gfc_has(GFC_DEV_SB) ? "yes" : "no",
                   gfc_has(GFC_DEV_OPL) ? "yes" : "no");
        gfc_print(GFC_W - 16 - 8 * 4 - 2, GFC_H - 10, 15, DEMO_VERSION);
        gfc_present();

        if (frame == 0) gfc_pal_fade(sheet->palette, 20);
        if (selftest && frame == 58) save_shot("SHOT2.RAW");
    }
    return next;
}

/* ------------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    selftest = argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/');

    if (gfc_init() != GFC_OK) { puts("GFC.VGA: init failed"); return 1; }
    long bios_start = biostime(0, 0);                       /* self-test: timer check against the BIOS clock */

    GfcImage *sheet = gfc_pcx_load("DATA/WORLD.PCX");
    if (!sheet) gfc_error("Cannot load DATA/WORLD.PCX");

    int sfx[3] = { gfc_snd_load("DATA/JUMP.WAV"), gfc_snd_load("DATA/LAND.WAV"), gfc_snd_load("DATA/SPARK.WAV") };
    for (int i = 0; i < 3; i++)
        if (sfx[i] < 0) gfc_error("Cannot load the sound effects in DATA");
    gfc_music_volume(48);
    gfc_music_play("DATA/SONG.GFM", 1);

    int scene = SCENE_WORLD;
    while (scene != SCENE_QUIT) {
        fade_out();
        scene = scene == SCENE_WORLD ? run_world(sheet, sfx) : run_padtest(sheet);
    }

    gfc_music_stop();
    for (int i = 0; i < 3; i++) gfc_snd_free(sfx[i]);
    gfc_image_free(sheet);
    gfc_shutdown();
    printf("GFC.VGA demo " DEMO_VERSION ": quit with Esc (last key scancode %02X).\n", gfc_key_last());
    if (selftest)
        printf("timer check: gfc_ms %lu ms, BIOS clock %ld ms\n", gfc_ms(), (biostime(0, 0) - bios_start) * 10000 / 182);
    return 0;
}
