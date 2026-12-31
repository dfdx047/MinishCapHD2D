// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_composite.frag — Pass E: Final 2.5D Diorama Presentation
 * Composite -> swapchain (swap_w x swap_h).
 *
 * Combines:
 *   - Crisp 2.5D Diorama scene blended smoothly with 2-pass Tilt-Shift Bokeh DoF
 *   - Selective Dual-Kawase Sun Bloom + Emissive Glow
 *   - Hue-preserving highlight rolloff + vibrant miniature diorama color grading
 *   - Optional Split-Screen 50/50 (Left = Original 2D, Right = 2.5D Diorama)
 *   - 100% pure, crisp, unblurred 2D HudColor composited on top in GBA aspect rect
 */

layout(set = 2, binding = 0) uniform sampler2D uDioramaScene; /* RGB = sharp 3D, A = CoC */
layout(set = 2, binding = 1) uniform sampler2D uDofTex;       /* RGB = 2-pass bokeh DoF */
layout(set = 2, binding = 2) uniform sampler2D uBloomTex;     /* RGB = Dual-Kawase Sun Bloom */
layout(set = 2, binding = 3) uniform sampler2D uHudColor;     /* RGBA = pure 2D HUD (MRT Pass 1) */
layout(set = 2, binding = 4) uniform sampler2D uOriginalTex;  /* RGB = Original 2D GBA frame */

layout(set = 3, binding = 0, std140) uniform DioramaCompositeUbo {
    vec4 hudRect;          /* xy = normalized rect origin (x0,y0), zw = normalized rect size (w,h) */
    vec4 logicalAndSwap;   /* xy = logicalSize (W,160), zw = swapSize (swapW, swapH) */
    vec4 postParams;       /* x = dofStrength, y = sunBloomInt, z = colorGrading, w = vignetteStr */
    vec4 splitAndState;    /* x = splitEnabled, y = splitPos, z = effectWeight, w = biome (0..4) */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

vec2 sharpPixelUv(vec2 uv, vec2 texSize, vec2 viewPx) {
    vec2 p = uv * texSize;
    vec2 fw = max(texSize / max(viewPx, vec2(1.0)), vec2(1e-4));
    vec2 q = p - 0.5;
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 t = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);
    return (i + t + 0.5) / texSize;
}

vec3 softHighlightRolloff(vec3 c) {
    /* DramaticVoxel-style airy daylight shoulder starting at 0.90:
     * Bright sunlit clearings & paths roll smoothly toward airy cream-white (just like
     * the bright sunlit paths in the 8 Pokemon references!) without neon clipping! */
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= 0.90) {
        return clamp(c, 0.0, 1.0);
    }
    float hi = peak - 0.90;
    float newPeak = 0.90 + (hi / (1.0 + hi * 2.20)) * 0.10;
    vec3 rolled = c * (newPeak / peak);
    /* Airy sunlit highlight desaturation toward crisp cream-white (matches Pokemon paths!). */
    float desat = smoothstep(0.90, 1.38, peak) * 0.26;
    float l = dot(rolled, vec3(0.299, 0.587, 0.114));
    return clamp(mix(rolled, vec3(l * 1.01, l * 1.01, l * 0.99), desat), 0.0, 1.0);
}

vec3 applyDioramaGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 g = c;
    float s = clamp(strength, 0.0, 1.5);
    float sf = min(s, 1.25);

    if (biome == 0 || biome == 1) {
        /* === Faithful Hue-Preserving Minish Cap Cinematic Finish ===
         * ZERO global hue rotation: Zelda's blonde hair stays 100% golden blonde,
         * dirt paths stay warm earth, grass & tunic stay true to Capcom's art direction!
         * Applies strictly luminance-preserving contrast & crisp shadow depth. */
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        if (l > 1e-4) {
            /* Hue-invariant luminance S-curve: scales RGB proportionally so R:G:B never shifts! */
            float lCurve = l * l * (3.0 - 2.0 * l);
            float lNew = mix(l, lCurve, 0.24 * sf);
            /* Subtle firm shadow anchor for richer outlines & deeper tree shadows */
            lNew *= mix(0.88, 1.0, smoothstep(0.0, 0.28, l));
            g = g * (lNew / l);
        }

        /* Very gentle cool-shadow / neutral-warm daylight balance (never shifts yellows green!) */
        float l2 = dot(g, vec3(0.299, 0.587, 0.114));
        vec3 coolSh = vec3(0.92, 0.96, 1.05);
        vec3 warmHi = vec3(1.02, 1.01, 0.98);
        vec3 splitTone = mix(coolSh, warmHi, smoothstep(0.20, 0.65, l2));
        g *= mix(vec3(1.0), splitTone, 0.42 * sf);
    } else {
        /* Dungeons / Cave of Flames / Interiors: deep dramatic indigo/wine shadows
         * contrasting with vivid warm torches, lantern, portals & molten lava HDR! */
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        vec3 sCurve = g * g * (3.0 - 2.0 * g);
        g = mix(g, sCurve, 0.20 * sf);
        g *= mix(0.86, 1.0, smoothstep(0.0, 0.24, l));
        g = mix(vec3(l), g, 1.0 + 0.09 * sf);
        vec3 shTint = (biome == 2) ? vec3(0.92, 0.94, 1.00)
                    : (biome == 3) ? vec3(0.76, 0.88, 1.06)
                                   : vec3(0.96, 0.80, 0.86);
        vec3 hiTint = (biome == 2) ? vec3(1.04, 1.00, 0.92)
                    : (biome == 3) ? vec3(1.02, 1.00, 0.94)
                                   : vec3(1.08, 0.98, 0.88);
        vec3 split = mix(shTint, hiTint, smoothstep(0.20, 0.68, l));
        g *= mix(vec3(1.0), split, 0.62 * sf);
    }
    return clamp(g, 0.0, 1.0);
}

vec3 sanitizeRgb(vec3 c) {
    bvec3 bad = bvec3(isnan(c.x) || isinf(c.x), isnan(c.y) || isinf(c.y), isnan(c.z) || isinf(c.z));
    return clamp(mix(c, vec3(0.0), bad), vec3(0.0), vec3(16.0));
}

void main() {
    float dofStr   = params.postParams.x;
    float bloomInt = params.postParams.y;
    float gradeStr = params.postParams.z;
    float vigStr   = params.postParams.w;
    float effW     = clamp(params.splitAndState.z, 0.0, 1.0);
    int biome      = int(params.splitAndState.w + 0.5);

    /* Map swapchain UV into the centered GBA rect for Original & Pure 2D HUD */
    vec2 rectOrig = params.hudRect.xy;
    vec2 rectSize = max(params.hudRect.zw, vec2(1e-4));
    vec2 gbaUv = (vTexCoord - rectOrig) / rectSize;
    bool inGbaRect = (gbaUv.x >= 0.0 && gbaUv.x <= 1.0 && gbaUv.y >= 0.0 && gbaUv.y <= 1.0);

    vec2 gbaViewPx = rectSize * params.logicalAndSwap.zw;
    vec2 sharpGbaUv = sharpPixelUv(clamp(gbaUv, 0.0, 1.0), params.logicalAndSwap.xy, gbaViewPx);

    vec3 origRgb = inGbaRect ? texture(uOriginalTex, sharpGbaUv).rgb : vec3(0.0);
    vec4 hudRgba = inGbaRect ? texture(uHudColor, sharpGbaUv) : vec4(0.0);
    if (inGbaRect && hudRgba.a > 0.02) {
        vec2 texel = 1.0 / max(params.logicalAndSwap.xy, vec2(1.0));
        vec4 hN = texture(uHudColor, clamp(sharpGbaUv + vec2(0.0, -texel.y), vec2(0.0), vec2(1.0)));
        vec4 hS = texture(uHudColor, clamp(sharpGbaUv + vec2(0.0,  texel.y), vec2(0.0), vec2(1.0)));
        vec4 hE = texture(uHudColor, clamp(sharpGbaUv + vec2( texel.x, 0.0), vec2(0.0), vec2(1.0)));
        vec4 hW = texture(uHudColor, clamp(sharpGbaUv + vec2(-texel.x, 0.0), vec2(0.0), vec2(1.0)));
        float nW = hN.a + hS.a + hE.a + hW.a;
        if (nW > 2.5) {
            vec3 avgN = (hN.rgb * hN.a + hS.rgb * hS.a + hE.rgb * hE.a + hW.rgb * hW.a) / nW;
            vec3 detail = clamp(hudRgba.rgb - avgN, vec3(-0.065), vec3(0.065));
            hudRgba.rgb = clamp(hudRgba.rgb + detail * 0.24, 0.0, 1.0);
            float lum = dot(hudRgba.rgb, vec3(0.299, 0.587, 0.114));
            hudRgba.rgb = clamp(mix(vec3(lum), hudRgba.rgb, 1.05), 0.0, 1.0);
        }
    }

    /* Clean interior / full fade bypass: avoid blending skipped HDR passes (Mali NaN guard). */
    vec3 outRgb = origRgb;
    if (effW > 0.001) {
        vec4 sceneRgba = texture(uDioramaScene, vTexCoord);
        vec4 dofRgba   = texture(uDofTex, vTexCoord);
        vec3 bloomRgb  = sanitizeRgb(texture(uBloomTex, vTexCoord).rgb);

        /* 1. Blend sharp 2.5D Diorama with 2-pass Tilt-Shift Bokeh DoF (STRICT 0.0 bypass in focal band!) */
        float coc = (isnan(sceneRgba.a) || isinf(sceneRgba.a)) ? 0.0 : clamp(sceneRgba.a, 0.0, 1.0);
        vec3 dioramaRgb = sanitizeRgb(sceneRgba.rgb);
        if (coc > 0.002 && dofStr > 0.001) {
            float dofMix = clamp(smoothstep(0.002, 0.78, coc) * dofStr, 0.0, 1.0);
            dioramaRgb = mix(dioramaRgb, sanitizeRgb(dofRgba.rgb), dofMix);
        }

        /* 2. Add Selective Sun Bloom + Emissive Glow */
        dioramaRgb += bloomRgb * bloomInt;
        dioramaRgb = softHighlightRolloff(dioramaRgb);
        dioramaRgb = applyDioramaGrade(dioramaRgb, gradeStr, biome);

        /* 3. Subtle vignette (minimal in sunny overworld, atmospheric in dungeons) */
        if (vigStr > 0.001) {
            vec2 centered = vTexCoord - 0.5;
            float vig = 1.0 - smoothstep(0.20, 0.72, dot(centered, centered)) * vigStr;
            dioramaRgb *= vig;
        }

        outRgb = mix(origRgb, dioramaRgb, effW);
    }

    /* 6. Split-Screen 50/50 comparison: Left = Original 2D, Right = 2.5D Diorama */
    if (params.splitAndState.x > 0.5) {
        float splitX = params.splitAndState.y;
        float pxW = 1.5 / max(params.logicalAndSwap.z, 1.0);
        if (abs(vTexCoord.x - splitX) < pxW) {
            outRgb = vec3(1.0, 0.92, 0.55);
        } else if (vTexCoord.x < splitX) {
            outRgb = origRgb;
        }
    }

    /* 7. Composite 100% pure, crisp, unblurred 2D HUD on top of everything! */
    if (inGbaRect && hudRgba.a > 0.001) {
        outRgb = mix(outRgb, hudRgba.rgb, hudRgba.a);
    }

    oColor = vec4(clamp(outRgb, 0.0, 1.0), 1.0);
}
