// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "port_ptbr_lang.h"
#include "port_runtime_config.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "region.h"
extern u32* gTranslations[];
}

namespace {

constexpr size_t kHudActionCount = 15;
constexpr size_t kHudActionTileBytes = 12 * 32; /* 384 bytes per action */
constexpr size_t kHudExpectedBytes = kHudActionCount * kHudActionTileBytes; /* 5760 bytes */

std::vector<u8> gPtbrTextsBuf;
std::vector<u8> gPtbrHudBuf;
u32* gOriginalUsaTranslation = nullptr;
bool gOriginalCaptured = false;
bool gAssetsLoaded = false;
bool gPtbrActive = false;
bool gExternalPatchPriority = false;

bool LoadBinaryAsset(const char* relPath, std::vector<u8>& out) {
    auto tryPath = [&](const std::string& p) -> bool {
        SDL_IOStream* io = SDL_IOFromFile(p.c_str(), "rb");
        if (!io) return false;
        Sint64 sz = SDL_GetIOSize(io);
        if (sz <= 0 || sz > 8 * 1024 * 1024) {
            SDL_CloseIO(io);
            return false;
        }
        out.resize(static_cast<size_t>(sz));
        size_t got = SDL_ReadIO(io, out.data(), out.size());
        SDL_CloseIO(io);
        if (got != out.size()) {
            out.clear();
            return false;
        }
        return true;
    };

    /* 1. Android APK assets path: "lang/pt_br/..." */
    if (tryPath(relPath)) return true;

    /* 2. Relative PC working directory: "assets/lang/pt_br/..." */
    if (tryPath(std::string("assets/") + relPath)) return true;

    /* 3. Next to executable via SDL_GetBasePath() */
    const char* base = SDL_GetBasePath();
    if (base && base[0] != '\0') {
        if (tryPath(std::string(base) + "assets/" + relPath)) return true;
        if (tryPath(std::string(base) + relPath)) return true;
    }

    /* 4. Android internal data dir fallback if present */
    const char* dataDir = std::getenv("TMC_ANDROID_DATA_DIR");
    if (dataDir && dataDir[0] != '\0') {
        if (tryPath(std::string(dataDir) + "/assets/" + relPath)) return true;
    }

    return false;
}

bool EnsureAssetsLoaded() {
    if (gAssetsLoaded) return true;
    if (!LoadBinaryAsset("lang/pt_br/texts_ptbr.bin", gPtbrTextsBuf)) {
        fprintf(stderr, "[ptbr] texts_ptbr.bin not found (embedded PT-BR unavailable)\n");
        return false;
    }
    if (gPtbrTextsBuf.size() < 80 * 4) {
        fprintf(stderr, "[ptbr] texts_ptbr.bin invalid size (%zu bytes)\n", gPtbrTextsBuf.size());
        gPtbrTextsBuf.clear();
        return false;
    }
    if (!LoadBinaryAsset("lang/pt_br/hud_actions_ptbr.bin", gPtbrHudBuf) ||
        gPtbrHudBuf.size() != kHudExpectedBytes) {
        fprintf(stderr, "[ptbr] hud_actions_ptbr.bin missing or invalid size (%zu)\n", gPtbrHudBuf.size());
        gPtbrHudBuf.clear();
    }
    gAssetsLoaded = true;
    fprintf(stderr, "[ptbr] Loaded embedded PT-BR assets: texts=%zu bytes, hud=%zu bytes\n",
            gPtbrTextsBuf.size(), gPtbrHudBuf.size());
    return true;
}

bool EnvRequestsPtbr() {
    const char* env = std::getenv("TMC_GAME_LANGUAGE");
    if (!env || env[0] == '\0') return false;
    return (std::strncmp(env, "pt", 2) == 0 || std::strncmp(env, "PT", 2) == 0);
}

bool EnvExplicitlySet() {
    const char* env = std::getenv("TMC_GAME_LANGUAGE");
    return (env != nullptr && env[0] != '\0');
}

} // namespace

extern "C" void Port_PTBR_InitAndApply(void) {
    const char* translatedEnv = std::getenv("TMC_TRANSLATED_ROM");
    gExternalPatchPriority = (translatedEnv && translatedEnv[0] == '1');

    if (gActiveRegion != TMC_REGION_USA) {
        gPtbrActive = false;
        return;
    }

    if (!gOriginalCaptured && gTranslations[1] != nullptr) {
        gOriginalUsaTranslation = gTranslations[1];
        gOriginalCaptured = true;
    }

    if (gExternalPatchPriority) {
        gPtbrActive = false;
        fprintf(stderr, "[ptbr] TMC_TRANSLATED_ROM=1: external ROM patch has priority over embedded PT-BR.\n");
        return;
    }

    /* Always preload availability so UI menus know if embedded PT-BR can be toggled live. */
    const bool ok = EnsureAssetsLoaded();
    if (!ok) {
        gPtbrActive = false;
        return;
    }

    const bool wantPtbr = EnvExplicitlySet() ? EnvRequestsPtbr() : Port_Config_GetEmbeddedPtBr();
    Port_PTBR_SetEnabled(wantPtbr);
}

extern "C" bool Port_PTBR_SetEnabled(bool enabled) {
    if (gActiveRegion != TMC_REGION_USA || gExternalPatchPriority) {
        gPtbrActive = false;
        return false;
    }

    if (!gOriginalCaptured && gTranslations[1] != nullptr) {
        gOriginalUsaTranslation = gTranslations[1];
        gOriginalCaptured = true;
    }

    if (enabled) {
        if (!EnsureAssetsLoaded()) {
            gPtbrActive = false;
            return false;
        }
        gTranslations[1] = reinterpret_cast<u32*>(gPtbrTextsBuf.data());
        gPtbrActive = true;
        fprintf(stderr, "[ptbr] Embedded PT-BR translation ACTIVE (80 tables, HUD sprites=%s)\n",
                gPtbrHudBuf.size() == kHudExpectedBytes ? "yes" : "no");
        return true;
    } else {
        if (gOriginalCaptured && gOriginalUsaTranslation != nullptr) {
            gTranslations[1] = gOriginalUsaTranslation;
        }
        gPtbrActive = false;
        fprintf(stderr, "[ptbr] Restored original USA English text tables.\n");
        return false;
    }
}

extern "C" bool Port_PTBR_IsActive(void) {
    return gPtbrActive;
}

extern "C" bool Port_PTBR_IsAvailable(void) {
    if (gActiveRegion != TMC_REGION_USA || gExternalPatchPriority) return false;
    return EnsureAssetsLoaded();
}

extern "C" void Port_PTBR_OnAssetsReloaded(void) {
    if (gActiveRegion != TMC_REGION_USA || gExternalPatchPriority) return;
    if (gTranslations[1] != nullptr &&
        gTranslations[1] != reinterpret_cast<u32*>(gPtbrTextsBuf.data())) {
        gOriginalUsaTranslation = gTranslations[1];
        gOriginalCaptured = true;
    }
    if (gPtbrActive && !gPtbrTextsBuf.empty()) {
        gTranslations[1] = reinterpret_cast<u32*>(gPtbrTextsBuf.data());
        fprintf(stderr, "[ptbr] Re-applied embedded PT-BR after asset reload.\n");
    }
}

extern "C" const u32* Port_PTBR_GetHudActionTiles(u32 actionId) {
    if (!gPtbrActive || gPtbrHudBuf.size() != kHudExpectedBytes) return nullptr;
    if (actionId < 1 || actionId > kHudActionCount) return nullptr;
    const size_t offset = static_cast<size_t>(actionId - 1) * kHudActionTileBytes;
    return reinterpret_cast<const u32*>(gPtbrHudBuf.data() + offset);
}
