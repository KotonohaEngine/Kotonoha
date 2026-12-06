# Web launch form plan

**English (US)** | [Português (Brasil)](WEB_LAUNCHER_PLAN.pt-BR.md)

In the WebAssembly build the ImGui launcher is not the pre-game screen. The
HTML shell owns that step, and every launcher setting for the game moves into
the shell form. `defaultLauncherEnabled()` returns `false` under
`__EMSCRIPTEN__`; `--launcher` still opens the ImGui launcher for diagnostics.
Desktop and Android keep the ImGui launcher unchanged.

## Current facts

- The shell (`buildsystems/cmake/packaging/index.html.in`) does not set
  `Module.arguments`. Emscripten copies that array into `programArgs`, so it is
  the argv seen by `SDL_AppInit`.
- Every port with a launcher follows `if (options.launcher) { ... }`. School
  Days is the only port with a fully custom launcher screen.
- Native SDL file dialogs are dummy under Emscripten, and monitor, exclusive
  fullscreen, upscaling and Discord options do not apply to a browser canvas.
- `/save` is IDBFS shared by every game served from the same origin. The form
  should pass `--config` with a per-game path instead of sharing one
  `settings.json`.

## Design

1. The shell renders a launch form before starting the game. Games without a
   schema (Example, the web self-test) keep the current flow.
2. A per-game schema (`games/<slug>/web/launch.json`) describes sources,
   files, options and settings. `KotonohaApp.cmake` substitutes it into
   `index.html.in`, and `lib/web/KotonohaWebLauncher.js` builds the fields.
3. Values are stored as typed ids, never as raw argv strings. Arguments are
   rebuilt from the schema, so a tampered `localStorage` value cannot inject
   flags.
4. Persistence has two layers: `localStorage` for simple choices and `/save`
   (IDBFS) for small user files such as a route or translation JSON. A
   selected asset folder or disc image is requested again after reload.
5. `Module.arguments` is initialized in the `Module` literal and only mutated
   with `push(...)`. Reassigning it would detach Emscripten's `programArgs`.
6. The form writes its settings only after the IDBFS mount finishes
   (`kotonoha-save-mounted`), merging into the existing `settings.json`
   instead of replacing it.
7. On Play, `KotonohaPrepareLaunch()` mounts the chosen files, merges the
   settings, pushes the arguments and releases the startup dependency. A
   failure keeps the overlay open with an error instead of starting the game
   with a partial configuration.

## Field destinations

| Shell field | Destination |
|---|---|
| local/HTTP asset source | `/game-assets` plus the port source flag |
| translation JSON | mounted file plus `--translation` |
| asset overlay | mounted folder plus `--asset-overlay` |
| ASS style | file plus `--subtitle-style` |
| forced subtitles | folder plus `--forced-subtitles` |
| renderer, size, VSync, resizable, render scale | `settings.json` or `--renderer` |
| master/channel volumes, mute | `settings.json` |
| UI/VN font, VN colours, log level | `settings.json` |
| School Days route/scripts | file/folder plus `--ktrf` / `--scripts` |
| School Days LxH | `--lxh` / `--no-lxh` |
| School Days GPK locale and aspect | `translation-pack.txt` / `Kotonoha.ini`; binary `Config.DAT` needs a C++ bridge |

## Risks

- Emscripten must keep copying `Module.arguments` into `programArgs`; an
  integration test should fail if argv stops arriving.
- Writing `settings.json` before the initial `syncfs(true)` would lose the
  patch.
- A schema/loader type mismatch makes `EngineSettings::load` throw; validate
  every value and fall back to defaults.
- Complex School Days language/LxH validation currently lives in its native
  launcher; the first phase reports the runtime error, and a later phase
  extracts the validation into a shared callable.
- The overlay is removed in `onRuntimeInitialized`, before `SDL_AppInit`.
  Without the launcher an invalid path would be a black screen, so the overlay
  must stay (or an error banner must persist) until the first frame.

## Tests to update

- `tools/web/check_web_shell.py` (contract of the generated shell).
- `tools/web/test_web_locales.js` (EN/PT strings for new fields).
- `tools/web/web_selftest.js` and `tools/web/web_example_smoke.js` (start
  flow).
- `tools/web/web_story_prefetch.js` (it injects `arguments` into the
  `Module` literal).
- `lib/tests/CommandLineTests.cpp` (native launcher default comment).
- `lib/tests/LauncherTests.cpp` and the School Days launcher tests as
  regression for the native launcher.

## Incremental order

1. Static contracts in the shell tests, then `arguments` plumbing and Play.
2. Emscripten default off (done), the `KotonohaLaunchFlags('--launcher')`
   console escape hatch, and the Chromium check that the ImGui launcher no
   longer opens by default.
3. Schema mechanism and the generic fields.
4. School Days fields.
5. Remaining ports, then the bilingual docs.
