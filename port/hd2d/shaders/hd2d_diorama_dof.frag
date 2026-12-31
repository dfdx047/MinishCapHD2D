// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_dof.frag — Pass D: 2-Pass Separable Miniature Tilt-Shift Bokeh DoF.
 *
 * Uses per-pixel Circle of Confusion (CoC) packed into src.a by Pass B:
 *   - Center band around Link (CoC == 0) stays 100% razor sharp and untouched
 *   - Upper ~28% and lower ~22% get unmistakable creamy miniature bokeh lens blur
 *     matching DOCS/refs/diorama/
 *   - Mobile-friendly separable 13-tap disc-weighted kernel (0.5x Low/Med, 0.75x High)
 */

layout(set = 2, binding = 0) uniform sampler2D uSrcTex;

layout(set = 3, binding = 0, std140) uniform DofParams {
    vec4 dirAndRadius; /* xy = step direction (1/w, 0) or (0, 1/h), z = maxRadiusPx, w = dofStrength */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oDof;

void main() {
    vec4 center = texture(uSrcTex, vTexCoord);
    float coc = center.a;
    float radius = coc * params.dirAndRadius.z * params.dirAndRadius.w;

    if (radius <= 0.18) {
        oDof = center;
        return;
    }

    bool fastKernel = (params.dirAndRadius.z <= 7.0);
    int taps = fastKernel ? 2 : 6;
    vec2 stepUv = params.dirAndRadius.xy * (radius / float(taps));

    /* Broad disc-like separable bokeh weights (creamy miniature toy-lens feel, zero banding). */
    const float kWeights[7] = float[7](0.128, 0.124, 0.112, 0.092, 0.068, 0.044, 0.024);
    vec3 acc = center.rgb * kWeights[0];
    float wSum = kWeights[0];
    float maxCoc = coc;

    for (int i = 1; i <= 6; ++i) {
        if (i > taps) break;
        vec2 off = stepUv * float(i);
        vec4 sPos = texture(uSrcTex, clamp(vTexCoord + off, vec2(0.001), vec2(0.999)));
        vec4 sNeg = texture(uSrcTex, clamp(vTexCoord - off, vec2(0.001), vec2(0.999)));

        /* Guard against sharp focal-plane edges leaking into blurred regions while
         * letting out-of-focus highlights bloom into wide creamy discs. */
        float wPos = kWeights[i] * smoothstep(0.01, 0.16, sPos.a);
        float wNeg = kWeights[i] * smoothstep(0.01, 0.16, sNeg.a);

        acc += sPos.rgb * wPos + sNeg.rgb * wNeg;
        wSum += wPos + wNeg;
        maxCoc = max(maxCoc, max(sPos.a, sNeg.a) * 0.90);
    }

    vec3 res = acc / max(wSum, 1e-4);
    bvec3 bad = bvec3(isnan(res.x) || isinf(res.x), isnan(res.y) || isinf(res.y), isnan(res.z) || isinf(res.z));
    oDof = vec4(clamp(mix(res, vec3(0.0), bad), vec3(0.0), vec3(16.0)), clamp(mix(coc, maxCoc, 0.30), 0.0, 1.0));
}
