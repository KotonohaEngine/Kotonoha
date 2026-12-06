# Optional Discord Rich Presence

**English (US)** | [Português (Brasil)](RICH_PRESENCE.pt-BR.md)

The `kotonoha_rich_presence` static CMake target is a reusable, opt-in transport linked into `KotonohaEngine`. When `KOTONOHA_BUILD_RICH_PRESENCE=OFF` (or on WebAssembly and iOS), it supplies the null transport and sets `KOTONOHA_HAS_DISCORD_RPC=0`. No login, token, game assets or Discord SDK binaries are included.

## Build and use

Configure a desktop build with `-DKOTONOHA_BUILD_RICH_PRESENCE=ON`. The macOS desktop presets and native release workflow enable the transport; the user preference still controls publication. Windows uses a named pipe; Linux and macOS use a local Unix domain socket; Android uses the optional Social SDK. RPC is disabled on **WebAssembly and iOS**, where `KOTONOHA_HAS_DISCORD_RPC` is 0. On macOS the native Xcode engine, launcher, detached host's launcher core and standalone consuming app compile `DiscordUnix.cpp` exactly once per target; iOS keeps the null transport. The Discord desktop application must be running in the same user session. Socket lookup checks `XDG_RUNTIME_DIR`, `TMPDIR`, `TMP`, `TEMP`, the Darwin per-user temporary directory (`_CS_DARWIN_USER_TEMP_DIR`), `/tmp`, and `/var/tmp`, so apps started from Finder do not depend on a shell environment.

By default `Runtime::presenceDescriptor()` supplies Kotonoha's Discord Application ID (`1576311973816049664`, overridable via `KOTONOHA_DISCORD_APP_ID`) and the sanitized game title (`EngineOptions::gameTitle` when launched from the hub, falling back to `Runtime::name`). Games with their own registered Discord application and sanitized activity policy (such as School Days HQ) override `presenceDescriptor()` and `presenceDetails()`. `RichPresence` publishes the game display name, appends curated `setDetails()` text when provided, and maps `GameState` (`Splash` -> Loading, `Menu` -> Main menu, `Gameplay` -> In game). Never publish dialogue, player choices, filesystem paths, credentials, or other sensitive data.

The in-game Settings **Misc** tab (controller options + Discord RPC) and the Debug UI **Options Applet → Interface** tab expose a **Discord RPC** on/off switch synchronized with the shared preference file. The switch is no longer drawn on the main Applets scene inspector. `setRichPresenceEnabled(false)` disconnects all sessions immediately and is shared across every game in the process.

On macOS the native launcher's **Settings & Library Sources** sheet also has a **Discord Rich Presence** switch. It writes `discord-presence.txt` inside the un-isolated launcher Documents directory (`sharedDocumentsDirectory("me.hirameki.kotonoha")`), so per-game `KOTONOHA_USER_DATA_DIR` save isolation never hides the setting from launched games. `Kotonoha::Engine` owns the single `EnginePresence` session and updates it from `presenceDescriptor()`, `presenceDetails()`, and `GameState`. Standalone executables and launcher-hosted runtimes publish the same presence. The engine never publishes paths, saves or dialogue.

## Android adapter (host integration required)

The optional Android transport requires the separately obtained official Discord Social SDK. Extract the release AAR Prefab module to a directory containing `prefab/modules/discord_partner_sdk`, and configure with `-DKOTONOHA_BUILD_RICH_PRESENCE=ON`, `-DKOTONOHA_ANDROID_DISCORD_RPC=ON`, and `-DKOTONOHA_ANDROID_DISCORD_SDK_DIR=<extracted-root>`. The module must contain the headers and library for the selected ABI. The consuming Android application must package the matching AAR, initialize the SDK with its Activity after explicit user opt-in, and call `setAndroidPresenceReady(true)` through its own JNI glue; it must destroy sessions before releasing the SDK context. The adapter does not authenticate or request voice access. Android Gradle packaging, launcher preferences, and game-specific activity policy are not wired by this foundation change.

## Tests

Build `KotonohaRichPresenceTest` with `BUILD_TESTING=ON` and `KOTONOHA_BUILD_RICH_PRESENCE=ON`, then run `ctest --test-dir build -R '^Kotonoha.RichPresence$' --output-on-failure`. The test uses a fake transport; it does not connect to Discord. On Unix desktops also build `KotonohaDiscordUnixTest` and run `ctest --test-dir build -R '^Kotonoha\.(RichPresence|DiscordUnix)
 --output-on-failure`. The IPC test uses an isolated local fake server to exercise socket fallback, fragmented frames, handshake, activity, ping/pong and clearing. GitHub Actions runs both tests on macOS and Linux.
