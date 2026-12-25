#version 450
precision highp float;
precision highp int;
/*
 * hd2d_bloom_down.frag — Pass 4b: Dual-Kawase 5-tap Downsample (mobile-fast).
 */

layout(set = 2, binding = 0) uniform sampler2D uSource;

layout(set = 3, binding = 0, std140) uniform KawaseParams {
    vec4 halfPixelAndOffset; /* xy = 0.5 / srcSize, z = offset, w = unused */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

void main() {
    vec2 hp = params.halfPixelAndOffset.xy * params.halfPixelAndOffset.z;
    vec3 sum = texture(uSource, vTexCoord).rgb * 4.0;
    sum += texture(uSource, vTexCoord - hp).rgb;
    sum += texture(uSource, vTexCoord + hp).rgb;
    sum += texture(uSource, vTexCoord + vec2(hp.x, -hp.y)).rgb;
    sum += texture(uSource, vTexCoord - vec2(hp.x, -hp.y)).rgb;
    vec3 res = sum * 0.125;
    bvec3 bad = bvec3(isnan(res.x) || isinf(res.x), isnan(res.y) || isinf(res.y), isnan(res.z) || isinf(res.z));
    oColor = vec4(clamp(mix(res, vec3(0.0), bad), vec3(0.0), vec3(16.0)), 1.0);
}
