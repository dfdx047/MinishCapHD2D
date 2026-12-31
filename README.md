<p align="center">
  <img src="docs/media/banner_hero.png" alt="The Legend of Zelda: The Minish Cap — HD-2D Remaster (Diorama Mirage)" width="100%">
</p>

<p align="center">
  <strong>🇺🇸 English</strong> &nbsp;|&nbsp;
  <a href="README.pt-BR.md">🇧🇷 Português (Brasil)</a> &nbsp;|&nbsp;
  <a href="README.es.md">🇪🇸 Español</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Version-v1.2.0-2ecc71?style=for-the-badge" alt="Version v1.2.0">
  <img src="https://img.shields.io/github/downloads/dfdx047/MinishCapHD2D/total?style=for-the-badge&color=27ae60" alt="Total Downloads">
  <img src="https://img.shields.io/badge/Android-10%20--%2017%20(API%2029--37)-3ddc84?style=for-the-badge" alt="Android 10-17">
  <img src="https://img.shields.io/badge/Graphics-Vulkan%201.1%20HD--2D-f1c40f?style=for-the-badge" alt="Vulkan 1.1 HD-2D">
  <img src="https://img.shields.io/badge/Platforms-Windows%20%7C%20Linux%20%7C%20Android-3498db?style=for-the-badge" alt="Windows, Linux & Android">
  <img src="https://img.shields.io/badge/Performance-Up%20to%20120%2F144%2B%20FPS-9b59b6?style=for-the-badge" alt="120/144+ FPS">
  <img src="https://img.shields.io/badge/Languages-EN%20%7C%20PT--BR%20%7C%20ES-e67e22?style=for-the-badge" alt="EN / PT-BR / ES">
  <img src="https://img.shields.io/badge/License-GPL--3.0-27ae60?style=for-the-badge" alt="GPL-3.0">
</p>

---

## Overview

**The Legend of Zelda: The Minish Cap — HD-2D Remaster (*Diorama Mirage*)** is a native **Windows (`x86_64`)**, **Linux (`x86_64`)**, and **Android (`arm64-v8a` + ARM NEON)** open-source engine built on **C/C++**, **SDL3**, and **Vulkan 1.1**.

It preserves every crisp pixel and faithful color of the 2004 Game Boy Advance classic while introducing a full modern GPU **HD-2D Diorama Mirage** pipeline — organic real-time shadows, dynamic cloud cover, sunbeams, HDR water & lava shaders, atmospheric fog, floating particles, live 50/50 split comparison, up to **120/144+ FPS** with live VSync toggling, classic retro screen filters, and a modern **Jetpack Compose Android Launcher & Live Side Overlay**.

> **Official Announcement Trailer (1080p60):** Available on [YouTube (@DFDX47)](https://www.youtube.com/@DFDX47) and attached to the [GitHub Release v1.0.0](https://github.com/dfdx047/MinishCapHD2D/releases/tag/v1.0.0).
>
> **Full Release Notes:** Read the trilingual changelog in [CHANGELOG.md](CHANGELOG.md) | [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md) | [CHANGELOG.es.md](CHANGELOG.es.md).
>
> **Important Legal Notice:** This repository and its releases contain **ZERO copyrighted ROMs or BIOS files**. You must supply your own legally dumped **USA (`BZME`)** ROM of *The Legend of Zelda: The Minish Cap* (`SHA-1: b4bd50e4131b027c334547b4524e2dbbd4227130`). Built-in PT-BR text assets (`assets/lang/pt_br/`) are open-source community localization tables applied cleanly at runtime without bundling any Nintendo ROM. See [DISCLAIMER.md](DISCLAIMER.md).

---

## Before × After Gallery (Original GBA vs. HD-2D Diorama Mirage)

| Hyrule Field — Organic Sunlight & Cast Shadows | Minish Woods — Volumetric Canopy & Sunbeams |
| :---: | :---: |
| ![Hyrule Field Comparison](docs/media/compare_hyrule_field.jpg) | ![Minish Woods Comparison](docs/media/compare_minish_woods.jpg) |

| Lake Hylia — Animated HDR Water & Caustics | Deepwood Shrine — Atmospheric Dungeon Depth |
| :---: | :---: |
| ![Lake Hylia Comparison](docs/media/compare_lake_hylia.jpg) | ![Deepwood Shrine Showcase](docs/media/showcase_deepwood.jpg) |

| Cave of Flames — Incandescent Magma & Torches | Link's House — 100% Faithful Clean Interiors |
| :---: | :---: |
| ![Cave of Flames Showcase](docs/media/showcase_cave_flames.jpg) | ![Link's House Interior](docs/media/showcase_interior.jpg) |

---

## What's New in v1.1.0 — Real Hardware Showcase

| Organic Dappled Sunlight (Ultrawide 20:9 • 95 FPS Mali-G615) | Embedded PT-BR Translation & Pixel-Art HUD (Hyrule Town • 103 FPS) |
| :---: | :---: |
| ![Dappled Sunlight Ultrawide](docs/media/v110_dappled_sunlight_field.jpg) | ![Hyrule Town PT-BR](docs/media/v110_hyrule_town_ptbr.jpg) |

| Physical Interior Remaster + Live Day/Night Inside Rooms | Live 2.5D Extruded Mode Switch (0 Freezes • 108 FPS) |
| :---: | :---: |
| ![Smith's Forge Night Interior](docs/media/v110_interior_forge_night.jpg) | ![2.5D Extruded Live Mode](docs/media/v110_mode_25d_extruded.jpg) |

| Live Aspect Ratio & Custom Studio Overlay (105 FPS) | Xiaomi Mi A3 (Android 17 / Adreno 610 • Locked 60 FPS) |
| :---: | :---: |
| ![Live Side Overlay Aspect Ratio](docs/media/v110_side_overlay_live.jpg) | ![Xiaomi Mi A3 60 FPS](docs/media/v110_mia3_android17_60fps.jpg) |

| Native Expanded Portrait 1:1 Mode | Main-Tab PT-BR Selector (Android 10–17 Launcher) |
| :---: | :---: |
| <img src="docs/media/v110_portrait_expanded.jpg" width="280" alt="Native Expanded Portrait"> | <img src="docs/media/v110_launcher_ptbr.jpg" width="280" alt="PT-BR Launcher Selector"> |

---

## Android Launcher & Live In-Game Studio

| Hyrule Emerald & Picori Gold Launcher | Live Side Overlay at 120 FPS (Vulkan 1.1) | Local USA ROM Validator & PT-BR Patcher |
| :---: | :---: | :---: |
| ![Android Launcher](docs/media/android_launcher.jpg) | ![Live Side Overlay](docs/media/android_overlay_live.jpg) | ![ROM & PT-BR Patcher](docs/media/android_ptbr_showcase.jpg) |

---

## Key Features

### HD-2D *Diorama Mirage* Vulkan 1.1 Engine
- **Pixel-Silhouette Organic Shadows:** True multi-layer outdoor shadows cast from `BG1` & `OBJ` silhouettes with deterministic 5-tap smoothing — zero blocky artifacts, zero grain, zero pop-in.
- **Dynamic Atmosphere & Organic Dappled Sunlight:** Moving cloud shadows, world-space Pokémon-style dappled sunlight clearings (zero straight artificial lines; automatically off indoors/dungeons), low ground mist, and floating `✦` firefly/ember particles tuned per biome.
- **HDR Water & Magma Shaders:** Specular reflections, shoreline foam, and incandescent lava bloom in RGBA16F HDR (with automatic `R11G11B10F` / `RGBA8` fallback for all mobile GPUs).
- **Physical Interior Remaster + Full Day/Night Inside Rooms:** Atmospheric dimmed interiors where real physical sources (Smith's House forge + sparks, hearths, ovens, lamps, sunlit/moonlit windows & doorways) illuminate rooms with directional shadows and 8-tap Contact AO — fully synchronized with the live 6-phase Day/Night cycle.
- **Living World (Gusting Wind & 24-Min Day/Night Cycle):** Intermittent outdoor wind gusts swaying foliage canopies, tall grass, and ground wind streaks, plus a continuous 6-phase Day/Night spline (Dawn, Morning, Noon, Golden Hour, Dusk, Silver-Blue Moonlight Night with fireflies) with quick time presets.
- **Native Expanded Portrait & Stretch-Free Ultrawide (20:9 / 21:9):** True 1:1 vertical viewport expansion with dedicated ergonomic portrait touch controls, bottom-drawer Live Studio overlay, live Landscape ↔ Portrait rotation without restarting, and zero-stretch Ultrawide support.
- **Adreno 610 / Entry-Mobile Extreme Perf Fast Path:** CPU-MRT + 2-pass RGBA8 zero-spill mobile shaders delivering **60 FPS (16.5 ms)** on Xiaomi Mi A3 (Snapdragon 665 / Adreno 610) — a **32× speedup** from 1.9 FPS!
- **Complete Embedded PT-BR Translation + Pixel-Art HUD:** 100% of all 80 text tables (2,909 non-empty slots, 0 control-code errors, full Portuguese accents) + 15 pixel-art 4bpp HUD R/A/B button sprites (`Rolar`, `Falar`, `Abrir`, `Ler`, `Erguer`, `OPÇÕES`, etc.), selectable directly from the Android Launcher Main Tab or PC F8 menu (with external `.bps/.ips/.ups` patch priority preserved).
- **Full Manual Graphics Studio (Custom Profile):** Expose every knob individually in both Launcher & Live Side Overlay (`Light`, `Balanced`, `Maximum`, auto-`Custom`), with per-section & global reset, internal scale (`Auto / 1×–4×`), shadow/AO/bloom/lighting toggles, particle limit (`Off / 32–160`), and Interior Darkness / Light Strength sliders.
- **Dedicated Tilt-Shift Toggle:** Optional Diorama Tilt-Shift depth-of-field with true **zero-cost GPU bypass** when disabled.
- **Live 50/50 Split Comparison & Instant Original ↔ HD-2D Toggle:** Compare Original GBA and HD-2D side-by-side live without restarting (`F2` on Linux, Live Overlay on Android).

### Performance, Frame Pacing & Classic Screen Filters
- **Up to 120 / 144+ FPS + Live VSync:** Independent frame pacing (`30`, `60`, `90`, `120`, `144`, `Auto (Display)`, `Unlimited`) with live Vulkan swapchain switching (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) without speeding up game logic.
- **Full Classic Retro Shader Suite (PC & Android):** `LCD Grid`, `GBA Handheld`, `Scanlines`, `CRT Composite`, `CRT RF`, `Vignette`, and `GBA Color Correction`, with zero-cost GPU bypass when disabled.
- **ARM64 NEON Optimizations & 16 KB Page Alignment:** NEON-accelerated stereo PCM audio and height-map processing; `libmain.so` built with `-Wl,-z,max-page-size=16384` for full Android 15+ compatibility.

### Android Experience, Controls & External Translation Support
- **Jetpack Compose Launcher & Translucent Side Overlay:** 5 clean tabs (*Play*, *Graphics*, *Controls*, *ROM*, *About*), live trilingual UI switching (**EN / PT-BR / ES**), and a right-hand translucent in-game studio overlay (~40% width) so you watch every slider update the game in real time.
- **Liquid-Glass Touch Controls + Physical Gamepads:** Context-aware gameplay/menu touch icons, real-time on-screen button layout editor, `2x`/`3x` fast-forward toggle, quick save/load shortcuts, and automatic touch hide when a physical controller is connected (`L3+R3` or `Select+L1` opens the overlay).
- **Non-Destructive External Patcher (`.bps` / `.ips` / `.ups`):** Apply community translations (such as **PT-BR** with full accented glyph support and expanded 32 MB ROMs) locally without modifying your verified USA ROM, plus SAF `.sav` backup/restore.

---

## Installation & Usage

### Required Base ROM (Not Included)
You must provide your own legally dumped **USA** copy of *The Legend of Zelda: The Minish Cap*:
- **Region Code (`0xAC`):** `BZME` (USA)
- **Expected SHA-1:** `b4bd50e4131b027c334547b4524e2dbbd4227130`

### Android (`arm64-v8a` — Android 10–17 / API 29–37 / Vulkan 1.1)
1. Download `MinishCapHD2D-v1.2.0-android-arm64.apk` from the [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest) page and install it (built-in Auto-Updater keeps future versions up to date directly from the Launcher!).
2. Open **Minish Cap HD-2D** and go to the **ROM** tab.
3. Tap **Import USA ROM (`.gba` / `.zip`)** and select your legally dumped USA ROM — SHA-1 validation runs 100% locally.
4. *(Optional — PT-BR / External Translation)* Select **Português (Brasil)** directly on the **Play** tab, or tap **Apply Patch (`.bps` / `.ips` / `.ups`)** in the **ROM** tab to apply an external translation non-destructively.
5. Go to **Play** and tap **Enter Hyrule**! Press **Back** (or `L3+R3` / `Select+L1` on a gamepad) during gameplay to open the Live HD-2D Studio Overlay.

### Windows (`x86_64` — Pre-built Release)
1. Download and extract `MinishCapHD2D-v1.2.0-windows-x86_64.zip` from [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Copy your legally dumped USA ROM into the extracted folder as `baserom.gba`.
3. Double-click **`run.bat`** (or `tmc_pc.exe`) — zero extra DLLs needed.
   - Press **`F2`** to toggle **Original GBA ↔ HD-2D** live.
   - Press **`F8`** to open the desktop settings & HD-2D studio menu.

### Linux (`x86_64` — Universal AppImage or Native `.tar.gz`)
**Option A — Portable AppImage (Recommended):**
1. Download `MinishCapHD2D-v1.2.0-x86_64.AppImage` from [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Place your legally dumped USA ROM (`baserom.gba`) in the same folder (or `~/.local/share/MinishCapHD2D/baserom.gba`).
3. Make it executable and launch:
   ```bash
   chmod +x MinishCapHD2D-v1.2.0-x86_64.AppImage
   ./MinishCapHD2D-v1.2.0-x86_64.AppImage
   ```

**Option B — Native `.tar.gz` Archive:**
1. Download and extract `MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz` from [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest):
   ```bash
   tar -xzf MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz
   cd MinishCapHD2D-v1.2.0-linux-x86_64
   ```
2. Copy your legally dumped USA ROM into that folder as `baserom.gba`.
3. Launch with:
   ```bash
   ./run.sh
   ```
   - Press **`F2`** to toggle **Original GBA ↔ HD-2D** live.
   - Press **`F8`** to open the desktop settings & HD-2D studio menu.

### Linux (Building from Source)
Prerequisites: `python3`, `xmake`, `cmake`, `clang`/`gcc`, `sdl3`, `vulkan-headers`, `glslang`/`shaderc`, `libpng`, `fmt`, `nlohmann-json`.
```bash
git clone https://github.com/dfdx047/MinishCapHD2D.git
cd MinishCapHD2D
# Place your legally dumped USA ROM at ./baserom.gba
python3 build.py --usa
cd dist/USA && ./tmc_pc
```
For Android source builds (NDK r28 + Java 17 + Gradle), see [DOCS/ANDROID_PORT.md](DOCS/ANDROID_PORT.md).

---

## Performance Presets & Tested Devices

| Preset | Shadow Map | Particles | Target Hardware |
| :--- | :---: | :---: | :--- |
| **Light (*Leve*)** | `512 × 512` | 32 | Entry-level / older mid-range phones & handhelds |
| **Balanced (*Equilibrado*)** *(Default)* | `1024 × 1024` | 64 | Mid-range Snapdragon / Mali / Dimensity devices |
| **Maximum (*Máximo*)** | `2048 × 2048` | 128 | Flagship phones, high-end handhelds & Linux GPUs |

### Validated Hardware
- **Linux Desktop:** CachyOS (Wayland) · AMD Ryzen 9 7900X3D · NVIDIA RTX 4080 SUPER — locked 120–144+ FPS @ Maximum.
- **AYN Odin 3** *(Snapdragon 8 Elite / Adreno)* — locked **120 FPS** (`8.3 ms`, RGBA16F HDR) @ Maximum.
- **Retroid Pocket 5** *(Snapdragon 865 / Adreno 650)* — smooth **60 FPS** @ Balanced / Maximum.
- **POCO X6 Pro** *(Dimensity 8300-Ultra / Mali-G615)* — smooth **60–120 FPS** @ Balanced / Maximum.
- **Anbernic RG Cube** *(Unisoc T820 / Mali-G57)* — playable **60 FPS** @ Light / Balanced.
- **Xiaomi Mi A3** *(Snapdragon 665 / Adreno 610)* — playable **60 FPS** @ Light.

---

## Community & Support

- **GitHub Repository:** [github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)
- **Discord Community:** [discord.gg/nXSANX9V6k](https://discord.gg/nXSANX9V6k)
- **Support on Ko-fi:** [ko-fi.com/dfdx047](https://ko-fi.com/dfdx047)
- **YouTube:** [youtube.com/@DFDX47](https://www.youtube.com/@DFDX47)

---

## How to Credit

If you fork, redistribute, or reuse code authored by **DFD (dfdx047)** from MinishCapHD2D, keep [LICENSE](LICENSE), [NOTICE](NOTICE), [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md), the copyright/SPDX headers in files authored by **DFD (dfdx047)**, and the attribution in the **About** screen (GPLv3 **Section 7(b)** additional term for DFD (dfdx047)'s contributions only — see [NOTICE](NOTICE)), crediting **DFD (dfdx047)** ([https://github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)) alongside **Project Picori** (`999sian/tmc`) and all upstream contributors.

## Credits, Legal & License

- **Upstream Native Port:** [Project Picori (`999sian/tmc`)](https://github.com/999sian/tmc)
- **GBA Decompilation:** [zeldaret/tmc](https://github.com/zeldaret/tmc)
- **Changelogs:** [CHANGELOG.md](CHANGELOG.md) · [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md) · [CHANGELOG.es.md](CHANGELOG.es.md)
- **Legal Disclaimer:** [DISCLAIMER.md](DISCLAIMER.md)
- **License:** Distributed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE) and [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).
