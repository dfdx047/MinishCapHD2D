# HD-2D Visual Style Bible — *The Legend of Zelda: The Minish Cap*

> **Referências auditadas (frames curados em [`DOCS/refs/frames/`](refs/frames/)):**
> - **Sea of Stars:** [`01_sos_daylight_waterfall.png`](refs/frames/01_sos_daylight_waterfall.png), [`02_sos_water_reflections_foam.png`](refs/frames/02_sos_water_reflections_foam.png)
> - **Eastward:** [`03_eastward_dungeon_cold_shadow_bloom.png`](refs/frames/03_eastward_dungeon_cold_shadow_bloom.png), [`04_eastward_overworld_cast_shadows.png`](refs/frames/04_eastward_overworld_cast_shadows.png)
> - **Dragon Quest III HD-2D Remake:** [`05_dq3_castle_interior_candles.png`](refs/frames/05_dq3_castle_interior_candles.png), [`06_dq3_overworld_river_specular.png`](refs/frames/06_dq3_overworld_river_specular.png), [`07_dq3_tavern_godrays_stone.png`](refs/frames/07_dq3_tavern_godrays_stone.png), [`08_dq3_night_lanterns_fountain.png`](refs/frames/08_dq3_night_lanterns_fountain.png)
> - **2D Pixel Art Water Shader (Unity Shader Graph):** técnica de quantização em grade world-space (`Pixelization`), *caustics* celulares com squash direcional, espuma de margem em degrau nítido e cintilação especular em pixels.

---

## 1. Regras Artísticas Invioláveis ("Remaster Fiel, Zero Filtro Genérico")

1. **Pixel art da Capcom 100% preservada:** nenhuma suavização tipo pintura a óleo, zero blur em sprites/tiles, upscaling *sharp-bilinear* anti-shimmering que mantém cada pixel crisp em 1080p/4K e telas mobile.
2. **Micro-textura e relevo ancorados em world-space (`worldPos = screenPos + roomScroll`):** jamais deslizar ao mover a câmera; amplitude controlada para dar sensação tátil de pedra, grama, madeira e metal sem jamais apagar detalhes desenhados à mão.
3. **HUD 100% isolado e intocado:** corações, rupias, botões A/B/R, diálogos, banners e inventário nunca recebem luz, sombra, AO, água, partículas, névoa, bloom ou tilt-shift (como validado em `03_eastward_dungeon_cold_shadow_bloom.png` e `05_dq3_castle_interior_candles.png`).
4. **Contraste cromático quente × frio (nunca "lavado"):** luzes de sol/tocha/lanterna têm temperatura dourada/âmbar, sombras carregam um *fill* frio sutil (azul-ardósia em exteriores/dungeons, violeta-índigo em cavernas escuras) preservando pretos profundos e saturação vibrante da paleta original.
5. **Bloom estritamente seletivo:** limiar alto em exteriores diurnos (apenas fontes emissivas reais, faíscas, água com glint forte e portais Minish); nunca estourar telhados brancos, areia ou grama ao sol.

---

## 2. Alvos Numéricos por Bioma de *The Minish Cap*

| Parâmetro | `0` Overworld / Hyrule | `1` Minish Woods / Floresta | `2` Interiores / Castelo | `3` Dungeons | `4` Cave of Flames / Lava |
|---|---|---|---|---|---|
| **Referência principal** | `01_sos`, `04_eastward`, `06_dq3` | `01_sos`, `04_eastward`, `07_dq3` | `05_dq3`, `07_dq3` | `03_eastward`, `08_dq3` | `03_eastward`, `07_dq3` |
| **Ambient RGB (linear)** | `(0.80, 0.82, 0.86)` | `(0.68, 0.76, 0.72)` | `(0.54, 0.50, 0.50)` | `(0.36, 0.40, 0.50)` | `(0.46, 0.32, 0.28)` |
| **Key / Sun RGB** | `(0.34, 0.30, 0.21)` | `(0.32, 0.30, 0.19)` | `(0.22, 0.19, 0.14)` | `(0.13, 0.15, 0.21)` | `(0.24, 0.14, 0.10)` |
| **Key / Sun Dir (XYZ)** | `(-0.44, -0.58, 0.68)` | `(-0.48, -0.56, 0.67)` | `(-0.36, -0.58, 0.73)` | `(-0.20, -0.65, 0.73)` | `(-0.18, -0.62, 0.76)` |
| **Shadow Tint RGB** | `(0.60, 0.69, 0.88)` | `(0.48, 0.62, 0.68)` | `(0.42, 0.44, 0.58)` | `(0.28, 0.34, 0.54)` | `(0.38, 0.22, 0.26)` |
| **Torch / Lantern Temp** | `~2900K (1.00, 0.78, 0.46)` | `~3000K (1.00, 0.82, 0.48)` | `~2700K (1.00, 0.72, 0.38)` | `~2500K (1.00, 0.66, 0.32)` | `~2100K (1.00, 0.46, 0.16)` |
| **Normal Strength (BG / OBJ)** | `0.80 / 0.28` | `0.85 / 0.28` | `0.90 / 0.30` | `0.95 / 0.30` | `0.95 / 0.32` |
| **Micro-Texture Amp (BG)** | `0.055` (grama/terra/madeira) | `0.060` (folhagem/musgo) | `0.050` (madeira/pedra) | `0.075` (tijolo/argamassa) | `0.080` (rocha vulcânica) |
| **Contact AO Radius / Str** | `3.5 px / 0.32` | `4.0 px / 0.38` | `4.0 px / 0.42` | `4.5 px / 0.48` | `4.5 px / 0.46` |
| **Cast Sprite Shadow Opacity** | `0.34` (sol consistente) | `0.36` (sol sob copa) | `0.32` (luz dominante) | `0.40` (tocha/lanterna) | `0.38` (lava/tochas) |
| **Bloom Threshold / Knee** | `0.98 / 0.22` | `0.94 / 0.24` | `0.88 / 0.26` | `0.82 / 0.28` | `0.78 / 0.30` |
| **God Rays Opacity** | `0.04` (sutil) | `0.22` (feixes de copa) | `0.18` (janelas/claraboias) | `0.06` (poços/aberturas) | `0.05` (calor ascendente) |
| **Low Fog Opacity / Color** | `0.02 / (0.86, 0.92, 1.00)` | `0.13 / (0.62, 0.84, 0.72)` | `0.05 / (0.82, 0.76, 0.68)` | `0.16 / (0.34, 0.44, 0.66)` | `0.14 / (0.72, 0.30, 0.16)` |
| **Color Grading Bias (RGB)** | `(1.02, 1.01, 0.97)` | `(0.98, 1.03, 0.96)` | `(1.03, 1.00, 0.95)` | `(0.96, 1.00, 1.05)` | `(1.06, 0.97, 0.92)` |
| **Vignette Strength** | `0.05` | `0.12` | `0.16` | `0.26` | `0.28` |

> **Exceções específicas de área preservadas:**
> - `AREA_ROYAL_VALLEY (0x09)`: usa atmosfera crepuscular azul-violeta (`ambient=(0.46, 0.52, 0.68)`, névoa `0.20`, vagalumes/espectros frios).
> - `AREA_TEMPLE_OF_DROPLETS (0x60)`: usa tint gelo-ciano (`ambient=(0.36, 0.48, 0.60)`, especular gelo elevado).
> - `AREA_CASTOR_WILDS (0x04)`: ativa névoa baixa de pântano (`0.16` esverdeada) e material `Swamp` em `ACT_TILE_19 (0x13)`.

---

## 3. Especificação de Materiais e Superfícies (`MaterialMapTex` + `hd2d_surface.frag`)

| ID | Código (`R8_UNORM`) | Classe | Fonte no Motor (`gMapBottom`/`gMapTop`) | Micro-Relevo World-Space | Specular / Roughness |
|---|---|---|---|---|---|
| `0` | `0.00` | `Dirt / Path` | Chão neutro overworld / interiores | Granulação fina de terra/areia | Roughness `0.85`, spec `0.04` |
| `1` | `0.10` | `Stone / DungeonBrick` | Dungeons, cavernas, paredes sólidas (`occ > 0`) | Argamassa em grade 8×8 + grão mineral | Roughness `0.55`, spec frio `0.22` |
| `2` | `0.20` | `Grass / Foliage` | Overworld/Floresta (`ACT_TILE_47`, albedo verde) | Lâminas/folhas orgânicas + *SSS* solar | Roughness `0.78`, *SSS* quente `0.16` |
| `3` | `0.30` | `Wood / Roof` | Interiores, pontes, telhados quentes/marrons | Veio horizontal suave | Roughness `0.65`, spec `0.12` |
| `4` | `0.40` | `Water (Shallow/Deep)` | `ACT_TILE_14..17` (`0x0E..0x11`) | Ondas pixel-snapped + caustics + espuma + reflexo OBJ | Roughness `0.16`, spec glint `0.75` |
| `5` | `0.50` | `Ice` | `ACT_TILE_18` (`0x12`) | Facetas cristalinas frias + reflexo suave | Roughness `0.12`, spec frio `0.85` |
| `6` | `0.60` | `Swamp` | `ACT_TILE_19` (`0x13`) | Onda viscosa lenta + bolhas/névoa verde | Roughness `0.38`, spec `0.28` |
| `7` | `0.70` | `Lava` | `ACT_TILE_90` (`0x5A`) | Fluxo incandescente + crosta escura + emissão Bloom | Auto-emissivo `1.35`, glow quente |
| `8` | `0.80` | `Metal / Gold / Emissive` | Baús, rupias, botões, portais (`ACT_TILE_61`, `meta.g`) | Polido, quase sem ruído | Roughness `0.22`, spec quente `0.65` |
| `9` | `0.90` | `Character OBJ` | `WorldMeta.B > 0.5` | Normal reduzida (`0.28`), zero granulação, glint em espada/escudo | Roughness `0.45`, rim/spec sutil `0.22` |

---

## 4. Orçamento de GPU e Presets (PC + Android `arm64-v8a` Vulkan 1.1)

| Recurso | `Low (Mobile)` | `Medium` | `High (PC)` |
|---|---|---|---|
| **Pass 1 MRT PPU** | `W×160` (`RGBA8`) | `W×160` (`RGBA8`) | `W×160` (`RGBA8`) |
| **Pass 2 Surface + Normal + AO** | `W×160`, AO 4-tap | `W×160`, AO 8-tap | `W×160`, AO 8-tap |
| **Pass 3 Lighting + Shadows** | `W×160`, 16 steps (1 ray), cast shadow 1-tap | `W×160`, 28 steps (3 rays), cast shadow 3-tap | `2W×320`, 44 steps (3 rays), cast shadow 5-tap |
| **Pass 4 Water / Lava / Ice** | Integrado em Pass 3/5 (sem RT extra) | Ondas + caustics + espuma + reflexo OBJ | Ondas + caustics + espuma + reflexo OBJ completo |
| **Pass 5 Dual-Kawase Bloom** | 3 níveis mip (`RGBA16F`/`RGBA8`) | 3 níveis mip (`RGBA16F`) | 4 níveis mip (`RGBA16F`) |
| **Pass 6 HD Particles (Native)** | Máx. 48 partículas ativas | Máx. 96 partículas ativas | Máx. 160 partículas ativas |
| **Pass 7 Final Composite** | Sharp-bilinear + grading + HUD | + God Rays + Fog + Specular | + God Rays + Fog + Tilt-Shift (opcional) |

---

## 5. Calibração Visual Definitiva de Lançamento — "ALTTP HD-2D Look" (`Diorama Mirage`)

Calibrada lado a lado com a referência em `DOCS/refs/frames/alttp/` (`t02_mist_forest`, `t08_orbs_glow`, `t15_sunrays_transition`, `t17_golden_clearing`) preservando o plano contínuo sem cubos/seams do modo `Diorama Mirage` e conformidade total Vulkan 1.1 mobile (`60 FPS` no Android, `~133–149 FPS` no PC):

1. **Contraste Quente × Frio & Grading Anti-Neon (`hd2d_diorama.cpp`, `hd2d_diorama_composite.frag`):**
   - Sol dourado quente (`~#FFE4A4`) contra sombras profundas esmeralda-petróleo/índigo (`~#142930` em `Minish Woods`, azul-ardósia rico em `Hyrule Town/Field/Lake Hylia`, índigo/vinho profundo em `Deepwood Shrine` e `Cave of Flames`).
   - Correção seletiva de verde-limão cru de GBA para verde esmeralda/musgo pictórico sem apagar flores vermelhas/laranjas, rupias, cabelo e túnica do Link.
2. **Sombras de Copa em Cúpula + Contact AO Profundo (`hd2d_diorama.cpp`, `hd2d_mirage_scene.frag`):**
   - Blocos de sombra estanques (`emitSolidShadowBox`) sem frestas em nenhum ângulo solar, com chanfro/cúpula nas quinas externas de árvores (`mirageTreeShadow`), selamento de frestas de 1 tile em `casterTopY[]`, penumbra orgânica em florestas e Contact AO duplo anel suave (`6 px + 11.5 px`) sem linhas de grade 16 px.
3. **Névoa Volumétrica Baixa com Separação de Altura (`WorldMeta.r` + `uHeightTex`):**
   - Bruma ciano-azulada baixa (`#4A7B91`, densidade `0.36`) em `Minish Woods` / `Deepwood Shrine`, verde-musgo em `Castor Wilds`, índigo em `Royal Valley` e fumaça âmbar sutil (`0.13`) em `Cave of Flames` — pairando sobre `BG2` chão e afinando sobre copas `BG1` e ao redor do Link; ar limpo (`0.03`) em `Hyrule Town / Field / Lake Hylia`.
4. **Luzes Pontuais Coloridas + Scatter na Névoa:**
   - Tochas, lanterna, portais Minish, fadas, rupias/elementos, espada carregada e lava iluminam o cenário ao redor e espalham halo colorido na névoa baixa.
5. **Bloom Cirúrgico de Núcleo (`hd2d_diorama_bloom_pre.frag`, threshold `0.90`, knee `0.14`):**
   - Concentrado em núcleos emissivos e picos solares reais, sem borrar o rosto do Link/Zelda nem lavar telhados.
6. **God Rays Dourados + Partículas em Estrela Pixel-Art (`✦`):**
   - Feixes diagonais dourados acompanhando o ângulo solar e aberturas das nuvens; esporos mágicos em `Minish Woods`, `Deepwood Shrine`, portais e carga de espada renderizados como estrelas pixel-art nítidas de 4 pontas (`✦`) em `hd2d_particle.frag`.
7. **Tilt-Shift Contido (`~68%` centro 100% nítido) + Bypass Real na GPU (`tilt_shift_enabled`):**
   - `focusBandWidth = 0.34f`, `tiltShiftStrength = 0.88f` (bokeh restrito aos extremos topo `~18%` e base `~14%`).
   - Quando `tilt_shift_enabled == false` (ou `TMC_HD2D_TILTSHIFT=0`), ambos os passes GPU de DoF (`Pass D1` + `Pass D2`) são completamente pulados — zero custo de GPU e nitidez integral ponta a ponta (validado em `DOCS/qa_screenshots/alttp_look/02_minish_woods_notilt.png`).
