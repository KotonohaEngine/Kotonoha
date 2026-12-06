#pragma once

#include <Kotonoha/core/AssetProvider.hpp>
#include <Kotonoha/core/Clock.hpp>
#include <Kotonoha/core/Config.hpp>
#include <Kotonoha/core/InputMapper.hpp>
#include <Kotonoha/core/Log.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <Kotonoha/core/Scene.hpp>
#include <Kotonoha/core/Settings.hpp>
#include <Kotonoha/core/VisualTransition.hpp>
#include <Kotonoha/events/ControllerEvent.hpp>
#include <Kotonoha/events/InputActions.hpp>
#include <Kotonoha/localization/Translation.hpp>
#include <Kotonoha/media/AudioMixer.hpp>
#include <Kotonoha/parsers/AssStyle.hpp>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>

namespace Kotonoha {

// Extracts the first RT_GROUP_ICON image from a Windows PE executable into a
// standalone ICO byte stream. Returns an empty vector for non-PE files or
// executables without icon resources. The result goes through the shared
// MediaDecoder, so no port ever decodes an EXE itself.
std::vector<Uint8> extractPeIcon(const std::vector<Uint8> &bytes);

class UI;
class TimelinePlayer;
class DebugOverlay;
class DubbingOverlay;
class MCPServer;
class SettingsMenu;
class ForcedSubtitleRenderer;
namespace Integrations {
class RichPresence;
}

struct EngineOptions {
  std::string translationPath;
  std::string assetOverlayPath;
  bool assetOverlaySpecified = false;
  std::string assetOverlayDirectory() const;
  bool enableMCP = false;
  std::string mcpFileRoot = ".";
  // Zero selects stdio; a nonzero port enables loopback TCP MCP instead.
  unsigned short mcpPort = 0;
  EngineSettings settings;
  std::string settingsPath;
  bool persistSettings = false;
  std::string logPath;
  std::string rendererOverride;
  std::optional<UpscaleBackend> upscalerBackendOverride;
  std::optional<UpscalePreset> upscalerPresetOverride;
  std::optional<float> upscalerFactorOverride;
  std::string subtitleStylePath;
  std::string forcedSubtitlesPath;
  bool launcher = defaultLauncherEnabled();
  std::string dumpTranslationPath;
  // Optional display title supplied by a launcher or CLI source path (e.g.
  // "AIR") used as the window title, app metadata, diagnostics label and
  // Discord Rich Presence name when running a generic multi-game runtime.
  std::string gameTitle;
  // Explicit icon file supplied by a launcher or CLI. Highest priority in
  // Engine::applyWindowIcon(); still installed through the shared SDL path.
  std::string windowIconPath;
  // Asset source; defaults to plain files relative to the working directory.
  std::shared_ptr<AssetProvider> assets;
  // Headless/synthetic clients may request immediate initialization.
  bool skipEngineSplash = false;
  // Opt in when the port does not retain its own renderer resources.
  bool recoverWebGL = false;
};

// Derives a clean, human-readable game title from a game folder or disc image
// path (e.g. "/Games/AIR/files" -> "AIR", "/Games/Zero.iso" -> "Zero"), never
// returning full filesystem paths or URLs.
std::string gameTitleFromPath(std::string_view path);

class Engine {
private:
  Runtime &runtime;
  // Engine-owned Discord presence: games provide identity/details, the library
  // owns the IPC session and the shared opt-in.
  Integrations::EnginePresence presence;
  std::string optionGameTitle;
  std::string explicitGameTitle;
  std::string runtimeGameTitle;
  std::string windowSubtitle;
  std::string activeGameTitle;
  std::string activeWindowTitle;
  std::filesystem::path explicitWindowIconPath;
  Log log;
  SDLSession session;

  WindowPtr window;
  RendererPtr renderer;
  TexturePtr novelTarget;
  int novelTargetWidth = 0, novelTargetHeight = 0;
  VisualTransition visualTransition;
  // Declared after the renderer so cached textures are released first.
  std::shared_ptr<AssetProvider> assets;
  std::unique_ptr<Upscaling> upscaler;
  EngineSettings settings;
  std::string settingsPath;
  bool settingsLoadedFromDisk = false;
  std::optional<AssStyle> subtitleStyle;
  std::unique_ptr<SettingsMenu> settingsMenu;

  std::unique_ptr<UI> ui;
  std::unique_ptr<UI> vnUI;
  // Engine-owned modal alert; its OK button is a child of UI.
  std::string alertTitle;
  std::string alertMessage;
  bool alertOpen = false;
  std::uint64_t alertButtonId = 0;
  void renderAlert(RendererRef renderer);
  AudioMixer audio;
  std::unique_ptr<TimelinePlayer> timeline;
  std::unique_ptr<ForcedSubtitleRenderer> forcedSubtitles;
#if KOTONOHA_HAS_DISCORD_RPC
  std::unique_ptr<Integrations::RichPresence> richPresence;
#endif
  void startRichPresence() noexcept;
  void updateRichPresence() noexcept;
  std::string clockNode;
  double nodeSeconds = 0;
  std::string clockEvent;
  double eventSeconds = 0;
  std::string activeClockNode();
  void synchronizeNodeClock(double delta);
#if !defined(KOTONOHA_DISTRIBUTION_BUILD)
  std::unique_ptr<DebugOverlay> debug;
#endif
#if !defined(KOTONOHA_DISTRIBUTION_BUILD) && KOTONOHA_ENABLE_MCP
  // Feature-OFF builds do not compile MCPServer.cpp. Exclude its unique_ptr
  // as well, or Engine's destructor still references an absent destructor.
  std::unique_ptr<MCPServer> mcp;
#endif
#if defined(KOTONOHA_PLAYER_DUBBING)
  std::unique_ptr<DubbingOverlay> dubbing;
#endif
  bool agentPaused = false;
  bool translationDumpComplete = false;
  InputActions inputActions;
  TouchPointer touchPointer;
#if defined(__ANDROID__) || defined(ANDROID)
  MobileTouchAdapter mobileTouch;
#endif
  ControllerNavigation controllerNavigation;
  NavRepeater navRepeater;
  SDL_AppResult dispatchEvent(EventPtr event, bool allowTouchTap = true);
  void refreshBrowserPlaybackState();
#ifdef __EMSCRIPTEN__
  std::optional<int> webGLGeneration;
  int browserWebGLGeneration() const;
  void recreateWebGLRenderer();
#endif
  // A screen-space control owns both edges of a mouse press, even if the
  // pressed edge opens a modal before the release event arrives.
  Uint32 screenCapturedMouseButtons = 0;
  // Sampled once per Iterate() rather than crossing the EM_ASM boundary from
  // both isStoryPaused() and the per-frame pause check.
  bool browserPlaybackBlockedCache_ = false;
  std::string appliedIconKey;
  Clock frameClock;
  double storyFrameDeltaSeconds_ = 0.0;
  Translation translation;
  std::unordered_map<std::type_index, std::unique_ptr<Scene>> sharedScenes;
  float edgeSwipeStartX = -1;
  bool edgeSwipeActive = false;
  void configureRenderSpace(RenderSpace space);
  void applyWindowSettings(const EngineSettings &value, bool geometry = true);
  // Single owner of SDL_SetWindowIcon: resolves Runtime::windowIcon() through
  // AssetProvider/filesystem and installs the surface once at window creation.
  void applyWindowIcon();
  void refreshGameTitle(bool forceWindowUpdate = false);

public:
  // Also available before construction, for failures during SDL_AppInit.
  // When an Engine instance exists, the error is shown by the engine's own
  // modal UI instead of a native message box.
  static void showError(const char *title, const char *message,
                        SDL_Window *parent = nullptr);
  // In-engine modal alert. All input goes to its OK button until dismissed.
  void showAlert(const std::string &title, const std::string &message);
  bool isAlertOpen() const { return alertOpen; }
  explicit Engine(Runtime &run, EngineOptions options = {});
  ~Engine();

  WindowRef GetWindow() const { return *window; }
  // Replaces the window icon at runtime from an AssetProvider id. Returns
  // false (with a warning) when the asset cannot be decoded; the previous
  // icon stays installed.
  bool setWindowIcon(const std::string &assetId);
  Runtime &GetRuntime() { return runtime; }
  const Runtime &GetRuntime() const { return runtime; }
  const std::string &gameTitle() const { return activeGameTitle; }
  const std::string &windowTitle() const { return activeWindowTitle; }
  void setGameTitle(std::string title);
  void setWindowSubtitle(std::string subtitle);
  std::size_t GamepadCount() const { return session.gamepadCount(); }
  template <class T, class... Args> T &sharedScene(Args &&...args) {
    const std::type_index key(typeid(T));
    auto found = sharedScenes.find(key);
    if (found == sharedScenes.end()) {
      auto scene = std::make_unique<T>(*this, std::forward<Args>(args)...);
      found = sharedScenes.emplace(key, std::move(scene)).first;
    }
    return static_cast<T &>(*found->second);
  }
  // Install a native component before its generic helper is first used.
  // Reusing the same implementation is safe; replacing a live component is
  // rejected because scenes and callbacks may already hold its address.
  template <class Base, class Native, class... Args>
  Native &configureSharedScene(Args &&...args) {
    static_assert(std::is_base_of_v<Base, Native>);
    const std::type_index key(typeid(Base));
    if (auto found = sharedScenes.find(key); found != sharedScenes.end()) {
      if (auto *native = dynamic_cast<Native *>(found->second.get()))
        return *native;
      throw std::logic_error(
          "Shared component already has another implementation");
    }
    auto component =
        std::make_unique<Native>(*this, std::forward<Args>(args)...);
    auto *native = component.get();
    if (!sharedScenes.emplace(key, std::move(component)).second)
      throw std::logic_error("Recursive shared component construction");
    return *native;
  }
  UI &GetUI() { return *ui; }
  UI &GetVNUI() { return *vnUI; }
  TimelinePlayer &GetTimeline() { return *timeline; }
  // Measured time for the current engine update, excluding paused story frames.
  double storyFrameDeltaSeconds() const { return storyFrameDeltaSeconds_; }
  ForcedSubtitleRenderer &GetForcedSubtitles() { return *forcedSubtitles; }
  std::string activeNode();
  bool usesTimedNodeClock();
  double activeEventSeconds();
  double activeNodeSeconds();
  void resetNodeClock();
  InputActions &GetInputActions() { return inputActions; }
  RendererRef GetRenderer() { return *renderer; }
  SDL_Texture *GetNovelTarget() const { return novelTarget.get(); }
  SDL_FPoint screenSize() const;
  const Translation &GetTranslation() const { return translation; }
  void setTranslation(const std::string &section, const std::string &original,
                      const std::string &translated);
  Translation &GetTranslation() { return translation; }
  // Writes every original text (runtime routes + loaded script nodes) to a
  // translation JSON, keeping the translations already loaded.
  void dumpTranslation(const std::string &path);
  std::vector<DebugNode> debugNodes();
  void debugJumpToNode(const std::string &id);
  void debugRestartScene();
  void debugAdvanceScene(double seconds);
  void debugAdvanceEvent();
  void loadKtrf(const std::string &path);
  void dumpKtrf(const std::string &path);
#if !defined(KOTONOHA_DISTRIBUTION_BUILD)
  DebugOverlay &GetDebug() { return *debug; }
#endif
  Upscaling &GetUpscaler() { return *upscaler; }
  AudioMixer &GetAudio() { return audio; }
  AssetProvider &GetAssets() { return *assets; }
  void SetAssetProvider(std::shared_ptr<AssetProvider> provider);
  std::filesystem::path ensureAssetOverlay();
  const EngineSettings &GetSettings() const { return settings; }
  VisualTransition &GetVisualTransition() { return visualTransition; }
  bool HasStoredSettings() const { return settingsLoadedFromDisk; }
  const std::optional<AssStyle> &GetSubtitleStyle() const { return subtitleStyle; }
  void applySettings(const EngineSettings &value, bool persist = true);
  void saveSettings() const;
  // Coalesced, worker-thread variant for per-interaction UI changes.
  void scheduleSettingsSave() const;
  void openSettings();
  SettingsMenu &GetSettingsMenu() { return *settingsMenu; }
  bool isStoryPaused(bool includeBrowser = true) const;
  void setAgentPaused(bool value);
  bool isAgentPaused() const { return agentPaused; }
  void synchronizeTimeline();
  void advanceTimeline(double seconds);

  SDL_AppResult Event(EventPtr event);
  SDL_AppResult Iterate();
};

} // namespace Kotonoha
