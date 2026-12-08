# Plano de entrega progressiva para o Kotonoha

[English (US)](WEB_DELIVERY_PLAN.md) | **Português (Brasil)**

**Objetivo:** reduzir bytes transferidos, tempo até a primeira cena jogável e pausas durante a partida. Uma requisição ao CDN para buscar um intervalo ausente é desejável quando evita baixar um arquivo inteiro. Este é um plano de implementação e aceite, não uma declaração de suporte já homologado.

## Ponto de partida

O [guia Web](BUILD_WEB.pt-BR.md) descreve o caminho atual: `AssetProvider`/VFS, HTTP Range, cache IndexedDB, grafo de `preload.json` e publicação de nós pelo `Runtime`. O Service Worker cuida do shell; não deve duplicar o cache de ranges. Hoje `warmAll()` pode percorrer o restante do manifesto após o primeiro frame. Mover essa leitura para segundo plano não reduz seu custo em bytes.

## Sequência de implementação

1. **Medir antes de alterar a política.** Instrumentar demanda e especulação no `Prefetch::Scheduler` e no backend Web. Por cena, registrar bytes recebidos (inclusive cancelados), bytes especulativos usados antes da expulsão, acertos por camada, tempo até a primeira interação e p95 das esperas por assets. Medir separadamente armazenamento persistente, heap de dados decodificados e bytes estimados de texturas residentes. Usar traces sintéticos locais; não coletar escolhas de jogadores.
2. **Definir o contrato de conteúdo.** Estender `tools/web/generate_manifest.py` com esquema versionado: ID lógico, tamanho, revisão por conteúdo e, para contêineres grandes, offset, comprimento e hash por bloco. Usar o índice do provider para mapear entradas a intervalos comprimidos independentemente legíveis; se o formato exigir um bloco inteiro, declarar esse bloco como unidade mínima. Não modificar os arquivos comerciais. Resolver overlays antes de planejar. Manifestos antigos continuam legíveis por demanda; não reutilizar bytes cuja identidade não possa ser comprovada.
3. **Agendar pelo caminho da história.** A VM fornece posição e transições; o port publica uma chave estável de cena e o provider resolve IDs em intervalos. Associar leituras observadas à cena em `preload.json`; complementar com dependências conhecidas do script. Servir primeiro a demanda bloqueante, depois dependências certas da cena atual e do próximo trecho linear. Numa escolha aberta, antecipar apenas o que todas as alternativas precisam; sem grafo confiável, usar demanda. Ao escolher, carregar a rota confirmada e cancelar trabalho obsoleto sem cancelar uma leitura compartilhada em uso. Deduplicar requisições em andamento. Substituir a varredura automática de `warmAll()` por download completo somente por opção explícita, com tamanho estimado.
4. **Separar residência de conteúdo de persistência do jogo.** Bloco: ausente → em transferência → verificado → disponível → removível. Publicar no índice somente após gravar bytes e metadados de forma atômica. O contrato requer lookup, commit e expulsão; testar primeiro o adaptador existente em `lib/web/KotonohaPreloadCache.js`, sem tornar IndexedDB obrigatório para os ports. No disco, usar quota estimada, reserva para saves e LRU de assets. Na RAM, limitar buffers em voo e dados decodificados, fixando os usados por consumidores ativos. Na GPU, o renderer controla texturas por orçamento e as recria após perda de contexto. Expulsão de textura não apaga o bloco em disco. Com quota negada, continuar por demanda com memória limitada.
5. **Recuperar e atualizar.** Exigir `206`, `Content-Range`, tamanho e integridade corretos para ranges; se o servidor responder `200` a um range de arquivo grande, interromper antes de materializar o corpo. Repetir apenas blocos faltantes, com espera crescente limitada; offline, prosseguir enquanto houver dados e oferecer retomada na mesma cena quando faltar um bloco obrigatório. Pausar especulação em aba oculta, economia de dados ou rede degradada; sem sinais do navegador, iniciar com uma transferência especulativa e orçamento conservador. Fixar uma revisão do manifesto por sessão, publicar a nova atomicamente entre sessões e reaproveitar hashes idênticos. Coletar blocos órfãos só após liberar leitores antigos. Falta de cache após limpeza equivale à primeira execução.
6. **Proteger progresso.** Manter `/save` e dados globais por app fora do índice descartável. Restaurar antes de ler slots; confirmar o save na interface só após sincronização persistente bem-sucedida. Preservar a geração anterior em erro e detectar conflitos entre abas. Solicitar persistência quando disponível. O navegador não garante retenção após limpeza ou perda do aparelho: oferecer exportação/importação versionada, com integridade, validação de app e restauração em perfil limpo. Deixar visível quando o último backup externo está desatualizado. Sem cópia fora da origem não prometer recuperação permanente.

## Integração e aceite por jogo

Aplicar o contrato no motor uma vez. Executar o mesmo roteiro **para cada slug**, não apenas para um representante do grupo. A tabela indica onde obter evidência adicional:

| `games/` | Prova específica |
|---|---|
| `example` | Escolha A/B real no jogo: pré-carrega a imagem comum e depois busca somente o asset da rota escolhida; fixtures HTTP/WASM com bytes por ramo no Chromium e Firefox. |
| `amagami`, `zero-no-tsukaima`, `luca-system` | Conferir intervalos reais do provider, inclusive entrada distante no contêiner; nenhum disco inteiro em MEMFS. |
| `school-days` | Chave completa da cena; seek e retomada de mídia sem baixar todo o GPK. Usar configurações e saves descartáveis. |
| `snow-radish-vacation`, `summer-radish-vacation`, `pmail` | Conferir mudança de cena, retorno por load e cancelamento de previsões antigas. |
| `reallive`, `kirikiri`, `artemis`, `meo`, `n2system`, `ponscripter` | Mapear a posição do script a nó estável; salto dinâmico sem pista precisa continuar por demanda. |
| `doki-doki-literature-club`, `katawa-shoujo` | Ambos são excluídos do build Web em lote. Fixtures opt-in Chromium executam a VM CPython/Ren'Py compartilhada com histórias sintéticas, predição segura entre ramos e emulação de teclado/mouse/toque. Katawa também verifica a identidade do provider RPA. Scripts retail, inicialização completa dos apps, saves/entrega offline e aparelhos físicos continuam sem validação. |

### Inventário estático por port (auditoria de código)

Este inventário registra integração e evidência de fixtures, não homologação
de gameplay. O `main.cpp` de cada jogo encaminha eventos ao `Engine::Event`
compartilhado (N2System usa `activeEngine().Event`); o motor é responsável pela
tradução compartilhada de toque, ações de navegação e despacho de eventos. A
última coluna lista famílias de eventos SDL encontradas nos testes C++ daquele
port. Ausência significa apenas que a busca por tokens não encontrou fixture,
não que a entrada esteja quebrada.

| `games/` | Sobrescreve `predictiveAssets()` no runtime | Famílias de eventos nos testes do port |
|---|---|---|
| `example` | Sim | mouse, teclado |
| `amagami` | Sim | toque, mouse, teclado, controle |
| `zero-no-tsukaima` | Sim | toque, mouse, teclado, controle |
| `snow-radish-vacation` | Sim | toque, mouse, teclado, controle |
| `summer-radish-vacation` | Sim | mouse, teclado, controle |
| `meo` | Sim; reutiliza `SummerRuntime` | toque, mouse, teclado |
| `doki-doki-literature-club` | Não; possui hooks de identidade do nó | toque, mouse, teclado |
| `katawa-shoujo` | Nenhuma sobrescrita encontrada | política sintética de gestos de toque e mapeamento do confirmar do controle |
| `school-days` | Sim | toque, mouse, teclado, controle |
| `reallive` | Sim | toque, mouse, teclado, controle |
| `kirikiri` | Sim | toque, mouse, teclado (história KAG sintética) |
| `luca-system` | Sim | toque, mouse, teclado, controle |
| `pmail` | Sim | toque, mouse, teclado |
| `ponscripter` | Sim | toque, mouse, teclado |
| `n2system` | Sim | mouse, teclado, controle |
| `artemis` | Sim | toque, mouse |

MEO é uma exceção importante à busca limitada à pasta do próprio port: seu
`main.cpp` instancia `SummerRadish::SummerRuntime`, portanto a implementação
de predição de assets é compartilhada de
`games/summer-radish-vacation/src/SummerRuntime.cpp`.
`KatawaInputPolicyTest` agora envia eventos SDL sintéticos de dedo e controle
pelas políticas compartilhadas de input. Ele cobre toque discreto,
cancelamento de clique sintético após arrasto ou múltiplos dedos e o mapeamento
do confirmar do controle; não inicia o jogo completo nem comprova suporte no
navegador ou em aparelhos físicos.
O `KirikiriTouchAdvanceTest`, sem assets, agora avança uma história KAG
sintética de quatro linhas uma vez por evento de toque via Engine, confirmar
por teclado e clique esquerdo do mouse. É uma regressão nativa de input do port,
não um teste Web/navegador nem de dados retail.
A fixture nativa `PonscripterRuntime` agora despacha eventos SDL de botão direito
por `PonscripterRuntime::onEvent()` para abrir e reabrir o menu durante o jogo,
em vez de chamar diretamente o helper de clique direito da VM. O CTest
direcionado `Ponscripter.Runtime` passou no build MinGW system. Isso cobre o
caminho nativo de clique direito no menu; a fixture WASM sintética separada
cobre escolha por clique esquerdo, e nenhuma delas comprova comportamento em
aparelhos físicos.
A fixture Web KAG sintética de `glink` também seleciona sua primeira rota real
de `ChoiceQuestionScene` com teclado, mouse ou toque no Playwright Chromium. Os
três modos passaram com um GET da imagem comum, um GET da rota esquerda
selecionada, zero bytes da rota direita e o fundo comum renderizado após o
cancelamento especulativo. Isso verifica o despacho de escolhas do port no
navegador com conteúdo sintético; não valida toque físico.
A fixture Artemis agora também verifica a entrega das opções Web ao runtime
usando sondas exclusivas de autoteste. Com `masterVolume=0.37`, as execuções por
teclado, mouse e toque observaram `0.3700000047683716` no Engine e no AudioMixer
ativos. As três mantiveram um GET da imagem comum, um GET da rota esquerda
selecionada e zero bytes da rota direita. Isso comprova uma opção compartilhada
e um ramo sintético no WASM de Artemis, não todas as configurações, conteúdo
retail ou input físico.
A mesma fixture Kirikiri agora ativa sondas exclusivas de autoteste e define
`masterVolume=0.37` no formulário de opções Web. As execuções Chromium/WASM
recompiladas observaram `0.3700000047683716` no Engine e no AudioMixer ativos
nas execuções por teclado, mouse e toque. Cada execução manteve um GET da imagem
comum, um GET da rota esquerda selecionada e zero bytes da rota direita. Isso
valida uma opção compartilhada e um ramo sintético, não conteúdo retail, todas
as configurações ou input físico.
RealLive agora também tem sondas exclusivas de autoteste no próprio alvo do app.
A história WASM sintética SEEN/G00 recompilada definiu `masterVolume=0.37` pelo
formulário Web; o Engine e o AudioMixer ativos reportaram
`0.3700000047683716`. O Chromium reportou
`RealLive WASM runtime: settings loaded and master volume applied to its live
AudioMixer`. A fixture que preserva os ramos continuou fazendo um GET da imagem
comum, um GET da rota esquerda e zero bytes da rota direita. Isso verifica uma
opção no app RealLive em execução com dados sintéticos, não todas as
configurações nem conteúdo retail.

A classe base do runtime pode publicar um nó usando `nodeClockKey()` ou
`debugNode()`, mas uma sobrescrita não prova que todos os ramos tenham um grafo
completo de dependências. Da mesma forma, não encontrar uma sobrescrita de
`predictiveAssets()` não prova que não existam pistas autoradas em outro lugar;
o carregamento por demanda e o grafo compartilhado continuam disponíveis. O
inventário é uma lista de lacunas para fixtures direcionadas. O smoke test
global no Chromium e `check_port_contracts.py` não substituem testes por rota
de mouse/toque/teclado/controle em cada port. Katawa Shoujo e DDLC não fazem
parte do conjunto Web em lote; portanto, entrada e entrega preditiva no
navegador não se aplicam até que seus runtimes Web sejam empacotados.

## Estado da implementação

Implementado no motor compartilhado e em todos os alvos Web: prefetch por
ramo (cena atual mais dependências comuns a todos os sucessores), cancelamento
na troca de cena, especulação limitada e deduplicada, rejeição de resposta
`200` para um `Range`, retentativa limitada de falhas transitórias, identidade
SHA-256 por bloco com reaproveitamento seguro entre revisões, contabilidade
separada de cache/RAM e download completo do catálogo por opção explícita.
Um `preload.json` publicado bloqueia o início via HTTP e a barra conta cada
bloco obrigatório concluído. Leituras sob demanda que demoram suspendem a
partida e mostram um diálogo de carregamento; falhas de rede permitem repetir
a leitura sem avançar a cena. O Example, Artemis, PONscripter, o executor de
KAG em texto do KiriKiri, o RealLive e o executor de NSS em texto do N2System
fornecem dependências dos próprios scripts. Os formatos nativos examinam um
trecho limitado dos comandos já interpretados para antecipar fundos e sprites
avulsos. Durante uma escolha, antecipam só imagens comuns a todos os destinos
disponíveis. O RealLive
reconhece saltos diretos `goto_on` e `gosub_on` a partir do registrador da
escolha. O NSS examina os ramos indexados de `select`/`case` e só antecipa
caminhos de imagem entre aspas que apontam para arquivos avulsos. PONscripter,
KAG, RealLive e NSS atualizam a previsão conforme o cursor do script avança,
mantendo os IDs de cena. O runtime ADV3 de `SnowRadish` examina chamadas
literais de fundos e sprites até a primeira operação desconhecida e aquece
somente as faixas compactadas do índice DAT. A leitura sob demanda dessas
entradas usa a mesma faixa, sem antecipar bytes da entrada vizinha.
`SummerRadish` resolve chamadas literais de fundos e sprites pelo índice CMP
compartilhado, incluindo pacotes de patch numerados. `MEO` usa o mesmo índice
para antecipar as entradas de música indicadas nos próximos quadros antes de
uma escolha. A leitura sob demanda solicita a faixa armazenada, inclusive
para entradas compactadas. Transições desconhecidas podem usar leitura sob
demanda ou ranges autorados. O runtime SCF de `Amagami` antecipa uma chamada
literal de fundo a partir do cursor pausado do script. Para um arquivo
contíguo em uma imagem de disco com setores de 2048 bytes, o índice ARC e o
diretório do disco identificam a faixa HTTP. Setores brutos, arquivos
fragmentados e fluxo SCF não resolvido mantêm a leitura sob demanda.
`ZeroNoTsukaima` antecipa comandos de cenário e imagem no trecho linear.
Ele usa os IDs do renderizador e o índice de `SCENEDAT` ou `NORMAL` para
solicitar a faixa armazenada em uma imagem contígua de setores de 2048 bytes.
`Pmail` antecipa a próxima chamada literal de fundo ou sprite quando a VM
está pausada. Ele usa a ordem de extensões do renderizador e o índice DAT
compartilhado para resolver a mesma faixa que será lida na renderização.
`LucaSystem` antecipa chamadas literais `IMAGELOAD` no trecho linear e usa
o índice de imagens PAK compartilhado para buscar os mesmos bytes da partida.
Os demais ports ainda precisam de integração individual ou de grafos
autorados.
A exportação produz um backup
versionado `.json.gz` com verificação de integridade; a importação também aceita
os arquivos antigos `.json`.

Evidência automatizada: `node tools/web/test_preload_cache.js`,
`node tools/web/check_web_shell.js`, `python -m unittest discover -s tools/web`,
`node tools/web/web_example_smoke.js` (mouse, toque, teclado, controle emulado) e
`node tools/web/test_save_backup.js` (restauração em perfil limpo, rejeição de
backup corrompido e importação gzip) passaram. O teste de backup no Chromium
também limpa o IndexedDB durante um download integral explícito, verifica que
a fila restante para e confirma que uma nova leitura HTTP e o save sobrevivem
à recarga. `test_save_backup.js` agora também fecha o contexto persistente do
Chromium e abre um novo processo do navegador com o mesmo perfil temporário. O
teste verificou que uma faixa de asset no IndexedDB e um arquivo `/save`
sincronizado no IDBFS sobreviveram à reinicialização do processo. Isso é
evidência para um perfil Chromium neste host, não uma garantia do navegador
contra eviction, exclusão do perfil ou perda do dispositivo.
Os testes de cache cobrem pausa com aba oculta/economia de dados,
retomada online de asset ausente, retentativas
HTTP transitórias, ranges truncados e recusa de resposta integral a Range de
arquivo grande. Os testes também verificam o aborto do GET especulativo ativo e
a preservação da leitura compartilhada de gameplay.
O teste de regressão do cache IndexedDB agora simula uma atualização de asset na
mesma URL e com o mesmo tamanho em bytes, mas SHA-256 diferente no manifesto. Ele
verifica que a nova revisão do manifesto busca e retorna os bytes novos em vez de
reutilizar o asset antigo em cache. `node tools/web/test_preload_cache.js`
passou, incluindo essa verificação de revisão e os casos existentes de retomada
de download interrompido e quota/LRU. Isso depende de hashes no manifesto para
distinguir atualizações de mesmo tamanho; manifestos sem hashes de conteúdo não
oferecem essa garantia.
O `KotonohaWebSelfTest` recompilado também passou no Chromium com toques reais
do navegador nos quatro cantos do canvas; o SDL reportou as coordenadas
normalizadas `(0.0026, 0.0012)`, `(0.9974, 0.0012)`, `(0.0026, 0.9988)` e
`(0.9974, 0.9988)`. Quatro cliques do mouse nos mesmos cantos foram mapeados
para os limites semiabertos SDL `[0, 1)`. A entrega pelo teclado e a rotação da
viewport de retrato para paisagem em dispositivo móvel também passaram nessa
execução com `devicePixelRatio=3` emulado. Isso valida o adaptador compartilhado
de input Web no alvo sintético, não os controles específicos de cada jogo nem
hardware físico de toque.
Na execução atual do `KotonohaWebSelfTest` Emscripten para Windows, também
passaram no Chromium as fixtures locais de vídeo/áudio, verificações de PWA e
manifesto obrigatório, bloqueio de preload diante de range falho/atrasado,
retentativa sob demanda, save/reload via IDBFS, retomada de download completo
interrompido e leitura offline, além de cantos touch/mouse, teclado, resize
móvel e snapshot de recursos (`RESULT PASS`). A matriz opcional de codecs e
fallback de mídia ficou desativada. Isso continua sendo cobertura sintética no
Chromium, não homologação por jogo ou aparelho físico.
`node tools/web/web_story_prefetch.js <Wasm-output-directory>` passou no
Chromium para `ArtemisGame`, `Kirikiri`, `PonscripterGame`, `RealLive` e
`N2SystemGame` com histórias sintéticas e respostas HTTP Range interceptadas.
Cada execução fez um GET para a imagem comum, um para a rota escolhida e
transferiu zero bytes para a outra. A imagem comum é renderizada após o
cancelamento especulativo, com o mesmo GET atendendo à leitura sob demanda do
jogo. O RealLive usa bytecode SEEN e imagens G00 avulsas, mantendo o ID `0`.
O N2System usa NSS em texto com caminhos de imagem literais, mantendo
`n2 | chapter main`.
A matriz sintética completa de prefetch de histórias foi repetida no Chromium
com os outputs Emscripten atuais do Windows: passaram os 13 ports com fixture
(`ArtemisGame`, `PonscripterGame`, `Kirikiri`, `RealLive`, `N2SystemGame`,
`Amagami`, `ZeroNoTsukaima`, `SnowRadish`, `Pmail`, `SummerRadish`, `MEO`,
`LucaSystem` e `SchoolDays`). Nas fixtures indexadas, a entrada solicitada foi
buscada uma vez e os bytes de entradas vizinhas foram zero; as fixtures com
ramificações também não buscaram a rota não escolhida. Isso é cobertura
sintética no Chromium, não certificação dos 16 aplicativos, de conteúdo retail
real ou de outros navegadores.
A mesma matriz de 13 histórias também passou no Playwright Firefox 159. Ambos
os harnesses selecionam o motor com
`KOTONOHA_WEB_BROWSER=chromium|firefox|webkit`:

```powershell
$env:KOTONOHA_WEB_BROWSER = 'firefox'
node tools/web/web_story_prefetch.js <Wasm-output-directory> 8777 ArtemisGame
node tools/web/web_selftest.js <Wasm-self-test-output> 8766
```

O autoteste completo do Firefox 159 agora passa (`RESULT PASS`), incluindo PWA,
preload obrigatório, repetição após interrupção da leitura sob demanda,
recarregamento de save, download offline e input móvel. Após as navegações
repetidas da fixture, o Firefox pode informar `registration.active === null`
enquanto `navigator.serviceWorker.controller` está presente; o harness agora
aceita o worker controlador como evidência de um PWA ativo no escopo, e o
cache do runtime envia mensagem a esse controller quando disponível. O
Playwright WebKit 27.2 neste host Windows expõe WebGL, mas não `AudioContext`
nem `webkitAudioContext`; por isso o runtime falha na inicialização de áudio SDL
antes do prefetch. WebKit continua sendo uma lacuna de compatibilidade da
automação/navegador, não uma validação completa bem-sucedida.
Feche essa lacuna executando a fixture em um ambiente Safari/WebKit que exponha
Web Audio e registrando sistema, navegador e aparelho. Auditoria do ambiente:
este host é Windows 11 Pro, não há Safari nem `idevice_id` disponível, e
`adb devices -l` não lista aparelhos Android conectados. Nenhum resultado de
aparelho físico ou Safari/WebKit com áudio é alegado.
Agora os nós sucessores da caverna e da montanha no Example compartilham
`example/route-shared.bmp` e têm imagens distintas de personagem. O teste
nativo `Kotonoha.Runtime` confirma que o grafo real de `DemoGame` prevê somente
a imagem comum antes da escolha e, depois dela, a imagem da rota selecionada.
A fixture Playwright Chromium passou contra a saída HTTP de `Kotonoha.wasm`
recém-recompilado, percorrendo a história real do Example com eventos
SDL de teclado e selecionando a primeira opção de `ChoiceQuestionScene` com um
evento real de mouse ou toque no navegador. Repita a rota por toque com
`$env:KOTONOHA_WEB_STORY_INPUT='touch'; node tools/web/web_story_prefetch.js <Wasm-output-directory> 8907 Kotonoha`.
As duas entradas passaram. No nó real `example | node 10`, a VM previu somente
a imagem compartilhada. O servidor observou um GET de 246 bytes para a imagem
comum, depois um GET de 246 bytes para a imagem da caverna após escolher a rota,
e zero bytes exclusivos da montanha. A consulta do manifesto HTTP retornou
`manifestIndexed: true, remoteAsset: 1`. Isso revelou e corrigiu uma
inconsistência do provider: `FileSystemAssetProvider::containsAsset()` aceitava
IDs relativos pelo fallback remoto, mas `readAsset()` só lia IDs de fallback
prefixados com `game-assets/`; agora lê ambas as formas. O build usou
Emscripten 7.0.1, e `check_wasm_asyncify.py` passou para o artefato recompilado.
A fixture sintética de ramificação do Artemis também aceita selecionar a
escolha real do navegador com `KOTONOHA_WEB_STORY_INPUT=mouse|touch`. As duas
execuções Chromium passaram com um GET da imagem comum, um GET da rota esquerda
selecionada e zero bytes da rota direita. O teste por mouse revelou um escopo
obsoleto do ID do elemento de UI (`/artemis-choice/...` em vez de
`/artemis-gameplay/artemis-choice/...`), corrigido em `ArtemisRuntime`. Uma
execução Chromium adicional por teclado passou com as mesmas contagens de
transferência. Os três modos de input agora têm cobertura explícita para essa
ramificação sintética, não para conteúdo retail nem aparelhos físicos.
A fixture sintética `select` do Ponscripter agora também define
`masterVolume=0.37` no formulário Web e consulta o Engine e o AudioMixer ativos
do app. As execuções Chromium por teclado, mouse e toque observaram
`0.3700000047683716` em ambos. Cada uma selecionou a rota esquerda com um GET da
imagem comum, um GET da rota esquerda e zero bytes da rota direita. Isso cobre
uma opção e uma história sintética, não todas as configurações do Ponscripter
nem conteúdo retail/dispositivos físicos. A mesma fixture também passou no
viewport móvel emulado de 390x844 do Playwright com teclado, mouse e toque. Os
três modos selecionaram a mesma rota, mantiveram `masterVolume=0.37` aplicado e
buscaram uma imagem comum mais uma imagem da rota escolhida, com zero bytes da
rota não selecionada. Isso verifica o mapeamento de coordenadas CSS/canvas em um
viewport retrato, não navegadores móveis físicos.
Com `KOTONOHA_WEB_FAIL_SELECTED_ROUTE_ONCE=1`, a execução com toque móvel
emulado também injetou HTTP 503 na imagem da rota selecionada. A nova tentativa
limitada da demanda buscou a imagem com sucesso, continuou a história escolhida
e manteve zero bytes da rota não selecionada. Isso cobre uma recuperação
sintética de erro transitório, não uma interrupção prolongada nem perda de
pacotes.
A fixture NSS sintética do N2System agora abre seu `ChoiceQuestionScene` após
a pausa inicial do diálogo e seleciona a primeira rota por teclado, mouse ou
toque no navegador. As três execuções Chromium passaram: um GET da imagem comum,
um GET da rota esquerda e zero bytes da rota direita; o fundo compartilhado foi
renderizado após o cancelamento especulativo. Isso acrescenta cobertura do
componente comum de escolhas no navegador, não de hardware físico de toque.
A N2System agora tem sondas de configurações exclusivas de autoteste que
consultam seu `activeEngine()` selecionado (incluindo o despacho entre runtime
NSS/Nitro). Na fixture NSS/WASM recompilada, o formulário de opções Web definiu
`masterVolume=0.37`; o Engine e o AudioMixer ativos reportaram
`0.3700000047683716`. O Chromium reportou
`N2SystemGame WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. Teclado, mouse e toque selecionaram o primeiro ramo sintético,
mantendo um GET da imagem comum, um GET da rota esquerda e zero bytes da rota
direita. Isso testa uma opção e o caminho do app NSS, não o runtime Nitro
separadamente, todas as opções, conteúdo retail ou input físico.
O caminho de escolhas do título Nitro tinha uma lacuna de input independente:
o runtime aceitava navegação/confirmação pelo teclado, mas ignorava eventos de
ponteiro. `NitroTitleInput.hpp` agora mapeia coordenadas de clique esquerdo já
convertidas pelo Engine e coordenadas normalizadas de toque SDL para as mesmas
caixas de escolha em 800x600; clique direito e limites externos/half-open não
selecionam. O novo CTest sintético MinGW
`Kotonoha.N2System.NitroTitleInput` passou (1/1), cobrindo as duas escolhas e
inputs rejeitados. É uma regressão nativa do helper, ainda não uma fixture WASM
Nitro, teste de navegador ou validação em dispositivo físico.
A rota Nitro agora também tem sua própria fixture sintética WASM/Chromium. Ela
gera um PAK v3 em memória com um título NPS e uma imagem pequenos e exercita o
despacho real app/provider/runtime do N2System. Com o formulário de opções Web
definindo `masterVolume=0.37`, as sondas do Engine e AudioMixer ativos do runtime
Nitro retornaram `0.3700000047683716`. As execuções por teclado, mouse e toque
aguardaram o estado de escolha do runtime e observaram seu contador de seleção
avançar exatamente uma vez. Isso verifica o caminho Nitro sintético e uma opção
/ seleção de input, não comportamento com PAK retail, todas as opções, prefetch
do jogo completo ou dispositivos físicos. O provider Nitro agora mantém o
cabeçalho/TOC e busca apenas as faixas das entradas solicitadas pelo VFS. O
runtime NPS publica a faixa do próximo background em fluxo linear, mas interrompe
a previsão em escolhas, markers e scripts externos. A fixture WASM sintética
observou a previsão da faixa `610-641` antes da busca do background. Notificações
repetidas do cursor com a mesma dica agora preservam essa requisição; quando a
dica muda, o cancelamento espera um turno para permitir a adesão da leitura por
demanda. As execuções por teclado, mouse e toque fizeram cinco requisições de
faixa e transferiram 642 bytes de um PAK de 2.098.440 bytes; a faixa prevista de
32 bytes foi requisitada uma única vez e reutilizada pela demanda. A entrada
determinística não selecionada de 2 MiB continuou sem ser buscada. Isso demonstra
coalescência neste caminho sintético do runtime, não comportamento geral de
latência nem de arquivos retail. O teste nativo
`Kotonoha.NitroPak` também verifica que o mount não lê payload e que a leitura de
uma entrada busca somente seus bytes armazenados. Essa contagem sintética não
comprova o pico de memória nem o comportamento de rede com arquivos retail
grandes.
Com `KOTONOHA_WEB_NITRO_FAIL_PREDICTION_ONCE=1`, o Chromium retornou HTTP 503
para a faixa especulativa do background; a demanda posterior tentou essa faixa
novamente e a história chegou à escolha. A resposta com falha não transferiu
bytes de corpo, e a transferência bem-sucedida permaneceu em 642 bytes. Isso
valida a recuperação após um erro sintético do servidor, não operação offline
prolongada nem expulsão de dados pelo armazenamento do navegador.
A mesma fixture do nó real também passou no Playwright Firefox, além do
Chromium.
KatawaShoujo compila como alvo Emscripten e monta a origem `/game-assets`
indexada pelo manifest através do VFS compartilhado. A integração Ren'Py usa
CPython 3.14 estático com stdlib ZIP pré-carregada; fixtures opt-in de CPython e
história sintética da VM passam no Chromium. Mantenha threads Web e carregamento
dinâmico de extensões desativados até validação separada. Essas evidências não
comprovam gameplay Ren'Py retail nem inicialização completa do app. Referências:
[README CPython Emscripten](https://github.com/python/cpython/blob/main/Platforms/emscripten/README.md)
e [PEP 776](https://peps.python.org/pep-0776/).
O primeiro archive estático CPython 3.14 para Emscripten e o ZIP da stdlib estão
stageados. O post-link original de KatawaShoujo falhava no Binaryen Asyncify com
`Asyncify does not yet support non-number types, like references`. Remover
`emscripten_trampoline*.o` não resolveu, mas retirar `emscripten_syscalls.o` de
um archive temporário fez o link de KatawaShoujo passar. Esse objeto implementa
`fd_read`/`poll` WASI assíncronos usando `__externref_t`. O script de staging
agora exclui esse objeto somente do archive copiado (o archive de build upstream
permanece intacto), mantendo disponíveis as implementações de syscall da libc
Emscripten. O archive stageado não contém `emscripten_syscalls.o`, e o archive
upstream continua contendo. O WASM recompilado de KatawaShoujo passa
`check_wasm_asyncify.py`. O comportamento de syscall assíncrono removido ainda
precisa de teste explícito.
O alvo opt-in `DdlcPythonWasmSelfTest` agora executa sem assets do jogo e
verifica imports CPython 3.14 (`copy`, `hashlib`, `math`, `random`, `zlib`) e
avaliação básica no Chromium. O `zipimport` do CPython usa `_io.open_code`, que
falhava com `OSError: [Errno 28] Invalid argument` no caminho Emscripten
pré-carregado, embora o stdio C conseguisse abrir o mesmo archive. O Engine
agora instala um hook de abertura de código exclusivo para Emscripten, que abre
o caminho UTF-8 com libc e envolve o descritor via `PyFile_FromFd`. O CPython
então chegou à ponte Ren'Py; expor o módulo `zlib` disponível e aumentar a
pilha C de 64 KiB (padrão Emscripten) para 1 MiB permitiu a fixture passar no
navegador: `DdlcPythonWasmSelfTest: CPython 3.14 and stdlib OK`. Ela cobre
`copy`, `hashlib`, `math`, `random`, `zlib` e avaliação básica. O link WASM
opt-in agora usa pilha nativa de 1 MiB, separada da pilha Asyncify de 1 MiB. O
Os dois ports Ren'Py agora têm fixtures sintéticas opt-in no Chromium. A fixture
DDLC executa um `.rpyc` gerado pela `Assets`, `Script`, ponte Python e VM; a
variante Katawa também verifica `DdlcAssets::isKatawa()` e o label `start`
carregado. Ambas criam imagens sintéticas comum/esquerda/direita e verificam
que a escolha visível prevê somente `images/shared.png`. Playwright enviou
quatro inputs por modo: teclado (`Space`), clique do mouse e toque em viewport
móvel emulada. Os três modos passaram nos dois alvos. Isso verifica predição da
VM e despacho de input com assets sintéticos, não bytes de rede, decodificação
das imagens, scripts retail, APIs Ren'Py completas, inicialização completa do
app ou aparelhos físicos. O comportamento de syscall assíncrono removido também
continua sem validação.
Com um DAT sintético, o teste do cache no Chromium solicitou apenas
`Range: bytes=5-10`. A leitura sob demanda sobreviveu ao cancelamento da
pré-carga e as entradas vizinhas não foram gravadas no IndexedDB. A fixture
Wasm de `SnowRadish` também passou: fez um único GET de `GRAPHIC.DAT` em
`bytes=0-16`, transferiu zero bytes da imagem vizinha e renderizou o fundo
após o cancelamento especulativo.
O mesmo teste no Chromium passou com pacotes CMP sintéticos para
`SummerRadish` e `MEO`. `SummerRadish` buscou `PACK/GRAPHIC001.CMP` em
`bytes=0-60` e renderizou o fundo; `MEO` buscou `PACKS/SOUND.CMP` em
`bytes=0-1660` e entregou os bytes da música à leitura do jogo. Cada um fez um
GET para a entrada prevista, transferiu zero bytes da entrada vizinha e
concluiu a leitura sob demanda após o cancelamento especulativo. Os IDs do
grafo continuaram `START` e `A-00.XML`.
Para `SummerRadish`, teclado, mouse e toque no Chromium pularam cada um o
`WAITTIME` pulável da fixture e concluíram a leitura sob demanda; todas as
execuções solicitaram `PACK/GRAPHIC001.CMP` uma vez em `bytes=0-60`,
transferiram zero bytes da entrada vizinha e renderizaram o fundo comum após o
cancelamento. É input emulado no navegador com história sintética, não validação
de toque físico.
A fixture de `Amagami` serviu uma ISO sintética de setores de 2048 bytes
como `Amagami.bin`. Fez um único GET em `bytes=3784704-3785023`, transferiu
zero bytes da entrada ARC vizinha e renderizou o fundo após o cancelamento
especulativo. O cenário manteve o ID de grafo `PREFETCH`.
Entradas por teclado, mouse e toque no Chromium também concluíram cada uma a
leitura sob demanda da fixture; isso exercita o envio de input à história WASM
em execução, não a seleção de uma escolha de rota.
As mesmas três entradas passaram novamente no viewport retrato emulado de
390x844 do Playwright. Cada execução continuou buscando apenas a mesma faixa ISO
de 320 bytes e renderizou o fundo. Isso ainda é emulação no navegador e cobertura
de leitura sob demanda, não teste de escolha de rota nem de aparelho físico.
A fixture de `ZeroNoTsukaima` usou um disco Concerto sintético e manteve o ID
de grafo `0005.KS`. O Chromium fez um único GET de `ZeroNoTsukaima.bin` em
`bytes=2144256-2144575`, transferiu zero bytes da entrada vizinha de
`SCENEDAT` e renderizou o fundo após o cancelamento especulativo. Teclado,
mouse e toque avançaram cada um a leitura sob demanda da história sintética; o
mesmo GET de intervalo único e zero bytes da entrada vizinha ocorreram nos três
modos.
As mesmas execuções por teclado, mouse e toque passaram novamente no viewport
retrato emulado de 390x844 do Playwright. Cada uma buscou somente a faixa de 320
bytes de `0005.KS` e renderizou o fundo. Isso verifica o envio de input no layout
móvel para a leitura sob demanda sintética, não hardware físico nem escolha de
rota.
A fixture de `Pmail` usou pacotes DAT sintéticos e manteve o formato de ID
de grafo `start.obj | pc=…`. O Chromium fez um único GET de `GRAPHIC.DAT`
em `bytes=0-16`, transferiu zero bytes da entrada vizinha e renderizou o
fundo após o cancelamento especulativo. Teclado, mouse e toque concluíram a
mesma leitura sob demanda, mantendo um GET e zero bytes da entrada vizinha.
A mesma fixture Pmail passou com os três inputs no viewport retrato emulado de
390x844 do Playwright. Cada execução continuou buscando somente os bytes `0-16`
de `GRAPHIC.DAT` e renderizou o fundo. Isso verifica o envio de input no layout
móvel para uma leitura DAT sintética, não escolha de rota nem hardware físico.
A fixture de `LucaSystem` usou PAKs sintéticos e manteve
`luca_system | scenario synthetic @1`. O Chromium fez um único GET de
`IMAGE.PAK` em `bytes=56-327`, transferiu zero bytes da entrada vizinha e
renderizou o fundo após o cancelamento especulativo. Teclado, mouse e toque
avançaram cada um a espera sintética até a leitura sob demanda; todos mantiveram
um único GET de faixa e zero bytes da entrada vizinha.
A fixture de `SchoolDays` gerou 29 GPKs sintéticos atrás de uma rota KTRF e de
uma cena ORS sintética. O Chromium fez um único GET de `Packs/Event00.GPK` em
`bytes=0-245`, transferiu zero bytes da entrada vizinha do arquivo e
renderizou o fundo após o cancelamento especulativo. O port publica a faixa
prevista a partir do evento autorado `CREATE_BG`, e o salto de QA `--node` roda
depois da entrega do splash para a cena permanecer em gameplay.
O autoteste do navegador
acrescenta `REQUIRED_PRELOAD` (bloco com falha e bloco atrasado mantêm o início
bloqueado; a barra mostra 50%) e `DEMAND_RETRY` (overlay, quadro suspenso,
tentativa e leitura retomada). Com `KOTONOHA_WEB_SMOKE_WEBGL=1`, o Example
recupera o texto e avança com um clique após perda e restauração forçadas do
contexto.
`node tools/web/test_preload_cache.js` agora também isola um HTTP 503 transitório
durante uma faixa obrigatória de inicialização: a promise de preload falha, os
bytes incompletos permanecem ilegíveis e uma segunda tentativa do preload
conclui usando o mesmo manifest. É uma fixture determinística de cache/HTTP; o
Chromium testa separadamente o bloqueio real de inicialização WASM, e nenhum dos
testes implica disponibilidade offline permanente.
O autoteste Chromium aceita `KOTONOHA_WEB_SELFTEST_QUOTA_BYTES` para aplicar
uma quota por origem via CDP. Com 1 MiB, passam o bloqueio do preload, a
retentativa sob demanda, a sincronização/recarga do save e o download offline;
o cache restrito expulsa ranges e os recupera com quatro GETs adicionais. Com
512 KiB, o teste registra `QuotaExceededError` ao sincronizar saves via IDBFS;
esse perfil é documentado como falha de capacidade de armazenamento, não como
garantia de saves permanentes. Reproduza e verifique que a falha fica visível
(sem tratar o save não sincronizado como durável) com
`KOTONOHA_WEB_SELFTEST_QUOTA_BYTES=524288` e
`KOTONOHA_WEB_SELFTEST_SAVE_QUOTA_ONLY=1`; o Chromium informa
`SAVE_QUOTA_FAILURE confirmed; persistence not claimed`. O caminho de quota
reduzida também exporta o save em memória apesar da falha do IDBFS, descompacta
e analisa o arquivo tar baixado e verifica os bytes do save; o Chromium informa
`SAVE_QUOTA_BACKUP exported unsynced save bytes=56`. A interface identifica
isso como backup apenas da memória e não sugere que a persistência no navegador
foi recuperada.
O autoteste imprime `RESOURCE_SNAPSHOT` com o tamanho atual da memória linear
Wasm, contadores do heap JS do Chromium (quando expostos),
`navigator.deviceMemory`, uso/quota de `navigator.storage.estimate()` e
dimensões do canvas com uma estimativa de superfície RGBA. São observáveis
separados: a estimativa do canvas não é o uso total de GPU, e estimativas de
heap/armazenamento do navegador não representam a memória total do aparelho.
São diagnósticos pontuais, não limites para dispositivos-alvo.
O override de quota do CDP aparece separadamente em
`CHROMIUM_STORAGE_QUOTA`; `estimate().quota` do Chromium ainda pode mostrar
uma estimativa de origem muito maior e não deve ser interpretada como o limite
efetivo do teste.

O build Emscripten sucede para os 14 alvos Web, com verificações Asyncify. O
`node tools/web/web_selftest.js` padrão passa nos testes de Range, recarga de
saves, PWA, toque, teclado e redimensionamento móvel. A página móvel emulada
agora toca o centro e os dois cantos próximos às bordas do canvas, verifica que
as coordenadas de dedo SDL ficam nos limites normalizados half-open `[0, 1)` e
depois exercita teclado e redimensionamento para paisagem. Isso continua sendo
emulação do navegador, não validação em aparelho físico.
`node tools/web/test_generated_launch_schemas.js out/build/wasm-vcpkg/outputs
8926` reportou esquemas de inicialização gerados para os 16 ports conhecidos,
incluindo configurações compartilhadas do Engine e a opção própria de School
Days. O teste Chromium exibiu as opções do navegador do Example, alterou volume
principal, A/B do controle e cor do texto VN e confirmou que os três valores
persistiram após recarregar. O teste agora também seleciona assets HTTP e
intercepta a liberação da dependência de inicialização do shell: antes de
`main()`, `Module.arguments` contém `--config /save/settings.json`, e o arquivo
contém volume, controle e cor VN salvos. Isso prova o envio das configurações do
Example à inicialização, não que cada port consome corretamente todas as
configurações compartilhadas em seu runtime.
O mesmo teste Chromium agora seleciona `lxh=on` no formulário gerado de School
Days e captura `--lxh` em `Module.arguments` imediatamente antes de `main()`.
Ele também altera o controle de volume compartilhado e verifica
`masterVolume=0.3` no `settings.json` gerado por School Days nesse limite. Isso
amplia a cobertura da entrega pelo shell até antes de `main()` para uma
configuração compartilhada em um segundo port. O consumo pelo runtime é
verificado separadamente abaixo; isso ainda não comprova que o conteúdo retail
LxH foi montado ou jogado.
O teste nativo `KotonohaInfrastructureTests` agora cria antes da construção do
Engine o mesmo formato de configurações e verifica que `masterVolume=0.4` chega
a `Engine::GetSettings()` e ao `AudioMixer` ativo, além de carregar a troca do
controle e a cor do texto VN. O executável recompilado passou quando iniciado
no diretório `bin` do build (`Settings, logs, window/input and upscaler checks
passed`). Em conjunto, esses testes verificam separadamente o envio do arquivo
pré-`main` pelo shell e o consumo pelo Engine. O build WASM do Example, somente
com `KOTONOHA_WEB_SELFTEST`, agora exporta sondas de teste para a configuração do
Engine ativo e o ganho master do AudioMixer. O teste de schemas no Chromium
observou ambos como `0.4` depois do início de `main()` e reportou
`Example WASM runtime: settings loaded and master volume applied to its live
AudioMixer`. Isso verifica o runtime real do Engine Example em WASM, mas não
todos os runtimes de ports nem todas as configurações compartilhadas; as sondas
não entram em builds normais.
A mesma sonda exclusiva de autoteste também é habilitada para School Days. Sua
fixture Chromium com GPK/KTRF sintéticos alterou o volume gerado pela web para
`0.37`, deixou o shell gravar no caminho de configurações do schema e consultou
o Engine e o AudioMixer ativos depois da inicialização. Ambos retornaram
`0.3700000047683716`; passou
`SchoolDays WASM runtime: settings loaded and master volume applied to its live
AudioMixer`. A fixture da história manteve a entrega seletiva (um GET de faixa
de `Packs/Event00.GPK` e zero bytes da entrada vizinha). Isso cobre uma rota
sintética e uma configuração, não conteúdo retail nem todas as opções de School
Days. Os contextos dos patches do overlay para SDL 3.4.16 foram ajustados para
essa versão-fonte; o vcpkg recompilou SDL3 e o alvo WASM de School Days com
sucesso.
LucaSystem agora tem as mesmas sondas, compiladas apenas com
`KOTONOHA_WEB_SELFTEST`. No alvo WASM recompilado, a história Chromium com PAKs
sintéticos alterou o volume gerado pela Web para `0.37`; o Engine e o AudioMixer
ativos retornaram `0.3700000047683716`. A execução reportou
`LucaSystem WASM runtime: settings loaded and master volume applied to its live
AudioMixer` e manteve o prefetch seletivo (um GET de faixa de `IMAGE.PAK` em
`bytes=56-327`, zero bytes da entrada vizinha e fundo renderizado). Isso verifica
uma configuração compartilhada em um terceiro port em execução com assets
sintéticos, não todas as configurações de LucaSystem nem gameplay retail.
Pmail também passou pela mesma verificação opt-in de configurações no alvo WASM
recompilado com assets DAT sintéticos: o controle de volume da Web definiu `0.37`
e o Engine e o AudioMixer ativos retornaram `0.3700000047683716`. O Chromium
reportou `Pmail WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. A fixture da história também passou na entrega seletiva de
`GRAPHIC.DAT` (`bytes=0-16`, um GET, zero bytes da entrada vizinha e fundo
renderizado após cancelamento). Isso cobre uma configuração compartilhada e
demanda acionada por teclado em um quinto port, incluindo Example, não todas as
configurações nem conteúdo retail.
A mesma história sintética de Pmail foi executada depois com mouse e toque reais
do Playwright (`KOTONOHA_WEB_STORY_INPUT=mouse|touch`); ambos alcançaram a leitura
sob demanda e passaram com um GET de faixa de `GRAPHIC.DAT` (`bytes=0-16`) e
zero bytes da entrada vizinha. Junto com a execução por teclado acima, os três
modos de input do navegador estão cobertos para esta cena sintética de Pmail,
não para todas as cenas de Pmail ou hardware físico.
Zero no Tsukaima agora tem as mesmas sondas de autoteste do Engine e do
AudioMixer. A fixture WASM recompilada com disco sintético alterou o volume da
Web para `0.37`; ambos os valores ativos foram `0.3700000047683716`. O Chromium
reportou `ZeroNoTsukaima WASM runtime: settings loaded and master volume applied
to its live AudioMixer`. A história também passou no prefetch seletivo
(`ZeroNoTsukaima.bin`, faixa `bytes=2144256-2144575`, um GET, zero bytes da
entrada vizinha). Isso comprova uma configuração compartilhada em runtime Zero
sintético, não todas as opções nem gameplay retail. A fixture da
história também passou com teclado, mouse e toque; cada modo acionou a leitura
sob demanda com um GET de faixa e zero bytes da entrada vizinha. São resultados
de cena sintética, não cobertura de input físico ou do jogo completo.
Amagami agora tem sondas equivalentes de runtime, exclusivas de autoteste. Na
fixture WASM recompilada com ISO cozido sintético, a opção Web `masterVolume=0.37`
chegou ao Engine e ao AudioMixer ativos (`0.3700000047683716`). O Chromium
reportou `Amagami WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. Teclado, mouse e toque também acionaram demanda por exatamente
uma faixa de `Amagami.bin` (`bytes=3784704-3785023`), com zero bytes da entrada
vizinha. Isso cobre uma opção e um cenário sintético, não gameplay retail nem
input em aparelho físico.
Snow Radish também passou na sonda opt-in de configurações no alvo WASM
recompilado com assets DAT sintéticos: o formulário Web gravou
`masterVolume=0.37`, e o Engine e o AudioMixer ativos reportaram
`0.3700000047683716`. O Chromium reportou
`SnowRadish WASM runtime: settings loaded and master volume applied to its live
AudioMixer`; a fixture manteve a entrega seletiva (`GRAPHIC.DAT`, um GET de
`bytes=0-16`, zero bytes da entrada vizinha e fundo renderizado). Isso cobre uma
configuração compartilhada em um caminho sintético de inicialização/história,
não todas as opções nem conteúdo retail.
Summer Radish, que reutiliza a mesma implementação de runtime que MEO, também
passou na sonda opt-in de configurações no alvo WASM recompilado. Com assets CMP
sintéticos, o formulário Web gravou `masterVolume=0.37`, observado como
`0.3700000047683716` tanto no Engine quanto no AudioMixer em execução. O Chromium
reportou `SummerRadish WASM runtime: settings loaded and master volume applied to
its live AudioMixer`; a fixture da história buscou uma faixa de
`PACK/GRAPHIC001.CMP` (`bytes=0-60`), zero bytes da entrada vizinha e renderizou
o fundo. Isso adiciona evidência de configurações para a implementação
compartilhada Summer/MEO, mas não validou por si só a integração do app MEO.
MEO agora tem sondas próprias de autoteste e execução no Chromium. Sua história
WASM recompilada com CMP sintético definiu `masterVolume=0.37` pelo formulário
Web; o Engine e o AudioMixer ativos do MEO retornaram `0.3700000047683716`. A
fixture então buscou uma faixa de `PACKS/SOUND.CMP` (`bytes=0-1660`, zero bytes
da entrada vizinha) e entregou BGM após o cancelamento especulativo. Isso
verifica diretamente a integração do app MEO para uma opção compartilhada e um
asset de áudio sintético, não todas as configurações do MEO nem gameplay
retail/offline.
Execução de aceitação neste host Windows (Chromium headless, artefato WASM
existente `KotonohaWebSelfTest`): `REQUIRED_PRELOAD passed: blocked on failed
and delayed ranges`, `DEMAND_RETRY passed: paused, retried, resumed`,
`OFFLINE_DOWNLOAD passed: interrupted 1 MiB+ file retried only its missing final
range, then survived reload and was readable offline` e `RESULT PASS`. A fixture
baixou um arquivo sintético de mais de 1 MiB em duas faixas HTTP, falhou uma vez
na segunda com HTTP 503 e verificou que a retomada não buscou novamente a
primeira faixa nem o arquivo pequeno já armazenado. Após recarregar, as duas
faixas foram lidas separadamente com o navegador offline. Isso demonstra
retomada multifaixa e persistência de uma fixture em um perfil Chromium, não
retenção permanente nem offline do jogo inteiro. `RESOURCE_SNAPSHOT` reportou
heap Wasm de 128 MiB, 81,4 MB de heap JS usado, `navigator.deviceMemory=32` GiB,
uso/quota estimada de armazenamento de 56.516.711 / 10.793.934.951 bytes e
canvas 1280x720 (estimativa de superfície RGBA de 3.686.400 bytes). São
diagnósticos deste host, não limites para dispositivos móveis nem orçamento de
GPU.
`KOTONOHA_WEB_SELFTEST_MEDIA_ONLY=1` com
`KOTONOHA_WEB_SELFTEST_MEDIA_INIT_FAIL=1` e a matriz opcional
`KOTONOHA_WEB_SELFTEST_MEDIA_FALLBACK=1` passam no Chromium headless.
O fallback mantém o buffer temporário de 64 KiB fora da pilha nativa do Wasm,
preservando o streaming de fontes que permitem voltar ao início e o tamanho
da pilha Asyncify. A matriz também força a recusa de autoplay com e sem som:
a pausa inesperada expira, o FFmpeg renderiza um quadro e o bloqueio de
reprodução do navegador é liberado. Pausas explícitas continuam sem esse
limite de tempo.
Com um arquivo sintético em `KOTONOHA_WEB_TEST_MPEG`, também passam a
reprodução direta de MPEG e a reprodução do WebM alternativo.

Os providers Web usam um orçamento flexível de 64 MiB para a residência
estimada de texturas base. Após apresentar um quadro, o motor expulsa as
texturas menos recentes que não foram consultadas naquele quadro nem retidas
por um empréstimo ou pela API antiga. A cena ativa pode ultrapassar o
orçamento. Zero no Tsukaima agora consulta as imagens a cada quadro, e o
caminho NPS de N2System mantém um empréstimo do fundo atual até a troca de
cena. A regressão `Kotonoha.AssetProvider` verifica a remoção do fundo
anterior, a retenção de referências ativas e o recarregamento ao voltar.
A estimativa não cobre alvos de renderização nem texturas próprias dos jogos.

O Example habilita a recuperação do renderer WebGL. O motor pausa durante
a perda do contexto, libera os recursos do renderer e recria a janela SDL
e o renderer no mesmo canvas após `webglcontextrestored`. O diálogo e o
estado da cena ficam em memória; a nova janela SDL reconecta os eventos
do navegador. Ports que mantêm texturas próprias precisam liberá-las antes
de habilitar a recuperação. Ainda pendem medições em GPUs reais, partidas
físicas por port, perfis de quota/rede e empacotamento Web de DDLC e Katawa
Shoujo.

## Portões de validação e liberação

- **Baseline reproduzível:** executar `node tools/web/test_preload_graph.js`, `node tools/web/test_preload_cache.js`, `node tools/web/test_pwa_worker.js` e `python -m unittest discover -s tools/web -p test_serve_web.py -v`. Cobrem grafo, cache, worker e servidor HTTP; não simulam todo o jogo.
- **Integração:** ampliar `lib/tests/Prefetch/PrefetchTests.cpp` e os testes Web com A/B, quota zero, resposta truncada/`200`/`416`, troca de manifesto com leitor ativo e hash inválido. Exigir zero bytes exclusivos de B antes de escolher, zero refetch de blocos verificados ainda residentes e zero publicação de blocos parciais. Comparar o save exportado antes e depois da restauração (slot, cena e flags). Execute `web_example_smoke.js` com `KOTONOHA_WEB_SMOKE_WEBGL=1` para forçar a perda do contexto durante o Example e verificar o texto renderizado e a progressão após a restauração.
- **Partida por port:** iniciar a frio, jogar até uma escolha ou transição equivalente, suspender durante transferência, voltar offline, reconectar, salvar, recarregar e trocar de revisão com um bloco alterado. Repetir a quente e após limpar a origem/importar backup. Validar pasta local sem tráfego de assets. Usar conteúdo sintético na CI e amostras de varejo apenas em QA privado autorizado.
- **Desempenho e mobile:** repetir o trace de referência e o candidato cinco vezes por perfil de rede e aparelho, com as mesmas quotas. Registrar mediana até primeira interação, p95 de espera, bytes e picos por camada. Aceitar se os bytes caírem no trace ramificado, os tempos não regredirem além da variação medida no baseline e cada camada respeitar seu orçamento configurado. Verificar em Chromium, Firefox e Safari e em aparelhos físicos Android e iOS com suspensão real; marcar como pendente o ambiente não executado.
- **Rollout:** habilitar primeiro em `example`, depois port a port. Anexar à linha de cada jogo revisão, fixture, browser/dispositivo, orçamentos, métricas antes/depois e resultado de recuperação. Manter opção de voltar a demanda pura sem migrar saves. Só marcar um port como homologado após todas as verificações aplicáveis; registrar bloqueios de plataforma separadamente.
