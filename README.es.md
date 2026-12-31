<p align="center">
  <img src="docs/media/banner_hero.png" alt="The Legend of Zelda: The Minish Cap — Remaster HD-2D (Diorama Mirage)" width="100%">
</p>

<p align="center">
  <a href="README.md">🇺🇸 English</a> &nbsp;|&nbsp;
  <a href="README.pt-BR.md">🇧🇷 Português (Brasil)</a> &nbsp;|&nbsp;
  <strong>🇪🇸 Español</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Versi%C3%B3n-v1.2.0-2ecc71?style=for-the-badge" alt="Versión v1.2.0">
  <img src="https://img.shields.io/github/downloads/dfdx047/MinishCapHD2D/total?style=for-the-badge&color=27ae60" alt="Total Downloads">
  <img src="https://img.shields.io/badge/Android-10%20--%2017%20(API%2029--37)-3ddc84?style=for-the-badge" alt="Android 10-17">
  <img src="https://img.shields.io/badge/Gr%C3%A1ficos-Vulkan%201.1%20HD--2D-f1c40f?style=for-the-badge" alt="Vulkan 1.1 HD-2D">
  <img src="https://img.shields.io/badge/Plataformas-Windows%20%7C%20Linux%20%7C%20Android-3498db?style=for-the-badge" alt="Windows, Linux & Android">
  <img src="https://img.shields.io/badge/Rendimiento-Hasta%20120%2F144%2B%20FPS-9b59b6?style=for-the-badge" alt="Hasta 120/144+ FPS">
  <img src="https://img.shields.io/badge/Idiomas-ES%20%7C%20EN%20%7C%20PT--BR-e67e22?style=for-the-badge" alt="ES / EN / PT-BR">
  <img src="https://img.shields.io/badge/Licencia-GPL--3.0-27ae60?style=for-the-badge" alt="GPL-3.0">
</p>

---

## Descripción General

**The Legend of Zelda: The Minish Cap — Remaster HD-2D (*Diorama Mirage*)** es un motor nativo de código abierto para **Windows (`x86_64`)**, **Linux (`x86_64`)** y **Android (`arm64-v8a` + ARM NEON)** desarrollado en **C/C++**, **SDL3** y **Vulkan 1.1**.

Conserva el pixel art nítido y la paleta fiel del clásico de Game Boy Advance (2004), añadiendo un pipeline gráfico moderno en GPU **HD-2D Diorama Mirage**: sombras orgánicas en tiempo real, nubes dinámicas, rayos de sol, shaders de agua y lava en HDR, niebla baja, partículas flotantes, comparación 50/50 en vivo, hasta **120/144+ FPS** con VSync en tiempo real, filtros clásicos de pantalla y un **Launcher Android en Jetpack Compose con Overlay Lateral en vivo**.

> **Tráiler Oficial de Anuncio (1080p60):** Disponible en [YouTube (@DFDX47)](https://www.youtube.com/@DFDX47) y adjunto en [GitHub Release v1.0.0](https://github.com/dfdx047/MinishCapHD2D/releases/tag/v1.0.0).
>
> **Notas Completas de Versión:** Consulta el changelog trilingüe en [CHANGELOG.es.md](CHANGELOG.es.md) | [CHANGELOG.md](CHANGELOG.md) | [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md).
>
> **Aviso Legal Importante:** Este repositorio y sus lanzamientos contienen **CERO ROMs ni BIOS con derechos de autor**. Debes aportar tu propia ROM **USA (`BZME`)** extraída legalmente de *The Legend of Zelda: The Minish Cap* (`SHA-1: b4bd50e4131b027c334547b4524e2dbbd4227130`). Los archivos de localización PT-BR integrados (`assets/lang/pt_br/`) se aplican en tiempo de ejecución sin incluir ninguna ROM de Nintendo. Consulta [DISCLAIMER.md](DISCLAIMER.md).

---

## Comparativa Antes × Después (GBA Original vs. HD-2D Diorama Mirage)

| Hyrule Field — Luz Solar y Sombras Orgánicas | Minish Woods — Follaje Volumétrico y Rayos de Sol |
| :---: | :---: |
| ![Comparativa Hyrule Field](docs/media/compare_hyrule_field.jpg) | ![Comparativa Minish Woods](docs/media/compare_minish_woods.jpg) |

| Lake Hylia — Agua HDR Animada y Cáusticas | Deepwood Shrine — Atmósfera de Mazmorra |
| :---: | :---: |
| ![Comparativa Lake Hylia](docs/media/compare_lake_hylia.jpg) | ![Deepwood Shrine](docs/media/showcase_deepwood.jpg) |

| Cave of Flames — Magma Incandescente y Antorchas | Casa de Link — Interiores 100% Fieles y Limpios |
| :---: | :---: |
| ![Cave of Flames](docs/media/showcase_cave_flames.jpg) | ![Interior Casa de Link](docs/media/showcase_interior.jpg) |

---

## Novedades de v1.1.0 — Galería en Hardware Real

| Claros Orgánicos de Sol (Ultrawide 20:9 • 95 FPS Mali-G615) | Traducción PT-BR Integrada + HUD Pixel Art (Ciudad de Hyrule • 103 FPS) |
| :---: | :---: |
| ![Claros Orgánicos Ultrawide](docs/media/v110_dappled_sunlight_field.jpg) | ![Ciudad de Hyrule PT-BR](docs/media/v110_hyrule_town_ptbr.jpg) |

| Remaster Físico de Interiores + Día/Noche Interno (Fragua de Noche) | Cambio en Vivo a 2.5D Extruido (0 Congelaciones • 108 FPS) |
| :---: | :---: |
| ![Fragua de Smith de Noche](docs/media/v110_interior_forge_night.jpg) | ![Modo 2.5D Extruido en Vivo](docs/media/v110_mode_25d_extruded.jpg) |

| Cambio de Proporción de Pantalla y Estudio en Vivo (105 FPS) | Xiaomi Mi A3 (Android 17 / Adreno 610 • 60 FPS Fijos) |
| :---: | :---: |
| ![Overlay Lateral Proporción en Vivo](docs/media/v110_side_overlay_live.jpg) | ![Xiaomi Mi A3 60 FPS](docs/media/v110_mia3_android17_60fps.jpg) |

| Modo Retrato Nativo Expandido 1:1 | Selector de Idioma en Pestaña Principal (Android 10–17) |
| :---: | :---: |
| <img src="docs/media/v110_portrait_expanded.jpg" width="280" alt="Modo Retrato Expandido"> | <img src="docs/media/v110_launcher_ptbr.jpg" width="280" alt="Launcher PT-BR"> |

---

## Launcher Android y Estudio HD-2D en Vivo

| Launcher *Hyrule Emerald & Picori Gold* | Overlay Lateral en Vivo a 120 FPS (Vulkan 1.1) | Validador Local de ROM USA y Parcheador Externo |
| :---: | :---: | :---: |
| ![Launcher Android](docs/media/android_launcher.jpg) | ![Overlay Lateral en Vivo](docs/media/android_overlay_live.jpg) | ![ROM y Parches Externos](docs/media/android_ptbr_showcase.jpg) |

---

## Características Principales

### Motor HD-2D *Diorama Mirage* (Vulkan 1.1)
- **Sombras Orgánicas por Silueta Real:** Sombras exteriores multicapa proyectadas desde las siluetas reales de `BG1` y `OBJ` con suavizado determinista de 5 muestras — sin bloques 16×16, sin ruido y sin cortes en los bordes.
- **Atmósfera Dinámica y Claros Orgánicos de Sol (*Dappled Sunlight*):** Sombras de nubes en movimiento, claros irregulares de sol en *world-space* estilo Pokémon (cero líneas rectas artificiales; desactivado en interiores/mazmorras), niebla baja y partículas `✦` ajustadas por bioma.
- **Shaders de Agua y Magma en HDR:** Reflejos especulares, espuma costera y bloom de lava en RGBA16F (con respaldo automático `R11G11B10F` / `RGBA8` para todas las GPUs móviles).
- **Remaster Físico de Interiores + Día/Noche Interno:** Interiores más íntimos donde fuentes reales (fragua de Smith con chispas, chimeneas, hornos, lámparas y ventanas/puertas solares o bajo luz de luna) iluminan la sala con sombras direccionales y Contact AO en sincronía con el ciclo Día/Noche.
- **Mundo Vivo (Viento en Ráfagas y Ciclo Día/Noche de 24 min):** Ráfagas intermitentes que mecen copas de árboles y hierba alta + ciclo continuo de 6 fases con atajos rápidos.
- **Modo Retrato Nativo Expandido y Ultrawide 20:9/21:9 sin Estirar:** Rotación en vivo Paisaje ↔ Retrato sin reiniciar y controles verticales dedicados.
- **Optimización Extrema Móvil (Adreno 610 / Mi A3):** Pipeline rápido CPU-MRT + 2-pass RGBA8 logrando **60–61 FPS (16.5 ms)** en Xiaomi Mi A3 (ganancia de **32×**).
- **Traducción PT-BR 100% Integrada + HUD Pixel Art:** 80/80 tablas completas con acentos + 15 sprites 4bpp del HUD, seleccionable directamente desde la pestaña principal del Launcher o F8 en PC.
- **Estudio Gráfico Manual Completo (Perfil Personalizado):** Todos los controles individuales sincronizados entre Launcher y Side Overlay con restablecimiento por sección y general.
- **Interruptor Dedicado de Desenfoque Tilt-Shift:** Desenfoque Diorama opcional con **bypass real en GPU (coste cero)** al desactivarlo.
- **Comparación 50/50 en Vivo y Cambio Instantáneo Original ↔ HD-2D:** Alterna sin reiniciar (`F2` en Linux o desde el Overlay Lateral en Android).

### Rendimiento, Cadencia de Cuadros y Filtros Clásicos
- **Hasta 120 / 144+ FPS + VSync en Vivo:** Control de FPS (`30`, `60`, `90`, `120`, `144`, `Auto (Pantalla)`, `Ilimitado`) con cambio en caliente del swapchain Vulkan (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) sin acelerar la lógica del juego.
- **Suite Completa de Shaders Clásicos (PC y Android):** `Rejilla LCD`, `GBA Portátil`, `Scanlines`, `CRT Compuesto`, `CRT RF`, `Viñeta` y `Corrección de Color GBA`, con bypass completo en GPU cuando está apagado.
- **Optimizaciones ARM64 NEON y Alineación de 16 KB:** Audio PCM estéreo y mapa de altura acelerados con NEON; `libmain.so` compilado con `-Wl,-z,max-page-size=16384` para compatibilidad total con Android 15+.

### Experiencia Android, Controles y Soporte de Traducciones Externas
- **Launcher Jetpack Compose y Overlay Lateral Translúcido:** 5 pestañas (*Jugar*, *Gráficos*, *Controles*, *ROM*, *Acerca de*), selector de idioma en vivo (**ES / EN / PT-BR**) y panel lateral translúcido (~40% de la pantalla) para ver cada ajuste reflejado al instante.
- **Controles Táctiles *Liquid Glass* + Mandos Físicos:** Iconos contextuales para juego y menús, editor en vivo de posición de botones, avance rápido `2x`/`3x`, accesos directos de Save/Load State y ocultación automática al conectar mando físico (`L3+R3` o `Select+L1` abre el overlay).
- **Parcheador No Destructivo de Traducciones (`.bps` / `.ips` / `.ups`):** Aplica parches comunitarios (como PT-BR con glifos acentuados y ROMs expandidas hasta 32 MB) localmente sin tocar tu ROM USA original, más copia y restauración de partidas `.sav`.

---

## Instalación y Uso

### ROM Base Requerida (No Incluida)
Debes proporcionar tu propia copia extraída legalmente de la versión **USA** de *The Legend of Zelda: The Minish Cap*:
- **Código de Región (`0xAC`):** `BZME` (USA)
- **SHA-1 esperado:** `b4bd50e4131b027c334547b4524e2dbbd4227130`

### Android (`arm64-v8a` — Android 10–17 / API 29–37 / Vulkan 1.1)
1. Descarga `MinishCapHD2D-v1.2.0-android-arm64.apk` desde [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest) e instálalo (con **Auto-Updater integrado**, las próximas actualizaciones se instalan directamente desde el Launcher).
2. Abre **Minish Cap HD-2D** y entra en la pestaña **ROM**.
3. Pulsa **Importar ROM USA (`.gba` / `.zip`)** y elige tu ROM USA legalmente extraída (la verificación SHA-1 es 100% local).
4. *(Opcional — Traducción)* Elige **Português (Brasil)** en la pestaña **Jugar**, o aplica un parche externo (`.bps` / `.ips` / `.ups`) en la pestaña **ROM** sin modificar la ROM original.
5. Vuelve a **Jugar** y pulsa **Entrar en Hyrule**. Pulsa **Atrás** (o `L3+R3` / `Select+L1` en mando) para abrir el Estudio HD-2D en vivo.

### Windows (`x86_64` — Binario de Release)
1. Descarga y extrae `MinishCapHD2D-v1.2.0-windows-x86_64.zip` desde [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Copia tu ROM USA extraída legalmente dentro de la carpeta con el nombre `baserom.gba`.
3. Haz doble clic en **`run.bat`** (o `tmc_pc.exe`) — binario autónomo sin DLLs externas.
   - Pulsa **`F2`** para alternar **GBA Original ↔ HD-2D** en tiempo real.
   - Pulsa **`F8`** para abrir los ajustes y el estudio HD-2D.

### Linux (`x86_64` — AppImage Portátil o `.tar.gz` Nativo)
**Opción A — AppImage Portátil (Recomendado):**
1. Descarga `MinishCapHD2D-v1.2.0-x86_64.AppImage` desde [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Coloca tu ROM USA extraída legalmente (`baserom.gba`) en la misma carpeta (o en `~/.local/share/MinishCapHD2D/baserom.gba`).
3. Hazlo ejecutable y ejecútalo:
   ```bash
   chmod +x MinishCapHD2D-v1.2.0-x86_64.AppImage
   ./MinishCapHD2D-v1.2.0-x86_64.AppImage
   ```

**Opción B — Paquete `.tar.gz` Nativo:**
1. Descarga y extrae `MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz` desde [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest):
   ```bash
   tar -xzf MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz
   cd MinishCapHD2D-v1.2.0-linux-x86_64
   ```
2. Copia tu ROM USA extraída legalmente en esa carpeta con el nombre `baserom.gba`.
3. Ejecuta:
   ```bash
   ./run.sh
   ```
   - Pulsa **`F2`** para alternar **GBA Original ↔ HD-2D** en tiempo real.
   - Pulsa **`F8`** para abrir los ajustes y el estudio HD-2D.

### Linux (Compilación desde Código Fuente)
Requisitos: `python3`, `xmake`, `cmake`, `clang`/`gcc`, `sdl3`, `vulkan-headers`, `glslang`/`shaderc`, `libpng`, `fmt`, `nlohmann-json`.
```bash
git clone https://github.com/dfdx047/MinishCapHD2D.git
cd MinishCapHD2D
# Coloca tu ROM USA extraída legalmente en ./baserom.gba
python3 build.py --usa
cd dist/USA && ./tmc_pc
```
Para compilar en Android (NDK r28 + Java 17 + Gradle), consulta [DOCS/ANDROID_PORT.md](DOCS/ANDROID_PORT.md).

---

## Perfiles de Rendimiento y Dispositivos Probados

| Perfil | Mapa de Sombras | Partículas | Hardware Recomendado |
| :--- | :---: | :---: | :--- |
| **Ligero (*Leve*)** | `512 × 512` | 32 | Teléfonos básicos / gama media antiguos y consolas portátiles ligeras |
| **Equilibrado** *(Predeterminado)* | `1024 × 1024` | 64 | Gama media Snapdragon / Mali / Dimensity |
| **Máximo** | `2048 × 2048` | 128 | Gama alta, portátiles potentes y GPUs de escritorio Linux |

### Hardware Validado
- **Linux Desktop:** CachyOS (Wayland) · AMD Ryzen 9 7900X3D · NVIDIA RTX 4080 SUPER — 120–144+ FPS estables en Máximo.
- **AYN Odin 3** *(Snapdragon 8 Elite / Adreno)* — **120 FPS** constantes (`8.3 ms`, RGBA16F HDR) en Máximo.
- **Retroid Pocket 5** *(Snapdragon 865 / Adreno 650)* — **60 FPS** fluidos en Equilibrado / Máximo.
- **POCO X6 Pro** *(Dimensity 8300-Ultra / Mali-G615)* — **60–120 FPS** fluidos en Equilibrado / Máximo.
- **Anbernic RG Cube** *(Unisoc T820 / Mali-G57)* — **60 FPS** jugables en Ligero / Equilibrado.
- **Xiaomi Mi A3** *(Snapdragon 665 / Adreno 610)* — **60 FPS** jugables en Ligero.

---

## Comunidad y Apoyo

- **Repositorio GitHub:** [github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)
- **Comunidad de Discord:** [discord.gg/nXSANX9V6k](https://discord.gg/nXSANX9V6k)
- **Apoya en Ko-fi:** [ko-fi.com/dfdx047](https://ko-fi.com/dfdx047)
- **YouTube:** [youtube.com/@DFDX47](https://www.youtube.com/@DFDX47)

---

## Créditos, Aviso Legal y Licencia

- **Port Nativo Upstream:** [Project Picori (`999sian/tmc`)](https://github.com/999sian/tmc)
- **Descompilación GBA:** [zeldaret/tmc](https://github.com/zeldaret/tmc)
- **Changelogs:** [CHANGELOG.es.md](CHANGELOG.es.md) · [CHANGELOG.md](CHANGELOG.md) · [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md)
- **Aviso Legal:** [DISCLAIMER.md](DISCLAIMER.md)
- **Licencia:** Distribuido bajo la **GNU General Public License v3.0** — consulta [LICENSE](LICENSE) y [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

## Cómo dar crédito

Si haces fork, redistribuyes o reutilizas código escrito por **DFD (dfdx047)** en MinishCapHD2D, conserva [LICENSE](LICENSE), [NOTICE](NOTICE), [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md), los encabezados de copyright/SPDX en los archivos de autoría de **DFD (dfdx047)** y la atribución en la pantalla **Acerca de** (término adicional de la **Sección 7(b)** de la GPLv3 solo para la parte de DFD (dfdx047) — consulta [NOTICE](NOTICE)), acreditando a **DFD (dfdx047)** ([https://github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)) junto con **Project Picori** (`999sian/tmc`) y todos los colaboradores upstream.
