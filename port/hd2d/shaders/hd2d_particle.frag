// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_particle.frag — Native-resolution HD 2D particle fragment shader.
 *
 * Guarantees 100% HUD isolation & Split-Screen compliance by sampling uHudColor
 * and clipping against splitPos directly in the fragment shader.
 */

layout(set = 2, binding = 0) uniform sampler2D uHudColor;

layout(set = 3, binding = 0, std140) uniform ParticleParams {
    vec4 logicalAndViewport; /* xy = logicalSize, zw = viewportSize */
    vec4 splitAndEffect;     /* x = splitEnabled, y = splitPos, z = effectWeight, w = unused */
} params;

layout(location = 0) in vec2 vLocalUv;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec2 vShapeParam;
layout(location = 3) in vec2 vScreenUv;

layout(location = 0) out vec4 oColor;

vec2 sharpPixelUv(vec2 uv, vec2 texSize) {
    vec2 texel = uv * texSize;
    vec2 fl = floor(texel);
    vec2 frac = texel - fl;
    vec2 scale = max(params.logicalAndViewport.zw / texSize, vec2(1.0));
    vec2 sharpness = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return (fl + sharpness) / texSize;
}

void main() {
    /* Never draw outside game viewport or on the Original side of split-screen. */
    if (vScreenUv.x < 0.0 || vScreenUv.x > 1.0 || vScreenUv.y < 0.0 || vScreenUv.y > 1.0) {
        discard;
    }
    if (params.splitAndEffect.x > 0.5 && vScreenUv.x <= params.splitAndEffect.y + 0.002) {
        discard;
    }

    /* 100% HUD protection: never allow any particle to overlap hearts, rupees,
     * buttons, or dialog boxes. */
    vec2 hudUv = sharpPixelUv(vScreenUv, params.logicalAndViewport.xy);
    float hudAlpha = texture(uHudColor, hudUv).a;
    float hudMask = 1.0 - smoothstep(0.01, 0.08, hudAlpha);
    if (hudMask <= 0.001) {
        discard;
    }

    int shape = int(vShapeParam.x + 0.5);
    float r = length(vLocalUv);
    float alpha = 0.0;
    vec3 col = vColor.rgb;

    if (shape == 0) {
        /* Soft glowing orb (fireflies, golden dust motes, embers, portal motes) */
        float core = exp(-r * r * 7.5);
        float halo = smoothstep(1.0, 0.0, r) * 0.45;
        alpha = clamp(core + halo, 0.0, 1.0);
        col = mix(col, vec3(1.0, 0.98, 0.90), core * 0.45);
    } else if (shape == 1) {
        /* Stylized HD falling leaf (tapered almond silhouette) */
        float lx = vLocalUv.x;
        float ly = vLocalUv.y * 1.45;
        float d = length(vec2(lx, ly + lx * lx * 0.25));
        alpha = smoothstep(0.88, 0.52, d);
        /* Crisp leaf midrib highlight */
        float vein = smoothstep(0.14, 0.0, abs(ly));
        col *= (0.85 + 0.25 * vein);
    } else if (shape == 2) {
        /* Expanding water splash ring / droplet (Mali-safe: avoid pow(negative, 2.0) NaN!) */
        float rd = (r - 0.68) * 6.5;
        float ring = exp(-(rd * rd));
        alpha = ring * smoothstep(1.0, 0.85, r);
    } else if (shape == 4) {
        /* Subtle translucent ground wind streak ribbon gliding with intermittent gusts */
        float lx = vLocalUv.x;
        float ly = vLocalUv.y + sin(lx * 3.14159 + vShapeParam.y) * 0.18;
        float endFade = smoothstep(1.0, 0.25, abs(lx));
        float ribbon = exp(-(ly * ly) * 26.0);
        alpha = ribbon * endFade;
    } else {
        /* Crisp 4-point pixel-art star sparkle (✦ — ALTTP t02/t08 forest spores,
         * magic motes, portals & sword charge): pixel-grid snapped arms + bright core! */
        vec2 qp = floor((vLocalUv * 0.5 + 0.5) * 9.0) / 9.0 * 2.0 - 1.0;
        float ax = abs(qp.x);
        float ay = abs(qp.y);
        float horizArm = step(ay, 0.16) * (1.0 - smoothstep(0.22, 0.96, ax));
        float vertArm  = step(ax, 0.16) * (1.0 - smoothstep(0.22, 0.96, ay));
        float diamond  = 1.0 - smoothstep(0.18, 0.46, ax + ay);
        float starPix  = clamp(max(max(horizArm, vertArm), diamond), 0.0, 1.0);
        float softHalo = exp(-r * r * 5.2) * 0.30;
        alpha = clamp(starPix * 0.96 + softHalo, 0.0, 1.0) * smoothstep(1.02, 0.86, r);
        col = mix(col, vec3(1.0, 1.0, 0.98), clamp(diamond * 0.78 + starPix * 0.25, 0.0, 1.0));
    }

    float finalAlpha = alpha * vColor.a * hudMask * params.splitAndEffect.z;
    if (finalAlpha <= 0.004) {
        discard;
    }
    oColor = vec4(col, finalAlpha);
}
