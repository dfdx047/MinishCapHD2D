// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_particles.h — Fixed-pool, zero-allocation native-resolution HD 2D
 * particle system (Vulkan 1.1 / mobile budget aware).
 *
 * Particles live in world coordinates so they never slide with camera scroll,
 * and build a flat vertex array in NDC space for direct single-draw GPU rendering.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Hd2dWorldSnapshot;
struct Hd2dConfig;

#define HD2D_MAX_PARTICLES 160
#define HD2D_MAX_PARTICLE_VERTS (HD2D_MAX_PARTICLES * 6)

/* 40-byte vertex matching hd2d_particle.vert layout(location = 0..3). */
typedef struct Hd2dParticleVertex {
    float ndc_x, ndc_y;
    float local_u, local_v;
    float r, g, b, a;
    float shape_type, phase;
} Hd2dParticleVertex;

void Hd2d_Particles_Reset(void);

/* Step simulation and fill `out_verts` with up to HD2D_MAX_PARTICLE_VERTS vertices.
 * Returns the number of vertices written (multiple of 6) and optionally active count. */
int Hd2d_Particles_UpdateAndBuild(const struct Hd2dWorldSnapshot* world, const struct Hd2dConfig* cfg, int logical_w,
                                  int logical_h, float dt_sec, Hd2dParticleVertex* out_verts, int* out_active_count);

#ifdef __cplusplus
}
#endif
