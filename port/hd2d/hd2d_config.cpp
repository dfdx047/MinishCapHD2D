// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_config.cpp — HD-2D Remaster settings persistence (portable via SDL3).
 */

#include "hd2d_config.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

Hd2dConfig sCfg;
bool sLoaded = false;

std::filesystem::path ResolveConfigPath(void) {
#if defined(__ANDROID__)
    const char* dataDir = std::getenv("TMC_ANDROID_DATA_DIR");
    if (dataDir && dataDir[0]) {
        return std::filesystem::path(dataDir) / "hd2d_config.json";
    }
    if (char* pref = SDL_GetPrefPath("picori", "tmc")) {
        std::filesystem::path p = std::filesystem::path(pref) / "hd2d_config.json";
        SDL_free(pref);
        return p;
    }
#endif
    std::filesystem::path localPath("hd2d_config.json");
    std::error_code ec;
    if (std::filesystem::exists(localPath, ec)) {
        return localPath;
    }
    {
        std::ofstream probe(localPath, std::ios::app);
        if (probe.good()) {
            return localPath;
        }
    }
    if (char* pref = SDL_GetPrefPath("picori", "tmc")) {
        std::filesystem::path p = std::filesystem::path(pref) / "hd2d_config.json";
        SDL_free(pref);
        return p;
    }
    return localPath;
}

float ClampF(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

template <typename T>
T ReadOr(const nlohmann::json& j, const char* key, T defVal) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return defVal;
    }
    try {
        return it->get<T>();
    } catch (...) {
        return defVal;
    }
}

void SanitizeConfig(Hd2dConfig* cfg) {
    if (cfg->render_mode < 0 || cfg->render_mode >= HD2D_MODE_COUNT) {
        cfg->render_mode = HD2D_MODE_MIRAGE;
    }
    cfg->split_pos = ClampF(cfg->split_pos, 0.05f, 0.95f);
    if (cfg->preset < 0 || cfg->preset >= HD2D_PRESET_COUNT) {
#if defined(__ANDROID__)
        cfg->preset = HD2D_PRESET_MEDIUM;
#else
        cfg->preset = HD2D_PRESET_HIGH;
#endif
    }
    if (cfg->debug_view < 0 || cfg->debug_view >= HD2D_DEBUG_COUNT) {
        cfg->debug_view = HD2D_DEBUG_FINAL;
    }

    cfg->diorama_pitch_deg = ClampF(cfg->diorama_pitch_deg, 35.0f, 82.0f);
    cfg->diorama_fov_deg = ClampF(cfg->diorama_fov_deg, 12.0f, 52.0f);
    cfg->diorama_zoom = ClampF(cfg->diorama_zoom, 0.70f, 1.45f);
    cfg->diorama_height_scale = ClampF(cfg->diorama_height_scale, 0.50f, 1.80f);
    cfg->diorama_sun_azimuth = ClampF(cfg->diorama_sun_azimuth, 0.0f, 360.0f);
    cfg->diorama_sun_elevation = ClampF(cfg->diorama_sun_elevation, 18.0f, 75.0f);
    cfg->diorama_shadow_strength = ClampF(cfg->diorama_shadow_strength, 0.00f, 1.20f);
    cfg->diorama_shadow_softness = ClampF(cfg->diorama_shadow_softness, 0.40f, 3.20f);
    cfg->diorama_dof_strength = ClampF(cfg->diorama_dof_strength, 0.00f, 2.00f);
    cfg->diorama_focus_band = ClampF(cfg->diorama_focus_band, 0.08f, 0.45f);
    cfg->diorama_sun_bloom = ClampF(cfg->diorama_sun_bloom, 0.00f, 1.80f);

    cfg->micro_texture_strength = ClampF(cfg->micro_texture_strength, 0.00f, 2.00f);
    cfg->contact_ao_strength = ClampF(cfg->contact_ao_strength, 0.00f, 2.00f);
    cfg->normal_strength_bg = ClampF(cfg->normal_strength_bg, 0.00f, 2.00f);
    cfg->normal_strength_obj = ClampF(cfg->normal_strength_obj, 0.00f, 2.00f);
    cfg->specular_strength = ClampF(cfg->specular_strength, 0.00f, 2.00f);

    cfg->ambient_intensity = ClampF(cfg->ambient_intensity, 0.10f, 2.00f);
    cfg->dynamic_light_intensity = ClampF(cfg->dynamic_light_intensity, 0.00f, 2.50f);
    cfg->shadow_strength = ClampF(cfg->shadow_strength, 0.00f, 1.00f);
    cfg->cast_sprite_shadow_strength = ClampF(cfg->cast_sprite_shadow_strength, 0.00f, 1.50f);

    cfg->water_intensity = ClampF(cfg->water_intensity, 0.00f, 1.80f);
    cfg->water_reflection_strength = ClampF(cfg->water_reflection_strength, 0.00f, 1.50f);

    cfg->cloud_shadow_strength = ClampF(cfg->cloud_shadow_strength, 0.00f, 0.60f);
    cfg->cloud_drift_speed = ClampF(cfg->cloud_drift_speed, 0.00f, 3.00f);
    cfg->cloud_scale = ClampF(cfg->cloud_scale, 0.40f, 2.50f);
    cfg->sun_rays_overworld = ClampF(cfg->sun_rays_overworld, 0.00f, 0.60f);
    cfg->god_rays_intensity = ClampF(cfg->god_rays_intensity, 0.00f, 2.00f);
    cfg->fog_intensity = ClampF(cfg->fog_intensity, 0.00f, 2.00f);
    cfg->particle_density = ClampF(cfg->particle_density, 0.00f, 1.50f);

    cfg->bloom_intensity = ClampF(cfg->bloom_intensity, 0.00f, 2.00f);
    cfg->color_grading = ClampF(cfg->color_grading, 0.00f, 1.50f);
    cfg->vignette_intensity = ClampF(cfg->vignette_intensity, 0.00f, 2.00f);
    cfg->tilt_shift_strength = ClampF(cfg->tilt_shift_strength, 0.00f, 1.00f);

    if (cfg->screen_filter_preset < 0 || cfg->screen_filter_preset > 6) {
        cfg->screen_filter_preset = 0;
    }
    cfg->screen_filter_intensity = ClampF(cfg->screen_filter_intensity, 0.00f, 1.50f);
    cfg->screen_filter_scanlines = ClampF(cfg->screen_filter_scanlines, 0.00f, 1.00f);
    cfg->screen_filter_curvature = ClampF(cfg->screen_filter_curvature, 0.00f, 0.35f);
    cfg->screen_filter_lcd_grid = ClampF(cfg->screen_filter_lcd_grid, 0.00f, 1.00f);
    cfg->screen_filter_sharpness = ClampF(cfg->screen_filter_sharpness, 0.00f, 1.00f);
    if (cfg->portrait_layout_mode < 0 || cfg->portrait_layout_mode > 1) {
        cfg->portrait_layout_mode = 0;
    }
    if (cfg->wind_intensity < 0 || cfg->wind_intensity > 2) {
        cfg->wind_intensity = 1;
    }
    if (cfg->day_night_mode < 0 || cfg->day_night_mode > 4) {
        cfg->day_night_mode = 0;
    }
    if (!(cfg->day_night_hour >= 0.0f && cfg->day_night_hour < 24.0f)) {
        cfg->day_night_hour = 10.5f;
    }
    cfg->interior_darkness = ClampF(cfg->interior_darkness, 0.0f, 1.0f);
    cfg->interior_light_strength = ClampF(cfg->interior_light_strength, 0.30f, 1.80f);
    if (cfg->particle_limit < -1 || cfg->particle_limit > 160) {
        cfg->particle_limit = -1;
    }
}

} // namespace

extern "C" void Hd2d_Config_SetDefaults(Hd2dConfig* cfg) {
    if (!cfg) {
        return;
    }
#if defined(__ANDROID__)
    cfg->enabled = true;
    cfg->render_mode = HD2D_MODE_MIRAGE;
    cfg->split_screen = false;
    cfg->split_pos = 0.50f;
    cfg->preset = HD2D_PRESET_MEDIUM; /* Balanced default for Android (POCO X6 Pro / RP5) */
#else
    cfg->enabled = false;
    cfg->render_mode = HD2D_MODE_MIRAGE;
    cfg->split_screen = false;
    cfg->split_pos = 0.50f;
    cfg->preset = HD2D_PRESET_HIGH;
#endif
    cfg->debug_view = HD2D_DEBUG_FINAL;

    /* Diorama Mirage (Pokemon / DramaticVoxel calibrated):
     * Sun sits Southeast (azimuth 33 deg, elevation 44.5 deg -> shear KX=-0.85, KZ=-0.55)
     * so every shadow falls cleanly Northwest (up-and-left, 23 deg above horizontal),
     * clearing character billboards and grounding tightly to feet, trees, and houses. */
    cfg->diorama_pitch_deg = 73.0f;
    cfg->diorama_fov_deg = 14.0f;
    cfg->diorama_zoom = 1.00f;
    cfg->diorama_height_scale = 1.05f;
    cfg->diorama_sun_azimuth = 33.0f;
    cfg->diorama_sun_elevation = 42.0f;
    cfg->diorama_shadow_strength = 0.82f;
    cfg->diorama_shadow_softness = 1.45f;
    cfg->diorama_dof_enabled = true;
    cfg->diorama_dof_strength = 0.62f;
    cfg->diorama_focus_band = 0.34f;
    cfg->diorama_sun_bloom = 0.28f;
    cfg->diorama_wall_fade = false;

    /* Surface Renewal & 2D Flat defaults */
    cfg->surface_renewal_enabled = true;
    cfg->micro_texture_strength = 0.85f;
    cfg->contact_ao_strength = 0.85f;
    cfg->normal_strength_bg = 0.80f;
    cfg->normal_strength_obj = 0.28f;
    cfg->specular_strength = 0.85f;

    cfg->lighting_enabled = true;
    cfg->ambient_intensity = 0.86f;
    cfg->dynamic_light_intensity = 0.82f;
    cfg->shadow_strength = 0.80f;
    cfg->cast_sprite_shadows_enabled = true;
    cfg->cast_sprite_shadow_strength = 0.85f;

    cfg->water_shader_enabled = true;
    cfg->water_intensity = 1.00f;
    cfg->water_reflection_strength = 0.75f;

    cfg->atmosphere_enabled = true;
    cfg->cloud_shadow_strength = 0.34f;
    cfg->cloud_drift_speed = 1.45f;
    cfg->cloud_scale = 1.00f;
    cfg->sun_rays_overworld = 0.18f;
    cfg->god_rays_intensity = 0.75f;
    cfg->fog_intensity = 0.72f;
    cfg->particles_enabled = true;
    cfg->particle_density = 1.00f;

    cfg->bloom_enabled = true;
    cfg->bloom_intensity = 0.36f;
    cfg->color_grading = 0.65f;
    cfg->vignette_intensity = 0.85f;
    cfg->tilt_shift_enabled = true;
    cfg->tilt_shift_strength = 0.30f;

    cfg->screen_filter_enabled = false;
    cfg->screen_filter_preset = 0;
    cfg->screen_filter_intensity = 0.85f;
    cfg->screen_filter_scanlines = 0.50f;
    cfg->screen_filter_curvature = 0.10f;
    cfg->screen_filter_lcd_grid = 0.55f;
    cfg->screen_filter_sharpness = 1.00f;
    cfg->portrait_layout_mode = 0;

    cfg->wind_enabled = true;
    cfg->wind_intensity = 1;
    cfg->day_night_enabled = true;
    cfg->day_night_mode = 0;     /* 24 real minutes = 24 in-game hours */
    cfg->day_night_hour = 10.5f; /* Bright sunlit morning on fresh start */

    cfg->interior_remaster_enabled = true;
    cfg->interior_darkness = 0.62f;
    cfg->interior_light_strength = 1.00f;
    cfg->particle_limit = -1;
    cfg->internal_scale_override = 0;
}

extern "C" void Hd2d_Config_Load(void) {
    Hd2d_Config_SetDefaults(&sCfg);
    sLoaded = true;

    const std::filesystem::path p = ResolveConfigPath();
    std::error_code ec;
    if (std::filesystem::exists(p, ec)) {
        try {
            nlohmann::json j;
            std::ifstream in(p);
            if (in.good()) {
                in >> j;
                if (j.is_object()) {
                    sCfg.enabled = ReadOr(j, "enabled", sCfg.enabled);
                    sCfg.render_mode = ReadOr(j, "render_mode", sCfg.render_mode);
                    sCfg.split_screen = ReadOr(j, "split_screen", sCfg.split_screen);
                    sCfg.split_pos = ReadOr(j, "split_pos", sCfg.split_pos);
                    sCfg.preset = ReadOr(j, "preset", sCfg.preset);
                    sCfg.debug_view = ReadOr(j, "debug_view", sCfg.debug_view);

                    sCfg.diorama_pitch_deg = ReadOr(j, "diorama_pitch_deg", sCfg.diorama_pitch_deg);
                    sCfg.diorama_fov_deg = ReadOr(j, "diorama_fov_deg", sCfg.diorama_fov_deg);
                    sCfg.diorama_zoom = ReadOr(j, "diorama_zoom", sCfg.diorama_zoom);
                    sCfg.diorama_height_scale = ReadOr(j, "diorama_height_scale", sCfg.diorama_height_scale);
                    sCfg.diorama_sun_azimuth = ReadOr(j, "diorama_sun_azimuth", sCfg.diorama_sun_azimuth);
                    sCfg.diorama_sun_elevation = ReadOr(j, "diorama_sun_elevation", sCfg.diorama_sun_elevation);
                    sCfg.diorama_shadow_strength = ReadOr(j, "diorama_shadow_strength", sCfg.diorama_shadow_strength);
                    sCfg.diorama_shadow_softness = ReadOr(j, "diorama_shadow_softness", sCfg.diorama_shadow_softness);
                    sCfg.diorama_dof_enabled = ReadOr(j, "diorama_dof_enabled", sCfg.diorama_dof_enabled);
                    sCfg.diorama_dof_strength = ReadOr(j, "diorama_dof_strength", sCfg.diorama_dof_strength);
                    sCfg.diorama_focus_band = ReadOr(j, "diorama_focus_band", sCfg.diorama_focus_band);
                    sCfg.diorama_sun_bloom = ReadOr(j, "diorama_sun_bloom", sCfg.diorama_sun_bloom);
                    sCfg.diorama_wall_fade = ReadOr(j, "diorama_wall_fade", sCfg.diorama_wall_fade);

                    sCfg.surface_renewal_enabled = ReadOr(j, "surface_renewal_enabled", sCfg.surface_renewal_enabled);
                    sCfg.micro_texture_strength = ReadOr(j, "micro_texture_strength", sCfg.micro_texture_strength);
                    sCfg.contact_ao_strength = ReadOr(j, "contact_ao_strength", sCfg.contact_ao_strength);
                    sCfg.normal_strength_bg = ReadOr(j, "normal_strength_bg", sCfg.normal_strength_bg);
                    sCfg.normal_strength_obj = ReadOr(j, "normal_strength_obj", sCfg.normal_strength_obj);
                    sCfg.specular_strength = ReadOr(j, "specular_strength", sCfg.specular_strength);

                    sCfg.lighting_enabled = ReadOr(j, "lighting_enabled", sCfg.lighting_enabled);
                    sCfg.ambient_intensity = ReadOr(j, "ambient_intensity", sCfg.ambient_intensity);
                    sCfg.dynamic_light_intensity = ReadOr(j, "dynamic_light_intensity", sCfg.dynamic_light_intensity);
                    sCfg.shadow_strength = ReadOr(j, "shadow_strength", sCfg.shadow_strength);
                    sCfg.cast_sprite_shadows_enabled =
                        ReadOr(j, "cast_sprite_shadows_enabled", sCfg.cast_sprite_shadows_enabled);
                    sCfg.cast_sprite_shadow_strength =
                        ReadOr(j, "cast_sprite_shadow_strength", sCfg.cast_sprite_shadow_strength);

                    sCfg.water_shader_enabled = ReadOr(j, "water_shader_enabled", sCfg.water_shader_enabled);
                    sCfg.water_intensity = ReadOr(j, "water_intensity", sCfg.water_intensity);
                    sCfg.water_reflection_strength =
                        ReadOr(j, "water_reflection_strength", sCfg.water_reflection_strength);

                    sCfg.atmosphere_enabled = ReadOr(j, "atmosphere_enabled", sCfg.atmosphere_enabled);
                    sCfg.cloud_shadow_strength = ReadOr(j, "cloud_shadow_strength", sCfg.cloud_shadow_strength);
                    sCfg.cloud_drift_speed = ReadOr(j, "cloud_drift_speed", sCfg.cloud_drift_speed);
                    sCfg.cloud_scale = ReadOr(j, "cloud_scale", sCfg.cloud_scale);
                    sCfg.sun_rays_overworld = ReadOr(j, "sun_rays_overworld", sCfg.sun_rays_overworld);
                    sCfg.god_rays_intensity = ReadOr(j, "god_rays_intensity", sCfg.god_rays_intensity);
                    sCfg.fog_intensity = ReadOr(j, "fog_intensity", sCfg.fog_intensity);
                    sCfg.particles_enabled = ReadOr(j, "particles_enabled", sCfg.particles_enabled);
                    sCfg.particle_density = ReadOr(j, "particle_density", sCfg.particle_density);

                    sCfg.bloom_enabled = ReadOr(j, "bloom_enabled", sCfg.bloom_enabled);
                    sCfg.bloom_intensity = ReadOr(j, "bloom_intensity", sCfg.bloom_intensity);
                    sCfg.color_grading = ReadOr(j, "color_grading", sCfg.color_grading);
                    sCfg.vignette_intensity = ReadOr(j, "vignette_intensity", sCfg.vignette_intensity);
                    sCfg.tilt_shift_enabled = ReadOr(j, "tilt_shift_enabled", sCfg.tilt_shift_enabled);
                    sCfg.tilt_shift_strength = ReadOr(j, "tilt_shift_strength", sCfg.tilt_shift_strength);
                    sCfg.screen_filter_enabled = ReadOr(j, "screen_filter_enabled", sCfg.screen_filter_enabled);
                    sCfg.screen_filter_preset = ReadOr(j, "screen_filter_preset", sCfg.screen_filter_preset);
                    sCfg.screen_filter_intensity = ReadOr(j, "screen_filter_intensity", sCfg.screen_filter_intensity);
                    sCfg.screen_filter_scanlines = ReadOr(j, "screen_filter_scanlines", sCfg.screen_filter_scanlines);
                    sCfg.screen_filter_curvature = ReadOr(j, "screen_filter_curvature", sCfg.screen_filter_curvature);
                    sCfg.screen_filter_lcd_grid = ReadOr(j, "screen_filter_lcd_grid", sCfg.screen_filter_lcd_grid);
                    sCfg.screen_filter_sharpness = ReadOr(j, "screen_filter_sharpness", sCfg.screen_filter_sharpness);
                    sCfg.portrait_layout_mode = ReadOr(j, "portrait_layout_mode", sCfg.portrait_layout_mode);
                    sCfg.wind_enabled = ReadOr(j, "wind_enabled", sCfg.wind_enabled);
                    sCfg.wind_intensity = ReadOr(j, "wind_intensity", sCfg.wind_intensity);
                    sCfg.day_night_enabled = ReadOr(j, "day_night_enabled", sCfg.day_night_enabled);
                    sCfg.day_night_mode = ReadOr(j, "day_night_mode", sCfg.day_night_mode);
                    sCfg.day_night_hour = ReadOr(j, "day_night_hour", sCfg.day_night_hour);
                    sCfg.interior_remaster_enabled = ReadOr(j, "interior_remaster_enabled", sCfg.interior_remaster_enabled);
                    sCfg.interior_darkness = ReadOr(j, "interior_darkness", sCfg.interior_darkness);
                    sCfg.interior_light_strength = ReadOr(j, "interior_light_strength", sCfg.interior_light_strength);
                    sCfg.particle_limit = ReadOr(j, "particle_limit", sCfg.particle_limit);
                }
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[hd2d] config load failed (%s); using defaults.\n", e.what());
        }
    }

    const char* envEnable = std::getenv("TMC_HD2D");
    if (envEnable && envEnable[0]) {
        sCfg.enabled = (envEnable[0] != '0');
    }
    const char* envMode = std::getenv("TMC_HD2D_MODE");
    if (envMode && envMode[0]) {
        if (std::strcmp(envMode, "mirage") == 0) {
            sCfg.render_mode = HD2D_MODE_MIRAGE;
        } else if (std::strcmp(envMode, "diorama") == 0 || std::strcmp(envMode, "extruded") == 0) {
            sCfg.render_mode = HD2D_MODE_DIORAMA;
        } else if (std::strcmp(envMode, "flat") == 0 || std::strcmp(envMode, "2d") == 0) {
            sCfg.render_mode = HD2D_MODE_FLAT_2D;
        } else if (std::strcmp(envMode, "orig") == 0 || std::strcmp(envMode, "original") == 0) {
            sCfg.render_mode = HD2D_MODE_ORIGINAL;
        }
    }
    const char* envSplit = std::getenv("TMC_HD2D_SPLIT");
    if (envSplit && envSplit[0]) {
        sCfg.split_screen = (envSplit[0] != '0');
    }
    const char* envDebug = std::getenv("TMC_HD2D_DEBUG");
    if (envDebug && envDebug[0]) {
        sCfg.debug_view = std::atoi(envDebug);
    }
    const char* envTilt = std::getenv("TMC_HD2D_TILTSHIFT");
    if (envTilt && envTilt[0]) {
        const bool on = (envTilt[0] != '0');
        sCfg.tilt_shift_enabled = on;
        sCfg.diorama_dof_enabled = on;
    }

    SanitizeConfig(&sCfg);
}

extern "C" void Hd2d_Config_Save(void) {
    if (!sLoaded) {
        Hd2d_Config_SetDefaults(&sCfg);
        sLoaded = true;
    }
    SanitizeConfig(&sCfg);

    nlohmann::json j = {
        { "enabled", sCfg.enabled },
        { "render_mode", sCfg.render_mode },
        { "split_screen", sCfg.split_screen },
        { "split_pos", sCfg.split_pos },
        { "preset", sCfg.preset },
        { "debug_view", sCfg.debug_view },
        { "diorama_pitch_deg", sCfg.diorama_pitch_deg },
        { "diorama_fov_deg", sCfg.diorama_fov_deg },
        { "diorama_zoom", sCfg.diorama_zoom },
        { "diorama_height_scale", sCfg.diorama_height_scale },
        { "diorama_sun_azimuth", sCfg.diorama_sun_azimuth },
        { "diorama_sun_elevation", sCfg.diorama_sun_elevation },
        { "diorama_shadow_strength", sCfg.diorama_shadow_strength },
        { "diorama_shadow_softness", sCfg.diorama_shadow_softness },
        { "diorama_dof_enabled", sCfg.diorama_dof_enabled },
        { "diorama_dof_strength", sCfg.diorama_dof_strength },
        { "diorama_focus_band", sCfg.diorama_focus_band },
        { "diorama_sun_bloom", sCfg.diorama_sun_bloom },
        { "diorama_wall_fade", sCfg.diorama_wall_fade },
        { "surface_renewal_enabled", sCfg.surface_renewal_enabled },
        { "micro_texture_strength", sCfg.micro_texture_strength },
        { "contact_ao_strength", sCfg.contact_ao_strength },
        { "normal_strength_bg", sCfg.normal_strength_bg },
        { "normal_strength_obj", sCfg.normal_strength_obj },
        { "specular_strength", sCfg.specular_strength },
        { "lighting_enabled", sCfg.lighting_enabled },
        { "ambient_intensity", sCfg.ambient_intensity },
        { "dynamic_light_intensity", sCfg.dynamic_light_intensity },
        { "shadow_strength", sCfg.shadow_strength },
        { "cast_sprite_shadows_enabled", sCfg.cast_sprite_shadows_enabled },
        { "cast_sprite_shadow_strength", sCfg.cast_sprite_shadow_strength },
        { "water_shader_enabled", sCfg.water_shader_enabled },
        { "water_intensity", sCfg.water_intensity },
        { "water_reflection_strength", sCfg.water_reflection_strength },
        { "atmosphere_enabled", sCfg.atmosphere_enabled },
        { "cloud_shadow_strength", sCfg.cloud_shadow_strength },
        { "cloud_drift_speed", sCfg.cloud_drift_speed },
        { "cloud_scale", sCfg.cloud_scale },
        { "sun_rays_overworld", sCfg.sun_rays_overworld },
        { "god_rays_intensity", sCfg.god_rays_intensity },
        { "fog_intensity", sCfg.fog_intensity },
        { "particles_enabled", sCfg.particles_enabled },
        { "particle_density", sCfg.particle_density },
        { "bloom_enabled", sCfg.bloom_enabled },
        { "bloom_intensity", sCfg.bloom_intensity },
        { "color_grading", sCfg.color_grading },
        { "vignette_intensity", sCfg.vignette_intensity },
        { "tilt_shift_enabled", sCfg.tilt_shift_enabled },
        { "tilt_shift_strength", sCfg.tilt_shift_strength },
        { "screen_filter_enabled", sCfg.screen_filter_enabled },
        { "screen_filter_preset", sCfg.screen_filter_preset },
        { "screen_filter_intensity", sCfg.screen_filter_intensity },
        { "screen_filter_scanlines", sCfg.screen_filter_scanlines },
        { "screen_filter_curvature", sCfg.screen_filter_curvature },
        { "screen_filter_lcd_grid", sCfg.screen_filter_lcd_grid },
        { "screen_filter_sharpness", sCfg.screen_filter_sharpness },
        { "portrait_layout_mode", sCfg.portrait_layout_mode },
        { "wind_enabled", sCfg.wind_enabled },
        { "wind_intensity", sCfg.wind_intensity },
        { "day_night_enabled", sCfg.day_night_enabled },
        { "day_night_mode", sCfg.day_night_mode },
        { "day_night_hour", sCfg.day_night_hour },
        { "interior_remaster_enabled", sCfg.interior_remaster_enabled },
        { "interior_darkness", sCfg.interior_darkness },
        { "interior_light_strength", sCfg.interior_light_strength },
        { "particle_limit", sCfg.particle_limit },
    };

    const std::filesystem::path p = ResolveConfigPath();
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p);
    if (out.good()) {
        out << j.dump(2) << '\n';
    }
}

extern "C" void Hd2d_Config_ResetDefaults(void) {
    const bool keepEnabled = sLoaded ? sCfg.enabled : false;
    Hd2d_Config_SetDefaults(&sCfg);
    sCfg.enabled = keepEnabled;
    sLoaded = true;
    Hd2d_Config_Save();
}

extern "C" const Hd2dConfig* Hd2d_Config_Get(void) {
    if (!sLoaded) {
        Hd2d_Config_Load();
    }
    return &sCfg;
}

extern "C" Hd2dConfig* Hd2d_Config_GetMutable(void) {
    if (!sLoaded) {
        Hd2d_Config_Load();
    }
    return &sCfg;
}

extern "C" const char* Hd2d_RenderMode_Name(int mode) {
    switch (mode) {
        case HD2D_MODE_MIRAGE:
            return "Diorama Mirage (Pokemon Style)";
        case HD2D_MODE_DIORAMA:
            return "Diorama Extruded";
        case HD2D_MODE_FLAT_2D:
            return "2D Flat HD-2D";
        case HD2D_MODE_ORIGINAL:
            return "Original";
        default:
            return "Diorama Mirage (Pokemon Style)";
    }
}

extern "C" const char* Hd2d_Preset_Name(int preset) {
    switch (preset) {
        case HD2D_PRESET_LOW:
            return "Low (Mobile)";
        case HD2D_PRESET_MEDIUM:
            return "Medium";
        case HD2D_PRESET_HIGH:
            return "High (PC)";
        default:
            return "Unknown";
    }
}

extern "C" const char* Hd2d_DebugView_Name(int view) {
    switch (view) {
        case HD2D_DEBUG_FINAL:
            return "Final";
        case HD2D_DEBUG_ORIGINAL:
            return "Original";
        case HD2D_DEBUG_HUD_MASK:
            return "HUD Mask";
        case HD2D_DEBUG_WORLD_MATERIALS:
            return "World Meta / Materials";
        case HD2D_DEBUG_NORMAL_MAP:
            return "Normal Map";
        case HD2D_DEBUG_OCCLUDER_MAP:
            return "Occluder Map";
        case HD2D_DEBUG_CONTACT_AO:
            return "Contact AO";
        case HD2D_DEBUG_LIGHT_MAP:
            return "Light Map";
        case HD2D_DEBUG_WATER_MASK:
            return "Water/Lava Mask";
        case HD2D_DEBUG_BLOOM_ONLY:
            return "Bloom Only";
        default:
            return "Final";
    }
}
