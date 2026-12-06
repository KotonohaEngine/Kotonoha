# KotonohaBridgeTest (.NET / Avalonia) — exemplo P/Invoke

[English (US)](README.md) | **Português (Brasil)**

Aplicação de exemplo em **.NET 10 + Avalonia UI** em `launcher/examples/dotnet/`
para exercitar a ponte C ABI / P/Invoke de `KotonohaLauncherCore`. Nenhum asset
comercial de jogo é incluído.

## Funcionalidades

- Scan recursivo de diretórios de biblioteca (`KotonohaLauncherScanRootsJson`) e
  listagem dos jogos detectados.
- Seleção individual de jogo com preenchimento dos parâmetros opcionais de
  `KotonohaGameLaunchRequest` (`gamePath`, `engineSlug`, `saveProfileId`,
  overlays, tradução, legendas, renderer e upscaler).
- **Launch game**: dispara o jogo selecionado em processo isolado via
  `KotonohaLauncherSpawnGame` / `KotonohaGameHost` (ou validação dry-run via
  `KotonohaLauncherLaunchGame`).
- **Validate request** / **Test launcher only** (`DryRun = true`): valida a
  requisição na C ABI sem abrir janela SDL.

## Estrutura

```text
launcher/examples/dotnet/
├── App.axaml, App.axaml.cs
├── Program.cs                     # resolver de biblioteca nativa + --selftest
├── GameEntry.cs                   # modelo do JSON de scan
├── HeadlessSelfTest.cs            # exercita a C ABI em modo headless
├── MainWindow.axaml / .cs         # interface Avalonia
├── Bridge/KotonohaLauncher.cs     # façade P/Invoke
└── KotonohaBridgeTest.csproj
```

## Compilação e execução

Construa `KotonohaLauncherCore` e `KotonohaGameHost` via CMake ou Visual Studio
e execute:

```sh
dotnet build launcher/examples/dotnet/KotonohaBridgeTest.csproj -c Debug
dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build
```

Modo headless / auto-teste:

```sh
dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build -- --selftest
KOTONOHA_LAUNCHER_LAUNCH_HEADLESS=1 dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build -- --selftest
```
