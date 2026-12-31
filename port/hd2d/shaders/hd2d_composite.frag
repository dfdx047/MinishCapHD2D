// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_composite.frag — Pass 6: Final Presentation Composite (swap_w x swap_h).
 *
 * Combines:
 *   - Sharp-bilinear anti-shimmering pixel-art sampling for WorldStyled & HudColor
 *   - WorldStyled * LightMap + Selective Bloom
 *   - Optional pre-HUD Tilt-Shift DoF (ultra-subtle / off by default)
 *   - World-space Diagonal God Rays (DQ III HD-2D) & Layered Low Fog (Eastward)
 *   - Highlight-preserving soft rolloff + 5-biome Style Bible Color Grading + Vignette
 *   - 100% pure, unlit, unbloomed, unblurred HudColor composited on top
 *   - Split-Screen 50/50 comparison mode + all 10 Debug Views
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldStyled;
layout(set = 2, binding = 1) uniform sampler2D uHudColor;
layout(set = 2, binding = 2) uniform sampler2D uLightMap;
layout(set = 2, binding = 3) uniform sampler2D uBloomTex;
layout(set = 2, binding = 4) uniform sampler2D uNormalRough;
layout(set = 2, binding = 5) uniform sampler2D uOccluderTex;
layout(set = 2, binding = 6) uniform sampler2D uOriginalTex;
layout(set = 2, binding = 7) uniform sampler2D uSurfaceAux;
layout(set = 2, binding = 8) uniform sampler2D uMaterialTex;

layout(set = 3, binding = 0, std140) uniform CompositeParams {
    vec4 logicalAndViewport; /* xy = logicalSize (384,160), zw = frameViewportSize */
    vec4 occInfo;            /* xy = occOffsetPx, zw = occSize (52,24) */
    vec4 worldScrollAndTime; /* xy = worldScrollPx, z = timeSec, w = tiltShiftStrength (0=off) */
    vec4 gradingAndBloom;    /* x = bloomIntensity, y = colorGrading, z = vignetteStrength, w = effectWeight */
    vec4 atmoParams;         /* x = godRaysOpacity, y = fogOpacity, z = atmoEnabled (0/1), w = biome (0..4) */
    vec4 fogColorAndDark;    /* rgb = fogColor, w = darkness */
    vec4 splitAndDebug;      /* x = splitEnabled (0/1), y = splitPos, z = debugView (0..9), w = preset (0..2) */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

float hash21(vec2 p) {
    ivec2 ip = ivec2(p);
    uvec2 q = uvec2(ip) * uvec2(1597334677u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334677u;
    n ^= (n >> 16u);
    return float(n & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float vNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = clamp(p - i, 0.0, 1.0);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), u.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x), u.y);
}

/* True texel-center sharp-bilinear AA (fixes half-texel bilinear blur on menus,
 * title screen, inventory icons, and text — razor sharp at any phone/handheld res!). */
vec2 sharpPixelUv(vec2 uv, vec2 texSize) {
    vec2 p = uv * texSize;
    vec2 fw = max(texSize / max(params.logicalAndViewport.zw, vec2(1.0)), vec2(1e-4));
    vec2 q = p - 0.5;
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 t = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);
    return (i + t + 0.5) / texSize;
}

/* Crisp HD Menu & UI Remaster pass: removes bilinear haze on title/file-select/
 * inventory/map screens and restores jewel-like contrast & crisp glyph edges. */
vec3 remasterMenuCrisp(vec2 uv, vec2 texSize) {
    vec2 sharpUv = sharpPixelUv(uv, texSize);
    vec3 c = texture(uOriginalTex, sharpUv).rgb;
    vec2 tx = 1.0 / max(texSize, vec2(1.0));
    vec3 n = texture(uOriginalTex, sharpPixelUv(clamp(uv + vec2(0.0, -tx.y), 0.0, 1.0), texSize)).rgb;
    vec3 s = texture(uOriginalTex, sharpPixelUv(clamp(uv + vec2(0.0,  tx.y), 0.0, 1.0), texSize)).rgb;
    vec3 e = texture(uOriginalTex, sharpPixelUv(clamp(uv + vec2( tx.x, 0.0), 0.0, 1.0), texSize)).rgb;
    vec3 w = texture(uOriginalTex, sharpPixelUv(clamp(uv + vec2(-tx.x, 0.0), 0.0, 1.0), texSize)).rgb;
    /* Clamped contrast-adaptive micro-clarity (enhances pixel detail with zero ringing). */
    vec3 avg = 0.25 * (n + s + e + w);
    vec3 detail = clamp(c - avg, vec3(-0.08), vec3(0.08));
    vec3 crisp = clamp(c + detail * 0.28, 0.0, 1.0);
    /* Subtle filmic vibrance for Capcom parchment, gold trims & emerald UI accents. */
    float l = dot(crisp, vec3(0.299, 0.587, 0.114));
    crisp = mix(vec3(l), crisp, 1.06);
    vec3 sCurve = crisp * crisp * (3.0 - 2.0 * crisp);
    return clamp(mix(crisp, sCurve, 0.08), 0.0, 1.0);
}

vec3 softHighlightRolloff(vec3 c) {
    /* Luminance-preserving soft shoulder so overlapping warm torches keep rich
     * amber hue instead of clipping to flat yellow, while SDR colors (<0.80) stay untouched. */
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= 0.80) {
        return clamp(c, 0.0, 1.0);
    }
    float hi = peak - 0.80;
    float newPeak = 0.80 + (hi / (1.0 + hi * 1.45)) * 0.22;
    return clamp(c * (newPeak / peak), 0.0, 1.0);
}

/* 5-Biome Style Bible Color Grading (preserving original Capcom vibrancy). */
vec3 applyBiomeGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 graded = c;
    /* Subtle S-curve contrast without crushing dark dungeon details. */
    vec3 sCurve = graded * graded * (3.0 - 2.0 * graded);
    graded = mix(graded, sCurve, 0.13 * strength);

    /* Slight vibrancy lift so foliage/water/tunics stay jewel-like. */
    float l = dot(graded, vec3(0.299, 0.587, 0.114));
    graded = mix(vec3(l), graded, 1.0 + 0.08 * strength);

    vec3 tint = vec3(1.02, 1.01, 0.97); /* 0: Overworld / Hyrule */
    if (biome == 1) {
        tint = vec3(0.98, 1.03, 0.96);  /* 1: Minish Woods / Forest */
    } else if (biome == 2) {
        tint = vec3(1.03, 1.00, 0.95);  /* 2: Interiors / Castle */
    } else if (biome == 3) {
        tint = vec3(0.96, 1.00, 1.05);  /* 3: Dungeons */
    } else if (biome == 4) {
        tint = vec3(1.06, 0.97, 0.92);  /* 4: Cave of Flames / Lava */
    }
    graded *= mix(vec3(1.0), tint, 0.58 * strength);
    return clamp(graded, 0.0, 1.0);
}

/* Semantic color palette for Debug View 3 (World Meta / Materials). */
vec3 materialDebugColor(int matId) {
    if (matId == 0) return vec3(0.72, 0.58, 0.40); /* Dirt / Path */
    if (matId == 1) return vec3(0.55, 0.58, 0.64); /* Stone / DungeonBrick */
    if (matId == 2) return vec3(0.26, 0.78, 0.34); /* Grass / Foliage */
    if (matId == 3) return vec3(0.68, 0.42, 0.22); /* Wood / Roof */
    if (matId == 4) return vec3(0.14, 0.68, 0.96); /* Water */
    if (matId == 5) return vec3(0.66, 0.92, 1.00); /* Ice */
    if (matId == 6) return vec3(0.42, 0.58, 0.24); /* Swamp */
    if (matId == 7) return vec3(1.00, 0.34, 0.08); /* Lava */
    if (matId == 8) return vec3(1.00, 0.86, 0.24); /* Metal / Emissive */
    return vec3(0.92, 0.28, 0.86);                 /* Character OBJ / Portal */
}

/* Sample world + light with optional ultra-subtle pre-HUD Tilt-Shift DoF at
 * extreme top/bottom bands (0 = crisp sharp-bilinear only). */
vec3 sampleLitWorld(vec2 uv, vec2 logicalSize, float tiltStr) {
    vec2 sharpUv = sharpPixelUv(uv, logicalSize);
    vec3 c0 = texture(uWorldStyled, sharpUv).rgb * texture(uLightMap, uv).rgb;
    if (tiltStr <= 0.005) {
        return c0;
    }
    /* Extreme top & bottom 17% edges only — center 66% stays 100% razor sharp! */
    float edgeBand = smoothstep(0.32, 0.50, abs(uv.y - 0.5));
    float blurAmt = edgeBand * tiltStr;
    if (blurAmt <= 0.002) {
        return c0;
    }
    vec2 r = (vec2(1.0, 1.0) / logicalSize) * (blurAmt * 1.65);
    vec3 acc = c0 * 0.40;
    acc += (texture(uWorldStyled, clamp(uv + vec2( r.x,  0.0), 0.0, 1.0)).rgb *
            texture(uLightMap,    clamp(uv + vec2( r.x,  0.0), 0.0, 1.0)).rgb) * 0.15;
    acc += (texture(uWorldStyled, clamp(uv + vec2(-r.x,  0.0), 0.0, 1.0)).rgb *
            texture(uLightMap,    clamp(uv + vec2(-r.x,  0.0), 0.0, 1.0)).rgb) * 0.15;
    acc += (texture(uWorldStyled, clamp(uv + vec2( 0.0,  r.y), 0.0, 1.0)).rgb *
            texture(uLightMap,    clamp(uv + vec2( 0.0,  r.y), 0.0, 1.0)).rgb) * 0.15;
    acc += (texture(uWorldStyled, clamp(uv + vec2( 0.0, -r.y), 0.0, 1.0)).rgb *
            texture(uLightMap,    clamp(uv + vec2( 0.0, -r.y), 0.0, 1.0)).rgb) * 0.15;
    return acc;
}

void main() {
    vec2 logicalSize = params.logicalAndViewport.xy;
    vec2 sharpUv = sharpPixelUv(vTexCoord, logicalSize);

    vec3 origRgb    = texture(uOriginalTex, sharpUv).rgb;
    vec4 styledRgba = texture(uWorldStyled, sharpUv);
    vec4 hudRgba    = texture(uHudColor, sharpUv);
    vec3 lightRgb   = texture(uLightMap, vTexCoord).rgb;
    vec3 bloomRgb   = texture(uBloomTex, vTexCoord).rgb;
    vec4 surfAux    = texture(uSurfaceAux, sharpUv);

    int debugView = int(params.splitAndDebug.z + 0.5);
    int biome     = int(params.atmoParams.w + 0.5);
    float effW    = clamp(params.gradingAndBloom.w, 0.0, 1.0);

    /* === 10 Live Debug Views (F8 -> HD-2D Remaster) === */
    if (debugView == 1) {
        oColor = vec4(origRgb, 1.0);
        return;
    } else if (debugView == 2) {
        vec3 bg = styledRgba.rgb * 0.18;
        vec3 hudVis = mix(bg, mix(hudRgba.rgb, vec3(0.15, 1.0, 0.85), 0.25), hudRgba.a);
        oColor = vec4(hudVis, 1.0);
        return;
    } else if (debugView == 3) {
        int matId = int(floor(surfAux.a * 10.0 + 0.5));
        vec3 mc = materialDebugColor(matId);
        oColor = vec4(mix(styledRgba.rgb * 0.35, mc, 0.72), 1.0);
        return;
    } else if (debugView == 4) {
        oColor = vec4(texture(uNormalRough, sharpUv).rgb, 1.0);
        return;
    } else if (debugView == 5) {
        vec2 screenPx = vTexCoord * logicalSize;
        vec2 occUv = ((screenPx + params.occInfo.xy) * (1.0 / 8.0)) / params.occInfo.zw;
        float occ = (occUv.x >= 0.0 && occUv.x <= 1.0 && occUv.y >= 0.0 && occUv.y <= 1.0)
                        ? texture(uOccluderTex, occUv).r
                        : 0.0;
        vec3 vis = mix(styledRgba.rgb * 0.42, vec3(1.0, 0.22, 0.18), occ * 0.80);
        oColor = vec4(vis, 1.0);
        return;
    } else if (debugView == 6) {
        /* Contact AO visualization */
        oColor = vec4(vec3(surfAux.r), 1.0);
        return;
    } else if (debugView == 7) {
        vec3 lm = lightRgb / (1.0 + lightRgb);
        oColor = vec4(lm, 1.0);
        return;
    } else if (debugView == 8) {
        /* Water / Ice / Swamp / Lava & Shoreline Foam Mask */
        vec2 screenPx = vTexCoord * logicalSize;
        vec2 matUv = ((screenPx + params.occInfo.xy) * (1.0 / 8.0)) / params.occInfo.zw;
        vec4 mc = (matUv.x >= 0.0 && matUv.x <= 1.0 && matUv.y >= 0.0 && matUv.y <= 1.0)
                      ? texture(uMaterialTex, matUv)
                      : vec4(0.0);
        int matId = int(floor(surfAux.a * 10.0 + 0.5));
        vec3 vis = styledRgba.rgb * 0.22;
        if (matId == 4) vis = mix(vec3(0.05, 0.65, 1.0), vec3(1.0), step(0.85, mc.g) * 0.65);
        else if (matId == 5) vis = vec3(0.70, 0.95, 1.0);
        else if (matId == 6) vis = vec3(0.35, 0.78, 0.25);
        else if (matId == 7) vis = vec3(1.0, 0.30, 0.05);
        oColor = vec4(vis, 1.0);
        return;
    } else if (debugView == 9) {
        vec3 bm = bloomRgb * params.gradingAndBloom.x;
        oColor = vec4(bm / (1.0 + bm), 1.0);
        return;
    }

    /* === Final HD-2D Composition === */
    /* Fast menu/title bypass: skip litWorld/atmosphere when effW == 0 (60 FPS on Adreno 610!) */
    vec3 outRgb;
    if (effW <= 0.001) {
        outRgb = remasterMenuCrisp(vTexCoord, logicalSize);
    } else {
        vec3 litWorld = sampleLitWorld(vTexCoord, logicalSize, params.worldScrollAndTime.w);
        litWorld += bloomRgb * params.gradingAndBloom.x;

        /* 2D Volumetric Atmosphere anchored in World-Space (God Rays + Low Fog) */
        if (params.atmoParams.z > 0.5) {
            vec2 worldPx = vTexCoord * logicalSize + params.worldScrollAndTime.xy;
            float t = params.worldScrollAndTime.z;

            /* Organic World-Space Dappled Sunlight Clearings (Pokémon-style, ZERO straight lines!)
             * Active strictly in outdoor Overworld (0) and Forest (1); 0.0 in Interiors/Dungeons/Caves. */
            float rayOp = params.atmoParams.x;
            if (rayOp > 0.005 && biome <= 1) {
                vec2 rotPx = vec2(worldPx.x * 0.80 - worldPx.y * 0.60,
                                  worldPx.x * 0.60 + worldPx.y * 0.80);
                float dappled;
                if (biome == 1) {
                    float n1 = vNoise(worldPx * 0.025 + vec2(t * 0.06, t * 0.04));
                    float n2 = vNoise(rotPx   * 0.047 + vec2(-t * 0.05, t * 0.07) + vec2(5.7, -3.4));
                    dappled = smoothstep(0.45, 0.84, n1 * 0.58 + n2 * 0.42);
                } else {
                    float n1 = vNoise(worldPx * 0.011 + vec2(t * 0.045, t * 0.025));
                    float n2 = vNoise(rotPx   * 0.021 + vec2(-t * 0.030, t * 0.040) + vec2(-4.2, 6.9));
                    dappled = smoothstep(0.42, 0.82, n1 * 0.62 + n2 * 0.38);
                }
                float maxCh = max(litWorld.r, max(litWorld.g, litWorld.b));
                float hiGuard = smoothstep(0.95, 0.45, maxCh);
                vec3 poolColor = (biome == 1) ? vec3(1.00, 0.96, 0.74) : vec3(1.00, 0.96, 0.80);
                litWorld *= (1.0 - (1.0 - dappled) * clamp(rayOp * 0.22, 0.0, 0.12));
                litWorld += poolColor * (dappled * rayOp * 0.42 * (0.30 + 0.70 * hiGuard));
            }

            float fogOp = params.atmoParams.y;
            if (fogOp > 0.005) {
                vec2 fUv1 = worldPx * 0.014 + vec2(t * 0.09, -t * 0.03);
                vec2 fUv2 = worldPx * 0.026 + vec2(-t * 0.06, t * 0.04);
                float mist = vNoise(fUv1) * 0.62 + vNoise(fUv2) * 0.38;
                mist = smoothstep(0.32, 0.88, mist);
                float edgeStrat = mix(0.55, 1.15, smoothstep(0.15, 0.95, vTexCoord.y));
                float sceneLuma = dot(litWorld, vec3(0.299, 0.587, 0.114));
                float blackGuard = smoothstep(0.03, 0.18, sceneLuma);
                float fAlpha = clamp(mist * edgeStrat * fogOp * 0.45 * blackGuard, 0.0, 0.28);
                litWorld = mix(litWorld, max(litWorld, params.fogColorAndDark.rgb * (0.55 + 0.45 * sceneLuma)), fAlpha);
            }
        }

        litWorld = softHighlightRolloff(litWorld);
        litWorld = applyBiomeGrade(litWorld, params.gradingAndBloom.y, biome);

        float vigStr = params.gradingAndBloom.z;
        if (vigStr > 0.001) {
            vec2 centered = vTexCoord - 0.5;
            float d2 = dot(centered, centered);
            float vig = 1.0 - smoothstep(0.18, 0.68, d2) * vigStr;
            litWorld *= vig;
        }

        vec3 hd2dFinal = mix(litWorld, hudRgba.rgb, hudRgba.a);
        vec3 menuCrisp = (effW < 0.98) ? remasterMenuCrisp(vTexCoord, logicalSize) : origRgb;
        outRgb = mix(menuCrisp, hd2dFinal, effW);
    }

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

    bvec3 bad = bvec3(isnan(outRgb.x) || isinf(outRgb.x), isnan(outRgb.y) || isinf(outRgb.y), isnan(outRgb.z) || isinf(outRgb.z));
    oColor = vec4(clamp(mix(outRgb, vec3(0.0), bad), 0.0, 1.0), 1.0);
}
