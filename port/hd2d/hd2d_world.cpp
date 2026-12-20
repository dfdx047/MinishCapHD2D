/*
 * hd2d_world.cpp — Read-only C-struct collector for the HD-2D pipeline.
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

    /* Forest / Minish Woods canopy areas. */
    if (areaId == AREA_MINISH_WOODS || areaId == AREA_MINISH_VILLAGE || areaId == AREA_MINISH_PATHS ||
        areaId == AREA_TREE_INTERIORS || areaId == AREA_DEEPWOOD_SHRINE_ENTRY || areaId == AREA_MINISH_HOUSE_INTERIORS) {
        return HD2D_BIOME_FOREST;
    }

    /* Castle / Houses / Sanctuary / Wind Tower interiors. */
    if (areaId == AREA_HOUSE_INTERIORS_1 || areaId == AREA_HOUSE_INTERIORS_2 || areaId == AREA_HOUSE_INTERIORS_3 ||
        areaId == AREA_HOUSE_INTERIORS_4 || areaId == AREA_DOJOS || areaId == AREA_HYRULE_CASTLE ||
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
                    case BAKER_OVEN:
                        PushLight(out, sx, sy - 4.0f, 90.0f, 1.38f, 1.00f, 0.64f, 0.26f,
                                  HD2D_LIGHT_FLAG_CASTS_SHADOW | HD2D_LIGHT_FLAG_FLICKER |
                                      HD2D_LIGHT_FLAG_EMISSIVE_HALO,
                                  seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 16.0f);
                        PushEmberEmitter(out, wx, wy - 4.0f);
                        break;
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
                    case LIGHT_RAY:
                    case LIGHT_DOOR:
                        PushLight(out, sx, sy - 4.0f, 84.0f, 0.96f, 0.85f, 0.96f, 1.00f,
                                  HD2D_LIGHT_FLAG_SOFT_PULSE | HD2D_LIGHT_FLAG_EMISSIVE_HALO, seed, frame_w, frame_h);
                        MarkEmissiveOamNear(out, sx, sy - 4.0f, 18.0f);
                        break;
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

} // namespace

extern "C" void Hd2d_World_ResetSmoothing(void) {
    sSmooth.initialized = false;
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
    out->is_clean_interior = (!isOutdoorOpenSky && !isDungeonOrCave && gArea.lightType == 0);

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

    if (!out->is_clean_interior) {
        BuildOccluderAndMaterialGrids(out, scrollLocalX, scrollLocalY, (int)gRoomControls.width, (int)gRoomControls.height,
                                      biome);
        CollectEntityLightsAndActions(out, scrollX, scrollY, shakeX, shakeY, frame_width, frame_height, biome,
                                      out->darkness);
        CollectTileLights(out, scrollLocalX, scrollLocalY, scrollX + shakeX, scrollY + shakeY, (int)gRoomControls.width,
                          (int)gRoomControls.height, frame_width, frame_height);
    }
}
