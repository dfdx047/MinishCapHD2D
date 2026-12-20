/*
 * hd2d_world.cpp — Read-only C-struct collector for the HD-2D core pipeline.
 *
 * Strictly read-only access to game globals (gMain, gRoomControls, gArea,
 * gAreaMetadata, gPlayerEntity, gPlayerState, gEntityLists[0..8], gMapBottom,
 * gMapTop, gFadeControl, gScreen, gPortVoxelOamTags). Zero game-state mutation.
 */

#include "hd2d_world.h"

#include <algorithm>
#include <cmath>
#include <cstring>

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
#include "tiles.h"
#undef this
#include "port_gba_mem.h"
#include "port_voxel.h"
}

namespace {

struct SmoothBiomeState {
    bool initialized = false;
    float ambient[3] = { 0.85f, 0.83f, 0.78f };
    float sun_dir[3] = { -0.45f, -0.60f, 0.66f };
    float sun_rgb[3] = { 0.35f, 0.31f, 0.22f };
    float shadow_tint[3] = { 0.56f, 0.64f, 0.82f };
    float darkness = 0.0f;
    float vignette = 0.05f;
    float time_sec = 0.0f;
};

SmoothBiomeState sSmooth;

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

/* Pack 4-bit flags + 8-bit flicker seed into a single float with exact integer
 * precision (values < 2^23 are exact in IEEE-754 float32). */
float PackFlagsSeed(uint32_t flags, uint32_t seed) {
    uint32_t packed = (flags & 0xFFu) | ((seed & 0xFFu) << 8u);
    return static_cast<float>(packed);
}

void PushLight(Hd2dWorldSnapshot* out, float sx, float sy, float radius, float intensity, float r, float g, float b,
               uint32_t flags, uint32_t seed, int frame_w, int frame_h) {
    if (radius <= 1.0f || intensity <= 0.005f) {
        return;
    }
    /* Cull lights completely outside the viewport (+radius margin). */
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

    /* Buffer full: replace weakest existing light if the new one is stronger. */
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

/* Classify biome from gAreaMetadata + AreaID (overworld, dungeon, cave/interior). */
Hd2dBiome ClassifyBiome(int areaId) {
    const uint8_t flags = gArea.areaMetadata;
    if ((flags & AR_IS_OVERWORLD) != 0u) {
        return HD2D_BIOME_OVERWORLD;
    }
    if ((flags & AR_IS_DUNGEON) != 0u) {
        return HD2D_BIOME_DUNGEON;
    }
    if ((flags & AR_IS_MOLE_CAVE) != 0u) {
        return HD2D_BIOME_CAVE_INTERIOR;
    }
    /* Royal Valley (0x09) and Dark Hyrule Castle (0x88..0x8D) overrides if needed. */
    if (areaId >= 0x48 && areaId <= 0x8F) {
        return HD2D_BIOME_DUNGEON;
    }
    return HD2D_BIOME_CAVE_INTERIOR;
}

/* Extract sub-quadrant solidity (8x8 px) matching src/movement.c:316-322:
 *   bit 3 (0x8) = Top-Left     (qx=0, qy=0)
 *   bit 2 (0x4) = Top-Right    (qx=1, qy=0)
 *   bit 1 (0x2) = Bottom-Left  (qx=0, qy=1)
 *   bit 0 (0x1) = Bottom-Right (qx=1, qy=1)
 */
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
    /* Special collision codes: pits (0x21), water (0x24/0x30), lava (0x25) do
     * NOT block light rays. Other solid-wall specials (>=0x40) cast light shadows. */
    if (colByte == 0x21u || colByte == 0x24u || colByte == 0x25u || colByte == 0x30u) {
        return 0u;
    }
    if (colByte >= 0x10u && colByte <= 0x1Du) {
        /* Slopes / ledges / half-blocks: cast softer partial occlusion. */
        return 140u;
    }
    return 0u;
}

void BuildOccluderGrid(Hd2dWorldSnapshot* out, int scrollLocalX, int scrollLocalY, int roomW, int roomH) {
    std::memset(out->occluder, 0, sizeof(out->occluder));

    /* Align grid origin to an 8-pixel sub-tile boundary just before the camera
     * (1 cell = 8px margin on left/top so raymarching near borders stays clean). */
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
            out->occluder[cy * HD2D_OCC_W + cx] = occ;
        }
    }
}

void CollectTileLights(Hd2dWorldSnapshot* out, int scrollLocalX, int scrollLocalY, int roomW, int roomH, int frame_w,
                       int frame_h) {
    const int maxTileX = std::min(64, (roomW + 15) / 16);
    const int maxTileY = std::min(64, (roomH + 15) / 16);
    const int tx0 = std::max(0, (scrollLocalX - 16) / 16);
    const int ty0 = std::max(0, (scrollLocalY - 16) / 16);
    const int tx1 = std::min(maxTileX - 1, (scrollLocalX + frame_w + 16) / 16);
    const int ty1 = std::min(maxTileY - 1, (scrollLocalY + frame_h + 16) / 16);
    const bool hasTop = (gMapTop.bgSettings != nullptr);

    /* Cluster lava tiles on a 4x4 metatile (64x64px) macro-grid so Cave of Flames
     * never exhausts the 64-light budget while still giving rich warm magma bounce. */
    struct LavaCluster {
        float sumX = 0.0f;
        float sumY = 0.0f;
        int count = 0;
    };
    LavaCluster lavaClusters[16]; /* 4x4 coarse screen buckets */

    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            const int tileIdx = (ty << 6) | tx;
            const float sx = (float)(tx * 16 + 8 - scrollLocalX);
            const float sy = (float)(ty * 16 + 8 - scrollLocalY);
            const uint32_t seed = (uint32_t)((tx * 37 + ty * 91) & 0xFF);

            /* Check bottom & top map tile types for lit torches / fireplaces. */
            const uint16_t mdBot = gMapBottom.mapData[tileIdx];
            const uint16_t ttBot = (mdBot < 0x4000u && mdBot < 2048u) ? gMapBottom.tileTypes[mdBot] : 0u;
            uint16_t ttTop = 0u;
            uint16_t mdTop = 0u;
            if (hasTop) {
                mdTop = gMapTop.mapData[tileIdx];
                ttTop = (mdTop < 0x4000u && mdTop < 2048u) ? gMapTop.tileTypes[mdTop] : 0u;
            }

            if (ttBot == TILE_TYPE_118 || ttBot == TILE_TYPE_119 || ttTop == TILE_TYPE_118 || ttTop == TILE_TYPE_119) {
                PushLight(out, sx, sy - 3.0f, 76.0f, 1.30f, 1.00f, 0.62f, 0.24f,
                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed,
                          frame_w, frame_h);
            } else if (mdBot == SPECIAL_TILE_97 || mdTop == SPECIAL_TILE_97) {
                PushLight(out, sx, sy, 86.0f, 1.40f, 1.00f, 0.56f, 0.20f,
                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed,
                          frame_w, frame_h);
            }

            const uint8_t act = gMapBottom.actTiles[tileIdx];
            if (act == ACT_TILE_61) {
                /* Minish portal tile — soft cyan/emerald magical glow. */
                PushLight(out, sx, sy, 54.0f, 0.80f, 0.28f, 0.95f, 0.85f,
                          HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
            } else if (act == ACT_TILE_90) {
                /* Molten lava — accumulate into coarse screen cluster. */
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
        PushLight(out, cx, cy, 78.0f + 26.0f * scale, 0.55f + 0.45f * scale, 1.00f, 0.34f, 0.08f,
                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, (uint32_t)(i * 19 + 7), frame_w, frame_h);
    }
}

void CollectEntityLights(Hd2dWorldSnapshot* out, int scrollX, int scrollY, int shakeX, int shakeY, int frame_w,
                         int frame_h, Hd2dBiome biome, float darkness) {
    /* 1. Player dynamic lighting (Lantern / Burning / Subtle dark-room readability). */
    const float px = (float)(gPlayerEntity.base.x.HALF.HI - scrollX - shakeX);
    const float py = (float)(gPlayerEntity.base.y.HALF.HI + gPlayerEntity.base.z.HALF.HI - scrollY - shakeY) - 6.0f;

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
        PushLight(out, lx, ly, 128.0f, 1.55f, 1.00f, 0.72f, 0.34f,
                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 17u, frame_w,
                  frame_h);
        MarkEmissiveOamNear(out, lx, ly, 14.0f);
    }
    if (isBurning) {
        PushLight(out, px, py, 96.0f, 1.70f, 1.00f, 0.42f, 0.12f,
                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, 43u, frame_w,
                  frame_h);
        MarkEmissiveOamNear(out, px, py, 16.0f);
    }
    if (!hasLantern && (biome != HD2D_BIOME_OVERWORLD || darkness > 0.25f)) {
        /* Discreet personal visibility halo around Link in dungeons/caves so
         * gameplay stays 100% readable even without the flame lantern. */
        const float rad = (darkness > 0.25f) ? 62.0f : 56.0f;
        const float inten = (darkness > 0.25f) ? 0.58f : 0.30f;
        PushLight(out, px, py, rad, inten, 0.90f, 0.88f, 0.80f, HD2D_LIGHT_FLAG_CASTS_SHADOW, 3u, frame_w, frame_h);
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
            const uint32_t seed = (uint32_t)((((uintptr_t)e >> 4) ^ (uint32_t)(e->id * 13 + e->kind * 7)) & 0xFFu);

            if (e->kind == OBJECT) {
                switch (e->id) {
                    case FLAME:
                        if (e->spriteSettings.draw != 0) {
                            PushLight(out, sx, sy - 4.0f, 84.0f, 1.40f, 1.00f, 0.60f, 0.22f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        }
                        break;
                    case LIT_AREA:
                        if (e->action == 1) {
                            PushLight(out, sx, sy, 92.0f, 1.35f, 1.00f, 0.68f, 0.30f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                        }
                        break;
                    case LAMP:
                    case FIREPLACE:
                    case BAKER_OVEN:
                        PushLight(out, sx, sy - 4.0f, 88.0f, 1.35f, 1.00f, 0.62f, 0.24f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 16.0f);
                        break;
                    case LINK_FIRE:
                        PushLight(out, sx, sy - 4.0f, 72.0f, 1.45f, 1.00f, 0.45f, 0.14f,
                                  HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case LIGHTABLE_SWITCH:
                        if (e->frameIndex == 1) {
                            PushLight(out, sx, sy - 4.0f, 74.0f, 1.25f, 1.00f, 0.68f, 0.26f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        }
                        break;
                    case MINISH_LIGHT:
                        PushLight(out, sx, sy - 3.0f, 64.0f, 1.10f, 0.72f, 1.00f, 0.68f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_SOFT_PULSE |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 3.0f, 12.0f);
                        break;
                    case MINISH_PORTAL_STONE:
                    case JAR_PORTAL:
                    case MINISH_PORTAL_CLOSEUP:
                        if (e->spriteSettings.draw != 0 || e->action >= 3) {
                            PushLight(out, sx, sy - 2.0f, 76.0f, 1.15f, 0.26f, 0.96f, 0.88f,
                                      HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_SOFT_PULSE |
                                          HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                      seed, frame_w, frame_h);
                            MarkEmissiveOamNear(out, sx, sy - 2.0f, 18.0f);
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
                        PushLight(out, sx, sy, 78.0f, 1.15f, cr, cg, cb,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy, 18.0f);
                        break;
                    }
                    case WINDCREST:
                    case WIND_TRIBE_TELEPORTER:
                    case LIGHT_RAY:
                    case LIGHT_DOOR:
                        PushLight(out, sx, sy - 4.0f, 82.0f, 0.95f, 0.85f, 0.96f, 1.00f,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 18.0f);
                        break;
                    case FAIRY:
                    case GREAT_FAIRY:
                        PushLight(out, sx, sy - 6.0f, 62.0f, 1.05f, 0.96f, 0.88f, 1.00f,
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
                                PushLight(out, sx, sy, 118.0f, 2.00f, 1.00f, 0.58f, 0.18f,
                                          HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 26.0f);
                                break;
                            case FX_FIRE:
                                PushLight(out, sx, sy, 68.0f, 1.30f, 1.00f, 0.48f, 0.14f,
                                          HD2D_LIGHT_FLAG_FLICKER | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w,
                                          frame_h);
                                MarkEmissiveOamNear(out, sx, sy, 16.0f);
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
                        PushLight(out, sx, sy, 54.0f, 1.05f, 0.72f, 0.92f, 1.00f,
                                  HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy, 14.0f);
                        break;
                    default:
                        break;
                }
            } else if (e->kind == PLAYER_ITEM) {
                switch (e->id) {
                    case PL_ITEM_BOMB: {
                        const bool exploding = (e->action == 3);
                        const float rad = exploding ? 116.0f : 48.0f;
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
                        PushLight(out, sx, sy - 4.0f, 56.0f, 1.15f, 0.52f, 0.90f, 1.00f,
                                  HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case PL_ITEM_PACCI_CANE_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 52.0f, 1.10f, 0.92f, 0.45f, 1.00f,
                                  HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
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
                        PushLight(out, sx, sy - 4.0f, 60.0f, 1.15f, 0.50f, 0.85f, 1.00f,
                                  HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 14.0f);
                        break;
                    case V1_DARK_MAGIC_PROJECTILE:
                    case V1_EYE_LASER:
                    case V2_PROJECTILE:
                        PushLight(out, sx, sy - 4.0f, 64.0f, 1.20f, 0.84f, 0.32f, 1.00f,
                                  HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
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

} // namespace

extern "C" void Hd2d_World_ResetSmoothing(void) {
    sSmooth.initialized = false;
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

    /* Exact gameplay & HUD isolation gate mapped in DOCS/HD2D_MAP.md. */
    const bool inGameMain = (gMain.task == TASK_GAME && gMain.state == GAMETASK_MAIN &&
                             gMain.substate != GAMEMAIN_SUBTASK && gMain.substate != GAMEMAIN_BARRELUPDATE);
    const bool validRoom = (gMapBottom.bgSettings != nullptr && gRoomControls.width > 0 &&
                            gRoomControls.width <= 1024 && gRoomControls.height > 0 && gRoomControls.height <= 1024);

    out->is_gameplay = inGameMain && validRoom;
    out->hud_isolated = out->is_gameplay;
    out->area_id = (int)gRoomControls.area;
    out->room_id = (int)gRoomControls.room;

    /* Classify OAM slots from the VBlank-latched gPortVoxelOamTags[128]. */
    for (int i = 0; i < 128; ++i) {
        const uint8_t kind = gPortVoxelOamTags[i].kind;
        if (kind == PORT_VOXEL_OAM_HUD) {
            out->hud_oam_mask[i >> 5] |= (1u << (i & 31));
        } else if (kind == PORT_VOXEL_OAM_DECAL) {
            out->decal_oam_mask[i >> 5] |= (1u << (i & 31));
        }
    }

    /* Fade attenuation: smoothly scale HD-2D effect toward 0 during palette
     * fades or hardware BLDY fades so black/white transitions never flash. */
    float fadeFactor = 1.0f;
    if (gFadeControl.active) {
        /* progress runs 0..256 (0 = clear, 256 = fully faded out). */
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
        return;
    }

    out->effect_weight = fadeFactor;

    const Hd2dBiome biome = ClassifyBiome(out->area_id);
    out->biome = (int)biome;

    /* Dark room detection via gArea.lightType / gArea.lightLevel.
     * In dark rooms (lightType == 1 or 2), LightManager puts a solid black
     * alpha-blended BG3 veil at priority 0. Suppress that crude 2D veil in MRT
     * and drive authentic 2D darkness + dynamic lantern/torch lighting instead. */
    float targetDarkness = 0.0f;
    if (gArea.lightType == 1 || gArea.lightType == 2) {
        /* lightLevel: 0 = pitch dark, 256 = fully lit room. */
        const float lit = Clamp01((float)gArea.lightLevel / 256.0f);
        targetDarkness = Clamp01(1.0f - lit);
        out->suppress_dark_veil = (targetDarkness > 0.08f);
    }

    /* Target biome lighting palette. */
    float tgtAmb[3];
    float tgtSunDir[3];
    float tgtSun[3];
    float tgtShadow[3];
    float tgtVignette;

    if (biome == HD2D_BIOME_OVERWORLD) {
        /* Golden daylight key + cool sky bounce in shadows (preserves Capcom palette). */
        tgtAmb[0] = 0.78f;
        tgtAmb[1] = 0.80f;
        tgtAmb[2] = 0.84f;
        tgtSunDir[0] = -0.44f;
        tgtSunDir[1] = -0.58f;
        tgtSunDir[2] = 0.68f;
        tgtSun[0] = 0.36f;
        tgtSun[1] = 0.32f;
        tgtSun[2] = 0.22f;
        tgtShadow[0] = 0.62f;
        tgtShadow[1] = 0.70f;
        tgtShadow[2] = 0.88f;
        tgtVignette = 0.06f;

        /* Royal Valley (0x09) has a moody twilight/graveyard atmosphere. */
        if (out->area_id == 0x09) {
            tgtAmb[0] = 0.48f;
            tgtAmb[1] = 0.54f;
            tgtAmb[2] = 0.68f;
            tgtSun[0] = 0.20f;
            tgtSun[1] = 0.24f;
            tgtSun[2] = 0.34f;
            tgtVignette = 0.22f;
        }
    } else if (biome == HD2D_BIOME_DUNGEON) {
        /* Rich dramatic dungeon penumbra so torches & lantern pop vividly. */
        tgtAmb[0] = 0.36f;
        tgtAmb[1] = 0.40f;
        tgtAmb[2] = 0.49f;
        tgtSunDir[0] = -0.20f;
        tgtSunDir[1] = -0.65f;
        tgtSunDir[2] = 0.73f;
        tgtSun[0] = 0.14f;
        tgtSun[1] = 0.15f;
        tgtSun[2] = 0.20f;
        tgtShadow[0] = 0.30f;
        tgtShadow[1] = 0.36f;
        tgtShadow[2] = 0.52f;
        tgtVignette = 0.28f;

        /* Cave of Flames (0x50..0x51): warm volcanic bounce. */
        if (out->area_id == 0x50 || out->area_id == 0x51) {
            tgtAmb[0] = 0.44f;
            tgtAmb[1] = 0.32f;
            tgtAmb[2] = 0.30f;
            tgtShadow[0] = 0.38f;
            tgtShadow[1] = 0.24f;
            tgtShadow[2] = 0.26f;
        } else if (out->area_id == 0x60) {
            /* Temple of Droplets: crisp icy cyan ambient. */
            tgtAmb[0] = 0.36f;
            tgtAmb[1] = 0.48f;
            tgtAmb[2] = 0.58f;
        }
    } else {
        /* Caves & house interiors: cozy warm-neutral penumbra. */
        tgtAmb[0] = 0.52f;
        tgtAmb[1] = 0.50f;
        tgtAmb[2] = 0.52f;
        tgtSunDir[0] = -0.25f;
        tgtSunDir[1] = -0.60f;
        tgtSunDir[2] = 0.76f;
        tgtSun[0] = 0.20f;
        tgtSun[1] = 0.18f;
        tgtSun[2] = 0.16f;
        tgtShadow[0] = 0.44f;
        tgtShadow[1] = 0.46f;
        tgtShadow[2] = 0.58f;
        tgtVignette = 0.18f;
    }

    /* Dark rooms pull ambient down proportionally while keeping dynamic lights bright. */
    if (targetDarkness > 0.01f) {
        const float darkMul = Lerp(1.0f, 0.14f, targetDarkness);
        tgtAmb[0] *= darkMul;
        tgtAmb[1] *= darkMul;
        tgtAmb[2] *= darkMul;
        tgtSun[0] *= darkMul;
        tgtSun[1] *= darkMul;
        tgtSun[2] *= darkMul;
        tgtVignette = std::max(tgtVignette, Lerp(0.20f, 0.46f, targetDarkness));
    }

    /* Temporal smoothing (~0.25s time constant) prevents harsh jumps between rooms. */
    const float alpha = sSmooth.initialized ? Clamp01(1.0f - std::exp(-dt_sec / 0.25f)) : 1.0f;
    sSmooth.initialized = true;
    for (int i = 0; i < 3; ++i) {
        sSmooth.ambient[i] = Lerp(sSmooth.ambient[i], tgtAmb[i], alpha);
        sSmooth.sun_dir[i] = Lerp(sSmooth.sun_dir[i], tgtSunDir[i], alpha);
        sSmooth.sun_rgb[i] = Lerp(sSmooth.sun_rgb[i], tgtSun[i], alpha);
        sSmooth.shadow_tint[i] = Lerp(sSmooth.shadow_tint[i], tgtShadow[i], alpha);
    }
    sSmooth.darkness = Lerp(sSmooth.darkness, targetDarkness, alpha);
    sSmooth.vignette = Lerp(sSmooth.vignette, tgtVignette, alpha);

    std::memcpy(out->ambient_rgb, sSmooth.ambient, sizeof(out->ambient_rgb));
    std::memcpy(out->sun_dir, sSmooth.sun_dir, sizeof(out->sun_dir));
    std::memcpy(out->sun_rgb, sSmooth.sun_rgb, sizeof(out->sun_rgb));
    std::memcpy(out->shadow_tint, sSmooth.shadow_tint, sizeof(out->shadow_tint));
    out->darkness = sSmooth.darkness;
    out->vignette_strength = sSmooth.vignette;

    /* Camera scroll (world & room-local) + screen shake. */
    const int scrollX = (int)gRoomControls.scroll_x;
    const int scrollY = (int)gRoomControls.scroll_y;
    const int shakeX = (int)gRoomControls.aff_x;
    const int shakeY = (int)gRoomControls.aff_y;
    const int scrollLocalX = scrollX - (int)gRoomControls.origin_x + shakeX;
    const int scrollLocalY = scrollY - (int)gRoomControls.origin_y + shakeY;

    BuildOccluderGrid(out, scrollLocalX, scrollLocalY, (int)gRoomControls.width, (int)gRoomControls.height);
    CollectEntityLights(out, scrollX, scrollY, shakeX, shakeY, frame_width, frame_height, biome, out->darkness);
    CollectTileLights(out, scrollLocalX, scrollLocalY, (int)gRoomControls.width, (int)gRoomControls.height, frame_width,
                      frame_height);
}
