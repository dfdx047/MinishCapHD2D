# Registro de Cambios (Changelog)

> 🌐 **Idiomas:** [🇺🇸 English](CHANGELOG.md) | [🇧🇷 Português (Brasil)](CHANGELOG.pt-BR.md) | **🇪🇸 Español**

## v1.2.0 — Corrección de Artefactos Visuales, Controles Gráficos Completos, Auto-Updater Android y Linux AppImage (2026-12-25)

Lanzamiento enfocado en pulido visual, integridad de shaders, experiencia de usuario y distribución multiplataforma para **Android (`arm64-v8a`, Android 10–17 / API 29–37)**, **Linux (`x86_64` AppImage y `.tar.gz`)** y **Windows (`x86_64` `.zip`)**, validado en hardware real en **AYN Odin 3 (Adreno 830 / 120 Hz)**, **POCO X6 Pro (Arm Mali-G615)**, **Xiaomi Mi A3 (Adreno 610)** y **CachyOS Linux**.

### Correcciones Visuales Críticas (Validadas en Hardware Real)
- **Flores Gigantes y Arcos de los Portales de la Aldea Minish Corregidos (Cero Cajas Rectangulares):**
  - Las flores gigantes moradas y blancas sobre los árboles de la Aldea Minish (`BG2` junto a tréboles `BG1`) comparten ahora la misma elevación de copa, eliminando por completo la caja oscura rectangular de recorte, sin cuadros claros en la tierra y manteniendo intactas las flores en *2.5D Clásico*.
  - Los arcos de trébol de la Aldea Minish (metatiles `BG1` con píxeles de tierra marrón pintados junto al arco) filtran ahora la tierra tanto en sombras como en Contact AO y niebla baja (`bg1Lift` / `canopyLift`), proyectando sombras curvas orgánicas sin franjas horizontales 16×16 sobre el camino.
- **Eliminado el Rectángulo Oscuro Translúcido en Movimiento en Exteriores:**
  - Se reemplazó `fract()` en punto flotante dentro de `hash21()` y `vNoise()` en los 6 shaders HD-2D (`hd2d_mirage_scene`, `hd2d_mirage_mobile`, `hd2d_composite`, `hd2d_diorama_scene`, `hd2d_water`, `hd2d_surface`) por un hash entero PCG sin signo (`ivec2`/`uvec2`) y octavas de nubes rotadas no ortogonales — erradicando la discontinuidad de coordenadas negativas en Adreno 830 (`0/36` ocurrencias en vídeos de 36s en Odin 3 y POCO X6 Pro).

### Auditoría Completa de Sombras, Iluminación y Cámara / Altura de Cámara
- **Controles Validados en Vivo (Mín × Máx, 0 Congelaciones):**
  - Añadido **Altura / Zoom de Cámara (`0.75×–1.45×`)** de extremo a extremo en Launcher, Overlay Lateral en Vivo, `SettingsRepository`, JNI y matrices de cámara de *Diorama Mirage* y *2.5D Clásico*.
  - Los deslizadores de Ángulo y Altura del Sol aplican desplazamientos en vivo incluso con el Ciclo Día/Noche activado; apagar Iluminación Dinámica desactiva limpiamente biseles/rayos solares; *2.5D Clásico* responde ahora al Ciclo Día/Noche; *HD-2D Plano* respeta sombras, dirección solar y rayos; añadido aviso en controles 3D en modos planos.
  - Añadido Contact AO orgánico por silueta en exteriores y conexión real de Microtextura de Píxel en *Diorama Mirage*.

### Auto-Updater Integrado en Android y Sección Comunidad en Inicio
- **Actualizador Automático Completo en la App (Android):**
  - Consulta la API de Releases de GitHub (`repos/dfdx047/MinishCapHD2D/releases`), compara versiones SemVer, comprueba silenciosamente al iniciar el Launcher (activado por defecto y configurable) y manualmente desde **"Buscar actualizaciones"**.
  - Canal de notificación dedicado (con soporte `POST_NOTIFICATIONS` en Android 13+) + diálogo visual con icono del proyecto, transición de versión, tamaño del APK, changelog trilingüe (`PT-BR` / `EN` / `ES` con chips de idioma y respaldo `EN`), barra de progreso de descarga (MB + %) e instalación directa vía `FileProvider` conservando partidas, ROM y ajustes.
- **Sección "Comunidad" en la Pestaña Principal del Launcher:**
  - Tarjeta adaptable al pie de **Jugar** (4 columnas en horizontal, cuadrícula 2×2 en vertical, navegable con mando) con iconos dedicados para **GitHub**, **Discord**, **Ko-fi** y **YouTube**, eliminando enlaces duplicados de Acerca de.

### Empaquetado e Infraestructura
- **Linux `AppImage` Universal (`MinishCapHD2D-v1.2.0-x86_64.AppImage`):** AppImage portátil y autocontenido con `AppRun`, `.desktop`, icono PNG, shaders Vulkan SPIR-V y assets — ejecutado y validado en CachyOS Linux.
- **Workflows de GitHub Actions Solo Manuales:** Eliminados los disparadores automáticos de `push`/`pull_request` (`workflow_dispatch:` únicamente) para detener correos no deseados de fallos de CI.

## v1.1.0 — Mundo Vivo, Traducción PT-BR Integrada, Estudio Gráfico Manual y Optimización Mali-G615 / Adreno 610 (2026-12-25)

Gran actualización multiplataforma para **Android (`arm64-v8a`, Android 10 hasta 17 / API 29–37)**, **Linux (`x86_64`)** y **Windows (`x86_64`)**, validada en hardware real en **POCO X6 Pro (Arm Mali-G615)**, **Xiaomi Mi A3 (Snapdragon 665 / Adreno 610 / Android 17)** y **AYN Odin 3 (Snapdragon 8 Elite / Adreno 830 / 120 Hz)**.

### Novedades Principales
- **Traducción PT-BR 100% Integrada + HUD en Pixel Art (`assets/lang/pt_br/`):**
  - 100% de las 80 tablas de texto integradas de forma nativa (`texts_ptbr.bin`: 3.699 ranuras, 2.909 activas, 0 errores de códigos de control, 0 glifos inválidos, acentuación completa) + 15 sprites 4bpp del HUD (`hud_actions_ptbr.bin`), validados con `tools/validate_ptbr_translation.py`.
  - Selector de **Idioma del Juego** en la pestaña principal del Launcher Android y en el menú F8 de PC (`Original USA` ↔ `Português (Brasil)`), conservando prioridad para parches externos `.bps` / `.ips` / `.ups`.
- **Estudio Gráfico Manual Completo y Perfil Personalizado:**
  - Todos los controles HD-2D expuestos individualmente en el Launcher y en el Side Overlay (`Ligero`, `Equilibrado`, `Máximo` y `Personalizado` automático), con restablecimiento por sección y general sincronizado mediante `MultiProcessDataStore`.
  - Añadidos **Escala Interna (`Auto / 1×–4×`)**, interruptores reales de **Sombras**, **Contact AO**, **Iluminación Dinámica**, **Bloom Selectivo** y **Remaster de Interiores**, **Calidad de Sombras (`512 / 1024 / 2048`)**, **Normal Map de Personajes**, **Intensidad de Agua**, **Viñeta**, **Límite de Partículas HD (`Apagado / 32–160 / Auto`)** y deslizadores de **Oscuridad e Intensidad de Luces de Interior**.
- **Remaster Físico de Interiores + Ciclo Día/Noche Interno:**
  - Interiores más íntimos donde fuentes reales (fragua de Smith con chispas, chimeneas, hornos, lámparas y ventanas/puertas bajo sol o luz de luna) proyectan sombras direccionales y Contact AO en sincronía con las 6 fases del ciclo Día/Noche.
  - Calibración anti-saturación para tiendas claras como la Panadería de Hyrule (detección estricta de fuego real + rolloff interno en `0.86`).
- **Mundo Vivo — Viento en Ráfagas y Ciclo Día/Noche de 24 Minutos:**
  - Ráfagas intermitentes de viento que mecen copas de árboles, hierba alta y ráfagas sutiles (`Sutil / Normal / Fuerte`).
  - Ciclo continuo de 6 fases (Amanecer, Mañana, Mediodía, Atardecer, Crepúsculo y Noche lunar con luciérnagas) con modos `12 / 24 / 48 min`, `Reloj del Sistema` y `Hora Fija`.
- **Claros Orgánicos de Sol (*Dappled Sunlight* estilo Pokémon):**
  - Eliminada la franja/línea diagonal recta artificial, sustituida por claros solares orgánicos en *world-space* (amplios en exteriores, filtrados por hojas en Minish Woods, desactivados en interiores y mazmorras).
- **Modo Retrato Nativo Expandido 1:1 y Ultrawide 20:9/21:9 sin Estirar:**
  - Expansión vertical real 1:1 con barra ergonómica dedicada, Side Overlay en cajón inferior, rotación en vivo Paisaje ↔ Retrato sin reiniciar y modos `3:2` / `16:9` / `Ultrawide` / `Estirar`.

### Correcciones Críticas de Estabilidad y Rendimiento (Mali-G615, Adreno 610 y Android 10–17)
- **Cero Congelaciones al Cambiar Motor / Preset en Vivo (Estrés 10/10 aprobado en Mali-G615):**
  - `Port_Android_ApplyPendingCommands()` movido al inicio seguro de `Port_PPU_PresentFrame()` (fuera de cualquier command buffer/swapchain abierto), añadidos `Port_HD2D_PrepareTargetsBeforeCmd()` / `Hd2d_Diorama_PrepareTargetsBeforeCmd()` con `SDL_WaitForGPUIdle()` antes de recrear texturas, y `Port_GPU_SetVSync()` protegido contra recreaciones redundantes.
- **Cambio de Proporción de Pantalla en Vivo y Corrección de Borde Ultrawide:**
  - Actualización inmediata de `virtuappu_mode1_set_frame_geometry()` antes del fast-skip de HD-2D para cambiar `3:2`, `16:9`, `Ultrawide` y `Estirar` al instante sin congelar; `Port_Widescreen_UpdateShadows()` fijado al VBlank para eliminar saltos a la derecha de Link en >60 FPS.
- **Fin de los Tirones al Caminar en Arm Mali-G615 (POCO X6 Pro `2712×1220`):**
  - Telemetría Compose limitada a 2 Hz, `LiquidGlassDpad` aislado en `Canvas` con deduplicación 240 Hz / JNI, bloom en 32-bit `R11G11B10_UFLOAT`, `sceneScale` de `0.50×` (`1356×610`) en pantallas >2000 px y raymarch de sombras optimizado.
  - Benchmark real caminando 32s continuos en D-Pad: de **33,17 FPS (peor tirón de 139,19 ms)** a **91,54 FPS (mínimo 85,58 FPS, 0 crashes)**!
- **Ruta Rápida e Inmunidad Gráfica en Adreno 610 (Xiaomi Mi A3 / Android 17):**
  - CPU-MRT + shader móvil 2-pass `RGBA8` sin *register spill* (`hd2d_mirage_mobile.frag`) fijado en todos los perfiles de Adreno 600–619 — subiendo el Mi A3 de **1,9 FPS → 60,0 FPS constantes (16,6 ms)** sin artefactos.
- **Soporte Nativo de Android 10 hasta Android 17:**
  - Compilación actualizada a **`minSdk = 29` (Android 10)**, **`compileSdk = 37` (Android 17)** y **`targetSdk = 37` (Android 17)**, con alineación ELF de 16 KB (`Align 0x4000`) y firma APK v2 verificada.

---

## v1.0.0 — Minish Cap HD-2D Remaster (*Diorama Mirage*) (2026-12-21)

Primer lanzamiento público oficial de **The Legend of Zelda: The Minish Cap — Remaster HD-2D (*Diorama Mirage*)** para **Windows (`x86_64`)**, **Linux (`x86_64`)** y **Android (`arm64-v8a` + ARM NEON + Vulkan 1.1)**.

### Motor Gráfico HD-2D *Diorama Mirage* (Vulkan 1.1)
- Pipeline Vulkan 1.1 multipase completo (más de 20 shaders SPIR-V validados con `spirv-val --target-env vulkan1.1`) conectado directamente a las capas MRT del PPU nativo (`BG0..BG3`, `OBJ` y HUD aislado).
- Sombras exteriores orgánicas en 3 capas basadas en la silueta real de los píxeles (`BG1` + sombra anclada a los pies de `OBJ`) con suavizado determinista de 5 muestras — eliminando bloques 16×16, grano, costuras de hierba alta y cortes en los bordes.
- Sombras de nubes dinámicas, rayos de sol direccionales, niebla baja atmosférica y partículas `✦` ajustadas por bioma (Hyrule Field, Hyrule Town, Minish Woods, Lake Hylia, Deepwood Shrine, Cave of Flames).
- Shaders animados de agua HDR y magma incandescente (`RGBA16F` con respaldo automático `R11G11B10F` / `RGBA8` para GPUs Adreno, Mali, PowerVR y Xclipse).
- Interiores de casas 100% fieles y limpios, sin filtración de sombras o nubes exteriores y con fidelidad cromática total.
- Interruptor dedicado de **Desenfoque Tilt-Shift** con **bypass real en GPU (coste cero)** al desactivarlo.
- **Comparación 50/50 en vivo** y cambio instantáneo **GBA Original ↔ HD-2D** (`F2` en Linux o desde el Overlay Lateral en Android).

### Rendimiento, Altos FPS y Shaders Clásicos
- Soporte nativo para **30 / 60 / 90 / 120 / 144 / Auto (Pantalla) / Ilimitado FPS** con **VSync en vivo** (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) y cadencia desacoplada sin acelerar la lógica del juego.
- Suite completa de filtros clásicos de pantalla en PC y Android (`Rejilla LCD`, `GBA Portátil`, `Scanlines`, `CRT Compuesto`, `CRT RF`, `Viñeta`, `Corrección de Color GBA`), con bypass completo en GPU cuando está desactivado.
- Tres perfiles calibrados de rendimiento (**Ligero `512`**, **Equilibrado `1024`**, **Máximo `2048`**).
- Optimizaciones ARM64 NEON para audio PCM estéreo y mapa de altura; `libmain.so` compilado con `-Wl,-z,max-page-size=16384` (alineación de 16 KB compatible con Android 15+).

### Launcher Jetpack Compose, Overlay en Vivo y Traducciones Externas
- Launcher moderno con tema **Hyrule Emerald & Picori Gold** en 5 pestañas (*Jugar*, *Gráficos*, *Controles*, *ROM*, *Acerca de*), banner animado, persistencia DataStore y cambio de idioma en vivo (**ES / EN / PT-BR**).
- **Estudio HD-2D en Vivo (Overlay Lateral Translúcido)** (~40% de ancho, sin oscurecer toda la pantalla) para ajustar todos los controles HD-2D, shaders, relación de aspecto (`Original 3:2`, `16:9`, `Ultrawide`), FPS y VSync viendo el juego cambiar en tiempo real.
- Controles táctiles **Liquid Glass** adaptativos (iconos de combate/objetos en juego y botones compactos en menús), editor en vivo de posición de botones, avance rápido `2x`/`3x`, accesos directos de Save/Load State y ocultación automática al usar mando físico (`L3+R3` o `Select+L1` abre el overlay).
- Validador local SHA-1 de ROM USA (`BZME`), parcheador no destructivo para traducciones externas (`.bps` / `.ips` / `.ups`, hasta 32 MB con soporte completo de glifos acentuados) y copia/restauración de partidas `.sav`.

> Basado en [Project Picori (`999sian/tmc`)](https://github.com/999sian/tmc) `v0.9.6` y la descompilación [zeldaret/tmc](https://github.com/zeldaret/tmc). Consulta [CHANGELOG.md](CHANGELOG.md) para el historial completo del proyecto upstream.
