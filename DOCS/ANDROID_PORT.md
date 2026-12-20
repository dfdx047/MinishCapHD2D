# Minish Cap HD-2D — Port Nativo Android (`arm64-v8a` + NEON + Vulkan 1.1)

Este documento descreve a arquitetura, build, otimizações mobile e diretrizes de verificação do port nativo Android do **The Legend of Zelda: The Minish Cap HD-2D (`Diorama Mirage`)**.

## 1. Arquitetura Geral

- **Motor Nativo (`libmain.so` — `arm64-v8a`)**:
  - Compilado via `xmake` com NDK r28 (`28.2.13676358`, `ndk_sdkver=28`) usando flags `-O3 -march=armv8-a+simd -fvectorize -fno-math-errno` e linkado com `-Wl,-z,max-page-size=16384` (compatibilidade obrigatória de páginas de 16 KB do Android 15+) e `-Wl,--no-undefined` (garantia de zero símbolos indefinidos no `dlopen`).
  - **Podagem limpa de bloat desktop (`#ifdef __ANDROID__`)**: Dear ImGui, `libcurl`/RetroAchievements, TTS/A11y desktop, modo Voxel legado, `.glslp`, shaders CRT/RF/LCD/Scanline, Level Editor, Discord RPC, Update Checker, hotkeys `F1..F12` e overlay touch desktop são removidos em tempo de compilação no Android via [port_android_stubs.cpp](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/android/port_android_stubs.cpp). O build PC (`python3 build.py --usa`) permanece 100% intacto.
  - **ARM NEON (`<arm_neon.h>`)**:
    - [port_audio.c](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/port_audio.c): pós-processamento PCM estéreo 4-wide (`vld1q_f32`/`vst2_s16`) com alargamento mid/side e fast-path de soft-clipping.
    - [hd2d_diorama.cpp](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/hd2d/hd2d_diorama.cpp): blur separável 128×128 da `VirtualHeightTex` e desempacotamento 8-wide de paleta RGB555→RGBA8 acelerados por NEON.
  - **Vulkan 1.1 Multi-GPU (Adreno, Mali, PowerVR, Xclipse)**:
    - Todos os 20 shaders HD-2D/Diorama Mirage (`vulkan1.1`, validados por `spirv-val`) são embutidos no motor e empacotados em `assets/shaders/*.spv`.
    - Fallback automático de formato HDR em [port_hd2d.cpp](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/hd2d/port_hd2d.cpp): `R16G16B16A16_FLOAT` → `R11G11B10_UFLOAT` → `R8G8B8A8_UNORM`.
    - 3 perfis mobile calibrados: **Leve** (shadow map 512 / 32 partículas), **Equilibrado [padrão]** (shadow map 1024 / 64 partículas) e **Máximo** (shadow map 2048 / 128 partículas).
  - **Ciclo de vida blindado**: em `SDL_EVENT_WILL_ENTER_BACKGROUND` / `TERMINATING` o motor faz `Port_Save_Flush()` (gravação atômica `fsync` do EEPROM), salva a config HD-2D, pausa o áudio (`Port_Audio_SetPaused(true)`) e libera a swapchain Vulkan (`Port_GPU_SetPaused(true)`); no retorno (`DID_ENTER_FOREGROUND`) retoma swapchain e áudio sem travar.

- **Ponte JNI Thread-Safe (`port/android/hd2d_jni.cpp` ↔ `NativeBridge.kt`)**:
  - Fila atômica protegida por `std::mutex` para aplicar os 26 parâmetros HD-2D/Diorama Mirage, proporção Widescreen, volume geral, Save/Load States (slots 1–3), flush de SRAM, pausa com preview ao vivo, máscara de controles touch (10 bits GBA), detecção de gamepad físico, acorde de overlay (`L3+R3` ou `Select+L1`) e telemetria ao vivo (`FPS`, `frametime ms`, `GPU`, `HDR`, bioma).

- **Launcher & Live Side Overlay (Jetpack Compose — Tema *Hyrule Emerald & Picori Gold*)**:
  - [LauncherActivity.kt](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/android/app/src/main/java/dev/picori/tmc/LauncherActivity.kt): 3 abas responsivas (retrato e paisagem com `displayCutoutPadding`), banner ilustrado em `Canvas` com `Modifier.drawWithCache`, DataStore singleton ([SettingsRepository.kt](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/android/app/src/main/java/dev/picori/tmc/data/SettingsRepository.kt)), seletor de idioma ao vivo (`Sistema`, `PT-BR`, `English`, `Español`) via `AppCompatDelegate.setApplicationLocales`.
  - [GameActivity.kt](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/android/app/src/main/java/dev/picori/tmc/GameActivity.kt): herda `SDLActivity` (cola oficial SDL3 3.4.12), hospeda controles multi-toque (D-Pad 8 direções com diagonais, A/B, L/R, Start/Select, ocultação automática ao conectar gamepad físico) e **Side Overlay translúcido** à direita (~40% da largura, **sem scrim escuro de tela cheia**) para ajustar sliders e assistir o jogo mudar em tempo real ao lado.

## 2. Como Compilar Localmente

### 2.1 Compilar a biblioteca nativa `arm64-v8a` (`libmain.so`)

```bash
export PATH="$PWD/build/tools-host/xmake-prefix/bin:$PATH"
export XMAKE_GLOBALDIR="$PWD/build/xmake-global"
export TMPDIR="$PWD/build/tmp"

xmake f -y -p android -a arm64-v8a \
  --ndk=/home/dfdx047/Android/Sdk/ndk/28.2.13676358 \
  --ndk_sdkver=28 -m release --gpu_renderer=y --ra=n --repro_harness=n --game_version=USA
xmake build -y tmc_pc
```

Saída: `build/android/arm64-v8a/libmain.so`.

### 2.2 Compilar APKs (Debug + Release R8) e Rodar Testes

> **Nota de JDK**: utilize **Java 17** (`JAVA_HOME=/usr/lib/jvm/java-17-openjdk`) ao invocar o Gradle 8.14.3.

```bash
cd android
JAVA_HOME=/usr/lib/jvm/java-17-openjdk ./gradlew \
  :app:testDebugUnitTest :app:lintDebug :app:assembleDebug :app:assembleRelease --no-daemon
```

Os APKs validados são copiados para:
- `APK/debug/MinishCapHD2D-debug.apk` e `dist/android/MinishCapHD2D-debug.apk`
- `APK/versao-jogavel/MinishCapHD2D-release.apk` e `dist/android/MinishCapHD2D-release.apk`

## 3. Verificações Obrigatórias de Qualidade

1. **Alinhamento 16 KB (Android 15+)**:
   ```bash
   readelf -l build/android/arm64-v8a/libmain.so | grep -A1 LOAD
   # Todos os segmentos LOAD devem reportar Align 0x4000
   ```
2. **Assinatura APK**:
   ```bash
   /home/dfdx047/Android/Sdk/build-tools/35.0.0/apksigner verify --verbose APK/versao-jogavel/MinishCapHD2D-release.apk
   ```
3. **Zero regressão no PC**:
   ```bash
   python3 build.py --usa
   ```

## 4. Recursos de Desempenho, Imersão e Filtros de Tela (v2)

- **FPS > 60 + VSync ao vivo (`GameActivity.kt`, `port_bios.c`, `port_ppu.cpp`, `hd2d_jni.cpp`):**
  - Opções completas de FPS (`30`, `60`, `90`, `120`, `144`, `Auto (Tela)`, `Ilimitado`) + toggle `VSync` sincronizados na Launcher e no Overlay Lateral In-Game.
  - Destravamento em 3 camadas: `Display.Mode` de maior taxa (`preferredDisplayModeId`), `Surface.setFrameRate()` (API 30+), swapchain Vulkan ao vivo (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) e frame pacer desacoplado sem acelerar o tick do jogo no modo `Ilimitado`.
- **Modo Imersivo Permanente (`GameActivity.kt`, `InGameSideOverlay.kt`):**
  - `WindowCompat.setDecorFitsSystemWindows(false)`, `LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS`, `hideSystemBars()` em `onCreate`/`onStart`/`onResume`/`onWindowFocusChanged`/`OnApplyWindowInsetsListener` e abertura/fechamento do overlay; pílula de `FPS • ms` reposicionada no topo-central.
- **100% dos Filtros/Shaders de Tela do PC portados para Android (`port/shaders/build/*.spv`, `hd2d_screen_filter.frag`):**
  - Todos os `.spv` empacotados em `assets/shaders/` (validados com `spirv-val --target-env vulkan1.1`): `Grade LCD`, `GBA Portátil`, `Scanlines`, `CRT Compósito`, `CRT RF`, `Vinheta` + `Correção de Cor GBA`, com chave mestre `screenFilterEnabled` (bypass 100% GPU custo zero quando desligado) e sliders ao vivo sincronizados entre Launcher e Overlay Lateral.
- **Sombras Orgânicas sem Granulado + Fidelidade de Cores (`hd2d_mirage_scene.frag`, `hd2d_diorama_composite.frag`):**
  - Sombras externas puramente por silhueta real de pixel (`BG1` + base/pés de `OBJ` sem portas) com filtro espacial determinístico de 5 taps (zero blocos 16×16, zero pontinhos pretos/chuvisco) e curva de contraste invariante de matiz (100% fiel à paleta original de *The Minish Cap*).
