// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_ppu_mrt.frag — Pass 1: Zero-readback MRT GPU PPU rasterizer (384x160).
 *
 * Reuses port/shaders/ppu_core.glsl and its 8 SSBOs to output 3 render targets
 * simultaneously in Vulkan 1.1 / SDL3 GPU:
 *   location 0: WorldColor (RGBA8_UNORM) — BG1..3 + world OBJs (or full frame outside gameplay)
 *   location 1: WorldMeta  (RGBA8_UNORM) — R: depth class, G: emissive mask, B: entity flag, A: coverage
 *   location 2: HudColor   (RGBA8_UNORM) — BG0 + HUD OAM slots (transparent elsewhere)
 */
#extension GL_GOOGLE_include_directive : require

layout(set = 2, binding = 0, std430) readonly buffer BgPalette { uint data[]; } bgpal;
layout(set = 2, binding = 1, std430) readonly buffer IoPerLine { uint data[]; } io;
layout(set = 2, binding = 2, std430) readonly buffer Vram { uint data[]; } vram;
layout(set = 2, binding = 3, std430) readonly buffer ObjPalette { uint data[]; } objpal;
layout(set = 2, binding = 4, std430) readonly buffer Oam { uint data[]; } oam;
layout(set = 2, binding = 5, std430) readonly buffer AffineRef { int data[]; } aff;
layout(set = 2, binding = 6, std430) readonly buffer WsShadow { uint data[]; } wss;
layout(set = 2, binding = 7, std430) readonly buffer ObjCull { uint data[]; } objcull;

layout(set = 3, binding = 0, std140) uniform Params {
    ivec4 geom;
    uvec4 misc;
    ivec4 ws;
    ivec4 wsmsg;
    ivec4 wsbase;
} params;

layout(set = 3, binding = 1, std140) uniform Hd2dMrtParams {
    uvec4 hudOamMask;      /* 128-bit mask: bit i set => OAM slot i is PORT_VOXEL_OAM_HUD */
    uvec4 emissiveOamMask; /* 128-bit mask: bit i set => OAM slot i is near a light-emitting entity */
    uvec4 decalOamMask;    /* 128-bit mask: bit i set => OAM slot i is PORT_VOXEL_OAM_DECAL */
    /* mrtFlags: x=hud_isolated(0/1), y=suppress_dark_veil(0/1), z=color_correct(0/1), w=is_gameplay(0/1) */
    uvec4 mrtFlags;
} mrt;

layout(location = 0) out vec4 oWorldColor;
layout(location = 1) out vec4 oWorldMeta;
layout(location = 2) out vec4 oHudColor;

#include "../../shaders/ppu_core.glsl"

bool mask_test(uvec4 m, int idx) {
    uint word = m[idx >> 5];
    return ((word >> uint(idx & 31)) & 1u) != 0u;
}

float srgb_oetf_ch(float lin) {
    float c = clamp(lin, 0.0, 1.0);
    if (c <= 0.0031308) {
        return 12.92 * c;
    }
    return 1.055 * pow(max(c, 1e-6), 1.0 / 2.4) - 0.055;
}

vec3 apply_gba_color_correction(vec3 c) {
    /* Mirrors port_ppu.cpp::Port_PPU_BuildColorLut (PORT_GBA_LCD_GAMMA = 4.0).
     * Uses exact multiplications instead of pow(0.0, 4.0) to prevent Mali Valhall NaNs. */
    vec3 v = clamp(c, 0.0, 1.0);
    vec3 v2 = v * v;
    vec3 p = v2 * v2;
    return clamp(vec3(srgb_oetf_ch(p.r), srgb_oetf_ch(p.g), srgb_oetf_ch(p.b)), 0.0, 1.0);
}

/* Heuristic emissive cue for bright fiery/magical pixels on world tiles/sprites
 * (never fires on neutral daytime greens/browns/stone). */
float estimate_pixel_emissive(vec3 rgb, bool isEntity, bool isEmissiveObj) {
    float maxC = max(rgb.r, max(rgb.g, rgb.b));
    float minC = min(rgb.r, min(rgb.g, rgb.b));
    float sat = (maxC > 0.001) ? ((maxC - minC) / maxC) : 0.0;

    if (isEmissiveObj) {
        /* Emissive entity sprites: glowing core pixels pop into selective bloom. */
        float lum = dot(rgb, vec3(0.299, 0.587, 0.114));
        return clamp(smoothstep(0.32, 0.80, max(lum, maxC * 0.92)), 0.15, 1.0);
    }

    /* Warm fire / molten lava / torch flames on BG tiles: high red, low blue. */
    float fireScore = smoothstep(0.76, 0.96, rgb.r) * smoothstep(0.42, 0.14, rgb.b) * smoothstep(0.45, 0.78, sat);
    /* Bright cyan / emerald portal magic. */
    float magicScore = smoothstep(0.70, 0.94, min(rgb.g, rgb.b)) * smoothstep(0.50, 0.20, rgb.r) * smoothstep(0.45, 0.75, sat);
    float h = max(fireScore, magicScore) * (isEntity ? 0.75 : 0.65);
    return clamp(h, 0.0, 1.0);
}

/* Split OAM resolve matching ppu_core.glsl::obj_resolve, routing HUD OAM slots
 * to the HUD outputs while keeping world entity/decal OBJs in the world pass. */
void obj_resolve_split(int x, int line, uint line_dispcnt, bool isolate_hud,
                       out bool w_found, out uint w_col, out int w_pri, out bool w_semi,
                       out bool w_emissive, out bool w_decal,
                       out bool h_found, out uint h_col,
                       out bool out_window) {
    w_found = false;
    w_col = 0u;
    w_pri = 100;
    w_semi = false;
    w_emissive = false;
    w_decal = false;
    h_found = false;
    h_col = 0u;
    out_window = false;

    bool obj_1d = (line_dispcnt & DISP_OBJ_1D) != 0u;
    int frame_width = params.geom.x;
    int viewport = frame_width;
    uint mosaic_reg = io_u16(line, IO_MOSAIC);
    int mos_h = int((mosaic_reg >> 8u) & 0xFu) + 1;
    int mos_v = int((mosaic_reg >> 12u) & 0xFu) + 1;

    uint cull_base = uint(line) * 129u;
    uint cull_count = objcull.data[cull_base];
    for (uint ci = 0u; ci < cull_count; ++ci) {
        int i = int(objcull.data[cull_base + 1u + ci]);
        uint attr0 = oam_u16(i * 4 + 0);
        uint attr1 = oam_u16(i * 4 + 1);
        uint attr2 = oam_u16(i * 4 + 2);
        bool affine = ((attr0 >> 8u) & 1u) != 0u;
        bool double_size = affine && (((attr0 >> 9u) & 1u) != 0u);
        bool hidden = !affine && (((attr0 >> 9u) & 1u) != 0u);
        if (hidden) {
            continue;
        }
        uint shape = (attr0 >> 14u) & 3u;
        uint size = (attr1 >> 14u) & 3u;
        if (shape >= 3u) {
            continue;
        }
        int obj_w = OBJ_W[int(shape) * 4 + int(size)];
        int obj_h = OBJ_H[int(shape) * 4 + int(size)];
        int bw = obj_w;
        int bh = obj_h;
        if (affine && double_size) {
            bw *= 2;
            bh *= 2;
        }
        int obj_y = int(attr0 & 0xFFu);
        if (obj_y >= 160) {
            obj_y -= 256;
        }
        if (line < obj_y || line >= obj_y + bh) {
            continue;
        }
        int obj_x = int(attr1 & 0x1FFu);
        if (obj_x >= frame_width) {
            obj_x -= 512;
        }
        if (obj_x + bw <= 0 || obj_x >= viewport) {
            continue;
        }
        if (x < obj_x || x >= obj_x + bw) {
            continue;
        }

        bool mosaic_on = (((attr0 >> 12u) & 1u) != 0u) && (mos_h > 1 || mos_v > 1);
        int eff_line = line;
        if (mosaic_on) {
            eff_line = line - (line % mos_v);
            if (eff_line < obj_y) {
                continue;
            }
        }
        int half_w = bw / 2;
        int half_h = bh / 2;
        int sprite_half_w = obj_w / 2;
        int sprite_half_h = obj_h / 2;
        int input_rel_y = eff_line - obj_y - half_h;
        bool mosaic_x_on = mosaic_on && mos_h > 1;

        int eff_sx = x - obj_x;
        if (mosaic_x_on) {
            int snapped_x = x - (x % mos_h);
            eff_sx = snapped_x - obj_x;
            if (eff_sx < 0) {
                continue;
            }
        }

        int tex_x;
        int tex_y;
        if (affine) {
            uint grp = (attr1 >> 9u) & 0x1Fu;
            int pa = sx16(oam_u16(int(grp) * 16 + 3));
            int pb = sx16(oam_u16(int(grp) * 16 + 7));
            int pc = sx16(oam_u16(int(grp) * 16 + 11));
            int pd = sx16(oam_u16(int(grp) * 16 + 15));
            int input_rel_x = eff_sx - half_w;
            tex_x = ((pa * input_rel_x + pb * input_rel_y) >> 8) + sprite_half_w;
            tex_y = ((pc * input_rel_x + pd * input_rel_y) >> 8) + sprite_half_h;
            if (tex_x < 0 || tex_x >= obj_w || tex_y < 0 || tex_y >= obj_h) {
                continue;
            }
        } else {
            bool hflip = ((attr1 >> 12u) & 1u) != 0u;
            bool vflip = ((attr1 >> 13u) & 1u) != 0u;
            int draw_x = hflip ? (obj_w - 1 - eff_sx) : eff_sx;
            int draw_y = eff_line - obj_y;
            if (vflip) {
                draw_y = obj_h - 1 - draw_y;
            }
            tex_x = draw_x;
            tex_y = draw_y;
        }

        int tile_row = tex_y / 8;
        int pixel_y = tex_y % 8;
        int tile_col = tex_x / 8;
        int pixel_x = tex_x % 8;
        int tiles_w = obj_w / 8;
        bool bpp8 = ((attr0 >> 13u) & 1u) != 0u;
        uint base_tile = attr2 & 0x3FFu;
        uint tile_index;
        if (obj_1d) {
            tile_index = bpp8 ? (base_tile + uint(tile_row * tiles_w + tile_col) * 2u)
                              : (base_tile + uint(tile_row * tiles_w + tile_col));
        } else {
            tile_index = bpp8 ? (base_tile + uint(tile_row * 32 + tile_col * 2))
                              : (base_tile + uint(tile_row * 32 + tile_col));
        }
        uint color_index;
        if (bpp8) {
            uint addr = OBJ_TILE_BASE + tile_index * 32u + uint(pixel_y) * 8u + uint(pixel_x);
            color_index = vram_u8(addr);
        } else {
            uint addr = OBJ_TILE_BASE + tile_index * 32u + uint(pixel_y) * 4u + uint(pixel_x / 2);
            uint pkbyte = vram_u8(addr);
            color_index = ((pixel_x & 1) != 0) ? (pkbyte >> 4u) : (pkbyte & 0xFu);
        }
        if (color_index == 0u) {
            continue;
        }
        uint mode = (attr0 >> 10u) & 3u;
        if (mode == 2u) {
            out_window = true;
            continue;
        }

        uint pal_idx = bpp8 ? color_index : (((attr2 >> 12u) & 0xFu) * 16u + color_index);
        uint col = objpal_u16(int(pal_idx));
        bool is_hud_slot = isolate_hud && mask_test(mrt.hudOamMask, i);

        if (is_hud_slot) {
            if (!h_found) {
                h_col = col;
                h_found = true;
            }
        } else {
            if (!w_found) {
                w_col = col;
                w_pri = int((attr2 >> 10u) & 3u);
                w_semi = (mode == 1u);
                w_emissive = mask_test(mrt.emissiveOamMask, i);
                w_decal = mask_test(mrt.decalOamMask, i);
                w_found = true;
            }
        }
    }
}

void main() {
    int x = clamp(int(gl_FragCoord.x), 0, max(params.geom.x - 1, 0));
    int line = clamp(int(gl_FragCoord.y), 0, max(params.geom.y - 1, 0));
    bool color_correct = (mrt.mrtFlags.z != 0u);

    if ((params.misc.x & DISP_FORCED_BLANK) != 0u) {
        oWorldColor = vec4(1.0, 1.0, 1.0, 1.0);
        oWorldMeta = vec4(0.0, 0.0, 0.0, 1.0);
        oHudColor = vec4(0.0);
        return;
    }

    bool isolate_hud = (mrt.mrtFlags.x != 0u);
    bool suppress_dark_veil = (mrt.mrtFlags.y & 1u) != 0u;
    bool suppress_gba_clouds = (mrt.mrtFlags.y & 2u) != 0u;
    bool affine = (params.geom.w != 0);
    uint line_dispcnt = affine ? params.misc.x : io_u16(line, IO_DISPCNT);
    uint backdrop = bgpal_u16(0);

    bool bg_on[4];
    bool bg_op[4];
    uint bg_col[4];
    int bg_pri[4];
    for (int bg = 0; bg < 4; ++bg) {
        bg_pri[bg] = int(bg_priority(bg, line));
        bg_on[bg] = (line_dispcnt & (DISP_BG0_ON << uint(bg))) != 0u;
        bg_op[bg] = false;
        bg_col[bg] = 0u;
        if (affine && bg == 3) {
            bg_on[bg] = false;
        }
        if (!bg_on[bg]) {
            continue;
        }
        if (affine && bg == 2) {
            uint ci = bg2_affine_pixel(x, line);
            if (ci != 0u) {
                bg_op[bg] = true;
                bg_col[bg] = bgpal_u16(int(ci));
            }
        } else {
            uint pal_index;
            uint ci = bg_text_pixel(bg, x, line, pal_index);
            if (ci != 0u) {
                bg_op[bg] = true;
                bg_col[bg] = bgpal_u16(int(pal_index));
            }
        }
    }

    bool obj_on = (line_dispcnt & DISP_OBJ_ON) != 0u;
    bool w_obj_found = false;
    uint w_obj_col = 0u;
    int w_obj_pri = 100;
    bool w_obj_semi = false;
    bool w_obj_emissive = false;
    bool w_obj_decal = false;
    bool h_obj_found = false;
    uint h_obj_col = 0u;
    bool obj_window = false;
    if (obj_on) {
        obj_resolve_split(x, line, line_dispcnt, isolate_hud,
                          w_obj_found, w_obj_col, w_obj_pri, w_obj_semi, w_obj_emissive, w_obj_decal,
                          h_obj_found, h_obj_col, obj_window);
    }

    /* Window resolution (identical to ppu_core.glsl). */
    int frame_width = params.geom.x;
    bool win0_on = (line_dispcnt & DISP_WIN0_ON) != 0u;
    bool win1_on = (line_dispcnt & DISP_WIN1_ON) != 0u;
    bool objwin_on = (line_dispcnt & DISP_OBJWIN_ON) != 0u;
    bool any_window = win0_on || win1_on || objwin_on;
    uint win_ctrl = 0x3Fu;
    if (any_window) {
        uint winin = io_u16(line, IO_WININ);
        uint winout = io_u16(line, IO_WINOUT);
        uint win0h = io_u16(line, IO_WIN0H);
        uint win0v = io_u16(line, IO_WIN0V);
        uint win1h = io_u16(line, IO_WIN1H);
        uint win1v = io_u16(line, IO_WIN1V);
        int w0l = int(win0h >> 8u), w0r = int(win0h & 0xFFu);
        int w0t = int(win0v >> 8u), w0b = int(win0v & 0xFFu);
        int w1l = int(win1h >> 8u), w1r = int(win1h & 0xFFu);
        int w1t = int(win1v >> 8u), w1b = int(win1v & 0xFFu);
        if (w0r > frame_width) w0r = frame_width;
        if (w0b > 160) w0b = 160;
        if (w1r > frame_width) w1r = frame_width;
        if (w1b > 160) w1b = 160;
        bool w0hw = w0l > w0r, w0vw = w0t > w0b;
        bool w1hw = w1l > w1r, w1vw = w1t > w1b;
        bool w0va = win0_on && (w0vw ? (line >= w0t || line < w0b) : (line >= w0t && line < w0b));
        bool w1va = win1_on && (w1vw ? (line >= w1t || line < w1b) : (line >= w1t && line < w1b));
        win_ctrl = winout & 0x3Fu;
        if (objwin_on && obj_window) { win_ctrl = (winout >> 8u) & 0x3Fu; }
        if (w1va) {
            bool in_h = w1hw ? (x >= w1l || x < w1r) : (x >= w1l && x < w1r);
            if (in_h) { win_ctrl = (winin >> 8u) & 0x3Fu; }
        }
        if (w0va) {
            bool in_h = w0hw ? (x >= w0l || x < w0r) : (x >= w0l && x < w0r);
            if (in_h) { win_ctrl = winin & 0x3Fu; }
        }
    }
    bool vis_bg[4] = bool[4]((win_ctrl & 0x01u) != 0u, (win_ctrl & 0x02u) != 0u,
                             (win_ctrl & 0x04u) != 0u, (win_ctrl & 0x08u) != 0u);
    bool vis_obj = (win_ctrl & 0x10u) != 0u;
    bool allow_sfx = (win_ctrl & 0x20u) != 0u;

    /* ---- Target 2: Isolated HUD (BG0 + PORT_VOXEL_OAM_HUD) ---- */
    if (isolate_hud) {
        if (h_obj_found && vis_obj) {
            vec3 hc = rgb555_to_rgba(h_obj_col).rgb;
            if (color_correct) hc = apply_gba_color_correction(hc);
            oHudColor = vec4(hc, 1.0);
        } else if (bg_on[0] && vis_bg[0] && bg_op[0]) {
            vec3 hc = rgb555_to_rgba(bg_col[0]).rgb;
            if (color_correct) hc = apply_gba_color_correction(hc);
            oHudColor = vec4(hc, 1.0);
        } else {
            oHudColor = vec4(0.0);
        }
    } else {
        oHudColor = vec4(0.0);
    }

    /* ---- Targets 0 & 1: WorldColor + WorldMeta ---- */
    uint bldcnt = io_u16(line, IO_BLDCNT);
    int effect = int((bldcnt >> 6u) & 3u);
    int eva = int(io_u16(line, IO_BLDALPHA) & 0x1Fu); if (eva > 16) eva = 16;
    int evb = int((io_u16(line, IO_BLDALPHA) >> 8u) & 0x1Fu); if (evb > 16) evb = 16;
    int evy = int(io_u16(line, IO_BLDY) & 0x1Fu); if (evy > 16) evy = 16;

    /* Optionally suppress LightManager's dark BG3 alpha veil in dark rooms, AND
     * suppress Capcom's pixelated GBA BG3 cloud-shadow blobs in open-sky Overworld
     * so our silky-smooth high-res GPU Pokemon-style clouds render cleanly instead! */
    bool skip_bg3_dark_veil = suppress_dark_veil && bg_on[3] && (bg_pri[3] == 0) &&
                              (effect == 1) && is_first_target(bldcnt, 3);
    bool skip_bg3_gba_cloud = suppress_gba_clouds && bg_on[3] && (bg_pri[3] <= 1) &&
                              (effect == 1) && is_first_target(bldcnt, 3) && (eva < 14);

    int order[4] = int[4](0, 1, 2, 3);
    for (int i = 1; i < 4; ++i) {
        int key = order[i];
        int kp = bg_pri[key];
        int j = i - 1;
        while (j >= 0 && bg_pri[order[j]] > kp) {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = key;
    }

    uint top_col = backdrop;
    int top_layer = 5;
    uint bot_col = backdrop;
    int bot_layer = 5;
    bool found_top = false;
    bool found_bottom = false;
    bool obj_candidate = w_obj_found && vis_obj;
    bool obj_emitted = false;

    for (int oi = 0; oi < 4 && !found_bottom; ++oi) {
        int bg = order[oi];
        if (obj_candidate && !obj_emitted && bg_pri[bg] >= w_obj_pri) {
            if (!found_top) { top_col = w_obj_col; top_layer = 4; found_top = true; }
            else { bot_col = w_obj_col; bot_layer = 4; found_bottom = true; }
            obj_emitted = true;
            if (found_bottom) { break; }
        }
        if (isolate_hud && bg == 0) {
            continue; /* BG0 routed exclusively to HudColor during gameplay */
        }
        if ((skip_bg3_dark_veil || skip_bg3_gba_cloud) && bg == 3) {
            continue;
        }
        if (!bg_on[bg] || !vis_bg[bg] || !bg_op[bg]) {
            continue;
        }
        if (!found_top) { top_col = bg_col[bg]; top_layer = bg; found_top = true; }
        else { bot_col = bg_col[bg]; bot_layer = bg; found_bottom = true; }
    }
    if (obj_candidate && !obj_emitted && !found_bottom) {
        if (!found_top) { top_col = w_obj_col; top_layer = 4; found_top = true; }
        else { bot_col = w_obj_col; bot_layer = 4; found_bottom = true; }
    }

    uint out_col = top_col;
    if (allow_sfx) {
        if (top_layer == 4 && w_obj_semi) {
            if (is_second_target(bldcnt, bot_layer)) {
                out_col = blend_alpha(top_col, bot_col, eva, evb);
            } else if (effect == 2) {
                out_col = blend_brighten(top_col, evy);
            } else if (effect == 3) {
                out_col = blend_darken(top_col, evy);
            }
        } else if (effect == 1) {
            if (is_first_target(bldcnt, top_layer) && is_second_target(bldcnt, bot_layer)) {
                out_col = blend_alpha(top_col, bot_col, eva, evb);
            }
        } else if (effect == 2) {
            if (is_first_target(bldcnt, top_layer)) { out_col = blend_brighten(top_col, evy); }
        } else if (effect == 3) {
            if (is_first_target(bldcnt, top_layer)) { out_col = blend_darken(top_col, evy); }
        }
    }

    vec3 worldRgb = rgb555_to_rgba(out_col).rgb;
    if (color_correct) {
        worldRgb = apply_gba_color_correction(worldRgb);
    }

    /* WorldMeta packing:
     *   R: depth class (0.0 = ground/BG2/backdrop/decal, 0.4 = BG1 walls/upper,
     *                   0.75 = world OBJ sprite, 1.0 = BG3 high overlay)
     *   G: emissive mask
     *   B: entity flag (1.0 = world OBJ sprite, 0.0 = BG)
     *   A: world coverage (1.0)
     */
    float depthClass = 0.0;
    float entityFlag = 0.0;
    if (top_layer == 4) {
        if (w_obj_decal) {
            depthClass = 0.05;
            entityFlag = 0.0;
        } else {
            depthClass = 0.75;
            entityFlag = 1.0;
        }
    } else if (top_layer == 1) {
        depthClass = 0.40;
    } else if (top_layer == 3 && bg_pri[3] <= 1) {
        depthClass = 1.00;
    } else {
        depthClass = 0.0;
    }

    bool isEntity = (entityFlag > 0.5);
    float emissive = (mrt.mrtFlags.w != 0u)
                         ? estimate_pixel_emissive(worldRgb, isEntity, isEntity && w_obj_emissive)
                         : 0.0;
    /* Exact pixel-by-pixel BG1 canopy/roof silhouette opacity for organic raymarch shadows. */
    float bg1Alpha = (bg_on[1] && vis_bg[1] && bg_op[1]) ? 1.0 : 0.0;

    oWorldColor = vec4(worldRgb, 1.0);
    oWorldMeta = vec4(depthClass, emissive, entityFlag, bg1Alpha);
}
