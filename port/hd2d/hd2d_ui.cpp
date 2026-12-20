/*
 * hd2d_ui.cpp — ImGui "HD-2D Remaster" control & debug panel inside the F8 menu.
 */

#include "hd2d_config.h"
#include "hd2d_world.h"
#include "port_hd2d.h"

#include <imgui.h>

extern "C" {
#include "port_gpu_renderer.h"
}

struct Hd2dLiveTelemetry {
    bool active;
    bool gpu_ready;
    bool is_gameplay;
    bool hud_isolated;
    int biome;
    int area_id;
    int room_id;
    int light_count;
    float darkness;
    float effect_weight;
    int logical_w;
    int logical_h;
    int light_w;
    int light_h;
};

#ifdef TMC_GPU_RENDERER
extern const Hd2dLiveTelemetry& Hd2d_GetLiveTelemetry(void);
#endif

static const char* BiomeName(int biome) {
    switch (biome) {
        case HD2D_BIOME_OVERWORLD:
            return "Overworld";
        case HD2D_BIOME_DUNGEON:
            return "Dungeon";
        case HD2D_BIOME_CAVE_INTERIOR:
            return "Cave / Interior";
        default:
            return "Unknown";
    }
}

void Port_HD2D_DrawImGui(void) {
    Hd2dConfig* cfg = Hd2d_Config_GetMutable();
    const bool gpuAvail = Port_GPU_IsActive() && ((Port_GPU_GetShaderFormat() & SDL_GPU_SHADERFORMAT_SPIRV) != 0);

    ImGui::SeparatorText("HD-2D Remaster (Phase 1 Core)");
    ImGui::TextDisabled("Live toggle: Home | Ctrl+F2 | Gamepad L3+R3  (F1..F12 save-states untouched)");

    if (!gpuAvail) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                           "Requires SDL_GPU Vulkan/SPIR-V backend (Renderer = Auto or GPU).");
    }

    bool changed = false;

    ImGui::BeginDisabled(!gpuAvail);
    if (ImGui::Checkbox("Enable HD-2D", &cfg->enabled)) {
        if (cfg->enabled) {
            Hd2d_World_ResetSmoothing();
        }
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Split-Screen Compare (50/50)", &cfg->split_screen)) {
        changed = true;
    }

    if (cfg->split_screen) {
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderFloat("Split Divider", &cfg->split_pos, 0.05f, 0.95f, "%.2f")) {
            changed = true;
        }
    }

    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Preset", Hd2d_Preset_Name(cfg->preset))) {
        for (int p = 0; p < HD2D_PRESET_COUNT; ++p) {
            const bool sel = (cfg->preset == p);
            if (ImGui::Selectable(Hd2d_Preset_Name(p), sel)) {
                cfg->preset = p;
                changed = true;
            }
            if (sel) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Debug View", Hd2d_DebugView_Name(cfg->debug_view))) {
        for (int v = 0; v < HD2D_DEBUG_COUNT; ++v) {
            const bool sel = (cfg->debug_view == v);
            if (ImGui::Selectable(Hd2d_DebugView_Name(v), sel)) {
                cfg->debug_view = v;
                changed = true;
            }
            if (sel) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SeparatorText("Lighting, Shadows, Normals & Bloom");
    ImGui::PushItemWidth(280.0f);
    if (ImGui::SliderFloat("Ambient Intensity", &cfg->ambient_intensity, 0.10f, 2.00f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Dynamic Light Intensity", &cfg->dynamic_light_intensity, 0.00f, 2.50f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Shadow Strength", &cfg->shadow_strength, 0.00f, 1.00f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Normal Strength (BG)", &cfg->normal_strength_bg, 0.00f, 2.00f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Normal Strength (Sprites)", &cfg->normal_strength_obj, 0.00f, 2.00f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Bloom Intensity", &cfg->bloom_intensity, 0.00f, 2.00f, "%.2f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Biome Color Grading", &cfg->color_grading, 0.00f, 1.50f, "%.2f")) {
        changed = true;
    }
    ImGui::PopItemWidth();

    if (ImGui::Button("Reset Defaults")) {
        Hd2d_Config_ResetDefaults();
        changed = false; /* ResetDefaults already saves */
    }
    ImGui::EndDisabled();

    if (changed) {
        Hd2d_Config_Save();
    }

#ifdef TMC_GPU_RENDERER
    const Hd2dLiveTelemetry& tel = Hd2d_GetLiveTelemetry();
    ImGui::SeparatorText("Live Pipeline Telemetry");
    if (tel.active) {
        ImGui::Text("State: %s | HUD Isolated: %s | Effect Weight: %.2f",
                    tel.is_gameplay ? "Gameplay" : "Non-Gameplay (Passthrough)",
                    tel.hud_isolated ? "YES" : "NO", tel.effect_weight);
        ImGui::Text("Biome: %s (Area 0x%02X, Room 0x%02X) | Darkness: %.2f | Dynamic Lights: %d / %d",
                    BiomeName(tel.biome), tel.area_id, tel.room_id, tel.darkness, tel.light_count, HD2D_MAX_LIGHTS);
        ImGui::Text("Targets: MRT %dx%d | LightMap %dx%d | Occluder %dx%d (8x8 sub-quadrants)",
                    tel.logical_w, tel.logical_h, tel.light_w, tel.light_h, HD2D_OCC_W, HD2D_OCC_H);
    } else {
        ImGui::TextDisabled("HD-2D inactive — running original zero-cost path.");
    }
#endif
}
