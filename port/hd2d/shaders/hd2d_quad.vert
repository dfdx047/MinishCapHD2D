#version 450
precision highp float;
precision highp int;
/*
 * hd2d_quad.vert — Fullscreen quad vertex shader for all HD-2D passes.
 *
 * Matches SDL_GPU's coordinate convention (same as port/shaders/passthrough.vert):
 *   gl_VertexIndex 0..3 triangle strip -> UV (0,0) top-left .. (1,1) bottom-right.
 */

layout(location = 0) out vec2 vTexCoord;

void main() {
    vec2 pos = vec2((gl_VertexIndex & 1) == 0 ? -1.0 :  1.0,
                    (gl_VertexIndex & 2) == 0 ? -1.0 :  1.0);
    vTexCoord = vec2((gl_VertexIndex & 1) == 0 ?  0.0 :  1.0,
                     (gl_VertexIndex & 2) == 0 ?  1.0 :  0.0);
    gl_Position = vec4(pos, 0.0, 1.0);
}
