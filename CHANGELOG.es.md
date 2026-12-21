# Registro de Cambios (Changelog)

> 🌐 **Idiomas:** [🇺🇸 English](CHANGELOG.md) | [🇧🇷 Português (Brasil)](CHANGELOG.pt-BR.md) | **🇪🇸 Español**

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
