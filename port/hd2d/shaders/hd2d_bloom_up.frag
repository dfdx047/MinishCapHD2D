// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_bloom_up.frag — Pass 4c: Dual-Kawase 8-tap Tent Upsample + Combine.
 */

layout(set = 2, binding = 0) uniform sampler2D uLower;  /* smaller mip being upsampled */
layout(set = 2, binding = 1) uniform sampler2D uHigher; /* target-res mip to accumulate with */

layout(set = 3, binding = 0, std140) uniform KawaseUpParams {
    vec4 halfPixelAndWeight; /* xy = 0.5 / lowerSize, z = offset, w = higherBlendWeight */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

void main() {
    vec2 hp = params.halfPixelAndWeight.xy * params.halfPixelAndWeight.z;

    vec3 sum = texture(uLower, vTexCoord + vec2(-hp.x * 2.0, 0.0)).rgb;
    sum += texture(uLower, vTexCoord + vec2(-hp.x,  hp.y)).rgb * 2.0;
    sum += texture(uLower, vTexCoord + vec2(  0.0,  hp.y * 2.0)).rgb;
    sum += texture(uLower, vTexCoord + vec2( hp.x,  hp.y)).rgb * 2.0;
    sum += texture(uLower, vTexCoord + vec2( hp.x * 2.0, 0.0)).rgb;
    sum += texture(uLower, vTexCoord + vec2( hp.x, -hp.y)).rgb * 2.0;
    sum += texture(uLower, vTexCoord + vec2(  0.0, -hp.y * 2.0)).rgb;
    sum += texture(uLower, vTexCoord + vec2(-hp.x, -hp.y)).rgb * 2.0;

    vec3 up = sum * (1.0 / 12.0);
    vec3 hi = texture(uHigher, vTexCoord).rgb;
    vec3 res = up + hi * params.halfPixelAndWeight.w;
    bvec3 bad = bvec3(isnan(res.x) || isinf(res.x), isnan(res.y) || isinf(res.y), isnan(res.z) || isinf(res.z));
    oColor = vec4(clamp(mix(res, vec3(0.0), bad), vec3(0.0), vec3(16.0)), 1.0);
}
