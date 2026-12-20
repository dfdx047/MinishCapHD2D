#pragma once
/*
 * hd2d_world.h — Read-only C-struct world collector for the HD-2D pipeline.
 *
 * Collects per-frame biome/darkness state, dynamic lights (up to 64 in GBA
 * screen pixels), 8x8 sub-quadrant collision occluder grid, HUD/emissive OAM
 * bitmasks, and fade attenuation without mutating any game state.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HD2D_MAX_LIGHTS 64
#define HD2D_OCC_W 52 /* Covers up to 384px + 16px margin at 8px/cell (416px) */
#define HD2D_OCC_H 24 /* Covers 160px + 16px margin at 8px/cell (192px) */

typedef enum Hd2dBiome {
    HD2D_BIOME_OVERWORLD = 0,
    HD2D_BIOME_DUNGEON = 1,
    HD2D_BIOME_CAVE_INTERIOR = 2,
} Hd2dBiome;

/* Light flag bits (packed into Hd2dGpuLight::colorFlags.w as float bits / uint). */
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
    float flags_seed; /* bitfield flags in low bits + flicker seed via separate packing */
} Hd2dGpuLight;

typedef struct Hd2dWorldSnapshot {
    bool is_gameplay;
    bool hud_isolated;
    bool suppress_dark_veil; /* true when LightManager dark BG3 veil is replaced by HD-2D lighting */
    int biome;               /* Hd2dBiome */
    int area_id;
    int room_id;

    /* Temporally smoothed (~0.25s) scene lighting parameters. */
    float ambient_rgb[3];
    float sun_dir[3]; /* normalized 2.5D directional key light (Overworld golden sun) */
    float sun_rgb[3];
    float shadow_tint[3]; /* cool fill tint in shadowed areas */
    float darkness;       /* 0 = bright room, 1 = deep dark room */
    float vignette_strength;
    float effect_weight; /* 0..1: smoothly attenuated to 0 during black/white fades & menus */

    /* Sub-tile scroll alignment for OccluderTex sampling:
     * screen pixel (sx, sy) -> occluder cell ((sx + occ_offset_x) / 8.0, (sy + occ_offset_y) / 8.0). */
    float occ_offset_x;
    float occ_offset_y;
    uint8_t occluder[HD2D_OCC_W * HD2D_OCC_H]; /* R8_UNORM: 0=open, 255=solid */

    /* 128-bit OAM slot masks (4 x u32, bit i%32 in word i/32). */
    uint32_t hud_oam_mask[4];
    uint32_t emissive_oam_mask[4];
    uint32_t decal_oam_mask[4];

    /* Dynamic lights (0..HD2D_MAX_LIGHTS). */
    int light_count;
    Hd2dGpuLight lights[HD2D_MAX_LIGHTS];

    /* Elapsed time in seconds for organic flicker / pulse. */
    float time_sec;
} Hd2dWorldSnapshot;

void Hd2d_World_ResetSmoothing(void);
void Hd2d_World_Collect(Hd2dWorldSnapshot* out, int frame_width, int frame_height, float dt_sec);

#ifdef __cplusplus
}
#endif
