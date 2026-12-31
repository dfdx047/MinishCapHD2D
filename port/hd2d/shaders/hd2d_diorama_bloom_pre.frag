// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_bloom_pre.frag — Pass C1: Selective Sun Bloom & Emissive
 * Prefilter for the 2.5D Diorama mode (RGBA16F).
 *
 * Extracts warm sunlit highlights (sunlit dirt paths, roofs, water sparkles)
 * and HDR emissives (lava, torches, portals) for that airy, bright miniature
 * daylight look in DOCS/refs/diorama/, feeding Dual-Kawase down/up passes.
 */

layout(set = 2, binding = 0) uniform sampler2D uDioramaScene;

layout(set = 3, binding = 0, std140) uniform DioramaBloomPre {
    vec4 threshKneeTexel; /* x = threshold, y = knee, zw = 1/srcSize */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oBloom;

vec3 extractSunBloom(vec2 uv) {
    vec3 c = texture(uDioramaScene, uv).rgb;
    bvec3 bad = bvec3(isnan(c.x) || isinf(c.x), isnan(c.y) || isinf(c.y), isnan(c.z) || isinf(c.z));
    c = clamp(mix(c, vec3(0.0), bad), vec3(0.0), vec3(16.0));
    /* Surgical ALTTP Core Bloom: focuses cleanly on HDR emissive cores (charged sword,
     * torches, lava, portals, fairies, water glints) & true sunlit peaks — NEVER
     * producing muddy haze over Link's/Zelda's face or washing out sunlit roofs/paths! */
    float peak = max(c.r, max(c.g, c.b));
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    float level = mix(luma, peak, 0.68);
    float threshold = params.threshKneeTexel.x;
    float knee = max(params.threshKneeTexel.y, 0.02);

    float t = clamp((level - threshold + knee) / (2.0 * knee), 0.0, 1.0);
    float coreWeight = t * t * (0.45 + 0.55 * smoothstep(threshold, threshold + 0.45, peak));
    vec3 outC = c * coreWeight;
    return outC / (1.0 + 0.24 * max(outC.r, max(outC.g, outC.b)));
}

void main() {
    vec2 ts = params.threshKneeTexel.zw * 0.5;
    vec3 acc = extractSunBloom(vTexCoord + vec2(-ts.x, -ts.y))
             + extractSunBloom(vTexCoord + vec2( ts.x, -ts.y))
             + extractSunBloom(vTexCoord + vec2(-ts.x,  ts.y))
             + extractSunBloom(vTexCoord + vec2( ts.x,  ts.y));
    oBloom = vec4(acc * 0.25, 1.0);
}
