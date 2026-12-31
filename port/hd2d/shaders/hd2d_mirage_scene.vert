// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_mirage_scene.vert — Pass B (Diorama Mirage / Pokemon Style):
 * Projects ONE single continuous world quad through the telephoto tilted
 * miniature camera (zero 16px tile seams, zero extruded block cuts).
 */

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aParams;

layout(set = 1, binding = 0, std140) uniform MirageCam {
    mat4 camMvp;
} cam;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec3 vWorld;

void main() {
    gl_Position = cam.camMvp * vec4(aPos, 1.0);
    vUv = aUv;
    vWorld = aPos;
}
