#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <Kotonoha/components/SplashChainloader.hpp>
#include <Kotonoha/components/SplashScreen.hpp>
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/script/TimelinePlayer.hpp>

#include <Kotonoha/events/InputActions.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

namespace Kotonoha {

Runtime::Runtime(std::string name, std::string version, std::string identify)
    : name(std::move(name)), version(std::move(version)),
      identify(std::move(identify)) {
  Prefetch::Scheduler::Config config;
  // Every id dispatched by this Scheduler must be a manifest asset path. The
  // recency/sibling/sequential heuristics would emit raw debugNode() labels
  // ("8005:1505", "luca_system | ...") that FetchAssetProvider::stat() cannot
  // resolve. The preload.json `nodes` graph is the authoritative predictor.
  config.learnFromObservation = false;
  config.siblingsEnabled = false;
  config.sequentialEnabled = false;
  config.recencyCapacity = 0;
  prefetchScheduler_ = Prefetch::Scheduler(config);
}

Runtime::~Runtime() = default;

bool Runtime::isStoryPaused() const {
  return splashEngine ? splashEngine->isStoryPaused() : hasPausingScene();
}

int Runtime::translationRoute() const {
  auto node = debugNode();
  size_t start = 0;
  bool tagged = false;
  for (auto tag : {" | scene ", " | route "})
    if (auto pos = node.find(tag); pos != node.npos) {
      start = pos + std::char_traits<char>::length(tag);
      tagged = true;
      break;
    }
  int id = -1;
  auto parsed =
      std::from_chars(node.data() + start, node.data() + node.size(), id);
  return parsed.ec == std::errc{} && id >= 0 &&
                 (tagged || parsed.ptr == node.data() + node.size() ||
                  *parsed.ptr == ':')
             ? id
             : -1;
}

void Runtime::saveGame(const std::string &) {
  throw std::logic_error("This game has not implemented saveGame");
}

void Runtime::loadGame(const std::string &) {
  throw std::logic_error("This game has not implemented loadGame");
}

// One node notification per story transition, shared by every game port.
// nodeClockKey() is the preferred stable scene identity; other runtimes expose
// their existing debugNode() without any per-port browser code. Kept before
// init() so the EM_ASM scene bridge stays the first EM_ASM in this translation
// unit (tools/web/test_em_asm_fetch.js matches it by source order).
void Runtime::publishPredictiveNode(std::string node) {
  if (node.empty())
    return;
  const bool newNode = node != lastPredictiveNode_;
#ifdef __EMSCRIPTEN__
  const auto position = predictivePosition();
  if (!newNode && position == lastPredictivePosition_)
    return;
  lastPredictivePosition_ = position;
#else
  if (!newNode)
    return;
#endif
  lastPredictiveNode_ = node;
#ifdef __EMSCRIPTEN__
  const auto predicted = predictiveAssets();
  std::string assetList;
  if (predicted) {
    for (const auto &asset : *predicted) {
      if (asset.find_first_of("\r\n") == std::string::npos)
        assetList.append(asset).push_back('\n');
    }
  }
  EM_ASM(
      {
        // 'typeof' returns a string; use JS '==' because '===' is
        // broken into '== =' by C++ macro tokenization in EM_ASM.
        if (typeof window.KotonohaSceneEntered == "function") {
          const hints = $1 ? UTF8ToString($1).split("\n").filter(Boolean).map(line => {
            const fields = line.split("\t");
            if (fields.length == 1) return line;
            if (fields.length != 3 || !fields[0] ||
                !/^[0-9]+$/.test(fields[1]) || !/^[0-9]+$/.test(fields[2]))
              return null;
            const start = Number(fields[1]), length = Number(fields[2]);
            if (!Number.isSafeInteger(start) || !Number.isSafeInteger(length) ||
                !Number.isSafeInteger(start + length) || length <= 0)
              return null;
            return {path: fields[0], ranges: [[start, length]]};
          }).filter(Boolean) : null;
          window.KotonohaSceneEntered(UTF8ToString($0), hints);
        }
      },
      node.c_str(), predicted ? assetList.c_str() : nullptr);
#endif
  if (!newNode)
    return;
  if (!recognizedPrefetchNodes_.count(node)) {
    // Story labels are not manifest paths on a first run. Warm one bounded
    // boot batch from the manifest seed, then wait for a real preload.json.
    if (!manifestSeedDispatched_ && recognizedPrefetchNodes_.count("*")) {
      manifestSeedDispatched_ = true;
      prefetchScheduler_.observeAndPrefetch("*");
#if !defined(__EMSCRIPTEN__)
      if (dynamic_cast<Prefetch::NativeBackend *>(
              prefetchScheduler_.backend()))
        prefetchScheduler_.dispatch();
#endif
    }
    return;
  }
  ++predictiveTransitions_;
  if (authoredPrefetchGraph_) {
    // The JS scene loader owns this node's exact recorded ranges and the
    // dependencies common to its successors. Keep learning transitions
    // here, but never issue a second, duplicate HTTP burst from C++.
    prefetchScheduler_.observe(std::move(node));
  } else {
    prefetchScheduler_.observeAndPrefetch(std::move(node));
#if !defined(__EMSCRIPTEN__)
    // Scheduler::prefetch() stays a build-wide no-op for WasmBackend tests;
    // only the explicit native worker backend is dispatched here.
    if (dynamic_cast<Prefetch::NativeBackend *>(prefetchScheduler_.backend()))
      prefetchScheduler_.dispatch();
#endif
  }
}

void Runtime::installPrefetch() {
#ifdef __EMSCRIPTEN__
  // Engine-owned: called after runtime.init() regardless of whether the port
  // overrides init(). Rebind after the browser has indexed the remote manifest
  // and import the graph exported by KotonohaPreloadCache.js.
  wasmPrefetchBackend_ = Prefetch::WasmBackend();
  prefetchScheduler_.clear();
  prefetchScheduler_.setBackend(&wasmPrefetchBackend_);
  recognizedPrefetchNodes_.clear();
  manifestSeedDispatched_ = false;
  lastPredictiveNode_.clear();
  std::string graph;
  // Only authored nodes describe story dependencies. Without a guide,
  // let reads on demand select the bytes instead of guessing from filenames.
  const int authoredBytes = EM_ASM_INT({
    var cache = window.KotonohaAssetCache;
    if (!cache || typeof cache.prefetchGraph != "function") return 0;
    var text = cache.prefetchGraph();
    return typeof text == "string" ? lengthBytesUTF8(text) : 0;
  });
  authoredPrefetchGraph_ =
      authoredBytes > 0 && authoredBytes <= 2 * 1024 * 1024;
  if (authoredPrefetchGraph_) {
    graph.resize(static_cast<std::size_t>(authoredBytes));
    EM_ASM({
      stringToUTF8(window.KotonohaAssetCache.prefetchGraph(), $0, $1 + 1);
    }, graph.data(), authoredBytes);
  }
  registerPrefetchGraph(graph, authoredPrefetchGraph_);
#else
  // Native builds have no browser manifest. Engine already installed the
  // bounded worker and its AssetProvider-backed warmer; just make sure the
  // scheduler keeps pointing at it after runtime.init().
  prefetchScheduler_.setBackend(&nativePrefetchBackend_);
#endif
}

#if !defined(__EMSCRIPTEN__)
void Runtime::installNativePrefetch(const std::vector<std::string> &assetIds,
                                    Prefetch::NativeBackend::Warmer warmer) {
  nativePrefetchBackend_.setWarmer(std::move(warmer));
  prefetchScheduler_.clear();
  prefetchScheduler_.setBackend(&nativePrefetchBackend_);
  recognizedPrefetchNodes_.clear();
  manifestSeedDispatched_ = false;
  lastPredictiveNode_.clear();
  // A manifest seed lets publishPredictiveNode() warm the first assets once,
  // exactly like the WASM first-run path. Games can add precise graph hints.
  if (!assetIds.empty()) {
    recognizedPrefetchNodes_.insert("*");
    std::size_t added = 0;
    for (const auto &id : assetIds) {
      if (id.empty() || added >= 8)
        continue;
      prefetchScheduler_.registerHint("*", id, 1.0f);
      ++added;
    }
  }
}

void Runtime::prefetchAsset(const std::string &id) {
  if (!id.empty())
    nativePrefetchBackend_.prefetch(id);
}
#endif

void Runtime::init(Engine &engine) {
  splashEngine = &engine;
  engine.GetTimeline().stop();
  if (SDL_TextInputActive(&engine.GetWindow()) &&
      !SDL_StopTextInput(&engine.GetWindow()))
    throw std::runtime_error(SDL_GetError());
  ClearScenes();

  // Executa inicialização global primeiro
  initGlobal(engine);

  // Inicializa o estado atual
  switch (currentState) {
  case GameState::Splash:
    initSplash(engine);
    break;
  case GameState::Menu:
    initMenu(engine);
    break;
  case GameState::Gameplay:
    initGameplay(engine);
    break;
  }
}

SDL_FPoint Runtime::sceneSize(const Scene &scene) const {
  if (scene.designSpace())
    return {UI::width, UI::height};
  const SDL_Point view = viewport();
  return {static_cast<float>(view.x), static_cast<float>(view.y)};
}

void Runtime::renderScene(Scene &scene, RendererRef renderer,
                          float scale) const {
  const auto frame = UI::fit(sceneSize(scene), viewport());
  UI::FrameScope scope(renderer, frame);
  scene.render(renderer, scale * frame.scale);
}

bool Runtime::dispatchEvent(Scene &scene, EventRef event) const {
  return scene.handleEvent(
      UI::toFrame(event, UI::fit(sceneSize(scene), viewport())));
}

void Runtime::initGlobal(Engine &engine) {}
std::vector<std::filesystem::path> Runtime::splashPictures() const {
  for (const char *name :
       {"SPLASH.MP4", "SPLASH.MOV", "SPLASH.WEBM", "SPLASH.PNG"}) {
    if (auto splash = FileResolver::findEngineAsset(name))
      return {*splash};
  }
  return {};
}

WindowIcon Runtime::windowIcon() const {
  return windowIconFor(windowIconAssetName_);
}

WindowIcon Runtime::windowIconFor(const std::string &name) const {
  // Game-owned icon files stay in the user's local game-assets directory.
  // The engine only knows their logical names, never their bytes, so no
  // commercial data is versioned. This is the single place where a port's
  // REA-identified icon is resolved, for every game and every platform.
  const auto inGameAssets = [this](const std::filesystem::path &relative) {
    return FileResolver::findGameAsset(identify, relative);
  };
  if (!name.empty()) {
    if (auto found = inGameAssets(name))
      return {{}, *found};
    if (auto found = FileResolver::findEngineAsset(name))
      return {{}, *found};
  }
  for (const char *candidate :
       {"window-icon.png", "icon.png", "icon.ico", "ICON.ICO"}) {
    if (auto found = inGameAssets(candidate))
      return {{}, *found};
  }

  std::string title = gameTitle();
  if (title.empty())
    title = name;
  std::string key;
  for (unsigned char ch : title) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')
      key.push_back(static_cast<char>(ch));
  }
  if (!key.empty()) {
    if (auto found = inGameAssets(std::filesystem::path("icons") /
                                  (key + ".png")))
      return {{}, *found};
    if (auto found = FileResolver::findEngineAsset(
            std::filesystem::path("icons") / (key + ".png")))
      return {{}, *found};
  }
  if (auto found = FileResolver::findEngineAsset("icon.png"))
    return {{}, *found};
  return {};
}

void Runtime::installEngineSplashScene(Engine &engine) {
  if (!splash) {
    std::vector<std::unique_ptr<Scene>> scenes;
    scenes.push_back(std::make_unique<SplashScreen>(engine, splashPictures()));
    splash = std::make_unique<SplashChainloader>(engine, std::move(scenes));
  } else
    splash->restart();
  AddScene(splash.get(), GameState::Splash);
}

void Runtime::beginEngineSplash(Engine &engine) {
  splashEngine = &engine;
  pendingInitEngine_ = &engine;
  pendingInit_ = true;
  startupState_ = currentState;
  engineSplashActive_ = true;
  engine.GetTimeline().stop();
  if (SDL_TextInputActive(&engine.GetWindow()) &&
      !SDL_StopTextInput(&engine.GetWindow()))
    throw std::runtime_error(SDL_GetError());
  ClearScenes();
  SetState(GameState::Splash);
  // Never call the virtual initSplash() here: a port may suppress the splash
  // there. The engine owns the shared splash before any port hook runs.
  installEngineSplashScene(engine);
}

void Runtime::pumpEngineSplash() {
  if (!engineSplashActive_)
    return;
  // The gate owns the scene's clock: ports with a custom update() loop that
  // never calls Runtime::update() still advance and finish the shared splash.
  if (splash)
    splash->update();
  if (splash && !splash->finished())
    return;
  finishEngineSplash();
}

void Runtime::renderEngineSplash(RendererRef renderer, float scale) {
  if (engineSplashActive_ && splash)
    renderScene(*splash, renderer, scale);
}

void Runtime::releaseEngineSplashRendererResources() {
  if (splash)
    splash->releaseRendererResources();
}

void Runtime::handleEngineSplashEvent(EventRef event) {
  if (engineSplashActive_ && splash)
    dispatchEvent(*splash, event);
}

void Runtime::finishEngineSplash() {
  if (!engineSplashActive_ || !pendingInitEngine_)
    return;
  Engine *engine = pendingInitEngine_;
  pendingInitEngine_ = nullptr;
  engineSplashActive_ = false;
  pendingInit_ = false;
  RemoveScene(splash.get());
  splash.reset();

  // Run the port's real init exactly once. The base initSplash() hook is
  // suppressed so it cannot register a second shared splash; port-specific
  // hooks still run and choose their own post-splash state.
  suppressInitSplashScene_ = true;
  SetState(startupState_);
  try {
    init(*engine);
    if (GetState() == GameState::Splash) {
      SetState(GameState::Menu);
      initMenu(*engine);
    }
  } catch (...) {
    suppressInitSplashScene_ = false;
    throw;
  }
  suppressInitSplashScene_ = false;
}

void Runtime::initSplash(Engine &engine) {
  if (suppressInitSplashScene_)
    return;
  splashEngine = &engine;
  installEngineSplashScene(engine);
}
void Runtime::initMenu(Engine &engine) {}
void Runtime::initGameplay(Engine &engine) {}

// Compact graph format produced by KotonohaPreloadCache.js::prefetchGraph():
//   N\t<node id>          start a node record (id is a preload.json key)
//   A\t<asset path>       manifest asset used by the current node
//   X\t<node id>\t<weight> weighted successor from the `next` array
// Both passes matter: successors are resolved to their own asset lists before
// hints are registered, so a hint target is always a valid manifest id.
void Runtime::registerPrefetchGraph(std::string_view graph, bool authored) {
  authoredPrefetchGraph_ = authored;
  manifestSeedDispatched_ = false;
  struct Record {
    std::string id;
    std::vector<std::string> assets;
    std::vector<std::pair<std::string, float>> next;
  };
  std::vector<Record> records;
  Record *current = nullptr;
  std::size_t pos = 0;
  while (pos < graph.size()) {
    const std::size_t end = graph.find('\n', pos);
    const std::size_t stop = end == std::string_view::npos ? graph.size() : end;
    std::string_view line = graph.substr(pos, stop - pos);
    pos = stop + 1;
    if (!line.empty() && line.back() == '\r')
      line.remove_suffix(1);
    if (line.size() < 2 || line[1] != '\t')
      continue;
    const char kind = line[0];
    const std::string_view value = line.substr(2);
    if (kind == 'N') {
      records.push_back(Record{std::string(value), {}, {}});
      current = &records.back();
      continue;
    }
    if (!current)
      continue;
    if (kind == 'A') {
      if (!value.empty())
        current->assets.emplace_back(value);
    } else if (kind == 'X') {
      const auto tab = value.find('\t');
      if (tab == std::string_view::npos)
        continue;
      // std::from_chars for floating point needs a newer SDK than the
      // macOS/Android deployment targets. strtod is portable; validate that
      // the entire token was consumed, mirroring ArtemisUi::parseRect().
      const std::string token(value.substr(tab + 1));
      char *endPtr = nullptr;
      const double parsed = std::strtod(token.c_str(), &endPtr);
      if (endPtr != token.c_str() + token.size())
        continue;
      const float weight = static_cast<float>(parsed);
      if (std::isfinite(weight) && weight > 0.0f)
        current->next.emplace_back(std::string(value.substr(0, tab)), weight);
    }
  }

  std::unordered_map<std::string, const Record *> byId;
  byId.reserve(records.size());
  for (const Record &record : records)
    byId.emplace(record.id, &record);
  for (const Record &record : records) {
    if (record.id.empty())
      continue;
    recognizedPrefetchNodes_.insert(record.id);
    for (const std::string &asset : record.assets) {
      prefetchScheduler_.registerKnown(asset);
      prefetchScheduler_.registerHint(record.id, asset, 1.0f);
    }
    for (const auto &[nextId, weight] : record.next) {
      const auto found = byId.find(nextId);
      if (found == byId.end())
        continue;
      for (const std::string &asset : found->second->assets)
        prefetchScheduler_.registerHint(record.id, asset, 2.0f * weight);
    }
  }
}

void Runtime::render(RendererRef renderer, float scale) {
  switch (currentState) {
  case GameState::Splash:
    renderSplash(renderer, scale);
    break;
  case GameState::Menu:
    renderMenu(renderer, scale);
    break;
  case GameState::Gameplay:
    renderGameplay(renderer, scale);
    break;
  }
}

void Runtime::renderSplash(RendererRef renderer, float scale) {
  for (Scene *scene : splashScenes) {
    if (scene && scene->renderSpace() == RenderSpace::Novel &&
        scene->renderLayer() == RenderLayer::Foreground) {
      renderScene(*scene, renderer, scale);
    }
  }
}

void Runtime::renderMenu(RendererRef renderer, float scale) {
  for (Scene *scene : menuScenes) {
    if (scene && scene->renderSpace() == RenderSpace::Novel &&
        scene->renderLayer() == RenderLayer::Foreground) {
      renderScene(*scene, renderer, scale);
    }
  }
}

void Runtime::renderGameplay(RendererRef renderer, float scale) {
  for (Scene *scene : gameplayScenes) {
    if (scene && scene->renderSpace() == RenderSpace::Novel &&
        scene->renderLayer() == RenderLayer::Foreground) {
      renderScene(*scene, renderer, scale);
    }
  }
}

void Runtime::update() {
  // While the engine gate is active, pumpEngineSplash() owns the splash scene
  // and its completion; the historical fallback applies only to runtimes that
  // installed a splash through init() directly (e.g. unit tests).
  if (!pendingInit_ && currentState == GameState::Splash && splash &&
      splashEngine && splash->finished()) {
    SetState(GameState::Menu);
    init(*splashEngine);
    return;
  }
  const auto activeScenes = GetActiveScenes();
  for (Scene *scene : activeScenes)
    if (scene && !(engineSplashActive_ && scene == splash.get()))
      scene->update();
#ifdef __EMSCRIPTEN__
  // Always publish to the browser cache, even before a graph is available,
  // so its recorder can produce a first preload.json from real play.
  const bool publishNode = currentState == GameState::Gameplay;
#else
  // Native has no browser graph: keep the historical no-op unless a test or
  // host explicitly registered one (its Scheduler prefetch() is a no-op).
  const bool publishNode =
      currentState == GameState::Gameplay && !recognizedPrefetchNodes_.empty();
#endif
  if (publishNode)
    publishCurrentPredictiveNode();
}

void Runtime::publishCurrentPredictiveNode() {
#ifdef __EMSCRIPTEN__
  if (currentState != GameState::Gameplay)
    return;
#else
  if (currentState != GameState::Gameplay || recognizedPrefetchNodes_.empty())
    return;
#endif
  publishPredictiveNode(predictiveNode());
}

std::string Runtime::predictiveNode() const {
  const auto stable = nodeClockKey();
  return stable.empty() ? debugNode() : stable;
}

std::string Runtime::predictiveRange(std::string_view path,
                                    std::uint64_t offset,
                                    std::uint64_t length) {
  if (path.empty() || path.find_first_of("\t\r\n") != path.npos ||
      path.find('\0') != path.npos || !length)
    return {};
  std::string result(path);
  result.push_back('\t');
  result += std::to_string(offset);
  result.push_back('\t');
  result += std::to_string(length);
  return result;
}

bool Runtime::onEvent(EventRef event) {
  if (splashEngine && HandleNavigation(*splashEngine, event))
    return true;
  const auto activeScenes = GetActiveScenes();
  for (auto it = activeScenes.rbegin(); it != activeScenes.rend(); ++it) {
    if (*it && (*it)->renderSpace() == RenderSpace::Novel &&
        (*it)->capturesInput()) {
      dispatchEvent(**it, event);
      // A modal owns the input even when it has no binding for this event.
      return true;
    }
  }
  const auto state = currentState;
  for (auto it = activeScenes.rbegin(); it != activeScenes.rend(); ++it) {
    if (*it && (*it)->renderSpace() == RenderSpace::Novel &&
        dispatchEvent(**it, event))
      return true;
    if (state != currentState)
      return true;
    if (isStoryPaused())
      return true;
  }
  return false;
}

bool Runtime::onScreenEvent(EventRef event) {
  const auto scenes = GetActiveScenes();
  for (auto it = scenes.rbegin(); it != scenes.rend(); ++it) {
    if (*it && (*it)->renderSpace() == RenderSpace::Screen &&
        (*it)->capturesInput()) {
      (*it)->handleEvent(event);
      return true;
    }
  }
  const auto state = currentState;
  for (auto it = scenes.rbegin(); it != scenes.rend(); ++it) {
    if (*it && (*it)->renderSpace() == RenderSpace::Screen &&
        (*it)->handleEvent(event))
      return true;
    if (state != currentState)
      return true;
  }
  return false;
}

void Runtime::renderScreen(RendererRef renderer, float scale) {
  for (auto *scene : GetActiveScenes())
    if (scene && scene->renderSpace() == RenderSpace::Screen)
      scene->render(renderer, scale);
}

void Runtime::renderBackground(RendererRef renderer, float scale) {
  for (auto *scene : GetActiveScenes())
    if (scene && scene->renderSpace() == RenderSpace::Novel &&
        scene->renderLayer() == RenderLayer::Background)
      renderScene(*scene, renderer, scale);
}

void Runtime::renderOverlay(RendererRef renderer, float scale) {
  for (auto *scene : GetActiveScenes())
    if (scene && scene->renderSpace() == RenderSpace::Novel &&
        scene->renderLayer() == RenderLayer::Overlay)
      renderScene(*scene, renderer, scale);
}

} // namespace Kotonoha
