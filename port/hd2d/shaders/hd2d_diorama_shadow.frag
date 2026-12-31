// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#version 450
precision highp float;
precision highp int;
/*
 * hd2d_diorama_shadow.frag — Pass A: Depth-only alpha-cutout fragment shader
 * for the 3D Directional Shadow Map.
 *
 * Decodes live GBA VRAM / sub-tile maps / prop silhouette masks so tree
 * canopies, fences, bushes, signs, Link, NPCs, and enemies cast crisp,
 * pixel-accurate 3D shadow silhouettes.
 */

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uvec4 vParams;

layout(set = 2, binding = 0) uniform usampler2D uVram; // 256 x 384 R8_UINT
layout(set = 2, binding = 1) uniform usampler2D uMaps; // 128 x 256 R16_UINT
layout(set = 2, binding = 2) uniform sampler2D uMask;  // 256 x 256 R8 prop cutout atlas

uint vram8(uint a) {
    return texelFetch(uVram, ivec2(int(a & 255u), int((a >> 8) % 384u)), 0).r;
}

uint bgTexel(uint entry, uint charBase, bool bpp8, uint px, uint py) {
    uint tile = entry & 0x3FFu;
    if ((entry & 0x400u) != 0u) px = 7u - px;
    if ((entry & 0x800u) != 0u) py = 7u - py;
    if (bpp8) {
        return vram8(charBase + tile * 64u + py * 8u + px);
    }
    uint b = vram8(charBase + tile * 32u + py * 4u + (px >> 1));
    uint ci = (px & 1u) != 0u ? (b >> 4) : (b & 15u);
    return ci == 0u ? 0u : (entry >> 12) * 16u + ci;
}

void main() {
    uint kind = vParams.x & 15u;
    uint matFlags = vParams.x >> 4u;
    /* Decals (2D ground shadow ovals) never cast 3D shadows themselves. */
    if ((matFlags & 32u) != 0u) {
        discard;
    }

    ivec2 p = ivec2(floor(vUv));
    if (kind == 0u) {
        /* Clean solid architectural side walls are always opaque shadow casters. */
        if ((matFlags & 256u) != 0u) {
            return;
        }
        if (p.x < 0 || p.y < 0 || p.x >= 1024 || p.y >= 1024) {
            discard;
        }
        uint mslot = (vParams.w >> 8) & 511u;
        if (mslot != 0u) {
            mslot -= 1u;
            ivec2 mp = ivec2(int(mslot % 16u) * 16 + (p.x & 15), int(mslot / 16u) * 16 + (p.y & 15));
            if (texelFetch(uMask, mp, 0).r < 0.5) {
                discard;
            }
        }
        /* Closed solid box surfaces (bit 1 = fill-transparent) are always opaque. */
        if ((vParams.w & 2u) != 0u) {
            return;
        }
        uint entry = texelFetch(uMaps, ivec2(p.x >> 3, (p.y >> 3) + int(vParams.y)), 0).r;
        uint idx = bgTexel(entry, vParams.z, (vParams.w & 1u) != 0u, uint(p.x) & 7u, uint(p.y) & 7u);
        if (idx == 0u) {
            discard;
        }
        return;
    }

    if (kind == 1u) {
        bool b8 = (vParams.w & 256u) != 0u;
        ivec2 ssz = ivec2(int((vParams.w >> 9) & 7u) + 1, int((vParams.w >> 12) & 7u) + 1) * 8;
        if (p.x < 0 || p.y < 0 || p.x >= ssz.x || p.y >= ssz.y) {
            discard;
        }
        uint px = uint(p.x) & 7u, py = uint(p.y) & 7u;
        uint tile = vParams.y + (uint(p.y) >> 3) * (vParams.w & 255u) + (uint(p.x) >> 3) * (b8 ? 2u : 1u);
        uint base = 0x10000u + (tile & 1023u) * 32u;
        uint ci;
        if (b8) {
            ci = vram8(base + py * 8u + px);
        } else {
            uint b = vram8(base + py * 4u + (px >> 1));
            ci = (px & 1u) != 0u ? (b >> 4) : (b & 15u);
        }
        if (ci == 0u) {
            discard;
        }
        return;
    }

    discard;
}
