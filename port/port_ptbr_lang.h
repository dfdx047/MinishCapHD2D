// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "global.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize embedded Brazilian Portuguese (PT-BR) translation assets and
 * apply them to gTranslations[1] if requested via TMC_GAME_LANGUAGE=pt-BR or
 * Port_Config_GetEmbeddedPtBr(). Always yields to external ROM patches when
 * TMC_TRANSLATED_ROM=1. Safe to call on USA ROMs; no-op on other regions. */
void Port_PTBR_InitAndApply(void);

/* Dynamically toggle the embedded PT-BR translation on or off at runtime
 * (restores the original USA gTranslations[1] pointer when disabled).
 * Returns true if the requested state is now active. */
bool Port_PTBR_SetEnabled(bool enabled);

/* Returns true if the embedded PT-BR translation is currently active. */
bool Port_PTBR_IsActive(void);

/* Returns true if the embedded PT-BR asset binaries are available on this build/ROM. */
bool Port_PTBR_IsAvailable(void);

/* Called after Port_LoadTextsFromAssets() refreshes gTranslations[] so the
 * original pointer backup is updated and active PT-BR stays applied. */
void Port_PTBR_OnAssetsReloaded(void);

/* Returns pointer to the 12 4bpp GBA tiles (384 bytes) for the PT-BR HUD
 * R/A/B action sprite (actionId 1..15), or NULL if PT-BR is inactive or
 * actionId is out of range. */
const u32* Port_PTBR_GetHudActionTiles(u32 actionId);

#ifdef __cplusplus
}
#endif
