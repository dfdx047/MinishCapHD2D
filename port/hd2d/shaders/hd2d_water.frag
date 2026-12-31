// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_water.frag — Pass 4: Surface Albedo Renewal + Living Water, Ice, Swamp
 * and Lava Shader (RGBA16F at logical W x 160).
 *
 * Calibrated to Sea of Stars (02_sos_water_reflections_foam.png),
 * DQ III HD-2D (06_dq3_overworld_river_specular.png), and the 2D Pixel Art
 * Water shader (world-space quantized ripples, cellular caustics, crisp
 * animated shoreline foam, specular glints, inverted OBJ sprite reflections).
 *
 * Runs BEFORE Dual-Kawase Bloom so incandescent Lava veins and bright sunlit
 * Water/Ice specular glints naturally feed selective Bloom!
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uSurfaceAux;
layout(set = 2, binding = 3) uniform sampler2D uMaterialTex;
layout(set = 2, binding = 4) uniform sampler2D uLightMap;
layout(set = 2, binding = 5) uniform sampler2D uPackAlbedo;

layout(set = 3, binding = 0, std140) uniform WaterParams {
    vec4 screenAndOccSize;     /* xy = logicalSize, zw = occSize (52,24) */
    vec4 worldScrollAndOccOff; /* xy = worldScrollPx, zw = occOffsetPx */
    vec4 waterAndTime;         /* x = waterEnabled (0/1), y = waterIntensity, z = reflectionStr, w = timeSec */
    vec4 packAndBiome;         /* x = packAlbedoW, y = packTileScale, z = biome, w = surfaceEnabled */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oStyled; /* RGB = styled albedo (+HDR emission for lava/glints), A = liquidMask */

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

/* Lightweight Voronoi-lite cellular caustics (mobile-friendly 2x2 neighborhood). */
float causticPattern(vec2 wp, float t) {
    /* Squash horizontally like top-down pixel water reference. */
    vec2 p = vec2(wp.x * 0.11, wp.y * 0.15);
    vec2 p1 = p + vec2(t * 0.35, t * 0.20);
    vec2 p2 = p * 1.35 + vec2(-t * 0.28, t * 0.32);
    float n1 = vNoise(p1);
    float n2 = vNoise(p2);
    float ridge = clamp(1.0 - abs(n1 - n2) * 2.1, 0.0, 1.0);
    return ridge * ridge * ridge;
}

vec4 sampleMatCell(vec2 screenPx) {
    vec2 cell = (screenPx + params.worldScrollAndOccOff.zw) * (1.0 / 8.0);
    vec2 occUv = cell / params.screenAndOccSize.zw;
    if (occUv.x < 0.0 || occUv.x > 1.0 || occUv.y < 0.0 || occUv.y > 1.0) {
        return vec4(0.0);
    }
    return texture(uMaterialTex, occUv);
}

/* Sample inverted OBJ sprite reflection (Sea of Stars style) above the liquid pixel. */
vec4 sampleObjReflection(vec2 screenPx, vec2 logicalSize, float waveOffX, float maxDistPx) {
    for (int step = 1; step <= 6; ++step) {
        float dy = float(step) * (maxDistPx / 6.0);
        vec2 probePx = vec2(screenPx.x + waveOffX, screenPx.y - dy);
        vec2 uv = probePx / logicalSize;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            break;
        }
        vec4 m = texture(uWorldMeta, uv);
        if (m.b > 0.5) {
            /* Mirror vertically around the reflection boundary by sampling slightly higher. */
            vec2 reflUv = clamp((vec2(screenPx.x + waveOffX * 1.15, screenPx.y - dy * 1.25)) / logicalSize,
                                vec2(0.0), vec2(1.0));
            vec3 c = texture(uWorldColor, reflUv).rgb;
            float fade = 1.0 - (dy / (maxDistPx + 2.0));
            return vec4(c, fade);
        }
    }
    return vec4(0.0);
}

void main() {
    vec2 logicalSize = params.screenAndOccSize.xy;
    vec2 screenPx = vTexCoord * logicalSize;
    vec2 worldPx = screenPx + params.worldScrollAndOccOff.xy;

    vec3 baseCol = texture(uWorldColor, vTexCoord).rgb;
    vec4 meta = texture(uWorldMeta, vTexCoord);
    vec4 surfAux = texture(uSurfaceAux, vTexCoord);
    vec4 matCell = sampleMatCell(screenPx);

    int matId = int(floor(surfAux.a * 10.0 + 0.5));
    bool isEntity = (meta.b > 0.5);
    float t = params.waterAndTime.w;

    /* 1. Apply bounded World-Space Micro-Albedo & Optional HD Pack Albedo on BG. */
    vec3 col = baseCol;
    if (params.packAndBiome.w > 0.5 && !isEntity) {
        float microDelta = (surfAux.g - 0.5) * 2.0; /* bounded ~[-0.085, +0.085] */
        col *= (1.0 + microDelta);

        if (params.packAndBiome.x > 0.001) {
            vec2 packUv = fract(worldPx / max(params.packAndBiome.y, 8.0));
            vec4 pAlb = texture(uPackAlbedo, packUv);
            if (pAlb.a > 0.01) {
                col = mix(col, pAlb.rgb, params.packAndBiome.x * pAlb.a);
            }
        }
    }

    /* Non-liquid or OBJ sprite pixels pass through with zero distortion. */
    bool isLiquid = (!isEntity) && (matId == 4 || matId == 5 || matId == 6 || matId == 7);
    if (!isLiquid || params.waterAndTime.x < 0.5 || params.waterAndTime.y <= 0.001) {
        oStyled = vec4(clamp(col, 0.0, 2.0), isLiquid ? float(matId) * 0.1 : 0.0);
        return;
    }

    float wInt = params.waterAndTime.y;
    float reflStr = params.waterAndTime.z;
    vec3 lightRgb = texture(uLightMap, vTexCoord).rgb;
    float lightLuma = dot(lightRgb, vec3(0.299, 0.587, 0.114));

    /* Quantize world coordinate to pixel-faithful 0.5px steps so waves never look blurry! */
    vec2 qWorld = floor(worldPx * 2.0) * 0.5;

    if (matId == 4) {
        /* === LIVING PIXEL-ART WATER (Sea of Stars + DQ III HD-2D) === */
        float waveA = sin(qWorld.y * 0.34 + t * 2.6 + qWorld.x * 0.08);
        float waveB = cos(qWorld.x * 0.22 - t * 1.9 + qWorld.y * 0.10);
        vec2 wavePx = vec2(waveA * 0.85, waveB * 0.45) * wInt;

        /* Distort only if the shifted sample is also water (prevents shoreline bleed). */
        vec2 samplePx = screenPx + wavePx;
        vec4 shiftedCell = sampleMatCell(samplePx);
        int shiftedMat = int(floor(shiftedCell.r * 255.0 / 25.0 + 0.5));
        vec3 waterBase = (shiftedMat == 4) ? texture(uWorldColor, clamp(samplePx / logicalSize, 0.0, 1.0)).rgb : col;

        /* Animated cellular caustics (world-space anchored, delicate & organic). */
        float caust = causticPattern(qWorld, t);
        vec3 causticTint = vec3(0.42, 0.86, 0.96);
        waterBase += causticTint * (caust * 0.11 * wInt * clamp(lightLuma, 0.35, 1.35));

        /* Automatic organic shoreline foam along land/wall banks:
         * Sample smoothly across 4 cardinal + 4 diagonal offsets (1.5..2.8px)
         * and modulate with wavy world-space noise so foam hugs banks organically
         * like Sea of Stars without ever drawing blocky 8x8 tile outlines! */
        float shoreProx = 0.0;
        const vec2 bankDirs[4] = vec2[4](vec2(0.0, -1.6), vec2(0.0, 1.6), vec2(-1.6, 0.0), vec2(1.6, 0.0));
        for (int b = 0; b < 4; ++b) {
            vec4 nc = sampleMatCell(screenPx + bankDirs[b]);
            int nMat = int(floor(nc.r * 255.0 / 25.0 + 0.5));
            if (nMat != 4 || nc.b > 0.5) {
                shoreProx += 0.35;
            }
        }
        shoreProx = clamp(shoreProx, 0.0, 1.0);
        float shoreNoise = vNoise(qWorld * 0.32 + vec2(t * 0.6, -t * 0.4));
        float shoreWave = sin(qWorld.x * 0.30 + qWorld.y * 0.22 + t * 2.6 + shoreNoise * 2.5) * 0.5 + 0.5;
        float foamBand = shoreProx * smoothstep(0.42, 0.84, shoreWave * 0.72 + shoreNoise * 0.45);
        waterBase = mix(waterBase, vec3(0.84, 0.95, 1.00), foamBand * 0.44 * min(wInt, 1.2));

        /* Inverted OBJ sprite reflection distorted by gentle ripples. */
        if (reflStr > 0.01) {
            vec4 refl = sampleObjReflection(screenPx, logicalSize, waveA * 1.4, 15.0);
            if (refl.a > 0.01) {
                vec3 tintedRefl = mix(refl.rgb, waterBase * 1.15, 0.38);
                waterBase = mix(waterBase, tintedRefl, refl.a * 0.34 * reflStr);
            }
        }

        /* Sparse, horizontal wave-crest specular glints (DQ III HD-2D river feel,
         * stretched horizontally along ripples so they never look like dot noise). */
        vec2 glintCoord = vec2(qWorld.x * 0.16, qWorld.y * 0.58) + vec2(t * 0.38, sin(qWorld.x * 0.07 + t * 0.9) * 0.35);
        float sp1 = vNoise(glintCoord);
        float sp2 = vNoise(glintCoord * 1.7 + vec2(-t * 0.52, t * 0.24));
        float glint = smoothstep(0.76, 0.92, sp1 * sp2) * clamp(lightLuma * 0.95, 0.15, 1.4);
        waterBase += vec3(0.92, 0.98, 1.04) * (glint * 0.42 * wInt);

        oStyled = vec4(waterBase, 0.4 + foamBand * 0.15);
        return;
    }

    if (matId == 5) {
        /* === REFLECTIVE ICE (Temple of Droplets) === */
        vec3 iceCol = col;
        /* Sharp diagonal crystalline sheen anchored in world-space. */
        float diag = sin((qWorld.x + qWorld.y * 0.7) * 0.18 + t * 0.8) * 0.5 + 0.5;
        float crystal = smoothstep(0.76, 0.96, diag * vNoise(qWorld * 0.35));
        iceCol += vec3(0.65, 0.90, 1.05) * (crystal * 0.24 * wInt * clamp(lightLuma, 0.4, 1.4));

        /* Clean crisp inverted OBJ reflection on polished ice. */
        if (reflStr > 0.01) {
            vec4 refl = sampleObjReflection(screenPx, logicalSize, 0.0, 16.0);
            if (refl.a > 0.01) {
                vec3 coldRefl = mix(refl.rgb, vec3(0.76, 0.92, 1.0), 0.32);
                iceCol = mix(iceCol, coldRefl, refl.a * 0.38 * reflStr);
            }
        }
        oStyled = vec4(iceCol, 0.55);
        return;
    }

    if (matId == 6) {
        /* === VISCOUS SWAMP (Castor Wilds) === */
        float slowWave = sin(qWorld.y * 0.20 + t * 1.15 + qWorld.x * 0.09);
        vec2 samplePx = screenPx + vec2(slowWave * 0.55, 0.0) * wInt;
        vec4 shiftedCell = sampleMatCell(samplePx);
        int shiftedMat = int(floor(shiftedCell.r * 255.0 / 25.0 + 0.5));
        vec3 swampCol = (shiftedMat == 6) ? texture(uWorldColor, clamp(samplePx / logicalSize, 0.0, 1.0)).rgb : col;

        /* Viscous bubbling moss streaks + low greenish surface mist tint. */
        float mire = vNoise(qWorld * 0.18 + vec2(t * 0.18, -t * 0.12));
        float mist = smoothstep(0.45, 0.88, mire) * 0.18 * wInt;
        swampCol = mix(swampCol, vec3(0.32, 0.64, 0.36), mist);
        oStyled = vec4(swampCol, 0.65);
        return;
    }

    /* === INCANDESCENT LAVA (Cave of Flames — matId == 7) === */
    vec2 flowUv = qWorld * 0.14 + vec2(t * 0.42, sin(qWorld.x * 0.08 + t * 0.7) * 0.35);
    float magma1 = vNoise(flowUv);
    float magma2 = vNoise(qWorld * 0.26 - vec2(t * 0.28, t * 0.22));
    float veins = smoothstep(0.42, 0.82, magma1 * 0.6 + magma2 * 0.4);
    float pulse = 0.90 + 0.14 * sin(t * 2.8 + qWorld.x * 0.05);

    /* Blend dark volcanic crust with blazing HDR orange-yellow magma veins
     * (>1.0 so Pass 5 Dual-Kawase Bloom produces authentic volcanic glow!). */
    vec3 crustCol = col * 0.82;
    vec3 hotCore = mix(vec3(1.15, 0.38, 0.08), vec3(1.55, 0.86, 0.22), smoothstep(0.55, 0.95, veins));
    vec3 lavaCol = mix(crustCol, max(col * 1.15, hotCore), veins * 0.68 * min(wInt, 1.3)) * pulse;

    oStyled = vec4(lavaCol, 0.85);
}
