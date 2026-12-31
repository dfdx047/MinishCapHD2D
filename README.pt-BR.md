<p align="center">
  <img src="docs/media/banner_hero.png" alt="The Legend of Zelda: The Minish Cap — Remaster HD-2D (Diorama Mirage)" width="100%">
</p>

<p align="center">
  <a href="README.md">🇺🇸 English</a> &nbsp;|&nbsp;
  <strong>🇧🇷 Português (Brasil)</strong> &nbsp;|&nbsp;
  <a href="README.es.md">🇪🇸 Español</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Vers%C3%A3o-v1.2.0-2ecc71?style=for-the-badge" alt="Versão v1.2.0">
  <img src="https://img.shields.io/github/downloads/dfdx047/MinishCapHD2D/total?style=for-the-badge&color=27ae60" alt="Total Downloads">
  <img src="https://img.shields.io/badge/Android-10%20--%2017%20(API%2029--37)-3ddc84?style=for-the-badge" alt="Android 10-17">
  <img src="https://img.shields.io/badge/Gr%C3%A1ficos-Vulkan%201.1%20HD--2D-f1c40f?style=for-the-badge" alt="Vulkan 1.1 HD-2D">
  <img src="https://img.shields.io/badge/Plataformas-Windows%20%7C%20Linux%20%7C%20Android-3498db?style=for-the-badge" alt="Windows, Linux & Android">
  <img src="https://img.shields.io/badge/Desempenho-At%C3%A9%20120%2F144%2B%20FPS-9b59b6?style=for-the-badge" alt="Até 120/144+ FPS">
  <img src="https://img.shields.io/badge/Idiomas-PT--BR%20%7C%20EN%20%7C%20ES-e67e22?style=for-the-badge" alt="PT-BR / EN / ES">
  <img src="https://img.shields.io/badge/Licen%C3%A7a-GPL--3.0-27ae60?style=for-the-badge" alt="GPL-3.0">
</p>

---

## Visão Geral

**The Legend of Zelda: The Minish Cap — Remaster HD-2D (*Diorama Mirage*)** é um motor nativo de código aberto para **Windows (`x86_64`)**, **Linux (`x86_64`)** e **Android (`arm64-v8a` + ARM NEON)** construído em **C/C++**, **SDL3** e **Vulkan 1.1**.

O projeto mantém intacta a pixel art nítida e as cores fiéis do clássico de Game Boy Advance (2004), adicionando um pipeline gráfico moderno em GPU **HD-2D Diorama Mirage** — sombras orgânicas em tempo real, nuvens dinâmicas, raios de sol, shaders de água e lava em HDR, névoa baixa, partículas flutuantes, comparação 50/50 ao vivo, até **120/144+ FPS** com VSync ao vivo, filtros/shaders clássicos de tela e uma **Launcher Android em Jetpack Compose + Overlay Lateral ao Vivo**.

> **Trailer Oficial de Anúncio (1080p60):** Disponível no [YouTube (@DFDX47)](https://www.youtube.com/@DFDX47) e anexado na [GitHub Release v1.0.0](https://github.com/dfdx047/MinishCapHD2D/releases/tag/v1.0.0).
>
> **Notas Completas de Versão:** Leia o changelog trilíngue em [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md) | [CHANGELOG.md](CHANGELOG.md) | [CHANGELOG.es.md](CHANGELOG.es.md).
>
> **Aviso Legal Importante:** Este repositório e suas Releases contêm **ZERO ROMs ou BIOS protegidos por direitos autorais**. Você precisa fornecer sua própria ROM **USA (`BZME`)** legalmente extraída de *The Legend of Zelda: The Minish Cap* (`SHA-1: b4bd50e4131b027c334547b4524e2dbbd4227130`). Os arquivos abertos da tradução PT-BR embutida (`assets/lang/pt_br/`) são aplicados em tempo de execução sem incluir nenhuma ROM da Nintendo. Leia [DISCLAIMER.md](DISCLAIMER.md).

---

## Comparativo Antes × Depois (Original GBA vs. HD-2D Diorama Mirage)

| Hyrule Field — Luz Solar e Sombras Orgânicas | Minish Woods — Copa Volumétrica e Raios de Sol |
| :---: | :---: |
| ![Comparativo Hyrule Field](docs/media/compare_hyrule_field.jpg) | ![Comparativo Minish Woods](docs/media/compare_minish_woods.jpg) |

| Lake Hylia — Água HDR Animada e Cáusticas | Deepwood Shrine — Atmosfera de Dungeon |
| :---: | :---: |
| ![Comparativo Lake Hylia](docs/media/compare_lake_hylia.jpg) | ![Deepwood Shrine](docs/media/showcase_deepwood.jpg) |

| Cave of Flames — Magma Incandescente e Tochas | Casa do Link — Interiores 100% Fiéis e Limpos |
| :---: | :---: |
| ![Cave of Flames](docs/media/showcase_cave_flames.jpg) | ![Interior da Casa do Link](docs/media/showcase_interior.jpg) |

---

## Novidades da v1.1.0 — Galeria em Hardware Real

| Clareiras Orgânicas de Sol (Ultrawide 20:9 • 95 FPS Mali-G615) | Tradução PT-BR Embutida + HUD Pixel Art (Cidade de Hyrule • 103 FPS) |
| :---: | :---: |
| ![Clareiras Orgânicas Ultrawide](docs/media/v110_dappled_sunlight_field.jpg) | ![Cidade de Hyrule PT-BR](docs/media/v110_hyrule_town_ptbr.jpg) |

| Remaster Físico de Interiores + Dia/Noite Interno (Forja à Noite) | Troca Ao Vivo para 2.5D Extrudado (0 Congelamentos • 108 FPS) |
| :---: | :---: |
| ![Forja do Smith à Noite](docs/media/v110_interior_forge_night.jpg) | ![Modo 2.5D Extrudado ao Vivo](docs/media/v110_mode_25d_extruded.jpg) |

| Troca de Proporção de Tela e Estúdio HD-2D ao Vivo (105 FPS) | Xiaomi Mi A3 (Android 17 / Adreno 610 • 60 FPS Cravados) |
| :---: | :---: |
| ![Overlay Lateral Proporção ao Vivo](docs/media/v110_side_overlay_live.jpg) | ![Xiaomi Mi A3 60 FPS](docs/media/v110_mia3_android17_60fps.jpg) |

| Modo Retrato Nativo Expandido 1:1 | Seletor de Idioma PT-BR na Aba Principal (Android 10–17) |
| :---: | :---: |
| <img src="docs/media/v110_portrait_expanded.jpg" width="280" alt="Modo Retrato Expandido 1:1"> | <img src="docs/media/v110_launcher_ptbr.jpg" width="280" alt="Launcher PT-BR"> |

---

## Launcher Android & Estúdio HD-2D ao Vivo

| Launcher *Hyrule Emerald & Picori Gold* | Overlay Lateral ao Vivo a 120 FPS (Vulkan 1.1) | Validador Local de ROM USA & Patcher PT-BR |
| :---: | :---: | :---: |
| ![Launcher Android](docs/media/android_launcher.jpg) | ![Overlay Lateral ao Vivo](docs/media/android_overlay_live.jpg) | ![ROM e Tradução PT-BR](docs/media/android_ptbr_showcase.jpg) |

---

## Recursos Principais

### Motor Gráfico HD-2D *Diorama Mirage* (Vulkan 1.1)
- **Sombras Orgânicas por Silhueta Real:** Sombras externas em múltiplas camadas geradas diretamente das silhuetas de `BG1` e `OBJ` com suavização determinística de 5 taps — zero blocos 16×16, zero granulado e zero pop-in nas bordas.
- **Atmosfera Dinâmica & Clareiras Orgânicas de Sol (*Dappled Sunlight*):** Sombras de nuvens em movimento, manchas/clareiras orgânicas de sol em *world-space* estilo Pokémon (zero linhas retas artificiais; desativado em interiores/dungeons), névoa baixa e partículas `✦` calibradas por bioma.
- **Shaders de Água e Lava em HDR:** Reflexos especulares, espuma nas margens e bloom incandescente em RGBA16F (com fallback automático `R11G11B10F` / `RGBA8` para qualquer GPU mobile).
- **Remaster Físico de Interiores + Dia/Noite Interno:** Ambientes internos mais escuros e aconchegantes onde fontes físicas reais (forja do Smith com faíscas, lareiras, fornos, lâmpadas e janelas/portas solares ou sob luar) iluminam a sala com sombras direcionais e Contact AO, respondendo em tempo real ao ciclo Dia/Noite!
- **Mundo Vivo (Vento em Rajadas & Ciclo Dia/Noite de 24 min):** Rajadas intermitentes que balançam copas de árvores, grama alta e faixas de vento, além de ciclo contínuo de 6 fases (Amanhecer, Manhã, Meio-Dia, Pôr do Sol, Crepúsculo e Noite sob luar prateado com vaga-lumes) com atalhos rápidos.
- **Modo Retrato Nativo Expandido & Ultrawide 20:9/21:9 sem Esticar:** Expansão vertical 1:1 sem distorção, controles verticais dedicados, Side Overlay em gaveta inferior, rotação ao vivo Paisagem ↔ Retrato sem reiniciar e suporte Ultrawide sem esticar.
- **Otimização Extrema Mobile (Adreno 610 / Mi A3):** Caminho rápido CPU-MRT + shaders 2-pass RGBA8 zero-spill alcançando **60–61 FPS (16,5 ms)** no Xiaomi Mi A3 (Snapdragon 665 / Adreno 610) — ganho de **32×** sobre 1,9 FPS!
- **Tradução PT-BR 100% Embutida + HUD em Pixel Art:** 100% das 80 tabelas de texto (2.909 slots não vazios, 0 erros de código de controle, acentuação completa) + 15 sprites 4bpp do HUD (`Rolar`, `Falar`, `Abrir`, `Ler`, `Erguer`, `OPÇÕES`, etc.), com seletor direto na Aba Principal da Launcher e no menu F8 do PC (mantendo prioridade para patches externos `.bps/.ips/.ups`).
- **Estúdio Gráfico Manual Completo (Perfil Personalizado):** Todos os ajustes individuais expostos na Launcher e no Side Overlay (`Leve`, `Equilibrado`, `Máximo` e `Personalizado` automático), com reset por seção e geral, escala interna (`Auto / 1×–4×`), toggles reais de Sombras/Contact AO/Bloom/Iluminação, limite de partículas (`Desligado / 32–160`) e sliders de Escurecimento e Força das Luzes de Interior.
- **Toggle Dedicado de Desfoque Tilt-Shift:** Desfoque Diorama opcional com **bypass real na GPU (custo zero)** quando desativado.
- **Comparação 50/50 ao Vivo e Troca Instantânea Original ↔ HD-2D:** Compare sem reiniciar (`F2` no Linux ou direto no Overlay Lateral no Android).

### Desempenho, Taxa de Quadros e Filtros Clássicos
- **Até 120 / 144+ FPS + VSync ao Vivo:** Opções de FPS (`30`, `60`, `90`, `120`, `144`, `Auto (Tela)`, `Ilimitado`) com troca instantânea do swapchain Vulkan (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) sem acelerar a lógica do jogo.
- **Pacote Completo de Shaders/Filtros Clássicos (PC e Android):** `Grade LCD`, `GBA Portátil`, `Scanlines`, `CRT Compósito`, `CRT RF`, `Vinheta` e `Correção de Cor GBA`, com bypass total na GPU quando desligado.
- **Otimizações ARM64 NEON e Alinhamento 16 KB:** Áudio PCM estéreo e mapa de altura acelerados em NEON; `libmain.so` compilado com `-Wl,-z,max-page-size=16384` (compatibilidade total com Android 15+).

### Experiência Android, Controles e Tradução Externa PT-BR
- **Launcher Jetpack Compose e Overlay Lateral Translúcido:** 5 abas organizadas (*Jogar*, *Gráficos*, *Controles*, *ROM*, *Sobre*), seletor de idioma ao vivo (**PT-BR / EN / ES**) e painel lateral translúcido (~40% da tela) para ajustar tudo assistindo o jogo mudar em tempo real.
- **Controles Touch *Liquid Glass* + Controles Físicos:** Ícones contextuais para gameplay e menus, editor de posição dos botões em tempo real na tela, acelerador `2x`/`3x`, atalhos de Save/Load State e ocultação automática ao conectar controle físico (`L3+R3` ou `Select+L1` abre o overlay).
- **Patcher Não Destrutivo de Tradução Externa (`.bps` / `.ips` / `.ups`):** Aplique traduções da comunidade (como **PT-BR** com suporte completo a acentos e ROMs expandidas até 32 MB) localmente sem alterar sua ROM USA original, além de backup/restauração de saves `.sav`.

---

## Instalação e Uso

### ROM Base Obrigatória (Não Incluída)
Forneça sua própria cópia legalmente extraída da versão **USA** de *The Legend of Zelda: The Minish Cap*:
- **Código de Região (`0xAC`):** `BZME` (USA)
- **SHA-1 esperado:** `b4bd50e4131b027c334547b4524e2dbbd4227130`

### Android (`arm64-v8a` — Android 10–17 / API 29–37 / Vulkan 1.1)
1. Baixe `MinishCapHD2D-v1.2.0-android-arm64.apk` na página de [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest) e instale no aparelho (com **Auto-Updater integrado**, futuras versões podem ser baixadas e instaladas direto pela Launcher!).
2. Abra o **Minish Cap HD-2D** e acesse a aba **ROM**.
3. Toque em **Importar ROM USA (`.gba` / `.zip`)** e selecione sua ROM legalmente extraída — a validação SHA-1 ocorre 100% localmente.
4. *(Opcional — Tradução PT-BR)* Escolha **Português (Brasil)** direto na aba **Jogar**, ou aplique um patch externo (`.bps` / `.ips` / `.ups`) de forma não destrutiva na aba **ROM**.
5. Volte para a aba **Jogar** e toque em **Entrar em Hyrule**! Pressione **Voltar** (ou `L3+R3` / `Select+L1` no controle) durante o jogo para abrir o Estúdio HD-2D ao Vivo.

### Windows (`x86_64` — Binário Pronto da Release)
1. Baixe e extraia `MinishCapHD2D-v1.2.0-windows-x86_64.zip` na aba [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Copie sua ROM USA legalmente extraída para dentro da pasta extraída com o nome `baserom.gba`.
3. Clique duas vezes em **`run.bat`** (ou `tmc_pc.exe`) — binário 100% autocontido, sem DLLs extras.
   - Pressione **`F2`** para alternar **GBA Original ↔ HD-2D** ao vivo.
   - Pressione **`F8`** para abrir o menu completo de configurações e Estúdio HD-2D.

### Linux (`x86_64` — AppImage Portátil ou `.tar.gz` Nativo)
**Opção A — AppImage Portátil (Recomendado):**
1. Baixe `MinishCapHD2D-v1.2.0-x86_64.AppImage` na aba [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest).
2. Coloque sua ROM USA legalmente extraída (`baserom.gba`) na mesma pasta do AppImage (ou em `~/.local/share/MinishCapHD2D/baserom.gba`).
3. Dê permissão de execução e abra:
   ```bash
   chmod +x MinishCapHD2D-v1.2.0-x86_64.AppImage
   ./MinishCapHD2D-v1.2.0-x86_64.AppImage
   ```

**Opção B — Arquivo `.tar.gz` Nativo:**
1. Baixe e extraia `MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz` na aba [GitHub Releases](https://github.com/dfdx047/MinishCapHD2D/releases/latest):
   ```bash
   tar -xzf MinishCapHD2D-v1.2.0-linux-x86_64.tar.gz
   cd MinishCapHD2D-v1.2.0-linux-x86_64
   ```
2. Copie sua ROM USA legalmente extraída para dentro dessa pasta com o nome `baserom.gba`.
3. Execute:
   ```bash
   ./run.sh
   ```
   - Pressione **`F2`** para alternar **GBA Original ↔ HD-2D** ao vivo.
   - Pressione **`F8`** para abrir o menu completo de configurações e Estúdio HD-2D.

### Linux (Compilação a partir do Código-Fonte)
Pré-requisitos: `python3`, `xmake`, `cmake`, `clang`/`gcc`, `sdl3`, `vulkan-headers`, `glslang`/`shaderc`, `libpng`, `fmt`, `nlohmann-json`.
```bash
git clone https://github.com/dfdx047/MinishCapHD2D.git
cd MinishCapHD2D
# Coloque sua ROM USA legalmente extraída em ./baserom.gba
python3 build.py --usa
cd dist/USA && ./tmc_pc
```
Para compilar a versão Android (NDK r28 + Java 17 + Gradle), consulte [DOCS/ANDROID_PORT.md](DOCS/ANDROID_PORT.md) e [DOCS/TRANSLATION_PTBR.md](DOCS/TRANSLATION_PTBR.md).

---

## Presets de Desempenho e Dispositivos Testados

| Perfil | Shadow Map | Partículas | Hardware Recomendado |
| :--- | :---: | :---: | :--- |
| **Leve** | `512 × 512` | 32 | Celulares de entrada / intermediários antigos e portáteis leves |
| **Equilibrado** *(Padrão)* | `1024 × 1024` | 64 | Intermediários Snapdragon / Mali / Dimensity |
| **Máximo** | `2048 × 2048` | 128 | Topos de linha, portáteis high-end e GPUs Linux |

### Dispositivos Validados
- **Linux Desktop:** CachyOS (Wayland) · AMD Ryzen 9 7900X3D · NVIDIA RTX 4080 SUPER — 120–144+ FPS travados no Máximo.
- **AYN Odin 3** *(Snapdragon 8 Elite / Adreno)* — **120 FPS** cravados (`8.3 ms`, RGBA16F HDR) no Máximo.
- **Retroid Pocket 5** *(Snapdragon 865 / Adreno 650)* — **60 FPS** fluidos em Equilibrado / Máximo.
- **POCO X6 Pro** *(Dimensity 8300-Ultra / Mali-G615)* — **60–120 FPS** fluidos em Equilibrado / Máximo.
- **Anbernic RG Cube** *(Unisoc T820 / Mali-G57)* — **60 FPS** jogáveis em Leve / Equilibrado.
- **Xiaomi Mi A3** *(Snapdragon 665 / Adreno 610)* — **60 FPS** jogáveis em Leve.

---

## Comunidade e Apoio

- **Repositório no GitHub:** [github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)
- **Comunidade no Discord:** [discord.gg/nXSANX9V6k](https://discord.gg/nXSANX9V6k)
- **Apoie no Ko-fi:** [ko-fi.com/dfdx047](https://ko-fi.com/dfdx047)
- **YouTube:** [youtube.com/@DFDX47](https://www.youtube.com/@DFDX47)

---

## Créditos, Aviso Legal e Licença

- **Port Nativo Upstream:** [Project Picori (`999sian/tmc`)](https://github.com/999sian/tmc)
- **Descompilação GBA:** [zeldaret/tmc](https://github.com/zeldaret/tmc)
- **Changelogs:** [CHANGELOG.pt-BR.md](CHANGELOG.pt-BR.md) · [CHANGELOG.md](CHANGELOG.md) · [CHANGELOG.es.md](CHANGELOG.es.md)
- **Aviso Legal:** [DISCLAIMER.md](DISCLAIMER.md)
- **Licença:** Distribuído sob a **GNU General Public License v3.0** — veja [LICENSE](LICENSE) e [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

## Como dar crédito

Se você fizer fork, redistribuir ou reutilizar código escrito por **DFD (dfdx047)** no MinishCapHD2D, mantenha [LICENSE](LICENSE), [NOTICE](NOTICE), [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md), os cabeçalhos de copyright/SPDX nos arquivos de autoria de **DFD (dfdx047)** e a atribuição na tela **Sobre** do app (termo adicional da **Seção 7(b)** da GPLv3 apenas para a parte de DFD (dfdx047) — veja [NOTICE](NOTICE)), creditando **DFD (dfdx047)** ([https://github.com/dfdx047/MinishCapHD2D](https://github.com/dfdx047/MinishCapHD2D)) junto ao **Project Picori** (`999sian/tmc`) e todos os contribuidores upstream.
