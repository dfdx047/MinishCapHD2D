# Registro de Alterações (Changelog)

> 🌐 **Idiomas:** [🇺🇸 English](CHANGELOG.md) | **🇧🇷 Português (Brasil)** | [🇪🇸 Español](CHANGELOG.es.md)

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
