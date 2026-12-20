#version 450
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
    oColor = vec4(sum * 0.125, 1.0);
}
