/* GFC.VGA demo: tilemap from a binary level file, animated sprite with
 * jump physics, particle effects, keyboard and gameport input, text.
 *
 *   Arrows / pad      move
 *   Space / Up / A    jump
 *   Ctrl / X / B      sparks
 *   Esc               quit
 *
 * "DEMO.EXE -T" runs a short scripted self-test and saves SHOT.RAW (palette + screen). */
#include <stdio.h>
#include "gfc.h"

#define COLS   20
#define ROWS   12
#define TILE   16
#define MAP_Y  8               /* top 8 pixels hold the status line */
#define SOLID  7               /* tiles above 7 are walls */

#define FRAME_DT (1.0f / 70)
#define SPEED    90.0f         /* pixels per second */
#define JUMP     230.0f
#define GRAVITY  640.0f

/* hero frames on the sheet: row 2 = frames 40..47 */
static const unsigned char WALK_R[] = { 41, 40, 42, 40 };
static const unsigned char WALK_L[] = { 44, 43, 45, 43 };
#define STAND_R 40
#define STAND_L 43
#define JUMP_R  46
#define JUMP_L  47

/* palette ranges */
#define SPARK_HOT  240
#define SPARK_COLD 255
#define DUST_HOT   31
#define DUST_COLD  30

static int selftest, frame_no;

/* In self-test mode a short script stands in for the player. */
static int want_left(void)  { return gfc_key_down(KEY_LEFT) || gfc_button_down(BTN_LEFT); }
static int want_right(void) { return gfc_key_down(KEY_RIGHT) || gfc_button_down(BTN_RIGHT) || (selftest && frame_no < 48); }
static int want_jump(void)
{
    return gfc_key_pressed(KEY_SPACE) || gfc_key_pressed(KEY_UP) || gfc_button_pressed(BTN_A) ||
           (selftest && frame_no == 20);
}
static int want_sparks(void)
{
    return gfc_key_pressed(KEY_LCTRL) || gfc_key_pressed(KEY_X) || gfc_button_pressed(BTN_B) ||
           (selftest && (frame_no == 62 || frame_no == 74));
}

/* Is any of the hero's box corners (inset by 2 px at the sides) inside a wall? */
static int hits_wall(const GfcTiledLayer *map, float x, float y)
{
    int l = (int)x + 2, r = (int)x + 13, t = (int)y, b = (int)y + 15;
    return gfc_tile_solid(map, l, t, SOLID) || gfc_tile_solid(map, r, t, SOLID) ||
           gfc_tile_solid(map, l, b, SOLID) || gfc_tile_solid(map, r, b, SOLID);
}

static void save_shot(void)
{
    unsigned char pal[768];
    gfc_pal_get(pal);
    FILE *f = fopen("SHOT.RAW", "wb");
    if (!f) return;
    fwrite(pal, 1, 768, f);
    fwrite(gfc_screen(), 1, GFC_W * GFC_H, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    selftest = argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/');

    if (gfc_init() != GFC_OK) { puts("GFC.VGA: init failed"); return 1; }

    GfcImage *sheet = gfc_pcx_load("DATA/SHEET.PCX");
    if (!sheet) gfc_error("Cannot load DATA/SHEET.PCX");
    gfc_pal_set(sheet->palette);

    GfcTiledLayer map;
    if (gfc_tiled_init(&map, 0, MAP_Y, COLS, ROWS, sheet, TILE, TILE) != GFC_OK) gfc_error("Out of memory");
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

    float x = (float)hero.layer.x, y = (float)hero.layer.y, vy = 0;
    int on_ground = 0, facing = 1, walking = 0;

    for (frame_no = 0; ; frame_no++) {
        gfc_wait_tick();
        gfc_input_update();
        if (gfc_key_pressed(KEY_ESC)) break;

        /* walking */
        int dir = want_right() - want_left();
        if (dir) facing = dir;
        float nx = x + dir * SPEED * FRAME_DT;
        if (!hits_wall(&map, nx, y)) x = nx;

        /* jumping and gravity */
        if (on_ground && want_jump()) { vy = -JUMP; on_ground = 0; }
        vy += GRAVITY * FRAME_DT;
        float ny = y + vy * FRAME_DT;
        if (hits_wall(&map, x, ny)) {
            if (vy > 0) {
                if (!on_ground && vy > 200)      /* landing dust */
                    gfc_particles_emit(&fx, x + 8, y + 15, 0, -40, 1.4f, 14, 0.5f, 120, DUST_HOT, DUST_COLD);
                on_ground = 1;
                while (!hits_wall(&map, x, y + 1)) y += 1;   /* settle on the floor */
            }
            vy = 0;
        } else {
            y = ny;
            on_ground = 0;
        }
        hero.layer.x = (int)x;
        hero.layer.y = (int)y;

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
        if (want_sparks())
            gfc_particles_emit(&fx, x + 8 + facing * 6, y + 6, facing * 140, -120, 0.7f, 50, 1.2f, 300,
                               SPARK_HOT, SPARK_COLD);
        gfc_particles_emit(&fx, 17 * TILE + 8, MAP_Y + 8 * TILE - 1, 0, -150, 0.35f, 2, 1.1f, 260,
                           SPARK_HOT, SPARK_COLD);

        gfc_layers_tick(&layers, 1000 / 70);
        gfc_particles_update(&fx, FRAME_DT);

        /* draw */
        gfc_rect(0, 0, GFC_W, MAP_Y, 0);
        gfc_layers_draw(&layers);
        gfc_particles_draw(&fx);
        gfc_printf(2, 0, 15, "GFC.VGA demo   particles %3d   pad %s",
                   gfc_particles_alive(&fx), gfc_joy_present() ? "yes" : "no");
        gfc_print(24, MAP_Y + 20, 14, "Arrows/pad move, Space/A jump");
        gfc_print(24, MAP_Y + 30, 14, "Ctrl/X/B sparks, Esc quits");
        gfc_present();

        if (selftest && frame_no == 82) { save_shot(); break; }
    }

    gfc_particles_free(&fx);
    gfc_tiled_free(&map);
    gfc_image_free(sheet);
    gfc_shutdown();
    puts("GFC.VGA demo finished.");
    return 0;
}
