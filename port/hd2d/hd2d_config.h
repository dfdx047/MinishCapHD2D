#pragma once
/*
 * hd2d_config.h — Configuration, presets, debug views, and persistence for
 * the HD-2D Remaster renderer (Phase 1 Core).
 *
 * Vulkan 1.1 / SDL3 GPU portable (Linux desktop + future Android arm64-v8a).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Hd2dPreset {
    HD2D_PRESET_LOW = 0,    /* Mobile (16 shadow steps, 1x lightmap, 3 bloom mips) */
    HD2D_PRESET_MEDIUM = 1, /* Balanced (28 shadow steps, 1x lightmap, 3 bloom mips) */
    HD2D_PRESET_HIGH = 2,   /* PC (44 shadow steps, 2x lightmap 768x320, 4 bloom mips) */
    HD2D_PRESET_COUNT
} Hd2dPreset;

typedef enum Hd2dDebugView {
    HD2D_DEBUG_FINAL = 0,
    HD2D_DEBUG_ORIGINAL,
    HD2D_DEBUG_HUD_MASK,
    HD2D_DEBUG_WORLD_ONLY,
    HD2D_DEBUG_NORMAL_MAP,
    HD2D_DEBUG_OCCLUDER_MAP,
    HD2D_DEBUG_LIGHT_MAP,
    HD2D_DEBUG_BLOOM_ONLY,
    HD2D_DEBUG_COUNT
} Hd2dDebugView;

typedef struct Hd2dConfig {
    bool enabled;
    bool split_screen;
    float split_pos;
    int preset;
    int debug_view;

    float ambient_intensity;
    float dynamic_light_intensity;
    float shadow_strength;
    float normal_strength_bg;
    float normal_strength_obj;
    float bloom_intensity;
    float color_grading;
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
