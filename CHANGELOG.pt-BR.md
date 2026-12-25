# Registro de Alterações (Changelog)

> 🌐 **Idiomas:** [🇺🇸 English](CHANGELOG.md) | **🇧🇷 Português (Brasil)** | [🇪🇸 Español](CHANGELOG.es.md)

## v1.2.0 — Erradicação de Artefatos Visuais, Controles Gráficos Completos, Auto-Updater Android e Linux AppImage (2026-12-25)

Atualização focada em polimento visual, integridade de shaders, experiência de uso e distribuição multiplataforma para **Android (`arm64-v8a`, Android 10–17 / API 29–37)**, **Linux (`x86_64` AppImage e `.tar.gz`)** e **Windows (`x86_64` `.zip`)**, validada em hardware real no **AYN Odin 3 (Adreno 830 / 120 Hz)**, **POCO X6 Pro (Arm Mali-G615)**, **Xiaomi Mi A3 (Adreno 610)** e **CachyOS Linux**.

### Correções Visuais Críticas (Validadas em Hardware Real)
- **Flores Gigantes e Arcos dos Portões da Vila Minish Corrigidos (Zero Caixas Retangulares):**
  - As flores gigantes roxas e brancas sobre as árvores da Vila Minish (`BG2` ao lado de trevos `BG1`) agora compartilham a mesma elevação de copa, eliminando totalmente a caixa escura retangular de "PNG recortado", sem quadrados claros na terra e mantendo as flores íntegras também no modo *2.5D Clássico*.
  - Os arcos de trevo dos portões da Vila Minish (metatiles `BG1` com pixels de terra marrom pintados junto ao arco) agora filtram o vazamento de terra tanto na projeção/recepção de sombra quanto no Contact AO e na névoa baixa (`bg1Lift` / `canopyLift`), projetando sombras orgânicas no formato exato das folhas do arco com zero faixas retangulares horizontais na estrada.
- **Fim do Retângulo Escuro Translúcido em Movimento nas Áreas Externas:**
  - Substituído `fract()` em ponto flutuante dentro de `hash21()` e `vNoise()` em todos os 6 shaders HD-2D (`hd2d_mirage_scene`, `hd2d_mirage_mobile`, `hd2d_composite`, `hd2d_diorama_scene`, `hd2d_water`, `hd2d_surface`) por hash inteiro PCG sem sinal (`ivec2`/`uvec2`) e oitavas de nuvens rotacionadas não-ortogonais — erradicando a descontinuidade de coordenadas negativas na Adreno 830 (`0/36` ocorrências em vídeos de 36s no Odin 3 e POCO X6 Pro).

### Auditoria Ponta a Ponta de Sombras, Iluminação e Câmera / Altura da Câmera
- **Controles Validados ao Vivo (Mín × Máx, 0 Travamentos):**
  - Adicionado **Altura / Zoom da Câmera (`0.75×–1.45×`)** de ponta a ponta na Launcher, Overlay Lateral ao Vivo, `SettingsRepository`, JNI e matrizes de câmera do *Diorama Mirage* e *2.5D Clássico*.
  - Sliders de Ângulo e Altura do Sol agora aplicam deslocamento ao vivo mesmo com o Ciclo Dia/Noite ativo; desligar Iluminação Dinâmica desativa bevel/raios solares com limpeza; *2.5D Clássico* agora acompanha o Ciclo Dia/Noite; *HD-2D Plano* respeita força de sombra, direção do sol e raios solares; aviso claro nos controles 3D quando em modos planos.
  - Adicionado Contact AO orgânico de silhueta em exteriores e conexão real do slider de Microtextura de Pixel no *Diorama Mirage*.

### Auto-Updater Integrado no Android e Seção Comunidade na Tela Inicial
- **Atualizador Automático Completo no App (Android):**
  - Consulta a API de Releases do GitHub (`repos/dfdx047/MinishCapHD2D/releases`), compara versões SemVer, verifica silenciosamente ao abrir a Launcher (ativado por padrão e configurável) e manualmente via botão **"Verificar atualizações"**.
  - Canal dedicado de notificação Android (suporte a `POST_NOTIFICATIONS` no Android 13+) + diálogo visual rico com ícone do projeto, transição de versão, tamanho do APK, changelog trilíngue (`PT-BR` / `EN` / `ES` com chips de idioma e fallback `EN`), barra de progresso de download (MB + %) e instalação direta via `FileProvider` preservando saves, ROM e configurações.
- **Seção "Comunidade" na Aba Principal da Launcher:**
  - Cartão responsivo no final da aba **Jogar** (4 colunas em paisagem, grade 2×2 em retrato, navegável por controle) com ícones dedicados para **GitHub**, **Discord**, **Ko-fi** e **YouTube**, removendo duplicatas da aba Sobre.

### Empacotamento e Infraestrutura
- **Linux `AppImage` Universal (`MinishCapHD2D-v1.2.0-x86_64.AppImage`):** AppImage portátil e autocontido com `AppRun`, `.desktop`, ícone PNG, shaders Vulkan SPIR-V e assets embutidos — executado e validado no CachyOS Linux.
- **Workflows do GitHub Actions Somente Manuais:** Removidos gatilhos automáticos de `push`/`pull_request` (mantendo apenas `workflow_dispatch:`) para encerrar e-mails indesejados de falha de CI.

## v1.1.0 — Mundo Vivo, Tradução PT-BR Embutida, Estúdio Gráfico Manual e Otimização Mali-G615 / Adreno 610 (2026-12-25)

Grande atualização multiplataforma para **Android (`arm64-v8a`, Android 10 até 17 / API 29–37)**, **Linux (`x86_64`)** e **Windows (`x86_64`)**, validada em hardware real no **POCO X6 Pro (Arm Mali-G615)**, **Xiaomi Mi A3 (Snapdragon 665 / Adreno 610 / Android 17)** e **AYN Odin 3 (Snapdragon 8 Elite / Adreno 830 / 120 Hz)**.

### Principais Novidades
- **Tradução PT-BR 100% Embutida + HUD em Pixel Art (`assets/lang/pt_br/`):**
  - 100% das 80 tabelas de texto traduzidas e embutidas nativamente (`texts_ptbr.bin`: 3.699 slots, 2.909 não vazios, 0 erros de códigos de controle, 0 glifos inválidos, acentuação PT-BR completa) + 15 sprites 4bpp do HUD (`hud_actions_ptbr.bin`: `Rolar`, `Falar`, `Abrir`, `Ler`, `Erguer`, `OPÇÕES`, etc.), validados por `tools/validate_ptbr_translation.py`.
  - Seletor dedicado de **Idioma do Jogo** direto na Aba Principal da Launcher Android e no menu F8 do PC (`Original USA` ↔ `Português (Brasil)`), mantendo prioridade automática para patches externos `.bps` / `.ips` / `.ups`.
- **Estúdio Gráfico Manual Completo & Perfil Personalizado:**
  - Todos os parâmetros do HD-2D expostos individualmente na Launcher e no Side Overlay (`Leve`, `Equilibrado`, `Máximo` e `Personalizado` automático), com botões de restaurar por seção e geral, 100% sincronizados via `MultiProcessDataStore`.
  - Adicionados **Escala Interna (`Auto / 1×–4×`)**, chaves reais de **Sombras**, **Contact AO**, **Iluminação Dinâmica**, **Bloom Seletivo** e **Remaster de Interiores**, **Qualidade de Sombra (`512 / 1024 / 2048`)**, **Normal Map de Personagens**, **Intensidade da Água**, **Vinheta**, **Limite de Partículas HD (`Desligado / 32 / 64 / 96 / 128 / 160 / Auto`)**, e sliders de **Escurecimento e Força das Luzes de Interior**.
- **Remaster Físico de Interiores + Ciclo Dia/Noite Interno:**
  - Interiores mais aconchegantes e escurecidos onde fontes físicas reais (forja do Smith na boca da fornalha com faíscas, lareiras, fornos, lâmpadas e janelas/portas solares ou sob luar) projetam luz, sombras direcionais e Contact AO em sincronia contínua com as 6 fases do ciclo Dia/Noite.
  - Calibração anti-estouro para lojas/padarias claras (detecção estrita de brasa/fogo real + rolloff interno em `0.86`), garantindo zero estouro na Padaria de Hyrule.
- **Mundo Vivo — Vento em Rajadas & Ciclo Dia/Noite de 24 Minutos:**
  - Rajadas intermitentes de vento balançando copas de árvores, grama alta e faixas sutis de ar (`Sutil / Normal / Forte`).
  - Ciclo contínuo de 6 fases (Amanhecer, Manhã, Meio-Dia, Pôr do Sol, Crepúsculo e Noite sob luar prateado com vaga-lumes) com modos `12 / 24 / 48 min`, `Relógio do Sistema` e `Horário Fixo`.
- **Clareiras Orgânicas de Sol (*Dappled Sunlight* estilo Pokémon):**
  - Removida a faixa/linha diagonal reta artificial na tela, substituída por manchas e clareiras solares orgânicas em *world-space* (clareiras amplas de nuvens no Overworld, manchas filtradas por folhas em Minish Woods, desativado em interiores/dungeons).
- **Modo Retrato Nativo Expandido 1:1 & Ultrawide 20:9/21:9 sem Esticar:**
  - Expansão vertical real 1:1 com barra ergonômica dedicada de controles, Side Overlay em gaveta inferior, rotação ao vivo Paisagem ↔ Retrato sem reiniciar e modos explícitos `3:2` / `16:9` / `Ultrawide` / `Esticar`.

### Correções Críticas de Estabilidade e Desempenho (Mali-G615, Adreno 610 e Android 10–17)
- **Zero Congelamentos ao Trocar Modo Gráfico / Preset ao Vivo (Estresse 10/10 aprovado na Mali-G615):**
  - `Port_Android_ApplyPendingCommands()` movido para o início seguro de `Port_PPU_PresentFrame()` (fora de qualquer command buffer/swapchain aberto), adicionados `Port_HD2D_PrepareTargetsBeforeCmd()` e `Hd2d_Diorama_PrepareTargetsBeforeCmd()` com `SDL_WaitForGPUIdle()` antes de destruir/recriar texturas, e `Port_GPU_SetVSync()` protegido contra recriações redundantes de swapchain.
- **Troca de Proporção de Tela ao Vivo & Correção da Emenda Widescreen:**
  - Atualização imediata de `virtuappu_mode1_set_frame_geometry()` antes do fast-skip do HD-2D para trocar `3:2`, `16:9`, `Ultrawide` e `Esticar` ao vivo sem travar; `Port_Widescreen_UpdateShadows()` mantido travado no VBlank para eliminar pulos na borda direita em >60 FPS.
- **Fim dos Travamentos ao Andar na Arm Mali-G615 (POCO X6 Pro `2712×1220`):**
  - Telemetria Compose limitada a 2 Hz (somente quando visível/alterada), `LiquidGlassDpad` isolado na fase de `Canvas` com deduplicação de toque 240 Hz / JNI, bloom em 32-bit `R11G11B10_UFLOAT`, `sceneScale` calibrado em `0.50×` (`1356×610`) em telas >2000 px e raymarch de sombras otimizado.
  - Benchmark real andando continuamente por 32s no D-Pad saltou de **33,17 FPS (pior stutter de 139,19 ms)** para **91,54 FPS (mínimo 85,58 FPS, 0 crashes)**!
- **Otimização Extrema & Blindagem Visual na Adreno 610 (Xiaomi Mi A3 / Android 17):**
  - Caminho rápido CPU-MRT + shader mobile 2-pass `RGBA8` zero-spill (`hd2d_mirage_mobile.frag`) fixado em todos os perfis na Adreno 600–619 — elevando o Mi A3 de **1,9 FPS → 60,0 FPS cravados (16,6 ms)** com zero artefatos gráficos.
- **Suporte Nativo do Android 10 até Android 17:**
  - Compilação atualizada para **`minSdk = 29` (Android 10)**, **`compileSdk = 37` (Android 17)** e **`targetSdk = 37` (Android 17)**, com alinhamento ELF de 16 KB (`Align 0x4000`) e assinatura APK v2 verificada.

---

## v1.0.0 — Minish Cap HD-2D Remaster (*Diorama Mirage*) (2026-12-21)

Primeiro lançamento público oficial de **The Legend of Zelda: The Minish Cap — Remaster HD-2D (*Diorama Mirage*)** para **Windows (`x86_64`)**, **Linux (`x86_64`)** e **Android (`arm64-v8a` + ARM NEON + Vulkan 1.1)**.

### Motor Gráfico HD-2D *Diorama Mirage* (Vulkan 1.1)
- Pipeline Vulkan 1.1 completo em múltiplos passes (20+ shaders SPIR-V validados com `spirv-val --target-env vulkan1.1`) conectado diretamente às camadas MRT do PPU nativo (`BG0..BG3`, `OBJ` e HUD isolado).
- Sombras orgânicas externas em 3 camadas geradas pela silhueta real dos pixels (`BG1` + sombra ancorada aos pés de `OBJ`) com suavização determinística de 5 taps — eliminando blocos 16×16, granulado, costuras de grama alta e pop-in nas bordas da tela.
- Sombras de nuvens dinâmicas, raios de sol direcionais, névoa baixa atmosférica e partículas `✦` calibradas por bioma (Hyrule Field, Hyrule Town, Minish Woods, Lake Hylia, Deepwood Shrine, Cave of Flames).
- Shaders animados de água HDR e magma incandescente (`RGBA16F` com fallback automático `R11G11B10F` / `RGBA8` para GPUs Adreno, Mali, PowerVR e Xclipse).
- Interiores de casas 100% fiéis e limpos, sem vazamento de nuvens/sombras externas e com fidelidade absoluta às cores originais.
- Chave dedicada de **Desfoque Tilt-Shift** com **bypass real na GPU (custo zero)** quando desligada.
- **Comparação 50/50 ao vivo** e troca instantânea **GBA Original ↔ HD-2D** (`F2` no Linux ou pelo Overlay Lateral no Android).

### Desempenho, FPS Alto e Shaders Clássicos
- Suporte nativo a **30 / 60 / 90 / 120 / 144 / Auto (Tela) / Ilimitado FPS** com chave de **VSync ao vivo** (`FIFO` ↔ `IMMEDIATE`/`MAILBOX`) e frame pacer desacoplado sem acelerar a lógica do jogo.
- Pacote completo de filtros clássicos de tela no PC e no Android (`Grade LCD`, `GBA Portátil`, `Scanlines`, `CRT Compósito`, `CRT RF`, `Vinheta`, `Correção de Cor GBA`), com bypass total na GPU quando desativado.
- Três perfis calibrados de desempenho (**Leve `512`**, **Equilibrado `1024`**, **Máximo `2048`**).
- Otimizações ARM64 NEON no áudio PCM estéreo e no mapa de altura; `libmain.so` compilado com `-Wl,-z,max-page-size=16384` (alinhamento de 16 KB exigido pelo Android 15+).

### Launcher Jetpack Compose, Overlay ao Vivo e Tradução Externa PT-BR
- Launcher moderno no tema **Hyrule Emerald & Picori Gold** com 5 abas (*Jogar*, *Gráficos*, *Controles*, *ROM*, *Sobre*), banner animado, persistência em DataStore e troca de idioma ao vivo (**PT-BR / EN / ES**).
- **Estúdio HD-2D ao Vivo (Overlay Lateral Translúcido)** (~40% da largura, sem escurecer a tela inteira) para ajustar sliders HD-2D, shaders clássicos, proporção de tela (`Original 3:2`, `16:9`, `Ultrawide`), FPS e VSync vendo o jogo mudar em tempo real.
- Controles touch **Liquid Glass** adaptativos (ícones de combate/itens no gameplay e botões compactos nos menus), editor de posição dos botões na tela em tempo real, acelerador `2x`/`3x`, atalhos de Save/Load State e ocultação automática com controle físico (`L3+R3` ou `Select+L1` abre o overlay).
- Validador local SHA-1 da ROM USA (`BZME`), patcher não destrutivo de traduções externas (`.bps` / `.ips` / `.ups`, com suporte a ROMs expandidas de 32 MB e acentuação PT-BR completa) e backup/restauração de saves `.sav`.

> Baseado no [Project Picori (`999sian/tmc`)](https://github.com/999sian/tmc) `v0.9.6` e na descompilação [zeldaret/tmc](https://github.com/zeldaret/tmc). Consulte [CHANGELOG.md](CHANGELOG.md) para o histórico completo do upstream.
