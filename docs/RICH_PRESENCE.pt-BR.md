# Discord Rich Presence opcional

[English (US)](RICH_PRESENCE.md) | **Português (Brasil)**

O alvo estático CMake `kotonoha_rich_presence` é um transporte reutilizável e opcional vinculado ao `KotonohaEngine`. Quando `KOTONOHA_BUILD_RICH_PRESENCE=OFF` (ou em WebAssembly e iOS), ele fornece o transporte nulo e define `KOTONOHA_HAS_DISCORD_RPC=0`. Não inclui login, token, assets de jogos ou binários do SDK do Discord.

## Compilação e uso

Configure uma build desktop com `-DKOTONOHA_BUILD_RICH_PRESENCE=ON`. Os presets desktop do macOS e o workflow de release nativo habilitam o transporte; a preferência do usuário continua controlando a publicação. Windows usa named pipe; Linux e macOS usam socket Unix local; Android usa o SDK Social opcional. RPC é desativado em **WebAssembly e iOS**, onde `KOTONOHA_HAS_DISCORD_RPC` é 0. No macOS, o engine, o launcher, o launcher core usado pelo host separado e o aplicativo consumidor compilam `DiscordUnix.cpp` uma vez por alvo; no iOS é usado o transporte nulo. O Discord desktop deve estar em execução na mesma sessão de usuário. A busca de sockets verifica `XDG_RUNTIME_DIR`, `TMPDIR`, `TMP`, `TEMP`, o diretório temporário por usuário do Darwin (`_CS_DARWIN_USER_TEMP_DIR`), `/tmp` e `/var/tmp`, inclusive ao iniciar pelo Finder.

Por padrão, `Runtime::presenceDescriptor()` fornece o Application ID do Kotonoha no Discord (`1576311973816049664`, substituível via `KOTONOHA_DISCORD_APP_ID`) e o título sanitizado do jogo (`EngineOptions::gameTitle` quando iniciado pelo hub, ou `Runtime::name`). Jogos com sua própria aplicação registrada no Discord e política de atividade sanitizada (como o School Days HQ) sobrescrevem `presenceDescriptor()` e `presenceDetails()`. `RichPresence` publica o nome de exibição do jogo, acrescenta o texto curado de `setDetails()` quando fornecido e mapeia `GameState` (`Splash` -> Loading, `Menu` -> Main menu, `Gameplay` -> In game). Nunca publique diálogos, escolhas do jogador, caminhos de arquivos, credenciais ou outros dados sensíveis.

A aba **Misc** das Configurações no jogo (opções de controle + Discord RPC) e a aba **Options Applet → Interface** do Debug UI expõem um interruptor **Discord RPC** ligado/desligado sincronizado com o arquivo compartilhado de preferência. O interruptor não é mais desenhado na cena principal (scene inspector) do Debug UI.

No macOS, a folha **Settings & Library Sources** do launcher nativo também traz o interruptor **Discord Rich Presence**. Ele grava `discord-presence.txt` no diretório Documents compartilhado do launcher (`sharedDocumentsDirectory("me.hirameki.kotonoha")`), de modo que o isolamento de saves por jogo via `KOTONOHA_USER_DATA_DIR` nunca oculte a preferência dos jogos iniciados. O `Kotonoha::Engine` possui a única sessão `EnginePresence` e a atualiza a partir de `presenceDescriptor()`, `presenceDetails()` e `GameState`. Executáveis isolados e runtimes hospedados pelo launcher publicam a mesma presença. O motor nunca publica caminhos, saves ou diálogos.

## Adaptador Android (requer integração do host)

O transporte Android opcional exige o Discord Social SDK oficial, obtido separadamente. Extraia o módulo Prefab do AAR release para um diretório contendo `prefab/modules/discord_partner_sdk` e configure com `-DKOTONOHA_BUILD_RICH_PRESENCE=ON`, `-DKOTONOHA_ANDROID_DISCORD_RPC=ON` e `-DKOTONOHA_ANDROID_DISCORD_SDK_DIR=<extracted-root>`. O módulo deve conter os headers e a biblioteca da ABI selecionada. O aplicativo Android consumidor deve empacotar o AAR correspondente, inicializar o SDK com sua Activity após a ativação explícita pelo usuário e chamar `setAndroidPresenceReady(true)` por sua própria integração JNI; deve destruir as sessões antes de liberar o contexto do SDK. O adaptador não autentica nem solicita acesso a voz. O empacotamento Android Gradle, as preferências da launcher e a política de atividade específica de cada jogo não são conectados por esta alteração de infraestrutura.

## Testes

Compile `KotonohaRichPresenceTest` com `BUILD_TESTING=ON` e `KOTONOHA_BUILD_RICH_PRESENCE=ON`, depois execute `ctest --test-dir build -R '^Kotonoha.RichPresence$' --output-on-failure`. O teste utiliza um transporte simulado e não se conecta ao Discord. Em macOS e Linux, compile também `KotonohaDiscordUnixTest` e execute `ctest --test-dir build -R '^Kotonoha\.(RichPresence|DiscordUnix)
 --output-on-failure`. O servidor IPC simulado valida fallback de socket, mensagens fragmentadas, handshake, atividade, ping/pong e limpeza. Ambos os testes são executados no GitHub Actions.
