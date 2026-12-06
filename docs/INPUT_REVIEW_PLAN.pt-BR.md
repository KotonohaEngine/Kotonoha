# Plano de revisão de entrada nos 16 jogos

[English (US)](INPUT_REVIEW_PLAN.md) | **Português (Brasil)**

A [referência de entrada](INPUT.pt-BR.md) descreve os controles esperados; este plano define como verificar se o jogador consegue usá-los do título até a partida. Executar o roteiro quatro vezes por jogo: **só teclado, só mouse, só controle e só toque**. Trocar de dispositivo durante o roteiro esconderia, por exemplo, um menu que abre pelo controle mas só fecha por clique.

## 1. Revisar o motor e o percurso de cada dispositivo

Começar por `lib/tests/InputMapperTests.cpp`, `lib/tests/InputActionsTests.cpp` e `lib/tests/NativeInputTests.cpp`. Seguir cada evento de `Engine::Event` até a ação observada na tela. Verificar quem consumiu o evento (modal, componente ou jogo); um único acionamento não pode alcançar também a tela seguinte. Usar os [mapeamentos do motor](INPUT_CONTROLS.pt-BR.md) como referência, preservando diferenças intencionais de cada jogo.

| Revisão | Ensaio | Critério de aceite |
|---|---|---|
| Teclado | Sem mover o mouse, percorrer itens habilitados nas duas direções; confirmar, voltar, segurar uma seta, editar texto quando houver e perder foco com skip pressionado. | Foco visível e recuperado ao fechar modal; repetição navega sem confirmar; digitação não dispara atalhos; skip termina ao perder foco. |
| Mouse | Em janela redimensionada e tela cheia, testar centro, borda e exterior de um alvo; clicar, rolar lista, arrastar e voltar com o botão direito onde previsto. | O item visível corresponde ao atingido; rolar/arrastar não escolhe item; fechar uma janela não avança o diálogo de fundo. |
| Controle | Partir do título com direcional, repetir com analógico; testar `swapControllerAB` ligado/desligado, gatilhos, desconexão enquanto pressionado e reconexão. | Todas as opções essenciais são alcançáveis sem cursor; a indicação de confirmar corresponde ao botão físico configurado; sem deriva, repetição ou skip preso após reconectar. |
| Toque | Sem mouse sintetizado pelo testador, tocar escolhas adjacentes, arrastar lista, cancelar contato, usar dois dedos e gesto da borda; repetir após redimensionar ou girar onde suportado. | Coordenadas coincidem com a tela; um toque ativa uma vez, mesmo com eventos de mouse sintetizados pela plataforma; arrasto/cancelamento não confirma; gesto de voltar não avança a história. |

## 2. Revisar a integração de cada jogo

Para cada modalidade: abrir pelo ponto de entrada normal, iniciar, avançar uma fala, selecionar uma opção **não inicial**, abrir/fechar histórico ou pausa, salvar em slot descartável, carregar e conferir a cena. Cobrir também auto/skip, configurações e retorno ao título quando oferecidos. Registrar função inexistente como não aplicável com justificativa; função existente mas inalcançável é falha. Usar fixtures sintéticas; em `school-days`, isolar `--documents` e `--config`.

| `games/` | Ponto de revisão adicional |
|---|---|
| `example` | Usar a mesma escolha nas quatro execuções como referência; alternar entre componentes da VN e modal ImGui. |
| `amagami` | Conferir `VitaInput`: sair do mapa/backlog sem alterar a seleção anterior. |
| `artemis` | Navegar do título a escolhas e slots; cancelar sem sobrescrever o slot. |
| `zero-no-tsukaima` | Cruzar frontend, caixa de texto e backlog; testar se um evento já mapeado é consumido duas vezes. |
| `snow-radish-vacation` | Abrir histórico numa cena customizada e voltar à fala original. |
| `summer-radish-vacation` | Navegar pelo mapa e interromper skip antes de uma escolha. |
| `meo` | Percorrer título, menu de cenas e overlay; fechar somente a camada superior. |
| `doki-doki-literature-club` | Conferir captura de texto, roda e gesto de dois dedos sem acionar atalhos no diálogo. |
| `katawa-shoujo` | Exercitar uma escolha e restauração de slot no próprio jogo; o runtime compartilhado não substitui esta execução. |
| `school-days` | Verificar prioridade entre barra de menu, escolha e Voltar com `SchoolDaysInputPolicy`; fechar apenas a camada ativa. |
| `reallive` | Conferir transição de `TitleInput` para `RealLiveInput`: o evento que inicia a partida não seleciona a primeira resposta. |
| `kirikiri` | Abrir e fechar overlay sobre diálogo e verificar o destino de Voltar. |
| `luca-system` | Comparar seleção por ponteiro com foco direcional no fluxo de título e escolhas. |
| `pmail` | Ocultar/restaurar a caixa de texto e verificar que a fala não avança junto. |
| `n2system` | Distinguir revelar o texto da fala atual de passar à próxima fala. |
| `ponscripter` | Selecionar a segunda opção, cancelar um menu e conferir o destino do script. |

## Estado da implementação

Correções compartilhadas em `lib/`: eventos duplicados de toque convertidos em
mouse são rejeitados em `Engine::Event`, a síntese mouse→toque é desativada na
inicialização, `InputMapper::reset()` libera tanto a repetição direcional
quanto o travamento do analógico, o hover do mouse físico atualiza o foco nos
menus/escolhas/slots compartilhados, a confirmação por `SDLK_KP_ENTER`/`SDLK_SPACE`
e a repetição de `SDLK_BACKSPACE` são unificadas em diálogos/formulários,
`SelectBox` recorta linhas parcialmente visíveis em vez de descartá-las e
`SettingsMenu` trata deltas fracionários de touchpad e roda invertida.
Sequências de regressão cobrem escolha após arrasto/cancelamento de toque,
hover do mouse físico + confirmação pelo teclado numérico, roda fracionária,
backspace contínuo em formulários, alcance do mouse físico sob letterbox e
reset com analógico pressionado.

Evidência automatizada: 12 suítes sintéticas/de entrada passam com
`ctest --test-dir out/build/linux-x64-system -R 'Kotonoha\.(NativeInput|InputMapper|InputActions)$|Amagami.VitaInput|SchoolDaysInputPolicyTest|RealLive.Input|RealLive.SelectionRules|Pmail.ComputerUi|N2System.DialoguePresentation|DokiDoki.SyntheticFlow|Ponscripter.Runtime|Artemis.Runtime' --output-on-failure`.
Em 1280×720, `web_example_smoke.js` passa no Chromium headless com mouse,
toque, teclado e um controle padrão emulado. Cada execução parte do menu
inicial, chega ao acampamento, abre e fecha a pausa, seleciona a segunda opção
(mapa) e restaura um save feito na saudação. O Example aceita um nome padrão
quando o jogador não tem como digitar. Em 960×640, tanto o teste de perda
forçada de WebGL quanto o percurso completo com mouse passam; o percurso com
mouse foi corrigido mapeando as coordenadas de projeto pelo backing store do
canvas (1280×720) antes dos pixels CSS, em vez de supor que a caixa CSS é a
janela SDL. Os widgets interativos agora são declarados como filhos de
`Kotonoha::UI` (`InGameMenu`, `GameMenu`, `ChoiceQuestionScene`, `VNTextBox`).
A árvore de elementos da UI roteia ponteiro, toque, teclado e gamepad mapeado
com IDs de foco estáveis, isolamento modal e ativação única; `Kotonoha.UIElements`
cobre caminhos pai/filho, navegação circular, ativação por ponteiro/toque,
mapeamento de gamepad e estabilidade de identidade. Cada elemento é testado no
seu espaço de coordenadas, então um port 640×448 não rouba o clique do overlay
1280×720 do motor (nem o contrário).
O Android
`:app:assembleExampleDebug -Pabis=arm64-v8a` compila. O Android recusou a
instalação no dispositivo conectado (`INSTALL_FAILED_USER_RESTRICTED`); o dono
do aparelho precisa autorizar a instalação por USB/app. Portanto, não há
validação de entrada em hardware. Falhas da suíte completa
neste ambiente (BuildVersion, GameTitle, DebugTranslation, Presentation, testes
de runtime/mídia de School Days) se reproduzem com fontes `HEAD` sem alterações
e não são causadas por estas mudanças.

Pendente: as 64 execuções manuais/em dispositivo da tabela por jogo, hotplug de
controle físico e verificações de retomada em Android/iOS.

## 3. Registrar evidência e decidir o aceite

1. **Automação:** usar os testes existentes em `games/<slug>/tests/`; acrescentar sequência SDL de regressão quando faltar cobertura do defeito. Comparar estado antes/depois (cena, opção, modal, slot), não só evento retornado. Executar `ctest --test-dir build --output-on-failure` em build configurado com os ports sob revisão e conferir por `ctest --test-dir build -N` quais suítes entraram.
2. **Integração:** depois dos roteiros isolados, alternar mouse → controle → toque → teclado em uma escolha aberta. Suspender e retomar com uma entrada pressionada. A seleção só muda por ação intencional, o foco continua utilizável e nenhuma ação permanece presa.
3. **Dispositivo real:** repetir nos alvos distribuídos: desktop com teclado, mouse e controle físico; Android/iOS com toque, rotação quando permitida e retomada; Web com foco fora/dentro do canvas, rolagem da página e gamepad após interação. Distinguir navegador móvel de app nativo. Sem build ou aparelho, registrar **pendente**, não aprovado.
4. **Registro por execução:** `jogo | revisão | plataforma/dispositivo | modalidade | tela/ação | esperado | observado | teste ou captura | resultado`. Começar por `example`, depois preencher as quatro modalidades de cada um dos outros 15 jogos. Bloquear aceite por ação essencial inalcançável, ativação duplicada, seleção errada ou estado preso; corrigir em `lib/` se compartilhado, em `games/<slug>/` se contextual. Repetir o caso original e os dos demais consumidores afetados. O plano não certifica execuções ainda não realizadas.
