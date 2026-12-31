// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_ui.cpp — ImGui "HD-2D Remaster" control & debug panel inside the F8 menu.
 */

#include "hd2d_config.h"
#include "hd2d_pack.h"
#include "hd2d_particles.h"
#include "hd2d_world.h"
#include "port_hd2d.h"

#include <cstdio>
#include <imgui.h>

extern "C" {
#include "port_gpu_renderer.h"
}

struct Hd2dLiveTelemetry {
    bool active;
    bool diorama_active;
    bool gpu_ready;
    bool is_gameplay;
    bool hud_isolated;
    int biome;
    int area_id;
    int room_id;
    int light_count;
    int particle_count;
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

void Port_HD2D_DrawImGui(void) {
    Hd2dConfig* cfg = Hd2d_Config_GetMutable();
    const bool gpuAvail = Port_GPU_IsActive() && ((Port_GPU_GetShaderFormat() & SDL_GPU_SHADERFORMAT_SPIRV) != 0);

    ImGui::SeparatorText("HD-2D Remaster (2.5D Diorama + Vulkan 1.1 Mobile-Ready)");
    ImGui::TextDisabled("Live toggle: Home | Ctrl+F2 | Gamepad L3+R3  (F1..F12 save-states untouched)");

    if (!gpuAvail) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                           "Requires SDL_GPU Vulkan/SPIR-V backend (Renderer = Auto or GPU).");
    }

    bool changed = false;

    ImGui::BeginDisabled(!gpuAvail);
    if (ImGui::Checkbox("Enable HD-2D Remaster", &cfg->enabled)) {
        if (cfg->enabled) {
            if (cfg->render_mode == HD2D_MODE_ORIGINAL) {
                cfg->render_mode = HD2D_MODE_MIRAGE;
            }
            Hd2d_World_ResetSmoothing();
            Hd2d_Particles_Reset();
        }
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Split-Screen 50/50", &cfg->split_screen)) {
        changed = true;
    }

    if (cfg->split_screen) {
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderFloat("Split Divider", &cfg->split_pos, 0.05f, 0.95f, "%.2f")) {
            changed = true;
        }
    }

    ImGui::SetNextItemWidth(210.0f);
    if (ImGui::BeginCombo("Render Mode", Hd2d_RenderMode_Name(cfg->render_mode))) {
        for (int m = 0; m < HD2D_MODE_COUNT; ++m) {
            const bool sel = (cfg->render_mode == m);
            if (ImGui::Selectable(Hd2d_RenderMode_Name(m), sel)) {
                cfg->render_mode = m;
                if (m != HD2D_MODE_ORIGINAL) {
                    cfg->enabled = true;
                }
                changed = true;
            }
            if (sel) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.0f);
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

    ImGui::SetNextItemWidth(230.0f);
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

    ImGui::PushItemWidth(260.0f);

    if (ImGui::CollapsingHeader("Diorama Mirage & 3D Shadows (Pokemon Style)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Checkbox("Tilt-Shift Blur (GPU Pass)", &cfg->tilt_shift_enabled)) {
            cfg->diorama_dof_enabled = cfg->tilt_shift_enabled;
            changed = true;
        }
        ImGui::BeginDisabled(!cfg->tilt_shift_enabled);
        if (ImGui::SliderFloat("Tilt-Shift Strength", &cfg->diorama_dof_strength, 0.00f, 1.50f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Focus Band Width", &cfg->diorama_focus_band, 0.08f, 0.45f, "%.2f")) changed = true;
        ImGui::EndDisabled();
        if (ImGui::SliderFloat("Sun Bloom Intensity", &cfg->diorama_sun_bloom, 0.00f, 1.80f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Shadow Strength", &cfg->diorama_shadow_strength, 0.00f, 1.00f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Shadow Softness", &cfg->diorama_shadow_softness, 0.40f, 2.50f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("ALTTP Color Grading", &cfg->color_grading, 0.00f, 1.50f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Mirage Height Scale", &cfg->diorama_height_scale, 0.50f, 1.80f, "%.2fx"))
            changed = true;
        if (ImGui::SliderFloat("Camera Pitch (deg)", &cfg->diorama_pitch_deg, 35.0f, 82.0f, "%.1f deg")) changed = true;
        if (ImGui::SliderFloat("Camera FOV (deg)", &cfg->diorama_fov_deg, 12.0f, 52.0f, "%.1f deg")) changed = true;
        if (ImGui::SliderFloat("Camera Zoom", &cfg->diorama_zoom, 0.70f, 1.45f, "%.2fx")) changed = true;
        if (ImGui::SliderFloat("Sun Azimuth (deg)", &cfg->diorama_sun_azimuth, 0.0f, 360.0f, "%.0f deg"))
            changed = true;
        if (ImGui::SliderFloat("Sun Elevation (deg)", &cfg->diorama_sun_elevation, 18.0f, 75.0f, "%.0f deg"))
            changed = true;
        if (cfg->render_mode == HD2D_MODE_DIORAMA) {
            if (ImGui::Checkbox("Wall Occlusion Fade (Extruded)", &cfg->diorama_wall_fade)) changed = true;
        }
    }

    if (ImGui::CollapsingHeader("Surface Renewal & PBR-Lite Materials")) {
        if (ImGui::Checkbox("Enable Surface Renewal (World-Space)", &cfg->surface_renewal_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->surface_renewal_enabled);
        if (ImGui::SliderFloat("Micro-Texture Strength", &cfg->micro_texture_strength, 0.00f, 2.00f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Contact AO (Wall Crevices)", &cfg->contact_ao_strength, 0.00f, 2.00f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Normal Strength (BG)", &cfg->normal_strength_bg, 0.00f, 2.00f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Normal Strength (OBJ Sprites)", &cfg->normal_strength_obj, 0.00f, 2.00f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Specular / Metallic Glint", &cfg->specular_strength, 0.00f, 2.00f, "%.2f"))
            changed = true;
        ImGui::EndDisabled();

        Hd2dPackStatus ps;
        Hd2d_Pack_GetStatus(&ps);
        ImGui::TextDisabled("HD Pack Hook: %s (%d overrides)%s%s", ps.pack_name, ps.override_count,
                            ps.active_override_bound ? " | Active: " : "",
                            ps.active_override_bound ? ps.active_label : "");
        ImGui::SameLine();
        if (ImGui::SmallButton("Reload Packs")) {
            Port_HD2D_ReloadPacks();
        }
    }

    if (ImGui::CollapsingHeader("Dynamic Lighting & Real Shadows")) {
        if (ImGui::Checkbox("Enable Dynamic Lighting & Shadows", &cfg->lighting_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->lighting_enabled);
        if (ImGui::SliderFloat("Ambient Intensity", &cfg->ambient_intensity, 0.10f, 2.00f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Dynamic Light Intensity", &cfg->dynamic_light_intensity, 0.00f, 2.50f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("2D Wall Shadow Strength", &cfg->shadow_strength, 0.00f, 1.00f, "%.2f")) changed = true;
        if (ImGui::Checkbox("2D Cast Sprite Shadows", &cfg->cast_sprite_shadows_enabled)) changed = true;
        if (cfg->cast_sprite_shadows_enabled) {
            if (ImGui::SliderFloat("Cast Sprite Shadow Opacity", &cfg->cast_sprite_shadow_strength, 0.00f, 1.50f,
                                   "%.2f"))
                changed = true;
        }
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Living Water, Ice, Swamp & Lava")) {
        if (ImGui::Checkbox("Enable Water / Lava Shader", &cfg->water_shader_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->water_shader_enabled);
        if (ImGui::SliderFloat("Liquid & Foam Intensity", &cfg->water_intensity, 0.00f, 1.80f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Sprite Reflection Strength", &cfg->water_reflection_strength, 0.00f, 1.50f, "%.2f"))
            changed = true;
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Atmosphere, Overworld Clouds & Native-Res HD Particles")) {
        if (ImGui::Checkbox("Enable Overworld Clouds, Sun Rays & Atmosphere", &cfg->atmosphere_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->atmosphere_enabled);
        if (ImGui::SliderFloat("Cloud Shadows Strength", &cfg->cloud_shadow_strength, 0.00f, 0.60f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Cloud Drift Speed", &cfg->cloud_drift_speed, 0.00f, 3.00f, "%.2fx")) changed = true;
        if (ImGui::SliderFloat("Cloud Scale", &cfg->cloud_scale, 0.40f, 2.50f, "%.2fx")) changed = true;
        if (ImGui::SliderFloat("Sun Rays (Overworld) Intensity", &cfg->sun_rays_overworld, 0.00f, 0.60f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("God Rays Intensity (2D Flat)", &cfg->god_rays_intensity, 0.00f, 2.00f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Low Animated Fog (2D Flat)", &cfg->fog_intensity, 0.00f, 2.00f, "%.2f"))
            changed = true;
        ImGui::EndDisabled();

        if (ImGui::Checkbox("Enable Native-Res HD Particles", &cfg->particles_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->particles_enabled);
        if (ImGui::SliderFloat("Particle Density", &cfg->particle_density, 0.00f, 1.50f, "%.2f")) changed = true;
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Living World: Gusting Wind & Day/Night Cycle")) {
        if (ImGui::Checkbox("Dynamic Wind (Intermittent Gusts)", &cfg->wind_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->wind_enabled);
        static const char* kWindInts[] = { "Subtle", "Normal", "Strong" };
        if (ImGui::Combo("Wind Intensity", &cfg->wind_intensity, kWindInts, 3)) changed = true;
        ImGui::EndDisabled();

        if (ImGui::Checkbox("Day / Night Cycle (Overworld)", &cfg->day_night_enabled)) changed = true;
        ImGui::BeginDisabled(!cfg->day_night_enabled);
        static const char* kDayModes[] = { "24 min (Default)", "12 min", "48 min", "System Clock", "Fixed Time" };
        if (ImGui::Combo("Day Duration", &cfg->day_night_mode, kDayModes, 5)) changed = true;
        float liveHr = Hd2d_World_GetHour();
        int hh = (int)liveHr;
        int mm = (int)((liveHr - (float)hh) * 60.0f);
        char timeLbl[32];
        snprintf(timeLbl, sizeof(timeLbl), "%02d:%02d", hh, mm);
        if (ImGui::SliderFloat("In-Game Time", &liveHr, 0.0f, 23.95f, timeLbl)) {
            cfg->day_night_hour = liveHr;
            Hd2d_World_SetHour(liveHr);
            changed = true;
        }
        if (ImGui::SmallButton("Dawn (06:00)")) { cfg->day_night_hour = 6.0f; cfg->day_night_mode = 4; Hd2d_World_SetHour(6.0f); changed = true; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Noon (12:00)")) { cfg->day_night_hour = 12.0f; cfg->day_night_mode = 4; Hd2d_World_SetHour(12.0f); changed = true; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Sunset (17:45)")) { cfg->day_night_hour = 17.75f; cfg->day_night_mode = 4; Hd2d_World_SetHour(17.75f); changed = true; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Night (22:30)")) { cfg->day_night_hour = 22.5f; cfg->day_night_mode = 4; Hd2d_World_SetHour(22.5f); changed = true; }
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Bloom & Cinematic Finishing")) {
        if (ImGui::Checkbox("Enable Selective Bloom", &cfg->bloom_enabled)) changed = true;
        if (cfg->bloom_enabled) {
            if (ImGui::SliderFloat("2D Flat Bloom Intensity", &cfg->bloom_intensity, 0.00f, 2.00f, "%.2f"))
                changed = true;
        }
        if (ImGui::SliderFloat("Biome Color Grading", &cfg->color_grading, 0.00f, 1.50f, "%.2f")) changed = true;
        if (ImGui::SliderFloat("Dungeon Vignette", &cfg->vignette_intensity, 0.00f, 2.00f, "%.2f")) changed = true;
        if (ImGui::Checkbox("2D Flat Tilt-Shift (Optional)", &cfg->tilt_shift_enabled)) changed = true;
        if (cfg->tilt_shift_enabled) {
            if (ImGui::SliderFloat("2D Flat Tilt-Shift Strength", &cfg->tilt_shift_strength, 0.00f, 1.00f, "%.2f"))
                changed = true;
        }
    }

    ImGui::PopItemWidth();

    ImGui::Spacing();
    if (ImGui::Button("Reset Defaults")) {
        Hd2d_Config_ResetDefaults();
        changed = false;
    }
    ImGui::EndDisabled();

    if (changed) {
        Hd2d_Config_Save();
    }

#ifdef TMC_GPU_RENDERER
    const Hd2dLiveTelemetry& tel = Hd2d_GetLiveTelemetry();
    ImGui::SeparatorText("Live Pipeline Telemetry");
    if (tel.active) {
        ImGui::Text("Active Path: %s | HUD Isolated: %s | Effect Weight: %.2f",
                    tel.diorama_active
                        ? (cfg->render_mode == HD2D_MODE_MIRAGE ? "Diorama Mirage (Pokemon Style)"
                                                                : "Diorama Extruded")
                        : (tel.is_gameplay ? "2D Flat HD-2D" : "Non-Gameplay (Passthrough)"),
                    tel.hud_isolated ? "YES" : "NO", tel.effect_weight);
        ImGui::Text("Biome: %s (Area 0x%02X, Room 0x%02X) | Darkness: %.2f",
                    Hd2d_Biome_Name(tel.biome), tel.area_id, tel.room_id, tel.darkness);
        ImGui::Text("Dynamic Lights: %d / %d | Native HD Particles: %d / %d | ShadowMap: %dpx",
                    tel.light_count, HD2D_MAX_LIGHTS, tel.particle_count, HD2D_MAX_PARTICLES,
                    cfg->preset >= HD2D_PRESET_HIGH ? 2048 : 1024);
    } else {
        ImGui::TextDisabled("HD-2D inactive — running original zero-cost path.");
    }
#endif
}
