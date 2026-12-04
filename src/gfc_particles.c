/* GFC.VGA - particle system, modelled on GFC.XNA's ParticleSystem.
 * Each particle is one pixel with position, velocity, gravity and drag, bounces off
 * solid tiles, and walks the palette from a hot to a cold colour index. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gfc.h"

#define DRAG   1.5f      /* speed lost per second (fraction) */
#define BOUNCE 0.4f      /* speed kept after hitting a tile */

struct GfcParticle {
    float x, y, vx, vy;  /* pixels, pixels per second */
    float age, life, gravity;
    unsigned char hot, cold, alive;
};

static float frand(void) { return (float)rand() / (float)RAND_MAX; }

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

void gfc_particles_emit(GfcParticles *p, float x, float y, float vx, float vy,
                        float spread, int count, float life, float gravity,
                        unsigned char hot, unsigned char cold)
{
    for (int i = 0; i < count; i++) {
        float a = (frand() * 2 - 1) * spread;
        float s = 0.5f + 0.5f * frand();
        float c = cosf(a), sn = sinf(a);
        struct GfcParticle *q = &p->slots[p->next];
        q->x = x;
        q->y = y;
        q->vx = (vx * c - vy * sn) * s;
        q->vy = (vx * sn + vy * c) * s;
        q->age = 0;
        q->life = life * (0.6f + 0.4f * frand());
        q->gravity = gravity;
        q->hot = hot;
        q->cold = cold;
        q->alive = 1;
        p->next = (p->next + 1) % p->max;
    }
}

static int solid_at(const GfcParticles *p, float x, float y)
{
    return p->map && gfc_tile_solid(p->map, (int)x, (int)y, p->solid);
}

void gfc_particles_update(GfcParticles *p, float dt)
{
    float drag = 1.0f - DRAG * dt;
    if (drag < 0) drag = 0;
    for (int i = 0; i < p->max; i++) {
        struct GfcParticle *q = &p->slots[i];
        if (!q->alive) continue;
        q->age += dt;
        if (q->age >= q->life) { q->alive = 0; continue; }

        q->vy += q->gravity * dt;
        q->vx *= drag;
        q->vy *= drag;

        float nx = q->x + q->vx * dt;
        if (solid_at(p, nx, q->y)) q->vx = -q->vx * BOUNCE; else q->x = nx;
        float ny = q->y + q->vy * dt;
        if (solid_at(p, q->x, ny)) q->vy = -q->vy * BOUNCE; else q->y = ny;
    }
}

void gfc_particles_draw(GfcParticles *p)
{
    for (int i = 0; i < p->max; i++) {
        struct GfcParticle *q = &p->slots[i];
        if (!q->alive) continue;
        int c = q->hot + (int)((q->cold - q->hot) * (q->age / q->life));
        gfc_pixel((int)q->x, (int)q->y, (unsigned char)c);
    }
}

int gfc_particles_alive(const GfcParticles *p)
{
    int n = 0;
    for (int i = 0; i < p->max; i++) n += p->slots[i].alive;
    return n;
}
