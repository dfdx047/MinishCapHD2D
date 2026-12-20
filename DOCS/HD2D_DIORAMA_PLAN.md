# Plano Arquitetural — Modo `2.5D Diorama` (*The Minish Cap* HD-2D)

> **Alvo visual auditado:** [`DOCS/refs/diorama/`](refs/diorama/) (`photo_2026-12-20_16-32-30.jpg`, `photo_2026-12-20_16-32-46.jpg`, `photo_2026-12-20_16-32-50.jpg`) — maquete 2.5D inclinada (~38°–42°), geometria extrudada com pixel art 100% *nearest*/nítida, sprites verticais em pé, sombras direcionais 3D longas e suaves com tint frio, iluminação solar vibrante com *Sun Bloom*, *Tilt-Shift Depth of Field* real (foco cristalino no Link, bokeh cremoso no topo e na base) e HUD 2D 100% puro por cima.

---

## 1. Auditoria do Motor Upstream (`port/port_voxel.{h,cpp}` + `port/port_draw.c`)

### O que o Project Picori (`999sian/tmc`) já implementa muito bem
1. **Decodificação 100% GPU de VRAM/Mapas/Paletas ao vivo (`voxel.frag`):** lê `gVram` (`256×384 R8_UINT`), `gMapDataBottomSpecial` + `gMapDataTopSpecial` (`128×256 R16_UINT`) e `gBgPltt`/`gObjPltt` (`512×1 RGBA8`), garantindo que animações de tiles (água, lava, tochas), `SetTile`, baús e fades de paleta funcionem nativamente sem reconstruir texturas.
2. **Projeção oblíqua inversa (`BuildMap` em `port_voxel.cpp`):**
   - Classifica colunas sólidas (`collisionData == 0x0F`, excluindo água/buracos) em caixas extrudadas (parede frontal + tampo + laterais fechadas com cor dominante), cercas/muretas baixas (`ledge`), troncos/sombras de árvores, pisos rebaixados com bordas verticais (água `-3px`, buracos `-8px`) e *props* recortados por *flood-fill* (`uMask` 256×256, ex.: arbustos, placas, potes, tocos).
   - Mantém `gMapTop` elevado (`kTopLayerLift`) para copas, telhados e pontes onde o Link passa fisicamente por baixo.
   - Preenche margem externa de 24 tiles ao ar livre para que a câmera inclinada nunca revele fundo preto nas bordas da sala.
   - Carrega overrides por área em `voxel_shapes.json`.
3. **Retenção de entidades fora da tela 2D (`port/port_draw.c:424,658`):** quando `Port_Voxel_IsDrawing()` é `true`, `CheckOnScreenForDraw()` amplia a margem (`±256 px` topo/lados) e grava `gPortVoxelOamTags[128]` (`PORT_VOXEL_OAM_ENTITY`, `groundY`, `layer`, `parked`, `trueX`, `trueY`).
4. **Dither de desobstrução (`PortVoxelFade`):** atenua paredes/telhados diretamente entre a câmera e o Link/inimigos via matriz Bayer 4×4 sem quebrar depth-test.

### O que faltava no `port_voxel` para atingir o visual Diorama HD-2D
- **Sem normais 3D por face e sem iluminação:** tudo era *fullbright* 100% plano, sem diferenciação entre tampo ao sol, parede frontal, lateral e chão.
- **Sem Shadow Mapping 3D:** casas, árvores, cercas, barrancos e o Link não projetavam sombras direcionais 3D (e faltava face traseira norte nas caixas para fechar o volume contra raios solares diagonais).
- **Sem iluminação dinâmica 3D em dungeons/cavernas:** não consumia as até 64 luzes dinâmicas coletadas em `hd2d_world.cpp` (tochas, lanterna, lava, portais, explosões).
- **Sem shader de Água Viva / Lava / Gelo** nos tiles líquidos do plano 3D.
- **Sem *Sun Bloom* (Dual-Kawase)** e **sem *Tilt-Shift Depth of Field* real** (bokeh 2-pass focado no Link).
- **Sem integração com o painel `F8 → HD-2D`, presets mobile Vulkan 1.1 nem Split-Screen 50/50** (e o modo Voxel original não deve ser quebrado caso o usuário queira ativá-lo separadamente).

---

## 2. Arquitetura do Modo `2.5D Diorama` em `port/hd2d/`

Mantemos `port/port_voxel.*` 100% intacto e construímos o módulo dedicado `port/hd2d/hd2d_diorama.{h,cpp}` integrado ao `Port_HD2D_Present()`, com um hook mínimo de 2 linhas em `port/port_draw.c` (`Port_Voxel_IsDrawing() || Port_HD2D_IsDioramaActive()`) para manter entidades visíveis no frustum 3D.

### Pipeline 5-Pass Vulkan 1.1 / SPIR-V (Mobile-Ready)
1. **Pass A — Shadow Map 3D Direcional (`hd2d_diorama_shadow.{vert,frag}`):**
   - Depth-only (`1024×1024` Low/Medium, `2048×2048` High; `D32_FLOAT` ou `D16_UNORM`).
   - Projeção ortográfica centralizada na câmera e *texel-snapped* (zero shimmer ao caminhar).
   - Renderiza toda geometria extrudada fechada (incluindo face norte), props recortados e billboards de entidades com *alpha-cutout* nítido (Link, NPCs e inimigos projetam sombras reais!).
2. **Pass B — Cena 3D Diorama Iluminada (`hd2d_diorama_scene.{vert,frag}` -> `RGBA16F` + Depth):**
   - Câmera perspectiva inclinada (`pitch` padrão `40°`, `fov` `42°`, `zoom` ajustável) seguindo suavemente o scroll da sala.
   - **Iluminação Diorama:** PCF 3×3 (5 taps Low / 9 taps Med/High) com *slope + normal bias* (zero *shadow acne*), sol quente de alto brilho, sombras frias azul-ardósia, Contact AO na base das paredes/cercas/casas (`y = 0..5 px`), até 64 luzes pontuais 3D em dungeons/cavernas, e Água Viva / Gelo / Pântano / Lava integrados nos tiles líquidos do chão.
   - **Empacotamento mobile-friendly do CoC:** grava o *Circle of Confusion* (`0.0` no plano focal do Link → `1.0` no fundo distante e primeiro plano próximo) diretamente no canal `A` do target `RGBA16F`, eliminando leitura de depth buffer em GPUs mobile Vulkan 1.1!
   - Atenua suavemente decais 2D originais (`PORT_VOXEL_OAM_DECAL`) quando as sombras 3D estão ativas para evitar sombra dupla.
3. **Pass C — *Sun Bloom* Seletivo (Dual-Kawase):**
   - `hd2d_diorama_bloom_pre.frag` + reuso direto de `hd2d_bloom_down.frag` e `hd2d_bloom_up.frag` (3 mips Low/Med, 4 mips High) gerando brilho solar suave em caminhos claros, telhados, água e fontes emissivas.
4. **Pass D — *Tilt-Shift Depth of Field* Real (2-Pass Bokeh Separável):**
   - `hd2d_diorama_dof.frag` (Pass D1 horizontal + Pass D2 vertical em half-res no Low/Med e 0.75× no High) com proteção contra vazamento de desfoque sobre o Link e a faixa focal nítida.
5. **Pass E — Composição Final + HUD 2D 100% Puro + Partículas HD (`hd2d_diorama_composite.frag`):**
   - Mistura cena nítida × bokeh pelo `CoC * dof_strength`, soma *Sun Bloom*, aplica *color grading* vibrante de maquete e Split-Screen 50/50 (Original 2D na esquerda vs Diorama 2.5D na direita).
   - Sobrepõe `HudColor` (do Pass 1 MRT PPU: corações, rupias, botões A/B/R, diálogos e banners) em 2D puro e cristalino — nunca afetado por perspectiva, DoF, sombra ou bloom — e desenha partículas HD recortadas pelo alpha do HUD.

### Orçamento Android (`arm64-v8a` / Vulkan 1.1)
- Zero geometry shaders, zero tessellation, zero extensões desktop.
- `Low (Mobile)`: Shadow Map `1024×1024`, Cena 3D `0.75×`, PCF 5-tap, DoF half-res, 3 mips de bloom, ≤48 partículas.
- `Medium`: Shadow Map `1024×1024`, Cena 3D `0.85×`, PCF 9-tap, DoF half-res, 3 mips de bloom, ≤96 partículas.
- `High (PC)`: Shadow Map `2048×2048`, Cena 3D `1.0×` nativa, PCF 9-tap, DoF `0.75×`, 4 mips de bloom, ≤160 partículas.
