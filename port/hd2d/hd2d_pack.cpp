// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_pack.cpp — Portable SDL_IOFromFile + libpng loader for optional HD
 * Texture/Material Packs (`hd2d_packs/manifest.json`).
 */

#include "hd2d_pack.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <nlohmann/json.hpp>
#include <png.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct PackOverrideEntry {
    int area_id = -1;    /* -1 = wildcard */
    int tileset_id = -1; /* -1 = wildcard */
    std::string label;
    std::string albedo_path;
    std::string normal_path;
    std::string rough_em_path;
    float albedo_weight = 0.0f;
    float normal_weight = 0.0f;
    float rough_em_weight = 0.0f;
    float tile_scale = 64.0f;

    bool attempted_load = false;
    SDL_GPUTexture* albedo_tex = nullptr;
    SDL_GPUTexture* normal_tex = nullptr;
    SDL_GPUTexture* rough_em_tex = nullptr;
};

struct PackState {
    bool initialized = false;
    bool manifest_found = false;
    std::string root_prefix;
    std::string pack_name = "Procedural World-Space (No external pack)";
    std::string active_label;
    bool active_bound = false;
    std::vector<PackOverrideEntry> overrides;

    SDL_GPUTexture* fallback_albedo = nullptr;
    SDL_GPUTexture* fallback_normal = nullptr;
    SDL_GPUTexture* fallback_rough = nullptr;
    bool fallbacks_uploaded = false;
};

PackState sPack;

struct PngIoCursor {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t offset = 0;
};

void PngReadCallback(png_structp png_ptr, png_bytep out_bytes, png_size_t byte_count) {
    auto* cur = static_cast<PngIoCursor*>(png_get_io_ptr(png_ptr));
    if (!cur || cur->offset + byte_count > cur->size) {
        png_error(png_ptr, "EOF in HD-2D pack PNG");
        return;
    }
    std::memcpy(out_bytes, cur->data + cur->offset, byte_count);
    cur->offset += byte_count;
}

bool ReadFileViaSdlIo(const std::string& path, std::vector<uint8_t>* outBytes) {
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
    if (!io) {
        return false;
    }
    Sint64 sz = SDL_GetIOSize(io);
    if (sz <= 0 || sz > 32 * 1024 * 1024) {
        SDL_CloseIO(io);
        return false;
    }
    outBytes->resize((size_t)sz);
    size_t got = SDL_ReadIO(io, outBytes->data(), (size_t)sz);
    SDL_CloseIO(io);
    return got == (size_t)sz;
}

bool DecodePngRgba8(const std::vector<uint8_t>& bytes, int* outW, int* outH, std::vector<uint8_t>* outRgba) {
    if (bytes.size() < 8 || png_sig_cmp(bytes.data(), 0, 8) != 0) {
        return false;
    }
    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png_ptr) {
        return false;
    }
    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) {
        png_destroy_read_struct(&png_ptr, nullptr, nullptr);
        return false;
    }
    if (setjmp(png_jmpbuf(png_ptr))) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        return false;
    }

    PngIoCursor cur{ bytes.data(), bytes.size(), 0 };
    png_set_read_fn(png_ptr, &cur, PngReadCallback);
    png_read_info(png_ptr, info_ptr);

    png_uint_32 w = 0, h = 0;
    int bit_depth = 0, color_type = 0;
    png_get_IHDR(png_ptr, info_ptr, &w, &h, &bit_depth, &color_type, nullptr, nullptr, nullptr);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        return false;
    }

    if (bit_depth == 16) {
        png_set_strip_16(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
        png_set_expand_gray_1_2_4_to_8(png_ptr);
    }
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS)) {
        png_set_tRNS_to_alpha(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png_ptr);
    }
    png_read_update_info(png_ptr, info_ptr);

    outRgba->resize((size_t)w * (size_t)h * 4u);
    std::vector<png_bytep> rows(h);
    for (png_uint_32 y = 0; y < h; ++y) {
        rows[y] = outRgba->data() + (size_t)y * (size_t)w * 4u;
    }
    png_read_image(png_ptr, rows.data());
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);

    *outW = (int)w;
    *outH = (int)h;
    return true;
}

SDL_GPUTexture* CreateAndUploadRgba8(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, int w, int h,
                                     const uint8_t* rgba) {
    SDL_GPUTextureCreateInfo tci;
    SDL_zero(tci);
    tci.type = SDL_GPU_TEXTURETYPE_2D;
    tci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    tci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    tci.width = (Uint32)w;
    tci.height = (Uint32)h;
    tci.layer_count_or_depth = 1;
    tci.num_levels = 1;
    tci.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* tex = SDL_CreateGPUTexture(dev, &tci);
    if (!tex) {
        return nullptr;
    }

    const Uint32 byteSize = (Uint32)(w * h * 4);
    SDL_GPUTransferBufferCreateInfo tbci;
    SDL_zero(tbci);
    tbci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbci.size = byteSize;
    SDL_GPUTransferBuffer* xfer = SDL_CreateGPUTransferBuffer(dev, &tbci);
    if (!xfer) {
        SDL_ReleaseGPUTexture(dev, tex);
        return nullptr;
    }
    void* mapped = SDL_MapGPUTransferBuffer(dev, xfer, false);
    if (mapped) {
        std::memcpy(mapped, rgba, byteSize);
        SDL_UnmapGPUTransferBuffer(dev, xfer);

        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        if (cp) {
            SDL_GPUTextureTransferInfo src;
            SDL_zero(src);
            src.transfer_buffer = xfer;
            src.offset = 0;
            src.pixels_per_row = (Uint32)w;
            src.rows_per_layer = (Uint32)h;

            SDL_GPUTextureRegion dst;
            SDL_zero(dst);
            dst.texture = tex;
            dst.w = (Uint32)w;
            dst.h = (Uint32)h;
            dst.d = 1;

            SDL_UploadToGPUTexture(cp, &src, &dst, false);
            SDL_EndGPUCopyPass(cp);
        }
    }
    SDL_ReleaseGPUTransferBuffer(dev, xfer);
    return tex;
}

SDL_GPUTexture* LoadPackTexture(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, const std::string& relPath) {
    if (relPath.empty()) {
        return nullptr;
    }
    std::vector<uint8_t> fileBytes;
    const std::string fullPath = sPack.root_prefix + relPath;
    if (!ReadFileViaSdlIo(fullPath, &fileBytes)) {
        return nullptr;
    }
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!DecodePngRgba8(fileBytes, &w, &h, &rgba)) {
        return nullptr;
    }
    return CreateAndUploadRgba8(dev, cmd, w, h, rgba.data());
}

void ReleaseOverrideTextures(SDL_GPUDevice* dev) {
    for (auto& ov : sPack.overrides) {
        if (ov.albedo_tex) {
            SDL_ReleaseGPUTexture(dev, ov.albedo_tex);
            ov.albedo_tex = nullptr;
        }
        if (ov.normal_tex) {
            SDL_ReleaseGPUTexture(dev, ov.normal_tex);
            ov.normal_tex = nullptr;
        }
        if (ov.rough_em_tex) {
            SDL_ReleaseGPUTexture(dev, ov.rough_em_tex);
            ov.rough_em_tex = nullptr;
        }
        ov.attempted_load = false;
    }
}

void ScanManifest(void) {
    sPack.manifest_found = false;
    sPack.overrides.clear();
    sPack.root_prefix.clear();
    sPack.pack_name = "Procedural World-Space (No external pack)";
    sPack.active_label.clear();
    sPack.active_bound = false;

    std::vector<std::string> candidates;
    candidates.push_back("hd2d_packs/");
    if (const char* base = SDL_GetBasePath()) {
        candidates.push_back(std::string(base) + "hd2d_packs/");
    }
    if (char* pref = SDL_GetPrefPath("picori", "tmc")) {
        candidates.push_back(std::string(pref) + "hd2d_packs/");
        SDL_free(pref);
    }

    std::vector<uint8_t> manifestBytes;
    for (const auto& prefix : candidates) {
        if (ReadFileViaSdlIo(prefix + "manifest.json", &manifestBytes)) {
            sPack.root_prefix = prefix;
            sPack.manifest_found = true;
            break;
        }
    }

    if (!sPack.manifest_found) {
        return;
    }

    try {
        std::string text(manifestBytes.begin(), manifestBytes.end());
        nlohmann::json j = nlohmann::json::parse(text);
        if (j.contains("name") && j["name"].is_string()) {
            sPack.pack_name = j["name"].get<std::string>();
        } else {
            sPack.pack_name = "Custom HD-2D Pack";
        }
        if (j.contains("overrides") && j["overrides"].is_array()) {
            for (const auto& item : j["overrides"]) {
                if (!item.is_object()) {
                    continue;
                }
                PackOverrideEntry e;
                if (item.contains("area_id") && item["area_id"].is_number_integer()) {
                    e.area_id = item["area_id"].get<int>();
                }
                if (item.contains("tileset_id") && item["tileset_id"].is_number_integer()) {
                    e.tileset_id = item["tileset_id"].get<int>();
                }
                if (item.contains("label") && item["label"].is_string()) {
                    e.label = item["label"].get<std::string>();
                }
                if (item.contains("albedo") && item["albedo"].is_string()) {
                    e.albedo_path = item["albedo"].get<std::string>();
                    e.albedo_weight = 0.85f;
                }
                if (item.contains("normal") && item["normal"].is_string()) {
                    e.normal_path = item["normal"].get<std::string>();
                    e.normal_weight = 0.85f;
                }
                if (item.contains("roughness_emissive") && item["roughness_emissive"].is_string()) {
                    e.rough_em_path = item["roughness_emissive"].get<std::string>();
                    e.rough_em_weight = 0.85f;
                }
                if (item.contains("blend_weight") && item["blend_weight"].is_number()) {
                    float w = std::max(0.0f, std::min(1.0f, item["blend_weight"].get<float>()));
                    if (!e.albedo_path.empty()) e.albedo_weight = w;
                    if (!e.normal_path.empty()) e.normal_weight = w;
                    if (!e.rough_em_path.empty()) e.rough_em_weight = w;
                }
                if (item.contains("tile_scale") && item["tile_scale"].is_number()) {
                    e.tile_scale = std::max(8.0f, std::min(512.0f, item["tile_scale"].get<float>()));
                }
                sPack.overrides.push_back(std::move(e));
            }
        }
        std::fprintf(stderr, "[hd2d] loaded HD texture pack '%s' (%zu overrides)\n", sPack.pack_name.c_str(),
                     sPack.overrides.size());
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "[hd2d] hd2d_packs/manifest.json parse error: %s\n", ex.what());
        sPack.manifest_found = false;
        sPack.overrides.clear();
    }
}

void EnsureFallbacks(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd) {
    if (sPack.fallbacks_uploaded || !dev || !cmd) {
        return;
    }
    const uint8_t zeroRgba[4] = { 0, 0, 0, 0 };
    const uint8_t flatNorm[4] = { 128, 128, 255, 0 };
    const uint8_t neutRough[4] = { 180, 0, 0, 0 };

    sPack.fallback_albedo = CreateAndUploadRgba8(dev, cmd, 1, 1, zeroRgba);
    sPack.fallback_normal = CreateAndUploadRgba8(dev, cmd, 1, 1, flatNorm);
    sPack.fallback_rough = CreateAndUploadRgba8(dev, cmd, 1, 1, neutRough);
    sPack.fallbacks_uploaded = (sPack.fallback_albedo && sPack.fallback_normal && sPack.fallback_rough);
}

} // namespace

extern "C" void Hd2d_Pack_GetStatus(Hd2dPackStatus* out) {
    if (!out) {
        return;
    }
    std::memset(out, 0, sizeof(*out));
    out->manifest_found = sPack.manifest_found;
    out->override_count = (int)sPack.overrides.size();
    out->active_override_bound = sPack.active_bound;
    std::snprintf(out->pack_name, sizeof(out->pack_name), "%s", sPack.pack_name.c_str());
    std::snprintf(out->active_label, sizeof(out->active_label), "%s", sPack.active_label.c_str());
}

bool Hd2d_Pack_Init(SDL_GPUDevice* dev) {
    (void)dev;
    if (sPack.initialized) {
        return true;
    }
    ScanManifest();
    sPack.initialized = true;
    return true;
}

void Hd2d_Pack_Shutdown(SDL_GPUDevice* dev) {
    if (dev) {
        ReleaseOverrideTextures(dev);
        if (sPack.fallback_albedo) {
            SDL_ReleaseGPUTexture(dev, sPack.fallback_albedo);
            sPack.fallback_albedo = nullptr;
        }
        if (sPack.fallback_normal) {
            SDL_ReleaseGPUTexture(dev, sPack.fallback_normal);
            sPack.fallback_normal = nullptr;
        }
        if (sPack.fallback_rough) {
            SDL_ReleaseGPUTexture(dev, sPack.fallback_rough);
            sPack.fallback_rough = nullptr;
        }
    }
    sPack.fallbacks_uploaded = false;
    sPack.overrides.clear();
    sPack.manifest_found = false;
    sPack.active_bound = false;
    sPack.initialized = false;
}

void Hd2d_Pack_Reload(SDL_GPUDevice* dev) {
    if (dev) {
        ReleaseOverrideTextures(dev);
    }
    ScanManifest();
}

Hd2dPackGpuBindings Hd2d_Pack_Resolve(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, int area_id, int tileset_id) {
    EnsureFallbacks(dev, cmd);

    Hd2dPackGpuBindings out;
    out.albedo_tex = sPack.fallback_albedo;
    out.normal_tex = sPack.fallback_normal;
    out.rough_em_tex = sPack.fallback_rough;
    out.albedo_weight = 0.0f;
    out.normal_weight = 0.0f;
    out.rough_em_weight = 0.0f;
    out.tile_scale = 64.0f;
    sPack.active_bound = false;
    sPack.active_label.clear();

    if (!sPack.manifest_found || sPack.overrides.empty()) {
        return out;
    }

    PackOverrideEntry* best = nullptr;
    int bestScore = -1;
    for (auto& ov : sPack.overrides) {
        const bool areaMatch = (ov.area_id < 0 || ov.area_id == area_id);
        const bool tsMatch = (ov.tileset_id < 0 || ov.tileset_id == tileset_id);
        if (!areaMatch || !tsMatch) {
            continue;
        }
        const int score = (ov.area_id >= 0 ? 2 : 0) + (ov.tileset_id >= 0 ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            best = &ov;
        }
    }

    if (!best) {
        return out;
    }

    if (!best->attempted_load) {
        best->attempted_load = true;
        best->albedo_tex = LoadPackTexture(dev, cmd, best->albedo_path);
        best->normal_tex = LoadPackTexture(dev, cmd, best->normal_path);
        best->rough_em_tex = LoadPackTexture(dev, cmd, best->rough_em_path);
    }

    if (best->albedo_tex) {
        out.albedo_tex = best->albedo_tex;
        out.albedo_weight = best->albedo_weight;
        sPack.active_bound = true;
    }
    if (best->normal_tex) {
        out.normal_tex = best->normal_tex;
        out.normal_weight = best->normal_weight;
        sPack.active_bound = true;
    }
    if (best->rough_em_tex) {
        out.rough_em_tex = best->rough_em_tex;
        out.rough_em_weight = best->rough_em_weight;
        sPack.active_bound = true;
    }
    out.tile_scale = best->tile_scale;
    if (sPack.active_bound) {
        sPack.active_label = best->label.empty() ? "Override Active" : best->label;
    }
    return out;
}
