# Auditoria de paridade Kirikiroid2 e plano de implementação

**[English (US)](KIRIKIRIOID2_PARITY.md)** | Português (Brasil)

Base: Kotonoha `ae050695e3efdbc3c1727868a69b35494c1f4e58` (dev). Referência: [zeas2/Kirikiroid2](https://github.com/zeas2/Kirikiroid2/tree/master), árvore `d1c2b1259423542c893e0b65eaeb46c848848f2b`. Inventário por subsistema baseado nas árvores recursivas, STATUS/README do Kotonoha, VM parcial e APIs de coleções da referência. Não é uma prova exaustiva símbolo a símbolo. Um título alternativo não equivale ao menu original.

| Prioridade | Referência (em src/core, salvo indicação) | Base Kotonoha | Lacunas e critérios de aceite |
| --- | --- | --- | --- |
| P0 | tjs2/tjsLex.cpp, tjsInterCodeGen.cpp, tjsInterCodeExec.cpp, tjsByteCodeLoader.cpp | VM de fonte limitada; extração de constantes TJS2100 | Gramática completa, compilação, despacho de objetos, referências/closures, herança/super, propriedades, exceções, validação e execução de bytecode; testes diferenciais. |
| P0 | tjs2/tjsArray.cpp, tjsDictionary.cpp, tjsVariant.cpp, tjsNative.cpp | Arrays/dicionários parciais, valores double, stubs nativos | APIs de coleções, conversões inteiro/real/octet, igualdade estrita, despacho dinâmico e serialização; primeira etapa cobre chaves dinâmicas e mutação limitada. |
| P0 | base/ScriptMgnIntf.cpp, EventIntf.cpp, SystemIntf.cpp | Startup, blocos inline retidos, callbacks de ponteiro/teclado | Ciclo de scripts, timers, fila e cancelamento de eventos, serviços System/Scripts; testes determinísticos de ordem. |
| P0 | visual/WindowIntf.cpp, LayerIntf.cpp, LayerManager.cpp, MenuItemIntf.cpp | Window/Layer virtuais, mouse e teclado parciais, texto/retângulo/imagem | Foco, janelas modais, coordenadas, recorte, captura de entrada, visibilidade e ordem, itens de menu e assinaturas completas; fixture de menu original em script. |
| P1 | visual/BitmapIntf.cpp, LayerBitmapIntf.cpp, RenderManager.cpp, TransIntf.cpp, gl/ | TLG e renderizador SDL compartilhado; camadas KAG/transições parciais | Desenho bitmap, composição, máscaras, alpha, blend, transformações, reamostragem, páginas front/back e transições; comparação de pixels. |
| P1 | visual/FontSystem.cpp, FreeTypeFontRasterizer.cpp, PrerenderedFont.cpp, GraphicsLoaderIntf.cpp | Texto compartilhado, TLG/PIMG e imagens comuns | Métricas, glifos, fontes pré-renderizadas, carga assíncrona, gravação TLG; investigar BPG/JXR/PVR/WebP nos decodificadores existentes. |
| P1 | base/StorageIntf.cpp, BinaryStream.cpp, TextStream.cpp, XP3Archive.cpp, ZIPArchive.cpp, TARArchive.cpp, 7zArchive.cpp | Provider XP3, patches, VFS, Fetch ranges | API Storages, encoding, streams, despacho de formatos e serialização de saves; testes de dados inválidos e ranges. Sem contornar proteção de terceiros. |
| P1 | sound/WaveIntf.cpp, WaveLoopManager.cpp, WaveSegmentQueue.cpp, PhaseVocoderFilter.cpp, MIDIIntf.cpp, CDDAIntf.cpp | Áudio compartilhado e voz/BGM KAG | WaveSoundBuffer TJS, loops, fades, cues, DSP e detecção MIDI/CDDA; testes de temporização. |
| P1 | visual/VideoOvlIntf.cpp, movie/ffmpeg/KRMoviePlayer.cpp, KRMovieLayer.cpp | Infraestrutura de mídia compartilhada | API VideoOverlay, vídeo em camada, seek, sincronização A/V e callbacks; clips sintéticos. |
| P1 | src/plugins/InternalPlugins.cpp, addFont.cpp, csvParser.cpp, dirlist.cpp, saveStruct.cpp, varfile.cpp, layerExMovie.cpp, layerExPerspective.cpp, fftgraph.cpp | Solicitações de plugins registradas; PSB/E-mote parcial | Inventariar APIs públicas de cada plugin, implementar equivalentes portáveis, sem executar DLL arbitrária; erros explícitos. Revisar cada licença. |
| P2 | tjs2/tjsMath.cpp, tjsDate.cpp, tjsRegExp.cpp, tjsRandomGenerator.cpp, tjsOctPack.cpp, tjsBinarySerializer.cpp | Biblioteca nativa completa não comprovada | Implementar e testar Math, Date, RegExp, aleatoriedade, packing e serialização diferencialmente. |
| P2 | environ/Application.cpp, ConfigManager, android, cocos2d, ui, extension | Launcher Kotonoha e abstração SDL | Mapear preferências, entrada/IME, ciclo de vida, permissões, depuração, seletor e acessibilidade para serviços existentes. |
| P2 | visual/ogl, visual/ARM, sound/ARM | Renderizador e codecs compartilhados | Medir antes de otimizar; não duplicar detalhes específicos de backend. |

KAG/KAGEnv e PSB/SCN são superfícies adicionais: macros dinâmicas, variáveis, botões gráficos, transições, texto/ruby, backlog, save/restore completo e timelines E-mote. A referência é principalmente um runtime TJS nativo, não uma suíte completa de conformidade KAG.

## Ordem de implementação

1. Fixtures de conformidade TJS, diagnósticos e operações limitadas de coleções.
2. Despacho completo e execução de bytecode validado, ciclo determinístico; não confundir extração de constantes com execução.
3. Timers, Window/Layer/eventos e ponte gráfica; testar menus originais definidos em fonte.
4. Serviços portáveis de storage, áudio, vídeo e plugins por meio das abstrações existentes.
5. Fechar lacunas KAG/PSB, round-trip de saves e comparar resultados visuais/sonoros com fixtures legítimas.
6. Executar CI Linux, builds/testes Windows/macOS/iOS/Android e WASM; registrar chamadas ausentes e distinguir testes sintéticos de compatibilidade comercial.

Arquitetura: C++17; VMs em modules/vms, providers em modules/providers, formatos puros em modules/formats, renderização em games/kirikiri e lib compartilhada. Não importar shell de plataforma nem código de referência sem revisar licenças. Sem assets comerciais no Git.

## Primeira etapa implementada

Indexação dinâmica e membro ausente void de Dictionary, Dictionary.clear, redimensionamento Array.count/length, push/unshift de vários valores, shift, add, reverse e clear. Limites de 1024 chaves e 4096 elementos mantidos. Serialização, despacho completo e bytecode permanecem pendentes. Regressões sintéticas adicionadas ao KirikiriXp3Tests; build/CI completo pendente.

## Segunda etapa implementada

Índices relativos negativos limitados de Array, insert/erase/find/remove/join, comparação estrita dos tipos da VM parcial, sinal unário positivo e funções/constantes Math puras. O reconhecimento de tokens diferencia texto entre aspas de palavras-chave e pontuação. Conversões completas inteiro/real/objeto, RNG, sort/split/serialização, despacho nativo e bytecode permanecem pendentes. Regressão sintética para coleções e Math e validação de índices negativos adicionadas. CI deste commit pendente.

## Terceira etapa implementada

Objetos Timer de fonte limitados com interval/enabled e callback sem argumentos ou método associado ao objeto, atualização determinística no thread do runtime do título, agrupamento de eventos atrasados, orçamento compartilhado de instruções por atualização e teste sintético de agendamento. Capacity/mode, invalidação, argumentos de evento e despacho durante gameplay da referência ainda não implementados. CI pendente.

## Quarta etapa implementada

Atributos storage de KAG para BGM/SE, stopse pelo player compartilhado e despacho de eval exp pela VM TJS de fonte retida. Aliases file e loop explícito preservados. Transição de cenário por timer copia o destino antes de invocar o runtime. Regressão sintética de callbacks adicionada. Múltiplos buffers SE, controles de áudio completos e avaliação TJS integral continuam pendentes.

## Quinta etapa implementada

Correção dos tamanhos dos chunks TJS2100 (incluindo cabeçalhos) e tamanho exato do arquivo. Inspeção de bootstrap lê pools tipados de DATA com alinhamento, contagens de 32 bits e pares substitutos UTF-16. Pools inválidos ou excessivos são rejeitados sem resultados parciais. Regressões adicionadas. É inspeção, não execução de OBJS ou opcodes. CI pendente.

## Sexta etapa implementada

Adicionados break/continue, do-while, correção de execução de for/while, throw/try/catch de valores explícitos do script (não falhas de recursos da VM), literais Dictionary, atribuições aritméticas compostas e aliases de funções nomeadas/associadas. Tokens distinguem chaves e pontuação entre aspas. Limites de aninhamento e orçamento preservados. Casos sintéticos cobrem fluxo aninhado e isolamento do orçamento. Exceções TJS2 completas, escopo, lvalues arbitrários e bytecode continuam pendentes.

## Sétima etapa implementada

Leitor tipado e limitado DATA/OBJS do TJS2100 e execução inicial de bytecode compilado de contexto único (constantes, registradores, aritmética, comparações, saltos, acesso global/nativo limitado e chamadas diretas). Limites de instruções e operandos verificados antes do despacho. Código não suportado apresenta erro em vez de inferir cenário KAG de uma constante não utilizada. Fixture sintética executa opcodes reais e rejeita salto para operando. Não é compilador/VM geral: múltiplos contextos, funções/classes, despacho integral, fidelidade de inteiros, opcodes de exceções, propriedades e objetos nativos seguem pendentes.

## Oitava etapa implementada

Classes de fonte herdam outras classes registradas com cadeia limitada e verificação de ciclos. Métodos compartilham o mesmo objeto, definições derivadas sobrescrevem métodos herdados e super.method explícito usa a classe declarante sem redespachar para a sobrescrita. Casos sintéticos de três níveis e rejeição de ciclos adicionados. Inicialização implícita de superclasse, super nativo, expressões no corpo da classe, propriedades e classes compiladas continuam pendentes.

## Nona etapa implementada

Funções compiladas retêm o programa decodificado, vinculam receptores, registram-se no namespace global, recebem argumentos no frame TJS, retornam valores e são chamadas por fonte ou bytecode. Adicionados CALL/CALLD/NEW, CHGTHIS, opcodes de propriedades diretas/indiretas e despacho nativo pela ponte existente Window/Layer/Timer/coleções. Retenção de programas e recursão limitadas. Fixture de dois contextos verifica registro e chamada no formato do compilador. Classes/propriedades compiladas, closures léxicas, proxy de escopo implícito, argumentos expandidos e opcodes de exceções gerais permanecem pendentes.

## Décima etapa implementada

Despacho de entrada/saída/throw de exceções compiladas entre funções, destinos de handlers validados, limite de aninhamento e limpeza de faixa de registradores. Falhas de recursos e opcodes não suportados não são capturáveis pelo script. Fixture lança valor de função compilada e verifica a captura pelo chamador. Corrigida limpeza da pilha de storage em falha de leitura. Conversão geral de objetos de exceções nativas permanece pendente.
