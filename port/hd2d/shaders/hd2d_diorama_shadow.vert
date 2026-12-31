// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_shadow.vert — Pass A: 3D Directional Shadow Map vertex shader.
 * Projects extruded 2.5D room geometry, props, and entity billboards into the
 * orthographic sun light clip space (depth 0..1, Vulkan 1.1 mobile-safe).
 */

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aParams;

layout(set = 1, binding = 0, std140) uniform ShadowCam {
    mat4 uLightMvp;
};

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uvec4 vParams;

void main() {
    vUv = aUv;
    vParams = aParams;
    gl_Position = uLightMvp * vec4(aPos, 1.0);
}
