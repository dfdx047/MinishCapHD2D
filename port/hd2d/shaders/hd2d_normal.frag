#version 450
/*
 * hd2d_normal.frag — Pass 2: Procedural 2.5D Normal Map (384x160, RGBA8_UNORM).
 *
 * Computes clean pixel-art-respecting normals using a Scharr gradient on
 * perceptual luminance combined with WorldMeta.R depth class, with separate
 * relief strength for BG scenery vs. OBJ sprites (WorldMeta.B) to prevent
 * plastic-looking characters.
 */

layout(set = 2, binding = 0) uniform sampler2D uWorldColor;
layout(set = 2, binding = 1) uniform sampler2D uWorldMeta;

layout(set = 3, binding = 0, std140) uniform NormalParams {
    vec4 texelAndStrength; /* xy = 1/worldSize, z = normalStrengthBg, w = normalStrengthObj */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oNormal;

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

float sampleHeight(vec2 uv, float centerEntity) {
    vec3 col = texture(uWorldColor, uv).rgb;
    vec4 meta = texture(uWorldMeta, uv);
    float h = luma(col);
    /* Add a subtle structural height step between ground (0.0) and upper walls
     * (0.4), but avoid injecting huge artificial steps across sprite edges so
     * Link and NPCs keep clean pixel-art silhouettes. */
    float sameClass = 1.0 - abs(meta.b - centerEntity);
    h += meta.r * 0.22 * sameClass;
    return h;
}

void main() {
    vec2 ts = params.texelAndStrength.xy;
    vec4 centerMeta = texture(uWorldMeta, vTexCoord);
    float isEnt = centerMeta.b;

    float hTL = sampleHeight(vTexCoord + vec2(-ts.x, -ts.y), isEnt);
    float hT  = sampleHeight(vTexCoord + vec2(  0.0, -ts.y), isEnt);
    float hTR = sampleHeight(vTexCoord + vec2( ts.x, -ts.y), isEnt);
    float hL  = sampleHeight(vTexCoord + vec2(-ts.x,   0.0), isEnt);
    float hR  = sampleHeight(vTexCoord + vec2( ts.x,   0.0), isEnt);
    float hBL = sampleHeight(vTexCoord + vec2(-ts.x,  ts.y), isEnt);
    float hB  = sampleHeight(vTexCoord + vec2(  0.0,  ts.y), isEnt);
    float hBR = sampleHeight(vTexCoord + vec2( ts.x,  ts.y), isEnt);

    /* Normalized Scharr operator (preserves crisp edges cleanly). */
    float gx = (3.0 * (hTR + hBR - hTL - hBL) + 10.0 * (hR - hL)) * (1.0 / 16.0);
    float gy = (3.0 * (hBL + hBR - hTL - hTR) + 10.0 * (hB - hT)) * (1.0 / 16.0);

    /* Softly clamp extreme 1px black-outline spikes so pixel outlines don't
     * invert lighting harshly. */
    gx = clamp(gx, -0.65, 0.65);
    gy = clamp(gy, -0.65, 0.65);

    float strength = mix(params.texelAndStrength.z, params.texelAndStrength.w, isEnt);
    /* Give top-down sprites a slight upward-facing normal bias for readable 2.5D shading. */
    vec3 n = normalize(vec3(-gx * strength * 2.4, -gy * strength * 2.4 - isEnt * 0.12, 1.0));
    oNormal = vec4(n * 0.5 + 0.5, 1.0);
}
