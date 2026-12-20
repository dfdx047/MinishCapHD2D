#version 450
/*
 * hd2d_composite.frag — Pass 5: Final Presentation Composite (swap_w x swap_h).
 *
 * Combines:
 *   - Sharp-bilinear anti-shimmering pixel-art sampling for WorldColor & HudColor
 *   - WorldColor * LightMap + Selective Bloom
 *   - Highlight-preserving soft rolloff + subtle biome color grading + dungeon vignette
 *   - 100% pure, unlit, unbloomed HudColor composited on top
 *   - Split-Screen 50/50 comparison mode + 8 Debug Views
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uHudColor;
layout(set = 2, binding = 2) uniform sampler2D uLightMap;
layout(set = 2, binding = 3) uniform sampler2D uBloomTex;
layout(set = 2, binding = 4) uniform sampler2D uNormalMap;
layout(set = 2, binding = 5) uniform sampler2D uOccluderTex;
layout(set = 2, binding = 6) uniform sampler2D uOriginalTex;

layout(set = 3, binding = 0, std140) uniform CompositeParams {
    vec4 logicalAndViewport; /* xy = logicalSize (384,160), zw = frameViewportSize */
    vec4 occInfo;            /* xy = occOffsetPx, zw = occSize (52,24) */
    vec4 gradingAndBloom;    /* x = bloomIntensity, y = colorGrading, z = vignetteStrength, w = effectWeight */
    vec4 splitAndDebug;      /* x = splitEnabled (0/1), y = splitPos, z = debugView (0..7), w = biome (0/1/2) */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

/* Sharp bilinear UV (anti-shimmering crisp pixel-art scaling for non-integer
 * window ratios while staying razor sharp at integer scales). */
vec2 sharpPixelUv(vec2 uv, vec2 texSize) {
    vec2 texel = uv * texSize;
    vec2 fl = floor(texel);
    vec2 frac = texel - fl;
    vec2 scale = max(params.logicalAndViewport.zw / texSize, vec2(1.0));
    vec2 sharpness = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return (fl + sharpness) / texSize;
}

/* Soft highlight rolloff: preserves SDR colors (<0.85) untouched and gently
 * compresses HDR bloom/multi-light peaks without washing out Capcom saturation. */
vec3 softHighlightRolloff(vec3 c) {
    vec3 lo = min(c, vec3(0.85));
    vec3 hi = max(c - vec3(0.85), vec3(0.0));
    vec3 rolled = 0.85 + (hi / (1.0 + hi * 1.15)) * 0.24;
    return clamp(mix(lo, rolled, step(vec3(0.85), c)), 0.0, 1.0);
}

vec3 applyBiomeGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 graded = c;
    /* Subtle S-curve contrast without crushing shadows. */
    vec3 sCurve = graded * graded * (3.0 - 2.0 * graded);
    graded = mix(graded, sCurve, 0.14 * strength);

    /* Slight saturation preservation / vibrancy lift. */
    float l = dot(graded, vec3(0.299, 0.587, 0.114));
    graded = mix(vec3(l), graded, 1.0 + 0.08 * strength);

    /* Gentle biome temperature bias (Overworld golden-warm, Dungeon crisp-cool, Cave warm). */
    vec3 tint = vec3(1.02, 1.005, 0.97);
    if (biome == 1) {
        tint = vec3(0.97, 1.00, 1.04);
    } else if (biome == 2) {
        tint = vec3(1.03, 0.99, 0.96);
    }
    graded *= mix(vec3(1.0), tint, 0.55 * strength);
    return clamp(graded, 0.0, 1.0);
}

void main() {
    vec2 logicalSize = params.logicalAndViewport.xy;
    vec2 sharpUv = sharpPixelUv(vTexCoord, logicalSize);

    vec3 origRgb  = texture(uOriginalTex, sharpUv).rgb;
    vec3 worldRgb = texture(uWorldColor, sharpUv).rgb;
    vec4 hudRgba  = texture(uHudColor, sharpUv);
    vec3 lightRgb = texture(uLightMap, vTexCoord).rgb;
    vec3 bloomRgb = texture(uBloomTex, vTexCoord).rgb;

    int debugView = int(params.splitAndDebug.z + 0.5);
    int biome     = int(params.splitAndDebug.w + 0.5);
    float effW    = clamp(params.gradingAndBloom.w, 0.0, 1.0);

    /* Debug views (always inspectable live via F8 -> HD-2D Remaster). */
    if (debugView == 1) {
        oColor = vec4(origRgb, 1.0);
        return;
    } else if (debugView == 2) {
        /* HUD Mask: dimmed world behind, crisp neon-tinted HUD coverage check. */
        vec3 bg = worldRgb * 0.18;
        vec3 hudVis = mix(bg, mix(hudRgba.rgb, vec3(0.15, 1.0, 0.85), 0.25), hudRgba.a);
        oColor = vec4(hudVis, 1.0);
        return;
    } else if (debugView == 3) {
        oColor = vec4(worldRgb, 1.0);
        return;
    } else if (debugView == 4) {
        oColor = vec4(texture(uNormalMap, sharpUv).rgb, 1.0);
        return;
    } else if (debugView == 5) {
        vec2 screenPx = vTexCoord * logicalSize;
        vec2 occUv = ((screenPx + params.occInfo.xy) * (1.0 / 8.0)) / params.occInfo.zw;
        float occ = (occUv.x >= 0.0 && occUv.x <= 1.0 && occUv.y >= 0.0 && occUv.y <= 1.0)
                        ? texture(uOccluderTex, occUv).r
                        : 0.0;
        vec3 vis = mix(worldRgb * 0.45, vec3(1.0, 0.22, 0.18), occ * 0.80);
        oColor = vec4(vis, 1.0);
        return;
    } else if (debugView == 6) {
        vec3 lm = lightRgb / (1.0 + lightRgb);
        oColor = vec4(lm, 1.0);
        return;
    } else if (debugView == 7) {
        vec3 bm = bloomRgb * params.gradingAndBloom.x;
        oColor = vec4(bm / (1.0 + bm), 1.0);
        return;
    }

    /* Final HD-2D Composition. */
    vec3 litWorld = worldRgb * lightRgb + bloomRgb * params.gradingAndBloom.x;
    litWorld = softHighlightRolloff(litWorld);
    litWorld = applyBiomeGrade(litWorld, params.gradingAndBloom.y, biome);

    /* Subtle radial vignette (stronger in dungeons/dark rooms, almost invisible in overworld). */
    float vigStr = params.gradingAndBloom.z;
    if (vigStr > 0.001) {
        vec2 centered = (vTexCoord - 0.5) * vec2(1.0, 1.0);
        float d2 = dot(centered, centered);
        float vig = 1.0 - smoothstep(0.18, 0.68, d2) * vigStr;
        litWorld *= vig;
    }

    /* Composite 100% pure, unlit, unbloomed HUD over the lit world. */
    vec3 hd2dFinal = mix(litWorld, hudRgba.rgb, hudRgba.a);

    /* Smoothly attenuate to clean original during menus/fades (effectWeight -> 0). */
    vec3 outRgb = mix(origRgb, hd2dFinal, effW);

    /* Split-Screen 50/50 comparison mode: left = Original, right = HD-2D. */
    if (params.splitAndDebug.x > 0.5) {
        float splitX = params.splitAndDebug.y;
        float pxWidth = 1.5 / max(params.logicalAndViewport.z, 1.0);
        if (abs(vTexCoord.x - splitX) < pxWidth) {
            outRgb = vec3(1.0, 0.92, 0.55);
        } else if (vTexCoord.x < splitX) {
            outRgb = origRgb;
        }
    }

    oColor = vec4(outRgb, 1.0);
}
