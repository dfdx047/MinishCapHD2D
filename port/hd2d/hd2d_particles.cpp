// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_particles.cpp — Fixed-pool zero-allocation HD 2D VFX particle system.
 *
 * Archetypes:
 *   - Overworld / Minish Woods: drifting leaves & glowing bobbing fireflies
 *   - Interiors / Castle: golden floating dust motes crossing sunbeams
 *   - Dungeons / Cave of Flames: rising embers from torches/lava & subtle ash
 *   - Link actions: sword-charge diamond sparks, water-wading ripple rings,
 *     and Minish Portal turquoise magic aura motes
 */

#include "hd2d_particles.h"
#include "hd2d_config.h"
#include "hd2d_world.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

enum ParticleKind {
    PK_LEAF = 0,
    PK_FIREFLY = 1,
    PK_DUST = 2,
    PK_EMBER = 3,
    PK_ASH = 4,
    PK_WATER_RING = 5,
    PK_SWORD_SPARK = 6,
    PK_PORTAL_AURA = 7,
    PK_WIND_STREAK = 8,
};

struct Particle {
    bool alive = false;
    uint8_t kind = PK_DUST;
    float wx = 0.0f; /* world X in logical GBA px */
    float wy = 0.0f; /* world Y in logical GBA px */
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float life = 1.0f;
    float size = 2.0f; /* half-extent in logical GBA px */
    float rot = 0.0f;
    float rot_speed = 0.0f;
    float phase = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

Particle sPool[HD2D_MAX_PARTICLES];
uint32_t sRng = 0x51A7F3C9u;
int sLastArea = -1;
int sLastRoom = -1;
float sAccAmbient = 0.0f;
float sAccEmber = 0.0f;
float sAccSplash = 0.0f;
float sAccSword = 0.0f;
float sAccPortal = 0.0f;
float sAccWind = 0.0f;

float Rand01(void) {
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return (float)(sRng & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float RandRange(float lo, float hi) {
    return lo + (hi - lo) * Rand01();
}

int BudgetForConfig(const Hd2dConfig* cfg) {
    if (cfg && cfg->particle_limit >= 0) {
        return std::min(cfg->particle_limit, HD2D_MAX_PARTICLES);
    }
    const int preset = cfg ? cfg->preset : HD2D_PRESET_MEDIUM;
#ifdef __ANDROID__
    if (preset <= HD2D_PRESET_LOW) return 32;
    if (preset == HD2D_PRESET_MEDIUM) return 64;
    return 128;
#else
    if (preset <= HD2D_PRESET_LOW) return 48;
    if (preset == HD2D_PRESET_MEDIUM) return 96;
    return HD2D_MAX_PARTICLES;
#endif
}

Particle* AllocParticle(int maxBudget) {
    for (int i = 0; i < maxBudget; ++i) {
        if (!sPool[i].alive) {
            return &sPool[i];
        }
    }
    return nullptr;
}

void SpawnAmbientParticle(const Hd2dWorldSnapshot* w, int logW, int logH, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) {
        return;
    }

    const float viewX0 = w->world_scroll_x;
    const float viewY0 = w->world_scroll_y;

    if (w->biome == HD2D_BIOME_FOREST) {
        const bool starSpore = (Rand01() < 0.64f);
        p->alive = true;
        p->age = 0.0f;
        p->phase = RandRange(0.0f, 6.283f);
        if (starSpore) {
            /* ALTTP t02/t08 crisp 4-point pixel-art star spores (✦): cyan-white & golden-lime */
            p->kind = PK_FIREFLY;
            p->wx = viewX0 + RandRange(8.0f, (float)logW - 8.0f);
            p->wy = viewY0 + RandRange(12.0f, (float)logH - 12.0f);
            p->vx = RandRange(-3.2f, 3.2f);
            p->vy = RandRange(-3.8f, 2.2f);
            p->life = RandRange(3.4f, 6.2f);
            p->size = RandRange(2.2f, 3.6f);
            p->rot = 0.0f;
            p->rot_speed = 0.0f;
            if (Rand01() < 0.65f) {
                p->r = 0.84f; p->g = 0.97f; p->b = 1.00f; p->a = 0.92f;
            } else {
                p->r = 0.98f; p->g = 1.00f; p->b = 0.72f; p->a = 0.88f;
            }
        } else {
            p->kind = PK_LEAF;
            p->wx = viewX0 + RandRange(-10.0f, (float)logW + 10.0f);
            p->wy = viewY0 + RandRange(-6.0f, (float)logH * 0.45f);
            p->vx = RandRange(4.0f, 11.0f);
            p->vy = RandRange(7.0f, 13.0f);
            p->life = RandRange(3.5f, 6.0f);
            p->size = RandRange(1.9f, 2.8f);
            p->rot = RandRange(0.0f, 6.283f);
            p->rot_speed = RandRange(-2.6f, 2.6f);
            if (Rand01() < 0.72f) {
                p->r = 0.48f; p->g = 0.84f; p->b = 0.34f;
            } else {
                p->r = 0.88f; p->g = 0.78f; p->b = 0.32f;
            }
            p->a = 0.78f;
        }
        return;
    }

    if (w->biome == HD2D_BIOME_OVERWORLD) {
        p->alive = true;
        p->age = 0.0f;
        p->phase = RandRange(0.0f, 6.283f);
        if (w->night_factor > 0.35f) {
            /* Nighttime glowing golden-emerald fireflies drifting across Hyrule! */
            p->kind = PK_FIREFLY;
            p->wx = viewX0 + RandRange(8.0f, (float)logW - 8.0f);
            p->wy = viewY0 + RandRange(12.0f, (float)logH - 12.0f);
            p->vx = RandRange(-4.5f, 4.5f);
            p->vy = RandRange(-4.0f, 3.0f);
            p->life = RandRange(3.2f, 5.8f);
            p->size = RandRange(2.1f, 3.3f);
            if (Rand01() < 0.65f) {
                p->r = 0.96f; p->g = 1.00f; p->b = 0.52f; p->a = 0.90f;
            } else {
                p->r = 0.64f; p->g = 1.00f; p->b = 0.78f; p->a = 0.85f;
            }
        } else if (w->is_twilight_area) {
            /* Royal Valley twilight wisps/fireflies */
            p->kind = PK_FIREFLY;
            p->wx = viewX0 + RandRange(8.0f, (float)logW - 8.0f);
            p->wy = viewY0 + RandRange(12.0f, (float)logH - 12.0f);
            p->vx = RandRange(-4.0f, 4.0f);
            p->vy = RandRange(-5.0f, 2.0f);
            p->life = RandRange(3.0f, 5.2f);
            p->size = RandRange(1.7f, 2.7f);
            p->r = 0.56f; p->g = 0.84f; p->b = 1.00f; p->a = 0.72f;
        } else if (Rand01() < 0.38f) {
            /* Subtle sunlit drifting leaf */
            p->kind = PK_LEAF;
            p->wx = viewX0 + RandRange(-8.0f, (float)logW + 8.0f);
            p->wy = viewY0 + RandRange(-4.0f, (float)logH * 0.35f);
            p->vx = RandRange(5.0f, 12.0f);
            p->vy = RandRange(6.0f, 11.0f);
            p->life = RandRange(3.4f, 5.5f);
            p->size = RandRange(1.7f, 2.4f);
            p->rot = RandRange(0.0f, 6.283f);
            p->rot_speed = RandRange(-2.4f, 2.4f);
            p->r = 0.54f; p->g = 0.86f; p->b = 0.36f; p->a = 0.72f;
        } else {
            /* Shimmering sunlit golden pollen / dust mote catching diagonal sunbeams */
            p->kind = PK_DUST;
            p->wx = viewX0 + RandRange(8.0f, (float)logW - 8.0f);
            p->wy = viewY0 + RandRange(8.0f, (float)logH - 8.0f);
            p->vx = RandRange(2.2f, 6.2f);
            p->vy = RandRange(-2.6f, 2.2f);
            p->life = RandRange(3.2f, 5.4f);
            p->size = RandRange(1.4f, 2.3f);
            p->r = 1.00f; p->g = 0.95f; p->b = 0.72f; p->a = 0.68f;
        }
        return;
    }

    if (w->biome == HD2D_BIOME_INTERIOR) {
        /* Golden dust motes drifting lazily across sunbeams (DQ III interior feel) */
        p->alive = true;
        p->kind = PK_DUST;
        p->age = 0.0f;
        p->phase = RandRange(0.0f, 6.283f);
        p->wx = viewX0 + RandRange(10.0f, (float)logW - 10.0f);
        p->wy = viewY0 + RandRange(10.0f, (float)logH - 10.0f);
        p->vx = RandRange(1.2f, 3.8f);
        p->vy = RandRange(-2.2f, 1.6f);
        p->life = RandRange(3.5f, 6.2f);
        p->size = RandRange(1.1f, 1.9f);
        p->r = 1.00f; p->g = 0.88f; p->b = 0.56f; p->a = 0.50f;
        return;
    }

    if (w->biome == HD2D_BIOME_LAVA) {
        /* Cave of Flames volcanic ash & warm ambient embers */
        p->alive = true;
        p->age = 0.0f;
        p->phase = RandRange(0.0f, 6.283f);
        const bool hotEmber = (Rand01() < 0.55f);
        p->kind = hotEmber ? PK_EMBER : PK_ASH;
        p->wx = viewX0 + RandRange(6.0f, (float)logW - 6.0f);
        p->wy = viewY0 + RandRange((float)logH * 0.30f, (float)logH + 6.0f);
        p->vx = RandRange(-5.0f, 6.0f);
        p->vy = hotEmber ? RandRange(-18.0f, -9.0f) : RandRange(-8.0f, -3.5f);
        p->life = RandRange(2.2f, 4.2f);
        p->size = hotEmber ? RandRange(1.2f, 2.2f) : RandRange(1.1f, 1.8f);
        if (hotEmber) {
            p->r = 1.00f; p->g = RandRange(0.45f, 0.78f); p->b = 0.14f; p->a = 0.86f;
        } else {
            p->r = 0.55f; p->g = 0.44f; p->b = 0.42f; p->a = 0.38f;
        }
        return;
    }

    /* Dungeon (Deepwood Shrine): subtle twinkling 4-point cyan/silver magic star motes */
    p->alive = true;
    p->kind = PK_FIREFLY;
    p->age = 0.0f;
    p->phase = RandRange(0.0f, 6.283f);
    p->wx = viewX0 + RandRange(8.0f, (float)logW - 8.0f);
    p->wy = viewY0 + RandRange(8.0f, (float)logH - 8.0f);
    p->vx = RandRange(-2.2f, 2.2f);
    p->vy = RandRange(-3.0f, 1.2f);
    p->life = RandRange(3.4f, 5.8f);
    p->size = RandRange(2.0f, 3.2f);
    p->r = 0.80f; p->g = 0.94f; p->b = 1.00f; p->a = 0.68f;
}

void SpawnEmberFromEmitter(float wx, float wy, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) return;
    p->alive = true;
    p->kind = PK_EMBER;
    p->age = 0.0f;
    p->phase = RandRange(0.0f, 6.283f);
    p->wx = wx + RandRange(-4.5f, 4.5f);
    p->wy = wy + RandRange(-3.0f, 2.0f);
    p->vx = RandRange(-4.0f, 4.0f);
    p->vy = RandRange(-19.0f, -10.0f);
    p->life = RandRange(0.95f, 2.10f);
    p->size = RandRange(1.0f, 1.9f);
    p->r = 1.00f; p->g = RandRange(0.52f, 0.86f); p->b = 0.16f; p->a = 0.92f;
}

void SpawnWaterSplash(float wx, float wy, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) return;
    p->alive = true;
    p->kind = PK_WATER_RING;
    p->age = 0.0f;
    p->phase = 0.0f;
    p->wx = wx + RandRange(-3.0f, 3.0f);
    p->wy = wy + RandRange(-1.0f, 2.5f);
    p->vx = 0.0f;
    p->vy = 0.0f;
    p->life = RandRange(0.45f, 0.72f);
    p->size = 2.2f;
    p->r = 0.86f; p->g = 0.97f; p->b = 1.00f; p->a = 0.72f;
}

void SpawnSwordSpark(float wx, float wy, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) return;
    const float ang = RandRange(0.0f, 6.283f);
    const float rad = RandRange(5.0f, 11.0f);
    p->alive = true;
    p->kind = PK_SWORD_SPARK;
    p->age = 0.0f;
    p->phase = ang;
    p->wx = wx + std::cos(ang) * rad;
    p->wy = wy - 5.0f + std::sin(ang) * rad * 0.75f;
    p->vx = std::cos(ang) * 7.0f;
    p->vy = -6.0f + std::sin(ang) * 4.0f;
    p->life = RandRange(0.32f, 0.58f);
    p->size = RandRange(1.6f, 2.6f);
    p->r = 0.55f; p->g = 0.92f; p->b = 1.00f; p->a = 0.92f;
}

void SpawnPortalMote(float wx, float wy, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) return;
    const float ang = RandRange(0.0f, 6.283f);
    const float rad = RandRange(3.0f, 12.0f);
    p->alive = true;
    p->kind = PK_PORTAL_AURA;
    p->age = 0.0f;
    p->phase = ang;
    p->wx = wx + std::cos(ang) * rad;
    p->wy = wy + std::sin(ang) * rad * 0.7f;
    p->vx = -std::sin(ang) * 4.0f;
    p->vy = RandRange(-13.0f, -7.0f);
    p->life = RandRange(1.2f, 2.2f);
    p->size = RandRange(1.5f, 2.4f);
    p->r = 0.34f; p->g = 0.98f; p->b = 0.88f; p->a = 0.85f;
}

void SpawnWindGustParticle(const Hd2dWorldSnapshot* w, int logW, int logH, int budget) {
    Particle* p = AllocParticle(budget);
    if (!p) return;
    const float viewX0 = w->world_scroll_x;
    const float viewY0 = w->world_scroll_y;
    const float spd = 44.0f + w->wind_strength * 42.0f;
    p->alive = true;
    p->age = 0.0f;
    p->phase = RandRange(0.0f, 6.283f);

    if (Rand01() < 0.58f) {
        /* Subtle ground wind streak ribbon gliding in gust direction */
        p->kind = PK_WIND_STREAK;
        p->wx = viewX0 + RandRange(-14.0f, (float)logW * 0.65f);
        p->wy = viewY0 + RandRange(10.0f, (float)logH - 10.0f);
        p->vx = w->wind_dir_x * spd * RandRange(0.85f, 1.25f);
        p->vy = w->wind_dir_y * spd * RandRange(0.85f, 1.25f);
        p->life = RandRange(0.75f, 1.35f);
        p->size = RandRange(8.5f, 14.5f);
        p->rot = std::atan2(p->vy, p->vx);
        p->rot_speed = 0.0f;
        if (w->night_factor > 0.45f) {
            p->r = 0.76f; p->g = 0.88f; p->b = 1.00f; p->a = 0.34f;
        } else {
            p->r = 0.96f; p->g = 0.99f; p->b = 0.92f; p->a = 0.42f;
        }
    } else {
        /* Drifting leaf/petal swept across the map by the wind gust */
        p->kind = PK_LEAF;
        p->wx = viewX0 + RandRange(-12.0f, (float)logW * 0.75f);
        p->wy = viewY0 + RandRange(4.0f, (float)logH - 8.0f);
        p->vx = w->wind_dir_x * spd * RandRange(0.55f, 0.90f);
        p->vy = w->wind_dir_y * spd * RandRange(0.55f, 0.90f) + RandRange(3.0f, 9.0f);
        p->life = RandRange(1.8f, 3.2f);
        p->size = RandRange(1.8f, 2.7f);
        p->rot = RandRange(0.0f, 6.283f);
        p->rot_speed = RandRange(-5.0f, 5.0f);
        if (Rand01() < 0.70f) {
            p->r = 0.46f; p->g = 0.86f; p->b = 0.34f;
        } else {
            p->r = 0.94f; p->g = 0.82f; p->b = 0.34f;
        }
        p->a = 0.84f;
    }
}

} // namespace

extern "C" void Hd2d_Particles_Reset(void) {
    for (auto& p : sPool) {
        p = Particle{};
    }
    sLastArea = -1;
    sLastRoom = -1;
    sAccAmbient = 0.0f;
    sAccEmber = 0.0f;
    sAccSplash = 0.0f;
    sAccSword = 0.0f;
    sAccPortal = 0.0f;
    sAccWind = 0.0f;
}

extern "C" int Hd2d_Particles_UpdateAndBuild(const Hd2dWorldSnapshot* world, const Hd2dConfig* cfg, int logical_w,
                                             int logical_h, float dt_sec, Hd2dParticleVertex* out_verts,
                                             int* out_active_count) {
    if (out_active_count) {
        *out_active_count = 0;
    }
    if (!world || !cfg || !out_verts || !world->is_gameplay || world->is_clean_interior || !cfg->particles_enabled ||
        cfg->particle_density <= 0.01f || world->effect_weight <= 0.01f) {
        return 0;
    }

    if (dt_sec <= 0.0f || dt_sec > 0.1f) {
        dt_sec = 1.0f / 60.0f;
    }

    if (world->area_id != sLastArea || world->room_id != sLastRoom) {
        for (auto& p : sPool) {
            p = Particle{};
        }
        sLastArea = world->area_id;
        sLastRoom = world->room_id;
        /* Pre-seed a few ambient particles immediately so rooms never feel empty on entry. */
        const int budget = BudgetForConfig(cfg);
        const int preSeed = std::min(budget / 4, (int)(12.0f * cfg->particle_density));
        for (int i = 0; i < preSeed; ++i) {
            SpawnAmbientParticle(world, logical_w, logical_h, budget);
            if (sPool[i].alive) {
                sPool[i].age = RandRange(0.2f, sPool[i].life * 0.65f);
            }
        }
    }

    const int budget = BudgetForConfig(cfg);
    const float dens = cfg->particle_density;

    /* 1. Spawn ambient biome particles */
    float ambientRate = 8.5f;
    if (world->biome == HD2D_BIOME_FOREST) ambientRate = 11.0f;
    else if (world->biome == HD2D_BIOME_INTERIOR) ambientRate = 6.5f;
    else if (world->biome == HD2D_BIOME_LAVA) ambientRate = 10.5f;
    else if (world->biome == HD2D_BIOME_DUNGEON) ambientRate = 5.0f;
    else if (world->is_twilight_area) ambientRate = 7.0f;

    sAccAmbient += dt_sec * ambientRate * dens;
    while (sAccAmbient >= 1.0f) {
        sAccAmbient -= 1.0f;
        SpawnAmbientParticle(world, logical_w, logical_h, budget);
    }

    /* 1b. Intermittent Wind Gust streaks & wind-swept leaves (overworld gusts only!) */
    if (world->wind_strength > 0.12f) {
        sAccWind += dt_sec * (7.5f + world->wind_strength * 14.0f) * dens;
        while (sAccWind >= 1.0f) {
            sAccWind -= 1.0f;
            SpawnWindGustParticle(world, logical_w, logical_h, budget);
        }
    }

    /* 2. Spawn embers from active torches, fireplaces, lantern, lava clusters */
    if (world->ember_emitter_count > 0) {
        const float emberRate = std::min(20.0f, (float)world->ember_emitter_count * 2.8f) * dens;
        sAccEmber += dt_sec * emberRate;
        while (sAccEmber >= 1.0f) {
            sAccEmber -= 1.0f;
            int idx = (int)(Rand01() * (float)world->ember_emitter_count);
            if (idx >= world->ember_emitter_count) idx = world->ember_emitter_count - 1;
            SpawnEmberFromEmitter(world->ember_emitters[idx][0], world->ember_emitters[idx][1], budget);
        }
    }

    /* 3. Spawn Minish Portal magic aura motes */
    if (world->portal_emitter_count > 0) {
        sAccPortal += dt_sec * (float)world->portal_emitter_count * 4.5f * dens;
        while (sAccPortal >= 1.0f) {
            sAccPortal -= 1.0f;
            int idx = (int)(Rand01() * (float)world->portal_emitter_count);
            if (idx >= world->portal_emitter_count) idx = world->portal_emitter_count - 1;
            SpawnPortalMote(world->portal_emitters[idx][0], world->portal_emitters[idx][1], budget);
        }
    }

    /* 4. Link gameplay action VFX (water splash ripples & sword charge sparks) */
    if (world->player_valid) {
        if (world->player_wading_water && world->player_moving) {
            sAccSplash += dt_sec * 8.0f * dens;
            while (sAccSplash >= 1.0f) {
                sAccSplash -= 1.0f;
                SpawnWaterSplash(world->player_world_x, world->player_world_y, budget);
            }
        }
        if (world->player_charging_sword) {
            sAccSword += dt_sec * 18.0f * dens;
            while (sAccSword >= 1.0f) {
                sAccSword -= 1.0f;
                SpawnSwordSpark(world->player_world_x, world->player_world_y, budget);
            }
        }
    }

    /* 5. Integrate particles & emit NDC quad vertices */
    int vertCount = 0;
    int activeCount = 0;
    const float invW = 1.0f / (float)std::max(1, logical_w);
    const float invH = 1.0f / (float)std::max(1, logical_h);

    for (int i = 0; i < budget; ++i) {
        Particle& p = sPool[i];
        if (!p.alive) {
            continue;
        }
        p.age += dt_sec;
        if (p.age >= p.life) {
            p.alive = false;
            continue;
        }

        const float lifeFrac = p.age / p.life;
        float swayX = 0.0f;
        float swayY = 0.0f;
        float size = p.size;
        float shapeType = 0.0f;

        if (p.kind == PK_LEAF) {
            swayX = std::sin(p.age * 2.4f + p.phase) * 9.0f + world->wind_dir_x * world->wind_strength * 28.0f;
            swayY = world->wind_dir_y * world->wind_strength * 18.0f;
            p.rot += (p.rot_speed + world->wind_strength * 1.8f) * dt_sec;
            shapeType = 1.0f;
        } else if (p.kind == PK_WIND_STREAK) {
            swayY = std::sin(p.age * 6.5f + p.phase) * 5.0f;
            shapeType = 4.0f;
        } else if (p.kind == PK_FIREFLY) {
            swayX = std::sin(p.age * 1.9f + p.phase) * 5.5f;
            swayY = std::cos(p.age * 2.3f + p.phase * 1.3f) * 4.2f;
            shapeType = 3.0f; /* Crisp 4-point pixel-art star (✦) matching ALTTP t02/t08 */
        } else if (p.kind == PK_EMBER) {
            swayX = std::sin(p.age * 5.2f + p.phase) * 5.0f;
            size = p.size * (1.0f - lifeFrac * 0.45f);
            shapeType = 0.0f;
        } else if (p.kind == PK_WATER_RING) {
            size = p.size + lifeFrac * 5.8f;
            shapeType = 2.0f;
        } else if (p.kind == PK_SWORD_SPARK || p.kind == PK_PORTAL_AURA) {
            swayX = std::sin(p.age * 4.5f + p.phase) * 3.5f;
            shapeType = 3.0f;
        } else {
            swayX = std::sin(p.age * 1.3f + p.phase) * 3.0f;
            shapeType = 0.0f;
        }

        p.wx += (p.vx + swayX * 0.35f) * dt_sec;
        p.wy += (p.vy + swayY * 0.35f) * dt_sec;

        /* Convert world position to logical screen position */
        const float sx = p.wx - world->world_scroll_x;
        const float sy = p.wy - world->world_scroll_y;
        if (sx < -12.0f || sx > (float)logical_w + 12.0f || sy < -12.0f || sy > (float)logical_h + 12.0f) {
            continue;
        }

        /* Smooth fade-in and fade-out envelope (plus gentle firefly twinkle) */
        float env = std::min(lifeFrac * 5.0f, 1.0f) * std::min((1.0f - lifeFrac) * 3.0f, 1.0f);
        if (p.kind == PK_FIREFLY) {
            env *= (0.55f + 0.45f * std::sin(p.age * 4.8f + p.phase));
        }
        const float alpha = p.a * env;
        if (alpha <= 0.01f) {
            continue;
        }

        activeCount++;

        /* Build rotated quad in NDC space (matching hd2d_quad.vert Y-up convention) */
        const float c = std::cos(p.rot);
        const float s = std::sin(p.rot);
        const float corners[4][2] = {
            { -1.0f, -1.0f },
            {  1.0f, -1.0f },
            { -1.0f,  1.0f },
            {  1.0f,  1.0f },
        };
        float ndc[4][2];
        for (int k = 0; k < 4; ++k) {
            const float rx = (corners[k][0] * c - corners[k][1] * s) * size;
            const float ry = (corners[k][0] * s + corners[k][1] * c) * size;
            const float uvx = (sx + rx) * invW;
            const float uvy = (sy + ry) * invH;
            ndc[k][0] = uvx * 2.0f - 1.0f;
            ndc[k][1] = 1.0f - uvy * 2.0f;
        }

        const int triIdx[6] = { 0, 1, 2, 2, 1, 3 };
        for (int t = 0; t < 6; ++t) {
            const int ci = triIdx[t];
            Hd2dParticleVertex& v = out_verts[vertCount++];
            v.ndc_x = ndc[ci][0];
            v.ndc_y = ndc[ci][1];
            v.local_u = corners[ci][0];
            v.local_v = corners[ci][1];
            v.r = p.r;
            v.g = p.g;
            v.b = p.b;
            v.a = alpha;
            v.shape_type = shapeType;
            v.phase = p.phase;
        }
    }

    if (out_active_count) {
        *out_active_count = activeCount;
    }
    return vertCount;
}
