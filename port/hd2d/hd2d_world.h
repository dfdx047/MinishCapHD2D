// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_world.h — Read-only C-struct world collector for the HD-2D pipeline.
 *
 * Collects per-frame:
 *   - 5-biome Style Bible lighting/atmosphere/grading state (smooth ~0.25s lerp)
 *   - Dynamic lights (up to 64 in logical GBA screen pixels)
 *   - 8x8 sub-quadrant collision OccluderTex (52x24 R8_UNORM)
 *   - 8x8 semantic MaterialMapTex (52x24 RGBA8_UNORM: material ID, liquid shoreline
 *     edge mask, occluder copy, special emissive/depth flags)
 *   - World-space scroll origin for zero-slide micro-textures, water, god rays & particles
 *   - HUD/emissive/decal 128-bit OAM masks
 *   - Player & room VFX emitter cues (sword charge, water wading, torches, portals)
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HD2D_MAX_LIGHTS 64
#define HD2D_MAX_EMBER_EMITTERS 16
#define HD2D_MAX_PORTAL_EMITTERS 4
#define HD2D_OCC_W 52 /* Covers up to 384px + 16px margin at 8px/cell (416px) */
#define HD2D_OCC_H 24 /* Covers 160px + 16px margin at 8px/cell (192px) */

typedef enum Hd2dBiome {
    HD2D_BIOME_OVERWORLD = 0, /* Hyrule Town/Field, Lake Hylia, Mt. Crenel, Castle Garden */
    HD2D_BIOME_FOREST = 1,    /* Minish Woods, Minish Village, Tree Interiors, Deepwood Entry */
    HD2D_BIOME_INTERIOR = 2,  /* Houses, Hyrule Castle, Sanctuary, Dojos, Wind Tribe Tower */
    HD2D_BIOME_DUNGEON = 3,   /* Deepwood Shrine, Fortress/Palace of Winds, Droplets, Royal Crypt */
    HD2D_BIOME_LAVA = 4,      /* Cave of Flames, Melari's Mine, volcanic caves */
    HD2D_BIOME_COUNT
} Hd2dBiome;

/* Semantic material IDs encoded into MaterialMapTex.R as (id * 25 / 255.0). */
typedef enum Hd2dMaterialId {
    HD2D_MAT_DIRT = 0,
    HD2D_MAT_STONE = 1,
    HD2D_MAT_GRASS = 2,
    HD2D_MAT_WOOD = 3,
    HD2D_MAT_WATER = 4,
    HD2D_MAT_ICE = 5,
    HD2D_MAT_SWAMP = 6,
    HD2D_MAT_LAVA = 7,
    HD2D_MAT_METAL_EMISSIVE = 8,
    HD2D_MAT_PORTAL = 9,
} Hd2dMaterialId;

/* Light flag bits (packed into Hd2dGpuLight::flags_seed low 8 bits). */
enum {
    HD2D_LIGHT_FLAG_CASTS_SHADOW = (1u << 0),
    HD2D_LIGHT_FLAG_FLICKER = (1u << 1),
    HD2D_LIGHT_FLAG_EMISSIVE_HALO = (1u << 2),
    HD2D_LIGHT_FLAG_SOFT_PULSE = (1u << 3),
};

/* std140 GPU light entry (32 bytes = 2 x vec4; 64 lights = 2048 bytes). */
typedef struct Hd2dGpuLight {
    float pos_x;     /* screen-space X in logical GBA px [0..frame_w] */
    float pos_y;     /* screen-space Y in logical GBA px [0..160] */
    float radius;    /* falloff radius in logical GBA px */
    float intensity; /* linear light intensity */

    float r;
    float g;
    float b;
    float flags_seed; /* bitfield flags in low 8 bits + flicker seed in bits 8..15 */
} Hd2dGpuLight;

typedef struct Hd2dWorldSnapshot {
    bool is_gameplay;
    bool hud_isolated;
    bool suppress_dark_veil; /* true when LightManager dark BG3 veil is replaced by HD-2D lighting */
    int biome;               /* Hd2dBiome */
    int area_id;
    int room_id;
    int tileset_id;
    bool is_swamp_area;
    bool is_twilight_area;
    bool is_clean_interior; /* normal houses/shops/buildings (lightType==0, not dungeon/cave/overworld): 100% clean bypass */

    /* Temporally smoothed (~0.25s) scene lighting & Style Bible parameters. */
    float ambient_rgb[3];
    float sun_dir[3]; /* normalized 2.5D directional key light */
    float sun_rgb[3];
    float shadow_tint[3]; /* cool fill tint in shadowed areas */
    float darkness;       /* 0 = bright room, 1 = deep dark room */
    float vignette_strength;
    float effect_weight; /* 0..1: smoothly attenuated to 0 during black/white fades & menus */

    /* Style Bible smoothed visual parameters. */
    float bloom_threshold;
    float bloom_knee;
    float god_rays_opacity;
    float fog_opacity;
    float fog_rgb[3];
    float cast_shadow_opacity;
    float micro_tex_amp;
    float contact_ao_amp;

    /* World-space camera scroll in logical GBA pixels (zero-slide anchoring). */
    float world_scroll_x;
    float world_scroll_y;

    /* Sub-tile scroll alignment for OccluderTex & MaterialMapTex sampling:
     * screen pixel (sx, sy) -> cell ((sx + occ_offset_x) / 8.0, (sy + occ_offset_y) / 8.0). */
    float occ_offset_x;
    float occ_offset_y;
    uint8_t occluder[HD2D_OCC_W * HD2D_OCC_H];            /* R8_UNORM: 0=open, 255=solid */
    uint8_t material_map[HD2D_OCC_W * HD2D_OCC_H * 4];    /* RGBA8_UNORM: R=matId*25, G=shore, B=occ, A=aux */

    /* 128-bit OAM slot masks (4 x u32, bit i%32 in word i/32). */
    uint32_t hud_oam_mask[4];
    uint32_t emissive_oam_mask[4];
    uint32_t decal_oam_mask[4];

    /* Dynamic lights (0..HD2D_MAX_LIGHTS). */
    int light_count;
    Hd2dGpuLight lights[HD2D_MAX_LIGHTS];

    /* Gameplay action & particle emitter cues (world & screen coordinates). */
    bool player_valid;
    float player_screen_x;
    float player_screen_y;
    float player_world_x;
    float player_world_y;
    bool player_moving;
    bool player_wading_water;
    bool player_charging_sword;
    int ember_emitter_count;
    float ember_emitters[HD2D_MAX_EMBER_EMITTERS][2];   /* world (x, y) */
    int portal_emitter_count;
    float portal_emitters[HD2D_MAX_PORTAL_EMITTERS][2]; /* world (x, y) */

    /* Elapsed time in seconds for organic flicker / water / atmosphere / particles. */
    float time_sec;

    /* Living World: Intermittent Gusting Wind (Overworld only; 0 in interiors/dungeons). */
    float wind_strength; /* 0.0 during calm, ~0.4..1.4 during active gust */
    float wind_dir_x;    /* normalized gust travel X */
    float wind_dir_y;    /* normalized gust travel Y */
    float wind_phase;    /* continuously advancing gust wave phase */

    /* Full Continuous Day/Night Cycle (24 min default; persisted in Hd2dConfig). */
    bool day_night_active;       /* true when overworld/forest uses continuous day/night */
    float game_hour;             /* 0.0 .. 24.0 */
    float night_factor;          /* 0.0 = day, 1.0 = full moonlight night */
    float day_sun_azimuth_deg;   /* dynamic sun/moon azimuth */
    float day_sun_elevation_deg; /* dynamic sun/moon elevation */
    float day_sun_rgb[3];        /* directional key color */
    float day_ambient_rgb[3];    /* sky ambient fill */
    float day_shadow_tint[3];    /* dynamic shadow tint */
    float day_fog_rgb[3];        /* sky/atmosphere fog color */
} Hd2dWorldSnapshot;

void Hd2d_World_ResetSmoothing(void);
void Hd2d_World_SetHour(float hour);
float Hd2d_World_GetHour(void);
void Hd2d_World_Collect(Hd2dWorldSnapshot* out, int frame_width, int frame_height, float dt_sec);
const char* Hd2d_Biome_Name(int biome);

#ifdef __cplusplus
}
#endif
