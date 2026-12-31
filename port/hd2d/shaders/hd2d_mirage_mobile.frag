// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision mediump float;
precision highp int;
/*
 * hd2d_mirage_mobile.frag — Ultra-light Adreno 600-619 / Entry Mobile Uber-Pass.
 *
 * Keeps highp for UVs/world coords and mediump for colors/lighting, zero discard,
 * zero register spill (no 16-tap Poisson, no 64-light unroll, no bg2StructContour),
 * targeting 60 FPS on Snapdragon 665 / Adreno 610 while preserving:
 *   - Crisp sharp-bilinear GBA pixel art
 *   - Organic directional BG1 canopy/roof & character shadows (3-step raymarch)
 *   - Living Water / Ice / Swamp / Lava
 *   - Moving cloud shadows, low volumetric mist, and up to 8 dynamic interior/dungeon lights
 */

layout(location = 0) in highp vec2 vUv;
layout(location = 1) in highp vec3 vWorld;

layout(location = 0) out vec4 oScene;

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uMatTex;

layout(set = 3, binding = 0, std140) uniform MirageSceneUbo {
    highp mat4 lightMvp;
    vec4 sunDirAndShadow;
    vec4 sunColorAndSoft;
    vec4 ambientAndBiome;
    vec4 shadowTintAndAO;
    vec4 focusAndDof;
    highp vec4 scrollAndTime;
    highp vec4 roomAndMaxH;
    highp vec4 occInfoAndWater;
    highp vec4 screenAndScene;
    vec4 extraFlags;
    highp vec4 cloudAndRays;
    highp vec4 worldOrigin;
    vec4 fogColorAndDensity;
    vec4 reliefAndWind;
} u;

struct GpuLight {
    highp vec4 posRadInt;
    vec4 colorFlags;
};

layout(set = 3, binding = 1, std140) uniform LightArray {
    GpuLight lights[64];
} lightBuf;

float hash21(highp vec2 p) {
    highp ivec2 ip = ivec2(p);
    highp uvec2 q = uvec2(ip) * uvec2(1597334677u, 3812015801u);
    highp uint n = (q.x ^ q.y) * 1597334677u;
    n ^= (n >> 16u);
    return float(n & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float vNoise(highp vec2 p) {
    highp vec2 i = floor(p);
    highp vec2 f = clamp(p - i, 0.0, 1.0);
    highp vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), s.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), s.x), s.y);
}

highp vec2 sharpPixelUv(highp vec2 uv, highp vec2 texSize) {
    highp vec2 p = uv * texSize;
    highp vec2 fw = max(fwidth(p), vec2(1e-4));
    highp vec2 q = p - 0.5;
    highp vec2 i = floor(q);
    highp vec2 f = q - i;
    highp vec2 t = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);
    return (i + t + 0.5) / texSize;
}

void main() {
    highp vec2 logicalSize = max(u.screenAndScene.xy, vec2(1.0));
    highp vec2 invLog = 1.0 / logicalSize;
    highp vec2 clampedUv = clamp(vUv, vec2(0.001), vec2(0.999));
    highp vec2 sharpUv = sharpPixelUv(clampedUv, logicalSize);

    vec3 albedo = texture(uWorldColor, sharpUv).rgb;
    vec4 meta = texture(uWorldMeta, clampedUv);
    bool isEntity = (meta.b > 0.5);
    bool isBg1Canopy = (meta.a > 0.5);

    highp float invZ = max(u.focusAndDof.z, 0.25);
    highp vec2 roomPx = vec2(vWorld.x, vWorld.z * invZ);
    highp vec2 screenPx = clampedUv * logicalSize;

    /* 8x8 MaterialMap lookup (water / lava / swamp / ice / tall grass / interior Contact AO). */
    highp vec2 matUv = ((screenPx + u.occInfoAndWater.xy) * 0.125) / max(u.occInfoAndWater.zw, vec2(1.0));
    int matId = 0;
    int auxVal = 0;
    float occVal = 0.0;
    if (matUv.x >= 0.0 && matUv.x <= 1.0 && matUv.y >= 0.0 && matUv.y <= 1.0) {
        vec4 mc = texture(uMatTex, matUv);
        matId = int(floor(mc.r * 255.0 / 25.0 + 0.5));
        occVal = mc.b;
        auxVal = int(floor(mc.a * 255.0 + 0.5));
    }

    /* Lightweight pixel-crisp wind gust micro-sway on outdoor canopies & tall grass (Adreno 610 safe). */
    int biome = int(u.ambientAndBiome.w + 0.5);
    float windStr = u.reliefAndWind.w;
    if (biome <= 1 && windStr > 0.02 && !isEntity) {
        bool isTallGrass = (matId == 2) && (auxVal >= 185 && auxVal <= 215);
        bool isFoliageHue = (albedo.g >= albedo.r * 0.88 && albedo.g >= albedo.b * 1.04 && albedo.g > 0.16);
        if (isTallGrass || (isBg1Canopy && isFoliageHue)) {
            highp vec2 wAbs = roomPx + u.worldOrigin.xy;
            float wave = sin(u.reliefAndWind.z - wAbs.x * 0.026 + wAbs.y * 0.015);
            float mpx = floor(clamp(wave * windStr * 1.35, -1.5, 1.5) + 0.5);
            if (abs(mpx) >= 0.5) {
                highp vec2 sUv = clamp(clampedUv + vec2(mpx * invLog.x, 0.0), vec2(0.001), vec2(0.999));
                vec4 sm = texture(uWorldMeta, sUv);
                if ((isTallGrass && sm.b < 0.5) || (!isTallGrass && sm.a > 0.5 && sm.b < 0.5)) {
                    albedo = texture(uWorldColor, sharpPixelUv(sUv, logicalSize)).rgb;
                }
            }
        }
    }

    float t = u.scrollAndTime.z;
    float wInt = u.extraFlags.x;
    if (!isEntity && wInt > 0.01) {
        if (matId == 4) {
            if (albedo.b > albedo.r * 1.05) {
                albedo.r *= 0.52;
                albedo.b = min(albedo.b * 1.15, 1.0);
            }
            float glint = smoothstep(0.68, 0.90, vNoise(roomPx * 0.14 + vec2(t * 0.35, t * 0.18)));
            albedo += vec3(0.45, 0.85, 1.05) * (glint * 0.28 * wInt);
        } else if (matId == 7) {
            float veins = smoothstep(0.45, 0.85, vNoise(roomPx * 0.15 + vec2(t * 0.32, -t * 0.18)));
            albedo = mix(albedo, vec3(1.15, 0.55, 0.14), veins * 0.45 * min(wInt, 1.2));
        }
    }

    /* 3-step organic BG1 canopy & character shadow raymarch + lightweight Interior Contact AO & shadow! */
    bool isTallGrassMob = (matId == 2) && (auxVal >= 185 && auxVal <= 215);
    bool isBg1DirtLeakMob = (biome == 1) &&
                            (albedo.r > albedo.g * 0.82) &&
                            (albedo.g > albedo.b * 1.35) &&
                            (albedo.r < 0.92) && (albedo.b < 0.45) &&
                            ((albedo.r - albedo.g) < 0.24);
    bool isBlossomOrFoliageMob =
        (albedo.g > albedo.r * 1.12 && albedo.g > albedo.b * 1.05 && albedo.g > 0.14) ||
        (albedo.b > albedo.g * 1.04 && albedo.r > albedo.g * 1.02) ||
        (albedo.b > 0.40 && albedo.g > 0.42 && abs(albedo.r - albedo.b) < 0.14);
    bool isElevatedCanopy = (isBg1Canopy && !isBg1DirtLeakMob) ||
                            ((biome == 1) && !isEntity && matId != 4 && matId != 5 && matId != 6 && matId != 7 && !isTallGrassMob && occVal > 0.5 && isBlossomOrFoliageMob);
    float shadowVis = 1.0;
    float contactAo = 1.0;
    if (biome == 2 && !isEntity && occVal < 0.40) {
        highp vec2 invOcc = 1.0 / max(u.occInfoAndWater.zw, vec2(1.0));
        float n1 = texture(uMatTex, clamp(matUv + vec2( invOcc.x, 0.0), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2(-invOcc.x, 0.0), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2( 0.0, invOcc.y), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2( 0.0,-invOcc.y), vec2(0.0), vec2(1.0))).b;
        contactAo = clamp(1.0 - smoothstep(0.15, 0.85, n1 * 0.25) * u.shadowTintAndAO.w * 0.30, 0.72, 1.0);
        if (u.sunDirAndShadow.w > 0.005) {
            highp vec2 eUv = clamp(clampedUv + vec2(0.0, 3.0 * invLog.y), vec2(0.002), vec2(0.998));
            float ent = step(0.5, texture(uWorldMeta, eUv).b);
            shadowVis = 1.0 - ent * 0.36 * u.sunDirAndShadow.w;
        }
    } else if (biome <= 1 && !isElevatedCanopy && u.sunDirAndShadow.w > 0.005) {
        highp vec2 s2d = vec2(u.sunDirAndShadow.x, u.sunDirAndShadow.z);
        highp float sl = max(length(s2d), 1e-4);
        s2d /= sl;
        float occ = 0.0;
        highp vec2 sUv0 = clamp(clampedUv + s2d * (7.0 * invLog), vec2(0.002), vec2(0.998));
        highp vec2 sUv1 = clamp(clampedUv + s2d * (14.0 * invLog), vec2(0.002), vec2(0.998));
        highp vec2 sUv2 = clamp(clampedUv + s2d * (21.0 * invLog), vec2(0.002), vec2(0.998));
        float m0 = step(0.5, texture(uWorldMeta, sUv0).a);
        float m1 = step(0.5, texture(uWorldMeta, sUv1).a);
        float m2 = step(0.5, texture(uWorldMeta, sUv2).a);
        if (biome == 1) {
            if (m0 > 0.5) { vec3 c0 = texture(uWorldColor, sUv0).rgb; if (c0.r > c0.g * 0.82 && c0.g > c0.b * 1.35 && c0.r < 0.92 && c0.b < 0.45 && (c0.r - c0.g) < 0.24) m0 = 0.0; }
            if (m1 > 0.5) { vec3 c1 = texture(uWorldColor, sUv1).rgb; if (c1.r > c1.g * 0.82 && c1.g > c1.b * 1.35 && c1.r < 0.92 && c1.b < 0.45 && (c1.r - c1.g) < 0.24) m1 = 0.0; }
            if (m2 > 0.5) { vec3 c2 = texture(uWorldColor, sUv2).rgb; if (c2.r > c2.g * 0.82 && c2.g > c2.b * 1.35 && c2.r < 0.92 && c2.b < 0.45 && (c2.r - c2.g) < 0.24) m2 = 0.0; }
        }
        occ += m0 * 0.45 + m1 * 0.35 + m2 * 0.20;
        if (!isEntity) {
            highp vec2 eUv = clamp(clampedUv + s2d * (3.5 * invLog), vec2(0.002), vec2(0.998));
            float ent = step(0.5, texture(uWorldMeta, eUv).b);
            occ = max(occ, ent * 0.40);
        }
        shadowVis = 1.0 - clamp(occ * u.sunDirAndShadow.w, 0.0, 0.88);
    }

    vec3 ambRgb = u.ambientAndBiome.rgb * contactAo;
    vec3 sunlit = ambRgb + u.sunColorAndSoft.rgb;
    float shadeFloor = (biome == 1) ? 0.52 : ((biome == 0) ? 0.58 : 0.78);
    vec3 shadowFill = ambRgb * mix(vec3(1.0), u.shadowTintAndAO.rgb, 0.88) * shadeFloor;
    vec3 totalLight = mix(shadowFill, sunlit, shadowVis);

    /* Fast single-octave moving cloud shadows outdoors. */
    float cloudStr = u.cloudAndRays.x;
    if (cloudStr > 0.001) {
        highp vec2 worldAbs = roomPx + u.worldOrigin.xy;
        highp vec2 cUv = worldAbs * (0.0068 / max(u.cloudAndRays.y, 0.35)) - vec2(u.cloudAndRays.z * 0.20, u.cloudAndRays.z * 0.08);
        float c = vNoise(cUv);
        float darkAmt = clamp(max(0.0, c - 0.52) * cloudStr * 2.4, 0.0, 0.42);
        vec3 shadeRgb = (biome == 1) ? vec3(0.35, 0.52, 0.66) : vec3(0.44, 0.60, 0.80);
        totalLight *= mix(vec3(1.0), shadeRgb, darkAmt);
    }

    /* Up to 8 dynamic point lights (interiors, torches, lamps, portals, dungeons). */
    int lcount = min(int(u.scrollAndTime.w + 0.5), 8);
    float dynInt = u.extraFlags.y;
    if (lcount > 0 && dynInt > 0.005) {
        for (int i = 0; i < 8; ++i) {
            if (i >= lcount) break;
            highp vec4 pdi = lightBuf.lights[i].posRadInt;
            vec3 col = lightBuf.lights[i].colorFlags.rgb;
            highp vec2 d = pdi.xy - vec2(vWorld.x, vWorld.z);
            highp float distSq = dot(d, d);
            highp float rad = max(pdi.z, 1.0);
            if (distSq < rad * rad) {
                float att = 1.0 - sqrt(distSq) / rad;
                totalLight += col * (pdi.w * att * att * dynInt * 0.90);
            }
        }
    }

    /* Smooth highlight rolloff starting at 0.90 prevents clipped bright floors/interiors. */
    vec3 excess = max(totalLight - vec3(0.90), vec3(0.0));
    vec3 safeLight = min(totalLight, vec3(0.90)) + excess / (vec3(1.0) + excess * 1.55);
    vec3 lit = albedo * safeLight;

    /* Low volumetric mist (forest / dungeon / swamp). */
    float fogDen = u.fogColorAndDensity.w;
    if (fogDen > 0.01 && !isElevatedCanopy) {
        float m = clamp(fogDen * (isEntity ? 0.35 : 0.72), 0.0, 0.50);
        lit = mix(lit, u.fogColorAndDensity.rgb, m);
    }

    oScene = vec4(clamp(lit, vec3(0.0), vec3(1.0)), 0.0);
}
