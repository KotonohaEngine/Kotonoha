# Exemplo de integração JNI (JavaFX) — launch individual

[English (US)](README.md) | **Português (Brasil)**

Aplicação manual de exemplo para a ponte Java/JNI de `KotonohaLauncherCore` em
`launcher/examples/java/`. **Não** faz parte do build padrão CMake/CTest e não
inclui nenhum asset comercial de jogo.

## Arquitetura JNI direta

`launcher/bridge/java/JavaBridge.cpp` é compilado diretamente em
`KotonohaLauncherCore` (desktop via `KOTONOHA_JNI_BINDINGS=ON`, Android via NDK),
exportando os símbolos `Java_me_hirameki_kotonoha_launcher_KotonohaLauncherBridge_*`
sem necessidade de biblioteca shim intermediária.

## Estrutura

```text
launcher/examples/java/
├── build.sh                                   # compila as classes e baixa JavaFX sob demanda
├── run.sh                                     # inicia a GUI JavaFX
├── run-cli.sh                                 # harness headless de linha de comando
└── src/me/hirameki/kotonoha/
    ├── launcher/KotonohaLauncherBridge.java   # façade JNI
    ├── launcher/NativeLibraries.java          # carregamento de KotonohaLauncherCore
    └── bridgetest/                            # BridgeTestApp, BridgeTestCli, LaunchRequest
```

## Compilação e execução

Com JDK 21+ e `KotonohaLauncherCore` + `KotonohaGameHost` já compilados:

```sh
cd launcher/examples/java
./build.sh
./run.sh
```

Harness headless:

```sh
./run-cli.sh --dry-run /path/to/games
./run-cli.sh --headless /path/to/games
```
