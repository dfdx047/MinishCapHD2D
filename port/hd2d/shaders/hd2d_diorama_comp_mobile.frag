// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision mediump float;
precision highp int;
/*
 * hd2d_diorama_comp_mobile.frag — Ultra-light 2-sampler Mobile Composite.
 * Zero register spill on Adreno 600-619: samples only uDioramaScene + uHudColor.
 */

layout(set = 2, binding = 0) uniform sampler2D uDioramaScene;
layout(set = 2, binding = 1) uniform sampler2D uHudColor;

layout(set = 3, binding = 0, std140) uniform DioramaCompositeUbo {
    highp vec4 hudRect;
    highp vec4 logicalAndSwap;
    vec4 postParams;
    vec4 splitAndState;
} params;

layout(location = 0) in highp vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

void main() {
    vec3 col = texture(uDioramaScene, vTexCoord).rgb;

    /* Subtle hue-preserving contrast lift matching desktop/flagship Diorama grade. */
    float grade = clamp(params.postParams.z, 0.0, 1.2);
    if (grade > 0.01) {
        float l = dot(col, vec3(0.299, 0.587, 0.114));
        if (l > 1e-4) {
            float lc = l * l * (3.0 - 2.0 * l);
            col = clamp(col * (mix(l, lc, 0.22 * grade) / l), 0.0, 1.0);
        }
    }

    /* Crisp 2D HUD composited on top inside the GBA aspect rect. */
    highp vec2 gbaUv = (vTexCoord - params.hudRect.xy) / max(params.hudRect.zw, vec2(1e-4));
    if (gbaUv.x >= 0.0 && gbaUv.x <= 1.0 && gbaUv.y >= 0.0 && gbaUv.y <= 1.0) {
        vec4 hud = texture(uHudColor, gbaUv);
        if (hud.a > 0.02) {
            col = mix(col, hud.rgb, hud.a);
        }
    }

    oColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
