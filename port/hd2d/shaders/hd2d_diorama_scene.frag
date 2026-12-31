// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_scene.frag — Pass B: 2.5D Diorama Lit Scene (RGBA16F).
 *
 * Renders:
 *   - Crisp nearest-neighbor live GBA pixel art (VRAM + Maps + Palette)
 *   - 3D Directional Shadow Map with smooth PCF (5-tap Low / 9-tap Med+High)
 *     and cool slate-blue shadow fill (matching DOCS/refs/diorama/)
 *   - High-key sunlit directional lighting + 3D face shading + wall-base AO
 *   - Up to 64 dynamic 3D point lights in Interiors / Dungeons / Cave of Flames
 *   - Living 3D Water, Ice, Swamp & incandescent Lava on ground plane tiles
 *   - Wall-fade Bayer dither when walls block the sightline to Link / enemies
 *   - Depth/focus-plane Tilt-Shift Circle of Confusion (CoC) packed into oScene.a
 *     (zero depth-texture sampling needed on mobile Vulkan 1.1 GPUs!)
 */

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uvec4 vParams;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec3 vNormal;
layout(location = 4) in vec4 vLightClip;

layout(location = 0) out vec4 oScene; /* RGB = HDR lit color, A = Tilt-Shift CoC [0..1] */

layout(set = 2, binding = 0) uniform usampler2D uVram;      // 256 x 384 R8_UINT
layout(set = 2, binding = 1) uniform usampler2D uMaps;      // 128 x 256 R16_UINT
layout(set = 2, binding = 2) uniform sampler2D uPal;        // 512 x 1 RGBA8
layout(set = 2, binding = 3) uniform sampler2D uBgAux;      // viewW x 480 RGBA8 (BG3 backdrop / fg)
layout(set = 2, binding = 4) uniform sampler2D uMask;       // 256 x 256 R8 prop cutout atlas
layout(set = 2, binding = 5) uniform sampler2D uShadowMap;  // 1024/2048 depth map
layout(set = 2, binding = 6) uniform sampler2D uOccluderTex;// 52 x 24 R8 bilinear Contact AO

#define FADE_MAX_ACTORS 16
layout(set = 3, binding = 0, std140) uniform DioramaSceneUbo {
    vec4 camAndFade;         /* xyz = camEye, w = wallFadeOn (0/1) */
    vec4 fadeParams;         /* x = keep (0.2), y = radius (20), z = feather (14), w = aimH (12) */
    vec4 sunDirAndElev;      /* xyz = normalized dir TO sun, w = shadowStrength (0..1) */
    vec4 sunColorAndShadow;  /* rgb = sun key color, w = shadowSoftness */
    vec4 ambientAndBiome;    /* rgb = ambient color, w = biome (0..4) */
    vec4 shadowTintAndAO;    /* rgb = cool shadow tint, w = contactAoStrength */
    vec4 focusAndDof;        /* x = focusWorldZ (Link Z), y = focusBandPx, z = dofFarRangePx, w = preset (0/1/2) */
    vec4 scrollAndTime;      /* xy = scrollLocalPx (for occTex), z = timeSec, w = lightCount */
    vec4 occInfoAndWater;    /* xy = occOffsetPx, z = occW (52), w = occH (24) */
    vec4 extraFlags;         /* x = waterIntensity, y = shadowMapInvSize, z = dynLightInt, w = actorCount */
    vec4 actors[FADE_MAX_ACTORS]; /* xyz = feet world pos, w = unused */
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
    ivec2 ip = ivec2(p);
    uvec2 q = uvec2(ip) * uvec2(1597334677u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334677u;
    n ^= (n >> 16u);
    return float(n & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float vNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = clamp(p - i, 0.0, 1.0);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), s.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), s.x), s.y);
}

uint vram8(uint a) {
    return texelFetch(uVram, ivec2(int(a & 255u), int((a >> 8) % 384u)), 0).r;
}

uint bgTexel(uint entry, uint charBase, bool bpp8, uint px, uint py) {
    uint tile = entry & 0x3FFu;
    if ((entry & 0x400u) != 0u) px = 7u - px;
    if ((entry & 0x800u) != 0u) py = 7u - py;
    if (bpp8) {
        return vram8(charBase + tile * 64u + py * 8u + px);
    }
    uint b = vram8(charBase + tile * 32u + py * 4u + (px >> 1));
    uint ci = (px & 1u) != 0u ? (b >> 4) : (b & 15u);
    return ci == 0u ? 0u : (entry >> 12) * 16u + ci;
}

float bayer2(vec2 a) { a = floor(a); return fract(dot(a, vec2(0.5, a.y * 0.75))); }
float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }

float fadeKeep() {
    if (u.camAndFade.w < 0.5) {
        return 1.0;
    }
    int acount = int(u.extraFlags.w + 0.5);
    float w = 0.0;
    for (int i = 0; i < FADE_MAX_ACTORS; ++i) {
        if (i >= acount) {
            break;
        }
        vec3 feet = u.actors[i].xyz;
        /* Only fade walls strictly in front of the actor toward the camera (never beside/behind). */
        if (vWorld.y <= feet.y + 3.0 || vWorld.z <= feet.z + 3.5) {
            continue;
        }
        vec3 a = feet + vec3(0.0, 8.0, 0.0) - u.camAndFade.xyz;
        float L2 = dot(a, a);
        if (L2 <= 1e-4) {
            continue;
        }
        float t = dot(vWorld - u.camAndFade.xyz, a) / L2;
        if (t <= 0.0 || t >= 1.0) {
            continue;
        }
        float d = length(vWorld - (u.camAndFade.xyz + a * t));
        w = max(w, 1.0 - smoothstep(0.0, 1.0, (d - u.fadeParams.y) / u.fadeParams.z));
    }
    return mix(1.0, u.fadeParams.x, w);
}

/* Sample 3D directional Shadow Map with PCF (5-tap Low / 9-tap Med+High). */
float sampleShadow3D(vec3 N, vec3 sunDir, int preset) {
    if (u.sunDirAndElev.w <= 0.005) {
        return 1.0;
    }
    vec3 ndc = vLightClip.xyz / max(vLightClip.w, 1e-5);
    /* SDL_GPU Vulkan Y-up NDC maps +1 -> UV y=0 and -1 -> UV y=1. */
    vec2 suv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    if (suv.x <= 0.002 || suv.x >= 0.998 || suv.y <= 0.002 || suv.y >= 0.998 || ndc.z <= 0.0 || ndc.z >= 1.0) {
        return 1.0;
    }

    float ndotl = max(dot(N, sunDir), 0.0);
    float bias = max(0.0018 * (1.0 - ndotl), 0.00075);
    float refDepth = ndc.z - bias;
    float texel = u.extraFlags.y * u.sunColorAndShadow.w;

    float vis = 0.0;
    if (preset <= 0) {
        /* Mobile Low: 5-tap soft cross PCF */
        const vec2 k5[5] = vec2[5](
            vec2( 0.0,  0.0),
            vec2( 1.0,  0.4),
            vec2(-1.0, -0.4),
            vec2(-0.4,  1.0),
            vec2( 0.4, -1.0)
        );
        for (int i = 0; i < 5; ++i) {
            float d = texture(uShadowMap, suv + k5[i] * texel).r;
            vis += (refDepth <= d) ? 1.0 : 0.0;
        }
        vis *= 0.20;
    } else {
        /* Medium / High: 9-tap 3x3 PCF with slight per-pixel jitter suppression */
        for (int oy = -1; oy <= 1; ++oy) {
            for (int ox = -1; ox <= 1; ++ox) {
                float d = texture(uShadowMap, suv + vec2(float(ox), float(oy)) * texel).r;
                vis += (refDepth <= d) ? 1.0 : 0.0;
            }
        }
        vis *= (1.0 / 9.0);
    }

    /* Smooth edge fade near light frustum borders so no hard shadow cutoff appears. */
    vec2 edge = min(suv, 1.0 - suv);
    float borderFade = smoothstep(0.002, 0.045, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

/* Sample bilinear Contact AO along floor-wall bases from OccluderTex. */
float sampleFloorContactAO(vec3 worldPos, float aoStr) {
    if (aoStr <= 0.005) {
        return 1.0;
    }
    /* Convert Z-compensated world coordinates back to room-pixel space for OccluderTex. */
    float invZScale = max(u.fadeParams.w, 0.25);
    vec2 roomPx = vec2(worldPos.x, worldPos.z * invZScale);
    vec2 screenPx = roomPx - u.scrollAndTime.xy;
    vec2 occSize = u.occInfoAndWater.zw;
    vec2 baseCell = (screenPx + u.occInfoAndWater.xy) * (1.0 / 8.0);
    vec2 uv = baseCell / occSize;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return 1.0;
    }
    vec2 stepUv = (3.2 / 8.0) / occSize;
    float c = texture(uOccluderTex, uv).r;
    if (c > 0.55) {
        return 1.0;
    }
    float nb = texture(uOccluderTex, uv + vec2(0.0, -stepUv.y)).r * 1.3
             + texture(uOccluderTex, uv + vec2(stepUv.x, 0.0)).r
             + texture(uOccluderTex, uv + vec2(-stepUv.x, 0.0)).r
             + texture(uOccluderTex, uv + vec2(0.0, stepUv.y)).r * 0.7;
    float occ = clamp(nb * 0.25, 0.0, 1.0);
    return clamp(1.0 - smoothstep(0.20, 0.85, occ) * aoStr * 0.28, 0.58, 1.0);
}

/* Compute miniature Tilt-Shift Circle of Confusion (0 = razor sharp around Link,
 * 1 = creamy out-of-focus background / near foreground). */
float computeTiltShiftCoC(uint kind, vec3 worldPos) {
    float focusZ = u.focusAndDof.x;
    float bandPx = max(u.focusAndDof.y, 12.0);
    float rangePx = max(u.focusAndDof.z, 36.0);

    float distZ = abs(worldPos.z - focusZ);
    /* Link and nearby interactive entities stay extra crisp in the focal band. */
    if (kind == 1u && distZ < bandPx * 1.35) {
        return 0.0;
    }
    /* Slightly gentler foreground ramp so the bottom edge never feels harsh. */
    float dz = (worldPos.z > focusZ) ? (distZ * 0.88) : distZ;
    return clamp(smoothstep(bandPx, bandPx + rangePx, dz), 0.0, 1.0);
}

void main() {
    uint kind = vParams.x & 15u;
    uint matFlags = vParams.x >> 4u;
    if ((matFlags & 512u) != 0u) {
        /* Shadow-only perpendicular cross-fin proxy (visible ONLY in Pass A Shadow Map). */
        discard;
    }
    ivec2 p = ivec2(floor(vUv));
    vec3 albedo = vec3(0.0);
    float alpha = 1.0;

    if (kind == 0u) {
        if ((matFlags & 256u) != 0u) {
            /* Clean solid architectural side wall (zero stretched vertical stripes!):
             * uses dominant wall palette index + subtle pixel-snapped horizontal brick shading. */
            uint fillIdx = (vParams.w >> 20) & 255u;
            albedo = texelFetch(uPal, ivec2(int(fillIdx), 0), 0).rgb;
            float course = 0.94 + 0.08 * fract(floor(vWorld.y * 0.25) * 0.5);
            float hGrad = mix(0.84, 1.02, clamp(vWorld.y / 18.0, 0.0, 1.0));
            albedo *= course * hGrad;
        } else {
            if (p.x < 0 || p.y < 0 || p.x >= 1024 || p.y >= 1024) {
                discard;
            }
            float keep = fadeKeep();
            if (keep < 1.0 && bayer4(gl_FragCoord.xy) >= keep) {
                discard;
            }
            uint mslot = (vParams.w >> 8) & 511u;
            if (mslot != 0u) {
                mslot -= 1u;
                ivec2 mp = ivec2(int(mslot % 16u) * 16 + (p.x & 15), int(mslot / 16u) * 16 + (p.y & 15));
                if (texelFetch(uMask, mp, 0).r < 0.5) {
                    discard;
                }
            }
            uint entry = texelFetch(uMaps, ivec2(p.x >> 3, (p.y >> 3) + int(vParams.y)), 0).r;
            uint idx = bgTexel(entry, vParams.z, (vParams.w & 1u) != 0u, uint(p.x) & 7u, uint(p.y) & 7u);
            if (idx == 0u && (vParams.w & 2u) != 0u) {
                idx = (vParams.w >> 20) & 255u;
            }
            if (idx == 0u) {
                discard;
            }
            albedo = texelFetch(uPal, ivec2(int(idx), 0), 0).rgb;
        }
    } else if (kind == 1u) {
        bool b8 = (vParams.w & 256u) != 0u;
        ivec2 ssz = ivec2(int((vParams.w >> 9) & 7u) + 1, int((vParams.w >> 12) & 7u) + 1) * 8;
        if (p.x < 0 || p.y < 0 || p.x >= ssz.x || p.y >= ssz.y) {
            discard;
        }
        uint px = uint(p.x) & 7u, py = uint(p.y) & 7u;
        uint tile = vParams.y + (uint(p.y) >> 3) * (vParams.w & 255u) + (uint(p.x) >> 3) * (b8 ? 2u : 1u);
        uint base = 0x10000u + (tile & 1023u) * 32u;
        uint ci;
        if (b8) {
            ci = vram8(base + py * 8u + px);
        } else {
            uint b = vram8(base + py * 4u + (px >> 1));
            ci = (px & 1u) != 0u ? (b >> 4) : (b & 15u);
        }
        if (ci == 0u) {
            discard;
        }
        uint idx = 256u + (b8 ? ci : vParams.z * 16u + ci);
        albedo = texelFetch(uPal, ivec2(int(idx), 0), 0).rgb;

        /* Gently suppress old 2D flat ground shadow decals when 3D shadow map is active
         * so characters never show ugly double shadows. */
        if ((matFlags & 32u) != 0u && u.sunDirAndElev.w > 0.25) {
            if (bayer4(gl_FragCoord.xy) > 0.30) {
                discard;
            }
        }
    } else {
        /* Screen-space BG3 backdrop or manager foreground */
        vec4 c = texelFetch(uBgAux, ivec2(p.x, p.y + int(vParams.y)), 0);
        if (c.a < 0.01) {
            discard;
        }
        oScene = vec4(c.rgb, 0.85);
        return;
    }

    /* === Living 3D Liquid Shaders on Ground Plane (Water / Ice / Swamp / Lava) === */
    float t = u.scrollAndTime.z;
    float wInt = u.extraFlags.x;
    bool isWater = (kind == 0u) && ((matFlags & 1u) != 0u);
    bool isLava  = (kind == 0u) && ((matFlags & 2u) != 0u);
    bool isIce   = (kind == 0u) && ((matFlags & 4u) != 0u);
    bool isSwamp = (kind == 0u) && ((matFlags & 8u) != 0u);
    bool isEmissive = ((matFlags & 16u) != 0u) || isLava;

    if (wInt > 0.01) {
        vec2 qW = floor(vWorld.xz * 2.0) * 0.5;
        if (isWater) {
            /* Counter GBA gamma purple shift on deep water -> true Minish Cap sapphire blue! */
            if (albedo.b > albedo.r * 1.05) {
                albedo.r *= 0.44;
                albedo.g = mix(albedo.g, albedo.b * 0.54, 0.42);
                albedo.b = min(albedo.b * 1.18, 1.0);
            }
            /* Flowing cellular caustics + delicate horizontal wave-crest sparkles */
            vec2 p1 = vec2(qW.x * 0.10, qW.y * 0.14) + vec2(t * 0.32, t * 0.18);
            vec2 p2 = vec2(qW.x * 0.13, qW.y * 0.18) + vec2(-t * 0.24, t * 0.28);
            float rBase = clamp(1.0 - abs(vNoise(p1) - vNoise(p2)) * 2.1, 0.0, 1.0);
            float ridge = rBase * rBase * rBase;
            albedo += vec3(0.24, 0.78, 0.98) * (ridge * 0.14 * wInt);

            vec2 gc = vec2(qW.x * 0.15, qW.y * 0.55) + vec2(t * 0.36, sin(qW.x * 0.08 + t) * 0.3);
            float glint = smoothstep(0.78, 0.93, vNoise(gc) * vNoise(gc * 1.65 - vec2(t * 0.45, 0.0)));
            albedo += vec3(0.95, 1.12, 1.25) * (glint * 0.40 * wInt);
        } else if (isIce) {
            float diag = sin((qW.x + qW.y * 0.7) * 0.18 + t * 0.7) * 0.5 + 0.5;
            float cr = smoothstep(0.74, 0.95, diag * vNoise(qW * 0.35));
            albedo += vec3(0.65, 0.92, 1.15) * (cr * 0.26 * wInt);
        } else if (isSwamp) {
            float mire = smoothstep(0.45, 0.88, vNoise(qW * 0.18 + vec2(t * 0.16, -t * 0.11)));
            albedo = mix(albedo, vec3(0.30, 0.64, 0.34), mire * 0.20 * wInt);
        } else if (isLava) {
            float m1 = vNoise(qW * 0.14 + vec2(t * 0.40, sin(qW.x * 0.08 + t * 0.7) * 0.35));
            float m2 = vNoise(qW * 0.25 - vec2(t * 0.26, t * 0.20));
            float veins = smoothstep(0.42, 0.82, m1 * 0.6 + m2 * 0.4);
            float pulse = 0.92 + 0.12 * sin(t * 2.8 + qW.x * 0.05);
            vec3 hot = mix(vec3(1.20, 0.40, 0.08), vec3(1.65, 0.92, 0.24), smoothstep(0.55, 0.95, veins));
            albedo = mix(albedo * 0.84, max(albedo * 1.15, hot), veins * 0.70 * min(wInt, 1.3)) * pulse;
        }
    }

    /* === 3D Diorama Directional Lighting + Shadow Mapping + Contact AO === */
    vec3 N = safeNormalize3(vNormal, vec3(0.0, 1.0, 0.0));
    vec3 sunDir = safeNormalize3(u.sunDirAndElev.xyz, vec3(0.4, 0.8, 0.4));
    int preset = int(u.focusAndDof.w + 0.5);
    int biome = int(u.ambientAndBiome.w + 0.5);
    bool isPopUp = ((matFlags & 128u) != 0u) || (kind == 1u);

    /* Generous wrap diffuse on upright pop-up cards, sprites & south facades so
     * Link, trees, bushes and house fronts stay bright and sunny even with back-right sun! */
    float wrap = isPopUp ? 0.85 : (abs(N.z) > 0.7 ? 0.65 : 0.32);
    float ndotl = clamp((dot(N, sunDir) + wrap) / (1.0 + wrap), 0.0, 1.0);

    /* 3D directional shadow map PCF: pop-up cards & upright entities receive soft
     * shadows from taller neighbors without self-shadowing dark spots on their front. */
    float rawShadow = sampleShadow3D(N, sunDir, preset);
    float effShadowStr = isPopUp ? (u.sunDirAndElev.w * 0.45) : u.sunDirAndElev.w;
    float shadowVis = mix(1.0, rawShadow, effShadowStr);

    /* Crisp architectural 3D face contrast (tops brightest, side walls shaded cleanly). */
    float faceShade = (kind == 0u && !isPopUp) ? mix(0.88, 1.04, clamp(N.y * 0.5 + 0.5, 0.0, 1.0)) : 1.0;

    /* Base Contact AO: grounds 3D walls/houses/fences cleanly at y = 0..5.5 px.
     * (Ground plane relies on the real 2048x2048 3D Shadow Map — never 2D tile-box AO!) */
    float contactAo = 1.0;
    if (kind == 0u && !isPopUp && u.shadowTintAndAO.w > 0.01) {
        if (abs(N.y) < 0.5 && vWorld.y < 6.0) {
            contactAo = mix(1.0 - 0.22 * min(u.shadowTintAndAO.w, 1.3), 1.0, smoothstep(0.0, 5.5, vWorld.y));
        }
    }

    /* Bright, clean sunlit miniature daylight + cool slate-blue cast shadows (Pokemon reference)! */
    vec3 ambRgb = u.ambientAndBiome.rgb * faceShade * contactAo;
    vec3 shadowFill = ambRgb * mix(vec3(1.0), u.shadowTintAndAO.rgb, 0.56);
    vec3 keyRgb = isWater ? (u.sunColorAndShadow.rgb * vec3(0.76, 0.96, 1.18)) : u.sunColorAndShadow.rgb;
    vec3 sunlit = ambRgb + keyRgb * (ndotl * 1.12);
    vec3 totalLight = mix(shadowFill, sunlit, shadowVis);

    /* Clean airy sunny bounce on bright sunlit paths, stone & roofs (Pokemon sunlit path look). */
    if ((biome == 0 || biome == 1) && shadowVis > 0.55 && N.y > 0.7 && !isWater) {
        float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
        float sunnyLift = smoothstep(0.60, 0.94, luma) * 0.18 * shadowVis;
        totalLight += vec3(1.05, 1.03, 0.96) * sunnyLift;
    }

    /* === Dynamic 3D Point Lights (Torches, Lantern, Fireplaces, Lava, Portals) === */
    int lcount = int(u.scrollAndTime.w + 0.5);
    float dynInt = u.extraFlags.z;
    if (lcount > 0 && dynInt > 0.005) {
        for (int i = 0; i < 64; ++i) {
            if (i >= lcount) {
                break;
            }
            vec4 pdi = lightBuf.lights[i].posRadInt;
            vec4 cf  = lightBuf.lights[i].colorFlags;
            vec3 lightPos = vec3(pdi.x, 12.0, pdi.y);
            vec3 toL = lightPos - vWorld;
            float distSq = dot(toL, toL);
            float rad = pdi.z;
            if (distSq >= rad * rad) {
                continue;
            }
            float dist = sqrt(distSq);
            float normD = dist / rad;
            float atten = (1.0 - normD * normD);
            atten = atten * atten / (1.0 + 0.90 * normD * normD);

            uint packed = uint(cf.w + 0.5);
            uint flags = packed & 0xFFu;
            float seed = float((packed >> 8u) & 0xFFu) * 0.37;
            float modF = 1.0;
            if ((flags & FLAG_FLICKER) != 0u) {
                modF = 0.92 + 0.08 * (sin(t * 8.3 + seed * 3.1) + 0.5 * sin(t * 14.7 + seed * 5.7));
            } else if ((flags & FLAG_SOFT_PULSE) != 0u) {
                modF = 0.90 + 0.10 * sin(t * 3.2 + seed * 2.0);
            }

            vec3 L = toL / max(dist, 0.001);
            float lNdotL = clamp((dot(N, L) + 0.55) / 1.55, 0.0, 1.0);
            totalLight += cf.rgb * (pdi.w * atten * modF * lNdotL * dynInt);
        }
    }

    /* Self-illumination for torches, flames, portals, and incandescent lava. */
    if (isEmissive) {
        totalLight = max(totalLight, isLava ? vec3(1.22, 0.96, 0.78) : vec3(1.25));
    }

    vec3 lit = albedo * totalLight;
    float coc = computeTiltShiftCoC(kind, vWorld);
    oScene = vec4(sanitizeHdr(lit), clamp(coc, 0.0, 1.0));
}
