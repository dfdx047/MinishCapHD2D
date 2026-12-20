# Guia de ROM USA & Tradução Externa PT-BR (`.bps` / `.ips` / `.ups`)

O **Minish Cap HD-2D** não inclui nenhuma ROM comercial nem arquivos de tradução distribuídos no APK ou no repositório. Todo o processamento ocorre localmente no aparelho do usuário.

## 1. Requisito da ROM Base (USA)

Para garantir 100% de compatibilidade com os offsets, mapas, scripts, áudio e motor HD-2D Diorama Mirage, o aplicativo exige a ROM oficial **USA** de *The Legend of Zelda: The Minish Cap*:

- **Código de Região GBA (`0xAC`)**: `BZME` (USA)
- **SHA-1 oficial esperado**: `b4bd50e4131b027c334547b4524e2dbbd4227130`
- **Formatos aceitos na importação**: `.gba` direto ou `.zip` contendo o arquivo `.gba`
- **Local de armazenamento interno**: `filesDir/rom/baserom_usa.gba`

Caso o usuário selecione uma ROM Europeia (`BZMP`), Japonesa (`BZMJ`) ou dump adulterado, o Launcher rejeita o arquivo com mensagem clara indicando a região/SHA-1 encontrado.

## 2. Aplicação Não Destrutiva de Patch PT-BR

Na aba **ROM, Tradução e Saves**, o usuário pode selecionar qualquer patch externo de tradução para português do Brasil nos formatos:

- **`.bps`** (com verificação rigorosa de `sourceCRC32`, `targetCRC32` e `patchCRC32`)
- **`.ips`** (suporte completo a registros literais, hunks RLE e expansão de tamanho até 32 MB)
- **`.ups`** (delta XOR com expansão até 32 MB e verificação completa de CRC32)

### Como funciona sob o capô

1. O patcher nativo em Kotlin ([RomPatcher.kt](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/android/app/src/main/java/dev/picori/tmc/rom/RomPatcher.kt)) lê `filesDir/rom/baserom_usa.gba` em modo somente leitura (nunca altera a ROM original) e gera `filesDir/rom/active_patched.gba`.
2. O usuário pode alternar instantaneamente entre **ROM Original USA** e **ROM Traduzida (PT-BR)** pelo switch da aba, ou remover o patch com um toque.
3. Ao iniciar com a ROM traduzida ativa:
   - `NativeBridge.nativeConfigureLaunch(...)` define `TMC_TRANSLATED_ROM=1` e aponta `TMC_BASEROM` para `active_patched.gba`.
   - O carregador nativo ([port_rom.c](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/port_rom.c)) aceita ROMs expandidas até **32 MB** (`0x2000000` bytes), padrão em traduções PT-BR que realocam tabelas de texto e fontes acentuadas para a faixa `0x09000000+`.
   - O bootstrap de assets ([port_asset_bootstrap.cpp](file:///home/dfdx047/AndroidStudioProjects/MinishCapHD2D/port/port_asset_bootstrap.cpp)) detecta `TMC_TRANSLATED_ROM=1` e **pula** `Port_LoadTextsFromAssets()`, preservando os textos traduzidos em português e os glifos acentuados (`á`, `é`, `í`, `ó`, `ú`, `ã`, `õ`, `ç`, `ê`, `â`, `ô`) diretamente da ROM patchada.

## 3. Backup e Restauração de Saves (`.sav`)

A mesma aba permite exportar e importar o arquivo EEPROM (`tmc.sav`) via Storage Access Framework (SAF), garantindo portabilidade do progresso entre aparelhos e entre a versão original e a traduzida.
