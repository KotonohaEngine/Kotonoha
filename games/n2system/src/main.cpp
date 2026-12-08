// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <Kotonoha/Filesystem/Filesystem.hpp>
#include <Kotonoha/Filesystem/GameSourceProbe.hpp>
#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <Kotonoha/core/CommandLine.hpp>
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/GameLauncher.hpp>
#include <Kotonoha/core/SDLCallbackApp.hpp>
#include <N2System/N2Runtime.hpp>
#include <NitroPak/NitroPakAssets.hpp>

#include "NitroTitleRuntime.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#if defined(__EMSCRIPTEN__) && defined(KOTONOHA_WEB_SELFTEST)
#include <emscripten/emscripten.h>
#endif

namespace {

Kotonoha::EngineOptions
withAssets(Kotonoha::EngineOptions options,
           std::shared_ptr<Kotonoha::AssetProvider> assets) {
  options.assets = std::move(assets);
  return options;
}

bool validate(const std::string &path, std::string &info) {
  try {
    auto source = Kotonoha::Filesystem::Filesystem::mount(path);
    for (const auto &entry :
         Kotonoha::Filesystem::listGameSourceFiles(*source)) {
      if (entry.type != Kotonoha::Filesystem::FileType::Regular)
        continue;
      std::string lower = entry.path;
      std::transform(lower.begin(), lower.end(), lower.begin(),
                     [](unsigned char c) { return char(std::tolower(c)); });
      if (lower.size() > 4 &&
          (lower.compare(lower.size() - 4, 4, ".nss") == 0 ||
           lower.compare(lower.size() - 4, 4, ".npa") == 0 ||
           lower.compare(lower.size() - 4, 4, ".afs") == 0 ||
           lower.compare(lower.size() - 4, 4, ".utf") == 0 ||
           lower.compare(lower.size() - 4, 4, ".nsa") == 0 ||
           lower.compare(lower.size() - 4, 4, ".sar") == 0 ||
           lower.compare(lower.size() - 4, 4, ".pak") == 0)) {
        info = "N2System / PONscripter archives or scripts found in virtual "
               "source";
        return true;
      }
    }
    info = "Select a directory or archive containing .nss, .npa, .afs, .utf, "
           "or .nsa files";
    return false;
  } catch (const std::exception &error) {
    info = error.what();
    return false;
  }
}

struct App;
App *activeN2App = nullptr;

struct App {
  Kotonoha::EngineOptions options;
  long frames = -1;
  std::unique_ptr<Kotonoha::FolderGameLauncher> launcher;
  struct Game {
    N2System::N2Runtime runtime;
    Kotonoha::Engine engine;
    ~Game() { runtime.shutdown(); }
    Game(std::shared_ptr<N2System::N2ArchiveAssets> a,
         Kotonoha::EngineOptions o)
        : runtime(a), engine(runtime, withAssets(std::move(o), std::move(a))) {}
  };
  struct NitroGame {
    NitroTitleRuntime runtime;
    Kotonoha::Engine engine;
    NitroGame(std::shared_ptr<NitroPak::NitroPakAssets> a,
              Kotonoha::EngineOptions o)
        : runtime(), engine(runtime, withAssets(std::move(o), std::move(a))) {}
  };
  std::unique_ptr<Game> game;
  std::unique_ptr<NitroGame> nitroGame;

  Kotonoha::Engine &activeEngine() {
    return nitroGame ? nitroGame->engine : game->engine;
  }

  void start(const std::string &directory) {
    if (options.gameTitle.empty())
      options.gameTitle = Kotonoha::gameTitleFromPath(directory);
    bool nitro = false;
    auto source = Kotonoha::Filesystem::Filesystem::mount(directory);
    for (const auto &entry :
         Kotonoha::Filesystem::listGameSourceFiles(*source)) {
      if (entry.type != Kotonoha::Filesystem::FileType::Regular)
        continue;
      auto extension = entry.path.find_last_of('.');
      if (extension != std::string::npos) {
        std::string suffix = entry.path.substr(extension);
        std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                       [](unsigned char c) {
                         return static_cast<char>(std::tolower(c));
                       });
        if (suffix == ".pak") {
        nitro = true;
        break;
        }
      }
    }
    if (nitro) {
      auto assets = std::make_shared<NitroPak::NitroPakAssets>(directory);
      nitroGame = std::make_unique<NitroGame>(std::move(assets), options);
      activeN2App = this;
      return;
    }
    auto assets = std::make_shared<N2System::N2ArchiveAssets>(
        directory, options.assetOverlayDirectory());
    game = std::make_unique<Game>(std::move(assets), options);
    activeN2App = this;
  }
};
// The probes are compiled only in the Web self-test configuration.

} // namespace

struct KotonohaPortCallbacks final {
  static SDL_AppResult init(void **state, int argc, char **argv);
  static SDL_AppResult event(void *state, SDL_Event *event);
  static SDL_AppResult iterate(void *state);
  static void quit(void *state, SDL_AppResult result);
};

SDL_AppResult KotonohaPortCallbacks::init(void **appstate, int argc,
                                          char **argv) {
  *appstate = nullptr;
  KOTONOHA_SET_APP_METADATA("N2System Game", "me.hirameki.kotonoha.n2system");
  try {
    auto app = std::make_unique<App>();
    Kotonoha::EngineOptions &options = app->options;
    options.persistSettings = true;
    std::string directory;
    Kotonoha::CommandLine cli("N2SystemGame", options);
    cli.option("--n2system", "DIRECTORY|ISO", "N2System game data directory",
               directory);
    cli.parse(argc, argv);
    if (cli.wantsHelp()) {
      std::fputs(cli.help().c_str(), stdout);
      return SDL_APP_SUCCESS;
    }
    app->frames = cli.frames;

    if (options.enableMCP && options.settingsPath.empty())
      options.persistSettings = false;
    if (options.persistSettings && options.settingsPath.empty())
      options.settingsPath = Kotonoha::EngineSettings::defaultPath();
    const auto settingsPath =
        options.persistSettings ? options.settingsPath : std::string();
    const char *env = SDL_getenv("N2SYSTEM_DIR");

    directory = Kotonoha::GameLauncher::findGamePath(
        "n2system",
        {directory, env ? env : "",
         Kotonoha::GameLauncher::rememberedPath(settingsPath, "dir.txt"),
         Kotonoha::gameAssetDirectory("n2system").string()},
        validate, {""}, true);

    // Honor the shared default and explicit --no-launcher. Automated
    // --frames and MCP runs bypass the launcher in CommandLine::parse().
    if (directory.empty() && !options.launcher)
      throw std::runtime_error(
          "No valid N2System source; pass --n2system DIRECTORY|ISO");
    if (options.launcher) {
      app->launcher = std::make_unique<Kotonoha::FolderGameLauncher>(
          "N2System", settingsPath, directory, validate, options.settings,
          true);
      app->launcher->open();
    } else {
      app->start(directory);
    }

    *appstate = app.release();
    return SDL_APP_CONTINUE;
  } catch (const std::exception &error) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "N2System init failed: %s",
                 error.what());
    return SDL_APP_FAILURE;
  }
}

SDL_AppResult KotonohaPortCallbacks::event(void *appstate, SDL_Event *event) {
  try {
    auto &app = *static_cast<App *>(appstate);
    return app.launcher ? app.launcher->event(*event)
                        : app.activeEngine().Event(event);
  } catch (const std::exception &error) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "N2System event failed: %s",
                 error.what());
    return SDL_APP_FAILURE;
  }
}

SDL_AppResult KotonohaPortCallbacks::iterate(void *appstate) {
  try {
    auto &app = *static_cast<App *>(appstate);
    if (app.launcher) {
      app.launcher->iterate();
      if (app.launcher->state() == Kotonoha::Launcher::State::Quit)
        return SDL_APP_SUCCESS;
      if (app.launcher->state() != Kotonoha::Launcher::State::Launch)
        return SDL_APP_CONTINUE;
      const auto directory = app.launcher->path();
      app.options.settings = app.launcher->settings();
      app.launcher.reset();
      app.start(directory);
    }
    const auto result = app.activeEngine().Iterate();
    return app.frames > 0 && --app.frames == 0 ? SDL_APP_SUCCESS : result;
  } catch (const std::exception &error) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "N2System frame failed: %s",
                 error.what());
    return SDL_APP_FAILURE;
  }
}

void KotonohaPortCallbacks::quit(void *appstate, SDL_AppResult) {
  activeN2App = nullptr;
  delete static_cast<App *>(appstate);
}

#if defined(__EMSCRIPTEN__) && defined(KOTONOHA_WEB_SELFTEST)
extern "C" {
EMSCRIPTEN_KEEPALIVE float KotonohaWebTestN2SystemAppliedMasterVolume() {
  return activeN2App
             ? activeN2App->activeEngine().GetAudio().getMasterVolume()
             : -1.0f;
}
EMSCRIPTEN_KEEPALIVE float KotonohaWebTestN2SystemLoadedMasterVolume() {
  return activeN2App
             ? activeN2App->activeEngine().GetSettings().masterVolume
             : -1.0f;
}
EMSCRIPTEN_KEEPALIVE int KotonohaWebTestN2SystemNitroChoosing() {
  return activeN2App && activeN2App->nitroGame &&
         activeN2App->nitroGame->runtime.testChoosing();
}
EMSCRIPTEN_KEEPALIVE unsigned
KotonohaWebTestN2SystemNitroSelectionCount() {
  return activeN2App && activeN2App->nitroGame
             ? activeN2App->nitroGame->runtime.testSelectionCount()
             : 0;
}
EMSCRIPTEN_KEEPALIVE unsigned
KotonohaWebTestN2SystemNitroBackgroundLookupCount() {
  return activeN2App && activeN2App->nitroGame
             ? activeN2App->nitroGame->runtime.testBackgroundLookupCount()
             : 0;
}
}
#endif

KOTONOHA_SDL_CALLBACK_APP(KotonohaPortCallbacks)
