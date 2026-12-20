#version 450
/*
 * hd2d_light.frag — Pass 3: 2D Dynamic Lighting + Real 2D Raymarched Shadows
 * (RGBA16F; 384x160 on Low/Medium, 768x320 on High).
 *
 * Features:
 *   - 2D raymarching over 8x8 sub-quadrant OccluderTex (budget by preset: 16/28/44)
 *   - Wall-Face Bias (~6-10 px entry margin into solid walls) so front faces of
 *     dungeon walls/pillars catch torch & lantern light while casting shadows behind
 *   - Procedural normal-map wrap diffuse NdotL
 *   - Biome ambient + directional sun key + cool shadow bounce
 *   - Organic flicker / soft pulse for fire, lantern, crystals, and portals
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uNormalMap;
layout(set = 2, binding = 3) uniform sampler2D uOccluderTex;

layout(set = 3, binding = 0, std140) uniform LightScene {
    vec4 screenAndOccSize;   /* xy = logical frameW/H (384,160), zw = occW/H (52,24) */
    vec4 occOffsetAndTime;   /* xy = occ_offset_x/y (px), z = time_sec, w = lightCount */
    vec4 ambientAndInt;      /* rgb = ambient_rgb, w = ambient_intensity */
    vec4 sunDirAndDynInt;    /* xyz = sun_dir, w = dynamic_light_intensity */
    vec4 sunRgbAndShadowStr; /* rgb = sun_rgb, w = shadow_strength */
    vec4 shadowTintAndSteps; /* rgb = shadow_tint, w = shadow_steps (16/28/44) */
    vec4 presetAndFlags;     /* x = preset (0/1/2), y = darkness (0..1), z = biome, w = effect_weight */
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

float sampleOccluder(vec2 screenPx) {
    vec2 cell = (screenPx + scene.occOffsetAndTime.xy) * (1.0 / 8.0);
    vec2 occUv = cell / scene.screenAndOccSize.zw;
    if (occUv.x < 0.0 || occUv.x > 1.0 || occUv.y < 0.0 || occUv.y > 1.0) {
        return 0.0;
    }
    return texture(uOccluderTex, occUv).r;
}

/* Single ray march from `origin` (pixel) toward `target` (light) in logical px.
 * Implements Wall-Face Bias: the first ~6-10 px traveled inside an occluder
 * cell is allowed to transmit light so the visible front face of walls/pillars
 * lights up naturally while pixels behind the wall receive real shadows. */
float traceShadowRay(vec2 origin, vec2 target, int maxSteps) {
    vec2 delta = target - origin;
    float dist = length(delta);
    if (dist < 6.0) {
        return 1.0;
    }

    vec2 dir = delta / dist;
    float stepLen = dist / float(maxSteps);
    /* Start slightly toward the light to avoid self-aliasing on wall edges. */
    float t = max(2.0, stepLen * 0.5);
    float insideWallPx = 0.0;
    bool startedInsideWall = (sampleOccluder(origin) > 0.5);
    /* If the pixel itself is on a solid wall tile (e.g. front wall face),
     * give it a generous wall-face allowance (~9.5 px); open floor pixels get
     * a crisp ~5.5 px doorway/corner forgiveness so shadows stay tight. */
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

/* Preset-aware shadow evaluation: 1 ray on Low (Mobile), soft 3-ray penumbra
 * on Medium/High (tiny perpendicular spread at the light source). */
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

void main() {
    vec2 logicalSize = scene.screenAndOccSize.xy;
    vec2 pixelPos = vTexCoord * logicalSize;

    vec4 meta = texture(uWorldMeta, vTexCoord);
    vec3 normal = normalize(texture(uNormalMap, vTexCoord).rgb * 2.0 - 1.0);
    bool isEntity = (meta.b > 0.5);

    /* 1. Biome Ambient + Directional Key (Golden Overworld Sun / Dungeon Cool Fill). */
    vec3 sunDir = normalize(scene.sunDirAndDynInt.xyz);
    float wrapSun = isEntity ? 0.65 : 0.45;
    float sunNdotL = clamp((dot(normal, sunDir) + wrapSun) / (1.0 + wrapSun), 0.0, 1.0);

    vec3 baseAmb = scene.ambientAndInt.rgb * scene.ambientAndInt.w;
    vec3 shadowFill = baseAmb * mix(vec3(1.0), scene.shadowTintAndSteps.rgb, 0.35);
    vec3 totalLight = mix(shadowFill, baseAmb, 0.55 + 0.45 * sunNdotL)
                    + scene.sunRgbAndShadowStr.rgb * sunNdotL * scene.ambientAndInt.w;

    /* 2. Dynamic 2D Lights + 2D Raymarched Shadows. */
    int count = int(scene.occOffsetAndTime.w + 0.5);
    int maxSteps = int(scene.shadowTintAndSteps.w + 0.5);
    int preset = int(scene.presetAndFlags.x + 0.5);
    float timeSec = scene.occOffsetAndTime.z;
    float dynScale = scene.sunDirAndDynInt.w;
    float shadowStr = scene.sunRgbAndShadowStr.w;

    float minShadowVis = 1.0;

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
        /* Smooth physically-inspired quadratic attenuation with zero hard edge. */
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

        /* 2.5D diffuse NdotL using the procedural normal map. */
        float lightZ = max(14.0, rad * 0.26);
        vec3 L = normalize(vec3(toLight.x, toLight.y, lightZ));
        float wrap = isEntity ? 0.72 : 0.48;
        float ndotl = clamp((dot(normal, L) + wrap) / (1.0 + wrap), 0.0, 1.0);

        /* Keep shadowed wall interiors gently tinted instead of crushing to pitch black. */
        vec3 lightContrib = cf.rgb * (pdi.w * atten * modFactor * ndotl * dynScale);
        totalLight += lightContrib * shadowVis;
    }

    /* Emissive surfaces (flames, glowing portals, sparks) self-illuminate so
     * they never appear darkened in dungeons or shadows. */
    if (meta.g > 0.05) {
        totalLight = max(totalLight, vec3(0.95 + meta.g * 0.45));
    }

    oLight = vec4(max(totalLight, vec3(0.02)), minShadowVis);
}
