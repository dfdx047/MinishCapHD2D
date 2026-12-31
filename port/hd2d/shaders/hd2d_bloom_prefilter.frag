// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_bloom_prefilter.frag — Pass 5a: Selective HDR Bloom Prefilter.
 *
 * Calibrated to DOCS/HD2D_STYLE_BIBLE.md:
 *   - Uses per-biome bloom threshold & knee so daytime Overworld roofs/sand
 *     NEVER blow out, while flames, lantern, portals, lava veins, water glints,
 *     and magical VFX bloom cleanly.
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldStyled;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uLightMap;

layout(set = 3, binding = 0, std140) uniform BloomPreParams {
    vec4 threshKneeTexel; /* x = threshold, y = knee, zw = 1/dstSize */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oBloom;

vec3 extractSample(vec2 uv) {
    vec4 styled = texture(uWorldStyled, uv);
    vec4 meta   = texture(uWorldMeta, uv);
    vec3 light  = texture(uLightMap, uv).rgb;
    vec3 lit    = styled.rgb * light;
    bvec3 bad   = bvec3(isnan(lit.x) || isinf(lit.x), isnan(lit.y) || isinf(lit.y), isnan(lit.z) || isinf(lit.z));
    lit         = clamp(mix(lit, vec3(0.0), bad), vec3(0.0), vec3(16.0));

    float luma = dot(lit, vec3(0.2126, 0.7152, 0.0722));
    float threshold = params.threshKneeTexel.x;
    float knee = params.threshKneeTexel.y;

    float soft = clamp(luma - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 1e-4);
    float hiWeight = max(luma - threshold, soft) / max(luma, 1e-4);

    /* Explicit emissive mask (flames, portals, sparks, fairy orbs) and
     * incandescent HDR lava/water glints (>1.05) get guaranteed selective bloom. */
    float isLava = step(0.80, styled.a);
    float emBoost = max(meta.g * 0.85, isLava * 0.55);
    float weight = clamp(max(hiWeight, emBoost), 0.0, 1.35);

    /* Karis-style firefly suppression to avoid single-pixel flickering. */
    vec3 c = lit * weight;
    return c / (1.0 + 0.25 * max(c.r, max(c.g, c.b)));
}

void main() {
    vec2 ts = params.threshKneeTexel.zw * 0.5;
    vec3 c = extractSample(vTexCoord + vec2(-ts.x, -ts.y))
           + extractSample(vTexCoord + vec2( ts.x, -ts.y))
           + extractSample(vTexCoord + vec2(-ts.x,  ts.y))
           + extractSample(vTexCoord + vec2( ts.x,  ts.y));
    oBloom = vec4(c * 0.25, 1.0);
}
