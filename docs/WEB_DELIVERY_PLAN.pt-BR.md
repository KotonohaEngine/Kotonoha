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
| `example` | Fixture distribuível com bifurcação A/B e contador de bytes por ramo; primeiro port de referência. |
| `amagami`, `zero-no-tsukaima`, `luca-system` | Conferir intervalos reais do provider, inclusive entrada distante no contêiner; nenhum disco inteiro em MEMFS. |
| `school-days` | Chave completa da cena; seek e retomada de mídia sem baixar todo o GPK. Usar configurações e saves descartáveis. |
| `snow-radish-vacation`, `summer-radish-vacation`, `pmail` | Conferir mudança de cena, retorno por load e cancelamento de previsões antigas. |
| `reallive`, `kirikiri`, `artemis`, `meo`, `n2system`, `ponscripter` | Mapear a posição do script a nó estável; salto dinâmico sem pista precisa continuar por demanda. |
| `doki-doki-literature-club`, `katawa-shoujo` | Exercitar contrato e restaurar saves no backend nativo; `KotonohaOptions.cmake` exclui ambos do build Web em lote. Homologação Web depende de portar e empacotar o runtime Ren'Py/CPython e executar o mesmo roteiro no navegador. |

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
| `katawa-shoujo` | Nenhuma sobrescrita encontrada | nenhuma fixture de eventos SDL encontrada |
| `school-days` | Sim | toque, mouse, teclado, controle |
| `reallive` | Sim | toque, mouse, teclado, controle |
| `kirikiri` | Sim | toque |
| `luca-system` | Sim | toque, mouse, teclado, controle |
| `pmail` | Sim | toque, mouse, teclado |
| `ponscripter` | Sim | toque, teclado |
| `n2system` | Sim | mouse, teclado, controle |
| `artemis` | Sim | toque, mouse |

MEO é uma exceção importante à busca limitada à pasta do próprio port: seu
`main.cpp` instancia `SummerRadish::SummerRuntime`, portanto a implementação
de predição de assets é compartilhada de
`games/summer-radish-vacation/src/SummerRuntime.cpp`.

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
à recarga. Os testes de cache cobrem pausa com aba oculta/economia de dados,
retomada online de asset ausente, retentativas
HTTP transitórias, ranges truncados e recusa de resposta integral a Range de
arquivo grande. Os testes também verificam o aborto do GET especulativo ativo e
a preservação da leitura compartilhada de gameplay.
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
A fixture de `Amagami` serviu uma ISO sintética de setores de 2048 bytes
como `Amagami.bin`. Fez um único GET em `bytes=3784704-3785023`, transferiu
zero bytes da entrada ARC vizinha e renderizou o fundo após o cancelamento
especulativo. O cenário manteve o ID de grafo `PREFETCH`.
A fixture de `ZeroNoTsukaima` usou um disco Concerto sintético e manteve o ID
de grafo `0005.KS`. O Chromium fez um único GET de `ZeroNoTsukaima.bin` em
`bytes=2144256-2144575`, transferiu zero bytes da entrada vizinha de
`SCENEDAT` e renderizou o fundo após o cancelamento especulativo.
A fixture de `Pmail` usou pacotes DAT sintéticos e manteve o formato de ID
de grafo `start.obj | pc=…`. O Chromium fez um único GET de `GRAPHIC.DAT`
em `bytes=0-16`, transferiu zero bytes da entrada vizinha e renderizou o
fundo após o cancelamento especulativo.
A fixture de `LucaSystem` usou PAKs sintéticos e manteve
`luca_system | scenario synthetic @1`. O Chromium fez um único GET de
`IMAGE.PAK` em `bytes=56-327`, transferiu zero bytes da entrada vizinha e
renderizou o fundo após o cancelamento especulativo.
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
`SAVE_QUOTA_FAILURE confirmed; persistence not claimed`.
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
