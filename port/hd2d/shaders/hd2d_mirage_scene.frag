#version 450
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
    vec4 extraFlags;        /* x = waterIntensity, y = dynLightInt, z = gradingStr, w = unused */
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

float hash21(vec2 p) {
    vec2 q = fract(p * vec2(0.1031, 0.1030));
    q += dot(q, q.yx + 33.33);
    return fract((q.x + q.y) * q.x);
}

float vNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), s.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), s.x), s.y);
}

/* Sharp-bilinear UV: keeps pixel art razor crisp at any telephoto zoom without shimmer. */
vec2 sharpPixelUv(vec2 uv, vec2 texSize, vec2 viewPx) {
    vec2 texel = uv * texSize;
    vec2 fl = floor(texel);
    vec2 frac = texel - fl;
    vec2 scale = max(viewPx / texSize, vec2(1.0));
    vec2 sharpness = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return (fl + sharpness) / texSize;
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

    float bias = 0.0014;
    float refDepth = ndc.z - bias;
    float radius = u.roomAndMaxH.w * u.sunColorAndSoft.w * 2.15;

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
    float borderFade = smoothstep(0.003, 0.045, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

void main() {
    vec2 logicalSize = u.screenAndScene.xy;
    vec2 sceneSize = 1.0 / max(u.screenAndScene.zw, vec2(1e-5));
    vec2 sharpUv = sharpPixelUv(clamp(vUv, 0.0, 1.0), logicalSize, sceneSize);

    vec3 albedo = texture(uWorldColor, sharpUv).rgb;
    vec4 meta   = texture(uWorldMeta, clamp(vUv, 0.0, 1.0));
    bool isEntity   = (meta.b > 0.5);
    float emMask    = meta.g;

    /* Room-local unscaled pixel coordinates (rx, ry) and screen-local pixel coordinates. */
    float invZScale = max(u.focusAndDof.z, 0.25);
    vec2 roomPx = vec2(vWorld.x, vWorld.z * invZScale);
    vec2 screenPx = vUv * logicalSize;

    /* Sample per-8x8 MaterialMap for Water / Ice / Swamp / Lava. */
    vec2 matCellCoord = (screenPx + u.occInfoAndWater.xy) * (1.0 / 8.0);
    vec2 matUv = matCellCoord / u.occInfoAndWater.zw;
    int matId = 0;
    if (matUv.x >= 0.0 && matUv.x <= 1.0 && matUv.y >= 0.0 && matUv.y <= 1.0) {
        vec4 mc = texture(uMatTex, matUv);
        matId = int(floor(mc.r * 255.0 / 25.0 + 0.5));
    }
    bool isWater = (!isEntity) && (matId == 4);
    bool isIce   = (!isEntity) && (matId == 5);
    bool isSwamp = (!isEntity) && (matId == 6);
    bool isLava  = (!isEntity) && (matId == 7);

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
            float ridge = pow(clamp(1.0 - abs(vNoise(p1) - vNoise(p2)) * 2.1, 0.0, 1.0), 3.0);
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

    /* === 3D Mirage Shadow Reception with Smooth Virtual Height === */
    int preset = int(u.focusAndDof.w + 0.5);
    int biome  = int(u.ambientAndBiome.w + 0.5);

    /* Smooth continuous height lift (zero sharp hNorm isoline cuts!):
     * Ground (hNorm <= 0.06) receives full long shadows at Y=0.4; roofs/canopies/
     * bushes rise smoothly to their virtual height + margin so they stay sunny &
     * never self-shadow while short bushes next to tall houses still receive shadows! */
    float recvY = 0.4 + smoothstep(0.06, 0.28, hNorm) * (hNorm * maxH + 2.5);
    if (isEntity) {
        /* Link / Zelda / NPCs lift cleanly above their own shadow proxy so their
         * faces stay crisp & sunny while walking under tall house/tree shadows still shades them. */
        recvY = max(recvY, 15.0);
    }
    vec3 shadowSamplePos = vec3(vWorld.x, recvY, vWorld.z);
    float rawShadow = sampleShadowMirage(shadowSamplePos, preset);
    float effShadowStr = isEntity ? (u.sunDirAndShadow.w * 0.55) : u.sunDirAndShadow.w;
    float shadowVis = mix(1.0, rawShadow, effShadowStr);

    /* === Organic Ground Contact AO (Smooth VirtualHeightTex Halo — ZERO 16px Grid!) === */
    float contactAo = 1.0;
    float aoStr = u.shadowTintAndAO.w;
    if (aoStr > 0.005 && !isEntity && !isWater && !isLava && hNorm < 0.14) {
        vec2 duv = vec2(5.0) / max(u.roomAndMaxH.xy, vec2(16.0));
        float nb = texture(uHeightTex, clamp(hUv + vec2( duv.x,  duv.y), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2(-duv.x,  duv.y), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2( duv.x, -duv.y), vec2(0.0), vec2(1.0))).r * 1.25
                 + texture(uHeightTex, clamp(hUv + vec2(-duv.x, -duv.y), vec2(0.0), vec2(1.0))).r * 1.25;
        float halo = clamp(nb * 0.22, 0.0, 1.0);
        float groundMask = 1.0 - smoothstep(0.03, 0.14, hNorm);
        contactAo = clamp(1.0 - smoothstep(0.08, 0.55, halo) * groundMask * aoStr * 0.24, 0.72, 1.0);
    }

    /* === Daylight Sun-vs-Shadow Lighting (Calibrated to DOCS/refs/diorama/) === */
    vec3 ambRgb = u.ambientAndBiome.rgb * contactAo;
    vec3 keyRgb = isWater ? (u.sunColorAndSoft.rgb * vec3(0.78, 0.98, 1.18)) : u.sunColorAndSoft.rgb;
    vec3 sunlit = ambRgb + keyRgb;

    /* Cool slate-blue cast shadows (like PokéMart shadow on sunlit ground in ref #1). */
    vec3 shadowFill = ambRgb * mix(vec3(1.0), u.shadowTintAndAO.rgb, 0.65) * ((biome <= 1) ? 0.68 : 0.78);
    vec3 totalLight = mix(shadowFill, sunlit, shadowVis);

    /* Subtle sunny elevation lift on sunlit paths, roofs & tree tops for airy daylight glow. */
    if ((biome == 0 || biome == 1) && shadowVis > 0.50 && !isWater) {
        float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
        float pathSunLift = smoothstep(0.46, 0.88, luma) * 0.22 * shadowVis;
        float topSunLift  = smoothstep(0.20, 0.65, hNorm) * 0.08 * shadowVis;
        totalLight += vec3(1.06, 1.03, 0.96) * (pathSunLift + topSunLift);
    }

    /* === Dynamic 3D Point Lights (Torches, Lantern, Lava, Portals) === */
    int lcount = int(u.scrollAndTime.w + 0.5);
    float dynInt = u.extraFlags.y;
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
            if (distSq >= rad * rad) {
                continue;
            }
            float dist = sqrt(distSq + 1e-4);
            float atten = clamp(1.0 - dist / rad, 0.0, 1.0);
            atten *= atten;

            uint packed = uint(cf.w + 0.5);
            uint lflags = packed & 255u;
            float seed  = float((packed >> 8u) & 255u) * 0.37;
            float modI  = 1.0;
            if ((lflags & FLAG_FLICKER) != 0u) {
                modI = 0.88 + 0.12 * sin(t * 7.5 + seed) * cos(t * 11.3 + seed * 1.7);
            } else if ((lflags & FLAG_SOFT_PULSE) != 0u) {
                modI = 0.92 + 0.08 * sin(t * 3.1 + seed);
            }
            totalLight += cf.rgb * (pdi.w * atten * modI * dynInt * 0.85);
        }
    }

    vec3 lit = albedo * totalLight;

    /* Preserve crisp HDR glow on lava, torches, fire & Minish portals. */
    if (isLava) {
        lit = max(lit, albedo * 1.30);
    } else if (emMask > 0.15) {
        lit = max(lit, albedo * (1.05 + emMask * 0.65));
    }

    /* === Miniature Tilt-Shift Circle of Confusion (CoC in oScene.a) ===
     * Center focal band (~44-48% around Link) = 0.0 (100% razor-sharp pixel art).
     * Upper ~28% and lower ~22% = progressive smooth ramp to 1.0 (creamy lens bokeh!). */
    float screenY = gl_FragCoord.y * u.screenAndScene.w;
    float focusY  = u.focusAndDof.x;
    float band    = max(u.focusAndDof.y, 0.08);
    float coc = 0.0;
    if (screenY < focusY - band) {
        coc = smoothstep(0.0, 0.25, (focusY - band) - screenY);
    } else if (screenY > focusY + band) {
        coc = smoothstep(0.0, 0.21, screenY - (focusY + band));
    }
    /* Keep Link / nearby interactive entities in the focal zone extra crisp. */
    if (isEntity && abs(screenY - focusY) < band * 1.20) {
        coc = 0.0;
    }

    oScene = vec4(lit, clamp(coc, 0.0, 1.0));
}
