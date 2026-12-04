/* GFC.VGA parallax example: three tilemap layers scrolling at different speeds.
 *
 *   far mountains   1/4 speed, repeats endlessly (wrap_x), transparent sky
 *   near hills      1/2 speed, repeats endlessly (wrap_x), transparent sky
 *   level           full speed, 60 x 12 tiles from LEVEL.BIN, transparent sky
 *
 *   Arrows / pad   scroll        Esc   quit
 *
 * "PARALLAX.EXE -T" scrolls on its own and saves SHOT.RAW (palette + screen). */
#include <stdio.h>
#include "gfc.h"

#define TILE   16
#define MAP_Y  8
#define SKY_TOP 64             /* sky gradient: palette 64..95 */
#define SCROLL 120.0f          /* camera speed, pixels per second */

static void draw_sky(void)
{
    /* 32 bands of 6 pixels from palette 64 (top) to 95 (horizon) */
    for (int i = 0; i < 32; i++) gfc_rect(0, MAP_Y + i * 6, GFC_W, 6, (unsigned char)(SKY_TOP + i));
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
    int selftest = argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/');

    if (gfc_init() != GFC_OK) { puts("GFC.VGA: init failed"); return 1; }

    GfcImage *sheet = gfc_pcx_load("DATA/PARALLAX.PCX");
    if (!sheet) gfc_error("Cannot load DATA/PARALLAX.PCX");
    gfc_pal_set(sheet->palette);

    GfcTiledLayer far, near, level;
    if (gfc_tiled_init(&far, 0, 70, 20, 4, sheet, TILE, TILE) != GFC_OK ||
        gfc_tiled_init(&near, 0, 120, 20, 3, sheet, TILE, TILE) != GFC_OK ||
        gfc_tiled_init(&level, 0, MAP_Y, 60, 12, sheet, TILE, TILE) != GFC_OK)
        gfc_error("Out of memory");
    if (gfc_tiled_load(&far, "DATA/FAR.BIN") != GFC_OK ||
        gfc_tiled_load(&near, "DATA/NEAR.BIN") != GFC_OK ||
        gfc_tiled_load(&level, "DATA/LEVEL.BIN") != GFC_OK)
        gfc_error("Cannot load the level files in DATA");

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

    float cam = 0, cam_max = (float)(level.layer.width - GFC_W);

    for (int frame = 0; ; frame++) {
        gfc_wait_tick();
        gfc_input_update();
        if (gfc_key_pressed(KEY_ESC)) break;

        int dir = (gfc_key_down(KEY_RIGHT) || gfc_button_down(BTN_RIGHT))
                - (gfc_key_down(KEY_LEFT) || gfc_button_down(BTN_LEFT));
        if (selftest) dir = 1;
        cam += dir * SCROLL / 70;
        if (cam < 0) cam = 0;
        if (cam > cam_max) cam = cam_max;

        level.layer.x = -(int)cam;
        near.layer.x  = -(int)(cam / 2);
        far.layer.x   = -(int)(cam / 4);

        gfc_rect(0, 0, GFC_W, MAP_Y, 0);
        draw_sky();
        gfc_layers_draw(&layers);
        gfc_printf(2, 0, 15, "GFC.VGA parallax   camera %3d / %d", (int)cam, (int)cam_max);
        gfc_present();

        if (selftest && frame == 140) { save_shot(); break; }
    }

    gfc_tiled_free(&level);
    gfc_tiled_free(&near);
    gfc_tiled_free(&far);
    gfc_image_free(sheet);
    gfc_shutdown();
    puts("GFC.VGA parallax finished.");
    return 0;
}
