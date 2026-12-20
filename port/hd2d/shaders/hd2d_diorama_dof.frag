#version 450
/*
 * hd2d_diorama_dof.frag — Pass D: 2-Pass Separable Tilt-Shift Bokeh DoF.
 *
 * Uses the per-pixel Circle of Confusion (CoC) packed into src.a by Pass B:
 *   - Center band around Link (CoC == 0) stays 100% crisp and untouched
 *   - Distant upper background & near lower foreground get creamy progressive
 *     miniature lens blur matching DOCS/refs/diorama/
 *   - Mobile-friendly separable 9-tap kernel (half-res Low/Med, 0.75x High)
 */

layout(set = 2, binding = 0) uniform sampler2D uSrcTex;

layout(set = 3, binding = 0, std140) uniform DofParams {
    vec4 dirAndRadius; /* xy = step direction (1/w, 0) or (0, 1/h), z = maxRadiusPx, w = dofStrength */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oDof;

void main() {
    vec4 center = texture(uSrcTex, vTexCoord);
    float coc = center.a;
    float radius = coc * params.dirAndRadius.z * params.dirAndRadius.w;

    if (radius <= 0.15) {
        oDof = center;
        return;
    }

    vec2 stepUv = params.dirAndRadius.xy * (radius * 0.25);

    /* Smooth disc-like separable bokeh weights (softer than narrow Gaussian -> toy lens feel). */
    const float kWeights[5] = float[5](0.185, 0.170, 0.135, 0.085, 0.035);
    vec3 acc = center.rgb * kWeights[0];
    float wSum = kWeights[0];
    float maxCoc = coc;

    for (int i = 1; i <= 4; ++i) {
        vec2 off = stepUv * float(i);
        vec4 sPos = texture(uSrcTex, clamp(vTexCoord + off, vec2(0.001), vec2(0.999)));
        vec4 sNeg = texture(uSrcTex, clamp(vTexCoord - off, vec2(0.001), vec2(0.999)));

        /* Guard against sharp focal-plane pixels bleeding sharp edges into bokeh,
         * while allowing smooth bokeh spread across out-of-focus regions. */
        float wPos = kWeights[i] * smoothstep(0.02, 0.22, sPos.a);
        float wNeg = kWeights[i] * smoothstep(0.02, 0.22, sNeg.a);

        acc += sPos.rgb * wPos + sNeg.rgb * wNeg;
        wSum += wPos + wNeg;
        maxCoc = max(maxCoc, max(sPos.a, sNeg.a) * 0.85);
    }

    oDof = vec4(acc / max(wSum, 1e-4), mix(coc, maxCoc, 0.25));
}
