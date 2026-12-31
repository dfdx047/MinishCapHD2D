// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_particle.vert — Native-resolution HD 2D particle billboard vertex shader.
 * Renders above the 240x160 grid at full swapchain resolution (1080p/4K/mobile).
 */

layout(location = 0) in vec2 aNdcPos;     /* [-1..1] NDC position inside game viewport */
layout(location = 1) in vec2 aLocalUv;    /* [-1..1] quad local coordinates */
layout(location = 2) in vec4 aColor;      /* RGB color + alpha */
layout(location = 3) in vec2 aShapeParam; /* x = shapeType (0=orb,1=leaf,2=ring,3=spark), y = phase */

layout(location = 0) out vec2 vLocalUv;
layout(location = 1) out vec4 vColor;
layout(location = 2) out vec2 vShapeParam;
layout(location = 3) out vec2 vScreenUv;

void main() {
    vLocalUv = aLocalUv;
    vColor = aColor;
    vShapeParam = aShapeParam;
    /* Map NDC back to game viewport UV [0..1] (top-left = 0,0) matching hd2d_quad.vert. */
    vScreenUv = vec2(aNdcPos.x * 0.5 + 0.5, 0.5 - aNdcPos.y * 0.5);
    gl_Position = vec4(aNdcPos, 0.0, 1.0);
}
