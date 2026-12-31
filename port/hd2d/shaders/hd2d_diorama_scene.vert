// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_scene.vert — Pass B: 2.5D Diorama main 3D perspective shader.
 * Outputs world position, true 3D face normal, GBA pixel UV, packed surface
 * params, and orthographic shadow-map coordinates.
 */

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aParams;

layout(set = 1, binding = 0, std140) uniform DioramaCamera {
    mat4 uCamMvp;
    mat4 uLightMvp;
};

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uvec4 vParams;
layout(location = 2) out vec3 vWorld;
layout(location = 3) out vec3 vNormal;
layout(location = 4) out vec4 vLightClip;

void main() {
    vUv = aUv;
    vParams = aParams;
    vWorld = aPos;
    vNormal = aNormal;
    vLightClip = uLightMvp * vec4(aPos, 1.0);
    gl_Position = uCamMvp * vec4(aPos, 1.0);
}
