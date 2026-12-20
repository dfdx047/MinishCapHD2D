# Mapa Arquitetural — The Legend of Zelda: The Minish Cap HD-2D (Fase 0)

> **Projeto base:** [`999sian/tmc`](https://github.com/999sian/tmc) (Project Picori v0.9.6, branch `master`, commit `d377558`)  
> **Ambiente validado:** CachyOS (Linux x86-64 / Wayland) + NVIDIA RTX 4080 SUPER + SDL3 `3.4.22` (`SDL_GPU` backend **Vulkan + SPIR-V**)  
> **ROM validada:** `baserom.gba` (USA `BZME`, 16 MiB) — SHA-1 `b4bd50e4131b027c334547b4524e2dbbd4227130`  
> **Ferramentas de shader disponíveis no host:** `glslangValidator`, `glslc`, `spirv-val`

---

## 1. Pipeline de Vídeo Atual

### 1.1 PPU em Software (`port/ppu/`)

O antigo submódulo `ViruaPPU` foi incorporado diretamente ao repositório em `port/ppu/` (C11 + OpenMP).

- **Estruturas e globais principais:**
  - `PPUMemory` (`port/ppu/include/ppu_memory.h:16-25`): `frame_width`, `frame_pitch`, `mode` (`1` = GBA Mode 0 tiled 4-BG+OBJ; `2` = GBA Modes 1/2 affine BG2 + text BG0/BG1 + OBJ).
  - Buffers globais (`port/ppu/src/virtuappu.c:18-20`, `port/ppu/include/virtuappu.h:22-46`):
    - `uint32_t virtuappu_frame_buffer[1280 * 360]`
    - `PPUMemory virtuappu_registers`
  - Ponte com a memória GBA (`port/ppu/include/cpu/mode1.h:140-146`, vinculada em `port/port_ppu.cpp:976-981`):
    - `VirtuaPPUMode1GbaMemory` → aponta diretamente para `gIoMem` (`0x400` B), `gVram` (`0x18000` B), `gBgPltt` (256 × `u16`), `gObjPltt` (256 × `u16`), `gOamMem` (512 × `u16` = 128 entradas OAM), definidos em `port/port_gba_mem.h:11-17`.
- **Formato e dimensões do framebuffer:**
  - **Pixels:** `uint32_t` **ABGR8888** (`0xFF000000 | (b<<16) | (g<<8) | r`, expansão 5-bit via `<< 3` em `virtuappu_mode1_rgb555_to_abgr8888`, `port/ppu/src/mode1.c:406-412`). Compatível direto com `SDL_PIXELFORMAT_ABGR8888` e `SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM`.
  - **Transparência por camada:** sentinela `0x00000000u` (pixels opacos sempre têm alpha `0xFF`).
  - **Resolução:** `MODE1_GBA_WIDTH × 160` (`MODE1_GBA_WIDTH = 384` no build via `build.py` com `--widescreen_width=384`; `240` no default cru do `xmake.lua`).
- **Execução por quadro (`virtuappu_mode1_render_frame`, `port/ppu/src/mode1.c:1417-1570`):**
  1. **Passo 1 — Sequencial (HDMA, Affine e Paletas, `mode1.c:1455-1500`):**
     - Executa `virtuappu_mode1_pre_line_callback` (`port_hdma_step_line`) para `line = 0..159`, gerando `io_snapshots[160][0x400]` quando há HDMA ativo (ex.: efeitos de água, fade íris WIN0H, `BLDY`).
     - Pré-computa referências afins `aff_ref_x[160]` / `aff_ref_y[160]` (`virtuappu_mode1_affine_precompute`, `mode1.c:1257-1284`).
     - Converte paletas para LUTs ABGR (`mode1_bg_abgr_lut[256]`, `mode1_obj_abgr_lut[256]`, `mode1.c:417-423`).
  2. **Passo 2 — Scanlines em paralelo via OpenMP (`#pragma omp parallel for schedule(static)`, `mode1.c:1508-1569`):**
     - Aloca buffers locais por linha: `bg_layers[4][MODE1_GBA_WIDTH]`, `obj_layer[MODE1_GBA_WIDTH]`, `obj_priority[MODE1_GBA_WIDTH]` (+ TLS `virtuappu_mode1_obj_semitrans` e `virtuappu_mode1_obj_window`).
     - Desenha `BG0`, `BG1`, `BG2` (texto ou afim via `mode1_render_affine_bg2_line`), `BG3` com `virtuappu_mode1_render_text_bg_line` (`mode1.c:425-580`), incluindo tilemaps de sombra widescreen (`virtuappu_mode1_ws_shadow[]`), ancoragem direita do HUD no BG0 (`ws_hud_right_anchor`) e centralização de diálogos (`ws_msg_*`).
     - Desenha `OBJ` com `virtuappu_mode1_render_obj_line` (`mode1.c:582-823`, OAM `127..0`, 1D/2D, 4bpp/8bpp, affine, double-size, mosaico, semitransparência e `OBJWIN`).
     - Compõe a linha final em `virtuappu_frame_buffer` via `virtuappu_mode1_composite_line` (`mode1.c:825-1064`):
       - Janelas por pixel com precedência `WIN0 > WIN1 > OBJWIN > OUTSIDE`.
       - Ordenação estável dos 4 BGs por `BGxCNT & 3` (empate favorece menor índice BG), inserindo `OBJ` antes do primeiro BG com `bg_priority >= obj_priority[x]`.
       - Blending GBA em 5 bits (`BLDCNT`, `BLDALPHA`, `BLDY`, mais semitransparência forçada de OBJ).

### 1.2 Rasterizador PPU em GPU já existente (`port/port_gpu_raster.cpp` + `port/shaders/ppu_core.glsl`)

Um achado crucial da Fase 0: **o port já possui um rasterizador completo da PPU em GLSL/SPIR-V rodando no `SDL_GPUDevice`!**

- `port/port_gpu_raster.cpp:259-409` envia todo o estado PPU do quadro em **8 SSBOs** (num único transfer buffer coalescido):
  - `set=2, binding=0..7`: `BgPalette`, `IoPerLine`, `Vram`, `ObjPalette`, `Oam`, `AffineRef`, `WsShadow`, `ObjCull` (culling de OAM por scanline feito por `Port_GpuObjCull_Build`).
  - `set=3, binding=0`: `RasterParams` (UBO `std140`).
- `port/shaders/ppu_core.glsl:448-610` (`ppu_pixel(int x, int line)`) calcula **separadamente** `bg_col[0..3]`, `bg_op[0..3]`, `bg_pri[0..3]`, `obj_col`, `obj_pri`, `obj_found`, `obj_semi`, `obj_window` e `backdrop` antes da composição.
- Atualmente, `Port_PPU_TryGpuRaster()` (`port/port_ppu.cpp:1178-1354`) só o ativa para supersampling (`internal_scale > 1`) ou `TMC_PERFCAP` porque faz readback para CPU; **sem readback**, esse mesmo conjunto de SSBOs permite gerar camadas separadas diretamente em texturas GPU (MRT)!

### 1.3 Janela SDL3, Contexto GPU (`SDL_GPU`) e Fluxo de Apresentação

- **Criação de janela e vídeo (`port/port_main.c:93-155, 553-643`):**
  - `Port_InitVideo()` prioriza `wayland` quando `WAYLAND_DISPLAY` está definido (fallback `x11` → default → `dummy`).
  - Com `TMC_GPU_RENDERER` (habilitado por padrão), cria janela crua via `SDL_CreateWindow(...)` sem anexar `SDL_Renderer` previamente (evitando `VK_ERROR_SURFACE_LOST_KHR` no Wayland/Vulkan).
  - `Port_GPU_Init(window)` (`port/port_gpu_renderer.cpp:184-357`) chama `SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr)` → seleciona **Vulkan** no Linux/Wayland, e `Port_GPU_ClaimWindow()` (`port_gpu_renderer.cpp:359-564`) reivindica o swapchain, cria `sSourceTexture` (`R8G8B8A8_UNORM`), `sIntermediateTex`, `sTransferBuffer`, samplers e 7 pipelines de filtro + prepass (`blur5h`).
  - `Port_PPU_Init(window)` (`port/port_ppu.cpp:789-1052`) define `sBackend = RenderBackend::Gpu` (fallback automático para `SDL_Renderer` caso `SDL_GPU` falhe) e inicializa o Dear ImGui com backend `SDL_GPU` (`Port_ImGui_Init`, v1.92.7).
- **Fluxo por quadro (VBlank → Present):**
  1. `VBlankIntrWait()` (`port/port_bios.c:740-1102`) → `Port_PresentOnce()` → `Port_PPU_PresentFrame()` (`port/port_ppu.cpp:1357-1706`) + `port_hdma_vblank_reset()`.
  2. `Port_PPU_PresentFrame()` executa `virtuappu_render_frame()` (ou GPU raster se supersampling), aplica correção de gama GBA (`Port_PPU_ApplyDisplayPostProcess`), chama `Port_ImGui_Render()` e entrega o framebuffer a `Port_GPU_PresentFrame()` (`port/port_gpu_renderer.cpp:566-988`).
  3. Dentro de `Port_GPU_PresentFrame()`:
     - Upload do framebuffer CPU → `sSourceTexture` via `SDL_UploadToGPUTexture`.
     - `Port_ImGui_PrepareDrawDataGpu(cmd)`.
     - **Ponto de interceptação 1 (`port_gpu_renderer.cpp:693-707`):** `Port_Voxel_Present(cmd, swap_tex, swap_w, swap_h)` — se ativo, desenha cena customizada no swapchain e abre um pass `LOAD` por cima para o ImGui.
     - **Ponto de interceptação 2 (`port_gpu_renderer.cpp:716-736`):** `Port_GlslpRuntime_PresentFrame(...)` — cadeia multipass `.glslp` + pass `LOAD` para o ImGui.
     - **Caminho padrão (`port_gpu_renderer.cpp:741-944`):** prepass opcional (`CRT_RF` → `sIntermediateTex`), quad fullscreen com filtro ativo (`NONE`, `LCD_GRID`, `SCANLINE`, `HANDHELD`, `VIGNETTE`, `CRT_COMPOSITE`, `CRT_RF`), ImGui em viewport cheia e `SDL_SubmitGPUCommandBuffer(cmd)`.
- **Compilação/embedding de shaders:**
  - `port/shaders/build.sh` compila `*.vert` / `*.frag` com `glslangValidator -V` para `port/shaders/build/*.spv`.
  - `xmake.lua:806-828` usa `add_rules("utils.bin2c", {extensions = {".spv", ".glsl"}, nozeroend = true})` para embutir os binários SPIR-V como arrays `unsigned char[]` no executável.

---

## 2. Isolamento do HUD

### 2.1 Mapeamento de Camadas BG e Prioridades

Latch em VBlank feito por `DispCtrlSet()` e `UpdateDisplayControls()` (`src/interrupts.c:101-196`) a partir de `Screen gScreen` (`include/screen.h:59-94`). Baseline definido em `ResetScreenRegs()` (`src/common.c:786-798`) e `SetBGDefaults()` (`src/beanstalkSubtask.c:154-159`, tabela `gUnk_080B77C0` em `src/backgroundAnimations.c:2551`).

| Camada | Gameplay Normal | Interiores de Casa | Dark Rooms / Vapor / Raios de Sol | Menus / Subtasks | Tela Título (non-JP) |
|---|---|---|---|---|---|
| **BG0** | `0x1F0C` — **Prio 0**, CharBase 3 (`0x0600C000`), ScreenBase 31 (`0x0600F800`), Paleta 15. **100% exclusivo para HUD, diálogos e banners** | Idem (`0x1F0C`, Prio 0) | Idem (`0x1F0C`, Prio 0). Sempre acima de BG3 (empate favorece BG0) e **fora** de `BLDCNT` TGT2 | Prio 0 (`gBG0Buffer`) | **Reaproveitado** (`ScreenBase 29, Prio 2`, `src/title.c:236`) |
| **BG1** (`gMapTop`) | `0x1D45` — **Prio 1** (CharBase 1, ScreenBase 29, telhados/camada superior) | `0x1D46` — **Prio 2** (ou OFF em casas Minish) | Prio 1 | Menu BG1 | Title BG1 |
| **BG2** (`gMapBottom`) | `0x1C42` — **Prio 2** (CharBase 0, ScreenBase 28, chão/paredes; 8bpp em casas Minish) | Prio 2 | Prio 2 | Menu BG2 | Title BG2 (afim) |
| **BG3** (auxiliar) | OFF ou `0x1E03`/`0x1E07` — **Prio 3** (céu/nuvens/fundo) | OFF | **`0x1E0C`/`0x1E04` — Prio 0** (véu escuro/vapor/sunbeam com alpha `BLDCNT=0x3E48`) ou Prio 1 (`cloudOverlayManager`) | `0x1E0B` (Prio 3) | Title BG3 (Prio 3) |
| **HUD OBJs** | **OBJ Prio 0**, slots OAM `0..N-1`, tag `PORT_VOXEL_OAM_HUD` | Idem | Idem | Menu OBJs | Title OBJs |
| **World OBJs** | `UpdateSpriteForCollisionLayer()` (`port/port_linked_stubs.c:1484-1497`): `layer 2/3` → **OBJ Prio 1**; `layer 1` → **OBJ Prio 2**; tag `PORT_VOXEL_OAM_ENTITY` / `PORT_VOXEL_OAM_DECAL` | Idem | Idem (+ `OBJWIN` p/ `LIT_AREA`) | N/A | N/A |

### 2.2 Onde cada elemento de UI é desenhado

1. **BG0 (`gBG0Buffer`, `src/ui.c`, `src/message.c`, `src/text.c`):**
   - **Corações:** `DrawHearts()` (`src/ui.c:381-472`) → `gBG0Buffer[0x20..]` e `[0x40..]`.
   - **Barra de carga da espada:** `DrawChargeBar()` (`src/ui.c:494-559`) → `gBG0Buffer[0x40..]` / `[0x60..]`, tiles em `VRAM + 0xC2C0`.
   - **Rupias:** `DrawRupees()` (`src/ui.c:241-306`) → bloco 5×2 em `gBG0Buffer[0x258..0x27C]`.
   - **Chaves de dungeon:** `DrawKeys()` (`src/ui.c:561-604`) → bloco 4×2 em `gBG0Buffer[0x219..0x23C]`.
   - **Caixas de diálogo (`gMessage`, `gCurrentWindow`):** `CreateWindow()` / `DispMessageFrame()` / `DispString()` (`src/message.c:959-1079`) → tiles `0x7B..0xE9` na paleta `0xF`, glifos enviados para `VRAM 0x0600D040`. Ativo quando `(gMessage.state & MESSAGE_ACTIVE) != 0` (`MESSAGE_ACTIVE = 0x7F`).
   - **Banners de área / minigames:** `EnterRoomTextboxManager` (`src/manager/enterRoomTextboxManager.c:75-107`), `phonograph.c:365-397` e `figurineDevice.c:785-805` — todos via `ShowTextBox()` em `gBG0Buffer`.
2. **OBJs do HUD (`DrawUIElements()`, `src/ui.c:96-119, 942-971`):**
   - Estado em `HUD gHUD` (`include/ui.h:69-105`, `UIElement elements[24]`).
   - Todos os 11 tipos (`UI_ELEMENT_BUTTON_A/B/R`, `ITEM_A/B` + contadores de bomba/flecha, `TEXT_R/A/B`, `HEART` pulsante, `EZLONAGSTART/ACTIVE`) são emitidos por `DrawDirect()` (`port/port_draw.c:531-562`) com **OBJ Priority 0**.
   - Em `GameMain_Update()` (`src/game.c:318-335`), `DrawUIElements()` executa **antes** de `DrawEntities()`, ocupando os primeiros slots da OAM.
   - **Tagging já implementado no port (`port/port_voxel.h:37-52`, `port/port_draw.c:55-61, 516-519`, `src/interrupts.c:110`):**
     - `gPortVoxelOamTags[128]` (sincronizado com `gOamMem` no VBlank por `Port_Voxel_LatchOamTags()`) já classifica **cada slot OAM** em:
       - `PORT_VOXEL_OAM_HUD = 0` (todos os sprites fora de `ProcessEntityForDraw` / `ProcessDeferredList`, i.e., todo o HUD!)
       - `PORT_VOXEL_OAM_ENTITY = 1` (entidades de mundo + `layer`, `groundY`, `trueX`, `trueY`)
       - `PORT_VOXEL_OAM_DECAL = 2` (sombras deferidas no chão)

### 2.3 Casos Especiais e Regra de Separação Hermética

- **BG0 nunca é reutilizado para cenário durante gameplay** (`TASK_GAME` + `GAMETASK_MAIN` + `substate != GAMEMAIN_SUBTASK`). Os únicos usos não-HUD de BG0 no código inteiro são `TASK_TITLE` (non-JP) e `TASK_DEBUG`.
- **Casos especiais de BG1/BG2/BG3 no gameplay:**
  - `minishRaftersBackgroundManager.c:115-123`: `gMapTop.bgSettings = NULL`, BG1 vai para Prio 3 (abaixo de BG2).
  - `horizontal/verticalMinishPathBackgroundManager.c`: `gMapTop.bgSettings = NULL`, BG1/BG3 usados para folhas gigantes.
  - `rollingBarrelManager.c:282-286` (`GAMEMAIN_BARRELUPDATE`): muda para `DISPCNT_MODE_1` com BG2 afim.
  - `lightManager.c:130-162` (salas escuras): BG3 em Prio 0 como véu preto translúcido (`BLDCNT = 0x3E48`) + `WIN0` circular em torno do Link + `OBJWIN` para `LIT_AREA`. No modo HD-2D, podemos ler `gArea.lightLevel`/`gArea.lightType` diretamente e substituir (ou suavizar) esse véu 2D por iluminação dinâmica real!
- **Fades (`FadeControl gFadeControl`, `include/fade.h:19-35`, `src/fade.c:60-345`):**
  - Fades de paleta escrevem direto em `gBgPltt`/`gObjPltt` (então a GPU recebe automaticamente); fades de mosaico aplicam `BGCNT_MOSAIC` em BG1..3 (não BG0); fades íris usam `WIN0` + HDMA.
- **Regra 100% segura para a Fase 1+:**
  - **Gate de ativação HD-2D (passthrough 2D fora de gameplay):**
    ```c
    bool isGameplay = (gMain.task == TASK_GAME
                    && gMain.state == GAMETASK_MAIN
                    && gMain.substate != GAMEMAIN_SUBTASK
                    && gMapBottom.bgSettings != NULL
                    && gRoomControls.width > 0
                    && gRoomControls.width <= 1024
                    && gRoomControls.height <= 1024);
    ```
    Fora desse estado (Title, File Select, Pause/Map/Kinstone/Figurine Subtasks, Game Over, Staffroll, Debug), o HD-2D faz passthrough 2D puro.
  - **Separação Mundo × HUD durante gameplay:**
    - **Camadas de Mundo (recebem luz, sombras, normal map, água, bloom, VFX):** `BG1`, `BG2`, `BG3` (respeitando `lightType`) e slots OAM com `gPortVoxelOamTags[i].kind != PORT_VOXEL_OAM_HUD` (ignorando sprites `OBJWIN` com `((a0 >> 10) & 3) == 2`).
    - **Camada de HUD (composta por cima no final, nítida e sem iluminação/bloom/sombra):** `BG0` (quando habilitado em `DISPCNT`) + slots OAM com `gPortVoxelOamTags[i].kind == PORT_VOXEL_OAM_HUD`.

---

## 3. Dados de Mundo em C

### 3.1 Câmera, Scroll e Estado da Sala (`include/room.h:29-186`)

- **`RoomControls gRoomControls`:**
  - `u8 area`, `u8 room` — IDs da área e sala atual.
  - `u16 origin_x`, `u16 origin_y` — origem em pixels da sala no espaço de mundo.
  - `s16 scroll_x`, `s16 scroll_y` — canto superior esquerdo da câmera em coordenadas de mundo (coordenada local na sala: `scroll_x - origin_x`, `scroll_y - origin_y`).
  - `u16 width`, `u16 height` — dimensões da sala em pixels (máx. `1024×1024` = `64×64` metatiles de 16×16).
  - `u8 scrollAction`, `u8 scroll_flags` (`0x4` = em rolagem), `s8 aff_x`, `s8 aff_y` (offset de screen-shake aplicado aos BGs e à OAM em `src/scroll.c:995-1024`).
  - `union SplitWord bg3OffsetX`, `bg3OffsetY` (paralaxe de BG3), `Entity* camera_target`.
- **`RoomVars gRoomVars`:** `s16 lightLevel` (`0..256`), `u32 animFlags`, `u8 flags[52]`.
- **`RoomTransition gRoomTransition`:** `s32 frameCount`, `bool8 transitioningOut`, `u8 type`.

### 3.2 Jogador (`include/player.h`, `include/entity.h`)

- **`PlayerEntity gPlayerEntity`** (`include/player.h:7-22, 741`):
  - `gPlayerEntity.base` (`Entity`, `include/entity.h:186-267`):
    - Posição Q16.16: `x.HALF.HI`, `y.HALF.HI` (mundo) e `z.HALF.HI` (altitude em pixels; **negativo = acima do chão**). Posição em tela = `(x.HALF.HI - gRoomControls.scroll_x, y.HALF.HI - gRoomControls.scroll_y)`.
    - `collisionLayer` (`COL_LAYER_BOTTOM=1`, `COL_LAYER_TOP=2`, `COL_LAYER_BOTH=3`), `animationState` (`0`=N, `2`=E, `4`=S, `6`=W), `action`, `spriteSettings.draw`, `carriedEntity`.
- **`PlayerState gPlayerState`** (`include/player.h:598-671, 740`):
  - `flags` (`PlayerFlags`, `include/player.h:136-168`):
    - **`PL_USE_LANTERN = 0x800000`** — lanterna acesa (também lido em `src/manager/lightManager.c:74`).
    - **`PL_BURNING = 0x400`** — Link em chamas.
    - `PL_MINISH = 0x80`, `PL_FALLING = 0x200`, `PL_FROZEN = 0x800`, `PL_CLONING = 0x400000`, `PL_USE_PORTAL = 0x20`.
  - `floor_type` (`SurfaceType`), `swim_state`, `chargeState` (`action`, `chargeTimer`), `heldObject`.
  - Quando a lanterna está ativa (`PL_ITEM_LANTERN = 6`, `src/playerItem/playerItemLantern.c:46-54`), a ponta da chama fica deslocada por `offsets[animationState & 0xE] = {{6,-6}, {7,-3}, {-5,2}, {-7,-3}}`.

### 3.3 Lista de Entidades Ativas e Emissores de Luz (`include/entity.h`, `include/object.h`, `include/enemy.h`, `include/projectile.h`)

- **Iteração segura (`include/entity.h:331-355`, `src/entity.c:28`):**
  - `LinkedList gEntityLists[9]` (9 listas duplamente ligadas com sentinela; pools: `gPlayerEntity`, `gAuxPlayerEntities[7]`, `gEntities[72]`, managers `[32]`).
  - Como `RegisterRoomEntity` pode inserir entidades em qualquer uma das 9 listas, iterar **`for (int l = 0; l < 9; ++l)`** ignorando `(e->flags & ENT_DELETED)`:
    ```c
    for (Entity* e = gEntityLists[l].first; e && e != (Entity*)&gEntityLists[l]; e = e->next)
    ```
- **Inventário de IDs relevantes para iluminação 2D / bloom / VFX:**
  - **`PLAYER_ITEM` (`kind == 8`, `include/player.h:170-198`):**
    - `PL_ITEM_LANTERN = 6`, `PL_ITEM_BOMB = 2` (`subtimer > 0` pavio piscando; `action == 3` explosão), `PL_ITEM_SWORDBEAM = 15`, `PL_ITEM_SPIRAL_BEAM = 20`, `PL_ITEM_SWORDBEAM2 = 22`, `PL_ITEM_PACCI_CANE_PROJECTILE = 18`, `PL_ITEM_FIREROD_PROJECTILE = 21`, `PL_ITEM_BOW = 4` (com `ITEM_LIGHT_ARROW = 10`).
  - **`OBJECT` (`kind == 6`, `include/object.h:7-202`):**
    - **Fogo/Tochas/Lâmpadas:** `FLAME = 0x2A` (checar `e->spriteSettings.draw != 0`), `LINK_FIRE = 0x42`, `LAMP_PARTICLE = 0x45`, `FIREPLACE = 0x8E`, `BAKER_OVEN = 0x93`, `LAMP = 0x94`, `FIREBALL_CHAIN = 0xA5`, `LIT_AREA = 0xBC` (ativo quando `action == 1`), `LIGHT_RAY = 0x8F`, `LIGHT_DOOR = 0x12`.
    - **Cristais/Switches/Portais:** `LIGHTABLE_SWITCH = 0x9E` (aceso quando `frameIndex == 1`), `MINISH_LIGHT = 0xA4`, `MINISH_PORTAL_STONE = 0x74`, `JAR_PORTAL = 0x38`, `WARP_POINT = 0x34` (`type 0/1/2` = azul/vermelho/verde), `WINDCREST = 0xBB`, `WIND_TRIBE_TELEPORTER = 0xB8`, `VAATI1_PORTAL = 0xAB`, `FOUR_ELEMENTS = 0xAC`, `WATER_ELEMENT = 0x91`, `FROZEN_WATER_ELEMENT = 0x90`, `KINSTONE_SPARK = 0xB3`, `THUNDERBOLT = 0x64`, `SWORD_PARTICLE = 0x43`.
    - **Pickups/Fadas/Explosões:** `FAIRY = 0x40`, `GREAT_FAIRY = 0x1B`, `HEART_CONTAINER = 0x47`, `GROUND_ITEM = 0x00` (`e->type` em `include/item_ids.h`: `ITEM_RUPEE1..200 = 0x54..0x59`, `ITEM_HEART = 0x5F`, `ITEM_FAIRY = 0x60`, `ITEM_HEART_CONTAINER/PIECE = 0x62..0x63`, `ITEM_EARTH..WIND_ELEMENT = 0x40..0x43`), `SPECIAL_FX = 0x0F` (`e->type` em `include/effects.h`: `FX_EXPLOSION=1`, `FX_FIRE=22`, `FX_LIGHTNING=26/27`, `FX_BIG_EXPLOSION=53/67`, `FX_GIANT_EXPLOSION=70..72/81`, `FX_SPARKLE*=7/18/20/38/48`, `FX_WHITE/RED/BLUE_AURA=75/86/87`), `DEATH_FX = 0x01`.
  - **`ENEMY` (`kind == 3`, `include/enemy.h:90-196`):** `SPARK = 0x1C`, `BOBOMB = 0x22`, `GLEEROK = 0x24`, `WIZZROBE_FIRE = 0x28`, `WIZZROBE_ICE = 0x29`, `WISP = 0x34`, `TORCH_TRAP = 0x49`, `GHINI = 0x4E`, `FIREBALL_GUY = 0x58`, `MINI_FIREBALL_GUY = 0x59`, `VAATI_PROJECTILE = 0x4B`, `VAATI_BALL = 0x54`.
  - **`PROJECTILE` (`kind == 4`, `include/projectile.h:48-85`):** `FIRE_PROJECTILE = 0x08`, `ICE_PROJECTILE = 0x09`, `GLEEROK_PROJECTILE = 0x0A`, `MAZAAL_ENERGY_BEAM = 0x0E`, `LAKITU_LIGHTNING = 0x12`, `TORCH_TRAP_PROJECTILE = 0x16`, `GURUGURU_BAR_PROJECTILE = 0x17`, `V1_DARK_MAGIC/FIRE/EYE_LASER = 0x18/0x1A/0x1C`, `WINDER = 0x1D`, `V3_ELECTRIC_PROJECTILE = 0x21`.
  - **Emissores baseados em Tile (sem entidade própria):**
    - `TILE_TYPE_118 = 0x76` (`TORCH`, escrito por `FlameManager` em `LAYER_TOP`) e `TILE_TYPE_119 = 0x77` (`TORCH_LIT`, `include/tiles.h:121-122`).
    - `SPECIAL_TILE_97 = 0x4061` (lareira acesa), `ACT_TILE_61 = 0x3D` (portal Minish, também em `gArea.portal_x/y/mode`), `ACT_TILE_90 = 0x5A` (lava — Cave of Flames).

### 3.4 Área/Sala Atual e Metadados de Bioma (`include/area.h`, `src/data/areaMetadata.c`)

- **Identificadores:** `gRoomControls.area` (`enum AreaID`, `include/area.h:104-263`) e `gRoomControls.room` (`0..63`).
- **`Area gArea`** (`include/area.h:42-77`):
  - `areaMetadata` (`AreaFlags`), `locationIndex`, `dungeon_idx`.
  - `u16 lightLevel` (`0..256`, nível de escuridão interpolado), `u8 lightType` (`0` normal, `1` escuro com círculo da lanterna, `2` escuro sem círculo).
  - `portal_x`, `portal_y`, `portal_type`, `portal_mode`, `portal_in_use`.
- **`const AreaHeader gAreaMetadata[]`** (`src/data/areaMetadata.c:14-189`, flags em `include/area.h:93-102`):
  - `AR_IS_OVERWORLD = 0x01` (ex.: Minish Woods `0x00`, Hyrule Town `0x02`, Hyrule Field `0x03`, Castor Wilds `0x04`, Wind Ruins `0x05`, Mt. Crenel `0x06`, Cloud Tops `0x08`, Royal Valley `0x09`, Veil Falls `0x0A`, Lake Hylia `0x0B`).
  - `AR_IS_DUNGEON = 0x04` (Deepwood Shrine `0x48..49`, Cave of Flames `0x50..51`, Fortress of Winds `0x58..5A`, Temple of Droplets `0x60`, Royal Crypt `0x68`, Palace of Winds `0x70..71`, Dark Hyrule Castle `0x88..8D`).
  - `AR_IS_MOLE_CAVE = 0x20` (cavernas de escavação), `AR_HAS_ENEMIES = 0x10` (interiores/casas), `AR_HAS_NO_ENEMIES = 0x40`.
  - Helpers em `include/game.h:26-69`: `AreaIsOverworld()`, `AreaIsDungeon()`, `AreaHasKeys()`.

### 3.5 Matrizes de Colisão e Tiles da Sala (`include/map.h`, `include/tiles.h`)

- **`MapLayer gMapBottom, gMapTop`** (`include/map.h:35-83`): grade de até `64×64` metatiles de `16×16` px (`tilePos = (ty << 6) | tx`):
  - `u16 mapData[4096]` — índice no tileset (`< 0x4000`) ou `SpecialTile` (`>= 0x4000`).
  - `u8 collisionData[4096]` — byte de colisão por metatile (`CollisionData`, `include/tiles.h:1691-1783`):
    - `0x00`: livre/andável
    - `0x0F`: **bloco/parede totalmente sólido** (ideal para o mapa de oclusores de sombra 2D!)
    - `0x01..0x0E`: sub-quadrantes sólidos 8×8 (bitmask de 4 quadrantes → permite sombras em resolução 8×8 px!)
    - `0x21`: abismo (`pit`), `0x24`/`0x30`: borda de água, `0x25`: lava, `0xFF`: bloqueado/fora do mapa.
  - `u8 actTiles[4096]` — comportamento/superfície por metatile (`ActTile`, `include/tiles.h:1563-1689`):
    - **`ACT_TILE_15 = 0x0F`**: água rasa (`SURFACE_SHALLOW_WATER`)
    - **`ACT_TILE_16 = 0x10`**: água funda (`SURFACE_WATER`)
    - **`ACT_TILE_17 = 0x11`**: água funda / vitórias-régias (`SURFACE_14`)
    - **`ACT_TILE_14 = 0x0E`**: rampa/beira de água
    - **`ACT_TILE_18 = 0x12`**: gelo reflexivo (`SURFACE_ICE`)
    - **`ACT_TILE_19 = 0x13`**: pântano (`SURFACE_SWAMP`, Castor Wilds)
    - **`ACT_TILE_90 = 0x5A`**: lava (`SURFACE_1C`, Cave of Flames)
    - `ACT_TILE_13 = 0x0D` / `ACT_TILE_25 = 0x19` / `ACT_TILE_240 = 0xF0`: buracos/abismos
    - `ACT_TILE_47 = 0x2F`: grama alta
  - `u16 tileTypes[2048]` — mapeia `tileIndex → TileType` (útil para detectar tochas `0x76/0x77` e exceções de altura).
- **Sub-tilemaps expandidos (8×8 px):** `gMapDataBottomSpecial[0x4000]` e `gMapDataTopSpecial[0x4000]` (`128×128`).
- **Funções de consulta em C (`include/asm.h:69-98`, `port/port_linked_stubs.c:1673-1799`):** `GetActTileAtTilePos()`, `GetActTileAtWorldCoords()`, `GetCollisionDataAtTilePos()`, `GetCollisionDataAtWorldCoords()`, `GetLayerByIndex()`.
- **Blueprint já testado em C++:** `port/port_voxel.cpp:58-78, 342-401, 1267-1555` já inclui os headers C da decomp (com `#define this this_ptr` dentro de `extern "C"`) e lê diretamente `gMain`, `gRoomControls`, `gArea`, `gMapBottom`, `gMapTop`, `gPlayerEntity`, `gEntityLists[0..8]` e `gPortVoxelOamTags[128]`.

---

## 4. Proposta Enxuta para a Fase 1 (Pipeline HD-2D + Toggle ao Vivo)

### 4.1 Backend Escolhido: **SDL3 GPU (Vulkan + SPIR-V) nativo**

Em vez de criar um contexto OpenGL separado (o que brigaria com a superfície Wayland já gerenciada pelo `SDL_GPUDevice` e quebraria o overlay ImGui), a opção **menos invasiva, mais limpa e mais rápida na RTX 4080 SUPER** é plugar o pipeline HD-2D diretamente no **`SDL_GPUDevice` já ativo em `port/port_gpu_renderer.cpp`**, compilando shaders GLSL 450 → SPIR-V via `port/shaders/build.sh` (`glslangValidator`, já instalado no CachyOS) e embutindo-os via `xmake.lua` (`utils.bin2c`).

### 4.2 Ponto Exato de Plug-in (Mínima Invasão — zero mudanças em `src/`)

1. **Interceptação no Present (`port/port_gpu_renderer.cpp:693`):**
   - Imediatamente antes do bloco `Port_Voxel_Present(cmd, swap_tex, swap_w, swap_h)`, adicionar um único `if`:
     ```cpp
     if (Port_HD2D_Present(cmd, swap_tex, (int)swap_w, (int)swap_h)) {
         // mesmo padrão de LOAD pass para ImGui + SDL_SubmitGPUCommandBuffer(cmd)
         ...
         return true;
     }
     ```
   - Quando o modo HD-2D está desligado (ou fora de gameplay — menus, título, subtasks), `Port_HD2D_Present()` retorna `false` imediatamente e o jogo executa o caminho 100% original sem overhead.
2. **Separação de Camadas da PPU (em GPU, sem readback para CPU):**
   - **Abordagem recomendada (MRT GPU nativo sobre `ppu_core.glsl`):**
     - Reaproveitar o upload dos 8 SSBOs de `port/port_gpu_raster.cpp` (VRAM, OAM, Palettes, IO/HDMA por linha, AffineRef, WsShadow, ObjCull) + 1 SSBO minúsculo de 128 entradas com `gPortVoxelOamTags[128]` (ou 1 `uvec4` bitmask de 128 bits marcando quais slots OAM são `PORT_VOXEL_OAM_HUD` / `DECAL` / `ENTITY` + layer!).
     - Um único pass MRT (`hd2d_ppu_split.frag`, baseado em `ppu_core.glsl`) rasteriza na resolução lógica (`384×160` ou `240×160`) diretamente em **3 render targets GPU** (sem readback):
       - **RT0 (`WorldColor`, `R8G8B8A8_UNORM`):** composição pixel-exata de `BG1 + BG2 + BG3(mundo) + OBJs(entidades/decais)` mantendo prioridades e transparências GBA.
       - **RT1 (`WorldMeta`, `R8G8B8A8_UNORM`):** metadados por pixel para as fases seguintes (`R` = ID de camada/altura `BG2/BG1/OBJ/BG3`, `G` = máscara de água/gelo/lava via textura `64×64` enviada de `gMapBottom.actTiles`, `B` = máscara emissiva/shadow-receiver, `A` = opacidade do véu escuro/overlay).
       - **RT2 (`HudColor`, `R8G8B8A8_UNORM`):** somente `BG0` + slots OAM marcados `PORT_VOXEL_OAM_HUD` (fundo transparente `alpha = 0`).
   - **Pass de Composição HD-2D (`hd2d_composite.frag`, resolução nativa da janela/swapchain):**
     - Na **Fase 1**, amostra `WorldColor` com `NEAREST` (pixel art nítida, preservando integer/aspect fit), aplica um primeiro hook visual validável (ex.: grade de debug de camadas ou gradiente/vinheta sutil por bioma via UBO de sala) e compõe **`HudColor` por cima sem qualquer efeito**, garantindo pixel-art perfeita no HUD desde o dia 1.
     - Nas **Fases 2+**, insere entre o MRT e o composite: pass de oclusores (`gMapBottom.collisionData` 128×128 8×8) + luzes dinâmicas 2D + raymarch de sombras + normal maps derivados + shader de água (`actTiles 0x0F..0x11`) + bloom seletivo (apenas sobre `WorldColor`) + partículas VFX em alta resolução — tudo antes do blend final do `HudColor`.
3. **Novos arquivos isolados para a Fase 1:**
   - `port/port_hd2d.h` / `port/port_hd2d.cpp` (módulo autônomo; `Port_HD2D_Init`, `Port_HD2D_Present`, `Port_HD2D_Toggle`, `Port_HD2D_Shutdown`).
   - `port/shaders/hd2d_ppu_split.frag`, `port/shaders/hd2d_composite.frag` (+ `.spv` compilados via `build.sh` e registrados em `xmake.lua`).
   - Persistência em `port/port_runtime_config.{h,cpp}` (`"hd2d_enabled"`, default `false` ou `true` configurável) + checkbox em `F8 → Display` (`port/port_imgui_menu.cpp`).

### 4.3 Aviso Crítico sobre a Tecla de Toggle (`F2` já ocupada!)

No código atual (`port/port_bios.c:394-409`, `Port_PumpEvents`), **todas as teclas `F1..F12` já estão mapeadas**:
- `F1..F4` = Load State Slots 1–4 (`Shift+F1..F4` = Save State Slots 1–4). **Atenção:** a implementação atual só testa `shift`, ignorando `Ctrl`/`Alt`!
- `F5/F6` = QuickSave/QuickLoad (+ Stop TTS), `F7` = TTS, `F8` = Menu ImGui, `F9` = BugReport, `F10` = A11y Scan, `F11` = Fullscreen, `F12` = Ciclo de Upscale.

**Recomendação para o toggle ao vivo Original ↔ HD-2D sem reiniciar:**
- **Sem conflito (recomendado):** **`Ctrl+F2`** (ou **`Alt+F2`** / tecla **`Home`**) interceptada **antes** da linha 394 em `port/port_bios.c` (ou restringindo `F1..F4` a `!ctrl && !alt`) + toggle clicável no menu **`F8 → Display`**.
- **Alternativa caso prefira `F2` puro (sem modificador):** interceptar `SDLK_F2` direto para `Port_HD2D_Toggle()` em `port_bios.c` (desabilitando apenas o Save State Slot 2, mantendo Slots 1, 3, 4 e QuickSave `F5/F6`).

### 4.4 Checklist Enxuto da Fase 1
- [ ] Adicionar `port_hd2d.{h,cpp}` e flag `hd2d_enabled` em `port_runtime_config.{h,cpp}`.
- [ ] Plugar hook `Port_HD2D_Present()` em `port/port_gpu_renderer.cpp:693` (espelhando `Port_Voxel_Present`).
- [ ] Implementar `hd2d_ppu_split.frag` (MRT: `WorldColor`, `WorldMeta`, `HudColor`) reaproveitando os 8 SSBOs de `port_gpu_raster.cpp` + bitmask de `gPortVoxelOamTags[128]`.
- [ ] Implementar `hd2d_composite.frag` na resolução da janela compondo `WorldColor` (nítido) + `HudColor` isolado por cima.
- [x] Conectar hotkey de toggle ao vivo (`Original ↔ HD-2D`) + modo de visualização de debug (`WorldOnly / HudOnly / Split`) para validar 100% o isolamento do HUD em Overworld, Dungeons, Salas Escuras, Caixas de Diálogo e Menus.

---

## Fase 1 — Implementado (Motor HD-2D Core)

Pipeline gráfico **5-pass** em **SDL3 `SDL_GPU` (Vulkan 1.1 / SPIR-V)** concluído, compilado com **0 erros e 0 warnings** em `port/hd2d/`, 100% livre de APIs específicas de desktop/Linux/NVIDIA e pronto para o futuro port Android (`arm64-v8a`).

### Arquivos Criados (`port/hd2d/`)
- **Core C++:**
  - `port/hd2d/port_hd2d.h` / `port/hd2d/port_hd2d.cpp` — Orquestrador 5-pass `Port_HD2D_Present(cmd, swap_tex, swap_w, swap_h, original_tex, orig_w, orig_h)` com fast-path de custo zero quando desligado, upload coalescido dos 8 SSBOs da PPU + `OccluderTex` num único `SDL_GPUCopyPass`, detecção automática de `RGBA16F` com fallback seguro para `RGBA8`, e telemetria em tempo real.
  - `port/hd2d/hd2d_world.h` / `port/hd2d/hd2d_world.cpp` — Coletor *read-only* de structs C (`gMain`, `gRoomControls`, `gArea`, `gAreaMetadata`, `gPlayerEntity`, `gPlayerState`, `gEntityLists[0..8]`, `gMapBottom`, `gMapTop`, `gFadeControl`, `gPortVoxelOamTags[128]`), suavização temporal de bioma (~0.25s), buffer de até **64 luzes dinâmicas** (com *clustering* 4×4 de lava para não estourar o orçamento na Cave of Flames) e grade de oclusão 8×8 (`52×24`, `R8_UNORM`) respeitando o mapeamento real de quadrantes de `src/movement.c:316-322` (`bit 3=TL, bit 2=TR, bit 1=BL, bit 0=BR`).
  - `port/hd2d/hd2d_config.h` / `port/hd2d/hd2d_config.cpp` — Presets (`Low (Mobile)`, `Medium`, `High (PC)`), 8 Debug Views, override por `TMC_HD2D=0/1` e persistência JSON em `hd2d_config.json` (com suporte portátil a `SDL_GetPrefPath("picori", "tmc")`).
  - `port/hd2d/hd2d_ui.cpp` — Painel ImGui `HD-2D Remaster` no menu `F8` (aba `HD-2D` no desktop + seção `HD-2D Remaster` no layout empilhado mobile).
- **Shaders GLSL 450 → SPIR-V (validados com `spirv-val --target-env vulkan1.1`):**
  - `port/hd2d/shaders/hd2d_quad.vert` — Quad fullscreen compatível com o sistema de coordenadas `SDL_GPU`.
  - `port/hd2d/shaders/hd2d_ppu_mrt.frag` — **Pass 1 (MRT sem readback, `384×160`):** reutiliza `port/shaders/ppu_core.glsl` e emite simultaneamente `WorldColor`, `WorldMeta` (`R`=profundidade, `G`=emissivo, `B`=entidade BG/OBJ, `A`=cobertura) e `HudColor` (`BG0` + OAM `PORT_VOXEL_OAM_HUD`), com correção de cor GBA (`gamma = 4.0` + sRGB OETF) sincronizada com `Port_PPU_ColorCorrectionEnabled()` e supressão automática do véu escuro 2D de `LightManager` em salas escuras.
  - `port/hd2d/shaders/hd2d_normal.frag` — **Pass 2 (`384×160`):** Normal map 2.5D procedural (filtro Scharr em luminância perceptual + `WorldMeta.R` com forças independentes `BG` vs `Sprites`).
  - `port/hd2d/shaders/hd2d_light.frag` — **Pass 3 (`384×160` Low/Med, `768×320` High, `RGBA16F`):** iluminação dinâmica 2D + raymarching de sombras sobre `OccluderTex` (`16 / 28 / 44` steps + penumbra 3-ray em Med/High) com **Wall-Face Bias** (~6–11.5 px) para iluminar faces frontais de paredes/pilares + wrap diffuse `NdotL` + ambientação por bioma.
  - `port/hd2d/shaders/hd2d_bloom_prefilter.frag`, `hd2d_bloom_down.frag`, `hd2d_bloom_up.frag` — **Pass 4 (`RGBA16F`):** Dual-Kawase Bloom seletivo em 3–4 níveis (apenas emissivos `WorldMeta.G` e picos luminosos quentes).
  - `port/hd2d/shaders/hd2d_composite.frag` — **Pass 5 (`swap_w × swap_h`):** sharp-bilinear anti-shimmering, rolloff suave de highlights, color grading por bioma, vinheta leve em dungeons, composição 100% pura de `HudColor` por cima, atenuação automática durante fades/menus, Split-Screen 50/50 e 8 Debug Views.
  - `port/hd2d/shaders/build/*.spv` — Blobs SPIR-V pré-compilados e embutidos via `utils.bin2c`.

### Arquivos Existentes Modificados (Hooks Mínimos)
- `port/port_gpu_renderer.cpp` — Hook `Port_HD2D_Present(...)` antes de `Port_Voxel_Present` (+ `LOAD` pass do ImGui) e `Port_HD2D_Shutdown()` no encerramento.
- `port/port_bios.c` — Atalhos ao vivo **`Home`**, **`Ctrl+F2`** e gamepad **`L3 + R3`** interceptados antes de `F1..F6` (preservando `F1..F12` e todos os Save/Load States intactos).
- `port/port_imgui_menu.cpp` — Aba `HD-2D` no ribbon `F8`, seção mobile `HD-2D Remaster`, e supressão de `Port_HDText_Draw`/`Port_MenuBackground_Render` quando `Port_HD2D_IsActive()`.
- `xmake.lua` / `build.py` — Compilação automática de `port/hd2d/shaders/*.{vert,frag}` para Vulkan 1.1 SPIR-V antes do `xmake f` e inclusão dos 4 `.cpp` + 8 `.spv` no target `tmc_pc`.

### Como Usar (Atalhos e Debug Views no `F8`)
- **Toggle instantâneo Original ↔ HD-2D:** `Home`, `Ctrl+F2` ou **`L3 + R3`** no gamepad (ou checkbox `Enable HD-2D` em `F8 → HD-2D`).
- **Comparação lado a lado:** marque `Split-Screen Compare (50/50)` e arraste `Split Divider` (`0.05..0.95`) — esquerda = Original, direita = HD-2D.
- **Presets:** `Low (Mobile)` (16 steps, 1× lightmap, 3 mips), `Medium` (28 steps, 1×, 3 mips), `High (PC)` (44 steps, 2× `768×320`, 4 mips).
- **Debug Views (`F8 → HD-2D → Debug View`):**
  1. `Final` — Saída HD-2D completa + HUD isolado.
  2. `Original` — Frame original direto de `sSourceTexture`.
  3. `HUD Mask` — Mundo escurecido + máscara de cobertura do HUD (`BG0` + OAM HUD) para auditar isolamento.
  4. `World Only` — Saída pura do RT0 `WorldColor` sem HUD e sem iluminação.
  5. `Normal Map` — Normais procedurais 2.5D geradas no Pass 2.
  6. `Occluder Map` — Sobreposição vermelha da grade 8×8 de colisões (`gMapBottom`/`gMapTop`) sobre o cenário.
  7. `Light Map` — Mapa HDR de luzes dinâmicas + sombras raymarched (tonemapped).
  8. `Bloom Only` — Contribuição isolada do Dual-Kawase Bloom seletivo.

### Notas Técnicas e Limitações Conhecidas (Ajustes para Fases Seguintes)
- **Mapeamento de OAM emissivo:** `MarkEmissiveOamNear()` marca slots `PORT_VOXEL_OAM_ENTITY` num raio em pixels ao redor de entidades emissoras; sprites multi-peça muito grandes (ex.: chefes ígneos) podem beneficiar de tagging direto por ponteiro `Entity*` em `port_draw.c` na Fase 2.
- **Barril rotativo de Deepwood (`GAMEMAIN_BARRELUPDATE`):** atualmente entra em passthrough limpo (`is_gameplay = false`) para não conflitar com o modo afim especial do barril.
- **Salas com `gMapTop` sobrepondo paredes (`collisionData`):** colisões de `gMapBottom` e `gMapTop` são mescladas por `max` no `OccluderTex`; pontes/plataformas suspensas com colisão apenas na camada superior podem exigir separação de oclusor por `collisionLayer` caso lancem sombra indesejada em andares inferiores.
- **Validação em execução real (Wayland + Vulkan RTX 4080 SUPER):** confirmado em execução ao vivo (`dist/USA/tmc_pc`) rodando a ~150 FPS / 60 TPS com `Enable HD-2D` ativo, HUD 100% nítido/isolado e zero erros de shader/validação.

---

## Modo Padrão Definitivo — `Diorama Mirage (Pokémon Style)` (`HD2D_MODE_MIRAGE`)

Pipeline **5-pass** em **SDL3 `SDL_GPU` (Vulkan 1.1 / SPIR-V)** otimizado para eliminar 100% de cortes horizontais de 16 px, fendas em telhados/pinheiros e blocos artificiais, preservando pixel art contínua nítida na câmera com sombras 3D reais projetadas por geometria invisível:

1. **Pass A — Shadow Map 3D "Miragem Invisível" (`hd2d_diorama_shadow.{vert,frag}`, `1024²` Low/Med, `2048²` High):**
   - Volumes 3D de casas, muros, cercas, árvores/pinheiros e arbustos (`Pop-Up Cards` + *cross-fins* perpendiculares invisíveis `matFlags & 512u`) + proxies OBJ verticais voltados para o sol (`sunDir.xz`) existem **somente no Shadow Map 3D** (nunca no buffer de cor da câmera), garantindo sombras diagonais longas e completas em qualquer azimute (`340°` / `34°` elevação por padrão).
2. **Pass B — Plano Contínuo Teleobjetivo (`hd2d_mirage_scene.{vert,frag}` -> `RGBA16F`):**
   - Renderiza `WorldColor` (MRT Pass 1) como **1 único quad contínuo (2 triângulos)** sob câmera telefoto (`FOV 20°`, `pitch 64°` = `26°` de inclinação, compensação `zScale = 1/sin(pitch)` + guarda geométrica exata `sin(pitch)/sin(pitch - fov/2) * aspectGuard * 1.025` garantindo **zero cantos pretos** em qualquer ângulo/aspecto), com *sharp-bilinear* centralizado em texel via `fwidth(p)` (pixels 100% nítidos e quadrados sem shimmering), água/gelo/pântano/lava vivos e até 64 luzes dinâmicas 3D (com reforço quente e relevo sutil de pedras em dungeons).
   - **Altura Virtual Suave (`VirtualHeightTex`, `128×128` `R8_UNORM`, 2 passes de blur 3×3 + amostragem `LINEAR`):** chão (`H = 0`) recebe sombras completas com PCF Poisson-disk 9-tap (Low) / 16-tap (Med/High) de penumbra ampla (`shadow_softness = 2.05`, raio `3.6×`, zero serrilhado; atenuado para `0.42×` sobre água) + Contact AO orgânico sem marcas de grade; telhados, copas e arbustos elevam `recvY` de forma contínua (`smoothstep(0.06, 0.28, hNorm)`) para receber sol limpo sem auto-sombreamento.
   - **Sombras Animadas de Nuvens + Raios de Sol em Céu Aberto (`AR_IS_OVERWORLD`, `0.0` exato em interiores/dungeons/cavernas):** fBm procedural leve de 2 oitavas ancorado em `worldAbs = roomPx + origin` (nunca desliza com o scroll da câmera) com *drift* diagonal suave (`cloud_shadow_strength = 0.26`, `cloud_drift_speed = 1.0`, `cloud_scale = 1.0`) acoplado a feixes solares diagonais alinhados ao sol da Miragem (`sun_rays_overworld = 0.18`) com proteção *highlight-safe* (`hiGuard` + `entGuard`) para zero estouro em telhados, gelo e rostos.
3. **Pass C — Sun Bloom Arejado (`hd2d_diorama_bloom_pre.frag` + Dual-Kawase 3–4 mips):**
   - Extrai picos solares luminosos contidos em exteriores (`thresh = 0.82`, `knee = 0.22`, `diorama_sun_bloom = 0.44` sem esfumaçar personagens/telhados) e emissivos HDR em dungeons/cavernas.
4. **Pass D — Tilt-Shift Bokeh DoF 2-Pass (`hd2d_diorama_dof.frag`):**
   - Kernel disc-weighted separável 13-tap (`0.5×` Low/Med, `0.75×` High) com faixa focal central ampla de **~56%** (`focus_band = 0.28`, bypass estrito `CoC == 0.0`) e desfoque cremoso concentrado nas bordas extremas (topo ~22–24%, base ~16–18%).
5. **Pass E — Daylight Filmic Grading + HUD 2D Puro (`hd2d_diorama_composite.frag`):**
   - Rolloff fílmico de altas luzes + contenção da saturação neon de GBA em exteriores (calor solar suave × sombra fria cinza-azulada), Split-Screen 50/50 opcional, composição 100% pura de `HudColor` e partículas HD nativas.

### Modos Disponíveis no `F8 → HD-2D → Render Mode`
- `Diorama Mirage (Pokemon Style)` (`HD2D_MODE_MIRAGE`, padrão) — `TMC_HD2D_MODE=mirage`
- `Diorama Extruded` (`HD2D_MODE_DIORAMA`) — `TMC_HD2D_MODE=diorama`
- `2D Flat HD-2D` (`HD2D_MODE_FLAT_2D`) — `TMC_HD2D_MODE=flat`
- `Original` (`HD2D_MODE_ORIGINAL`) — `TMC_HD2D_MODE=original`

### Validação Visual (`DOCS/qa_screenshots/mirage/`)
- 20/20 shaders SPIR-V aprovados em `spirv-val --target-env vulkan1.1`.
- Capturas auditadas: `01_hyrule_town_{mirage,split}.png`, `02_minish_woods_{mirage,split}.png`, `03_lake_hylia_mirage.png`, `04_deepwood_mirage.png`, `05_cave_flames_mirage.png`.



---

## Fases 2–4 — Suíte Visual HD-2D Completa + Renovação de Superfícies (Implementado)

Pipeline evoluído para **6 passes GPU (`SDL_GPU` Vulkan 1.1 / SPIR-V)** + **Pass 6b de partículas nativas**, calibrado numericamente em [`DOCS/HD2D_STYLE_BIBLE.md`](HD2D_STYLE_BIBLE.md) contra os 8 frames curados em [`DOCS/refs/frames/`](refs/frames/) (*Sea of Stars*, *Eastward*, *Dragon Quest III HD-2D Remake* e *2D Pixel Art Water Shader*).

### Inventário Final de Arquivos (`port/hd2d/`)

| Arquivo | Papel |
|---|---|
| `port/hd2d/port_hd2d.{h,cpp}` | Orquestrador **6-pass** `SDL_GPU` Vulkan 1.1 com upload coalescido (8 SSBOs + `OccluderTex` + `MaterialMapTex` + Vertex Buffer de partículas em 1 único `SDL_GPUCopyPass`), fallback `RGBA16F → RGBA8`, suporte a `Port_PPU_PresentationCapturePath()` e telemetria ao vivo. |
| `port/hd2d/hd2d_world.{h,cpp}` | Coletor *read-only* dos 5 biomas (`Overworld/Hyrule`, `Minish Woods/Forest`, `Interiors/Castle`, `Dungeon`, `Cave of Flames/Lava` + exceções `Royal Valley`, `Castor Wilds`, `Temple of Droplets`), `OccluderTex` (`52×24 R8`), `MaterialMapTex` (`52×24 RGBA8`: material semântico + proximidade de margem líquida + oclusor + aux), âncora `world_scroll_x/y` (zero slide), até 64 luzes dinâmicas e gatilhos VFX de ações do Link (espada carregando, caminhar na água, tochas/lava, portais Minish). |
| `port/hd2d/hd2d_pack.{h,cpp}` | Hook data-driven opcional para *HD Texture / Material Packs* via `SDL_IOFromFile` + `libpng` + `nlohmann::json` (`hd2d_packs/manifest.json`, pronto para `assets/hd2d_packs/` no APK Android). Fallback automático e zero overhead para o modo procedural em world-space quando nenhum pack está instalado. |
| `port/hd2d/hd2d_particles.{h,cpp}` | Sistema de partículas 2D em resolução nativa (`swap_w × swap_h`) com pool fixo (`HD2D_MAX_PARTICLES = 160`, zero alocação por frame), orçamento por preset (`48 / 96 / 160`) e coordenadas ancoradas em world-space (folhas, vagalumes, poeira dourada, brasas, cinzas, anéis de respingo na água, faíscas de espada e aura de portais). |
| `port/hd2d/hd2d_config.{h,cpp}` | Configuração completa por seção (toggles + sliders independentes), 3 presets (`Low (Mobile)`, `Medium`, `High (PC)`), **10 Debug Views**, overrides de QA (`TMC_HD2D`, `TMC_HD2D_SPLIT`, `TMC_HD2D_DEBUG`) e persistência JSON portátil (`SDL_GetPrefPath`). |
| `port/hd2d/hd2d_ui.cpp` | Painel ImGui `F8 → HD-2D Remaster` com seções colapsáveis, Split-Screen 50/50, 10 Debug Views, status + botão `Reload Packs`, `Reset Defaults` e telemetria completa (bioma, luzes, partículas ativas, resoluções). |

### Inventário Final dos 11 Shaders Vulkan 1.1 SPIR-V (`port/hd2d/shaders/`)

1. `hd2d_quad.vert` — Quad fullscreen (`SDL_GPU` Y-up NDC).
2. `hd2d_ppu_mrt.frag` (**Pass 1**, `W×160`, 3× `RGBA8`) — MRT PPU (`WorldColor`, `WorldMeta`, `HudColor`) reaproveitando `ppu_core.glsl`, zero CPU readback.
3. `hd2d_surface.frag` (**Pass 2**, `W×160`, 2× `RGBA8`: `NormalRough` + `SurfaceAux`) — Reconstrução de normais híbridas (Scharr + micro-relevo procedural ancorado em `worldPx`), classificação PBR-Lite por material (`Stone`, `Grass`, `Dirt`, `Wood`, `Water`, `Ice`, `Swamp`, `Lava`, `Metal/Emissive`, `OBJ`), Contact AO bilinear (2–5 px nas junções parede/chão) e override opcional de HD Packs.
4. `hd2d_light.frag` (**Pass 3**, `W×160` Low/Med ou `2W×320` High, `RGBA16F`) — Luzes dinâmicas 2D + raymarching de sombras (`16/28/44` steps + Wall-Face Bias) + **Sombras Projetadas Dinâmicas de Sprites OBJ** (*Sea of Stars*: ângulo solar em Overworld/Forest, luz dominante em Interiores/Dungeons) + especular PBR-Lite + *SSS* solar em folhagem.
5. `hd2d_water.frag` (**Pass 4**, `W×160`, `RGBA16F`: `WorldStyledTex`) — Micro-albedo ancorado em world-space + **Água Viva** (ondulação pixel-snapped, *caustics* celulares, espuma orgânica de margem, glints especulares horizontais e reflexo invertido distorcido de sprites OBJ), **Gelo** (reflexo frio + brilho cristalino), **Pântano** (onda viscosa + névoa verde) e **Lava** (veios incandescentes HDR alimentando o Bloom).
6. `hd2d_bloom_prefilter.frag` (**Pass 5a**) — Prefilter seletivo calibrado por bioma (`bloom_threshold` / `bloom_knee`).
7. `hd2d_bloom_down.frag` (**Pass 5b**) — Downsample Dual-Kawase (3–4 níveis mip).
8. `hd2d_bloom_up.frag` (**Pass 5c**) — Upsample + combine Dual-Kawase.
9. `hd2d_composite.frag` (**Pass 6a**, `swap_w × swap_h`) — Sharp-bilinear anti-shimmering, Tilt-Shift DoF opcional (pré-HUD, desligado por padrão), **God Rays diagonais** em world-space, **Névoa baixa em camadas** preservando pretos, rolloff de highlights preservando matiz, Color Grading dos 5 biomas, vinheta, composição 100% pura de `HudColor`, Split-Screen 50/50 e **10 Debug Views** (`Final`, `Original`, `HUD Mask`, `World Meta / Materials`, `Normal Map`, `Occluder Map`, `Contact AO`, `Light Map`, `Water/Lava Mask`, `Bloom Only`).
10. `hd2d_particle.vert` + 11. `hd2d_particle.frag` (**Pass 6b**, `swap_w × swap_h`, no mesmo RenderPass do Composite) — Partículas HD em resolução nativa com recorte matemático por `uHudColor.a` e `splitPos` (zero vazamento no HUD ou na metade Original).

### Notas de Orçamento de GPU para a Fase Android (`arm64-v8a` / Vulkan 1.1 Mobile)
- **Conformidade estrita Vulkan 1.1 Core:** todos os 11 shaders compilam em GLSL 450 com `glslangValidator -V --target-env vulkan1.1` e passam 100% em `spirv-val --target-env vulkan1.1`, usando no máximo **9 samplers** em um único estágio (`<= 16`, mínimo garantido pelo Vulkan 1.1) e **zero** extensões desktop/RayTracing/Bindless.
- **Alocação de VRAM total dos targets (384×160 logical):**
  - `Low (Mobile)` / `Medium`: ~**2,6 MB** totais de render targets (`RGBA8` + `RGBA16F`, com fallback automático para `RGBA8` em GPUs Mali/Adreno mais antigas sem `RGBA16F` renderable).
  - `High (PC)`: ~**4,5 MB** totais (lightmap 2× `768×320` + 4º nível de bloom).
- **Largura de banda por frame (Tile-Based Deferred Rendering — Adreno / Mali / Immortalis):**
  - Todos os passes intermediários usam `SDL_GPU_LOADOP_DONT_CARE` (zero tile load da RAM) e upload coalescido em 1 `SDL_GPUCopyPass` (~140 KB/frame de SSBO + 6,2 KB de `OccluderTex`/`MaterialMapTex` + ≤38 KB de partículas).
  - No preset default Android (`HD2D_PRESET_LOW`): raymarch de 16 steps (1 raio), AO 4-tap, cast sprite shadow 2-tap, 3 níveis de bloom e teto de 48 partículas nativas — projetado para manter **60 FPS constantes** em SoCs intermediários `arm64-v8a` (Snapdragon 7xx/8xx, Dimensity 8xxx).
- **Portabilidade de I/O:** `hd2d_config.cpp` usa `SDL_GetPrefPath("picori", "tmc")` em `#if defined(__ANDROID__)` e `hd2d_pack.cpp` carrega manifestos e PNGs exclusivamente via `SDL_IOFromFile` + `libpng` em memória (compatível direto com `APK assets/hd2d_packs/`).

---

## Fase 5 — Modo `2.5D Diorama` (Novo Padrão HD-2D: Câmera 3D + Shadow Map + Sun Bloom + Tilt-Shift DoF)

Inspirado diretamente nas 3 referências em [`DOCS/refs/diorama/`](refs/diorama/) e planejado em [`DOCS/HD2D_DIORAMA_PLAN.md`](HD2D_DIORAMA_PLAN.md), o modo **`2.5D Diorama`** passou a ser o padrão do HD-2D Remaster (alternável ao vivo no `F8 → HD-2D → Render Mode` entre `2.5D Diorama (Default)`, `2D Flat HD-2D` e `Original`, além de Split-Screen 50/50).

### Novos Arquivos & Shaders Vulkan 1.1 SPIR-V (`port/hd2d/`)
- **`port/hd2d/hd2d_diorama.{h,cpp}`** — Construtor de malha 2.5D fechada (projeção oblíqua inversa com normais 3D por face, paredes traseiras norte em blocos arquiteturais para sombras sem vazamento, altura escalável `diorama_height_scale`, copas elevadas `gMapTop`, água/buracos rebaixados, máscaras *flood-fill* de props e billboards verticais de entidades com depth test) + pipeline **5-pass SDL_GPU**.
- **7 novos shaders SPIR-V (total: 18 shaders validados com `spirv-val --target-env vulkan1.1`):**
  1. `hd2d_diorama_shadow.vert` + `hd2d_diorama_shadow.frag` (**Pass A**): Shadow Map 3D ortográfico direcional *texel-snapped* (`1024×1024` Low/Med, `2048×2048` High, `D32_FLOAT`/`D16_UNORM`) com *alpha-cutout* pixel-perfect para casas, cercas, árvores, props e sprites (Link/NPCs/inimigos).
  2. `hd2d_diorama_scene.vert` + `hd2d_diorama_scene.frag` (**Pass B**, `RGBA16F` + Depth): decodificação GPU ao vivo de VRAM/Mapas/Paletas (*nearest* nítido), PCF 3×3 (5 taps Low / 9 taps Med+High), sol quente × sombras frias azul-ardósia, Contact AO de base/chão, até 64 luzes pontuais 3D, Água Viva/Gelo/Pântano/Lava no chão 3D, dither de desobstrução `PortVoxelFade`, e empacotamento do *Tilt-Shift CoC* diretamente no canal `A` (zero leitura de depth buffer em mobile!).
  3. `hd2d_diorama_bloom_pre.frag` (**Pass C**): prefilter seletivo de *Sun Bloom* + emissivos reutilizando `hd2d_bloom_down.frag` e `hd2d_bloom_up.frag`.
  4. `hd2d_diorama_dof.frag` (**Pass D**): *Tilt-Shift Depth of Field* real separável em 2 passes (H → V, half-res Low/Med, 0.75× High) com faixa focal nítida centrada no Link/ação e proteção contra vazamento de bokeh.
  5. `hd2d_diorama_composite.frag` (**Pass E**, `swap_w × swap_h`): combina cena 3D nítida + bokeh + *Sun Bloom* + *color grading* + Split-Screen 50/50 e sobrepõe o **`HudColor` 100% 2D puro** (corações, rupias, botões A/B/R, diálogos) + partículas HD nativas recortadas pelo alpha do HUD.
- **Hook mínimo adicional:** 2 linhas em `port/port_draw.c` (`Port_Voxel_IsDrawing() || Port_HD2D_IsDioramaActive()`) para manter entidades no topo/laterais do frustum 3D sem quebrar o modo Voxel original.

### Orçamento Android (`arm64-v8a` / Vulkan 1.1) — Modo `2.5D Diorama`
- `Low (Mobile)`: Shadow Map `1024×1024` (PCF 5-tap), cena 3D a `0.75×`, DoF `0.50×`, 3 mips de Sun Bloom, ≤48 partículas nativas.
- `Medium`: Shadow Map `1024×1024` (PCF 9-tap), cena 3D a `0.85×`, DoF `0.50×`, 3 mips de Sun Bloom, ≤96 partículas.
- `High (PC)`: Shadow Map `2048×2048` (PCF 9-tap), cena 3D a `1.00×`, DoF `0.75×`, 4 mips de Sun Bloom, ≤160 partículas (~132–150 FPS na RTX 4080 SUPER em Wayland/Vulkan).

---

## Fase 6 — Calibração Final de Lançamento "ALTTP HD-2D Look" (`Diorama Mirage`, PC + Android)

Sobre a arquitetura contínua `Diorama Mirage` (sem cubos extrudados visíveis e com `HudColor` 100% 2D isolado), a calibração final de lançamento unifica PC e Android (`arm64-v8a`, Vulkan 1.1 Core, todos os `.spv` validados com `spirv-val --target-env vulkan1.1`):

- **`MirageSceneUbo` (`port/hd2d/hd2d_diorama.cpp` + `hd2d_mirage_scene.frag`):**
  - Adicionado `fogColorAndDensity` (névoa baixa por bioma separada por altura via `WorldMeta.r` `BG2` vs `BG1` + `uHeightTex`) e posição do jogador em `worldOrigin.zw` para clareira sutil ao redor do Link.
  - Sombras estanques (`emitSolidShadowBox`) com cúpula chanfrada em árvores (`mirageTreeShadow`), selamento de frestas de 1 tile em `casterTopY[]`, Contact AO duplo anel suave (`6 px + 11.5 px`), nuvens em 2 camadas ancoradas em `worldAbs` com clareiras solares douradas, God Rays diagonais e *light scatter* colorido das até 64 luzes dinâmicas na névoa.
- **Bloom Cirúrgico & Grading Anti-Neon (`hd2d_diorama_bloom_pre.frag`, `hd2d_diorama_composite.frag`):**
  - Prefilter focado em núcleos emissivos/picos solares (`threshold = 0.90`, `knee = 0.14`) sem halo borrado em personagens; grading anti-neon convertendo verde-limão cru de GBA em verde esmeralda/musgo rico com split-tone Sol Dourado (`#FFE4A4`) × Sombras Esmeralda-Petróleo/Índigo (`#142930`).
- **Partículas 4 Pontas Pixel-Art (`✦`) (`hd2d_particle.frag`, `hd2d_particles.cpp`):**
  - Esporos de `Minish Woods`, motes arcanos de `Deepwood Shrine`, portais Minish e carga de espada desenhados como estrelas pixel-snapped de 4 pontas (`✦`).
- **Tilt-Shift Contido + Bypass Real na GPU (`hd2d_config.*`, `hd2d_ui.cpp`, `hd2d_diorama.cpp`, `Hd2dSettings.kt`):**
  - Faixa focal ampliada para `0.34f` (~68% centrais 100% nítidos, `tiltShiftStrength = 0.88f`) e chave `tilt_shift_enabled` (também via `TMC_HD2D_TILTSHIFT=0/1` e overlay Android) pulando integralmente `Pass D1` + `Pass D2` quando desativada.
- **Evidências de QA:** `DOCS/qa_screenshots/alttp_look/` (`01_hyrule_town`, `02_minish_woods`, `02_minish_woods_notilt`, `03_lake_hylia`, `04_deepwood`, `05_cave_flames` + splits 50/50) validados lado a lado com `DOCS/refs/frames/alttp/`.
- **Refino Final — Sombras Lisas por Silhueta Real + Paleta Fiel + Filtros de Tela (`fix_shadow_color/` & `alttp_noblocks/`):**
  - Sombras externas migradas 100% para raymarch determinístico com filtro espacial 5-tap sobre `WorldMeta.a` (`BG1` copas/telhados) e base/pés de `OBJ` (portas `HOUSE_DOOR_EXT` excluídas; grama alta `ACT_TILE_47` atenuada a `0.25×`) — zero grade 16×16 e zero granulado/stipple.
  - Grading diurno substituído por curva de contraste invariante de matiz (zero distorção verde em cabelos loiros ou estradas), mantendo interiores de casas em bypass limpo (`is_clean_interior`).
  - Adicionado `hd2d_screen_filter.frag` (Vulkan 1.1) com bypass real na GPU quando desligado e paridade completa de filtros de tela + FPS > 60 / VSync no PC e Android.
