// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_screen_filter.frag — Final Parameterized Screen Filter & Shader Pass
 * (Vulkan 1.1 Mobile-Safe, PC + Android arm64-v8a).
 *
 * Ports ALL PC screen filters (LCD Grid, Handheld GBA, Scanlines, CRT Composite,
 * CRT RF, Vignette) with live user-tunable sliders, working seamlessly over BOTH
 * Original GBA AND Diorama Mirage / HD-2D!
 *
 * 100% GPU bypass in C++ when screenFilterEnabled == false or preset == 0 (None).
 */

layout(set = 2, binding = 0) uniform sampler2D uSrcTex;

layout(set = 3, binding = 0, std140) uniform ScreenFilterUbo {
    vec4 sizeAndLogical;  /* xy = output size (swapW, swapH), zw = logical GBA size (logW, 160) */
    vec4 filterCore;      /* x = preset (1..6), y = intensity (0..1.5), z = scanlines (0..1), w = curvature (0..0.35) */
    vec4 filterDetail;    /* x = lcdGrid (0..1), y = sharpness (0..1), z = unused, w = unused */
} u;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

/* Barrel curvature matching classic CRT glass tubes (0 = flat). */
vec2 applyCurvature(vec2 uv, float amount) {
    if (amount <= 0.001) {
        return uv;
    }
    vec2 cc = uv * 2.0 - 1.0;
    float r2 = dot(cc, cc);
    cc *= (1.0 + amount * 0.42 * r2);
    return cc * 0.5 + 0.5;
}

vec3 sampleSharpOrSoft(vec2 uv, float sharpness) {
    vec2 texel = 1.0 / max(u.sizeAndLogical.xy, vec2(1.0));
    vec3 c = texture(uSrcTex, uv).rgb;
    if (sharpness < 0.98) {
        vec3 blur = (texture(uSrcTex, uv + vec2(texel.x, 0.0)).rgb
                   + texture(uSrcTex, uv - vec2(texel.x, 0.0)).rgb
                   + texture(uSrcTex, uv + vec2(0.0, texel.y)).rgb
                   + texture(uSrcTex, uv - vec2(0.0, texel.y)).rgb) * 0.25;
        c = mix(blur, c, clamp(sharpness, 0.0, 1.0));
    }
    return c;
}

void main() {
    int preset      = int(u.filterCore.x + 0.5);
    float intensity = clamp(u.filterCore.y, 0.0, 1.5);
    float scanStr   = clamp(u.filterCore.z, 0.0, 1.0);
    float curv      = clamp(u.filterCore.w, 0.0, 0.35);
    float gridStr   = clamp(u.filterDetail.x, 0.0, 1.0);
    float sharp     = clamp(u.filterDetail.y, 0.0, 1.0);

    bool isCrt = (preset == 4 || preset == 5);
    vec2 uv = isCrt ? applyCurvature(vTexCoord, curv * min(intensity, 1.2)) : vTexCoord;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        oColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 base = sampleSharpOrSoft(uv, sharp);
    vec3 col  = base;
    vec2 logSize = max(u.sizeAndLogical.zw, vec2(240.0, 160.0));
    vec2 outSize = max(u.sizeAndLogical.xy, vec2(1.0));
    vec2 gbaPos  = uv * logSize;
    vec2 cell    = fract(gbaPos);

    if (preset == 1 || preset == 2) {
        /* 1 = LCD Grid (GBA), 2 = Handheld GBA (reflective LCD cool tint + subpixel grid) */
        float lineX = smoothstep(0.0, 0.14, cell.x) * smoothstep(0.0, 0.14, 1.0 - cell.x);
        float lineY = smoothstep(0.0, 0.14, cell.y) * smoothstep(0.0, 0.14, 1.0 - cell.y);
        float gridMask = mix(1.0, lineX * lineY, gridStr * 0.42);
        /* Subtle RGB subpixel triad tint */
        float triad = fract(cell.x * 3.0);
        vec3 subRgb = (cell.x < 0.333) ? vec3(1.06, 0.97, 0.97)
                    : (cell.x < 0.666) ? vec3(0.97, 1.06, 0.97)
                                       : vec3(0.97, 0.97, 1.06);
        col = base * gridMask * mix(vec3(1.0), subRgb, gridStr * 0.32 + 0.01 * triad);
        if (preset == 2) {
            /* Classic reflective GBA SP cool-green LCD tint + subtle corner falloff */
            col *= vec3(0.95, 1.01, 0.97);
            vec2 d = (uv - 0.5) * 1.45;
            col *= clamp(1.0 - dot(d, d) * 0.14, 0.78, 1.0);
        }
    } else if (preset == 3) {
        /* 3 = Scanlines */
        float wave = 0.5 + 0.5 * cos(gbaPos.y * 6.2831853);
        float scan = 1.0 - scanStr * 0.46 * (1.0 - wave);
        col = base * scan;
    } else if (preset == 4) {
        /* 4 = CRT Composite (3-tap horizontal chroma blend + aperture grille + warm phosphor + scanlines) */
        vec2 dx = vec2(1.15 / logSize.x, 0.0);
        vec3 cL = texture(uSrcTex, clamp(uv - dx, vec2(0.0), vec2(1.0))).rgb;
        vec3 cR = texture(uSrcTex, clamp(uv + dx, vec2(0.0), vec2(1.0))).rgb;
        col = base * 0.68 + (cL + cR) * 0.16;
        /* Aperture grille phosphor mask */
        float px = mod(floor(gl_FragCoord.x), 3.0);
        vec3 ag = (px < 0.5) ? vec3(1.08, 0.94, 0.94)
                : (px < 1.5) ? vec3(0.94, 1.08, 0.94)
                             : vec3(0.94, 0.94, 1.08);
        col *= mix(vec3(1.0), ag, 0.45);
        /* Scanlines & warm CRT phosphor glow */
        float scan = 1.0 - scanStr * 0.42 * (0.5 - 0.5 * cos(gbaPos.y * 6.2831853));
        col *= scan * vec3(1.05, 1.01, 0.94);
        /* Subtle tube corner vignette */
        vec2 d = (uv - 0.5) * 1.55;
        col *= clamp(1.0 - dot(d, d) * 0.22, 0.65, 1.0);
    } else if (preset == 5) {
        /* 5 = CRT RF (5-tap warm RF horizontal smear + chroma fringing + AG mask + scanlines) */
        vec2 dx = vec2(1.35 / logSize.x, 0.0);
        vec3 s0 = texture(uSrcTex, clamp(uv - dx * 2.0, vec2(0.0), vec2(1.0))).rgb;
        vec3 s1 = texture(uSrcTex, clamp(uv - dx,       vec2(0.0), vec2(1.0))).rgb;
        vec3 s3 = texture(uSrcTex, clamp(uv + dx,       vec2(0.0), vec2(1.0))).rgb;
        vec3 s4 = texture(uSrcTex, clamp(uv + dx * 2.0, vec2(0.0), vec2(1.0))).rgb;
        col = base * 0.46 + (s1 + s3) * 0.20 + (s0 + s4) * 0.07;
        /* Mild RF chroma offset */
        col.r = mix(col.r, s1.r, 0.14);
        col.b = mix(col.b, s3.b, 0.14);
        float px = mod(floor(gl_FragCoord.x), 3.0);
        vec3 ag = (px < 0.5) ? vec3(1.09, 0.93, 0.93)
                : (px < 1.5) ? vec3(0.93, 1.09, 0.93)
                             : vec3(0.93, 0.93, 1.09);
        col *= mix(vec3(1.0), ag, 0.52);
        float scan = 1.0 - scanStr * 0.50 * (0.5 - 0.5 * cos(gbaPos.y * 6.2831853));
        col *= scan * vec3(1.07, 1.00, 0.91);
        vec2 d = (uv - 0.5) * 1.62;
        col *= clamp(1.0 - dot(d, d) * 0.28, 0.58, 1.0);
    } else if (preset == 6) {
        /* 6 = Vignette */
        vec2 d = (uv - 0.5) * 1.65;
        float vig = clamp(1.0 - dot(d, d) * 0.42, 0.42, 1.0);
        col = base * vig;
    }

    vec3 outRgb = mix(base, col, clamp(intensity, 0.0, 1.0));
    if (intensity > 1.0) {
        outRgb = mix(outRgb, col * col / max(base, vec3(0.02)), (intensity - 1.0) * 0.45);
    }
    oColor = vec4(clamp(outRgb, 0.0, 1.0), 1.0);
}
