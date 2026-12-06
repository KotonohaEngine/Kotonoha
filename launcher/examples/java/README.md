# JNI integration sample (JavaFX) — single-game launch

**English (US)** | [Português (Brasil)](README.pt-BR.md)

Manual sample application exercising the Java/JNI bridge of
`KotonohaLauncherCore` under `launcher/examples/java/`. It is **not** built by
default CMake/CTest targets and includes no commercial game assets.

## Direct JNI architecture

`launcher/bridge/java/JavaBridge.cpp` compiles directly into
`KotonohaLauncherCore` (desktop via `KOTONOHA_JNI_BINDINGS=ON`, Android via NDK),
exporting `Java_me_hirameki_kotonoha_launcher_KotonohaLauncherBridge_*` without
an intermediate shim library.

## Layout

```text
launcher/examples/java/
├── build.sh                                   # compiles classes and fetches JavaFX jars
├── run.sh                                     # launches the JavaFX GUI
├── run-cli.sh                                 # headless CLI test harness
└── src/me/hirameki/kotonoha/
    ├── launcher/KotonohaLauncherBridge.java   # JNI facade
    ├── launcher/NativeLibraries.java          # KotonohaLauncherCore loader
    └── bridgetest/                            # BridgeTestApp, BridgeTestCli, LaunchRequest
```

## Build and run

With JDK 21+ and `KotonohaLauncherCore` + `KotonohaGameHost` built:

```sh
cd launcher/examples/java
./build.sh
./run.sh
```

Headless CLI harness:

```sh
./run-cli.sh --dry-run /path/to/games
./run-cli.sh --headless /path/to/games
```
