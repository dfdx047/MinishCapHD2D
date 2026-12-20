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
    vec2 p = uv * texSize;
    vec2 fw = max(texSize / max(viewPx, vec2(1.0)), vec2(1e-4));
    vec2 q = p - 0.5;
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 t = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);
    return (i + t + 0.5) / texSize;
}

vec3 softHighlightRolloff(vec3 c) {
    /* Filmic shoulder: softly compresses bright sunlit peaks toward warm white
     * (prevents neon channel clipping while preserving sunny luminance). */
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= 0.78) {
        return clamp(c, 0.0, 1.0);
    }
    float hi = peak - 0.78;
    float newPeak = 0.78 + (hi / (1.0 + hi * 1.65)) * 0.24;
    vec3 rolled = c * (newPeak / peak);
    /* Subtle filmic highlight desaturation so intense sunlight feels airy & natural. */
    float desat = smoothstep(0.78, 1.35, peak) * 0.24;
    float l = dot(rolled, vec3(0.299, 0.587, 0.114));
    return clamp(mix(rolled, vec3(l * 1.02, l * 1.01, l * 0.98), desat), 0.0, 1.0);
}

vec3 applyDioramaGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 g = c;
    float s = clamp(strength, 0.0, 1.5);

    if (biome == 0 || biome == 1) {
        /* Daylight Filmic Grading (matched to DOCS/refs/diorama/ Pokemon style):
         * 1. Tame raw fluorescent GBA neon-green/yellow saturation into natural
         *    filmic sunlit tones (especially in bright greens and sunlit highs).
         * 2. Cool slate-blue tone in darker shadow regions, warm cream sunlight
         *    in sunlit paths/roofs/highlights. */
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        float neonGreen = smoothstep(0.15, 0.55, g.g - max(g.r, g.b) * 0.78);
        float satScale = mix(0.84, 0.76, neonGreen);
        g = mix(g, mix(vec3(l), g, satScale), 0.78 * min(s, 1.2));

        /* Gentle filmic S-curve for miniature contrast without crushing shadows. */
        vec3 sCurve = g * g * (3.0 - 2.0 * g);
        g = mix(g, sCurve, 0.14 * min(s, 1.2));

        /* Split-tone daylight: subtle cool slate-blue shadows x airy warm sun highs. */
        float l2 = dot(g, vec3(0.299, 0.587, 0.114));
        vec3 coolSh = vec3(0.93, 0.97, 1.06);
        vec3 warmHi = (biome == 0) ? vec3(1.06, 1.03, 0.96) : vec3(1.02, 1.04, 0.97);
        vec3 splitTone = mix(coolSh, warmHi, smoothstep(0.22, 0.72, l2));
        g *= mix(vec3(1.0), splitTone, 0.70 * min(s, 1.2));

        /* Soft airy atmospheric lift in deep darks so shadows stay readable & clean. */
        g = mix(g, g + vec3(0.015, 0.020, 0.028) * (1.0 - smoothstep(0.0, 0.35, l2)), 0.55 * min(s, 1.2));
    } else {
        /* Interiors / Dungeons / Cave of Flames: punchy HDR torch/lava contrast. */
        vec3 sCurve = g * g * (3.0 - 2.0 * g);
        g = mix(g, sCurve, 0.16 * min(s, 1.2));
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        g = mix(vec3(l), g, 1.0 + 0.08 * min(s, 1.2));
        vec3 tint = (biome == 2) ? vec3(1.03, 1.00, 0.95)
                  : (biome == 3) ? vec3(0.96, 1.00, 1.05)
                                 : vec3(1.06, 0.97, 0.92);
        g *= mix(vec3(1.0), tint, 0.55 * min(s, 1.2));
    }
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

    /* 1. Blend sharp 2.5D Diorama with 2-pass Tilt-Shift Bokeh DoF (STRICT 0.0 bypass in focal band!) */
    float coc = sceneRgba.a;
    vec3 dioramaRgb = sceneRgba.rgb;
    if (coc > 0.002 && dofStr > 0.001) {
        float dofMix = clamp(smoothstep(0.002, 0.78, coc) * dofStr, 0.0, 1.0);
        dioramaRgb = mix(dioramaRgb, dofRgba.rgb, dofMix);
    }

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
    if (inGbaRect && hudRgba.a > 0.02) {
        vec2 texel = 1.0 / max(params.logicalAndSwap.xy, vec2(1.0));
        vec4 hN = texture(uHudColor, clamp(sharpGbaUv + vec2(0.0, -texel.y), vec2(0.0), vec2(1.0)));
        vec4 hS = texture(uHudColor, clamp(sharpGbaUv + vec2(0.0,  texel.y), vec2(0.0), vec2(1.0)));
        vec4 hE = texture(uHudColor, clamp(sharpGbaUv + vec2( texel.x, 0.0), vec2(0.0), vec2(1.0)));
        vec4 hW = texture(uHudColor, clamp(sharpGbaUv + vec2(-texel.x, 0.0), vec2(0.0), vec2(1.0)));
        float nW = hN.a + hS.a + hE.a + hW.a;
        if (nW > 2.5) {
            vec3 avgN = (hN.rgb * hN.a + hS.rgb * hS.a + hE.rgb * hE.a + hW.rgb * hW.a) / nW;
            vec3 detail = clamp(hudRgba.rgb - avgN, vec3(-0.065), vec3(0.065));
            hudRgba.rgb = clamp(hudRgba.rgb + detail * 0.24, 0.0, 1.0);
            float lum = dot(hudRgba.rgb, vec3(0.299, 0.587, 0.114));
            hudRgba.rgb = clamp(mix(vec3(lum), hudRgba.rgb, 1.05), 0.0, 1.0);
        }
    }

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
