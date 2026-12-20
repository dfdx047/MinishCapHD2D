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
    /* Clean filmic shoulder starting at 0.86: keeps normal sunlit colors (0..0.86)
     * 100% punchy, crisp & unflattened while rolling off extreme HDR peaks gracefully. */
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= 0.86) {
        return clamp(c, 0.0, 1.0);
    }
    float hi = peak - 0.86;
    float newPeak = 0.86 + (hi / (1.0 + hi * 2.40)) * 0.14;
    vec3 rolled = c * (newPeak / peak);
    float desat = smoothstep(0.88, 1.45, peak) * 0.18;
    float l = dot(rolled, vec3(0.299, 0.587, 0.114));
    return clamp(mix(rolled, vec3(l * 1.01, l * 1.01, l * 0.99), desat), 0.0, 1.0);
}

vec3 applyDioramaGrade(vec3 c, float strength, int biome) {
    if (strength <= 0.001) {
        return c;
    }
    vec3 g = c;
    float s = clamp(strength, 0.0, 1.5);

    if (biome == 0 || biome == 1) {
        /* Crisp Pokemon-style Daylight Grading:
         * - Preserves vibrant emerald grass & crisp black outlines while taming neon yellow
         *   dirt blowout into natural sunlit Hyrule sand (matches Pokemon reference roads!) */
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        float neonYellow = smoothstep(0.20, 0.62, min(g.r, g.g) - g.b);
        float neonGreen  = smoothstep(0.26, 0.68, g.g - max(g.r, g.b) * 0.84);
        float satScale = mix(1.00, 0.82, max(neonYellow * 0.90, neonGreen * 0.55));
        g = mix(g, mix(vec3(l), g, satScale), 0.78 * min(s, 1.15));

        /* Crisp miniature S-curve for clear sun-vs-shadow separation without lifting blacks. */
        vec3 sCurve = g * g * (3.0 - 2.0 * g);
        g = mix(g, sCurve, 0.12 * min(s, 1.15));

        /* Clean split-tone daylight: cool slate-blue shadows x neutral airy sunlit highs. */
        float l2 = dot(g, vec3(0.299, 0.587, 0.114));
        vec3 coolSh = vec3(0.92, 0.96, 1.07);
        vec3 warmHi = vec3(1.01, 1.01, 1.00);
        vec3 splitTone = mix(coolSh, warmHi, smoothstep(0.28, 0.74, l2));
        g *= mix(vec3(1.0), splitTone, 0.52 * min(s, 1.15));
    } else {
        /* Interiors / Dungeons / Cave of Flames: readable, clean contrast with vivid torches. */
        vec3 sCurve = g * g * (3.0 - 2.0 * g);
        g = mix(g, sCurve, 0.12 * min(s, 1.15));
        float l = dot(g, vec3(0.299, 0.587, 0.114));
        g = mix(vec3(l), g, 1.0 + 0.06 * min(s, 1.15));
        vec3 tint = (biome == 2) ? vec3(1.02, 1.00, 0.96)
                  : (biome == 3) ? vec3(0.97, 1.00, 1.04)
                                 : vec3(1.05, 0.98, 0.93);
        g *= mix(vec3(1.0), tint, 0.45 * min(s, 1.15));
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
