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
    cfg->ambient_intensity = ClampF(cfg->ambient_intensity, 0.10f, 2.00f);
    cfg->dynamic_light_intensity = ClampF(cfg->dynamic_light_intensity, 0.00f, 2.50f);
    cfg->shadow_strength = ClampF(cfg->shadow_strength, 0.00f, 1.00f);
    cfg->normal_strength_bg = ClampF(cfg->normal_strength_bg, 0.00f, 2.00f);
    cfg->normal_strength_obj = ClampF(cfg->normal_strength_obj, 0.00f, 2.00f);
    cfg->bloom_intensity = ClampF(cfg->bloom_intensity, 0.00f, 2.00f);
    cfg->color_grading = ClampF(cfg->color_grading, 0.00f, 1.50f);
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

    cfg->ambient_intensity = 1.00f;
    cfg->dynamic_light_intensity = 1.00f;
    cfg->shadow_strength = 0.78f;
    cfg->normal_strength_bg = 0.55f;
    cfg->normal_strength_obj = 0.22f;
    cfg->bloom_intensity = 0.55f;
    cfg->color_grading = 0.65f;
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
                    sCfg.ambient_intensity = ReadOr(j, "ambient_intensity", sCfg.ambient_intensity);
                    sCfg.dynamic_light_intensity = ReadOr(j, "dynamic_light_intensity", sCfg.dynamic_light_intensity);
                    sCfg.shadow_strength = ReadOr(j, "shadow_strength", sCfg.shadow_strength);
                    sCfg.normal_strength_bg = ReadOr(j, "normal_strength_bg", sCfg.normal_strength_bg);
                    sCfg.normal_strength_obj = ReadOr(j, "normal_strength_obj", sCfg.normal_strength_obj);
                    sCfg.bloom_intensity = ReadOr(j, "bloom_intensity", sCfg.bloom_intensity);
                    sCfg.color_grading = ReadOr(j, "color_grading", sCfg.color_grading);
                }
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[hd2d] config load failed (%s); using defaults.\n", e.what());
        }
    }

    /* Env override for headless/CI verification (does not overwrite file unless saved). */
    const char* envEnable = std::getenv("TMC_HD2D");
    if (envEnable && envEnable[0]) {
        sCfg.enabled = (envEnable[0] != '0');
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
        { "ambient_intensity", sCfg.ambient_intensity },
        { "dynamic_light_intensity", sCfg.dynamic_light_intensity },
        { "shadow_strength", sCfg.shadow_strength },
        { "normal_strength_bg", sCfg.normal_strength_bg },
        { "normal_strength_obj", sCfg.normal_strength_obj },
        { "bloom_intensity", sCfg.bloom_intensity },
        { "color_grading", sCfg.color_grading },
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
        case HD2D_DEBUG_WORLD_ONLY:
            return "World Only";
        case HD2D_DEBUG_NORMAL_MAP:
            return "Normal Map";
        case HD2D_DEBUG_OCCLUDER_MAP:
            return "Occluder Map";
        case HD2D_DEBUG_LIGHT_MAP:
            return "Light Map";
        case HD2D_DEBUG_BLOOM_ONLY:
            return "Bloom Only";
        default:
            return "Final";
    }
}
