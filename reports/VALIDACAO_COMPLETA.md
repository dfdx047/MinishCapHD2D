# Relatório de Validação Completa — Minish Cap HD-2D `v1.1.0`

**Data:** 2026-12-25  
**Versão:** `v1.1.0-hd2d` (`versionCode = 1010000`)  
**Bancada Real Validada:**
- **Xiaomi Mi A3** (`192.168.1.136:5555`) — Snapdragon 665 / Adreno 610, Android 17 (LineageOS), `720×1560`
- **POCO X6 Pro** (`192.168.1.213:5555`) — Dimensity 8300-Ultra / Arm Mali-G615 MC6, Android 16 (HyperOS), `1220×2712` (20:9)
- **AYN Odin 3** (`192.168.1.203:5555`) — Snapdragon 8 Elite / Adreno 830, Android 15, `1080×1920` @ **120 Hz** + gamepad físico integrado
- **Linux Desktop (`x86_64`)** + **Windows Cross-Build (`x86_64` llvm-mingw)**

---

## 1. Benchmark Comparativo Antes × Depois (Android)

| Dispositivo | GPU / SoC | Antes (v1.0.0) | Depois (v1.1.0) | Frametime | Status |
| :--- | :--- | :---: | :---: | :---: | :---: |
| **Xiaomi Mi A3** | Adreno 610 (SD 665) | 1,9 FPS (Diorama) | **60–61 FPS** (Hyrule Town & Forja do Smith) | **16,5 ms** | **32× ganho** (`RGBA8` 2-pass zero-spill + CPU-MRT) |
| **POCO X6 Pro** | Arm Mali-G615 MC6 | Tela corrompida/preta em Vulkan | **60–74 FPS** (20:9 Ultrawide & Interiores) / **48–60 FPS** (Retrato Expandido) | **13,5–16,7 ms** | **100% estável** (`RGBA16F` + SPIR-V Vulkan 1.1) |
| **AYN Odin 3** | Adreno 830 (120 Hz) | 120 FPS | **120 FPS** + controles físicos R1/L1/A/L3+R3 | **8,3 ms** | **100% estável** (zero regressão, fan intacto) |

---

## 2. Matriz de Validação por Bloco (Blocos 1 a 7)

| Bloco | Escopo | Evidências / Verificação | Status |
| :--- | :--- | :--- | :---: |
| **Fase 1** | Fix Mali-G615 Vulkan, 21 SPIR-V hardened, isolamento `:game` + `MultiProcessDataStoreFactory`, controles touch & foco Odin 3 | `6e88bce8c`, `dumps/validacao/fase1/` | **APROVADO** |
| **Bloco 1** | Modo Retrato Nativo Expandido 1:1 (zero esticamento) + Clássico Topo + controles verticais dedicados + Side Overlay gaveta inferior + rotação ao vivo Paisagem ↔ Retrato sem reiniciar (mesmo PID) | `8f685ce32`, `dumps/validacao/fase_complementar/bloco1_bloco2/` (`poco_portrait_opt_hyrule.png`, `poco_portrait_classic.png`, `poco_portrait_overlay.png`, `poco_live_rotated_landscape.png`) | **APROVADO** |
| **Bloco 2** | Auditoria e correção Ultrawide 20:9 / 21:9 zero-stretch, culling `CheckOnScreenForDraw`, modo `Esticar` explícito | `142fb9b52`, `dumps/validacao/fase_complementar/bloco1_bloco2/` | **APROVADO** |
| **Bloco 3** | Otimização extrema Xiaomi Mi A3 / Adreno 610 (CPU-MRT + 2-pass `RGBA8` + dirty-tracking) | `551228e89`, **1,9 → 61 FPS (16,5 ms)** validado ao vivo em Hyrule Town e Casa do Smith | **APROVADO** |
| **Bloco 4** | Mundo Vivo: Vento em rajadas intermitentes (`BG1` copas + grama alta + faixas de vento + folhas) + Ciclo Dia/Noite 6 fases (24 min padrão, atalhos rápidos, relógio no Overlay) | `298fa0939`, `dumps/validacao/fase_complementar/bloco4/` (`poco_time_dawn_chips.png`, `poco_time_noon.png`, `poco_time_sunset.png`, `poco_time_night.png`) | **APROVADO** |
| **Bloco 5** | Remaster Físico de Interiores: remoção do bypass plano, interiores mais escuros e íntimos, Forja do Smith na boca da fornalha `(176,42)` + faíscas, janelas/portas Dia/Noite com luar azul à noite, Contact AO e sombras direcionais | `a7b083023`, `9bf4b4ce7`, `dumps/validacao/fase_complementar/bloco5/` (`mia3_smith_forge_clean.png`, `poco_smith_forge_dark_day.png`, `poco_smith_forge_dark_night.png`) | **APROVADO** |
| **Bloco 6** | Tradução PT-BR 100% embutida (80/80 tabelas, 2.909/2.909 slots não vazios, 0 erros de código de controle, 0 erros de glifo, 0 estouros de linha, acentos nativos Capcom Bank 2) + 15 sprites 4bpp HUD (`OPÇÕES`, `Rolar`, `Falar`, `Abrir`, etc.) + Seletor **Idioma do Jogo** na Aba Principal + F8 no PC + prioridade preservada para patch externo | `1c54d9899`, `tools/validate_ptbr_translation.py` (`PASS`), `dumps/validacao/fase_complementar/ptbr/` (`mia3_launcher_ptbr_selected.png`, `poco_launcher_portrait_ptbr.png`, `mia3_ptbr_smith_hud.png`, `poco_ptbr_ezlo_1.png`, `poco_ptbr_ezlo_2.png`, `mia3_ptbr_inventory.png`) | **APROVADO** |
| **Bloco 7** | Configuração Gráfica Manual Completa na Launcher e no Side Overlay (`Leve`/`Equilibrado`/`Máximo`/`Personalizado` automático, reset por seção e geral, escala interna `Auto/1×–4×`, toggles reais Sombras/AO/Iluminação/Bloom/Interiores, limite de partículas `Desligado/32–160`, Escurecimento e Força de Luzes de Interior) + calibração de brilho sem estouro | `9bf4b4ce7`, `dumps/validacao/fase_complementar/bloco7/` (`odin3_launcher_bloco7_graphics.png`, `poco_side_overlay_bloco7.png`, `poco_overlay_world_interiors.png`, `poco_overlay_interior_night.png`) | **APROVADO** |

---

## 3. Verificações Técnicas & Integridade

- **Alinhamento 16 KB (Android 15/16/17):** Todos os 4 segmentos `LOAD` de `build/android/arm64-v8a/libmain.so` verificados em `Align 0x4000` via `readelf -l`.
- **Testes Unitários & Lint Android:** `./gradlew :app:testDebugUnitTest :app:lintDebug` — **13/13 testes aprovados** (incluindo paridade 100% entre `values`, `values-pt-rBR`, `values-pt` e `values-es`).
- **Assinatura APK Release:** `apksigner verify --verbose` aprovado (APK Signature Scheme v2).
- **Validador Estrito PT-BR:** `python3 tools/validate_ptbr_translation.py` — **80/80 tabelas, 3.699 slots, 0 erros de tag, 0 erros de glifo, largura máx. 214 px, 15/15 sprites HUD válidos (5.760 bytes)**.
- **Zero ROM Comercial Embarcada:** Nenhum arquivo `.gba` ou dado protegido por direitos autorais é distribuído no APK, `.tar.gz`, `.zip` ou repositório git.

---

## 4. Entregáveis Multiplataforma `v1.1.0` & Hashes SHA-256

| Plataforma | Arquivo | Tamanho | SHA-256 |
| :--- | :--- | :---: | :--- |
| **Android (`arm64-v8a`)** | `APK/versao-jogavel/MinishCapHD2D-v1.1.0-android-arm64.apk` | 56 MB | `b14733497871028229c155d31a6ef21fe4c6b59cf608492f3284d253f7475880` |
| **Linux (`x86_64`)** | `dist/release/v1.1.0/MinishCapHD2D-v1.1.0-linux-x86_64.tar.gz` | 27 MB | `bb5ad14098919ca19b563cfdb29760ed731ae649b465796b602e231f9a284518` |
| **Windows (`x86_64`)** | `dist/release/v1.1.0/MinishCapHD2D-v1.1.0-windows-x86_64.zip` | 19 MB | `1dcb83a0583363950cded1bc42a1ab1450748f4cd769194e42dc0d2c2f16dcc7` |

