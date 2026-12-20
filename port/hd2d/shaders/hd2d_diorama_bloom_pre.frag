#version 450
/*
 * hd2d_diorama_bloom_pre.frag — Pass C1: Selective Sun Bloom & Emissive
 * Prefilter for the 2.5D Diorama mode (RGBA16F).
 *
 * Extracts warm sunlit highlights (sunlit dirt paths, roofs, water sparkles)
 * and HDR emissives (lava, torches, portals) for that airy, bright miniature
 * daylight look in DOCS/refs/diorama/, feeding Dual-Kawase down/up passes.
 */

layout(set = 2, binding = 0) uniform sampler2D uDioramaScene;

layout(set = 3, binding = 0, std140) uniform DioramaBloomPre {
    vec4 threshKneeTexel; /* x = threshold, y = knee, zw = 1/srcSize */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oBloom;

vec3 extractSunBloom(vec2 uv) {
    vec3 c = texture(uDioramaScene, uv).rgb;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float threshold = params.threshKneeTexel.x;
    float knee = params.threshKneeTexel.y;

    float soft = clamp(luma - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 1e-4);
    float contrib = max(luma - threshold, soft) / max(luma, 1e-4);

    vec3 outC = c * clamp(contrib, 0.0, 1.5);
    /* Karis-style stabilization so single sparkly pixels never strobe. */
    return outC / (1.0 + 0.22 * max(outC.r, max(outC.g, outC.b)));
}

void main() {
    vec2 ts = params.threshKneeTexel.zw * 0.5;
    vec3 acc = extractSunBloom(vTexCoord + vec2(-ts.x, -ts.y))
             + extractSunBloom(vTexCoord + vec2( ts.x, -ts.y))
             + extractSunBloom(vTexCoord + vec2(-ts.x,  ts.y))
             + extractSunBloom(vTexCoord + vec2( ts.x,  ts.y));
    oBloom = vec4(acc * 0.25, 1.0);
}
