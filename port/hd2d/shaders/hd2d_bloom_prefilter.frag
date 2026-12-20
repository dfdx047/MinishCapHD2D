#version 450
/*
 * hd2d_bloom_prefilter.frag — Pass 4a: Selective Bloom Extraction (RGBA16F).
 *
 * Extracts ONLY emissive pixels (WorldMeta.G > 0) and bright hot highlights
 * above a selective threshold so daytime overworld scenes never wash out and
 * the HUD never receives bloom.
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;
layout(set = 2, binding = 2) uniform sampler2D uLightMap;

layout(set = 3, binding = 0, std140) uniform BloomPreParams {
    vec4 threshKneeTexel; /* x = threshold, y = softKnee, zw = 1 / srcSize */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oBloom;

vec3 extractAt(vec2 uv) {
    vec3 world = texture(uWorldColor, uv).rgb;
    vec4 meta  = texture(uWorldMeta, uv);
    vec3 light = texture(uLightMap, uv).rgb;
    vec3 lit = world * light;

    float threshold = params.threshKneeTexel.x;
    float knee = params.threshKneeTexel.y;

    float br = max(lit.r, max(lit.g, lit.b));
    float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / max(4.0 * knee, 0.0001);
    float brightFactor = max(br - threshold, soft) / max(br, 0.0001);

    /* Emissive pixels bypass the high threshold cleanly with strong color saturation. */
    float emissiveWeight = smoothstep(0.08, 0.70, meta.g);
    vec3 emissiveGlow = world * (emissiveWeight * 1.15);
    vec3 peakGlow = lit * clamp(brightFactor, 0.0, 1.5);

    return max(emissiveGlow, peakGlow);
}

void main() {
    vec2 ts = params.threshKneeTexel.zw * 0.5;
    vec3 c = extractAt(vTexCoord + vec2(-ts.x, -ts.y))
           + extractAt(vTexCoord + vec2( ts.x, -ts.y))
           + extractAt(vTexCoord + vec2(-ts.x,  ts.y))
           + extractAt(vTexCoord + vec2( ts.x,  ts.y));
    oBloom = vec4(c * 0.25, 1.0);
}
