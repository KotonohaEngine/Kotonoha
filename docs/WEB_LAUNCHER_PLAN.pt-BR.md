# Plano do formulário de lançamento Web

**Português (Brasil)** | [English (US)](WEB_LAUNCHER_PLAN.md)

No build WebAssembly o launcher ImGui não é a tela pré-jogo. O shell HTML é o
dono dessa etapa, e todas as configurações do launcher para o jogo passam para
o formulário do shell. `defaultLauncherEnabled()` retorna `false` sob
`__EMSCRIPTEN__`; `--launcher` ainda abre o launcher ImGui para diagnóstico.
Desktop e Android mantêm o launcher ImGui sem mudanças.

## Fatos atuais

- O shell (`buildsystems/cmake/packaging/index.html.in`) não define
  `Module.arguments`. O Emscripten copia esse array para `programArgs`, então
  ele é o argv recebido por `SDL_AppInit`.
- Todo port com launcher segue `if (options.launcher) { ... }`. School Days é
  o único com tela de launcher totalmente customizada.
- Os diálogos nativos de arquivo do SDL são dummy no Emscripten, e opções de
  monitor, tela cheia exclusiva, upscaling e Discord não se aplicam ao canvas
  do navegador.
- `/save` é IDBFS compartilhado por todos os jogos servidos na mesma origem. O
  formulário deve passar `--config` com um caminho por jogo em vez de
  compartilhar um único `settings.json`.

## Desenho

1. O shell desenha um formulário de lançamento antes de iniciar o jogo. Jogos
   sem schema (Example, o autoteste web) mantêm o fluxo atual.
2. Um schema por jogo (`games/<slug>/web/launch.json`) descreve fontes,
   arquivos, opções e configurações. `KotonohaApp.cmake` o substitui em
   `index.html.in`, e `lib/web/KotonohaWebLauncher.js` monta os campos.
3. Os valores são guardados como ids tipados, nunca como strings de argv
   cruas. Os argumentos são reconstruídos a partir do schema, então um valor
   adulterado no `localStorage` não injeta flags.
4. A persistência tem duas camadas: `localStorage` para escolhas simples e
   `/save` (IDBFS) para arquivos pequenos escolhidos pelo usuário, como uma
   rota ou um JSON de tradução. Uma pasta de assets ou imagem de disco é
   solicitada de novo após recarregar.
5. `Module.arguments` é inicializado no literal `Module` e só é alterado com
   `push(...)`. Reatribuí-lo desligaria o `programArgs` do Emscripten.
6. O formulário grava as configurações somente depois que a montagem IDBFS
   termina (`kotonoha-save-mounted`), mesclando no `settings.json` existente
   em vez de substituí-lo.
7. No Play, `KotonohaPrepareLaunch()` monta os arquivos escolhidos, mescla as
   configurações, empurra os argumentos e libera a dependência de inicialização.
   Uma falha mantém o overlay aberto com erro em vez de iniciar o jogo com
   configuração parcial.

## Destino dos campos

| Campo do shell | Destino |
|---|---|
| origem local/HTTP | `/game-assets` mais a flag de fonte do port |
| JSON de tradução | arquivo montado mais `--translation` |
| overlay de assets | pasta montada mais `--asset-overlay` |
| estilo ASS | arquivo mais `--subtitle-style` |
| legendas forçadas | pasta mais `--forced-subtitles` |
| renderer, tamanho, VSync, redimensionável, render scale | `settings.json` ou `--renderer` |
| volume master/canais, mute | `settings.json` |
| fonte UI/VN, cores VN, nível de log | `settings.json` |
| rota/scripts de School Days | arquivo/pasta mais `--ktrf` / `--scripts` |
| LxH de School Days | `--lxh` / `--no-lxh` |
| locale GPK e aspecto de School Days | `translation-pack.txt` / `Kotonoha.ini`; o `Config.DAT` binário exige uma ponte C++ |

## Riscos

- O Emscripten precisa continuar copiando `Module.arguments` para
  `programArgs`; um teste de integração deve falhar se o argv parar de chegar.
- Gravar `settings.json` antes do `syncfs(true)` inicial perderia a alteração.
- Divergência de tipo entre schema e loader faz `EngineSettings::load` lançar;
  valide cada valor e volte aos padrões.
- A validação complexa de idioma/LxH de School Days hoje vive no launcher
  nativo; a primeira fase exibe o erro do runtime e uma fase posterior extrai a
  validação para uma função compartilhada.
- O overlay é removido em `onRuntimeInitialized`, antes de `SDL_AppInit`. Sem o
  launcher, um caminho inválido viraria tela preta; o overlay deve permanecer
  (ou um banner de erro deve persistir) até o primeiro frame.

## Testes a atualizar

- `tools/web/check_web_shell.py` (contrato do shell gerado).
- `tools/web/test_web_locales.js` (textos EN/PT dos novos campos).
- `tools/web/web_selftest.js` e `tools/web/web_example_smoke.js` (fluxo de
  início).
- `tools/web/web_story_prefetch.js` (ele injeta `arguments` no literal
  `Module`).
- `lib/tests/CommandLineTests.cpp` (comentário do padrão nativo do launcher).
- `lib/tests/LauncherTests.cpp` e os testes do launcher de School Days como
  regressão do launcher nativo.

## Ordem incremental

1. Contratos estáticos nos testes do shell, depois o encanamento de
   `arguments` e o Play.
2. Padrão desligado no Emscripten (feito), a saída de emergência
   `KotonohaLaunchFlags('--launcher')` no console e a conferência no Chromium
   de que o launcher ImGui não abre mais por padrão.
3. Mecanismo de schema e os campos genéricos.
4. Campos de School Days.
5. Demais ports e, por fim, a documentação bilíngue.
