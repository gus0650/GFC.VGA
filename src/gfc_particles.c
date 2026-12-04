/* GFC.VGA - particle system, modelled on GFC.XNA's ParticleSystem.
 * Each particle is one pixel with position, velocity, gravity and drag, bounces off
 * solid tiles, and walks the palette from a hot to a cold colour index.
 * All maths is 16.16 fixed point, so no FPU is needed.
 * With a map, positions are map coordinates (0,0 = the map's top left corner), so particles
 * scroll with the map; drawing adds the map's current layer position. Without a map they
 * are screen coordinates. */
#include <stdlib.h>
#include <string.h>
#include "gfc.h"

#define DRAG   GFC_FX(1.5)     /* speed lost per second (fraction) */
#define BOUNCE GFC_FX(0.4)     /* speed kept after hitting a tile */

struct GfcParticle {
    GfcFixed x, y, vx, vy;     /* pixels, pixels per second */
    GfcFixed age, life, gravity;
    unsigned char hot, cold, alive;
};

/* sin(2 * pi * i / 256) in 16.16; cos(i) = sin(i + 64) */
static const GfcFixed SIN_TAB[256] = {
    0, 1608, 3216, 4821, 6424, 8022, 9616, 11204,
    12785, 14359, 15924, 17479, 19024, 20557, 22078, 23586,
    25080, 26558, 28020, 29466, 30893, 32303, 33692, 35062,
    36410, 37736, 39040, 40320, 41576, 42806, 44011, 45190,
    46341, 47464, 48559, 49624, 50660, 51665, 52639, 53581,
    54491, 55368, 56212, 57022, 57798, 58538, 59244, 59914,
    60547, 61145, 61705, 62228, 62714, 63162, 63572, 63944,
    64277, 64571, 64827, 65043, 65220, 65358, 65457, 65516,
    65536, 65516, 65457, 65358, 65220, 65043, 64827, 64571,
    64277, 63944, 63572, 63162, 62714, 62228, 61705, 61145,
    60547, 59914, 59244, 58538, 57798, 57022, 56212, 55368,
    54491, 53581, 52639, 51665, 50660, 49624, 48559, 47464,
    46341, 45190, 44011, 42806, 41576, 40320, 39040, 37736,
    36410, 35062, 33692, 32303, 30893, 29466, 28020, 26558,
    25080, 23586, 22078, 20557, 19024, 17479, 15924, 14359,
    12785, 11204, 9616, 8022, 6424, 4821, 3216, 1608,
    0, -1608, -3216, -4821, -6424, -8022, -9616, -11204,
    -12785, -14359, -15924, -17479, -19024, -20557, -22078, -23586,
    -25080, -26558, -28020, -29466, -30893, -32303, -33692, -35062,
    -36410, -37736, -39040, -40320, -41576, -42806, -44011, -45190,
    -46341, -47464, -48559, -49624, -50660, -51665, -52639, -53581,
    -54491, -55368, -56212, -57022, -57798, -58538, -59244, -59914,
    -60547, -61145, -61705, -62228, -62714, -63162, -63572, -63944,
    -64277, -64571, -64827, -65043, -65220, -65358, -65457, -65516,
    -65536, -65516, -65457, -65358, -65220, -65043, -64827, -64571,
    -64277, -63944, -63572, -63162, -62714, -62228, -61705, -61145,
    -60547, -59914, -59244, -58538, -57798, -57022, -56212, -55368,
    -54491, -53581, -52639, -51665, -50660, -49624, -48559, -47464,
    -46341, -45190, -44011, -42806, -41576, -40320, -39040, -37736,
    -36410, -35062, -33692, -32303, -30893, -29466, -28020, -26558,
    -25080, -23586, -22078, -20557, -19024, -17479, -15924, -14359,
    -12785, -11204, -9616, -8022, -6424, -4821, -3216, -1608,
};

/* random value from 0 to just under 1 */
static GfcFixed frand(void) { return (GfcFixed)(rand() & 0xFFFF); }

int gfc_particles_init(GfcParticles *p, const GfcTiledLayer *map, int solid, int max)
{
    p->map = map;
    p->solid = solid;
    p->max = max;
    p->next = 0;
    p->slots = calloc((size_t)max, sizeof *p->slots);
    return p->slots ? GFC_OK : GFC_ERR_MEMORY;
}

void gfc_particles_free(GfcParticles *p)
{
    free(p->slots);
    p->slots = NULL;
}

void gfc_particles_clear(GfcParticles *p) { memset(p->slots, 0, (size_t)p->max * sizeof *p->slots); }

void gfc_particles_emit(GfcParticles *p, GfcFixed x, GfcFixed y, GfcFixed vx, GfcFixed vy,
                        GfcFixed spread, int count, GfcFixed life, GfcFixed gravity,
                        unsigned char hot, unsigned char cold)
{
    for (int i = 0; i < count; i++) {
        GfcFixed a = gfc_fx_mul(frand() * 2 - GFC_FX_ONE, spread);            /* -spread .. +spread */
        int idx = GFC_FX_TO_INT(gfc_fx_mul(a, GFC_FX(256 / 6.283185307))) & 255;
        GfcFixed sn = SIN_TAB[idx], c = SIN_TAB[(idx + 64) & 255];
        GfcFixed s = GFC_FX(0.5) + frand() / 2;                                 /* 50 .. 100 % speed */
        struct GfcParticle *q = &p->slots[p->next];
        q->x = x;
        q->y = y;
        q->vx = gfc_fx_mul(gfc_fx_mul(vx, c) - gfc_fx_mul(vy, sn), s);
        q->vy = gfc_fx_mul(gfc_fx_mul(vx, sn) + gfc_fx_mul(vy, c), s);
        q->age = 0;
        q->life = gfc_fx_mul(life, GFC_FX(0.6) + gfc_fx_mul(GFC_FX(0.4), frand()));
        q->gravity = gravity;
        q->hot = hot;
        q->cold = cold;
        q->alive = 1;
        p->next = (p->next + 1) % p->max;
    }
}

static int solid_at(const GfcParticles *p, GfcFixed x, GfcFixed y)
{
    return p->map && gfc_tile_solid(p->map, GFC_FX_TO_INT(x) + p->map->layer.x,
                                     GFC_FX_TO_INT(y) + p->map->layer.y, p->solid);
}

void gfc_particles_update(GfcParticles *p, GfcFixed dt)
{
    GfcFixed drag = GFC_FX_ONE - gfc_fx_mul(DRAG, dt);
    if (drag < 0) drag = 0;
    for (int i = 0; i < p->max; i++) {
        struct GfcParticle *q = &p->slots[i];
        if (!q->alive) continue;
        q->age += dt;
        if (q->age >= q->life) { q->alive = 0; continue; }

        q->vy += gfc_fx_mul(q->gravity, dt);
        q->vx = gfc_fx_mul(q->vx, drag);
        q->vy = gfc_fx_mul(q->vy, drag);

        GfcFixed nx = q->x + gfc_fx_mul(q->vx, dt);
        if (solid_at(p, nx, q->y)) q->vx = -gfc_fx_mul(q->vx, BOUNCE); else q->x = nx;
        GfcFixed ny = q->y + gfc_fx_mul(q->vy, dt);
        if (solid_at(p, q->x, ny)) q->vy = -gfc_fx_mul(q->vy, BOUNCE); else q->y = ny;
    }
}

void gfc_particles_draw(GfcParticles *p)
{
    int ox = p->map ? p->map->layer.x : 0, oy = p->map ? p->map->layer.y : 0;
    for (int i = 0; i < p->max; i++) {
        struct GfcParticle *q = &p->slots[i];
        if (!q->alive) continue;
        int c = q->hot + (q->cold - q->hot) * (int)(q->age >> 8) / (int)((q->life >> 8) | 1);   /* 32-bit maths */
        gfc_pixel(GFC_FX_TO_INT(q->x) + ox, GFC_FX_TO_INT(q->y) + oy, (unsigned char)c);
    }
}

int gfc_particles_alive(const GfcParticles *p)
{
    int n = 0;
    for (int i = 0; i < p->max; i++) n += p->slots[i].alive;
    return n;
}
