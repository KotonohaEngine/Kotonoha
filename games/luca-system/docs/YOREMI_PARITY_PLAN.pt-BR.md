# Plano de paridade com LuckSystem Yoremi

Referência: [Yoremi main](https://github.com/yoremi-trad-fr/LuckSystem-2.3.2-Yoremi-Update/tree/f537bbb690d737204da5d28257ec13e477bf4eb2), até V3.34. Base: Kotonoha dev em e63b01986f7c44f1a40d8b3e732f675784fc22fe. Auditoria inicial de código, não comprovação de compatibilidade comercial.

| Prioridade | Área | Base e trabalho no Kotonoha |
| --- | --- | --- |
| P0 | V3.21 MVT/BGMOVIE | WebM avulso de AIR funciona; falta extrair MVT arquivado e separar IDs de vídeo. Implementar extração e reprodução nativas, testar colisões e cabeçalhos inválidos. |
| P0 | V3.28 CZ2 | Decoder e edição de glifos existem; preservar comprimento original mínimo na recompressão e validar paleta e pré-carregamento. |
| P0 | V3.26 CZ3/CZ4 | Geometria estendida decodificada; falta importação/exportação PNG completa e preservação dos cabeçalhos opacos. |
| P1 | V3.25 áudio | Ogg direto e OggPak existentes; exportação em lote e conversão, nomes seguros e memória limitada. |
| P1 | V3.24/28 fontes | Métricas e edição/adição de glifos existentes; reconstrução de atlas, alias com tamanho alvo, presets de métricas e importação de charset. |
| P1 | V3.20, V3.1.9, V3.32 scripts | Realocação MESSAGE AIR e patches genéricos de tamanho fixo existem; adicionar perfis por jogo, LOG_BEGIN, saltos locais/externos, BATTLE LBEE, operandos opacos e alinhamento ímpar. |
| P2 | V3.22 Siglus | Intercâmbio e associação de traduções com relatório de ambiguidades e testes; nunca aplicar correspondência incerta silenciosamente. |
| P2 | V3.27/29/30/33/34 menus | Localização nativa de AIR, Kanon, Harmonia, LOOPERS, LBEE e LUNARiA; DLL proxy e injeção de processo não são necessárias no motor nativo. |
| P2 | V3.31 GUI e CLI anteriores | Expor ferramentas de importação/exportação na interface existente, sem duplicar Go/Wails. |
| P2 | Runtime não AIR | Perfis AIR, CartagraHD, Harmonia, Kanon, LB_EN, LOOPERS, LUNARiA, PlanetarianSG e SP; comparar instruções, recursos, menus, renderização, áudio, saves e minijogos. A referência é um editor, não uma VM completa. |

Ordem: MVT e separação de recursos; preservação CZ/fontes; ferramentas de assets; realocação de scripts por perfil; VM e menus por jogo; validação comercial. Manter C++17, VFS, SDL3, sem dados comerciais nem cópia de código sem licença verificada. Opcodes desconhecidos devem permanecer intactos e comportamentos não implementados devem ser explícitos. Testar dados sintéticos e depois dados comerciais legalmente obtidos; não declarar suporte sem testes de gameplay.

## Progresso da implementação

Implementado em código: streaming MVT e exportação individual, comprimento mínimo CZ2, substituição CZ3/CZ4 de dimensões iguais, exportação individual de áudio nativo, alias CZ2 para alvo maior (paleta exata) e inventário de opcodes por catálogo. Testes sintéticos de codecs e provider adicionados. Pendências: exportação de imagens e outros encoders, conversão de áudio em lote, reconstrução de fontes e presets de métricas, edição variável/realocação de scripts não AIR, ponte Siglus, menus localizados nativos e gameplay não AIR. Sem declaração de compatibilidade comercial.

Segundo incremento: os cinco formatos CZ aceitam substituição de dimensões iguais (imagens indexadas exigem cores exatas da paleta); exportação PNG individual/em lote via FFmpeg; extração nativa de voz/BGM/SE em lote; edição bruta de MESSAGE/LOG_BEGIN com realocação por catálogo (Air, modern, SP, Cartagra e LBEE). Esta última realoca apenas layouts documentados e rejeita ONGOTO não verificado ou destinos inválidos. Não é um decompilador ou VM completa. CI isolado de perfis adicionado. Pendências: conversão de áudio, criação completa de fontes, intercâmbio tipado de scripts, handlers por jogo, menus localizados, associação Siglus e validação comercial.

Incremento adicional: `patch-text` recebe traduções UTF-8 para layouts MESSAGE/LOG_BEGIN documentados, `font-adjust` ajusta métricas assinadas de um charset Unicode explícito (cada slot compartilhado uma vez), e `games/luca-system/tools/luca_convert_audio.py SOURCE DESTINATION --to mp3|native` converte áudio extraído individualmente ou em lote com executável FFmpeg instalado e libmp3lame/libvorbis. Ainda faltam execução completa das VMs, criação integral de fontes, intercâmbio tipado BATTLE/SELECT, menus nativos localizados, ponte Siglus e validação comercial. O conversor é uma ferramenta opcional, não uma dependência do runtime.

Incremento de fontes: `LucaPak font-create INPUT.pak INFO_SELECTOR ATLAS_SELECTOR FONT_FILE CHARSET_UTF8 OUTPUT.pak` cria mapa de glifos BMP e atlas CZ2 de alfa a partir de TTF/OTF usando geometria e paleta alvo. Rejeita glifos ausentes ou maiores que a célula, conserva os tamanhos mínimos originais e atualmente exige atlas e info no mesmo PAK. Testes de codec e mapeamento adicionados; validação da ferramenta nativa e pré-carregamento comercial ainda necessárias. Restam importação/exportação tipada BATTLE/SELECT, execução completa de opcodes por título, ponte Siglus e menus localizados; a referência não é VM completa.

## Incremento de diálogos e menus

- Leitura/edição tipada de MESSAGE, LOG_BEGIN e SELECT, e variantes textuais BATTLE 101/102/103 de LBEE (pares bilíngues reconhecidos; variantes opacas preservadas). Palavras FixedFlag ficam fora da decodificação dos operandos. O manifesto multicampo verifica origem e destino anterior antes de editar e realoca saltos documentados.
- `LucaPak text-export SCRIPT.PAK PROFILE OPCODE.txt OUTPUT.tsv`; `python3 tools/luca_siglus_bridge.py OUTPUT.tsv SIGLUS_DIR BRIDGE_DIR`; `LucaPak patch-text-file SCRIPT.PAK NEW.pak PROFILE OPCODE.txt BRIDGE_DIR/edits.tsv`. Só correspondências exatas únicas são automáticas; candidatos aproximados/duplicados/sem par exigem revisão. Alternativa conservadora, não equivalência com todas as heurísticas da referência.
- `python3 tools/luca_menu_catalog.py INPUT.json MENU_DIR --language fr` aceita também tabelas PATCHES `.py` literais e dicionários JSON planos/nativos; não executa Python importado. Use `LucaSystem --translation MENU_DIR/translation.json`; chaves conflitantes são relatadas. Título, pausa e configurações de AIR podem usar rótulos traduzidos nativos; a arte original fica quando os textos não mudam. Não recria os menus originais de outros títulos nem proxies Windows.
- CI nativo independente para runtime, ferramentas e CTest; correção da vida útil da referência de instrução em saltos entre cenários. Regressões isoladas de codecs, cenas, perfis e Siglus passaram em commits anteriores; resultado nativo completo e comercial ainda requer confirmação.

Restam: execução verificada dos opcodes não AIR e comportamentos originais de menus/minijogos, esquemas completos de scripts (variantes BATTLE desconhecidas e outros operandos opacos), equivalência com todas as heurísticas Siglus, interface integrada de ferramentas, fixtures de fontes/recursos por título e validação comercial. Não declarar percentual ou paridade completa sem esses testes. Yoremi é principalmente editor/ferramenta de tradução, não implementação completa da VM original.
