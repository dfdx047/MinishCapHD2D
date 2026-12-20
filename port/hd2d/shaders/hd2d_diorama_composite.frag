#version 450
/*
 * hd2d_diorama_composite.frag — Pass E: Final 2.5D Diorama Presentation
 * Composite -> swapchain (swap_w x swap_h).
 *
 * Combines:
 *   - Crisp 2.5D Diorama scene blended smoothly with 2-pass Tilt-Shift Bokeh DoF
 *   - Selective Dual-Kawase Sun Bloom + Emissive Glow
 *   - Hue-preserving highlight rolloff + vibrant miniature diorama color grading
 *   - Optional Split-Screen 50/50 (Left = Original 2D, Right = 2.5D Diorama)
 *   - 100% pure, crisp, unblurred 2D HudColor composited on top in GBA aspect rect
 */

layout(set = 2, binding = 0) uniform sampler2D uDioramaScene; /* RGB = sharp 3D, A = CoC */
layout(set = 2, binding = 1) uniform sampler2D uDofTex;       /* RGB = 2-pass bokeh DoF */
layout(set = 2, binding = 2) uniform sampler2D uBloomTex;     /* RGB = Dual-Kawase Sun Bloom */
layout(set = 2, binding = 3) uniform sampler2D uHudColor;     /* RGBA = pure 2D HUD (MRT Pass 1) */
layout(set = 2, binding = 4) uniform sampler2D uOriginalTex;  /* RGB = Original 2D GBA frame */

layout(set = 3, binding = 0, std140) uniform DioramaCompositeUbo {
    vec4 hudRect;          /* xy = normalized rect origin (x0,y0), zw = normalized rect size (w,h) */
    vec4 logicalAndSwap;   /* xy = logicalSize (W,160), zw = swapSize (swapW, swapH) */
    vec4 postParams;       /* x = dofStrength, y = sunBloomInt, z = colorGrading, w = vignetteStr */
    vec4 splitAndState;    /* x = splitEnabled, y = splitPos, z = effectWeight, w = biome (0..4) */
} params;

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oColor;

vec2 sharpPixelUv(vec2 uv, vec2 texSize, vec2 viewPx) {
    vec2 texel = uv * texSize;
    vec2 fl = floor(texel);
    vec2 frac = texel - fl;
    vec2 scale = max(viewPx / texSize, vec2(1.0));
    vec2 sharpness = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return (fl + sharpness) / texSize;
}

vec3 softHighlightRolloff(vec3 c) {
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= 0.84) {
        return clamp(c, 0.0, 1.0);
    }
    float hi = peak - 0.84;
    float newPeak = 0.84 + (hi / (1.0 + hi * 1.40)) * 0.19;
    return clamp(c * (newPeak / peak), 0.0, 1.0);
}

vec3 applyDioramaGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 g = c;
    /* Crisp diorama contrast curve */
    vec3 sCurve = g * g * (3.0 - 2.0 * g);
    g = mix(g, sCurve, 0.15 * strength);

    /* Vibrant miniature color richness */
    float l = dot(g, vec3(0.299, 0.587, 0.114));
    g = mix(vec3(l), g, 1.0 + 0.11 * strength);

    vec3 tint = vec3(1.03, 1.01, 0.96); /* Overworld warm sunny */
    if (biome == 1) tint = vec3(0.99, 1.03, 0.96);      /* Forest */
    else if (biome == 2) tint = vec3(1.03, 1.00, 0.95); /* Interior */
    else if (biome == 3) tint = vec3(0.96, 1.00, 1.05); /* Dungeon */
    else if (biome == 4) tint = vec3(1.06, 0.97, 0.92); /* Cave of Flames */

    g *= mix(vec3(1.0), tint, 0.55 * strength);
    return clamp(g, 0.0, 1.0);
}

void main() {
    vec4 sceneRgba = texture(uDioramaScene, vTexCoord);
    vec4 dofRgba   = texture(uDofTex, vTexCoord);
    vec3 bloomRgb  = texture(uBloomTex, vTexCoord).rgb;

    float dofStr   = params.postParams.x;
    float bloomInt = params.postParams.y;
    float gradeStr = params.postParams.z;
    float vigStr   = params.postParams.w;
    float effW     = clamp(params.splitAndState.z, 0.0, 1.0);
    int biome      = int(params.splitAndState.w + 0.5);

    /* 1. Blend sharp 2.5D Diorama with 2-pass Tilt-Shift Bokeh DoF */
    float coc = sceneRgba.a;
    float dofMix = clamp(smoothstep(0.02, 0.85, coc) * dofStr, 0.0, 1.0);
    vec3 dioramaRgb = mix(sceneRgba.rgb, dofRgba.rgb, dofMix);

    /* 2. Add Selective Sun Bloom + Emissive Glow */
    dioramaRgb += bloomRgb * bloomInt;
    dioramaRgb = softHighlightRolloff(dioramaRgb);
    dioramaRgb = applyDioramaGrade(dioramaRgb, gradeStr, biome);

    /* 3. Subtle vignette (minimal in sunny overworld, atmospheric in dungeons) */
    if (vigStr > 0.001) {
        vec2 centered = vTexCoord - 0.5;
        float vig = 1.0 - smoothstep(0.20, 0.72, dot(centered, centered)) * vigStr;
        dioramaRgb *= vig;
    }

    /* 4. Map swapchain UV into the centered GBA rect for Original & Pure 2D HUD */
    vec2 rectOrig = params.hudRect.xy;
    vec2 rectSize = max(params.hudRect.zw, vec2(1e-4));
    vec2 gbaUv = (vTexCoord - rectOrig) / rectSize;
    bool inGbaRect = (gbaUv.x >= 0.0 && gbaUv.x <= 1.0 && gbaUv.y >= 0.0 && gbaUv.y <= 1.0);

    vec2 gbaViewPx = rectSize * params.logicalAndSwap.zw;
    vec2 sharpGbaUv = sharpPixelUv(clamp(gbaUv, 0.0, 1.0), params.logicalAndSwap.xy, gbaViewPx);

    vec3 origRgb = inGbaRect ? texture(uOriginalTex, sharpGbaUv).rgb : vec3(0.0);
    vec4 hudRgba = inGbaRect ? texture(uHudColor, sharpGbaUv) : vec4(0.0);

    /* 5. Smooth fade attenuation to Original 2D during fades/transitions */
    vec3 outRgb = mix(origRgb, dioramaRgb, effW);

    /* 6. Split-Screen 50/50 comparison: Left = Original 2D, Right = 2.5D Diorama */
    if (params.splitAndState.x > 0.5) {
        float splitX = params.splitAndState.y;
        float pxW = 1.5 / max(params.logicalAndSwap.z, 1.0);
        if (abs(vTexCoord.x - splitX) < pxW) {
            outRgb = vec3(1.0, 0.92, 0.55);
        } else if (vTexCoord.x < splitX) {
            outRgb = origRgb;
        }
    }

    /* 7. Composite 100% pure, crisp, unblurred 2D HUD on top of everything! */
    if (inGbaRect && hudRgba.a > 0.001) {
        outRgb = mix(outRgb, hudRgba.rgb, hudRgba.a);
    }

    oColor = vec4(outRgb, 1.0);
}
