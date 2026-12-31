// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_config.h — Configuration, render modes, presets, debug views, and
 * persistence for the HD-2D Remaster renderer (2.5D Diorama + 2D Flat HD-2D).
 *
 * Vulkan 1.1 / SDL3 GPU portable (Linux desktop + future Android arm64-v8a).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Hd2dRenderMode {
    HD2D_MODE_MIRAGE = 0,   /* Diorama Mirage (Pokemon Style: continuous plane + 3D shadow mirage + DoF) */
    HD2D_MODE_DIORAMA = 1,  /* Diorama Extruded (3D walls + Pop-Up cards + 3D shadow map + DoF) */
    HD2D_MODE_FLAT_2D = 2,  /* 2D Flat HD-2D (top-down 6-pass lighting, water, surface renewal) */
    HD2D_MODE_ORIGINAL = 3, /* Original 2D zero-cost stock renderer */
    HD2D_MODE_COUNT
} Hd2dRenderMode;

typedef enum Hd2dPreset {
    HD2D_PRESET_LOW = 0,    /* Mobile (1024 shadow, 0.75x 3D, half-res DoF, 3 bloom mips, <=48 particles) */
    HD2D_PRESET_MEDIUM = 1, /* Balanced (1024 shadow, 0.85x 3D, half-res DoF, 3 bloom mips, <=96 particles) */
    HD2D_PRESET_HIGH = 2,   /* PC (2048 shadow, 1.0x 3D, 0.75x DoF, 4 bloom mips, <=160 particles) */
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
    int render_mode; /* Hd2dRenderMode */
    bool split_screen;
    float split_pos;
    int preset;
    int debug_view;

    /* 2.5D Diorama Camera, Geometry, 3D Shadows, Sun Bloom & Tilt-Shift DoF */
    float diorama_pitch_deg;       /* 15..60 deg (default 40 deg) */
    float diorama_fov_deg;         /* 28..60 deg (default 42 deg) */
    float diorama_zoom;            /* 0.70..1.45 (default 1.00) */
    float diorama_height_scale;    /* 0.50..1.80 (default 1.05) */
    float diorama_sun_azimuth;     /* 0..360 deg (default 228 deg: upper-right -> cast left-up shadows) */
    float diorama_sun_elevation;   /* 18..75 deg (default 40 deg: long iconic diorama shadows) */
    float diorama_shadow_strength; /* 0..1.0 (default 0.76) */
    float diorama_shadow_softness; /* 0.4..2.5 (default 1.15) */
    bool diorama_dof_enabled;      /* true = run 2-pass Tilt-Shift DoF; false = full GPU bypass (100% sharp) */
    float diorama_dof_strength;    /* 0..1.5 (default 0.92: strong miniature tilt-shift bokeh) */
    float diorama_focus_band;      /* 0.08..0.45 (default 0.20: crisp center band around Link) */
    float diorama_sun_bloom;       /* 0..1.8 (default 0.72: bright sunny miniature glow) */
    bool diorama_wall_fade;        /* dither walls between camera and Link/enemies (default true) */

    /* Surface Renewal & PBR-Lite Materials */
    bool surface_renewal_enabled;
    float micro_texture_strength;
    float contact_ao_strength;
    float normal_strength_bg;
    float normal_strength_obj;
    float specular_strength;

    /* Dynamic Lighting & Shadows (2D Flat + Dungeon 3D Lights) */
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

    /* Volumetric Atmosphere, Open-Sky Cloud Shadows, Sun Rays & Native-Res HD Particles */
    bool atmosphere_enabled;
    float cloud_shadow_strength; /* 0..0.60 (default 0.26: subtle Pokemon overworld clouds) */
    float cloud_drift_speed;     /* 0..3.00 (default 1.00: smooth world-space wind drift) */
    float cloud_scale;           /* 0.40..2.50 (default 1.00: large billowing clouds) */
    float sun_rays_overworld;    /* 0..0.60 (default 0.18: soft calibrated diagonal shafts) */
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

    /* Final Screen Filter & Shaders (PC + Android, works on Original & HD-2D, 100% GPU bypass when off) */
    bool screen_filter_enabled;
    int screen_filter_preset;       /* 0=Off, 1=LCD Grid, 2=Handheld GBA, 3=Scanlines, 4=CRT Composite, 5=CRT RF, 6=Vignette */
    float screen_filter_intensity;  /* 0.0..1.5 (default 0.85) */
    float screen_filter_scanlines;  /* 0.0..1.0 (default 0.50) */
    float screen_filter_curvature;  /* 0.0..0.35 (default 0.10) */
    float screen_filter_lcd_grid;   /* 0.0..1.0 (default 0.55) */
    float screen_filter_sharpness;  /* 0.0..1.0 (default 1.00) */

    /* Android Portrait Layout Mode: 0 = Native Expanded Full-Screen (1:1), 1 = Classic Top */
    int portrait_layout_mode;

    /* Living World: Intermittent Gusting Wind + Full Day/Night Cycle (24 min default) */
    bool wind_enabled;
    int wind_intensity;       /* 0 = Subtle, 1 = Normal (default), 2 = Strong */
    bool day_night_enabled;
    int day_night_mode;       /* 0 = 24 min (default), 1 = 12 min, 2 = 48 min, 3 = System Clock, 4 = Fixed Hour */
    float day_night_hour;     /* 0.0..24.0 current/fixed in-game hour (persisted across sessions) */

    /* Bloco 7 Manual Granular Controls (zero-ornament: every knob drives live passes/UBOs) */
    bool interior_remaster_enabled; /* true = physical interior lighting & shadows; false = flat classic bright */
    float interior_darkness;        /* 0.0..1.0 (default 0.62: darker intimate room so real lights shine) */
    float interior_light_strength;  /* 0.3..1.8 (default 1.00: forge/hearth/lamp/window intensity multiplier) */
    int particle_limit;             /* -1 = preset auto, 0 = off, or explicit 32/64/96/128/160 */
    int internal_scale_override;    /* 0 = Auto (GPU-tuned), 1..4 = explicit 1x..4x internal scale */
} Hd2dConfig;

void Hd2d_Config_SetDefaults(Hd2dConfig* cfg);
void Hd2d_Config_Load(void);
void Hd2d_Config_Save(void);
void Hd2d_Config_ResetDefaults(void);

const Hd2dConfig* Hd2d_Config_Get(void);
Hd2dConfig* Hd2d_Config_GetMutable(void);

const char* Hd2d_RenderMode_Name(int mode);
const char* Hd2d_Preset_Name(int preset);
const char* Hd2d_DebugView_Name(int view);

#ifdef __cplusplus
}
#endif
