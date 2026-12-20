#version 450
/*
 * hd2d_particle.frag — Native-resolution HD 2D particle fragment shader.
 *
 * Guarantees 100% HUD isolation & Split-Screen compliance by sampling uHudColor
 * and clipping against splitPos directly in the fragment shader.
 */

layout(set = 2, binding = 0) uniform sampler2D uHudColor;

layout(set = 3, binding = 0, std140) uniform ParticleParams {
    vec4 logicalAndViewport; /* xy = logicalSize, zw = viewportSize */
    vec4 splitAndEffect;     /* x = splitEnabled, y = splitPos, z = effectWeight, w = unused */
} params;

layout(location = 0) in vec2 vLocalUv;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec2 vShapeParam;
layout(location = 3) in vec2 vScreenUv;

layout(location = 0) out vec4 oColor;

vec2 sharpPixelUv(vec2 uv, vec2 texSize) {
    vec2 texel = uv * texSize;
    vec2 fl = floor(texel);
    vec2 frac = texel - fl;
    vec2 scale = max(params.logicalAndViewport.zw / texSize, vec2(1.0));
    vec2 sharpness = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return (fl + sharpness) / texSize;
}

void main() {
    /* Never draw outside game viewport or on the Original side of split-screen. */
    if (vScreenUv.x < 0.0 || vScreenUv.x > 1.0 || vScreenUv.y < 0.0 || vScreenUv.y > 1.0) {
        discard;
    }
    if (params.splitAndEffect.x > 0.5 && vScreenUv.x <= params.splitAndEffect.y + 0.002) {
        discard;
    }

    /* 100% HUD protection: never allow any particle to overlap hearts, rupees,
     * buttons, or dialog boxes. */
    vec2 hudUv = sharpPixelUv(vScreenUv, params.logicalAndViewport.xy);
    float hudAlpha = texture(uHudColor, hudUv).a;
    float hudMask = 1.0 - smoothstep(0.01, 0.08, hudAlpha);
    if (hudMask <= 0.001) {
        discard;
    }

    int shape = int(vShapeParam.x + 0.5);
    float r = length(vLocalUv);
    float alpha = 0.0;
    vec3 col = vColor.rgb;

    if (shape == 0) {
        /* Soft glowing orb (fireflies, golden dust motes, embers, portal motes) */
        float core = exp(-r * r * 7.5);
        float halo = smoothstep(1.0, 0.0, r) * 0.45;
        alpha = clamp(core + halo, 0.0, 1.0);
        col = mix(col, vec3(1.0, 0.98, 0.90), core * 0.45);
    } else if (shape == 1) {
        /* Stylized HD falling leaf (tapered almond silhouette) */
        float lx = vLocalUv.x;
        float ly = vLocalUv.y * 1.45;
        float d = length(vec2(lx, ly + lx * lx * 0.25));
        alpha = smoothstep(0.88, 0.52, d);
        /* Crisp leaf midrib highlight */
        float vein = smoothstep(0.14, 0.0, abs(ly));
        col *= (0.85 + 0.25 * vein);
    } else if (shape == 2) {
        /* Expanding water splash ring / droplet */
        float ring = exp(-pow((r - 0.68) * 6.5, 2.0));
        alpha = ring * smoothstep(1.0, 0.85, r);
    } else {
        /* Crisp 4-point diamond spark (sword charge / portal sparkle) */
        float ax = abs(vLocalUv.x);
        float ay = abs(vLocalUv.y);
        float crossShape = exp(-(ax * 6.0 + ay * 1.8)) + exp(-(ay * 6.0 + ax * 1.8));
        float centerDot = exp(-r * r * 12.0);
        alpha = clamp((crossShape * 0.65 + centerDot) * smoothstep(1.0, 0.6, r), 0.0, 1.0);
        col = mix(col, vec3(1.0), centerDot * 0.6);
    }

    float finalAlpha = alpha * vColor.a * hudMask * params.splitAndEffect.z;
    if (finalAlpha <= 0.004) {
        discard;
    }
    oColor = vec4(col, finalAlpha);
}
