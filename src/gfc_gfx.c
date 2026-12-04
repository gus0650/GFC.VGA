/* GFC.VGA - PCX images, blitting, layers, sprites, tilemaps, collision, layer manager */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfc.h"

/* ======================= PCX ======================= */

GfcImage *gfc_pcx_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    unsigned char h[128];
    if (fread(h, 1, 128, f) != 128 || h[0] != 10 || h[2] != 1 || h[3] != 8 || h[65] != 1) {
        fclose(f);
        return NULL;
    }
    int w   = (h[8]  | h[9]  << 8) - (h[4] | h[5] << 8) + 1;
    int hgt = (h[10] | h[11] << 8) - (h[6] | h[7] << 8) + 1;
    int bpl = h[66] | h[67] << 8;

    GfcImage *img = malloc(sizeof *img);
    if (!img) { fclose(f); return NULL; }
    img->width = w;
    img->height = hgt;
    img->pixels = malloc((size_t)w * hgt);
    if (!img->pixels) { free(img); fclose(f); return NULL; }

    for (int y = 0; y < hgt; y++) {
        int x = 0;
        while (x < bpl) {
            int c = fgetc(f);
            if (c == EOF) goto bad;
            int run = 1;
            if ((c & 0xC0) == 0xC0) {
                run = c & 0x3F;
                if ((c = fgetc(f)) == EOF) goto bad;
            }
            while (run-- > 0 && x < bpl) {
                if (x < w) img->pixels[y * w + x] = (unsigned char)c;
                x++;
            }
        }
    }
    if (fseek(f, -769, SEEK_END) != 0 || fgetc(f) != 0x0C) goto bad;
    if (fread(img->palette, 1, 768, f) != 768) goto bad;
    for (int i = 0; i < 768; i++) img->palette[i] >>= 2;
    fclose(f);
    return img;

bad:
    fclose(f);
    gfc_image_free(img);
    return NULL;
}

void gfc_image_free(GfcImage *img)
{
    if (!img) return;
    free(img->pixels);
    free(img);
}

/* ======================= blitting ======================= */

void gfc_blit_part(const GfcImage *img, int sx, int sy, int w, int h, int x, int y, int masked)
{
    unsigned char *scr = gfc_screen();
    if (x < 0) { sx -= x; w += x; x = 0; }
    if (y < 0) { sy -= y; h += y; y = 0; }
    if (x + w > GFC_W) w = GFC_W - x;
    if (y + h > GFC_H) h = GFC_H - y;
    if (w <= 0 || h <= 0) return;

    for (int j = 0; j < h; j++) {
        const unsigned char *src = img->pixels + (sy + j) * img->width + sx;
        unsigned char *dst = scr + (y + j) * GFC_W + x;
        if (!masked) {
            memcpy(dst, src, w);
        } else {
            int i = 0;
            for (; i + 4 <= w; i += 4) {     /* 4 pixels at a time: skip if all clear, copy if all set */
                unsigned long v;
                memcpy(&v, src + i, 4);
                if (!v) continue;
                if ((v & 0xFF) && (v & 0xFF00) && (v & 0xFF0000) && (v & 0xFF000000UL)) {
                    memcpy(dst + i, &v, 4);
                    continue;
                }
                if (src[i])     dst[i]     = src[i];
                if (src[i + 1]) dst[i + 1] = src[i + 1];
                if (src[i + 2]) dst[i + 2] = src[i + 2];
                if (src[i + 3]) dst[i + 3] = src[i + 3];
            }
            for (; i < w; i++)
                if (src[i]) dst[i] = src[i];
        }
    }
}

void gfc_blit(const GfcImage *img, int x, int y)        { gfc_blit_part(img, 0, 0, img->width, img->height, x, y, 0); }
void gfc_blit_masked(const GfcImage *img, int x, int y) { gfc_blit_part(img, 0, 0, img->width, img->height, x, y, 1); }

/* ======================= layer ======================= */

void gfc_layer_move(GfcLayer *l, int dx, int dy) { l->x += dx; l->y += dy; }

int gfc_layer_in_bounds(const GfcLayer *l)
{
    return l->x >= 0 && l->y >= 0 && l->x + l->width <= GFC_W && l->y + l->height <= GFC_H;
}

int gfc_collide(const GfcLayer *a, const GfcLayer *b)
{
    return a->x < b->x + b->width && b->x < a->x + a->width &&
           a->y < b->y + b->height && b->y < a->y + a->height;
}

/* ======================= sprites ======================= */

static void sprite_draw_cb(GfcLayer *l)        { gfc_sprite_draw((GfcSprite *)l); }
static void sprite_tick_cb(GfcLayer *l, int ms) { gfc_sprite_tick((GfcSprite *)l, ms); }

void gfc_sprite_init(GfcSprite *s, int x, int y, int w, int h, const GfcImage *sheet)
{
    memset(s, 0, sizeof *s);
    s->layer.x = x;
    s->layer.y = y;
    s->layer.width = w;
    s->layer.height = h;
    s->layer.visible = 1;
    s->layer.draw = sprite_draw_cb;
    s->layer.tick = sprite_tick_cb;
    s->sheet = sheet;
}

static int sprite_frames(const GfcSprite *s)
{
    return (s->sheet->width / s->layer.width) * (s->sheet->height / s->layer.height);
}

void gfc_sprite_next_frame(GfcSprite *s) { s->frame = (s->frame + 1) % sprite_frames(s); }

void gfc_sprite_to_frame(GfcSprite *s, int f)
{
    if (f >= 0 && f < sprite_frames(s)) s->frame = f;
}

void gfc_sprite_play_anim(GfcSprite *s, const unsigned char *frames, int count, int ms, int loop)
{
    s->anim = frames;
    s->anim_len = count;
    s->anim_pos = 0;
    s->anim_ms = ms;
    s->anim_timer = 0;
    s->anim_loop = loop;
    gfc_sprite_to_frame(s, frames[0]);
}

void gfc_sprite_stop_anim(GfcSprite *s)          { s->anim = NULL; }
int  gfc_sprite_anim_playing(const GfcSprite *s) { return s->anim != NULL; }

void gfc_sprite_tick(GfcSprite *s, int ms)
{
    if (!s->anim) return;
    s->anim_timer += ms;
    while (s->anim && s->anim_timer >= s->anim_ms) {
        s->anim_timer -= s->anim_ms;
        if (++s->anim_pos >= s->anim_len) {
            if (!s->anim_loop) { s->anim = NULL; break; }
            s->anim_pos = 0;
        }
        gfc_sprite_to_frame(s, s->anim[s->anim_pos]);
    }
}

void gfc_sprite_draw(GfcSprite *s)
{
    if (!s->layer.visible) return;
    int per_row = s->sheet->width / s->layer.width;
    int sx = (s->frame % per_row) * s->layer.width;
    int sy = (s->frame / per_row) * s->layer.height;
    gfc_blit_part(s->sheet, sx, sy, s->layer.width, s->layer.height, s->layer.x, s->layer.y, 1);
}

/* ======================= tilemaps ======================= */

static void tiled_draw_cb(GfcLayer *l) { gfc_tiled_draw((GfcTiledLayer *)l); }

int gfc_tiled_init(GfcTiledLayer *m, int x, int y, int cols, int rows,
                   const GfcImage *sheet, int tw, int th)
{
    memset(m, 0, sizeof *m);
    m->cells = calloc((size_t)cols * rows, 1);
    if (!m->cells) return GFC_ERR_MEMORY;
    m->layer.x = x;
    m->layer.y = y;
    m->layer.width = cols * tw;
    m->layer.height = rows * th;
    m->layer.visible = 1;
    m->layer.draw = tiled_draw_cb;
    m->cols = cols;
    m->rows = rows;
    m->tw = tw;
    m->th = th;
    m->sheet = sheet;
    return GFC_OK;
}

void gfc_tiled_free(GfcTiledLayer *m)
{
    free(m->cells);
    free(m->tile_kind);
    m->cells = NULL;
    m->tile_kind = NULL;
}

void gfc_tiled_set_cell(GfcTiledLayer *m, int cx, int cy, unsigned char t)
{
    if (cx >= 0 && cy >= 0 && cx < m->cols && cy < m->rows) m->cells[cy * m->cols + cx] = t;
}

unsigned char gfc_tiled_get_cell(const GfcTiledLayer *m, int cx, int cy)
{
    if (cx < 0 || cy < 0 || cx >= m->cols || cy >= m->rows) return 0;
    return m->cells[cy * m->cols + cx];
}

/* floor division and modulo that also work for negative numbers */
static int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int fmod_i(int a, int b) { int r = a % b; return r < 0 ? r + b : r; }

/* Sorts every tile of the sheet into empty (all colour 0), solid (no colour 0) or mixed,
 * so masked drawing can skip empty tiles and copy solid ones whole. */
#define TILE_EMPTY 0
#define TILE_SOLID 1
#define TILE_MIXED 2

static void classify_tiles(GfcTiledLayer *m)
{
    int per_row = m->sheet->width / m->tw, n = per_row * (m->sheet->height / m->th);
    m->tile_kind = malloc((size_t)(n > 0 ? n : 1));
    if (!m->tile_kind) return;
    for (int t = 0; t < n; t++) {
        int set = 0;
        for (int y = 0; y < m->th; y++) {
            const unsigned char *p = m->sheet->pixels + ((t / per_row) * m->th + y) * m->sheet->width + (t % per_row) * m->tw;
            for (int x = 0; x < m->tw; x++) set += p[x] != 0;
        }
        m->tile_kind[t] = set == 0 ? TILE_EMPTY : set == m->tw * m->th ? TILE_SOLID : TILE_MIXED;
    }
}

/* Draws only the tiles that touch the screen; wraps and masks if the layer asks for it.
 * Masked layers skip empty tiles and copy solid tiles without per-pixel checks. */
void gfc_tiled_draw(GfcTiledLayer *m)
{
    if (!m->layer.visible) return;
    if (m->masked && !m->tile_kind) classify_tiles(m);
    int per_row = m->sheet->width / m->tw;
    int ntiles = per_row * (m->sheet->height / m->th);
    int ox = m->layer.x, oy = m->layer.y;
    int c0 = fdiv(-ox, m->tw), c1 = fdiv(GFC_W - 1 - ox, m->tw);
    int r0 = fdiv(-oy, m->th), r1 = fdiv(GFC_H - 1 - oy, m->th);
    if (!m->wrap_x) { if (c0 < 0) c0 = 0; if (c1 >= m->cols) c1 = m->cols - 1; }
    if (!m->wrap_y) { if (r0 < 0) r0 = 0; if (r1 >= m->rows) r1 = m->rows - 1; }

    for (int r = r0; r <= r1; r++) {
        int cy = m->wrap_y ? fmod_i(r, m->rows) : r;
        for (int c = c0; c <= c1; c++) {
            int cx = m->wrap_x ? fmod_i(c, m->cols) : c;
            int t = m->cells[cy * m->cols + cx];
            int masked = m->masked;
            if (masked && m->tile_kind && t < ntiles) {
                if (m->tile_kind[t] == TILE_EMPTY) continue;
                masked = m->tile_kind[t] == TILE_MIXED;
            }
            gfc_blit_part(m->sheet, (t % per_row) * m->tw, (t / per_row) * m->th, m->tw, m->th,
                          ox + c * m->tw, oy + r * m->th, masked);
        }
    }
}

int gfc_tiled_load(GfcTiledLayer *m, const char *filename)
{
    long need = (long)m->cols * m->rows;
    long n = gfc_load(filename, m->cells, need);
    if (n < 0) return GFC_ERR_FILE;
    return n == need ? GFC_OK : GFC_ERR_FORMAT;
}

int gfc_tile_solid(const GfcTiledLayer *m, int px, int py, int solid)
{
    int lx = px - m->layer.x, ly = py - m->layer.y;
    if (lx < 0 || ly < 0 || lx >= m->layer.width || ly >= m->layer.height) return 1;
    return m->cells[(ly / m->th) * m->cols + lx / m->tw] > solid;
}

/* Does the box (map pixels) touch a tile above 'solid'? Outside the map counts as solid. */
int gfc_box_solid(const GfcTiledLayer *m, int x, int y, int w, int h, int solid)
{
    if (x < 0 || y < 0 || x + w > m->layer.width || y + h > m->layer.height) return 1;
    int c0 = x / m->tw, c1 = (x + w - 1) / m->tw, r1 = (y + h - 1) / m->th;
    for (int r = y / m->th; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (m->cells[r * m->cols + c] > solid) return 1;
    return 0;
}

/* ======================= bodies ======================= */

#define STEP_MAX GFC_FX(8)                   /* moves in steps of at most 8 px: no tunnelling */

static int body_solid(const GfcBody *b, const GfcTiledLayer *m, int solid, GfcFixed x, GfcFixed y)
{
    return gfc_box_solid(m, GFC_FX_TO_INT(x), GFC_FX_TO_INT(y), b->w, b->h, solid);
}

/* Moves along one axis by d; on a wall, stops right in front of it and returns the side hit. */
static int body_axis(GfcBody *b, const GfcTiledLayer *m, int solid, GfcFixed d, int horiz)
{
    GfcFixed *p = horiz ? &b->x : &b->y;
    while (d) {
        GfcFixed s = d > STEP_MAX ? STEP_MAX : d < -STEP_MAX ? -STEP_MAX : d;
        GfcFixed np = *p + s;
        if (!body_solid(b, m, solid, horiz ? np : b->x, horiz ? b->y : np)) { *p = np; d -= s; continue; }
        int dir = s > 0 ? 1 : -1;                    /* blocked: go pixel by pixel up to the wall */
        *p = GFC_FX_FROM_INT(GFC_FX_TO_INT(*p));
        for (int i = 0; i < 9; i++) {
            GfcFixed q = *p + GFC_FX_FROM_INT(dir);
            if (body_solid(b, m, solid, horiz ? q : b->x, horiz ? b->y : q)) break;
            *p = q;
        }
        return horiz ? (dir > 0 ? GFC_HIT_RIGHT : GFC_HIT_LEFT) : (dir > 0 ? GFC_HIT_BOTTOM : GFC_HIT_TOP);
    }
    return 0;
}

/* Moves by the velocity over dt seconds, first x then y, and stops at solid tiles.
 * Returns the sides that hit something (GFC_HIT_...). The velocity is left alone: the game
 * decides whether to stop, bounce or slide. */
int gfc_body_move(GfcBody *b, const GfcTiledLayer *map, int solid, GfcFixed dt)
{
    return body_axis(b, map, solid, gfc_fx_mul(b->vx, dt), 1) |
           body_axis(b, map, solid, gfc_fx_mul(b->vy, dt), 0);
}

int gfc_body_on_ground(const GfcBody *b, const GfcTiledLayer *map, int solid)
{
    return body_solid(b, map, solid, b->x, b->y + GFC_FX_ONE);
}

/* Pushes p by d along one axis if that does not put it into a wall; returns what it moved. */
static GfcFixed body_push(GfcBody *p, const GfcTiledLayer *m, int solid, GfcFixed d, int horiz)
{
    GfcFixed x = p->x + (horiz ? d : 0), y = p->y + (horiz ? 0 : d);
    if (m && body_solid(p, m, solid, x, y)) return 0;
    p->x = x; p->y = y;
    return d;
}

/* If the two boxes overlap: pushes them apart along the axis of least overlap and bounces
 * them like billiard balls on that axis (elastic, by mass; mass 0 = immovable). The map
 * (may be NULL) keeps them out of walls. Returns 1 if they touched. */
int gfc_body_bounce(GfcBody *a, GfcBody *b, const GfcTiledLayer *map, int solid)
{
    if (!a->mass && !b->mass) return 0;
    GfcFixed ax1 = a->x + GFC_FX_FROM_INT(a->w), ay1 = a->y + GFC_FX_FROM_INT(a->h);
    GfcFixed bx1 = b->x + GFC_FX_FROM_INT(b->w), by1 = b->y + GFC_FX_FROM_INT(b->h);
    GfcFixed ox = (ax1 < bx1 ? ax1 : bx1) - (a->x > b->x ? a->x : b->x);
    GfcFixed oy = (ay1 < by1 ? ay1 : by1) - (a->y > b->y ? a->y : b->y);
    if (ox <= 0 || oy <= 0) return 0;

    int horiz = ox < oy;
    GfcFixed over = horiz ? ox : oy;
    int sign = horiz ? (a->x + ax1 < b->x + bx1 ? -1 : 1) : (a->y + ay1 < b->y + by1 ? -1 : 1);  /* a's way out */

    /* separate: each by half, or all of it by the one that can move */
    GfcFixed share_a = !a->mass ? 0 : !b->mass ? over : over / 2;
    GfcFixed moved = body_push(a, map, solid, sign * share_a, horiz) * sign;
    body_push(b, map, solid, -sign * (over - moved), horiz);

    /* bounce: only if they move towards each other */
    GfcFixed *va = horiz ? &a->vx : &a->vy, *vb = horiz ? &b->vx : &b->vy;
    if ((long long)(*va - *vb) * sign >= 0) return 1;
    if (!a->mass)      *vb = 2 * *va - *vb;
    else if (!b->mass) *va = 2 * *vb - *va;
    else {
        long long ma = a->mass, mb = b->mass, ua = *va, ub = *vb;
        *va = (GfcFixed)(((ma - mb) * ua + 2 * mb * ub) / (ma + mb));
        *vb = (GfcFixed)(((mb - ma) * ub + 2 * ma * ua) / (ma + mb));
    }
    return 1;
}

/* ======================= layer manager ======================= */

void gfc_layers_init(GfcLayerManager *lm) { lm->count = 0; }

int gfc_layers_add(GfcLayerManager *lm, GfcLayer *l)
{
    if (lm->count >= GFC_MAX_LAYERS) return GFC_ERR_FULL;
    lm->layers[lm->count++] = l;
    return GFC_OK;
}

void gfc_layers_remove(GfcLayerManager *lm, GfcLayer *l)
{
    for (int i = 0; i < lm->count; i++)
        if (lm->layers[i] == l) {
            memmove(&lm->layers[i], &lm->layers[i + 1], (lm->count - i - 1) * sizeof l);
            lm->count--;
            return;
        }
}

void gfc_layers_tick(GfcLayerManager *lm, int ms)
{
    for (int i = 0; i < lm->count; i++)
        if (lm->layers[i]->tick) lm->layers[i]->tick(lm->layers[i], ms);
}

void gfc_layers_draw(GfcLayerManager *lm)
{
    /* insertion sort by z (stable, lists are short and nearly sorted) */
    for (int i = 1; i < lm->count; i++) {
        GfcLayer *l = lm->layers[i];
        int j = i - 1;
        while (j >= 0 && lm->layers[j]->z > l->z) { lm->layers[j + 1] = lm->layers[j]; j--; }
        lm->layers[j + 1] = l;
    }
    for (int i = 0; i < lm->count; i++)
        if (lm->layers[i]->visible && lm->layers[i]->draw) lm->layers[i]->draw(lm->layers[i]);
}
