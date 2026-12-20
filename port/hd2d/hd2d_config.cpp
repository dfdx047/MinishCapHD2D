/*
 * hd2d_config.cpp — HD-2D Remaster settings persistence (portable via SDL3).
 */

#include "hd2d_config.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

Hd2dConfig sCfg;
bool sLoaded = false;

std::filesystem::path ResolveConfigPath(void) {
#if defined(__ANDROID__)
    if (char* pref = SDL_GetPrefPath("picori", "tmc")) {
        std::filesystem::path p = std::filesystem::path(pref) / "hd2d_config.json";
        SDL_free(pref);
        return p;
    }
#endif
    /* Desktop port_main.c sets CWD to the runtime data dir (same folder as
     * config.json). Fall back to SDL_GetPrefPath if CWD isn't writable. */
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
    cfg->split_pos = ClampF(cfg->split_pos, 0.05f, 0.95f);
    if (cfg->preset < 0 || cfg->preset >= HD2D_PRESET_COUNT) {
#if defined(__ANDROID__)
        cfg->preset = HD2D_PRESET_LOW;
#else
        cfg->preset = HD2D_PRESET_HIGH;
#endif
    }
    if (cfg->debug_view < 0 || cfg->debug_view >= HD2D_DEBUG_COUNT) {
        cfg->debug_view = HD2D_DEBUG_FINAL;
    }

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

    cfg->god_rays_intensity = ClampF(cfg->god_rays_intensity, 0.00f, 2.00f);
    cfg->fog_intensity = ClampF(cfg->fog_intensity, 0.00f, 2.00f);
    cfg->particle_density = ClampF(cfg->particle_density, 0.00f, 1.50f);

    cfg->bloom_intensity = ClampF(cfg->bloom_intensity, 0.00f, 2.00f);
    cfg->color_grading = ClampF(cfg->color_grading, 0.00f, 1.50f);
    cfg->vignette_intensity = ClampF(cfg->vignette_intensity, 0.00f, 2.00f);
    cfg->tilt_shift_strength = ClampF(cfg->tilt_shift_strength, 0.00f, 1.00f);
}

} // namespace

extern "C" void Hd2d_Config_SetDefaults(Hd2dConfig* cfg) {
    if (!cfg) {
        return;
    }
    cfg->enabled = false;
    cfg->split_screen = false;
    cfg->split_pos = 0.50f;
#if defined(__ANDROID__)
    cfg->preset = HD2D_PRESET_LOW;
#else
    cfg->preset = HD2D_PRESET_HIGH;
#endif
    cfg->debug_view = HD2D_DEBUG_FINAL;

    /* Calibrated to DOCS/HD2D_STYLE_BIBLE.md */
    cfg->surface_renewal_enabled = true;
    cfg->micro_texture_strength = 0.85f;
    cfg->contact_ao_strength = 0.85f;
    cfg->normal_strength_bg = 0.80f;
    cfg->normal_strength_obj = 0.28f;
    cfg->specular_strength = 0.85f;

    cfg->lighting_enabled = true;
    cfg->ambient_intensity = 1.00f;
    cfg->dynamic_light_intensity = 1.05f;
    cfg->shadow_strength = 0.80f;
    cfg->cast_sprite_shadows_enabled = true;
    cfg->cast_sprite_shadow_strength = 0.85f;

    cfg->water_shader_enabled = true;
    cfg->water_intensity = 1.00f;
    cfg->water_reflection_strength = 0.75f;

    cfg->atmosphere_enabled = true;
    cfg->god_rays_intensity = 0.85f;
    cfg->fog_intensity = 0.75f;
    cfg->particles_enabled = true;
    cfg->particle_density = 1.00f;

    cfg->bloom_enabled = true;
    cfg->bloom_intensity = 0.55f;
    cfg->color_grading = 0.65f;
    cfg->vignette_intensity = 0.85f;
    cfg->tilt_shift_enabled = false;
    cfg->tilt_shift_strength = 0.30f;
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
                    sCfg.split_screen = ReadOr(j, "split_screen", sCfg.split_screen);
                    sCfg.split_pos = ReadOr(j, "split_pos", sCfg.split_pos);
                    sCfg.preset = ReadOr(j, "preset", sCfg.preset);
                    sCfg.debug_view = ReadOr(j, "debug_view", sCfg.debug_view);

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
                }
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[hd2d] config load failed (%s); using defaults.\n", e.what());
        }
    }

    /* Optional env overrides for automated QA / CI verification (do not overwrite file). */
    const char* envEnable = std::getenv("TMC_HD2D");
    if (envEnable && envEnable[0]) {
        sCfg.enabled = (envEnable[0] != '0');
    }
    const char* envSplit = std::getenv("TMC_HD2D_SPLIT");
    if (envSplit && envSplit[0]) {
        sCfg.split_screen = (envSplit[0] != '0');
    }
    const char* envDebug = std::getenv("TMC_HD2D_DEBUG");
    if (envDebug && envDebug[0]) {
        sCfg.debug_view = std::atoi(envDebug);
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
        { "split_screen", sCfg.split_screen },
        { "split_pos", sCfg.split_pos },
        { "preset", sCfg.preset },
        { "debug_view", sCfg.debug_view },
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
