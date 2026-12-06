# KotonohaBridgeTest (.NET / Avalonia) — P/Invoke sample

**English (US)** | [Português (Brasil)](README.pt-BR.md)

Cross-platform **.NET 10 + Avalonia UI** sample in `launcher/examples/dotnet/`
exercising the `KotonohaLauncherCore` C ABI / P/Invoke bridge. No commercial
game assets are included.

## Features

- Recursive game library scanning (`KotonohaLauncherScanRootsJson`) and
  detected-game listing.
- Single-game selection populating `KotonohaGameLaunchRequest` fields
  (`gamePath`, `engineSlug`, `saveProfileId`, overlays, translation, subtitle
  style, renderer, and upscaler).
- **Launch game**: launches the selected title in a detached host process via
  `KotonohaLauncherSpawnGame` / `KotonohaGameHost` (or dry-run validation via
  `KotonohaLauncherLaunchGame`).
- **Validate request** / **Test launcher only** (`DryRun = true`): validates the
  launch request through the C ABI without opening an SDL window.

## Layout

```text
launcher/examples/dotnet/
├── App.axaml, App.axaml.cs
├── Program.cs                     # native library resolver + --selftest mode
├── GameEntry.cs                   # scan JSON entry model
├── HeadlessSelfTest.cs            # headless C ABI harness
├── MainWindow.axaml / .cs         # Avalonia UI
├── Bridge/KotonohaLauncher.cs     # P/Invoke facade
└── KotonohaBridgeTest.csproj
```

## Build and run

Build `KotonohaLauncherCore` and `KotonohaGameHost` via CMake or Visual Studio,
then run:

```sh
dotnet build launcher/examples/dotnet/KotonohaBridgeTest.csproj -c Debug
dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build
```

Headless self-test mode:

```sh
dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build -- --selftest
KOTONOHA_LAUNCHER_LAUNCH_HEADLESS=1 dotnet run --project launcher/examples/dotnet/KotonohaBridgeTest.csproj --no-build -- --selftest
```
