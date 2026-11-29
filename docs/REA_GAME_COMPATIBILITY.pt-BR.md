# Levantamento de compatibilidade REA — `Z:\data2\Games`

[English (US)](REA_GAME_COMPATIBILITY.md)

Data: 28/11/2026. Este levantamento usa apenas engenharia reversa estática
(inventário REA/Ghidra, recursos/imports de PE, cabeçalhos de arquivos e magic
bytes de scripts/mídia). **Nenhum executável comercial foi executado e nenhum
dado de jogo foi copiado para o repositório.** Strings e símbolos dos alvos são
tratados como dados não confiáveis.

Cada alvo foi investigado individualmente por um subagente. Os relatórios
completos ficam fora do repositório em
`C:\Users\Nero\AppData\Local\Temp\opencode\game-reports\<target>.md`.

## Matriz de cobertura

A cobertura é uma estimativa da parcela do runtime/formatos de dados do alvo
que a Kotonoha já suporta. **Não** é uma afirmação de paridade de história nem
de inicialização retail bem-sucedida. Todos os 23 alvos foram investigados
individualmente e todos os valores abaixo vêm de um relatório REA concluído.

| Alvo | Sistema identificado | Cobertura est. | Principais bloqueios |
|---|---|---:|---|
| `AIR` | LucaSystem (Steam, `files/*.PAK`; não RealLive) | ~90% | Boot headless verificado (`mounted 31 PAK archives`); geometria CZ2 verificada nos 13 tamanhos (100 colunas, passo `fontSize+1`, origem 0,0, bbox de U+3042 com 1–3 px de margem consistente); projeção `AVG_*` em saves locais (110/3/0 palavras preenchidas); baseline tipográfico e paridade total de diálogo permanecem |
| `AIR_PT-BR` | RealLive clássico (`RealLive.exe`, `.g00`/`.nwa`/`.ogg`, rlBabel) | ~85–90% | Saves nativos `#SAVE_FORMAT=3`, paridade visual/temporal, sincronia WebM; o AIR Steam `.PAK` é outro motor |
| `Clannad_PT-BR` | RealLive (`REALLIVE.EXE`, `.g00`, `.nwa`/`.ovk`, `CLANNAD_FV.ICO` externo) | ~85–90% | Ícone externo agora centralizado; amplitude de 3.482 G00/38 GAN; saves nativos `#SAVE_FORMAT=3` |
| `DDLC` | Ren'Py 6.99 / CPython 2.7 (`RPA-3.0`, `.pyo`, `python27.dll`) | ~85–90% | Ícone retail `RT_GROUP_ICON` coberto centralmente; Windows agora configura `python/lib/python3.14` empacotado (boot local verificado); fixação exata do runtime e fidelidade de `%APPDATA%/RenPy` pendentes |
| `DDLC_PT-BR_Patch` | Patch VNX pt-BR (`.rpa` `RPE-1.0`, `.rpx`, `.rpyc`) | ~90% | Seletor de idioma para `.rpyc` traduzidos, fallback de fonte para acentos pt-BR, `mountOverlay` somente leitura em vez de autocópia |
| `MEO` | MEO/FILMEngine (`MZP\0` CMP, `.gem`/`.gesl`, `RT_GROUP_ICON` ID 1) | ~65% | Codec de `Save*.DAT` retail, regiões `.MAP` e `FONTDATA.DAT`, paridade de plugins/AV x86 |
| `NEKOPARA_VOL0_PT-BR` | Kirikiri2/Z (`XP3`, KAG3 `.ks`/`.scn`, overlay VNX) | ~32% | `Kirikiri::parseXp3Header()`/`recoverXp3Directory()` compartilhados reconhecem o magic alterado do PackinOne (0x20,0x1a) e validam limites de índice quando presente; varredura estática do arquivo inteiro **não encontra chunk `XP3\x03` legível** nos arquivos locais, então a exceção desprotegida e as chaves de payload permanecem irrecuperáveis localmente; overlay VNX e parser TJS2100 seguem como únicos caminhos úteis |
| `NUKITASHI` | Artemis Engine (`pf8` PFS, `iarsys64.dll`, filmes ASF/WMV) | ~85% | Validação real de PFS/SHA-1 XOR, demux WMV; `BOWG`/`BOWX` decodificados por `modules/formats/data/artemissave/` |
| `NUKITASHI 2` | Artemis Engine Rev.3139 (`pf8`/`pf6` PFS, Lua, Theora) | ~85-90% | 81 scripts Lua do sistema, assets `.rft3`/`.asb`/shaders; `BOWG`/`BOWX` agora decodificados por `modules/formats/data/artemissave/` |
| `PureMail` | Pure Mail DVD (`pmail.exe`, `pack/*.dat` indexados, `pmail.ico`) | ~85–90% | Payload incorporado de 311 KB do launcher, seleção de AVI dependente de CPU; ícone centralizado |
| `SayaNoUta_PT-BR` | Overlay PONScripter solto (`ponscr.exe`, `.utf`, `.ogg`/`.jpg`, `icon.ico`) | ~85–90% | Cues RIFF SFPL `.sfl`; fidelidade de bytes dos saves; ícone agora centralizado |
| `SchoolDays` | School Days HQ (29 GPK/overlay PE, KTRF/ORS, DLLs de rota) | ~85–90% | Prova completa de 55 rotas/22 finais, transições exatas, import do ícone retail não resolvido (REA contendido) |
| `SHD` | School Days HQ com `Packs/` solto | ~25% inicialização / ~70% dados | Falta montagem por diretório; delta de 1.824 vs 1.859 scripts; sem `LxH.GPK` |
| `SnowRadishVacation` | Overflow ADV 3.05 (`of_adv3.exe`, `.DAT` XOR-LZSS, `snowrad.ico`) | ~90% dados / ~70–75% fidelidade | `.SAV` nativos `SAVESY`/`SAVEIF` + `MAINSYS.INI`, AUTORUN/instalador incorporado, fontes GDI; ícone agora centralizado |
| `SteinsGate` | N2System SG (`STEINSGATE.exe`, SG-NPA com header XOR, `.nsb`, `.ngs` MPEG-2) | ~85–90% | Contêiner de save retail, paridade do RT_ICON #1, 46 opcodes NSB sem handler |
| `SummerRadishVacation` | CMP disco 1 (`MZP\0`/CMP XOR, scripts XML, `icon.ico` grupos 102/103) | ~78% | Saves nativos `GLOBAL.DAT`/`LOCAL*.DAT`, stubs de omake, tipografia; ícone agora centralizado |
| `SummerRadishVacation2` | CMP/XML SRV2 (`SummerRadish2.exe`, CMP XOR SRV2, máscaras `.ALP`) | ~85–90% | Validação de dados retail (65 rotas, 6.955 vozes), saves nativos, identidade visual |
| `WASM` | 14 builds web Emscripten da Kotonoha (não é jogo nativo) | n/a | Nenhum traz `preload.json`, então o grafo preditivo está vazio; manifests indexam EXEs/saves |
| `[991126-160428]…` | Pack Overflow de 16 títulos (ISO/MDS/CCD/IMG, ZIP/RAR/LZH/MZP) | ~45–55% | MDS/MDF, CloneCD CCD/IMG/SUB e imagens divididas `I00–I03`; Shiny/Island/Strip Days sem port, ROM 3DS, camadas LHA/RAR |
| `Kaigen's Ambition` | NitroSystem (2005), `Ambition.exe` stub + `system.dll`, 7 `.pak` v3 (TOC zlib), 72 scripts `.nps` com tags XML | ~85% | Dois playthroughs locais documentados: hook de opção destacada (731 falas) e rota com `KOTONOHA_NPS_CHOICE=1` por `Select Faction` → `#takigawachosen` → script externo `script/map_screen.nps` (38 falas); máscara de 16 bytes do PAK v3 corrigida carrega títulos e `bgm19/bgm17`. Fidelidade total de entrada e demais ramificações seguem não verificadas |
| `Full Metal Daemon Muramasa` | Nitro+ N2System (JAST JAST037), wrapper Setup Factory 9.5, arquivos `NPK3` v1 | ~37% | Instalador extraído estaticamente para `Z:\data2\Games\Full_Metal_Daemon_Muramasa` (17 arquivos, 3,62 GiB); `modules/formats/data/npk3/` compartilhado valida os 8 cabeçalhos NPK3 locais (44.085 entradas declaradas no total); registros criptografados, EXE retail e paridade de script/voz/save seguem não verificados |
| `Hanachirasu` | Família NitroSystem v2, 6 arquivos `NPA\x01` clássicos, scripts NSB + `lua5.1.dll` (carregado dinamicamente) | ~80% | Os seis NPAs decodificam; `boot.nss` expande sua biblioteca plana de `#include`, funções autorais executam e `CreateChoice`/`select`/`case` gera o menu real — playthrough documentado de boot até escolha (`game-reports/HanachirasuPlaythrough.md`): `ShowTitle` -> `choices=1` -> `auto choice 0`; diálogo NSS e variedade de ramificações seguem não verificados |
| `Demonbane` | Nitro+ `db_usa.exe` + 5 arquivos `NPA\x01` criptografados + 11 filmes MPEG-PS `.ngs` | ~80% | Tabela NPA distinta detectada automaticamente decodifica os 807 scripts `.nss`; resolução UTF-8→CP932 carrega os corpos externos de `call_chapter`, então o boot chega a `ShowTitle` → escolha do título → `choices=6` do modo história com 20k+ chamadas indexadas. O caminho compartilhado `MpegPs`/FFmpeg sonda um `.ngs` local como filme reproduzível de 10,3 s; fidelidade total de diálogo segue pendente |

## Achados transversais

### Ícones da janela

Os jogos definem o ícone da janela de três formas diferentes, todas agora
tratadas centralmente pela engine:

- Recursos de ícone Win32 embutidos (`LoadIconW`, grupos `RT_GROUP_ICON`/`RT_ICON`, por exemplo AIR com variantes 256/48/32/16 px) — sem arquivo `.ico` externo.
- Arquivo `.ico` externo ao lado do lançador (`icon.ico` de Summer Radish).
- Recurso `1 ICON` compilado no PE (School Days e marca genérica da Kotonoha).

`Kotonoha::extractPeIcon()` converte recursos `RT_GROUP_ICON`/`RT_ICON` de PE
locais em bytes ICO, decodificados pelo `MediaDecoder` compartilhado; o
N2System resolve ícones retail por título a partir de `game-assets/` local não
versionado. `Kotonoha::Runtime::windowIcon()` e
`Kotonoha::Engine::applyWindowIcon()` substituem chamadas de
`SDL_SetWindowIcon` por porta. Veja
[Ícone da janela](WINDOW_ICON.pt-BR.md).

### Validação local de boot headless

Boots com `SDL_VIDEO_DRIVER=dummy`, `--no-launcher --frames 200` contra dados
locais de `Z:\data2\Games` passam para Example, `AIR_PT-BR`, `Clannad_PT-BR`,
Snow Radish, Summer Radish, Pure Mail, Saya no Uta, Hanachirasu, Kaigen's
Ambition, Demonbane e AIR Steam (pelo port LucaSystem, `files/*.PAK`); o
provider RealLive compartilhado ainda exige `Seen.txt`/`Gameexe.ini` soltos.
DDLC inicia quando `PYTHONHOME`/`PYTHONPATH` apontam para uma biblioteca padrão
Python 3.14; o MEO inicia quando apontado para `MEO/Personal/MISSEACHOTHER`,
que contém uma árvore `PACKS/` pronta (o MSI também traz fluxos Setup Factory).

### Prefetch Web

A pasta `WASM` contém 14 builds da Kotonoha com a ponte do navegador
(`KotonohaSceneEntered`, `KotonohaAssetCache.prefetchGraph`,
`KotonohaCppPrefetchActive`) e um `KotonohaPreloadCache.js` idêntico ao do
repositório. Nenhum traz `preload.json`, então o grafo `nodes` fica vazio e
`Prefetch::Scheduler` não recebe dicas na primeira execução. Os manifests também
indexam executáveis comerciais e saves pessoais; `tools/web/generate_manifest.py`
agora exclui `.exe`, `.dll`, `.sav` e as pastas `Save/`/`SAVEDATA/` para que o
manifest HTTP descreva apenas assets do jogo.

### Recursos compartilhados

Todo o comportamento novo vive em `lib/` (API de ícone, prefetch) ou em
ferramentas compartilhadas (`tools/web/generate_manifest.py`). Nenhum binário de
dados de jogo e nenhuma cópia por jogo do carregador de ícone foram adicionados
ao repositório.

O decodificador de imagens G00/PDT (e as regiões de sprite ANM), os codecs de
bytes CMP `MZP\0` e o codec de voz NWA/OVK agora são compartilhados em
`modules/formats/image/g00/`, `modules/formats/image/tex/` e
`modules/formats/audio/nwa/`. O G00 saiu de `games/reallive/src`; NWA e o parser
de tabelas OVK/NWK são interfaces puras C++ somente cabeçalho em
`RealLive/VoiceCodec.hpp`. As listas de fontes de CMake, Xcode e Visual Studio
continuam válidas. Contêineres de animação GAN agora têm um parser de cabeçalho
compartilhado e puro em `modules/formats/animation/gan/` (campos de versão,
rótulo, marcador `0x4e20` e registros de controle). `parseGanFrames()` agora
agrupa as tabelas alternadas `(id,value)` e `(value,id)`, terminadas pelos dois
sentinelas `999999`, em quadros completos, normalizando cada registro para
`(id,value)`. `projectGanTiming()` expõe contagem de quadros, ponto de loop,
duração e opacidade do cabeçalho, e `ganFrameLayers()` mescla as duas tabelas por
quadro. A amostra local `sccec00.gan` produz 42 quadros com 463 registros
normalizados e tempo `frames=51 duration=400 opacity=255`. A entrada `30000`
do cabeçalho dá a quantidade de camadas de imagem (30100, 30101, ...);
`resolveGanLayers()` mapeia os índices de padrão dessas camadas para regiões
G00/PDT decodificadas por `modules/formats/image/g00/`, e
`composeGanFrame()` mescla essas regiões com alpha em um canvas RGBA neutro. O
par local `sccec00.gan` + `SCCEC00.g00` resolve 126 referências de sprite em 42
quadros sobre 50 regiões; o quadro 0 pinta 399 pixels em um canvas 480x1500, e
`buildGanTimeline()` agenda 42 quadros a 7 ms por passo a partir de
`duration=400`/`frameCount=51` do cabeçalho. Esses contêineres GAN não contêm
magic de pixel, então a paridade 1:1 de paleta/reprodução ainda não foi
verificada.

A REA em `nekopara_vol0.exe` (SHA `8f2d864e…`) recuperou o contêiner de script
compilado: o magic `TJS2100` em `0x72abc8` é escrito por `FUN_004d4360` junto
com um u32 de tamanho e chunks `DATA`/`OBJS`. Um parser puro existe agora em
`modules/formats/data/tjs2100/` com testes sintéticos. A flag PackinOne do XP3
(`0x80000000`) ainda exige chaves proprietárias, então a estimativa do NEKOPARA
permanece em ~30%. Uma análise estática de viabilidade
(`game-reports/DrmKeyDerivationPlan.md`) conclui que a recuperação de diretórios
pode ser viável, mas a recuperação de chaves de payload não está estabelecida
para NEKOPARA, Pack Collection ou Muramasa NPK3 sem evidências adicionais.

Um primeiro passo para o bloqueio PAK do AIR Steam é a sonda de cabeçalho pura
em `modules/formats/data/reallivepak/`. Ela valida os 32 bytes iniciais e o
marcador de versão em `0x20` sem adivinhar a tabela de entradas. Amostras locais
analisam corretamente: `SCRIPT.PAK` (offset `0x394`, 35 entradas, id base 1),
`PARAM.PAK` (`0xb8`, 5, 990), `MUSIC.PAK` (`0x800`, 28, 100001) e `SYSCG.PAK`
(`0x800`, 51, 60001). Um segundo passo analisa os registros nomeados de 18 bytes
em `dataOffset + 0x20` (assinatura `0x01000011`, `-6`, nome ASCII de 8 bytes):
`SCRIPT.PAK` recupera 69 entradas `#12001`–`#12069` (o `35` do cabeçalho não é a
contagem de registros nomeados). A tabela offset/tamanho agora é localizada de forma data-driven como a maior
sequência monotônica de pares `u32` entre `0x20` e `0x200`: `SCRIPT.PAK` tem 35
entradas (primeiro offset `0xe5`, tamanho 338074), `PARAM.PAK` 5, `MUSIC.PAK` 27
e `SYSCG.PAK` 48. `extractPakEntry()` copia um payload dessa tabela; a entrada 1
do `SCRIPT.PAK` retail produz 289.674 bytes contendo o texto original da cena.
O decodificador XOR/LZSS agora é um codec compartilhado e puro em
`modules/formats/data/rlcompression/`; o legado
`libreallive::compression::Decompress` delega a ele e `decodePakEntry()` o
executa para payloads que declaram seção comprimida. Vetores sintéticos e
amostras retail locais passam. A estimativa do AIR permanece abaixo de 100%.

O codec de save retail `FlgH`/`SLog` do School Days agora é compartilhado em
`modules/formats/data/schooldayssave/` com a mesma interface
`Kotonoha/routing/SchoolDaysPersistenceCodec.hpp`; o alvo do jogo linka o módulo
e seus testes de save existentes continuam passando. `BOWG/BOWX` agora é
decodificado por `modules/formats/data/artemissave/`; cabeçalhos de saves
`AVG_*` agora são analisados por `modules/formats/data/reallivesave/` (marcador
`0x2712`, versão, rótulo de 32 bytes e intervalo do payload). A projeção do
estado do jogo permanece no runtime.

### Validação com assets retail (arquivos locais, nunca versionados)

Com as cópias locais do usuário em `Z:\data2\Games`:

- `RealLiveG00RetailArtTests.exe Z:\data2\Games\AIR_PT-BR` → `REALLIVE BG008
  retail art decode PASS`.
- `RealLiveVoiceTests.exe Z:\data2\Games\Clannad_PT-BR` → `0 loose Ogg voices;
  191 packed voice archives (42729 indexed); 51 NWA PCM tracks; 51 track
  mappings verified`.

Essas execuções confirmam que os decodificadores centralizados consomem os
assets originais exatamente; nenhum byte comercial foi copiado ao repositório.
