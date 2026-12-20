#pragma once
/*
 * hd2d_config.h — Configuration, presets, debug views, and persistence for
 * the HD-2D Remaster renderer (Full Visual Suite + Surface Renewal).
 *
 * Vulkan 1.1 / SDL3 GPU portable (Linux desktop + future Android arm64-v8a).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Hd2dPreset {
    HD2D_PRESET_LOW = 0,    /* Mobile (16 shadow steps, 1x lightmap, 3 bloom mips, <=48 particles) */
    HD2D_PRESET_MEDIUM = 1, /* Balanced (28 shadow steps, 1x lightmap, 3 bloom mips, <=96 particles) */
    HD2D_PRESET_HIGH = 2,   /* PC (44 shadow steps, 2x lightmap 768x320, 4 bloom mips, <=160 particles) */
    HD2D_PRESET_COUNT
} Hd2dPreset;

typedef enum Hd2dDebugView {
    HD2D_DEBUG_FINAL = 0,
    HD2D_DEBUG_ORIGINAL,
    HD2D_DEBUG_HUD_MASK,
    HD2D_DEBUG_WORLD_MATERIALS,
    HD2D_DEBUG_NORMAL_MAP,
    HD2D_DEBUG_OCCLUDER_MAP,
    HD2D_DEBUG_CONTACT_AO,
    HD2D_DEBUG_LIGHT_MAP,
    HD2D_DEBUG_WATER_MASK,
    HD2D_DEBUG_BLOOM_ONLY,
    HD2D_DEBUG_COUNT
} Hd2dDebugView;

typedef struct Hd2dConfig {
    /* Master & Comparison */
    bool enabled;
    bool split_screen;
    float split_pos;
    int preset;
    int debug_view;

    /* Surface Renewal & PBR-Lite Materials */
    bool surface_renewal_enabled;
    float micro_texture_strength;
    float contact_ao_strength;
    float normal_strength_bg;
    float normal_strength_obj;
    float specular_strength;

    /* Dynamic Lighting & Shadows */
    bool lighting_enabled;
    float ambient_intensity;
    float dynamic_light_intensity;
    float shadow_strength;
    bool cast_sprite_shadows_enabled;
    float cast_sprite_shadow_strength;

    /* Water / Ice / Swamp / Lava */
    bool water_shader_enabled;
    float water_intensity;
    float water_reflection_strength;

    /* Volumetric Atmosphere & Native-Res HD Particles */
    bool atmosphere_enabled;
    float god_rays_intensity;
    float fog_intensity;
    bool particles_enabled;
    float particle_density;

    /* Cinematic Post-Processing */
    bool bloom_enabled;
    float bloom_intensity;
    float color_grading;
    float vignette_intensity;
    bool tilt_shift_enabled;
    float tilt_shift_strength;
} Hd2dConfig;

void Hd2d_Config_SetDefaults(Hd2dConfig* cfg);
void Hd2d_Config_Load(void);
void Hd2d_Config_Save(void);
void Hd2d_Config_ResetDefaults(void);

const Hd2dConfig* Hd2d_Config_Get(void);
Hd2dConfig* Hd2d_Config_GetMutable(void);

const char* Hd2d_Preset_Name(int preset);
const char* Hd2d_DebugView_Name(int view);

#ifdef __cplusplus
}
#endif
