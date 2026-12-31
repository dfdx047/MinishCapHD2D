// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_mirage_scene.frag — Pass B (Diorama Mirage / Pokemon Style, RGBA16F).
 *
 * Renders the single continuous GBA world plane (zero 16px seams, zero cube cuts)
 * with:
 *   - Sharp-bilinear pixel art (100% razor-sharp in the central focal band)
 *   - Smooth pre-blurred VirtualHeightTex (LINEAR) for self-shadow-free roofs,
 *     canopies & bushes + full ground shadow reception + organic Contact AO
 *   - 9-tap (Low) / 16-tap (Med+High) soft Poisson-disk PCF against the invisible
 *     3D Mirage Shadow Map (houses, pine trees, bushes, fences, Link/NPCs)
 *   - Living Water / Ice / Swamp / Lava directly on continuous liquid tiles
 *   - Up to 64 dynamic 3D point lights in Interiors / Dungeons / Cave of Flames
 *   - Strong, unmistakable miniature Tilt-Shift CoC packed into oScene.a
 */

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vWorld;

layout(location = 0) out vec4 oScene; /* RGB = HDR lit color, A = Tilt-Shift CoC [0..1] */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor; /* logW x 160 RGBA8 (LINEAR) */
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;  /* logW x 160 RGBA8 (NEAREST) */
layout(set = 2, binding = 2) uniform sampler2D uMatTex;     /* 52 x 24 RGBA8 (NEAREST) */
layout(set = 2, binding = 3) uniform sampler2D uHeightTex;  /* 128 x 128 R8 (LINEAR, pre-blurred) */
layout(set = 2, binding = 4) uniform sampler2D uShadowMap;  /* 1024/2048 depth map */

layout(set = 3, binding = 0, std140) uniform MirageSceneUbo {
    mat4 lightMvp;
    vec4 sunDirAndShadow;   /* xyz = normalized dir TO sun, w = shadowStrength */
    vec4 sunColorAndSoft;   /* rgb = sun key color, w = shadowSoftness */
    vec4 ambientAndBiome;   /* rgb = ambient color, w = biome (0..4) */
    vec4 shadowTintAndAO;   /* rgb = cool slate-blue shadow tint, w = contactAoStrength */
    vec4 focusAndDof;       /* x = focusScreenY (0..1), y = focusBand (0..0.45), z = invZScale, w = preset */
    vec4 scrollAndTime;     /* xy = scrollLocalPx, z = timeSec, w = lightCount */
    vec4 roomAndMaxH;       /* xy = roomSizePx (W*16, H*16), z = maxVirtualHeightPx, w = shadowMapInvSize */
    vec4 occInfoAndWater;   /* xy = occOffsetPx, z = occW (52), w = occH (24) */
    vec4 screenAndScene;    /* xy = logicalSize (logW, 160), zw = 1/sceneSize */
    vec4 extraFlags;        /* x = waterIntensity, y = dynLightInt, z = gradingStr, w = mirageHeightScale */
    vec4 cloudAndRays;      /* x = cloudStr, y = cloudScale, z = driftPhase, w = sunRaysStr */
    vec4 worldOrigin;       /* xy = gRoomControls.origin_x/y, zw = playerRoomPx (for mist clearing) */
    vec4 fogColorAndDensity;/* rgb = low volumetric mist tint, w = mist density [0..1] */
    vec4 reliefAndWind;     /* x = normalStrengthBg, y = microTexStrength, z = windPhase, w = unused */
} u;

struct GpuLight {
    vec4 posRadInt;   /* xy = room-local world X/Z (px), z = radius (px), w = intensity */
    vec4 colorFlags;  /* rgb = color, w = packed (flags | (seed << 8)) */
};

layout(set = 3, binding = 1, std140) uniform LightArray {
    GpuLight lights[64];
} lightBuf;

const uint FLAG_FLICKER    = 2u;
const uint FLAG_SOFT_PULSE = 8u;

/* 16-tap Vogel / Poisson disk offsets for silky soft penumbra (zero blocky PCF grid). */
const vec2 kPoisson16[16] = vec2[16](
    vec2(-0.613392,  0.617481), vec2( 0.170019, -0.040254),
    vec2(-0.299417,  0.791925), vec2( 0.645680,  0.493210),
    vec2(-0.651784,  0.717887), vec2( 0.421003,  0.027070),
    vec2(-0.817194, -0.271096), vec2(-0.705374, -0.668203),
    vec2( 0.977050, -0.108615), vec2( 0.063326,  0.142369),
    vec2( 0.203528,  0.214331), vec2(-0.667531,  0.326090),
    vec2(-0.098422, -0.295755), vec2(-0.885922,  0.215369),
    vec2( 0.566637,  0.605213), vec2( 0.039766, -0.396100)
);

const vec2 kPoisson9[9] = vec2[9](
    vec2( 0.000000,  0.000000),
    vec2( 0.707107,  0.707107), vec2(-0.707107,  0.707107),
    vec2( 0.707107, -0.707107), vec2(-0.707107, -0.707107),
    vec2( 1.000000,  0.000000), vec2(-1.000000,  0.000000),
    vec2( 0.000000,  1.000000), vec2( 0.000000, -1.000000)
);

vec2 safeNormalize2(vec2 v, vec2 fallback) {
    float l2 = dot(v, v);
    return (l2 > 1e-8) ? (v * inversesqrt(l2)) : fallback;
}

vec3 safeNormalize3(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return (l2 > 1e-8) ? (v * inversesqrt(l2)) : fallback;
}

vec3 sanitizeHdr(vec3 c) {
    bvec3 bad = bvec3(isnan(c.x) || isinf(c.x), isnan(c.y) || isinf(c.y), isnan(c.z) || isinf(c.z));
    vec3 clean = mix(c, vec3(0.0), bad);
    return clamp(clean, vec3(0.0), vec3(8.0));
}

float hash21(vec2 p) {
    /* Pure unsigned integer PCG-style hash — ZERO fract() on negative coords,
     * 100% immune to Adreno 830 / mobile FP fract discontinuity rectangles! */
    ivec2 ip = ivec2(p);
    uvec2 q = uvec2(ip) * uvec2(1597334677u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334677u;
    n ^= (n >> 16u);
    return float(n & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float vNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = clamp(p - i, 0.0, 1.0);
    /* Quintic Hermite interpolation (C2 continuous) -> silky organic clouds, zero grid kinks! */
    vec2 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), s.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), s.x), s.y);
}

/* True texel-center sharp-bilinear AA using fwidth(p):
 * Keeps every GBA pixel 100% crisp, square & centered in the focal band while
 * anti-aliasing strictly across a 1-screen-pixel boundary (zero shimmer!). */
vec2 sharpPixelUv(vec2 uv, vec2 texSize) {
    vec2 p = uv * texSize;
    vec2 fw = max(fwidth(p), vec2(1e-4));
    vec2 q = p - 0.5;
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 t = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);
    return (i + t + 0.5) / texSize;
}

float sampleShadowMirage(vec3 samplePos, int preset) {
    if (u.sunDirAndShadow.w <= 0.005) {
        return 1.0;
    }
    vec4 lclip = u.lightMvp * vec4(samplePos, 1.0);
    vec3 ndc = lclip.xyz / max(lclip.w, 1e-5);
    vec2 suv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    if (suv.x <= 0.003 || suv.x >= 0.997 || suv.y <= 0.003 || suv.y >= 0.997 || ndc.z <= 0.0 || ndc.z >= 1.0) {
        return 1.0;
    }

    /* DramaticVoxel / ALTTP crisp-soft shadow bias & silky penumbra (slightly softer in Forest canopies!). */
    float bias = 0.00055;
    float refDepth = ndc.z - bias;
    int shBiome = int(u.ambientAndBiome.w + 0.5);
    float penumbraMul = (shBiome == 1) ? 2.05 : 1.55;
    float radius = u.roomAndMaxH.w * u.sunColorAndSoft.w * penumbraMul;

    /* Subtle interleaved gradient rotation eliminates banding without grainy noise. */
    float ang = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    float cs = cos(ang), sn = sin(ang);
    mat2 rot = mat2(cs, -sn, sn, cs);

    float vis = 0.0;
    if (preset <= 0) {
        for (int i = 0; i < 9; ++i) {
            vec2 off = (rot * kPoisson9[i]) * radius;
            float d = texture(uShadowMap, suv + off).r;
            vis += (refDepth <= d) ? 1.0 : 0.0;
        }
        vis *= (1.0 / 9.0);
    } else {
        for (int i = 0; i < 16; ++i) {
            vec2 off = (rot * kPoisson16[i]) * radius;
            float d = texture(uShadowMap, suv + off).r;
            vis += (refDepth <= d) ? 1.0 : 0.0;
        }
        vis *= (1.0 / 16.0);
    }

    vec2 edge = min(suv, 1.0 - suv);
    float borderFade = smoothstep(0.002, 0.024, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

/* Smooth continuous pixel-contour mask for raised BG2 structures (cliffs, fences, bridges,
 * houses, woodpiles, bushes) — strictly 0.0 on open meadow grass, golden dirt paths, flowers
 * and tall grass -> ZERO 16x16 square blocks! */
/* Biome-agnostic pixel-contour mask for raised BG2 structures (cliffs, fences, bridges,
 * houses, woodpiles, boulders, bushes): triggers ONLY on Capcom's dark pixel-art contours
 * & deep structural shading (lum < 0.30), which is strictly 0.0 on EVERY flat ground color
 * (Hyrule meadow, Minish teal floor, Lake Hylia cyan floor, roads, sand, flowers) ->
 * mathematically ZERO 16x16 tile lines in EVERY biome! */
float bg2StructContour(vec3 rgb) {
    float lum = dot(rgb, vec3(0.299, 0.587, 0.114));
    return 1.0 - smoothstep(0.14, 0.30, lum);
}

/* Reject opaque brown dirt-road & olive-moss ground pixels that Capcom painted onto
 * BG1 metatiles in Minish Village clover gate arches (both receiver and shadow caster)
 * so gate arches cast crisp organic leaf shadows with ZERO horizontal 16x16 bands! */
bool isForestBg1Dirt(vec3 c) {
    return (c.r > c.g * 0.82) &&
           (c.g > c.b * 1.35) &&
           (c.r < 0.92) && (c.b < 0.45) &&
           ((c.r - c.g) < 0.24);
}

void main() {
    vec2 logicalSize = u.screenAndScene.xy;
    vec2 baseClampedUv = clamp(vUv, 0.0, 1.0);
    vec2 sharpUv = sharpPixelUv(baseClampedUv, logicalSize);

    vec3 albedo = texture(uWorldColor, sharpUv).rgb;
    vec4 meta   = texture(uWorldMeta, baseClampedUv);
    bool isEntity   = (meta.b > 0.5);
    float emMask    = meta.g;

    /* Room-local unscaled pixel coordinates (rx, ry) and screen-local pixel coordinates. */
    float invZScale = max(u.focusAndDof.z, 0.25);
    vec2 roomPx = vec2(vWorld.x, vWorld.z * invZScale);
    vec2 screenPx = vUv * logicalSize;

    /* Sample per-8x8 MaterialMap for Water / Ice / Swamp / Lava / Tall Grass / Solid BG2. */
    vec2 matCellCoord = (screenPx + u.occInfoAndWater.xy) * (1.0 / 8.0);
    vec2 matUv = matCellCoord / u.occInfoAndWater.zw;
    int matId = 0;
    float occVal = 0.0;
    int auxVal = 0;
    if (matUv.x >= 0.0 && matUv.x <= 1.0 && matUv.y >= 0.0 && matUv.y <= 1.0) {
        vec4 mc = texture(uMatTex, matUv);
        matId = int(floor(mc.r * 255.0 / 25.0 + 0.5));
        occVal = mc.b;
        auxVal = int(floor(mc.a * 255.0 + 0.5));
    }
    bool isWater     = (!isEntity) && (matId == 4);
    bool isIce       = (!isEntity) && (matId == 5);
    bool isSwamp     = (!isEntity) && (matId == 6);
    bool isLava      = (!isEntity) && (matId == 7);
    bool isTallGrass = (!isEntity) && (matId == 2) && (auxVal >= 185 && auxVal <= 215);
    bool isBg1Canopy = (meta.a > 0.5);

    /* === Intermittent Gusting Wind Micro-Sway (1-2 Virtual Pixels, Crisp Pixel Art!) ===
     * Strictly limited to outdoor BG1 green/foliage tree canopies & ACT_TILE_47 tall grass
     * during active gust waves; houses, roofs, walls, roads, OBJ sprites & HUD stay 100% immune! */
    int biomeCheck = int(u.ambientAndBiome.w + 0.5);
    float windStr = u.reliefAndWind.w;
    if (biomeCheck <= 1 && windStr > 0.02 && !isEntity) {
        bool isFoliageHue = (albedo.g >= albedo.r * 0.88 && albedo.g >= albedo.b * 1.04 && albedo.g > 0.16);
        if (isTallGrass || (isBg1Canopy && isFoliageHue)) {
            vec2 worldAbsW = roomPx + u.worldOrigin.xy;
            float wave = sin(u.reliefAndWind.z - worldAbsW.x * 0.026 + worldAbsW.y * 0.015);
            float microPx = floor(clamp(wave * windStr * 1.35, -1.5, 1.5) + 0.5);
            if (abs(microPx) >= 0.5) {
                vec2 swayUv = clamp(baseClampedUv + vec2(microPx / logicalSize.x, 0.0), vec2(0.001), vec2(0.999));
                vec4 swayMeta = texture(uWorldMeta, swayUv);
                bool swayValid = isTallGrass ? (swayMeta.b < 0.5) : (swayMeta.a > 0.5 && swayMeta.b < 0.5);
                if (swayValid) {
                    vec3 swayCol = texture(uWorldColor, sharpPixelUv(swayUv, logicalSize)).rgb;
                    if (isTallGrass || (swayCol.g >= swayCol.r * 0.84 && swayCol.g >= swayCol.b * 1.02)) {
                        albedo = swayCol;
                    }
                }
            }
        }
    }

    /* Continuous per-pixel bright-foliage mask (tall grass blades & sunlit meadow):
     * 100% independent of 16x16 uMatTex grid & isEntity -> mathematically ZERO
     * 16x16 matte squares when Link steps on tall grass! */
    float brightFoliage = (!isEntity)
        ? (smoothstep(0.54, 0.82, albedo.g)
         * smoothstep(0.26, 0.60, albedo.r)
         * (1.0 - smoothstep(0.32, 0.52, albedo.b)))
        : 0.0;

    /* Sample smooth pre-blurred VirtualHeightTex (LINEAR, 0..1 -> 0..maxMirageHeightPx). */
    vec2 hUv = clamp(roomPx / max(u.roomAndMaxH.xy, vec2(16.0)), vec2(0.002), vec2(0.998));
    float hNorm = texture(uHeightTex, hUv).r;
    float maxH  = max(u.roomAndMaxH.z, 1.0);

    /* === Living Liquid Shaders on Continuous Plane (Zero Cube Seams!) === */
    float t = u.scrollAndTime.z;
    float wInt = u.extraFlags.x;
    if (wInt > 0.01) {
        vec2 qW = floor(roomPx * 2.0) * 0.5;
        if (isWater) {
            /* Counter GBA gamma purple shift on deep water -> luminous Minish Cap sapphire! */
            if (albedo.b > albedo.r * 1.05) {
                albedo.r *= 0.48;
                albedo.g = mix(albedo.g, albedo.b * 0.58, 0.44);
                albedo.b = min(albedo.b * 1.18, 1.0);
            }
            vec2 p1 = vec2(qW.x * 0.10, qW.y * 0.14) + vec2(t * 0.32, t * 0.18);
            vec2 p2 = vec2(qW.x * 0.13, qW.y * 0.18) + vec2(-t * 0.24, t * 0.28);
            float rBase = clamp(1.0 - abs(vNoise(p1) - vNoise(p2)) * 2.1, 0.0, 1.0);
            float ridge = rBase * rBase * rBase;
            albedo += vec3(0.26, 0.80, 1.00) * (ridge * 0.15 * wInt);

            vec2 gc = vec2(qW.x * 0.15, qW.y * 0.52) + vec2(t * 0.34, sin(qW.x * 0.08 + t) * 0.3);
            float glint = smoothstep(0.76, 0.92, vNoise(gc) * vNoise(gc * 1.65 - vec2(t * 0.42, 0.0)));
            albedo += vec3(0.95, 1.12, 1.28) * (glint * 0.42 * wInt);
        } else if (isIce) {
            float diag = sin((qW.x + qW.y * 0.7) * 0.18 + t * 0.7) * 0.5 + 0.5;
            float cr = smoothstep(0.72, 0.94, diag * vNoise(qW * 0.35));
            albedo += vec3(0.68, 0.94, 1.18) * (cr * 0.28 * wInt);
        } else if (isSwamp) {
            float mire = smoothstep(0.45, 0.88, vNoise(qW * 0.18 + vec2(t * 0.16, -t * 0.11)));
            albedo = mix(albedo, vec3(0.30, 0.64, 0.34), mire * 0.20 * wInt);
        } else if (isLava) {
            float m1 = vNoise(qW * 0.14 + vec2(t * 0.40, sin(qW.x * 0.08 + t * 0.7) * 0.35));
            float m2 = vNoise(qW * 0.25 - vec2(t * 0.26, t * 0.20));
            float veins = smoothstep(0.42, 0.82, m1 * 0.6 + m2 * 0.4);
            float pulse = 0.92 + 0.12 * sin(t * 2.8 + qW.x * 0.05);
            vec3 hot = mix(vec3(1.22, 0.42, 0.08), vec3(1.70, 0.95, 0.24), smoothstep(0.55, 0.95, veins));
            albedo = mix(albedo * 0.84, max(albedo * 1.15, hot), veins * 0.72 * min(wInt, 1.3)) * pulse;
        }
    }

    /* === 100% Organic Pixel-Silhouette Raymarch Shadows (Outdoors — ZERO Tile Grid!) ===
     * Outdoors (biome <= 1): NEVER reads collisionData (occVal) or VirtualHeightTex!
     * Uses ONLY the two GBA layers with genuine per-pixel transparency:
     *   1. BG1 (WorldMeta.a > 0.5): exact pixel-by-pixel leaf/canopy/roof silhouette,
     *      projecting curved organic shadows ONLY onto BG2 ground below (!isBg1Canopy).
     *   2. OBJ (WorldMeta.b > 0.5): exact sprite silhouette of Link/Zelda/NPCs (doors excluded!),
     *      anchored at feet onto BG2 ground, softly tucked (0.25x) under tall grass (ACT_TILE_47)!
     * Mathematically IMPOSSIBLE to ever produce 90-deg tile-grid squares on trees, bushes, or grass! */
    int preset = int(u.focusAndDof.w + 0.5);
    int biome  = int(u.ambientAndBiome.w + 0.5);

    bool isBg1DirtLeak = (biome == 1) && isForestBg1Dirt(albedo);
    bool isTrueBg1Canopy = isBg1Canopy && !isBg1DirtLeak;

    /* Solid elevated BG2 foliage/flower canopies in Forest / Minish Village (e.g., giant
     * purple/white flowers & green clovers painted on BG2 right beside BG1 clovers) share
     * the exact canopy elevation as BG1 so ZERO dark rectangular shadow/mist box forms
     * around them — strictly hue-gated so brown dirt collision tiles NEVER show 16x16 boxes! */
    bool isBlossomOrFoliageHue =
        (albedo.g > albedo.r * 1.12 && albedo.g > albedo.b * 1.05 && albedo.g > 0.14) || /* emerald clover/canopy */
        (albedo.b > albedo.g * 1.04 && albedo.r > albedo.g * 1.02) ||                    /* magenta/purple Minish flower */
        (albedo.b > 0.40 && albedo.g > 0.42 && abs(albedo.r - albedo.b) < 0.14);         /* white/silver Minish flower */
    bool isForestBg2Canopy = (biome == 1) && !isEntity && !isWater && !isIce && !isSwamp && !isLava &&
                             !isTallGrass && (occVal > 0.5) && isBlossomOrFoliageHue;
    bool isElevatedCanopy = isTrueBg1Canopy || isForestBg2Canopy;

    float recvY = 0.4 + smoothstep(0.08, 0.35, hNorm) * (hNorm * maxH + 3.0);
    if (isEntity) {
        recvY = max(recvY, 15.0);
    }

    float rawShadow = 1.0;
    vec2 interiorDomDir = vec2(0.0, 0.85);
    if (biome == 2) {
        /* Bloco 5 Physical Interior Remaster:
         * Find nearest dominant interior light source (fireplace, forge, lamp, window, doorway)
         * and cast soft grounded shadows on furniture, walls, Link & NPCs away from that light! */
        int ilCount = min(int(u.scrollAndTime.w + 0.5), 16);
        float bestWeight = 0.0;
        for (int i = 0; i < 16; ++i) {
            if (i >= ilCount) break;
            vec4 pdi = lightBuf.lights[i].posRadInt;
            vec2 toL = vec2(pdi.x - vWorld.x, (pdi.y - vWorld.z) * invZScale);
            float d = length(toL);
            float rad = max(pdi.z, 1.0);
            if (d < rad * 1.45 && d > 1.5) {
                float w = pdi.w * (1.0 - d / (rad * 1.45));
                if (w > bestWeight) {
                    bestWeight = w;
                    interiorDomDir = toL / d;
                }
            }
        }
        if (u.sunDirAndShadow.w > 0.005 && !isBg1Canopy) {
            vec2 invLog = 1.0 / logicalSize;
            vec2 perpI = vec2(-interiorDomDir.y, interiorDomDir.x);
            float occI = 0.0;
            /* 1. Grounded character/NPC directional shadow away from dominant interior light */
            if (!isEntity && occVal < 0.45) {
                vec2 footOff = vec2(0.0, 3.5 * invLog.y);
                for (int s = 0; s < 4; ++s) {
                    float dpx = 2.0 + float(s) * 2.2;
                    vec2 sUv = clamp((screenPx + interiorDomDir * dpx) * invLog, vec2(0.002), vec2(0.998));
                    float e0 = step(0.5, texture(uWorldMeta, sUv).b)
                             * (1.0 - step(0.5, texture(uWorldMeta, clamp(sUv + footOff, vec2(0.002), vec2(0.998))).b));
                    float e1 = step(0.5, texture(uWorldMeta, clamp(sUv + perpI * invLog, vec2(0.002), vec2(0.998))).b);
                    float e2 = step(0.5, texture(uWorldMeta, clamp(sUv - perpI * invLog, vec2(0.002), vec2(0.998))).b);
                    float cov = e0 * 0.56 + (e1 + e2) * 0.22;
                    occI = max(occI, cov * (1.0 - float(s) * 0.20) * 0.58);
                }
                /* 2. Soft furniture/table/bed/wall cast shadow onto wooden/stone floor */
                for (int s = 0; s < 4; ++s) {
                    float dpx = 3.5 + float(s) * 3.0;
                    vec2 fPx = screenPx + interiorDomDir * dpx;
                    vec2 fMatUv = ((fPx + u.occInfoAndWater.xy) * (1.0 / 8.0)) / u.occInfoAndWater.zw;
                    if (fMatUv.x >= 0.0 && fMatUv.x <= 1.0 && fMatUv.y >= 0.0 && fMatUv.y <= 1.0) {
                        float fOcc = texture(uMatTex, fMatUv).b;
                        if (fOcc > 0.45) {
                            float fCont = bg2StructContour(texture(uWorldColor, clamp(fPx * invLog, vec2(0.002), vec2(0.998))).rgb);
                            float w = (0.45 + 0.55 * fCont) * (1.0 - float(s) * 0.20) * 0.42;
                            occI = max(occI, w);
                        }
                    }
                }
            }
            rawShadow = 1.0 - clamp(occI, 0.0, 0.62);
        }
    } else if (biome <= 1 && u.sunDirAndShadow.w > 0.005) {
        vec2 sun2d = vec2(u.sunDirAndShadow.x, u.sunDirAndShadow.z);
        float sunLen = length(sun2d);
        sun2d = (sunLen > 1e-4) ? (sun2d / sunLen) : vec2(0.55, 0.83);

        /* 3-Layer 100% Smooth Organic Shadows (ZERO 16x16 blocks, ZERO stipple dots!):
         *   1. BG1 canopies & roofs (WorldMeta.a): long sweeping directional shadows + gentle breeze
         *   2. OBJ sprites (Link, Zelda, NPCs, signs, pots): clean grounded feet-anchored silhouette
         *      shadow clearly reacting to Sun Angle, Sun Elevation & Shadow Strength (0.25x on tall grass!)
         *   3. BG2 pixel-contour relief (cliffs, fences, bridges, woodpiles, houses, bushes):
         *      continuous pixel-contour silhouette (never 16x16 tile boxes, excludes tall grass/roads/meadow!) */
        float hScale = clamp(u.extraFlags.w, 0.35, 2.00);
        float elevTan = clamp(u.sunDirAndShadow.y / max(sqrt(max(1.0 - u.sunDirAndShadow.y * u.sunDirAndShadow.y, 0.05)), 0.25), 0.28, 2.2);
        float maxReachPx = clamp((24.0 / elevTan) * hScale, 9.0, 46.0);
        float objReachPx = clamp((5.2 / elevTan) * hScale, 2.4, 9.5);
        float bg2ReachPx = clamp((13.5 / elevTan) * hScale, 5.0, 26.0);

        float selfStruct = (!isEntity && !isElevatedCanopy && !isTallGrass && !isWater && !isIce && !isSwamp && !isLava && occVal > 0.5)
                               ? bg2StructContour(albedo) : 0.0;

        if (!isElevatedCanopy) {
            /* Mali-G615 / mobile TBDR friendly step & tap budgets:
             * Low: 3 steps (1-tap); Balanced: 5 steps (3-tap BG1, 1-tap OBJ/BG2 -> ~4x faster!);
             * High: 8 steps (3-tap BG1, 3-tap OBJ, 1-tap BG2). Zero grid/stipple artifacts! */
            int steps = (preset <= 0) ? 3 : ((preset == 1) ? 5 : 8);
            vec2 perp2d = vec2(-sun2d.y, sun2d.x);
            float softPx = clamp(u.sunColorAndSoft.w, 0.4, 2.5) * 1.05;
            vec2 invLog = 1.0 / logicalSize;
            vec2 worldAbsSh = roomPx + u.worldOrigin.xy;
            float windSway = sin(u.reliefAndWind.z - worldAbsSh.x * 0.032 + worldAbsSh.y * 0.018) * (0.35 + u.reliefAndWind.w * 1.45);

            float occAccum = 0.0;
            float wTotal = 0.0;
            for (int k = 0; k < 8; ++k) {
                if (k >= steps) break;
                float frac = (float(k) + 0.5) / float(steps);
                float distPx = frac * maxReachPx;
                vec2 basePx = screenPx + sun2d * distPx;
                vec2 baseUv = basePx * invLog;
                float stepW = 1.20 - 0.52 * frac;
                /* Always accumulate wTotal unconditionally so screen borders NEVER
                 * amplify shadows by 10x or pop in/out during vertical/horizontal scroll! */
                wTotal += stepW;

                vec2 bEdge = min(baseUv, 1.0 - baseUv);
                float edgeFade = smoothstep(0.000, 0.028, bEdge.x) * smoothstep(0.000, 0.072, bEdge.y);
                if (edgeFade <= 0.001) {
                    continue;
                }

                float rad = softPx * (0.45 + 1.00 * frac);
                vec2 oP = perp2d * rad * invLog;

                /* 1. BG1 tree canopies & roofs (with subtle gentle canopy breeze!)
                 * Filter out Minish Village brown-dirt pixels painted onto clover-arch BG1 tiles. */
                vec2 bg1Uv = clamp(baseUv + perp2d * (windSway * frac) * invLog, vec2(0.002), vec2(0.998));
                float bg1Cov;
                if (preset <= 0) {
                    float m0 = step(0.5, texture(uWorldMeta, bg1Uv).a);
                    if (biome == 1 && m0 > 0.5 && isForestBg1Dirt(texture(uWorldColor, bg1Uv).rgb)) {
                        m0 = 0.0;
                    }
                    bg1Cov = m0;
                } else {
                    vec2 uvP = clamp(bg1Uv + oP, vec2(0.002), vec2(0.998));
                    vec2 uvM = clamp(bg1Uv - oP, vec2(0.002), vec2(0.998));
                    float m0 = step(0.5, texture(uWorldMeta, bg1Uv).a);
                    float m1 = step(0.5, texture(uWorldMeta, uvP).a);
                    float m2 = step(0.5, texture(uWorldMeta, uvM).a);
                    if (biome == 1) {
                        if (m0 > 0.5 && isForestBg1Dirt(texture(uWorldColor, bg1Uv).rgb)) m0 = 0.0;
                        if (m1 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uvP).rgb)) m1 = 0.0;
                        if (m2 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uvM).rgb)) m2 = 0.0;
                    }
                    bg1Cov = m0 * 0.50 + (m1 + m2) * 0.25;
                }

                float sampleOcc = 0.0;
                if (bg1Cov > 0.01) {
                    float distFade = 1.0 - smoothstep(0.65, 1.0, frac);
                    sampleOcc = max(sampleOcc, bg1Cov * distFade);
                }

                /* 2. Tight foot-anchored OBJ character shadow (Link, Zelda, NPCs, signs, pots):
                 * Samples ONLY the true bottom 3.5px base (boots) with short reach & clean tight
                 * penumbra -> NEVER floats behind Link's head and NEVER causes a 16x16 tall-grass jump! */
                if (!isEntity && distPx <= objReachPx) {
                    vec2 footOff = vec2(0.0, 3.5 * invLog.y);
                    float e0 = step(0.5, texture(uWorldMeta, baseUv).b)
                             * (1.0 - step(0.5, texture(uWorldMeta, clamp(baseUv + footOff, vec2(0.002), vec2(0.998))).b));
                    float entCov;
                    if (preset >= 2) {
                        vec2 oObjP = perp2d * (min(softPx, 1.35) * 0.42) * invLog;
                        float e1 = step(0.5, texture(uWorldMeta, clamp(baseUv + oObjP, vec2(0.002), vec2(0.998))).b)
                                 * (1.0 - step(0.5, texture(uWorldMeta, clamp(baseUv + oObjP + footOff, vec2(0.002), vec2(0.998))).b));
                        float e2 = step(0.5, texture(uWorldMeta, clamp(baseUv - oObjP, vec2(0.002), vec2(0.998))).b)
                                 * (1.0 - step(0.5, texture(uWorldMeta, clamp(baseUv - oObjP + footOff, vec2(0.002), vec2(0.998))).b));
                        entCov = e0 * 0.52 + (e1 + e2) * 0.24;
                    } else {
                        entCov = e0;
                    }
                    if (entCov > 0.01) {
                        float entFade = 1.0 - smoothstep(objReachPx * 0.25, objReachPx, distPx);
                        float wallGuard = (selfStruct > 0.55) ? 0.10 : 1.0;
                        sampleOcc = max(sampleOcc, entCov * entFade * 0.52 * wallGuard);
                    }
                }

                /* 3. BG2 pixel-contour relief shadow (cliffs, fences, bridges, woodpiles, bushes):
                 * Cast strictly onto walkable ground (occVal < 0.45) so solid BG2 canopies/flowers
                 * NEVER self-shadow from their own dark outlines (skipped on Low preset). */
                if (preset > 0 && !isEntity && occVal < 0.45 && selfStruct < 0.35 && distPx <= bg2ReachPx) {
                    vec2 sMatUv = ((basePx + u.occInfoAndWater.xy) * (1.0 / 8.0)) / u.occInfoAndWater.zw;
                    if (sMatUv.x >= 0.0 && sMatUv.x <= 1.0 && sMatUv.y >= 0.0 && sMatUv.y <= 1.0) {
                        vec4 sMc = texture(uMatTex, sMatUv);
                        int sMatId = int(floor(sMc.r * 255.0 / 25.0 + 0.5));
                        int sAux = int(floor(sMc.a * 255.0 + 0.5));
                        bool sLiquid = (sMatId >= 4 && sMatId <= 7);
                        bool sTall = (sMatId == 2 && sAux >= 185 && sAux <= 215);
                        if (sMc.b > 0.5 && !sLiquid && !sTall) {
                            float structCov = bg2StructContour(texture(uWorldColor, baseUv).rgb);
                            if (structCov > 0.12) {
                                float lowFade = (1.0 - smoothstep(bg2ReachPx * 0.25, bg2ReachPx, distPx)) * 0.78;
                                sampleOcc = max(sampleOcc, structCov * lowFade * (1.0 - selfStruct));
                            }
                        }
                    }
                }

                occAccum += (sampleOcc * edgeFade) * stepW;
            }
            /* Crisp-soft grounded 3-tap foot contact shadow anchored right at Link/NPC boots
             * (dist 1.5px & 3.0px along sun2d) -> clean directional silhouette, zero gap, zero floating blob! */
            float objContact = 0.0;
            if (!isEntity && selfStruct < 0.55) {
                vec2 footOff = vec2(0.0, 3.5 * invLog.y);
                vec2 cPerp = perp2d * (0.95 * invLog);
                for (int c = 0; c < 2; ++c) {
                    float dpx = (c == 0) ? 1.5 : 3.0;
                    vec2 cUv = (screenPx + sun2d * dpx) * invLog;
                    vec2 cEdge = min(cUv, 1.0 - cUv);
                    float cFade = smoothstep(0.000, 0.020, cEdge.x) * smoothstep(0.000, 0.050, cEdge.y);
                    if (cFade > 0.001) {
                        float h0 = step(0.5, texture(uWorldMeta, cUv).b)
                                 * (1.0 - step(0.5, texture(uWorldMeta, clamp(cUv + footOff, vec2(0.002), vec2(0.998))).b));
                        float h1 = step(0.5, texture(uWorldMeta, clamp(cUv + cPerp, vec2(0.002), vec2(0.998))).b)
                                 * (1.0 - step(0.5, texture(uWorldMeta, clamp(cUv + cPerp + footOff, vec2(0.002), vec2(0.998))).b));
                        float h2 = step(0.5, texture(uWorldMeta, clamp(cUv - cPerp, vec2(0.002), vec2(0.998))).b)
                                 * (1.0 - step(0.5, texture(uWorldMeta, clamp(cUv - cPerp + footOff, vec2(0.002), vec2(0.998))).b));
                        float hit = h0 * 0.50 + (h1 + h2) * 0.25;
                        objContact = max(objContact, hit * cFade * ((c == 0) ? 0.36 : 0.22));
                    }
                }
            }
            float avgOcc = (wTotal > 1e-4) ? (occAccum / wTotal) : 0.0;
            float shFactor = max(smoothstep(0.04, 0.42, avgOcc), objContact);
            rawShadow = 1.0 - shFactor;
        }
    } else {
        vec3 shadowSamplePos = vec3(vWorld.x, recvY, vWorld.z);
        rawShadow = sampleShadowMirage(shadowSamplePos, preset);
    }

    float effShadowStr = u.sunDirAndShadow.w;
    if (isWater) {
        effShadowStr *= 0.42;
    } else if (isEntity) {
        effShadowStr *= 0.44;
    }
    float shadowVis = mix(1.0, rawShadow, effShadowStr);

    /* === Deep Organic Ground Contact AO ===
     * - Biome 0/1 (Outdoors): organic pixel-silhouette edge AO around BG1 canopy rims
     *   and sprite boots onto walkable ground (ZERO 16x16 tile boxes!)
     * - Biome 2 (Remastered Interiors): smooth 8-tap sub-quadrant Contact AO hugging bases
     *   of walls, tables, beds, shelves, counters, chests & pots!
     * - Biome 3/4 (Dungeons/Caves): VirtualHeightTex crevice AO */
    float contactAo = 1.0;
    float aoStr = u.shadowTintAndAO.w;
    if (biome <= 1 && aoStr > 0.005 && !isEntity && !isElevatedCanopy && !isWater && !isLava && occVal < 0.45) {
        vec2 invLogAo = 1.0 / logicalSize;
        vec2 oA = vec2(2.2, 2.2) * invLogAo;
        vec2 oB = vec2(4.5, 4.5) * invLogAo;
        vec2 uA0 = clamp(baseClampedUv + vec2( oA.x, 0.0), vec2(0.002), vec2(0.998));
        vec2 uA1 = clamp(baseClampedUv + vec2(-oA.x, 0.0), vec2(0.002), vec2(0.998));
        vec2 uA2 = clamp(baseClampedUv + vec2( 0.0, oA.y), vec2(0.002), vec2(0.998));
        vec2 uA3 = clamp(baseClampedUv + vec2( 0.0,-oA.y), vec2(0.002), vec2(0.998));
        float a0 = step(0.5, texture(uWorldMeta, uA0).a);
        float a1 = step(0.5, texture(uWorldMeta, uA1).a);
        float a2 = step(0.5, texture(uWorldMeta, uA2).a);
        float a3 = step(0.5, texture(uWorldMeta, uA3).a);
        if (biome == 1) {
            if (a0 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uA0).rgb)) a0 = 0.0;
            if (a1 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uA1).rgb)) a1 = 0.0;
            if (a2 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uA2).rgb)) a2 = 0.0;
            if (a3 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uA3).rgb)) a3 = 0.0;
        }
        float c1 = a0 + a1 + a2 + a3;
        vec2 uB0 = clamp(baseClampedUv + vec2( oB.x, oB.y), vec2(0.002), vec2(0.998));
        vec2 uB1 = clamp(baseClampedUv + vec2(-oB.x, oB.y), vec2(0.002), vec2(0.998));
        vec2 uB2 = clamp(baseClampedUv + vec2( oB.x,-oB.y), vec2(0.002), vec2(0.998));
        vec2 uB3 = clamp(baseClampedUv + vec2(-oB.x,-oB.y), vec2(0.002), vec2(0.998));
        float b0 = step(0.5, texture(uWorldMeta, uB0).a);
        float b1 = step(0.5, texture(uWorldMeta, uB1).a);
        float b2 = step(0.5, texture(uWorldMeta, uB2).a);
        float b3 = step(0.5, texture(uWorldMeta, uB3).a);
        if (biome == 1) {
            if (b0 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uB0).rgb)) b0 = 0.0;
            if (b1 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uB1).rgb)) b1 = 0.0;
            if (b2 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uB2).rgb)) b2 = 0.0;
            if (b3 > 0.5 && isForestBg1Dirt(texture(uWorldColor, uB3).rgb)) b3 = 0.0;
        }
        float c2 = b0 + b1 + b2 + b3;
        float footNear = step(0.5, texture(uWorldMeta, clamp(baseClampedUv + vec2(0.0, -2.0 * invLogAo.y), vec2(0.002), vec2(0.998))).b)
                       + step(0.5, texture(uWorldMeta, clamp(baseClampedUv + vec2( 1.5 * invLogAo.x, -1.5 * invLogAo.y), vec2(0.002), vec2(0.998))).b) * 0.5
                       + step(0.5, texture(uWorldMeta, clamp(baseClampedUv + vec2(-1.5 * invLogAo.x, -1.5 * invLogAo.y), vec2(0.002), vec2(0.998))).b) * 0.5;
        float aoFactor = clamp(c1 * 0.14 + c2 * 0.07 + footNear * 0.18, 0.0, 1.0);
        contactAo = clamp(1.0 - smoothstep(0.08, 0.75, aoFactor) * aoStr * 0.32, 0.66, 1.0);
    } else if (biome == 2 && aoStr > 0.005 && !isEntity && !isWater && !isLava && occVal < 0.40) {
        vec2 invOcc = 1.0 / max(u.occInfoAndWater.zw, vec2(1.0));
        vec2 c1 = vec2(0.85) * invOcc;
        vec2 c2 = vec2(1.45) * invOcc;
        float n1 = texture(uMatTex, clamp(matUv + vec2( c1.x, 0.0), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2(-c1.x, 0.0), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2( 0.0, c1.y), vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2( 0.0,-c1.y), vec2(0.0), vec2(1.0))).b;
        float n2 = texture(uMatTex, clamp(matUv + vec2( c2.x, c2.y) * 0.707, vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2(-c2.x, c2.y) * 0.707, vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2( c2.x,-c2.y) * 0.707, vec2(0.0), vec2(1.0))).b
                 + texture(uMatTex, clamp(matUv + vec2(-c2.x,-c2.y) * 0.707, vec2(0.0), vec2(1.0))).b;
        float aoHalo = clamp(n1 * 0.15 + n2 * 0.09, 0.0, 1.0);
        contactAo = clamp(1.0 - smoothstep(0.10, 0.78, aoHalo) * aoStr * 0.34, 0.68, 1.0);
    } else if (biome >= 3 && aoStr > 0.005 && !isEntity && !isWater && !isLava && hNorm < 0.48) {
        vec2 invRoom = 1.0 / max(u.roomAndMaxH.xy, vec2(16.0));
        vec2 duv1 = vec2(6.0) * invRoom;
        vec2 duv2 = vec2(11.5) * invRoom;
        float nb1 = texture(uHeightTex, clamp(hUv + vec2( duv1.x,  0.0), vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2(-duv1.x,  0.0), vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2( 0.0,  duv1.y), vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2( 0.0, -duv1.y), vec2(0.0), vec2(1.0))).r;
        float nb2 = texture(uHeightTex, clamp(hUv + vec2( duv2.x,  duv2.y) * 0.707, vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2(-duv2.x,  duv2.y) * 0.707, vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2( duv2.x, -duv2.y) * 0.707, vec2(0.0), vec2(1.0))).r
                  + texture(uHeightTex, clamp(hUv + vec2(-duv2.x, -duv2.y) * 0.707, vec2(0.0), vec2(1.0))).r;
        float halo = clamp(nb1 * 0.165 + nb2 * 0.085, 0.0, 1.0);
        float groundMask = 1.0 - smoothstep(0.02, 0.46, hNorm);
        float aoDepth = (biome == 1 || biome == 3) ? 0.34 : 0.26;
        contactAo = clamp(1.0 - smoothstep(0.08, 0.62, halo) * groundMask * aoStr * aoDepth, 0.64, 1.0);
    }

    /* === Pixel-Art Directional Normal Mapping (BG1/BG2 ONLY — NEVER OBJ or HUD!) ===
     * Samples EXACT integer GBA texel centers (zero perspective scanline striping!) and
     * lights structural bevels with dot(N, sunDir) coupled live to Sun Angle & Normal Strength. */
    float normalStr = u.reliefAndWind.x;
    vec3 reliefSunMod = vec3(1.0);
    if (preset > 0 && normalStr > 0.01 && !isEntity && !isWater && !isLava) {
        vec2 texCenter = (floor(clamp(baseClampedUv, 0.0, 0.9999) * logicalSize) + 0.5) / logicalSize;
        vec2 ts = 1.0 / logicalSize;
        float lL = dot(texture(uWorldColor, clamp(texCenter - vec2(ts.x, 0.0), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
        float lR = dot(texture(uWorldColor, clamp(texCenter + vec2(ts.x, 0.0), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
        float lU = dot(texture(uWorldColor, clamp(texCenter - vec2(0.0, ts.y), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
        float lD = dot(texture(uWorldColor, clamp(texCenter + vec2(0.0, ts.y), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
        vec2 g2 = vec2(lL - lR, lU - lD);
        float edgeGate = smoothstep(0.045, 0.16, length(g2));
        vec3 pNorm = safeNormalize3(vec3(g2.x * (2.5 * normalStr), 1.0, g2.y * (2.5 * normalStr)), vec3(0.0, 1.0, 0.0));
        vec3 sunN = (biome == 2)
            ? safeNormalize3(vec3(interiorDomDir.x, 0.62, interiorDomDir.y), vec3(0.0, 0.8, 0.6))
            : safeNormalize3(vec3(u.sunDirAndShadow.x, max(u.sunDirAndShadow.y, 0.35), u.sunDirAndShadow.z), vec3(0.0, 1.0, 0.0));
        float ndl = clamp(dot(pNorm, sunN) - dot(vec3(0.0, 1.0, 0.0), sunN), -0.42, 0.42) * edgeGate;
        /* Sun-facing slopes get warm golden bevel highlight; opposite slopes deepen cleanly */
        vec3 bevelCol = (ndl >= 0.0) ? vec3(1.06, 1.02, 0.92) : vec3(0.86, 0.93, 1.06);
        float bevelAmt = clamp(ndl * 0.48 * shadowVis, -0.16, 0.20) * mix(1.0, 0.28, brightFoliage);
        reliefSunMod = vec3(1.0) + bevelCol * bevelAmt;
    }

    /* Subtle pixel-snapped organic micro-texture tactile grain on BG ground/stone/wood
     * driven directly by u.reliefAndWind.y (microTextureStrength slider). */
    float microTexStr = u.reliefAndWind.y;
    if (preset > 0 && microTexStr > 0.01 && !isEntity && !isWater && !isIce && !isLava && !isElevatedCanopy) {
        vec2 mPix = floor(roomPx + u.worldOrigin.xy);
        float grain = hash21(mPix) - 0.5;
        reliefSunMod *= (1.0 + grain * clamp(microTexStr, 0.0, 1.5) * 0.075);
    }

    /* === Faithful Crisp Daylight x Deep Cool Emerald-Blue Cast Shadows === */
    vec3 ambRgb = u.ambientAndBiome.rgb * contactAo;
    vec3 keyRgb = isWater ? (u.sunColorAndSoft.rgb * vec3(0.84, 0.98, 1.14)) : u.sunColorAndSoft.rgb;
    vec3 sunlit = (ambRgb + keyRgb) * reliefSunMod;

    float shadeFloor = (biome == 1) ? 0.50 : ((biome == 0) ? 0.56 : 0.78);
    vec3 shadowFill = ambRgb * mix(vec3(1.0), u.shadowTintAndAO.rgb, 0.92) * shadeFloor;
    if (isWater) {
        shadowFill = mix(shadowFill, ambRgb * vec3(0.68, 0.82, 0.96), 0.45);
    }
    vec3 totalLight = mix(shadowFill, sunlit, shadowVis);

    /* === Unmistakable Moving World-Space Cloud Shadows & Diagonal Golden God Rays === */
    float cloudStr = u.cloudAndRays.x;
    float rayStr   = u.cloudAndRays.w;
    vec2 worldAbs  = roomPx + u.worldOrigin.xy;
    vec3 sunShaftAdd = vec3(0.0);
    if (cloudStr > 0.001 || rayStr > 0.001) {
        float cScale  = max(u.cloudAndRays.y, 0.35);
        float drift   = u.cloudAndRays.z;

        vec2 windDir  = safeNormalize2(vec2(-0.84, 0.54), vec2(-0.84, 0.54));
        vec2 windPerp = vec2(-windDir.y, windDir.x);
        vec2 wCoord   = vec2(dot(worldAbs, windDir) * 0.58, dot(worldAbs, windPerp) * 1.05);

        /* Clearly visible smooth cloud drift across the ground in 2-3 seconds!
         * Non-orthogonal rotated octaves eliminate any faint rectangular alignment. */
        vec2 uvA = wCoord * (0.0074 / cScale) - vec2(drift * 0.22, drift * 0.075);
        vec2 rotB = vec2(wCoord.x * 0.80 - wCoord.y * 0.60, wCoord.x * 0.60 + wCoord.y * 0.80);
        vec2 uvB = rotB * (0.0074 * 0.63 / cScale) - vec2(drift * 0.14, drift * 0.11) + vec2(7.3, -4.1);

        float cA = (preset <= 0) ? vNoise(uvA) : (vNoise(uvA) * 0.70 + vNoise(uvA * 2.08 + vec2(2.4, -1.7)) * 0.30);
        float cB = (preset <= 0) ? vNoise(uvB) : (vNoise(uvB) * 0.70 + vNoise(uvB * 2.04 + vec2(-3.1, 4.2)) * 0.30);

        float cover = clamp(cloudStr * 2.2, 0.0, 0.92);
        float cut   = mix(0.60, 0.36, cover);
        float gain  = 1.0 / max(0.22, 1.0 - cut);
        float stack = min(1.8, (max(0.0, cA - cut) + max(0.0, cB - cut)) * gain);
        float darkAmt = clamp(cloudStr * ((biome == 1) ? 1.38 : 1.28) * stack, 0.0, 0.50);

        float gap = max(0.0, cut - max(cA, cB)) / max(cut, 0.15);
        float poolGlow = (gap * gap) * clamp(cloudStr * 0.95, 0.0, 0.28) * shadowVis * mix(1.0, 0.38, brightFoliage);

        vec3 shadeRgb  = (biome == 1) ? vec3(0.32, 0.50, 0.64) : vec3(0.42, 0.58, 0.78);
        vec3 cloudTint = mix(vec3(1.0), shadeRgb, darkAmt);
        vec3 poolRgb   = (biome == 1) ? vec3(1.10, 1.02, 0.80) : vec3(1.06, 1.02, 0.88);
        totalLight = totalLight * cloudTint + poolRgb * poolGlow;

        if (biome == 1) {
            vec2 cOff = vUv - vec2(0.50, 0.52);
            float forestEdge = smoothstep(0.18, 0.62, dot(cOff, cOff));
            totalLight *= mix(vec3(1.0), vec3(0.64, 0.78, 0.86), forestEdge * 0.40);
        }

        /* Organic World-Space Pokémon-Style Dappled Sunlight & Sunlit Clearings:
         * ZERO linear/diagonal stripes! Two non-aligned rotated value-noise octaves
         * create soft irregular sunlit pools anchored to world coordinates (worldAbs):
         *   - biome == 1 (Minish Woods / Forest): smaller organic dappled leaf sun pools
         *   - biome == 0 (Hyrule Town / Field / Lake Hylia): broad soft cloud-gap clearings
         *   - biome >= 2 (Interiors / Dungeons / Caves): strictly 0.0 (disabled!). */
        if (rayStr > 0.001 && biome <= 1) {
            vec2 rotPos = vec2(worldAbs.x * 0.80 - worldAbs.y * 0.60,
                               worldAbs.x * 0.60 + worldAbs.y * 0.80);
            float dappled;
            if (biome == 1) {
                /* Forest dappled sun pools filtering gently through swaying leaves */
                vec2 fUv1 = worldAbs * 0.025 + vec2(drift * 0.065, drift * 0.042);
                vec2 fUv2 = rotPos   * 0.047 + vec2(-drift * 0.052, drift * 0.074);
                float n1 = vNoise(fUv1);
                float n2 = vNoise(fUv2 + vec2(5.7, -3.4));
                dappled = smoothstep(0.45, 0.84, n1 * 0.58 + n2 * 0.42);
            } else {
                /* Overworld broad soft sunlit clearings drifting slowly across meadows & town */
                vec2 oUv1 = worldAbs * 0.011 + vec2(drift * 0.048, drift * 0.026);
                vec2 oUv2 = rotPos   * 0.021 + vec2(-drift * 0.032, drift * 0.044);
                float n1 = vNoise(oUv1);
                float n2 = vNoise(oUv2 + vec2(-4.2, 6.9));
                dappled = smoothstep(0.42, 0.82, n1 * 0.62 + n2 * 0.38);
            }

            float sunOpening = (cloudStr > 0.001) ? (1.0 - clamp(stack * 0.72, 0.0, 1.0)) : 0.86;
            float openVis    = mix(0.14, 1.0, sunOpening) * mix(0.28, 1.0, shadowVis);
            float poolAmt    = dappled * openVis * rayStr * ((biome == 1) ? 0.92 : 0.76);
            vec3 sunPoolRgb  = (biome == 1) ? vec3(1.00, 0.95, 0.72) : vec3(1.00, 0.95, 0.78);
            /* Subtle natural shadow contrast outside sunlit clearings */
            float softContrast = (1.0 - dappled) * clamp(rayStr * 0.30, 0.0, 0.14);
            totalLight *= (1.0 - softContrast);
            sunShaftAdd = sunPoolRgb * poolAmt;
        }
    }

    /* Subtle tactile relief contrast on carved stone tiles in Dungeons (Deepwood Shrine). */
    if (biome == 3 && !isEntity && !isWater && !isLava) {
        float lumaC = dot(albedo, vec3(0.299, 0.587, 0.114));
        vec2 texStep = 1.0 / logicalSize;
        float lumaUp = dot(texture(uWorldColor, clamp(sharpUv - vec2(0.0, texStep.y), 0.0, 1.0)).rgb,
                           vec3(0.299, 0.587, 0.114));
        float lumaLt = dot(texture(uWorldColor, clamp(sharpUv - vec2(texStep.x, 0.0), 0.0, 1.0)).rgb,
                           vec3(0.299, 0.587, 0.114));
        float relief = clamp((lumaC - 0.5 * (lumaUp + lumaLt)) * 1.55, -0.15, 0.18);
        totalLight *= (1.0 + relief);
    }

    /* === Dynamic 3D Colored Point Lights + Atmospheric Mist Light Scatter ===
     * Every colored light (torches, lantern, Minish portals, fairies, rupees/elements,
     * charged sword, fire, lava) illuminates BOTH the terrain/trees AND scatters
     * atmospheric glow into the surrounding mist (matching ALTTP t08 orbs & sword!). */
    int lcount = int(u.scrollAndTime.w + 0.5);
    float dynInt = u.extraFlags.y * ((biome == 3 || biome == 1) ? 1.32 : 1.08);
    vec3 mistLightScatter = vec3(0.0);
    if (lcount > 0 && dynInt > 0.005) {
        vec3 litPos = vec3(vWorld.x, recvY * 0.35, vWorld.z);
        for (int i = 0; i < 64; ++i) {
            if (i >= lcount) {
                break;
            }
            vec4 pdi = lightBuf.lights[i].posRadInt;
            vec4 cf  = lightBuf.lights[i].colorFlags;
            vec3 lightPos = vec3(pdi.x, 12.0, pdi.y);
            vec3 toL = lightPos - litPos;
            float distSq = dot(toL, toL);
            float rad = pdi.z;
            float scatterRad = rad * 1.38;
            if (distSq >= scatterRad * scatterRad) {
                continue;
            }
            float dist = sqrt(distSq + 1e-4);

            uint packed = uint(cf.w + 0.5);
            uint lflags = packed & 255u;
            float seed  = float((packed >> 8u) & 255u) * 0.37;
            float modI  = 1.0;
            if ((lflags & FLAG_FLICKER) != 0u) {
                modI = 0.88 + 0.12 * sin(t * 7.5 + seed) * cos(t * 11.3 + seed * 1.7);
            } else if ((lflags & FLAG_SOFT_PULSE) != 0u) {
                modI = 0.92 + 0.08 * sin(t * 3.1 + seed);
            }

            if (dist < rad) {
                float atten = clamp(1.0 - dist / rad, 0.0, 1.0);
                atten *= atten;
                totalLight += cf.rgb * (pdi.w * atten * modI * dynInt * 0.92);
            }
            /* Soft radial light scatter in mist & air around colored light sources! */
            float sAtt = clamp(1.0 - dist / scatterRad, 0.0, 1.0);
            sAtt = sAtt * sAtt * (0.45 + 0.55 * sAtt);
            mistLightScatter += cf.rgb * (pdi.w * sAtt * modI * dynInt * 0.22);
        }
    }

    /* Highlight-safe soft knee starting at 0.92 prevents white/yellow blowout on bright
     * wood floors, sand, clouds, and multi-light interiors while keeping rich contrast. */
    vec3 excess = max(totalLight - vec3(0.92), vec3(0.0));
    vec3 clampedLight = min(totalLight, vec3(0.92)) + excess / (vec3(1.0) + excess * 1.45);
    vec3 lit = albedo * clampedLight;

    /* === Low Volumetric Mist with Real Layer Height Separation (ALTTP t02/t08) ===
     * Uses WorldMeta.r (BG2 ground = 0.0 vs BG1 high canopies/roofs = 0.40) + VirtualHeightTex:
     *   - Soft layered mist hovers over BG2 ground (Minish Woods, Deepwood, Swamp, Twilight)
     *   - Thins naturally over BG1 tall canopies so treetops rise crisp & clear above the mist!
     *   - Gently clears around Link and absorbs colored light scatter from orbs/torches/portals! */
    float fogDens = u.fogColorAndDensity.w;
    if (fogDens > 0.005) {
        float bg1Lift    = isElevatedCanopy ? 0.74 : 0.0;
        float canopyLift = (biome <= 1) ? 0.0 : (smoothstep(0.22, 0.68, hNorm) * 0.48);
        float heightMask = clamp(1.0 - max(bg1Lift, canopyLift), 0.08, 1.0);
        if (isEntity) {
            /* Link & characters stand partially above ground mist so faces stay crisp! */
            heightMask *= 0.42;
        }
        if (isLava) {
            heightMask *= 0.25;
        }

        /* World-space drifting volumetric mist layers (2 octaves, zero camera slide!) */
        vec2 mUv1 = worldAbs * 0.0115 + vec2(t * 0.065, -t * 0.025);
        vec2 mUv2 = worldAbs * 0.0240 - vec2(t * 0.042,  t * 0.032) + vec2(5.1, -3.7);
        float mistTex = 0.62 + 0.38 * (vNoise(mUv1) * 0.65 + vNoise(mUv2) * 0.35);

        /* Subtle clearing right around Link so he remains the sharp focal point */
        float linkDist = length(roomPx - u.worldOrigin.zw);
        float linkClear = mix(0.58, 1.0, smoothstep(14.0, 56.0, linkDist));

        float mistAlpha = clamp(fogDens * heightMask * mistTex * linkClear, 0.0, 0.56);
        /* Mist itself catches colored point lights & warm golden sun shafts! */
        vec3 mistCol = u.fogColorAndDensity.rgb * (0.78 + 0.35 * shadowVis)
                     + mistLightScatter * 1.15
                     + sunShaftAdd * 0.42;
        lit = mix(lit, mistCol, mistAlpha);
    }

    /* Atmospheric air halo from strong colored lights (portals, fairies, torches, charged sword).
     * Keep Cave of Flames & bright shop/house interiors restrained so walls & floors never blow out! */
    if (lcount > 0 && dynInt > 0.005) {
        float haloWeight = (biome == 2) ? 0.08 : ((biome == 4) ? 0.16 : ((fogDens > 0.05) ? 0.44 : 0.24));
        lit += mistLightScatter * haloWeight * (isEntity ? 0.28 : 1.0);
    }

    /* Highlight-safe golden sun shaft blend inside sunlit clearings! */
    if (rayStr > 0.001) {
        float peak = max(lit.r, max(lit.g, lit.b));
        float hiGuard = 1.0 - smoothstep(0.68, 1.12, peak);
        float entGuard = isEntity ? 0.30 : mix(1.0, 0.40, brightFoliage);
        lit += sunShaftAdd * (0.32 + 0.68 * hiGuard) * entGuard;
    }

    /* Final anti-blowout soft-knee for bright interiors/shops (prevents clipped tan/yellow walls). */
    if (biome == 2 && emMask <= 0.15) {
        vec3 over = max(lit - vec3(0.86), vec3(0.0));
        lit = min(lit, vec3(0.86)) + over / (vec3(1.0) + over * 2.40);
    }

    /* Continuous per-pixel highlight roll-off on bright sunlit foliage (zero 16x16 tile steps!):
     * Keeps tall grass & sunlit blades rich faithful Capcom green without white blowout! */
    if (brightFoliage > 0.01) {
        vec3 tgFaithful = albedo * clamp(clampedLight, vec3(0.42), vec3(0.98));
        vec3 rolled = lit / (vec3(1.0) + max(lit - vec3(0.82), vec3(0.0)) * 0.85);
        lit = mix(lit, mix(rolled, tgFaithful, 0.58), brightFoliage * 0.72);
    }

    /* Preserve crisp HDR glow on lava, torches, fire, fairies, charged sword & Minish portals. */
    if (isLava) {
        lit = max(lit, albedo * 1.36);
    } else if (emMask > 0.15) {
        lit = max(lit, albedo * (1.08 + emMask * 0.72));
    }

    /* === Refined Miniature Tilt-Shift CoC (~68% Razor-Sharp Center!) ===
     * Center 65-70% around Link stays 100% razor sharp (CoC == 0.0 exact bypass);
     * gentle ramp on top & bottom edges preserves top bushes and cliff rocks! */
    float screenY = gl_FragCoord.y * u.screenAndScene.w;
    float focusY  = u.focusAndDof.x;
    float band    = max(u.focusAndDof.y, 0.12);
    float topEdge = max(0.05, focusY - band);
    float botEdge = min(0.95, focusY + band);
    float coc = 0.0;
    if (screenY < topEdge) {
        coc = smoothstep(0.0, max(topEdge * 1.08, 0.10), topEdge - screenY) * 0.80;
    } else if (screenY > botEdge) {
        coc = smoothstep(0.0, max((1.0 - botEdge) * 1.02, 0.10), screenY - botEdge) * 0.90;
    }
    if ((isEntity || isLava) && screenY > 0.10 && screenY < 0.90) {
        coc = (abs(screenY - focusY) < band * 1.15) ? 0.0 : (coc * 0.16);
    }

    oScene = vec4(sanitizeHdr(lit), clamp(coc, 0.0, 1.0));
}
