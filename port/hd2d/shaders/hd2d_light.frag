// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_light.frag — Pass 3: 2D Dynamic Lighting + Real 2D Raymarched Shadows
 * + Dynamic Cast Sprite Shadows (Sea of Stars) + Contact AO + PBR-Lite Specular
 * + Foliage Subsurface Scattering (RGBA16F).
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uNormalRough;
layout(set = 2, binding = 3) uniform sampler2D uOccluderTex;
layout(set = 2, binding = 4) uniform sampler2D uSurfaceAux;

layout(set = 3, binding = 0, std140) uniform LightScene {
    vec4 screenAndOccSize;   /* xy = logical frameW/H (384,160), zw = occW/H (52,24) */
    vec4 occOffsetAndTime;   /* xy = occ_offset_x/y (px), z = time_sec, w = lightCount */
    vec4 ambientAndInt;      /* rgb = ambient_rgb, w = ambient_intensity */
    vec4 sunDirAndDynInt;    /* xyz = sun_dir, w = dynamic_light_intensity */
    vec4 sunRgbAndShadowStr; /* rgb = sun_rgb, w = shadow_strength */
    vec4 shadowTintAndSteps; /* rgb = shadow_tint, w = shadow_steps (16/28/44) */
    vec4 presetAndFlags;     /* x = preset (0/1/2), y = darkness (0..1), z = biome (0..4), w = effect_weight */
    vec4 featureParams;      /* x = lightingEnabled, y = castShadowOpacity, z = specularStr, w = contactAoWeight */
} scene;

struct GpuLight {
    vec4 posRadInt;   /* xy = screenPos (logical px), z = radius (px), w = intensity */
    vec4 colorFlags;  /* rgb = color, w = packed (flags | (seed << 8)) */
};

layout(set = 3, binding = 1, std140) uniform LightArray {
    GpuLight lights[64];
} lightBuf;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oLight;

const uint FLAG_CASTS_SHADOW = 1u;
const uint FLAG_FLICKER      = 2u;
const uint FLAG_EMISSIVE     = 4u;
const uint FLAG_SOFT_PULSE   = 8u;

vec3 safeNormalize3(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return (l2 > 1e-8) ? (v * inversesqrt(l2)) : fallback;
}

vec3 sanitizeHdr(vec3 c) {
    bvec3 bad = bvec3(isnan(c.x) || isinf(c.x), isnan(c.y) || isinf(c.y), isnan(c.z) || isinf(c.z));
    return clamp(mix(c, vec3(0.02), bad), vec3(0.02), vec3(8.0));
}

float sampleOccluder(vec2 screenPx) {
    vec2 cell = (screenPx + scene.occOffsetAndTime.xy) * (1.0 / 8.0);
    vec2 occUv = cell / scene.screenAndOccSize.zw;
    if (occUv.x < 0.0 || occUv.x > 1.0 || occUv.y < 0.0 || occUv.y > 1.0) {
        return 0.0;
    }
    return texture(uOccluderTex, occUv).r;
}

float traceShadowRay(vec2 origin, vec2 target, int maxSteps) {
    vec2 delta = target - origin;
    float dist = length(delta);
    if (dist < 6.0) {
        return 1.0;
    }

    vec2 dir = delta / dist;
    float stepLen = dist / float(maxSteps);
    float t = max(2.0, stepLen * 0.5);
    float insideWallPx = 0.0;
    bool startedInsideWall = (sampleOccluder(origin) > 0.5);
    float biasStart = startedInsideWall ? 6.0 : 3.5;
    float biasEnd   = startedInsideWall ? 11.5 : 8.5;

    for (int s = 0; s < maxSteps; ++s) {
        if (t >= dist - 3.5) {
            break;
        }
        vec2 p = origin + dir * t;
        float occ = sampleOccluder(p);
        if (occ > 0.35) {
            insideWallPx += stepLen * occ;
            if (insideWallPx >= biasEnd) {
                return 0.0;
            }
        }
        t += stepLen;
    }

    return 1.0 - smoothstep(biasStart, biasEnd, insideWallPx);
}

float computeShadow(vec2 origin, vec2 lightPos, int maxSteps, int preset) {
    float c = traceShadowRay(origin, lightPos, maxSteps);
    if (preset <= 0) {
        return c;
    }
    vec2 toL = lightPos - origin;
    float d = length(toL);
    if (d < 10.0) {
        return c;
    }
    vec2 perp = vec2(-toL.y, toL.x) / d;
    float spread = (preset >= 2) ? 3.2 : 2.2;
    int sideSteps = max(8, (maxSteps * 3) / 4);
    float l1 = traceShadowRay(origin, lightPos + perp * spread, sideSteps);
    float l2 = traceShadowRay(origin, lightPos - perp * spread, sideSteps);
    return (c * 2.0 + l1 + l2) * 0.25;
}

/* Dynamic Cast Sprite Shadows (Sea of Stars style):
 * Projects soft directional ground shadows for world OBJ sprites (WorldMeta.B==1)
 * onto non-wall, non-entity ground pixels without ever touching walls or HUD. */
float computeCastSpriteShadow(vec2 pixelPos, vec2 logicalSize, vec2 toLight2D, int preset, float centerOcc,
                              bool isEntity, int matId) {
    /* Never double-shadow solid walls, sprites themselves, or incandescent lava. */
    if (isEntity || centerOcc > 0.45 || matId == 7) {
        return 0.0;
    }
    float len2D = length(toLight2D);
    if (len2D < 0.001) {
        return 0.0;
    }
    /* Direction from ground pixel toward the casting sprite (same direction as light source). */
    vec2 dir = toLight2D / len2D;
    /* Compress vertical elongation slightly to respect Minish Cap's top-down 3/4 view. */
    vec2 stepVec = vec2(dir.x, dir.y * 0.72);

    float accum = 0.0;
    float wSum = 0.0;

    if (preset <= 0) {
        /* Low (Mobile): 2 cheap taps */
        vec2 uv1 = (pixelPos + stepVec * 3.5) / logicalSize;
        vec2 uv2 = (pixelPos + stepVec * 6.5) / logicalSize;
        if (uv1.x >= 0.0 && uv1.x <= 1.0 && uv1.y >= 0.0 && uv1.y <= 1.0) {
            accum += texture(uWorldMeta, uv1).b * 0.65;
        }
        if (uv2.x >= 0.0 && uv2.x <= 1.0 && uv2.y >= 0.0 && uv2.y <= 1.0) {
            accum += texture(uWorldMeta, uv2).b * 0.35;
        }
        wSum = 1.0;
    } else {
        int taps = (preset >= 2) ? 5 : 3;
        float maxDist = (preset >= 2) ? 9.5 : 7.5;
        for (int i = 1; i <= 5; ++i) {
            if (i > taps) {
                break;
            }
            float frac = float(i) / float(taps);
            float dist = mix(2.0, maxDist, frac);
            float w = 1.15 - 0.55 * frac;
            vec2 samplePx = pixelPos + stepVec * dist;
            vec2 uv = samplePx / logicalSize;
            if (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0) {
                vec4 m = texture(uWorldMeta, uv);
                /* Only cast from non-emissive solid OBJ sprites (ignore faint glowing sparks/flames). */
                float caster = m.b * (1.0 - smoothstep(0.35, 0.75, m.g));
                accum += caster * w;
            }
            wSum += w;
        }
    }

    float raw = clamp(accum / max(wSum, 0.001), 0.0, 1.0);
    return smoothstep(0.12, 0.78, raw);
}

void main() {
    vec2 logicalSize = scene.screenAndOccSize.xy;
    vec2 pixelPos = vTexCoord * logicalSize;

    vec4 meta = texture(uWorldMeta, vTexCoord);
    vec4 normRough = texture(uNormalRough, vTexCoord);
    vec4 surfAux = texture(uSurfaceAux, vTexCoord);

    vec3 normal = safeNormalize3(normRough.rgb * 2.0 - 1.0, vec3(0.0, 0.0, 1.0));
    float roughness = clamp(normRough.a, 0.08, 1.0);
    float contactAo = mix(1.0, surfAux.r, clamp(scene.featureParams.w, 0.0, 1.5));
    float specMask = surfAux.b * scene.featureParams.z;
    int matId = int(floor(surfAux.a * 10.0 + 0.5));
    bool isEntity = (meta.b > 0.5);
    float centerOcc = sampleOccluder(pixelPos);

    /* If Dynamic Lighting is explicitly disabled by user toggle, return clean
     * Contact-AO-only neutral lighting so Surface Renewal can still be inspected. */
    if (scene.featureParams.x < 0.5) {
        oLight = vec4(vec3(contactAo), 1.0);
        return;
    }

    int preset = int(scene.presetAndFlags.x + 0.5);
    int biome = int(scene.presetAndFlags.z + 0.5);
    int count = int(scene.occOffsetAndTime.w + 0.5);
    int maxSteps = int(scene.shadowTintAndSteps.w + 0.5);
    float timeSec = scene.occOffsetAndTime.z;
    float dynScale = scene.sunDirAndDynInt.w;
    float shadowStr = scene.sunRgbAndShadowStr.w;

    /* 1. Biome Ambient + Directional Sun Key + Foliage SSS + Contact AO. */
    vec3 sunDir = safeNormalize3(scene.sunDirAndDynInt.xyz, vec3(0.0, 0.0, 1.0));
    float wrapSun = isEntity ? 0.68 : 0.46;
    float sunNdotL = clamp((dot(normal, sunDir) + wrapSun) / (1.0 + wrapSun), 0.0, 1.0);

    vec3 baseAmb = scene.ambientAndInt.rgb * scene.ambientAndInt.w;
    vec3 shadowFill = baseAmb * mix(vec3(1.0), scene.shadowTintAndSteps.rgb, 0.42);
    vec3 totalLight = mix(shadowFill, baseAmb, 0.52 + 0.48 * sunNdotL)
                    + scene.sunRgbAndShadowStr.rgb * sunNdotL * scene.ambientAndInt.w;

    /* Warm sunlit subsurface scattering on Grass/Foliage in Overworld & Forest. */
    if (matId == 2 && (biome == 0 || biome == 1)) {
        float sss = pow(max(sunNdotL, 1e-5), 1.5) * 0.14 * scene.ambientAndInt.w;
        totalLight += vec3(0.32, 0.42, 0.12) * sss;
    }

    /* Sun specular glint (strongest on water/ice/metallic accents). */
    vec3 V = vec3(0.0, 0.0, 1.0);
    if (specMask > 0.04 && (biome == 0 || biome == 1 || biome == 2)) {
        vec3 Hsun = safeNormalize3(sunDir + V, V);
        float shininess = mix(64.0, 10.0, roughness);
        float ndh = max(dot(normal, Hsun), 1e-5);
        float sunSpec = pow(ndh, shininess) * specMask * 0.28;
        totalLight += scene.sunRgbAndShadowStr.rgb * sunSpec;
    }

    /* Apply Contact AO cleanly to indirect/ambient lighting. */
    totalLight *= contactAo;

    /* 2. Dynamic 2D Lights + 2D Raymarched Shadows + Specular + Dominant Light Tracker. */
    float minShadowVis = 1.0;
    vec2 domLightDir = sunDir.xy;
    float domLightWeight = (biome == 0 || biome == 1) ? 0.85 : 0.18;

    for (int i = 0; i < 64; ++i) {
        if (i >= count) {
            break;
        }
        vec4 pdi = lightBuf.lights[i].posRadInt;
        vec4 cf  = lightBuf.lights[i].colorFlags;

        vec2 toLight = pdi.xy - pixelPos;
        float distSq = dot(toLight, toLight);
        float rad = pdi.z;
        if (distSq >= rad * rad) {
            continue;
        }

        uint packed = uint(cf.w + 0.5);
        uint flags = packed & 0xFFu;
        float seed = float((packed >> 8u) & 0xFFu) * 0.37;

        float dist = sqrt(distSq);
        float normD = dist / rad;
        float atten = (1.0 - normD * normD);
        atten = atten * atten / (1.0 + 0.95 * normD * normD);

        float modFactor = 1.0;
        if ((flags & FLAG_FLICKER) != 0u) {
            float f1 = sin(timeSec * 8.3 + seed * 3.1);
            float f2 = sin(timeSec * 14.7 + seed * 5.7) * 0.5;
            modFactor = 0.92 + 0.08 * (f1 + f2);
        } else if ((flags & FLAG_SOFT_PULSE) != 0u) {
            modFactor = 0.90 + 0.10 * sin(timeSec * 3.2 + seed * 2.0);
        }

        float shadowVis = 1.0;
        if ((flags & FLAG_CASTS_SHADOW) != 0u && shadowStr > 0.01 && atten > 0.015) {
            float rawVis = computeShadow(pixelPos, pdi.xy, maxSteps, preset);
            shadowVis = mix(1.0, rawVis, shadowStr);
            minShadowVis = min(minShadowVis, shadowVis);
        }

        /* Track dominant nearby light for indoor/dungeon cast sprite shadows. */
        float contribScore = pdi.w * atten * shadowVis;
        if (contribScore > domLightWeight && dist > 6.0) {
            domLightWeight = contribScore;
            domLightDir = toLight / dist;
        }

        float lightZ = max(14.0, rad * 0.26);
        vec3 L = safeNormalize3(vec3(toLight.x, toLight.y, lightZ), vec3(0.0, 0.0, 1.0));
        float wrap = isEntity ? 0.72 : 0.46;
        float ndotl = clamp((dot(normal, L) + wrap) / (1.0 + wrap), 0.0, 1.0);

        /* Blinn-Phong PBR-Lite specular under torch/lantern/crystal light. */
        float specTerm = 0.0;
        if (specMask > 0.04) {
            vec3 H = safeNormalize3(L + V, V);
            float shininess = mix(72.0, 12.0, roughness);
            specTerm = pow(max(dot(normal, H), 1e-5), shininess) * specMask * 0.55;
        }

        /* Cold stone/dungeon brick picks up slightly crisper torch sheen. */
        vec3 specColor = (matId == 1) ? mix(cf.rgb, vec3(0.85, 0.92, 1.0), 0.25) : cf.rgb;
        vec3 lightContrib = (cf.rgb * ndotl + specColor * specTerm) * (pdi.w * atten * modFactor * dynScale);
        totalLight += lightContrib * shadowVis;
    }

    /* 3. Dynamic Cast Sprite Shadows (Sea of Stars) */
    float castOpacity = scene.featureParams.y;
    if (castOpacity > 0.005) {
        /* Overworld/Forest use consistent sun direction; Interiors/Dungeons/Lava
         * react dynamically to Link's lantern or nearest torch. */
        vec2 castDir = (biome == 0 || biome == 1) ? sunDir.xy : domLightDir;
        float castMask = computeCastSpriteShadow(pixelPos, logicalSize, castDir, preset, centerOcc, isEntity, matId);
        if (castMask > 0.001) {
            vec3 tintDark = mix(vec3(1.0), scene.shadowTintAndSteps.rgb * 0.52, castMask * clamp(castOpacity, 0.0, 0.72));
            totalLight *= tintDark;
        }
    }

    /* Emissive surfaces (flames, portals, lava, magic sparks) self-illuminate. */
    if (meta.g > 0.05) {
        totalLight = max(totalLight, vec3(0.95 + meta.g * 0.48));
    } else if (matId == 7) {
        totalLight = max(totalLight, vec3(1.18, 0.88, 0.68));
    }

    oLight = vec4(sanitizeHdr(totalLight), clamp(minShadowVis, 0.0, 1.0));
}
