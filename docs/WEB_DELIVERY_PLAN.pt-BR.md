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
a leitura sem avançar a cena. O Example fornece dependências do próprio
script; os outros ports ainda precisam de integração individual ou de grafos
autorados. A exportação produz um backup versionado `.json.gz` com verificação
de integridade; a importação também aceita os arquivos antigos `.json`.

Evidência automatizada: `node tools/web/test_preload_cache.js`,
`node tools/web/check_web_shell.js`, `python -m unittest discover -s tools/web`,
`node tools/web/web_example_smoke.js` (mouse, toque, teclado) e
`node tools/web/test_save_backup.js` (restauração em perfil limpo, rejeição de
backup corrompido e importação gzip) passaram. Os testes de cache cobrem pausa
com aba oculta/economia de dados, retomada online de asset ausente, retentativas
HTTP transitórias, ranges truncados e recusa de resposta integral a Range de
arquivo grande. Os testes também verificam o aborto do GET especulativo ativo e
a preservação da leitura compartilhada de gameplay. O autoteste do navegador
acrescenta `REQUIRED_PRELOAD` (bloco com falha e bloco atrasado mantêm o início
bloqueado; a barra mostra 50%) e `DEMAND_RETRY` (overlay, quadro suspenso,
tentativa e leitura retomada). Com `KOTONOHA_WEB_SMOKE_WEBGL=1`, o Example
recupera o texto e avança com um clique após perda e restauração forçadas do
contexto.

O build Emscripten sucede para os 14 alvos Web, com verificações Asyncify. O
`node tools/web/web_selftest.js` padrão passa nos testes de Range, recarga de
saves, PWA, toque, teclado e redimensionamento móvel.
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
