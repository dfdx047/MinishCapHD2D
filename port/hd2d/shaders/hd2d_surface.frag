// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_surface.frag — Pass 2: Surface Renewal, Hybrid World-Space Normal Map,
 * PBR-Lite Material Classification, Contact AO & Optional HD Pack Override.
 *
 * Outputs (2x RGBA8_UNORM at logical W x 160):
 *   location 0 (oNormalRough): RGB = Hybrid Normal [0..1], A = Roughness [0..1]
 *   location 1 (oSurfaceAux):  R = Contact AO [0..1],
 *                              G = Micro-Albedo Modulation (0.5 = neutral),
 *                              B = Specular / Metalness Mask [0..1],
 *                              A = Refined Semantic Material ID (id / 10.0)
 *
 * Zero camera swimming: all micro-relief & grain is strictly anchored to
 * worldPx = screenPx + worldScroll.
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uOccluderTex;
layout(set = 2, binding = 3) uniform sampler2D uMaterialTex;
layout(set = 2, binding = 4) uniform sampler2D uPackAlbedo;
layout(set = 2, binding = 5) uniform sampler2D uPackNormal;
layout(set = 2, binding = 6) uniform sampler2D uPackRoughEm;

layout(set = 3, binding = 0, std140) uniform SurfaceParams {
    vec4 texelAndStrength;     /* xy = 1/worldSize, z = normalStrengthBg, w = normalStrengthObj */
    vec4 screenAndOccSize;     /* xy = logicalSize, zw = occSize (52,24) */
    vec4 worldScrollAndOccOff; /* xy = worldScrollPx, zw = occOffsetPx */
    vec4 surfaceFlags;         /* x = microTexAmp, y = contactAoAmp, z = surfaceEnabled, w = preset */
    vec4 packWeights;          /* x = albedoW, y = normalW, z = roughW, w = tileScale */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oNormalRough;
layout(location = 1) out vec4 oSurfaceAux;

vec3 safeNormalize3(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return (l2 > 1e-8) ? (v * inversesqrt(l2)) : fallback;
}

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

/* Deterministic world-space hash (Vulkan 1.1 / mobile FP16-safe wrap). */
float hash21(vec2 p) {
    ivec2 ip = ivec2(p);
    uvec2 q = uvec2(ip) * uvec2(1597334677u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334677u;
    n ^= (n >> 16u);
    return float(n & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = clamp(p - i, 0.0, 1.0);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float sampleOccluder(vec2 screenPx) {
    vec2 cell = (screenPx + params.worldScrollAndOccOff.zw) * (1.0 / 8.0);
    vec2 occUv = cell / params.screenAndOccSize.zw;
    if (occUv.x < 0.0 || occUv.x > 1.0 || occUv.y < 0.0 || occUv.y > 1.0) {
        return 0.0;
    }
    return texture(uOccluderTex, occUv).r;
}

vec4 sampleMaterialCell(vec2 screenPx) {
    vec2 cell = (screenPx + params.worldScrollAndOccOff.zw) * (1.0 / 8.0);
    vec2 occUv = cell / params.screenAndOccSize.zw;
    if (occUv.x < 0.0 || occUv.x > 1.0 || occUv.y < 0.0 || occUv.y > 1.0) {
        return vec4(0.0);
    }
    return texture(uMaterialTex, occUv);
}

float sampleHeight(vec2 uv, float centerEntity) {
    vec3 col = texture(uWorldColor, uv).rgb;
    vec4 meta = texture(uWorldMeta, uv);
    float h = luma(col);
    float sameClass = 1.0 - abs(meta.b - centerEntity);
    h += meta.r * 0.22 * sameClass;
    return h;
}

/* Refine coarse 8x8 tile material using pixel albedo hue while keeping explicit
 * liquids (Water/Ice/Swamp/Lava), Portals, Metal, and OBJ sprites locked. */
int refineMaterialId(int tileMat, vec3 col, float isEnt, float occ) {
    if (isEnt > 0.5) {
        return 9; /* Character / Object OBJ */
    }
    if (tileMat >= 4 && tileMat <= 9) {
        return tileMat; /* Water, Ice, Swamp, Lava, Metal/Emissive, Portal */
    }
    /* Pixel-accurate separation for Overworld/Forest/Interior BG tiles: */
    if (col.g > col.r * 1.07 && col.g > col.b * 1.08 && col.g > 0.14) {
        return 2; /* Grass / Foliage */
    }
    if (tileMat != 1 && occ < 0.4 && col.r > col.b * 1.24 && col.g > col.b * 1.04 && col.r > 0.22) {
        /* Warm wood / wooden floor / roof tiles */
        float rgDiff = col.r - col.g;
        if (rgDiff > 0.03 && rgDiff < 0.34) {
            return 3; /* Wood / Roof */
        }
    }
    if (occ > 0.45 && tileMat != 2) {
        return 1; /* Solid wall -> Stone / DungeonBrick */
    }
    return tileMat;
}

/* World-space procedural micro-height per material (strictly anchored to worldPx). */
float materialMicroHeight(int matId, vec2 worldPx) {
    if (matId == 1) {
        /* Stone / DungeonBrick: 8x8 staggered mortar grooves + fine mineral grain */
        vec2 brick = worldPx * vec2(0.125, 0.125);
        float row = floor(brick.y);
        brick.x += mod(row, 2.0) * 0.5;
        vec2 bf = fract(brick);
        float edgeX = min(bf.x, 1.0 - bf.x);
        float edgeY = min(bf.y, 1.0 - bf.y);
        float mortar = smoothstep(0.0, 0.14, min(edgeX, edgeY));
        float grain = valueNoise(worldPx * 0.72) * 0.65 + valueNoise(worldPx * 1.45) * 0.35;
        return (mortar * 0.55 + grain * 0.45) - 0.5;
    }
    if (matId == 2) {
        /* Grass / Foliage: organic angled blade clumps */
        vec2 gp = vec2(worldPx.x * 0.85 + worldPx.y * 0.22, worldPx.y * 0.55);
        float blades = valueNoise(gp) * 0.65 + valueNoise(worldPx * 1.50) * 0.35;
        return blades - 0.5;
    }
    if (matId == 3) {
        /* Wood / Roof: gentle horizontal plank grain */
        float plank = smoothstep(0.0, 0.16, abs(fract(worldPx.y * 0.125) - 0.5));
        float fibers = valueNoise(vec2(worldPx.x * 0.25, worldPx.y * 1.30));
        return (plank * 0.45 + fibers * 0.55) - 0.5;
    }
    if (matId == 0) {
        /* Dirt / Path: subtle fine sandy micro-variation */
        float n = valueNoise(worldPx * 0.85) * 0.7 + valueNoise(worldPx * 1.75) * 0.3;
        return (n - 0.5) * 0.72;
    }
    return 0.0;
}

/* Compute short-range 2D Contact AO (2-5 px) along solid wall / floor junctions. */
float computeContactAO(vec2 screenPx, float centerOcc, float isEnt, int matId, int preset) {
    /* Only open solid ground receives wall contact AO (not walls, sprites, or deep liquids). */
    if (centerOcc > 0.45 || isEnt > 0.5 || matId == 4 || matId == 7) {
        return 1.0;
    }

    float occSum = 0.0;
    float wSum = 0.0;

    /* Cardinal taps (Low/Med/High) at 2.4px and 4.6px */
    const vec2 dirs4[4] = vec2[4](
        vec2( 0.0, -1.0), /* North wall above floor casts strongest base AO */
        vec2(-1.0,  0.0),
        vec2( 1.0,  0.0),
        vec2( 0.0,  1.0)
    );
    const float dirWeights4[4] = float[4](1.35, 1.0, 1.0, 0.70);

    for (int i = 0; i < 4; ++i) {
        float w = dirWeights4[i];
        occSum += sampleOccluder(screenPx + dirs4[i] * 2.4) * (w * 0.65);
        occSum += sampleOccluder(screenPx + dirs4[i] * 4.6) * (w * 0.35);
        wSum += w;
    }

    if (preset >= 1) {
        /* Diagonal taps on Medium & High for smooth rounded corner crevices */
        const vec2 dirsDiag[4] = vec2[4](
            vec2(-0.707, -0.707),
            vec2( 0.707, -0.707),
            vec2(-0.707,  0.707),
            vec2( 0.707,  0.707)
        );
        for (int i = 0; i < 4; ++i) {
            occSum += sampleOccluder(screenPx + dirsDiag[i] * 3.4) * 0.55;
            wSum += 0.55;
        }
    }

    float avgOcc = clamp(occSum / max(wSum, 0.001), 0.0, 1.0);
    /* Soft organic falloff (requires meaningful wall adjacency so minor 1px
     * grass-edge collisions never draw dark grid seams on open ground). */
    float aoDark = smoothstep(0.22, 0.85, avgOcc) * params.surfaceFlags.y;
    return clamp(1.0 - aoDark, 0.42, 1.0);
}

void main() {
    vec2 ts = params.texelAndStrength.xy;
    vec2 logicalSize = params.screenAndOccSize.xy;
    vec2 screenPx = vTexCoord * logicalSize;
    /* Anchor micro-textures strictly to integer-continuous world coordinates! */
    vec2 worldPx = screenPx + params.worldScrollAndOccOff.xy;

    vec3 centerCol = texture(uWorldColor, vTexCoord).rgb;
    vec4 centerMeta = texture(uWorldMeta, vTexCoord);
    float isEnt = centerMeta.b;
    float centerOcc = sampleOccluder(screenPx);
    vec4 matCell = sampleMaterialCell(screenPx);
    int tileMat = int(floor(matCell.r * 255.0 / 25.0 + 0.5));
    int matId = refineMaterialId(tileMat, centerCol, isEnt, centerOcc);

    /* 1. Base Pixel-Art Preserving Scharr Gradient Normal */
    float hTL = sampleHeight(vTexCoord + vec2(-ts.x, -ts.y), isEnt);
    float hT  = sampleHeight(vTexCoord + vec2(  0.0, -ts.y), isEnt);
    float hTR = sampleHeight(vTexCoord + vec2( ts.x, -ts.y), isEnt);
    float hL  = sampleHeight(vTexCoord + vec2(-ts.x,   0.0), isEnt);
    float hR  = sampleHeight(vTexCoord + vec2( ts.x,   0.0), isEnt);
    float hBL = sampleHeight(vTexCoord + vec2(-ts.x,  ts.y), isEnt);
    float hB  = sampleHeight(vTexCoord + vec2(  0.0,  ts.y), isEnt);
    float hBR = sampleHeight(vTexCoord + vec2( ts.x,  ts.y), isEnt);

    float gx = clamp((3.0 * (hTR + hBR - hTL - hBL) + 10.0 * (hR - hL)) * (1.0 / 16.0), -0.65, 0.65);
    float gy = clamp((3.0 * (hBL + hBR - hTL - hTR) + 10.0 * (hB - hT)) * (1.0 / 16.0), -0.65, 0.65);

    /* 2. World-Space Procedural Micro-Relief & Tactile Grain (BG materials only) */
    bool surfOn = (params.surfaceFlags.z > 0.5);
    float microAmp = surfOn ? params.surfaceFlags.x : 0.0;
    float microMod = 0.5; /* 0.5 = neutral (no albedo shift) */

    if (surfOn && isEnt < 0.5 && matId <= 3 && microAmp > 0.001) {
        float hC = materialMicroHeight(matId, worldPx);
        float hX = materialMicroHeight(matId, worldPx + vec2(1.0, 0.0));
        float hY = materialMicroHeight(matId, worldPx + vec2(0.0, 1.0));
        float mgx = (hX - hC);
        float mgy = (hY - hC);

        float reliefScale = (matId == 1) ? 1.55 : (matId == 2 ? 1.10 : 0.90);
        gx += mgx * microAmp * reliefScale * 2.2;
        gy += mgy * microAmp * reliefScale * 2.2;

        /* Strictly bounded subtle micro-albedo variation (±6% max) to keep Capcom art crisp */
        float grainAmp = clamp(microAmp * 0.90, 0.0, 0.085);
        microMod = clamp(0.5 + hC * grainAmp, 0.43, 0.57);
    }

    float strength = mix(params.texelAndStrength.z, params.texelAndStrength.w, isEnt);
    /* Suppress normal noise on water/lava so the dedicated liquid shader drives smooth waves */
    if (matId == 4 || matId == 6 || matId == 7) {
        strength *= 0.25;
    }

    vec3 n = safeNormalize3(vec3(-gx * strength * 2.4, -gy * strength * 2.4 - isEnt * 0.10, 1.0), vec3(0.0, 0.0, 1.0));

    /* 3. Material PBR-Lite Roughness & Specular Mask */
    float roughness = 0.80;
    float specMask = 0.06;

    if (matId == 1) {
        /* Stone / DungeonBrick: crisp cool specular glint under torchlight */
        roughness = 0.54;
        specMask = 0.26;
    } else if (matId == 2) {
        /* Grass / Foliage */
        roughness = 0.78;
        specMask = 0.08;
    } else if (matId == 3) {
        /* Wood / Roof */
        roughness = 0.64;
        specMask = 0.14;
    } else if (matId == 4) {
        /* Water */
        roughness = 0.16;
        specMask = 0.82;
    } else if (matId == 5) {
        /* Ice */
        roughness = 0.12;
        specMask = 0.90;
    } else if (matId == 6) {
        /* Swamp */
        roughness = 0.38;
        specMask = 0.30;
    } else if (matId == 7) {
        /* Lava */
        roughness = 0.30;
        specMask = 0.45;
    } else if (matId == 8 || matId == 9) {
        /* Metal/Emissive tiles OR OBJ sprites (detect shiny metallic/gold/bright pixels!) */
        float cMax = max(centerCol.r, max(centerCol.g, centerCol.b));
        float cMin = min(centerCol.r, min(centerCol.g, centerCol.b));
        float sat = (cMax > 0.001) ? (cMax - cMin) / cMax : 0.0;
        bool brightMetal = (cMax > 0.68 && sat < 0.35); /* silver/steel sword, shield rim */
        bool brightGold  = (centerCol.r > 0.68 && centerCol.g > 0.50 && centerCol.b < 0.42); /* gold/chest/triforce */
        bool brightGem   = (cMax > 0.62 && sat > 0.55); /* rupees, crystals */
        if (matId == 8 || brightMetal || brightGold || brightGem) {
            roughness = 0.24;
            specMask = (matId == 8) ? 0.68 : 0.48;
        } else {
            roughness = 0.52;
            specMask = 0.16;
        }
    }

    /* 4. Optional External HD Texture/Material Pack Override (world-space tiled) */
    if (params.packWeights.y > 0.001 || params.packWeights.z > 0.001) {
        vec2 packUv = fract(worldPx / max(params.packWeights.w, 8.0));
        if (params.packWeights.y > 0.001 && isEnt < 0.5) {
            vec4 pn = texture(uPackNormal, packUv);
            if (pn.a > 0.01) {
                vec3 pNorm = safeNormalize3(pn.rgb * 2.0 - 1.0, vec3(0.0, 0.0, 1.0));
                n = safeNormalize3(mix(n, pNorm, params.packWeights.y * pn.a), vec3(0.0, 0.0, 1.0));
            }
        }
        if (params.packWeights.z > 0.001 && isEnt < 0.5) {
            vec4 pr = texture(uPackRoughEm, packUv);
            if (pr.a > 0.01) {
                roughness = mix(roughness, pr.r, params.packWeights.z * pr.a);
                specMask = mix(specMask, pr.g, params.packWeights.z * pr.a);
            }
        }
    }

    /* 5. Contact AO (2-5 px wall-floor crevice occlusion) */
    int preset = int(params.surfaceFlags.w + 0.5);
    float contactAo = surfOn ? computeContactAO(screenPx, centerOcc, isEnt, matId, preset) : 1.0;

    oNormalRough = vec4(n * 0.5 + 0.5, clamp(roughness, 0.05, 1.0));
    oSurfaceAux = vec4(contactAo, microMod, clamp(specMask, 0.0, 1.0), float(matId) * 0.1);
}
