// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_world.cpp — Read-only C-struct collector for the HD-2D pipeline.
 *
 * Strictly read-only access to game globals (gMain, gRoomControls, gArea,
 * gAreaMetadata, gPlayerEntity, gPlayerState, gEntityLists[0..8], gMapBottom,
 * gMapTop, gFadeControl, gScreen, gPortVoxelOamTags). Zero game-state mutation.
 */

#include "hd2d_world.h"
#include "hd2d_config.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

extern "C" {
#define this this_ptr
#include "global.h"
#include "area.h"
#include "effects.h"
#include "enemy.h"
#include "entity.h"
#include "fade.h"
#include "game.h"
#include "item_ids.h"
#include "main.h"
#include "map.h"
#include "object.h"
#include "player.h"
#include "projectile.h"
#include "room.h"
#include "screen.h"
#include "tileMap.h"
#include "tiles.h"
#undef this
#include "port_gba_mem.h"
#include "port_voxel.h"
}

namespace {

struct SmoothBiomeState {
    bool initialized = false;
    float ambient[3] = { 0.80f, 0.82f, 0.86f };
    float sun_dir[3] = { -0.44f, -0.58f, 0.68f };
    float sun_rgb[3] = { 0.34f, 0.30f, 0.21f };
    float shadow_tint[3] = { 0.60f, 0.69f, 0.88f };
    float darkness = 0.0f;
    float vignette = 0.05f;
    float bloom_threshold = 0.98f;
    float bloom_knee = 0.22f;
    float god_rays_opacity = 0.04f;
    float fog_opacity = 0.02f;
    float fog_rgb[3] = { 0.86f, 0.92f, 1.00f };
    float cast_shadow_opacity = 0.34f;
    float micro_tex_amp = 0.055f;
    float contact_ao_amp = 0.32f;
    float time_sec = 0.0f;
};

SmoothBiomeState sSmooth;

/* Intermittent Gusting Wind State Machine (Overworld only). */
enum WindPhaseState {
    WIND_CALM = 0,
    WIND_RAMP_IN = 1,
    WIND_GUST = 2,
    WIND_FADE_OUT = 3,
};

struct WindController {
    WindPhaseState state = WIND_CALM;
    float timer = 4.5f;     /* Initial calm before first gentle gust (~4.5s) */
    float duration = 4.5f;
    float peak = 0.90f;
    float angleRad = -0.34f; /* WSW -> ENE breeze */
    float phase = 0.0f;
    uint32_t rng = 0x7A3D19E5u;
};

WindController sWind;

struct DayNightClockState {
    bool initialized = false;
    float hour = 10.5f;
    float saveAccumSec = 0.0f;
};

DayNightClockState sClock;

float WindRand01(void) {
    sWind.rng ^= sWind.rng << 13;
    sWind.rng ^= sWind.rng >> 17;
    sWind.rng ^= sWind.rng << 5;
    return (float)(sWind.rng & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float Smoothstep01(float x) {
    x = std::max(0.0f, std::min(1.0f, x));
    return x * x * (3.0f - 2.0f * x);
}

void UpdateWindController(float dt_sec, bool outdoor, const Hd2dConfig* cfg, Hd2dWorldSnapshot* out) {
    if (!cfg || !cfg->wind_enabled || !outdoor) {
        out->wind_strength = 0.0f;
        out->wind_dir_x = 0.94f;
        out->wind_dir_y = -0.34f;
        out->wind_phase = sWind.phase;
        return;
    }

    const float intMul = (cfg->wind_intensity <= 0) ? 0.55f : (cfg->wind_intensity >= 2 ? 1.45f : 1.00f);
    sWind.timer -= dt_sec;
    if (sWind.timer <= 0.0f) {
        switch (sWind.state) {
            case WIND_CALM:
                sWind.state = WIND_RAMP_IN;
                sWind.duration = 1.2f;
                sWind.timer = sWind.duration;
                sWind.peak = 0.72f + 0.34f * WindRand01();
                sWind.angleRad = -0.34f + (WindRand01() - 0.5f) * 0.55f;
                break;
            case WIND_RAMP_IN:
                sWind.state = WIND_GUST;
                sWind.duration = 2.5f + 3.0f * WindRand01(); /* 2.5s .. 5.5s gust */
                sWind.timer = sWind.duration;
                break;
            case WIND_GUST:
                sWind.state = WIND_FADE_OUT;
                sWind.duration = 1.8f;
                sWind.timer = sWind.duration;
                break;
            case WIND_FADE_OUT:
            default:
                sWind.state = WIND_CALM;
                sWind.duration = 8.0f + 14.0f * WindRand01(); /* 8s .. 22s calm */
                sWind.timer = sWind.duration;
                break;
        }
    }

    const float prog = (sWind.duration > 1e-4f) ? (1.0f - std::max(0.0f, sWind.timer) / sWind.duration) : 1.0f;
    float env = 0.0f;
    if (sWind.state == WIND_RAMP_IN) {
        env = Smoothstep01(prog) * sWind.peak;
    } else if (sWind.state == WIND_GUST) {
        const float wave = 0.80f + 0.20f * std::sin(sSmooth.time_sec * 2.6f) * std::cos(sSmooth.time_sec * 1.45f);
        env = sWind.peak * wave;
    } else if (sWind.state == WIND_FADE_OUT) {
        env = (1.0f - Smoothstep01(prog)) * sWind.peak;
    }

    const float str = env * intMul;
    sWind.phase += dt_sec * (1.2f + str * 4.4f);
    out->wind_strength = str;
    out->wind_dir_x = std::cos(sWind.angleRad);
    out->wind_dir_y = std::sin(sWind.angleRad);
    out->wind_phase = sWind.phase;
}

struct DayKeyFrame {
    float hour;
    float azDeg;
    float elDeg;
    float sun[3];
    float amb[3];
    float shad[3];
    float fog[3];
    float night;
};

void EvaluateDayNightCycle(float dt_sec, bool outdoor, const Hd2dConfig* cfg, Hd2dWorldSnapshot* out) {
    if (!sClock.initialized) {
        sClock.hour = (cfg && cfg->day_night_hour >= 0.0f && cfg->day_night_hour < 24.0f) ? cfg->day_night_hour : 10.5f;
        sClock.initialized = true;
    }
    const bool enabled = (cfg && cfg->day_night_enabled);
    const int mode = cfg ? cfg->day_night_mode : 0;

    if (enabled) {
        if (mode == 3) {
            /* Real system clock */
            std::time_t now = std::time(nullptr);
            std::tm localTm{};
#if defined(_WIN32)
            localtime_s(&localTm, &now);
#else
            localtime_r(&now, &localTm);
#endif
            sClock.hour = (float)localTm.tm_hour + (float)localTm.tm_min / 60.0f + (float)localTm.tm_sec / 3600.0f;
        } else if (mode == 4) {
            /* Fixed user-selected hour */
            sClock.hour = std::fmod(std::max(0.0f, cfg->day_night_hour), 24.0f);
        } else {
            /* Continuous cycle: 0 = 24 min (default), 1 = 12 min, 2 = 48 min */
            const float dayRealSecs = (mode == 1) ? (12.0f * 60.0f) : (mode == 2 ? (48.0f * 60.0f) : (24.0f * 60.0f));
            sClock.hour = std::fmod(sClock.hour + dt_sec * (24.0f / dayRealSecs), 24.0f);
            sClock.saveAccumSec += dt_sec;
            if (sClock.saveAccumSec >= 15.0f) {
                sClock.saveAccumSec = 0.0f;
                Hd2dConfig* mut = Hd2d_Config_GetMutable();
                if (mut && mut->day_night_mode != 4) {
                    mut->day_night_hour = sClock.hour;
                }
            }
        }
    }

    out->game_hour = sClock.hour;
    out->day_night_active = enabled && (outdoor || out->biome == HD2D_BIOME_INTERIOR) && !out->is_twilight_area;

    /* 6-phase continuous spline keyframes wrapping 0..24h seamlessly (zero jumps!).
     * Midnight/Night stays 100% playable with luminous silver-blue moonlight + vivid point lights! */
    static const DayKeyFrame kKeys[] = {
        /* 00:00 Midnight (Silver-blue moonlight, crisp shadows, 100% legible) */
        {  0.0f,  95.0f, 44.0f, { 0.25f, 0.34f, 0.52f }, { 0.33f, 0.43f, 0.64f }, { 0.26f, 0.34f, 0.56f }, { 0.18f, 0.27f, 0.45f }, 1.00f },
        /* 04:30 Pre-Dawn */
        {  4.5f, 152.0f, 32.0f, { 0.26f, 0.33f, 0.48f }, { 0.34f, 0.42f, 0.62f }, { 0.28f, 0.35f, 0.56f }, { 0.22f, 0.30f, 0.48f }, 0.92f },
        /* 06:00 Amanhecer (Rose-gold eastern sunrise, long dramatic shadows) */
        {  6.0f,  18.0f, 24.0f, { 0.52f, 0.38f, 0.26f }, { 0.48f, 0.46f, 0.56f }, { 0.42f, 0.44f, 0.68f }, { 0.64f, 0.52f, 0.50f }, 0.24f },
        /* 08:30 Manhã (Fresh golden morning) */
        {  8.5f,  32.0f, 40.0f, { 0.44f, 0.42f, 0.35f }, { 0.48f, 0.50f, 0.56f }, { 0.40f, 0.54f, 0.78f }, { 0.56f, 0.68f, 0.80f }, 0.00f },
        /* 12:30 Meio-Dia (High sun, rich balanced Capcom daylight without blowout) */
        { 12.5f,  78.0f, 58.0f, { 0.45f, 0.44f, 0.40f }, { 0.50f, 0.52f, 0.56f }, { 0.42f, 0.56f, 0.78f }, { 0.54f, 0.68f, 0.80f }, 0.00f },
        /* 15:30 Tarde */
        { 15.5f, 126.0f, 44.0f, { 0.48f, 0.42f, 0.32f }, { 0.48f, 0.48f, 0.54f }, { 0.40f, 0.50f, 0.74f }, { 0.60f, 0.62f, 0.68f }, 0.00f },
        /* 17:45 Golden Hour / Pôr do Sol (Rich amber sun, long warm western shadows) */
        { 17.75f, 156.0f, 23.0f, { 0.58f, 0.38f, 0.20f }, { 0.44f, 0.40f, 0.48f }, { 0.38f, 0.38f, 0.62f }, { 0.68f, 0.46f, 0.36f }, 0.20f },
        /* 19:30 Crepúsculo (Indigo dusk + fading coral glow) */
        { 19.5f, 170.0f, 26.0f, { 0.36f, 0.28f, 0.40f }, { 0.36f, 0.40f, 0.60f }, { 0.28f, 0.32f, 0.56f }, { 0.34f, 0.34f, 0.54f }, 0.78f },
        /* 21:30 Noite (Moonlight rises) */
        { 21.5f,  42.0f, 38.0f, { 0.26f, 0.35f, 0.52f }, { 0.33f, 0.43f, 0.64f }, { 0.26f, 0.34f, 0.56f }, { 0.18f, 0.27f, 0.45f }, 1.00f },
        /* 24:00 Wrap */
        { 24.0f,  95.0f, 44.0f, { 0.25f, 0.34f, 0.52f }, { 0.33f, 0.43f, 0.64f }, { 0.26f, 0.34f, 0.56f }, { 0.18f, 0.27f, 0.45f }, 1.00f },
    };
    constexpr int kNumKeys = (int)(sizeof(kKeys) / sizeof(kKeys[0]));
    const float h = std::max(0.0f, std::min(23.999f, sClock.hour));
    int i0 = 0;
    for (int i = 0; i < kNumKeys - 1; ++i) {
        if (h >= kKeys[i].hour && h <= kKeys[i + 1].hour) {
            i0 = i;
            break;
        }
    }
    const DayKeyFrame& a = kKeys[i0];
    const DayKeyFrame& b = kKeys[i0 + 1];
    const float span = std::max(0.001f, b.hour - a.hour);
    const float t = Smoothstep01((h - a.hour) / span);

    /* Shortest-arc azimuth interpolation across twilight/moonrise */
    float dAz = b.azDeg - a.azDeg;
    if (dAz > 180.0f) dAz -= 360.0f;
    if (dAz < -180.0f) dAz += 360.0f;
    float az = a.azDeg + dAz * t;
    if (az < 0.0f) az += 360.0f;
    if (az >= 360.0f) az -= 360.0f;

    out->day_sun_azimuth_deg = az;
    out->day_sun_elevation_deg = a.elDeg + (b.elDeg - a.elDeg) * t;
    out->night_factor = enabled ? (a.night + (b.night - a.night) * t) : 0.0f;
    for (int c = 0; c < 3; ++c) {
        out->day_sun_rgb[c] = a.sun[c] + (b.sun[c] - a.sun[c]) * t;
        out->day_ambient_rgb[c] = a.amb[c] + (b.amb[c] - a.amb[c]) * t;
        out->day_shadow_tint[c] = a.shad[c] + (b.shad[c] - a.shad[c]) * t;
        out->day_fog_rgb[c] = a.fog[c] + (b.fog[c] - a.fog[c]) * t;
    }
}

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

float PackFlagsSeed(uint32_t flags, uint32_t seed) {
    uint32_t packed = (flags & 0xFFu) | ((seed & 0xFFu) << 8u);
    return static_cast<float>(packed);
}

void PushEmberEmitter(Hd2dWorldSnapshot* out, float wx, float wy) {
    if (out->ember_emitter_count >= HD2D_MAX_EMBER_EMITTERS) {
        return;
    }
    /* Avoid stacking duplicates right on top of each other. */
    for (int i = 0; i < out->ember_emitter_count; ++i) {
        float dx = out->ember_emitters[i][0] - wx;
        float dy = out->ember_emitters[i][1] - wy;
        if (dx * dx + dy * dy < 144.0f) {
            return;
        }
    }
    out->ember_emitters[out->ember_emitter_count][0] = wx;
    out->ember_emitters[out->ember_emitter_count][1] = wy;
    out->ember_emitter_count++;
}

void PushPortalEmitter(Hd2dWorldSnapshot* out, float wx, float wy) {
    if (out->portal_emitter_count >= HD2D_MAX_PORTAL_EMITTERS) {
        return;
    }
    for (int i = 0; i < out->portal_emitter_count; ++i) {
        float dx = out->portal_emitters[i][0] - wx;
        float dy = out->portal_emitters[i][1] - wy;
        if (dx * dx + dy * dy < 256.0f) {
            return;
        }
    }
    out->portal_emitters[out->portal_emitter_count][0] = wx;
    out->portal_emitters[out->portal_emitter_count][1] = wy;
    out->portal_emitter_count++;
}

void PushLight(Hd2dWorldSnapshot* out, float sx, float sy, float radius, float intensity, float r, float g, float b,
               uint32_t flags, uint32_t seed, int frame_w, int frame_h) {
    if (radius <= 1.0f || intensity <= 0.005f) {
        return;
    }
    const float margin = radius + 8.0f;
    if (sx < -margin || sx > (float)frame_w + margin || sy < -margin || sy > (float)frame_h + margin) {
        return;
    }

    if (out->light_count < HD2D_MAX_LIGHTS) {
        Hd2dGpuLight& l = out->lights[out->light_count++];
        l.pos_x = sx;
        l.pos_y = sy;
        l.radius = radius;
        l.intensity = intensity;
        l.r = r;
        l.g = g;
        l.b = b;
        l.flags_seed = PackFlagsSeed(flags, seed);
        return;
    }

    int weakest = -1;
    float minScore = intensity * radius;
    for (int i = 0; i < HD2D_MAX_LIGHTS; ++i) {
        const float score = out->lights[i].intensity * out->lights[i].radius;
        if (score < minScore) {
            minScore = score;
            weakest = i;
        }
    }
    if (weakest >= 0) {
        Hd2dGpuLight& l = out->lights[weakest];
        l.pos_x = sx;
        l.pos_y = sy;
        l.radius = radius;
        l.intensity = intensity;
        l.r = r;
        l.g = g;
        l.b = b;
        l.flags_seed = PackFlagsSeed(flags, seed);
    }
}

void MarkDecalOamNear(Hd2dWorldSnapshot* out, float sx, float sy, float maxDistPx) {
    const float maxD2 = maxDistPx * maxDistPx;
    for (int i = 0; i < 128; ++i) {
        const PortVoxelOamTag& tag = gPortVoxelOamTags[i];
        if (tag.kind != PORT_VOXEL_OAM_ENTITY) {
            continue;
        }
        const uint16_t a0 = gOamMem[i * 4 + 0];
        const uint16_t a1 = gOamMem[i * 4 + 1];
        const bool affine = ((a0 >> 8u) & 1u) != 0u;
        const bool hidden = !affine && (((a0 >> 9u) & 1u) != 0u);
        if (hidden) {
            continue;
        }
        int oy = (int)(a0 & 0xFFu);
        if (oy >= 160) oy -= 256;
        int ox = (int)(a1 & 0x1FFu);
        if (ox >= 384) ox -= 512;
        const float dx = (float)(ox + 8) - sx;
        const float dy = (float)(oy + 8) - sy;
        if (dx * dx + dy * dy <= maxD2) {
            out->decal_oam_mask[i >> 5] |= (1u << (i & 31));
        }
    }
}

void MarkEmissiveOamNear(Hd2dWorldSnapshot* out, float sx, float sy, float maxDistPx) {
    const float maxD2 = maxDistPx * maxDistPx;
    for (int i = 0; i < 128; ++i) {
        const PortVoxelOamTag& tag = gPortVoxelOamTags[i];
        if (tag.kind != PORT_VOXEL_OAM_ENTITY) {
            continue;
        }
        const uint16_t a0 = gOamMem[i * 4 + 0];
        const uint16_t a1 = gOamMem[i * 4 + 1];
        const bool affine = ((a0 >> 8u) & 1u) != 0u;
        const bool hidden = !affine && (((a0 >> 9u) & 1u) != 0u);
        if (hidden) {
            continue;
        }
        int oy = (int)(a0 & 0xFFu);
        if (oy >= 160) {
            oy -= 256;
        }
        int ox = (int)(a1 & 0x1FFu);
        if (ox >= 384) {
            ox -= 512;
        }
        const float dx = (float)(ox + 8) - sx;
        const float dy = (float)(oy + 8) - sy;
        if (dx * dx + dy * dy <= maxD2) {
            out->emissive_oam_mask[i >> 5] |= (1u << (i & 31));
        }
    }
}

/* Classify area into one of the 5 Style Bible biomes. */
Hd2dBiome ClassifyBiome(int areaId) {
    /* Volcanic / Lava areas first. */
    if (areaId == AREA_CAVE_OF_FLAMES || areaId == AREA_CAVE_OF_FLAMES_BOSS || areaId == AREA_MELARIS_MINE ||
        areaId == AREA_CRENEL_CAVES) {
        return HD2D_BIOME_LAVA;
    }

    /* Forest / Minish Woods outdoor canopy areas. */
    if (areaId == AREA_MINISH_WOODS || areaId == AREA_MINISH_VILLAGE || areaId == AREA_MINISH_PATHS ||
        areaId == AREA_DEEPWOOD_SHRINE_ENTRY) {
        return HD2D_BIOME_FOREST;
    }

    /* Castle / Houses / Minish Houses / Tree Interiors / Sanctuary / Wind Tower interiors. */
    if (areaId == AREA_HOUSE_INTERIORS_1 || areaId == AREA_HOUSE_INTERIORS_2 || areaId == AREA_HOUSE_INTERIORS_3 ||
        areaId == AREA_HOUSE_INTERIORS_4 || areaId == AREA_MINISH_HOUSE_INTERIORS || areaId == AREA_TREE_INTERIORS ||
        areaId == AREA_DOJOS || areaId == AREA_HYRULE_CASTLE ||
        areaId == AREA_SANCTUARY || areaId == AREA_SANCTUARY_ENTRANCE || areaId == AREA_WIND_TRIBE_TOWER ||
        areaId == AREA_GREAT_FAIRIES || areaId == AREA_MINISH_RAFTERS) {
        return HD2D_BIOME_INTERIOR;
    }

    const uint8_t flags = gArea.areaMetadata;
    if ((flags & AR_IS_OVERWORLD) != 0u) {
        return HD2D_BIOME_OVERWORLD;
    }
    if ((flags & AR_IS_DUNGEON) != 0u || (areaId >= AREA_DEEPWOOD_SHRINE && areaId <= AREA_DARK_HYRULE_CASTLE_BRIDGE)) {
        return HD2D_BIOME_DUNGEON;
    }
    if ((flags & AR_IS_MOLE_CAVE) != 0u) {
        return HD2D_BIOME_DUNGEON;
    }
    return HD2D_BIOME_INTERIOR;
}

/* Extract sub-quadrant solidity (8x8 px) matching src/movement.c:316-322:
 *   bit 3 (0x8) = Top-Left     (qx=0, qy=0)
 *   bit 2 (0x4) = Top-Right    (qx=1, qy=0)
 *   bit 1 (0x2) = Bottom-Left  (qx=0, qy=1)
 *   bit 0 (0x1) = Bottom-Right (qx=1, qy=1) */
uint8_t CollisionQuadrantValue(uint8_t colByte, int qx, int qy) {
    if (colByte == 0x00u) {
        return 0u;
    }
    if (colByte == 0x0Fu || colByte == 0xFFu) {
        return 255u;
    }
    if (colByte <= 0x0Eu) {
        uint8_t v = colByte;
        if (qy == 0) {
            v >>= 2u;
        }
        if (qx == 0) {
            v >>= 1u;
        }
        return (v & 1u) ? 255u : 0u;
    }
    if (colByte == 0x21u || colByte == 0x24u || colByte == 0x25u || colByte == 0x30u) {
        return 0u;
    }
    if (colByte >= 0x10u && colByte <= 0x1Du) {
        return 140u;
    }
    return 0u;
}

bool IsLiquidActTile(uint8_t act) {
    return (act >= ACT_TILE_14 && act <= ACT_TILE_19) || act == ACT_TILE_90;
}

/* Map a tile's actTile / tileType / collision / biome into semantic material ID + aux byte. */
void ClassifyTileMaterial(int tileIdx, uint8_t occ, Hd2dBiome biome, bool hasTop, uint8_t* outMatId, uint8_t* outAux) {
    const uint8_t act = gMapBottom.actTiles[tileIdx];
    const uint16_t mdBot = gMapBottom.mapData[tileIdx];
    const uint16_t ttBot = (mdBot < 0x4000u && mdBot < 2048u) ? gMapBottom.tileTypes[mdBot] : 0u;
    uint16_t ttTop = 0u;
    if (hasTop) {
        const uint16_t mdTop = gMapTop.mapData[tileIdx];
        ttTop = (mdTop < 0x4000u && mdTop < 2048u) ? gMapTop.tileTypes[mdTop] : 0u;
    }

    *outAux = 0u;

    /* 1. Explicit liquid & special action tiles take highest priority. */
    if (act == ACT_TILE_14 || act == ACT_TILE_15) {
        *outMatId = HD2D_MAT_WATER;
        *outAux = 145u; /* shallow water */
        return;
    }
    if (act == ACT_TILE_16 || act == ACT_TILE_17) {
        *outMatId = HD2D_MAT_WATER;
        *outAux = 70u; /* deep water / lilypad */
        return;
    }
    if (act == ACT_TILE_18) {
        *outMatId = HD2D_MAT_ICE;
        *outAux = 180u;
        return;
    }
    if (act == ACT_TILE_19) {
        *outMatId = HD2D_MAT_SWAMP;
        *outAux = 120u;
        return;
    }
    if (act == ACT_TILE_90) {
        *outMatId = HD2D_MAT_LAVA;
        *outAux = 255u; /* full incandescent emission */
        return;
    }
    if (act == ACT_TILE_61) {
        *outMatId = HD2D_MAT_PORTAL;
        *outAux = 230u;
        return;
    }

    /* 2. Torches, chests, pressure plates, switches -> Metal / Emissive. */
    if (ttBot == TILE_TYPE_118 || ttBot == TILE_TYPE_119 || ttTop == TILE_TYPE_118 || ttTop == TILE_TYPE_119 ||
        mdBot == SPECIAL_TILE_97) {
        *outMatId = HD2D_MAT_METAL_EMISSIVE;
        *outAux = 240u;
        return;
    }
    if (ttBot == TILE_TYPE_115 || ttBot == TILE_TYPE_116 || ttBot == TILE_TYPE_120 || ttBot == TILE_TYPE_121 ||
        ttBot == TILE_TYPE_122 || ttBot == TILE_TYPE_123) {
        *outMatId = HD2D_MAT_METAL_EMISSIVE;
        *outAux = 96u;
        return;
    }

    /* 3. Foliage / Grass tiles: distinguish ACT_TILE_47 tall grass explicitly (aux = 200)
     * so tall grass NEVER casts a shadow and gently tucks Link's shadow under grass blades! */
    if (act == ACT_TILE_47) {
        *outMatId = HD2D_MAT_GRASS;
        *outAux = 200u;
        return;
    }
    if (ttBot == TILE_TYPE_28 || ttBot == TILE_TYPE_29 || ttBot == TILE_TYPE_31) {
        *outMatId = HD2D_MAT_GRASS;
        *outAux = 40u;
        return;
    }
    if (ttBot == TILE_TYPE_30) {
        *outMatId = HD2D_MAT_WOOD;
        return;
    }
    if (ttBot == TILE_TYPE_85 || ttBot == TILE_TYPE_146 || ttBot == TILE_TYPE_147) {
        *outMatId = HD2D_MAT_STONE;
        return;
    }

    /* 4. Biome + collision fallback (refined further per-pixel by albedo hue in hd2d_surface.frag). */
    if (biome == HD2D_BIOME_DUNGEON || biome == HD2D_BIOME_LAVA) {
        *outMatId = HD2D_MAT_STONE;
    } else if (biome == HD2D_BIOME_INTERIOR) {
        *outMatId = (occ > 128u) ? HD2D_MAT_STONE : HD2D_MAT_WOOD;
    } else if (biome == HD2D_BIOME_FOREST) {
        *outMatId = (occ > 128u) ? HD2D_MAT_WOOD : HD2D_MAT_GRASS;
    } else {
        /* Overworld: walls default to stone/wood, ground defaults to dirt/grass (refined by hue). */
        *outMatId = (occ > 128u) ? HD2D_MAT_STONE : HD2D_MAT_DIRT;
    }
}

void BuildOccluderAndMaterialGrids(Hd2dWorldSnapshot* out, int scrollLocalX, int scrollLocalY, int roomW, int roomH,
                                   Hd2dBiome biome) {
    std::memset(out->occluder, 0, sizeof(out->occluder));
    std::memset(out->material_map, 0, sizeof(out->material_map));

    const int baseCellX = (scrollLocalX >> 3) - 1;
    const int baseCellY = (scrollLocalY >> 3) - 1;
    out->occ_offset_x = (float)(scrollLocalX - baseCellX * 8);
    out->occ_offset_y = (float)(scrollLocalY - baseCellY * 8);

    const int maxTileX = std::min(64, (roomW + 15) / 16);
    const int maxTileY = std::min(64, (roomH + 15) / 16);
    const bool hasTop = (gMapTop.bgSettings != nullptr);

    for (int cy = 0; cy < HD2D_OCC_H; ++cy) {
        const int cellY = baseCellY + cy;
        const int ty = cellY >> 1;
        const int qy = cellY & 1;
        for (int cx = 0; cx < HD2D_OCC_W; ++cx) {
            const int cellX = baseCellX + cx;
            const int tx = cellX >> 1;
            const int qx = cellX & 1;
            const int idx = cy * HD2D_OCC_W + cx;
            if (tx < 0 || ty < 0 || tx >= maxTileX || ty >= maxTileY) {
                continue;
            }
            const int tileIdx = (ty << 6) | tx;
            uint8_t occ = CollisionQuadrantValue(gMapBottom.collisionData[tileIdx], qx, qy);
            if (hasTop && occ < 255u) {
                const uint8_t topOcc = CollisionQuadrantValue(gMapTop.collisionData[tileIdx], qx, qy);
                if (topOcc > occ) {
                    occ = topOcc;
                }
            }
            out->occluder[idx] = occ;

            uint8_t matId = HD2D_MAT_DIRT;
            uint8_t aux = 0u;
            ClassifyTileMaterial(tileIdx, occ, biome, hasTop, &matId, &aux);

            /* Shoreline edge proximity for liquid tiles (Water/Ice/Swamp/Lava):
             * check the 4 neighbor 8x8 cells (or neighboring 16x16 tiles) to mark
             * crisp shoreline foam right where water meets land or solid walls! */
            uint8_t shore = 0u;
            const uint8_t actCenter = gMapBottom.actTiles[tileIdx];
            if (IsLiquidActTile(actCenter)) {
                bool touchesLand = (occ > 128u);
                static const int kDirs[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
                for (int d = 0; d < 4 && !touchesLand; ++d) {
                    const int ncx = cellX + kDirs[d][0];
                    const int ncy = cellY + kDirs[d][1];
                    const int ntx = ncx >> 1;
                    const int nty = ncy >> 1;
                    if (ntx < 0 || nty < 0 || ntx >= maxTileX || nty >= maxTileY) {
                        touchesLand = true;
                    } else {
                        const int nTileIdx = (nty << 6) | ntx;
                        const uint8_t nAct = gMapBottom.actTiles[nTileIdx];
                        const uint8_t nOcc = CollisionQuadrantValue(gMapBottom.collisionData[nTileIdx], ncx & 1, ncy & 1);
                        if (!IsLiquidActTile(nAct) || nOcc > 128u) {
                            touchesLand = true;
                        }
                    }
                }
                shore = touchesLand ? 255u : 128u;
            }

            uint8_t* dst = &out->material_map[idx * 4];
            dst[0] = (uint8_t)(matId * 25u);
            dst[1] = shore;
            dst[2] = occ;
            dst[3] = aux;
        }
    }
}

void CollectTileLights(Hd2dWorldSnapshot* out, int scrollLocalX, int scrollLocalY, int scrollWorldX, int scrollWorldY,
                       int roomW, int roomH, int frame_w, int frame_h) {
    const int maxTileX = std::min(64, (roomW + 15) / 16);
    const int maxTileY = std::min(64, (roomH + 15) / 16);
    const int tx0 = std::max(0, (scrollLocalX - 16) / 16);
    const int ty0 = std::max(0, (scrollLocalY - 16) / 16);
    const int tx1 = std::min(maxTileX - 1, (scrollLocalX + frame_w + 16) / 16);
    const int ty1 = std::min(maxTileY - 1, (scrollLocalY + frame_h + 16) / 16);
    const bool hasTop = (gMapTop.bgSettings != nullptr);

    struct LavaCluster {
        float sumX = 0.0f;
        float sumY = 0.0f;
        int count = 0;
    };
    LavaCluster lavaClusters[16];

    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            const int tileIdx = (ty << 6) | tx;
            const float sx = (float)(tx * 16 + 8 - scrollLocalX);
            const float sy = (float)(ty * 16 + 8 - scrollLocalY);
            const float wx = sx + (float)scrollWorldX;
            const float wy = sy + (float)scrollWorldY;
            const uint32_t seed = (uint32_t)((tx * 37 + ty * 91) & 0xFF);

            const uint16_t mdBot = gMapBottom.mapData[tileIdx];
            const uint16_t ttBot = (mdBot < 0x4000u && mdBot < 2048u) ? gMapBottom.tileTypes[mdBot] : 0u;
            uint16_t ttTop = 0u;
            uint16_t mdTop = 0u;
            if (hasTop) {
                mdTop = gMapTop.mapData[tileIdx];
                ttTop = (mdTop < 0x4000u && mdTop < 2048u) ? gMapTop.tileTypes[mdTop] : 0u;
            }

            if (ttBot == TILE_TYPE_118 || ttBot == TILE_TYPE_119 || ttTop == TILE_TYPE_118 || ttTop == TILE_TYPE_119) {
                PushLight(out, sx, sy - 3.0f, 78.0f, 1.32f, 1.00f, 0.64f, 0.26f,
                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed,
                          frame_w, frame_h);
                PushEmberEmitter(out, wx, wy - 4.0f);
            } else if (mdBot == SPECIAL_TILE_97 || mdTop == SPECIAL_TILE_97) {
                PushLight(out, sx, sy, 88.0f, 1.42f, 1.00f, 0.56f, 0.20f,
                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed,
                          frame_w, frame_h);
                PushEmberEmitter(out, wx, wy - 2.0f);
            }

            const uint8_t act = gMapBottom.actTiles[tileIdx];
            if (act == ACT_TILE_61) {
                PushLight(out, sx, sy, 56.0f, 0.85f, 0.28f, 0.95f, 0.85f,
                          HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                PushPortalEmitter(out, wx, wy);
            } else if (act == ACT_TILE_90) {
                int bx = std::max(0, std::min(3, (int)(sx * 4.0f / (float)std::max(1, frame_w))));
                int by = std::max(0, std::min(3, (int)(sy * 4.0f / (float)std::max(1, frame_h))));
                LavaCluster& lc = lavaClusters[by * 4 + bx];
                lc.sumX += sx;
                lc.sumY += sy;
                lc.count += 1;
            }
        }
    }

    for (int i = 0; i < 16; ++i) {
        if (lavaClusters[i].count <= 0) {
            continue;
        }
        const float cx = lavaClusters[i].sumX / (float)lavaClusters[i].count;
        const float cy = lavaClusters[i].sumY / (float)lavaClusters[i].count;
        const float scale = std::min(1.0f, (float)lavaClusters[i].count / 6.0f);
        PushLight(out, cx, cy, 82.0f + 26.0f * scale, 0.62f + 0.48f * scale, 1.00f, 0.36f, 0.10f,
                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, (uint32_t)(i * 19 + 7), frame_w, frame_h);
        PushEmberEmitter(out, cx + (float)scrollWorldX, cy + (float)scrollWorldY);
    }
}

void CollectEntityLightsAndActions(Hd2dWorldSnapshot* out, int scrollX, int scrollY, int shakeX, int shakeY,
                                   int frame_w, int frame_h, Hd2dBiome biome, float darkness) {
    /* 1. Player coordinates, dynamic lighting & gameplay action cues. */
    const float px = (float)(gPlayerEntity.base.x.HALF.HI - scrollX - shakeX);
    const float py = (float)(gPlayerEntity.base.y.HALF.HI + gPlayerEntity.base.z.HALF.HI - scrollY - shakeY) - 6.0f;
    const float pwx = (float)gPlayerEntity.base.x.HALF.HI;
    const float pwy = (float)(gPlayerEntity.base.y.HALF.HI + gPlayerEntity.base.z.HALF.HI);

    out->player_valid = ((gPlayerEntity.base.flags & ENT_DELETED) == 0u) && (gPlayerEntity.base.spriteSettings.draw != 0);
    out->player_screen_x = px;
    out->player_screen_y = py;
    out->player_world_x = pwx;
    out->player_world_y = pwy;
    out->player_moving = (gPlayerState.direction != DIR_NONE) ||
                         (gPlayerState.vel_x != 0u || gPlayerState.vel_y != 0u);
    out->player_wading_water = (gPlayerState.floor_type == SURFACE_SHALLOW_WATER ||
                                gPlayerState.floor_type == SURFACE_WATER || gPlayerState.swim_state != 0u);
    out->player_charging_sword = (gPlayerState.chargeState.action >= 2u || gPlayerState.chargeState.chargeTimer > 0 ||
                                  gPlayerState.animation == ANIM_SWORD_CHARGE ||
                                  gPlayerState.animation == ANIM_SWORD_CHARGE_WALK);

    const bool hasLantern = (gPlayerState.flags & PL_USE_LANTERN) != 0u;
    const bool isBurning = (gPlayerState.flags & PL_BURNING) != 0u;

    if (hasLantern) {
        static const float kLanternOff[4][2] = {
            { 6.0f, -6.0f },  /* North */
            { 7.0f, -3.0f },  /* East */
            { -5.0f, 2.0f },  /* South */
            { -7.0f, -3.0f }, /* West */
        };
        const int dir = (gPlayerEntity.base.animationState >> 1) & 3;
        const float lx = px + kLanternOff[dir][0];
        const float ly = py + kLanternOff[dir][1];
        PushLight(out, lx, ly, 130.0f, 1.55f, 1.00f, 0.72f, 0.34f,
                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 17u, frame_w,
                  frame_h);
        MarkEmissiveOamNear(out, lx, ly, 14.0f);
        PushEmberEmitter(out, pwx + kLanternOff[dir][0], pwy - 6.0f + kLanternOff[dir][1]);
    }
    if (isBurning) {
        PushLight(out, px, py, 98.0f, 1.70f, 1.00f, 0.42f, 0.12f,
                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 43u, frame_w,
                  frame_h);
        MarkEmissiveOamNear(out, px, py, 16.0f);
        PushEmberEmitter(out, pwx, pwy - 6.0f);
    }
    if (out->player_charging_sword) {
        PushLight(out, px, py, 48.0f, 0.65f, 0.52f, 0.88f, 1.00f,
                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 61u, frame_w, frame_h);
    }
    if (!hasLantern && (biome == HD2D_BIOME_DUNGEON || biome == HD2D_BIOME_LAVA || gArea.lightType > 0)) {
        const float rad = (darkness > 0.25f) ? 64.0f : 58.0f;
        const float inten = (darkness > 0.25f) ? 0.58f : 0.32f;
        PushLight(out, px, py, rad, inten, 0.92f, 0.88f, 0.78f, HD2D_LIGHT_FLAG_CASTS_SHADOW, 3u, frame_w, frame_h);
    }

    /* 2. Active entities across all 9 linked lists. */
    for (int listIdx = 0; listIdx < 9; ++listIdx) {
        LinkedList* list = &gEntityLists[listIdx];
        int guard = 0;
        for (Entity* e = list->first; e != nullptr && e != (Entity*)list && guard < 128; e = e->next, ++guard) {
            if ((e->flags & ENT_DELETED) != 0u) {
                continue;
            }
            const float sx = (float)(e->x.HALF.HI - scrollX - shakeX);
            const float sy = (float)(e->y.HALF.HI + e->z.HALF.HI - scrollY - shakeY);
            const float wx = (float)e->x.HALF.HI;
            const float wy = (float)(e->y.HALF.HI + e->z.HALF.HI);
            const uint32_t seed = (uint32_t)((((uintptr_t)e >> 4) ^ (uint32_t)(e->id * 13 + e->kind * 7)) & 0xFFu);

            if (e->kind == OBJECT) {
                switch (e->id) {
                    case FLAME:
                        if (e->spriteSettings.draw != 0) {
                            PushLight(out, sx, sy - 4.0f, 86.0f, 1.42f, 1.00f, 0.62f, 0.24f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                            PushEmberEmitter(out, wx, wy - 4.0f);
                        }
                        break;
                    case LIT_AREA:
                        if (e->action == 1) {
                            PushLight(out, sx, sy, 94.0f, 1.38f, 1.00f, 0.68f, 0.30f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            PushEmberEmitter(out, wx, wy - 2.0f);
                        }
                        break;
                    case LAMP:
                    case FIREPLACE:
                    case BAKER_OVEN: {
                        const float nightBoost = (biome == HD2D_BIOME_INTERIOR) ? (1.0f + out->night_factor * 0.32f) : 1.0f;
                        const float rad = (e->id == LAMP) ? 104.0f : 124.0f;
                        const float inten = ((e->id == LAMP) ? 1.42f : 1.62f) * nightBoost;
                        PushLight(out, sx, sy - 4.0f, rad, inten, 1.00f, 0.62f, 0.24f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 16.0f);
                        PushEmberEmitter(out, wx, wy - 4.0f);
                        break;
                    }
                    case LINK_FIRE:
                        PushLight(out, sx, sy - 4.0f, 74.0f, 1.45f, 1.00f, 0.45f, 0.14f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        PushEmberEmitter(out, wx, wy - 4.0f);
                        break;
                    case LIGHTABLE_SWITCH:
                        if (e->frameIndex == 1) {
                            PushLight(out, sx, sy - 4.0f, 76.0f, 1.28f, 1.00f, 0.68f, 0.26f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                            PushEmberEmitter(out, wx, wy - 4.0f);
                        }
                        break;
                    case MINISH_LIGHT:
                        PushLight(out, sx, sy - 3.0f, 66.0f, 1.12f, 0.72f, 1.00f, 0.68f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_SOFT_PULSE |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 3.0f, 12.0f);
                        break;
                    case MINISH_PORTAL_STONE:
                    case JAR_PORTAL:
                    case MINISH_PORTAL_CLOSEUP:
                        if (e->spriteSettings.draw != 0 || e->action >= 3) {
                            PushLight(out, sx, sy - 2.0f, 78.0f, 1.18f, 0.26f, 0.96f, 0.88f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_SOFT_PULSE |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 2.0f, 18.0f);
                            PushPortalEmitter(out, wx, wy - 2.0f);
                        }
                        break;
                    case WARP_POINT: {
                        float cr = 0.28f, cg = 0.72f, cb = 1.00f;
                        if (e->type == 1) {
                            cr = 1.00f;
                            cg = 0.32f;
                            cb = 0.36f;
                        } else if (e->type == 2) {
                            cr = 0.30f;
                            cg = 1.00f;
                            cb = 0.48f;
                        }
                        PushLight(out, sx, sy, 80.0f, 1.15f, cr, cg, cb,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy, 18.0f);
                        PushPortalEmitter(out, wx, wy);
                        break;
                    }
                    case WINDCREST:
                    case WIND_TRIBE_TELEPORTER:
                    case LIGHT_DOOR:
                        PushLight(out, sx, sy - 4.0f, 84.0f, 0.96f, 0.85f, 0.96f, 1.00f,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 18.0f);
                        break;
                    case LIGHT_RAY: {
                        /* Natural window/skylight beam modulated by live Day/Night cycle! */
                        const float nf = out->night_factor;
                        const float hr = out->game_hour;
                        const bool golden = (hr >= 15.5f && hr <= 19.2f) || (hr >= 5.2f && hr <= 7.5f);
                        float cr = golden ? 1.00f : 1.00f;
                        float cg = golden ? 0.68f : 0.94f;
                        float cb = golden ? 0.34f : 0.78f;
                        float inten = golden ? 1.02f : 0.94f;
                        if (nf > 0.35f) {
                            const float nt = Clamp01((nf - 0.35f) / 0.55f);
                            cr = Lerp(cr, 0.44f, nt);
                            cg = Lerp(cg, 0.64f, nt);
                            cb = Lerp(cb, 1.00f, nt);
                            inten = Lerp(inten, 0.52f, nt);
                        }
                        PushLight(out, sx, sy + 10.0f, 108.0f, inten, cr, cg, cb,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_SOFT_PULSE, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 18.0f);
                        break;
                    }
                    case HOUSE_DOOR_EXT:
                    case HOUSE_DOOR_INT:
                    case LOCKED_DOOR:
                    case BOSS_DOOR:
                    case METAL_DOOR:
                    case MINECART_DOOR:
                    case TRAPDOOR:
                    case ROTATING_TRAPDOOR:
                        /* Architectural doors are flush wall sprites — NEVER cast standing
                         * character shadows onto the yard (fixes Link house door shadow bug!). */
                        MarkDecalOamNear(out, sx, sy, 20.0f);
                        break;
                    case FAIRY:
                    case GREAT_FAIRY:
                        PushLight(out, sx, sy - 6.0f, 64.0f, 1.05f, 0.96f, 0.88f, 1.00f,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 6.0f, 14.0f);
                        break;
                    case GROUND_ITEM:
                    case HEART_CONTAINER:
                    case FOUR_ELEMENTS:
                    case WATER_ELEMENT:
                    case FROZEN_WATER_ELEMENT: {
                        float cr = 0.95f, cg = 0.90f, cb = 0.55f;
                        float rad = 36.0f;
                        float inten = 0.55f;
                        if (e->id == GROUND_ITEM) {
                            if (e->type == ITEM_HEART || e->type == ITEM_HEART_CONTAINER ||
                                e->type == ITEM_HEART_PIECE) {
                                cr = 1.00f;
                                cg = 0.32f;
                                cb = 0.45f;
                                inten = 0.65f;
                            } else if (e->type == ITEM_FAIRY) {
                                cr = 0.78f;
                                cg = 0.92f;
                                cb = 1.00f;
                                rad = 46.0f;
                                inten = 0.80f;
                            } else if (e->type >= ITEM_RUPEE1 && e->type <= ITEM_RUPEE200) {
                                cr = 0.42f;
                                cg = 1.00f;
                                cb = 0.62f;
                                inten = 0.48f;
                            }
                        } else {
                            rad = 64.0f;
                            inten = 1.05f;
                        }
                        PushLight(out, sx, sy - 4.0f, rad, inten, cr, cg, cb,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 12.0f);
                        break;
                    }
                    case SPECIAL_FX:
                        switch (e->type) {
                            case FX_EXPLOSION:
                            case FX_SLOW_EXPLOSION:
                            case FX_BIG_EXPLOSION:
                            case FX_BIG_EXPLOSION2:
                            case FX_GIANT_EXPLOSION:
                            case FX_GIANT_EXPLOSION2:
                            case FX_GIANT_EXPLOSION3:
                            case FX_GIANT_EXPLOSION4:
                                PushLight(out, sx, sy, 120.0f, 2.00f, 1.00f, 0.58f, 0.18f,
                                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 26.0f);
                                PushEmberEmitter(out, wx, wy);
                                break;
                            case FX_FIRE:
                                PushLight(out, sx, sy, 68.0f, 1.30f, 1.00f, 0.48f, 0.14f,
                                          HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 16.0f);
                                PushEmberEmitter(out, wx, wy);
                                break;
                            case FX_LIGHTNING:
                            case FX_LIGHTNING_STRIKE:
                            case FX_MAGIC_STORM:
                                PushLight(out, sx, sy, 110.0f, 1.85f, 0.62f, 0.86f, 1.00f,
                                          HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 22.0f);
                                break;
                            case FX_SPARKLE:
                            case FX_BLUE_SPARKLE:
                            case FX_SPARKLE2:
                            case FX_SWORD_MAGIC:
                            case FX_SPARKLE4:
                            case FX_SPARKLE_SECRET:
                            case FX_GREEN_ORB:
                            case FX_WHITE_AURA:
                            case FX_RED_AURA:
                            case FX_BLUE_AURA: {
                                float cr = 0.85f, cg = 0.94f, cb = 1.00f;
                                if (e->type == FX_RED_AURA) {
                                    cr = 1.00f;
                                    cg = 0.35f;
                                    cb = 0.25f;
                                } else if (e->type == FX_GREEN_ORB) {
                                    cr = 0.35f;
                                    cg = 1.00f;
                                    cb = 0.50f;
                                } else if (e->type == FX_SWORD_MAGIC) {
                                    cr = 0.55f;
                                    cg = 0.88f;
                                    cb = 1.00f;
                                }
                                PushLight(out, sx, sy, 52.0f, 0.95f, cr, cg, cb,
                                          HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 14.0f);
                                break;
                            }
                            default:
                                break;
                        }
                        break;
                    case THUNDERBOLT:
                    case SWORD_PARTICLE:
                    case KINSTONE_SPARK:
                        PushLight(out, sx, sy, 54.0f, 1.05f, 0.72f, 0.92f, 1.00f, HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed,
                                  frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy, 14.0f);
                        break;
                    default:
                        break;
                }
            } else if (e->kind == PLAYER_ITEM) {
                switch (e->id) {
                    case PL_ITEM_BOMB: {
                        const bool exploding = (e->action == 3);
                        const float rad = exploding ? 118.0f : 48.0f;
                        const float inten = exploding ? 1.95f : (e->subtimer > 0 ? 1.05f : 0.65f);
                        PushLight(out, sx, sy - 4.0f, rad, inten, 1.00f, exploding ? 0.55f : 0.42f, 0.16f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, exploding ? 24.0f : 12.0f);
                        break;
                    }
                    case PL_ITEM_SWORDBEAM:
                    case PL_ITEM_SPIRAL_BEAM:
                    case PL_ITEM_SWORDBEAM2:
                        PushLight(out, sx, sy - 4.0f, 56.0f, 1.15f, 0.52f, 0.90f, 1.00f, HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case PL_ITEM_PACCI_CANE_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 52.0f, 1.10f, 0.92f, 0.45f, 1.00f, HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case PL_ITEM_FIREROD_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 68.0f, 1.40f, 1.00f, 0.50f, 0.14f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    default:
                        break;
                }
            } else if (e->kind == PROJECTILE) {
                switch (e->id) {
                    case FIRE_PROJECTILE:
                    case GLEEROK_PROJECTILE:
                    case TORCH_TRAP_PROJECTILE:
                    case GURUGURU_BAR_PROJECTILE:
                    case V1_FIRE_PROJECTILE:
                    case WINDER:
                        PushLight(out, sx, sy - 4.0f, 64.0f, 1.25f, 1.00f, 0.50f, 0.16f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case ICE_PROJECTILE:
                    case LAKITU_LIGHTNING:
                    case MAZAAL_ENERGY_BEAM:
                    case V3_ELECTRIC_PROJECTILE:
                    case GYORG_MALE_ENERGY_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 60.0f, 1.15f, 0.50f, 0.85f, 1.00f, HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case V1_DARK_MAGIC_PROJECTILE:
                    case V1_EYE_LASER:
                    case V2_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 64.0f, 1.20f, 0.84f, 0.32f, 1.00f, HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    default:
                        break;
                }
            } else if (e->kind == ENEMY) {
                switch (e->id) {
                    case SPARK:
                    case WISP:
                        PushLight(out, sx, sy - 4.0f, 54.0f, 1.05f, 0.72f, 0.86f, 1.00f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case FIREBALL_GUY:
                    case MINI_FIREBALL_GUY:
                    case TORCH_TRAP:
                    case WIZZROBE_FIRE:
                        PushLight(out, sx, sy - 4.0f, 66.0f, 1.20f, 1.00f, 0.48f, 0.15f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 16.0f);
                        break;
                    case WIZZROBE_ICE:
                        PushLight(out, sx, sy - 4.0f, 58.0f, 1.00f, 0.48f, 0.86f, 1.00f,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 16.0f);
                        break;
                    default:
                        break;
                }
            }
        }
    }
}

/* Physical Interior Source Scanner (Houses, Shops, Smith's Forge, Castle, Minish Houses):
 * Detects glowing forges/fireplaces/stoves/candles, north-wall windows, and bottom-wall
 * entry doorways from live room tiles & palette, coupled to the Day/Night cycle! */
void CollectInteriorPhysicalLights(Hd2dWorldSnapshot* out, int scrollLocalX, int scrollLocalY, int scrollWorldX,
                                   int scrollWorldY, int roomW, int roomH, int frame_w, int frame_h) {
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    if (cfg && !cfg->interior_remaster_enabled) return;
    const float iLightMul = cfg ? std::max(0.30f, std::min(1.80f, cfg->interior_light_strength)) : 1.0f;

    const int maxTileX = std::min(64, (roomW + 15) / 16);
    const int maxTileY = std::min(64, (roomH + 15) / 16);
    if (maxTileX < 3 || maxTileY < 3) return;

    const float nf = out->night_factor;
    const float hr = out->game_hour;
    const bool dawn = (hr >= 5.0f && hr < 8.0f);
    const bool sunset = (hr >= 15.8f && hr <= 19.6f);
    /* Window & doorway light tracks all 6 Day/Night phases continuously!
     * Calibrated so bright shops (Hyrule Bakery, Stockwell's) never clip/blow out! */
    float winR = sunset ? 1.00f : (dawn ? 1.00f : 0.96f);
    float winG = sunset ? 0.56f : (dawn ? 0.72f : 0.94f);
    float winB = sunset ? 0.28f : (dawn ? 0.50f : 0.86f);
    float winInt = (sunset ? 0.58f : (dawn ? 0.54f : 0.54f)) * iLightMul;
    if (nf > 0.25f) {
        const float nt = Clamp01((nf - 0.25f) / 0.65f);
        winR = Lerp(winR, 0.38f, nt);
        winG = Lerp(winG, 0.60f, nt);
        winB = Lerp(winB, 1.00f, nt);
        winInt = Lerp(winInt, 0.38f * iLightMul, nt);
    }

    /* 1. Smith's House Forge & Anvil (AREA_HOUSE_INTERIORS_2 rooms 0x10 & 0x11):
     * Vivid flickering amber-orange forge glow + rising sparks illuminating the darker cozy room! */
    if (out->area_id == AREA_HOUSE_INTERIORS_2 && (out->room_id == 0x10 || out->room_id == 0x11)) {
        const float fx = (float)(176 - scrollLocalX);
        const float fy = (float)(42 - scrollLocalY);
        const float nightBoost = 1.0f + nf * 0.35f;
        PushLight(out, fx, fy, 124.0f, 1.02f * nightBoost * iLightMul, 1.00f, 0.48f, 0.14f,
                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 29u,
                  frame_w, frame_h);
        PushEmberEmitter(out, fx + (float)scrollWorldX, fy + (float)scrollWorldY);
    }

    /* 2. Scan visible tilemap for north-wall windows, hearths/stoves, and south entry doorways. */
    const u16 cb = (u16)(gIoMem[0x0C] | (gIoMem[0x0D] << 8));
    const uint32_t bChar = ((cb >> 2) & 3u) * 0x4000u;
    const bool b8 = (cb & 0x80u) != 0u;

    int winClusterX = 0, winClusterCount = 0;
    auto flushWinCluster = [&](int ty) {
        if (winClusterCount > 0) {
            const float avgTx = (float)winClusterX / (float)winClusterCount;
            const float sx = avgTx * 16.0f + 8.0f - (float)scrollLocalX;
            const float sy = (float)(ty * 16 + 26 - scrollLocalY);
            PushLight(out, sx, sy, 84.0f, winInt, winR, winG, winB, HD2D_LIGHT_FLAG_CASTS_SHADOW,
                      (uint32_t)(winClusterX * 17 + ty * 31), frame_w, frame_h);
            winClusterX = 0;
            winClusterCount = 0;
        }
    };

    const int tx0 = std::max(0, (scrollLocalX - 16) / 16);
    const int tx1 = std::min(maxTileX - 1, (scrollLocalX + frame_w + 16) / 16);
    const int ty0 = std::max(0, (scrollLocalY - 16) / 16);
    const int ty1 = std::min(maxTileY - 1, (scrollLocalY + frame_h + 16) / 16);

    int hearthCount = 0;
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            const int tileIdx = (ty << 6) | tx;
            const uint8_t col = gMapBottom.collisionData[tileIdx];
            /* Sample center 4 pixels of 16x16 metatile in gMapDataBottomSpecial for emissive fire / sunlit glass */
            int fireVotes = 0, glassVotes = 0;
            if (col != 0x00u && (ty <= 4 || hearthCount < 2)) {
                for (int sub = 0; sub < 4; ++sub) {
                    const int mtX = tx * 2 + (sub & 1);
                    const int mtY = ty * 2 + (sub >> 1);
                    if (mtX >= 128 || mtY >= 128) continue;
                    const u16 e = gMapDataBottomSpecial[mtY * 128 + mtX];
                    const uint32_t tile = e & 0x3FFu;
                    const uint32_t addr = bChar + (b8 ? (tile * 64u + 28u) : (tile * 32u + 14u));
                    if (addr >= 0x10000u) continue;
                    uint32_t ci = b8 ? gVram[addr] : (gVram[addr] & 15u);
                    if (ci == 0u) continue;
                    const uint32_t idx = b8 ? ci : (((uint32_t)(e >> 12) << 4) | ci);
                    const u16 c555 = gBgPltt[idx & 255u];
                    const int r = (c555 & 31);
                    const int g = ((c555 >> 5) & 31);
                    const int b = ((c555 >> 10) & 31);
                    /* Strict glowing ember/flame red-orange only — NEVER matches tan/orange shop walls or bread! */
                    if (r >= 29 && g >= 6 && g <= 18 && b <= 5 && (r - g) >= 10 && (r - b) >= 24) {
                        fireVotes++;
                    }
                    /* North-wall sunlit window glass (bright sky-cyan / crisp light blue-white) */
                    if (ty <= 2 && b >= 24 && g >= 22 && r >= 14 && (b + g) >= 48) {
                        glassVotes++;
                    }
                }
            }
            if (fireVotes >= 2 && hearthCount < 2) {
                const float sx = (float)(tx * 16 + 8 - scrollLocalX);
                const float sy = (float)(ty * 16 + 10 - scrollLocalY);
                bool nearExisting = false;
                for (int i = 0; i < out->light_count; ++i) {
                    const float dx = out->lights[i].pos_x - sx;
                    const float dy = out->lights[i].pos_y - sy;
                    if (dx * dx + dy * dy < 48.0f * 48.0f) {
                        nearExisting = true;
                        break;
                    }
                }
                if (!nearExisting) {
                    const float nightBoost = 1.0f + nf * 0.30f;
                    PushLight(out, sx, sy, 86.0f, 0.88f * nightBoost * iLightMul, 1.00f, 0.54f, 0.16f,
                              HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                              (uint32_t)(tx * 23 + ty * 47), frame_w, frame_h);
                    PushEmberEmitter(out, sx + (float)scrollWorldX, sy + (float)scrollWorldY);
                    hearthCount++;
                }
            }
            if (ty <= 2 && glassVotes >= 2) {
                winClusterX += tx;
                winClusterCount++;
            } else if (ty <= 2) {
                flushWinCluster(ty);
            }
        }
        if (ty <= 2) flushWinCluster(ty);
    }

    /* 3. Bottom-wall entry doorway natural light cone (walkable gap flanked by walls). */
    const int doorTy = maxTileY - 1;
    if (doorTy >= ty0 && doorTy <= ty1) {
        int doorSumX = 0, doorCnt = 0;
        for (int tx = std::max(1, tx0); tx <= std::min(maxTileX - 2, tx1); ++tx) {
            const uint8_t c0 = gMapBottom.collisionData[(doorTy << 6) | tx];
            const uint8_t cAbove = gMapBottom.collisionData[((doorTy - 1) << 6) | tx];
            if (c0 == 0x00u && cAbove == 0x00u) {
                doorSumX += tx;
                doorCnt++;
            }
        }
        if (doorCnt >= 1 && doorCnt <= 4) {
            const float avgTx = (float)doorSumX / (float)doorCnt;
            const float sx = avgTx * 16.0f + 8.0f - (float)scrollLocalX;
            const float sy = (float)(doorTy * 16 - 4 - scrollLocalY);
            PushLight(out, sx, sy, 92.0f, winInt * 0.85f, winR, winG, winB, HD2D_LIGHT_FLAG_CASTS_SHADOW, 77u,
                      frame_w, frame_h);
        }
    }

    /* 4. Gentle natural fallback room bounce light if no hearth/lamp/window/doorway was found. */
    if (out->light_count == 0) {
        PushLight(out, (float)frame_w * 0.50f, (float)frame_h * 0.72f, 145.0f, 0.62f,
                  Lerp(0.98f, 0.72f, nf), Lerp(0.92f, 0.78f, nf), Lerp(0.80f, 0.94f, nf),
                  HD2D_LIGHT_FLAG_CASTS_SHADOW, 11u, frame_w, frame_h);
    }
}

} // namespace

extern "C" void Hd2d_World_ResetSmoothing(void) {
    sSmooth.initialized = false;
}

extern "C" void Hd2d_World_SetHour(float hour) {
    if (hour >= 0.0f && hour < 24.0f) {
        sClock.hour = hour;
        sClock.initialized = true;
    }
}

extern "C" float Hd2d_World_GetHour(void) {
    return sClock.initialized ? sClock.hour : 10.5f;
}

extern "C" const char* Hd2d_Biome_Name(int biome) {
    switch (biome) {
        case HD2D_BIOME_OVERWORLD:
            return "Overworld / Hyrule";
        case HD2D_BIOME_FOREST:
            return "Minish Woods / Forest";
        case HD2D_BIOME_INTERIOR:
            return "Interiors / Castle";
        case HD2D_BIOME_DUNGEON:
            return "Dungeon";
        case HD2D_BIOME_LAVA:
            return "Cave of Flames / Lava";
        default:
            return "Unknown";
    }
}

extern "C" void Hd2d_World_Collect(Hd2dWorldSnapshot* out, int frame_width, int frame_height, float dt_sec) {
    if (!out) {
        return;
    }
    std::memset(out, 0, sizeof(*out));

    if (dt_sec <= 0.0f || dt_sec > 0.25f) {
        dt_sec = 1.0f / 60.0f;
    }
    sSmooth.time_sec += dt_sec;
    out->time_sec = sSmooth.time_sec;

    const bool inGameMain = (gMain.task == TASK_GAME && gMain.state == GAMETASK_MAIN &&
                             gMain.substate != GAMEMAIN_SUBTASK && gMain.substate != GAMEMAIN_BARRELUPDATE);
    const bool validRoom = (gMapBottom.bgSettings != nullptr && gRoomControls.width > 0 &&
                            gRoomControls.width <= 1024 && gRoomControls.height > 0 && gRoomControls.height <= 1024);

    out->is_gameplay = inGameMain && validRoom;
    out->hud_isolated = out->is_gameplay;
    out->area_id = (int)gRoomControls.area;
    out->room_id = (int)gRoomControls.room;
    out->tileset_id = (gAreaRoomHeaders[gRoomControls.area] != nullptr)
                          ? (int)gAreaRoomHeaders[gRoomControls.area][gRoomControls.room].tileSet_id
                          : 0;
    out->is_swamp_area = (out->area_id == AREA_CASTOR_WILDS);
    out->is_twilight_area = (out->area_id == AREA_ROYAL_VALLEY);

    for (int i = 0; i < 128; ++i) {
        const uint8_t kind = gPortVoxelOamTags[i].kind;
        if (kind == PORT_VOXEL_OAM_HUD) {
            out->hud_oam_mask[i >> 5] |= (1u << (i & 31));
        } else if (kind == PORT_VOXEL_OAM_DECAL) {
            out->decal_oam_mask[i >> 5] |= (1u << (i & 31));
        }
    }

    float fadeFactor = 1.0f;
    if (gFadeControl.active) {
        const float p = Clamp01((float)gFadeControl.progress / 256.0f);
        fadeFactor = Clamp01(1.0f - p * 1.15f);
    }
    {
        const uint16_t bldcnt = (uint16_t)(gIoMem[0x50] | (gIoMem[0x51] << 8));
        const int bldMode = (bldcnt >> 6) & 3;
        if (bldMode == 2 || bldMode == 3) {
            const int evy = std::min(16, (int)(gIoMem[0x54] & 0x1Fu));
            const float bldFade = Clamp01(1.0f - (float)evy / 16.0f);
            fadeFactor = std::min(fadeFactor, bldFade);
        }
    }

    if (!out->is_gameplay) {
        out->biome = HD2D_BIOME_OVERWORLD;
        out->effect_weight = 0.0f;
        out->ambient_rgb[0] = 1.0f;
        out->ambient_rgb[1] = 1.0f;
        out->ambient_rgb[2] = 1.0f;
        out->bloom_threshold = 1.0f;
        out->bloom_knee = 0.25f;
        return;
    }

    out->effect_weight = fadeFactor;

    const Hd2dBiome biome = ClassifyBiome(out->area_id);
    out->biome = (int)biome;

    /* Normal building/house/shop interiors (not overworld, not dungeon, not cave, not dark):
     * 100% clean bypass of Mirage shadows, Contact AO, fake lights, clouds, fog & particles. */
    const uint8_t metaFlags = gArea.areaMetadata;
    const bool isOutdoorOpenSky =
        ((metaFlags & AR_IS_OVERWORLD) != 0u) ||
        (out->area_id == AREA_MINISH_VILLAGE) ||
        (out->area_id == AREA_CASTLE_GARDEN) ||
        (out->area_id == AREA_DEEPWOOD_SHRINE_ENTRY) ||
        (out->area_id == AREA_MINISH_PATHS);
    const bool isDungeonOrCave =
        ((metaFlags & (AR_IS_DUNGEON | AR_IS_MOLE_CAVE)) != 0u) ||
        (biome == HD2D_BIOME_DUNGEON) || (biome == HD2D_BIOME_LAVA);
    /* Bloco 5: Full Physical Interior Remaster — zero flat bypass! Every house, shop,
     * castle, and Minish interior now receives physical lighting, Contact AO & shadows. */
    out->is_clean_interior = false;

    const Hd2dConfig* cfg = Hd2d_Config_Get();
    UpdateWindController(dt_sec, isOutdoorOpenSky && !isDungeonOrCave, cfg, out);
    EvaluateDayNightCycle(dt_sec, isOutdoorOpenSky && !isDungeonOrCave, cfg, out);

    float targetDarkness = 0.0f;
    if (gArea.lightType == 1 || gArea.lightType == 2) {
        const float lit = Clamp01((float)gArea.lightLevel / 256.0f);
        targetDarkness = Clamp01(1.0f - lit);
        out->suppress_dark_veil = (targetDarkness > 0.08f);
    }

    /* Style Bible targets per biome (DOCS/HD2D_STYLE_BIBLE.md). */
    float tgtAmb[3], tgtSunDir[3], tgtSun[3], tgtShadow[3], tgtFogRgb[3];
    float tgtVignette, tgtBloomThresh, tgtBloomKnee, tgtGodRays, tgtFogOp, tgtCastShad, tgtMicro, tgtAo;

    switch (biome) {
        case HD2D_BIOME_OVERWORLD:
            tgtAmb[0] = 0.80f; tgtAmb[1] = 0.82f; tgtAmb[2] = 0.86f;
            tgtSunDir[0] = -0.44f; tgtSunDir[1] = -0.58f; tgtSunDir[2] = 0.68f;
            tgtSun[0] = 0.34f; tgtSun[1] = 0.30f; tgtSun[2] = 0.21f;
            tgtShadow[0] = 0.60f; tgtShadow[1] = 0.69f; tgtShadow[2] = 0.88f;
            tgtVignette = 0.05f;
            tgtBloomThresh = 0.98f; tgtBloomKnee = 0.22f;
            tgtGodRays = 0.04f;
            tgtFogOp = 0.02f;
            tgtFogRgb[0] = 0.86f; tgtFogRgb[1] = 0.92f; tgtFogRgb[2] = 1.00f;
            tgtCastShad = 0.34f;
            tgtMicro = 0.052f;
            tgtAo = 0.24f;
            if (out->is_twilight_area) {
                /* Royal Valley moody twilight */
                tgtAmb[0] = 0.46f; tgtAmb[1] = 0.52f; tgtAmb[2] = 0.68f;
                tgtSun[0] = 0.18f; tgtSun[1] = 0.22f; tgtSun[2] = 0.34f;
                tgtFogOp = 0.20f;
                tgtFogRgb[0] = 0.42f; tgtFogRgb[1] = 0.50f; tgtFogRgb[2] = 0.72f;
                tgtVignette = 0.22f;
                tgtBloomThresh = 0.86f;
            } else if (out->is_swamp_area) {
                /* Castor Wilds misty swamp */
                tgtAmb[0] = 0.70f; tgtAmb[1] = 0.76f; tgtAmb[2] = 0.72f;
                tgtFogOp = 0.16f;
                tgtFogRgb[0] = 0.54f; tgtFogRgb[1] = 0.76f; tgtFogRgb[2] = 0.58f;
                tgtVignette = 0.10f;
            }
            break;

        case HD2D_BIOME_FOREST:
            tgtAmb[0] = 0.68f; tgtAmb[1] = 0.76f; tgtAmb[2] = 0.72f;
            tgtSunDir[0] = -0.48f; tgtSunDir[1] = -0.56f; tgtSunDir[2] = 0.67f;
            tgtSun[0] = 0.32f; tgtSun[1] = 0.30f; tgtSun[2] = 0.19f;
            tgtShadow[0] = 0.48f; tgtShadow[1] = 0.62f; tgtShadow[2] = 0.68f;
            tgtVignette = 0.12f;
            tgtBloomThresh = 0.94f; tgtBloomKnee = 0.24f;
            tgtGodRays = 0.26f;
            tgtFogOp = 0.13f;
            tgtFogRgb[0] = 0.62f; tgtFogRgb[1] = 0.84f; tgtFogRgb[2] = 0.72f;
            tgtCastShad = 0.36f;
            tgtMicro = 0.055f;
            tgtAo = 0.28f;
            break;

        case HD2D_BIOME_INTERIOR:
            tgtAmb[0] = 0.66f; tgtAmb[1] = 0.62f; tgtAmb[2] = 0.58f;
            tgtSunDir[0] = -0.36f; tgtSunDir[1] = -0.58f; tgtSunDir[2] = 0.73f;
            tgtSun[0] = 0.26f; tgtSun[1] = 0.23f; tgtSun[2] = 0.18f;
            tgtShadow[0] = 0.58f; tgtShadow[1] = 0.60f; tgtShadow[2] = 0.72f;
            tgtVignette = 0.12f;
            tgtBloomThresh = 0.92f; tgtBloomKnee = 0.24f;
            tgtGodRays = 0.12f;
            tgtFogOp = 0.04f;
            tgtFogRgb[0] = 0.82f; tgtFogRgb[1] = 0.76f; tgtFogRgb[2] = 0.68f;
            tgtCastShad = 0.30f;
            tgtMicro = 0.050f;
            tgtAo = 0.36f;
            break;

        case HD2D_BIOME_LAVA:
            tgtAmb[0] = 0.56f; tgtAmb[1] = 0.42f; tgtAmb[2] = 0.38f;
            tgtSunDir[0] = -0.18f; tgtSunDir[1] = -0.62f; tgtSunDir[2] = 0.76f;
            tgtSun[0] = 0.26f; tgtSun[1] = 0.18f; tgtSun[2] = 0.14f;
            tgtShadow[0] = 0.48f; tgtShadow[1] = 0.34f; tgtShadow[2] = 0.38f;
            tgtVignette = 0.20f;
            tgtBloomThresh = 0.84f; tgtBloomKnee = 0.28f;
            tgtGodRays = 0.05f;
            tgtFogOp = 0.10f;
            tgtFogRgb[0] = 0.72f; tgtFogRgb[1] = 0.30f; tgtFogRgb[2] = 0.16f;
            tgtCastShad = 0.34f;
            tgtMicro = 0.075f;
            tgtAo = 0.40f;
            break;

        case HD2D_BIOME_DUNGEON:
        default:
            tgtAmb[0] = 0.48f; tgtAmb[1] = 0.52f; tgtAmb[2] = 0.62f;
            tgtSunDir[0] = -0.20f; tgtSunDir[1] = -0.65f; tgtSunDir[2] = 0.73f;
            tgtSun[0] = 0.20f; tgtSun[1] = 0.22f; tgtSun[2] = 0.28f;
            tgtShadow[0] = 0.44f; tgtShadow[1] = 0.50f; tgtShadow[2] = 0.66f;
            tgtVignette = 0.18f;
            tgtBloomThresh = 0.88f; tgtBloomKnee = 0.26f;
            tgtGodRays = 0.06f;
            tgtFogOp = 0.16f;
            tgtFogRgb[0] = 0.34f; tgtFogRgb[1] = 0.44f; tgtFogRgb[2] = 0.66f;
            tgtCastShad = 0.40f;
            tgtMicro = 0.075f;
            tgtAo = 0.48f;
            if (out->area_id == AREA_TEMPLE_OF_DROPLETS) {
                tgtAmb[0] = 0.36f; tgtAmb[1] = 0.48f; tgtAmb[2] = 0.60f;
                tgtFogRgb[0] = 0.48f; tgtFogRgb[1] = 0.76f; tgtFogRgb[2] = 0.90f;
            }
            break;
    }

    if (targetDarkness > 0.01f) {
        const float darkMul = Lerp(1.0f, 0.14f, targetDarkness);
        tgtAmb[0] *= darkMul; tgtAmb[1] *= darkMul; tgtAmb[2] *= darkMul;
        tgtSun[0] *= darkMul; tgtSun[1] *= darkMul; tgtSun[2] *= darkMul;
        tgtVignette = std::max(tgtVignette, Lerp(0.20f, 0.46f, targetDarkness));
        tgtGodRays *= (1.0f - targetDarkness * 0.85f);
        tgtBloomThresh = std::min(tgtBloomThresh, 0.78f);
    }

    const float alpha = sSmooth.initialized ? Clamp01(1.0f - std::exp(-dt_sec / 0.25f)) : 1.0f;
    sSmooth.initialized = true;
    for (int i = 0; i < 3; ++i) {
        sSmooth.ambient[i] = Lerp(sSmooth.ambient[i], tgtAmb[i], alpha);
        sSmooth.sun_dir[i] = Lerp(sSmooth.sun_dir[i], tgtSunDir[i], alpha);
        sSmooth.sun_rgb[i] = Lerp(sSmooth.sun_rgb[i], tgtSun[i], alpha);
        sSmooth.shadow_tint[i] = Lerp(sSmooth.shadow_tint[i], tgtShadow[i], alpha);
        sSmooth.fog_rgb[i] = Lerp(sSmooth.fog_rgb[i], tgtFogRgb[i], alpha);
    }
    sSmooth.darkness = Lerp(sSmooth.darkness, targetDarkness, alpha);
    sSmooth.vignette = Lerp(sSmooth.vignette, tgtVignette, alpha);
    sSmooth.bloom_threshold = Lerp(sSmooth.bloom_threshold, tgtBloomThresh, alpha);
    sSmooth.bloom_knee = Lerp(sSmooth.bloom_knee, tgtBloomKnee, alpha);
    sSmooth.god_rays_opacity = Lerp(sSmooth.god_rays_opacity, tgtGodRays, alpha);
    sSmooth.fog_opacity = Lerp(sSmooth.fog_opacity, tgtFogOp, alpha);
    sSmooth.cast_shadow_opacity = Lerp(sSmooth.cast_shadow_opacity, tgtCastShad, alpha);
    sSmooth.micro_tex_amp = Lerp(sSmooth.micro_tex_amp, tgtMicro, alpha);
    sSmooth.contact_ao_amp = Lerp(sSmooth.contact_ao_amp, tgtAo, alpha);

    std::memcpy(out->ambient_rgb, sSmooth.ambient, sizeof(out->ambient_rgb));
    std::memcpy(out->sun_dir, sSmooth.sun_dir, sizeof(out->sun_dir));
    std::memcpy(out->sun_rgb, sSmooth.sun_rgb, sizeof(out->sun_rgb));
    std::memcpy(out->shadow_tint, sSmooth.shadow_tint, sizeof(out->shadow_tint));
    std::memcpy(out->fog_rgb, sSmooth.fog_rgb, sizeof(out->fog_rgb));
    out->darkness = sSmooth.darkness;
    out->vignette_strength = sSmooth.vignette;
    out->bloom_threshold = sSmooth.bloom_threshold;
    out->bloom_knee = sSmooth.bloom_knee;
    out->god_rays_opacity = sSmooth.god_rays_opacity;
    out->fog_opacity = sSmooth.fog_opacity;
    out->cast_shadow_opacity = sSmooth.cast_shadow_opacity;
    out->micro_tex_amp = sSmooth.micro_tex_amp;
    out->contact_ao_amp = sSmooth.contact_ao_amp;

    /* Exact camera scroll (world & room-local) + screen shake. */
    const int scrollX = (int)gRoomControls.scroll_x;
    const int scrollY = (int)gRoomControls.scroll_y;
    const int shakeX = (int)gRoomControls.aff_x;
    const int shakeY = (int)gRoomControls.aff_y;
    const int scrollLocalX = scrollX - (int)gRoomControls.origin_x + shakeX;
    const int scrollLocalY = scrollY - (int)gRoomControls.origin_y + shakeY;

    /* World-space camera anchor in logical GBA pixels (zero-slide). */
    out->world_scroll_x = (float)(scrollX + shakeX);
    out->world_scroll_y = (float)(scrollY + shakeY);

    BuildOccluderAndMaterialGrids(out, scrollLocalX, scrollLocalY, (int)gRoomControls.width, (int)gRoomControls.height,
                                  biome);
    CollectEntityLightsAndActions(out, scrollX, scrollY, shakeX, shakeY, frame_width, frame_height, biome,
                                  out->darkness);
    CollectTileLights(out, scrollLocalX, scrollLocalY, scrollX + shakeX, scrollY + shakeY, (int)gRoomControls.width,
                      (int)gRoomControls.height, frame_width, frame_height);
    if (biome == HD2D_BIOME_INTERIOR) {
        CollectInteriorPhysicalLights(out, scrollLocalX, scrollLocalY, scrollX + shakeX, scrollY + shakeY,
                                      (int)gRoomControls.width, (int)gRoomControls.height, frame_width, frame_height);
    }
}
