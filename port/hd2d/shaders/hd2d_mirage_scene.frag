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
    vec4 cloudAndRays;      /* x = cloudStr, y = cloudScale, z = driftPhase, w = sunRaysStr */
    vec4 worldOrigin;       /* xy = gRoomControls.origin_x/y, zw = unused */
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

    /* Grounded DramaticVoxel-style depth bias + crisp-soft penumbra (eliminates
     * both peter-panning/detached shadows and muddy washed-out blur). */
    float bias = 0.00085;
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
    float borderFade = smoothstep(0.002, 0.024, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

void main() {
    vec2 logicalSize = u.screenAndScene.xy;
    vec2 sharpUv = sharpPixelUv(clamp(vUv, 0.0, 1.0), logicalSize);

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

    /* Smooth seamless receiver height (ZERO straight 16px tile seams!):
     * Ground & short bushes/stumps stay strictly at Y=0.4 (continuous unbroken shadows!);
     * tall canopies & building roofs lift smoothly above their shadow proxy. */
    float recvY = 0.4 + smoothstep(0.08, 0.35, hNorm) * (hNorm * maxH + 3.0);
    if (isEntity) {
        /* Link / Zelda / NPCs lift cleanly above their own shadow proxy so their
         * faces stay crisp & sunny while walking under tall house/tree shadows still shades them. */
        recvY = max(recvY, 15.0);
    }
    vec3 shadowSamplePos = vec3(vWorld.x, recvY, vWorld.z);
    float rawShadow = sampleShadowMirage(shadowSamplePos, preset);
    /* Attenuate cast shadows on translucent water (Lake Hylia) & entities so
     * swimming Link casts a soft, natural shadow instead of a dark blob. */
    float effShadowStr = u.sunDirAndShadow.w;
    if (isWater) {
        effShadowStr *= 0.42;
    } else if (isEntity) {
        effShadowStr *= 0.48;
    }
    float shadowVis = mix(1.0, rawShadow, effShadowStr);

    /* === Seamless Soft Ground Contact AO (Wide 8-Tap Halo — ZERO Vertical/Horizontal Seams!) === */
    float contactAo = 1.0;
    float aoStr = u.shadowTintAndAO.w;
    if (aoStr > 0.005 && !isEntity && !isWater && !isLava && hNorm < 0.42) {
        vec2 duv = vec2(7.0) / max(u.roomAndMaxH.xy, vec2(16.0));
        float nb = texture(uHeightTex, clamp(hUv + vec2( duv.x,  0.0), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2(-duv.x,  0.0), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2( 0.0,  duv.y), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2( 0.0, -duv.y), vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2( duv.x,  duv.y) * 0.7, vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2(-duv.x,  duv.y) * 0.7, vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2( duv.x, -duv.y) * 0.7, vec2(0.0), vec2(1.0))).r
                 + texture(uHeightTex, clamp(hUv + vec2(-duv.x, -duv.y) * 0.7, vec2(0.0), vec2(1.0))).r;
        float halo = clamp(nb * 0.125, 0.0, 1.0);
        float groundMask = 1.0 - smoothstep(0.0, 0.42, hNorm);
        contactAo = clamp(1.0 - smoothstep(0.10, 0.65, halo) * groundMask * aoStr * 0.14, 0.85, 1.0);
    }

    /* === Pokemon-Calibrated Crisp Sun-vs-Shadow Lighting (Zero Yellow Blowout, Zero Crush!) === */
    vec3 ambRgb = u.ambientAndBiome.rgb * contactAo;
    vec3 keyRgb = isWater ? (u.sunColorAndSoft.rgb * vec3(0.84, 0.98, 1.14)) : u.sunColorAndSoft.rgb;
    vec3 sunlit = ambRgb + keyRgb;

    /* Clean, unmistakable cool slate-blue cast shadows (~56-62% of sunlit outdoors
     * matching the bold Pokemon shadows, readable ~68-74% indoors/dungeons). */
    float shadeFloor = (biome <= 1) ? 0.74 : 0.88;
    vec3 shadowFill = ambRgb * mix(vec3(1.0), u.shadowTintAndAO.rgb, 0.88) * shadeFloor;
    if (isWater) {
        shadowFill = mix(shadowFill, ambRgb * vec3(0.76, 0.85, 0.98), 0.45);
    }
    vec3 totalLight = mix(shadowFill, sunlit, shadowVis);

    /* === Pokemon-Style Sweeping Giant Diagonal Cloud Shadows ===
     * Capcom's pixelated GBA BG3 cloud puddles are stripped in Pass 1 so ONLY these
     * silky-soft, world-anchored 3-octave quintic sky clouds sweep seamlessly across
     * the entire overworld with ZERO cutoffs and ZERO pixelated blobs! */
    float cloudStr = u.cloudAndRays.x;
    float rayStr   = u.cloudAndRays.w;
    vec3 sunShaftAdd = vec3(0.0);
    if (cloudStr > 0.001 || rayStr > 0.001) {
        vec2 worldAbs = roomPx + u.worldOrigin.xy;
        float cScale  = max(u.cloudAndRays.y, 0.35);
        float drift   = u.cloudAndRays.z;

        /* Large sweeping diagonal cloud bands (matches Pokemon references!) */
        vec2 windDir  = normalize(vec2(-0.82, 0.57));
        vec2 windPerp = vec2(-windDir.y, windDir.x);
        vec2 cp = vec2(dot(worldAbs, windDir) * 0.46, dot(worldAbs, windPerp) * 1.08)
                  * (0.0052 / cScale) - vec2(drift * 0.052, drift * 0.014);

        /* Smooth 3-octave quintic fBm: broad sweeping clouds + feathered wispy edges. */
        float n1 = vNoise(cp);
        float n2 = vNoise(cp * 2.05 + vec2(3.7, -2.1) - vec2(drift * 0.018, 0.0));
        float n3 = vNoise(cp * 4.10 + vec2(-5.2, 6.4));
        float cloudField = n1 * 0.62 + n2 * 0.28 + n3 * 0.10;

        /* Silky feathered cloud coverage matching Pokemon reference contrast. */
        float cloudMask  = smoothstep(0.38, 0.72, cloudField);
        cloudMask = cloudMask * cloudMask * (3.0 - 2.0 * cloudMask);
        float sunOpening = 1.0 - cloudMask;

        /* Clean, unmistakable cool-sky cloud shadow (~22-28% dip under clouds) +
         * crisp airy sunlit clearings between cloud bands! */
        float effCloud = cloudMask * cloudStr * ((biome == 1) ? 0.85 : 1.0);
        vec3 cloudMod  = mix(vec3(1.04, 1.03, 0.99), vec3(0.46, 0.56, 0.78), clamp(effCloud * 1.48, 0.0, 0.46));
        totalLight *= cloudMod;

        /* Whisper-soft airy daylight lift inside cloud clearings (no harsh white stripes!). */
        if (rayStr > 0.001) {
            vec2 sDir  = normalize(vec2(u.sunDirAndShadow.x, u.sunDirAndShadow.z));
            vec2 sPerp = vec2(-sDir.y, sDir.x);
            float across = dot(worldAbs, sPerp) * 0.012 + drift * 0.025;
            float s1 = 0.5 + 0.5 * sin(across * 1.8 + n1 * 2.2);
            float shaft = smoothstep(0.28, 0.90, s1);

            float openVis  = mix(0.05, 1.0, sunOpening) * mix(0.20, 1.0, shadowVis);
            float shaftAmt = shaft * openVis * rayStr * 0.42 * ((biome == 1) ? 1.15 : 0.90);
            vec3 rayColor  = (biome == 1) ? vec3(0.96, 1.02, 0.88) : vec3(1.03, 1.00, 0.92);
            sunShaftAdd = rayColor * shaftAmt;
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
        float relief = clamp((lumaC - 0.5 * (lumaUp + lumaLt)) * 1.45, -0.14, 0.16);
        totalLight *= (1.0 + relief);
    }

    /* === Dynamic 3D Point Lights (Torches, Lantern, Lava, Portals) === */
    int lcount = int(u.scrollAndTime.w + 0.5);
    float dynInt = u.extraFlags.y * ((biome == 3) ? 1.28 : 1.0);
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

    /* Soft knee on totalLight prevents any combination of sun + dynamic lights from blowing out. */
    vec3 clampedLight = totalLight / (vec3(1.0) + max(totalLight - vec3(1.16), vec3(0.0)) * 0.55);
    vec3 lit = albedo * clampedLight;

    /* Highlight-safe airy clearing blend (zero clipped roofs/paths/ice/faces!). */
    if (rayStr > 0.001) {
        float peak = max(lit.r, max(lit.g, lit.b));
        float hiGuard = 1.0 - smoothstep(0.55, 0.94, peak);
        float entGuard = isEntity ? 0.25 : 1.0;
        lit += sunShaftAdd * (0.20 + 0.80 * hiGuard) * entGuard;
    }

    /* Preserve crisp HDR glow on lava, torches, fire & Minish portals. */
    if (isLava) {
        lit = max(lit, albedo * 1.30);
    } else if (emMask > 0.15) {
        lit = max(lit, albedo * (1.05 + emMask * 0.65));
    }

    /* === Miniature Tilt-Shift Circle of Confusion (CoC in oScene.a) ===
     * Wide 55-60% razor-sharp central focal band (CoC == 0.0 strictly!) so every
     * pixel of Link, Zelda, houses, ice rings & lava stays 100% crisp. Creamy
     * miniature bokeh concentrates cleanly on the extreme top (~22-24%) & bottom (~15-18%). */
    float screenY = gl_FragCoord.y * u.screenAndScene.w;
    float focusY  = u.focusAndDof.x;
    float band    = max(u.focusAndDof.y, 0.10);
    float topEdge = max(0.06, focusY - band);
    float botEdge = min(0.94, focusY + band);
    float coc = 0.0;
    if (screenY < topEdge) {
        coc = smoothstep(0.0, max(topEdge, 0.16), topEdge - screenY);
    } else if (screenY > botEdge) {
        coc = smoothstep(0.0, max(1.0 - botEdge, 0.14), screenY - botEdge);
    }
    /* Protect key entities (Link, Zelda, NPCs) in the main action frame from DoF haze. */
    if (isEntity && screenY > 0.10 && screenY < 0.86) {
        coc = (abs(screenY - focusY) < band * 1.15) ? 0.0 : (coc * 0.20);
    }

    oScene = vec4(lit, clamp(coc, 0.0, 1.0));
}
