#pragma once
#include <Kotonoha/events/InputActions.hpp>

#include <Kotonoha/core/Config.hpp>
#include <Kotonoha/core/InputMapper.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <Kotonoha/core/Settings.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct ImGuiContext;

namespace Kotonoha {
namespace ImGuiTheme {
class ShaderFilePicker;
}

// Pre-game configuration window (ImGui) for renderer, window, upscaling and
// logs. It edits the same EngineSettings file the Engine loads, so the game
// starts with what was chosen. Games derive from it to add their own options
// and drive it from the SDL callbacks before the Engine exists:
//   event() / iterate() until state() != Running, then close() and start the
//   Engine (the launcher window and ImGui context must be gone by then).
class Launcher {
public:
  enum class State { Running, Launch, Quit };
  enum class PrimaryAction { Play, CloseGame };
  using FileFilters = std::vector<std::pair<std::string, std::string>>;

  // settingsPath may be empty: nothing is persisted, use settings() instead.
  Launcher(std::string title, std::string settingsPath,
           EngineSettings defaults = {});
  virtual ~Launcher();
  Launcher(const Launcher &) = delete;
  Launcher &operator=(const Launcher &) = delete;

  void open();
  void close();
  // Destroys the launcher window/renderer/ImGui context but deliberately keeps
  // the SDL video and gamepad subsystems alive. Use only when an in-process
  // engine has already created its own window: close() would quit those shared
  // subsystems and destroy the engine window along with the launcher's.
  void closeForInProcessLaunch();
  bool isOpen() const;
  SDL_AppResult event(const SDL_Event &event);
  SDL_AppResult iterate();
  State state() const;
  EngineSettings &settings();
  // Only these game-owned channels appear in the launcher's audio controls.
  // Stored values for other channels remain untouched and are not displayed.
  void setAudioChannels(std::vector<std::string> names);
  const std::vector<std::string> &getAudioChannels() const {
    return audioChannels;
  }
  const std::string &getSettingsPath() const;
  const std::string &getStatus() const;
  // Validates and saves, then finishes with State::Launch. On failure keeps
  // running and returns false with the reason in getStatus().
  bool launch();
  // The displayed action is passed back explicitly so an exited detached game
  // cannot turn a Close click into a new launch.
  virtual PrimaryAction primaryAction() const;
  bool activatePrimaryAction(PrimaryAction action);
  // Persist the launcher's draft without starting the game. This supports
  // installer-style Options windows with independent OK/Cancel controls.
  bool apply();
  void quit();
  // Returns the launcher from State::Launch back to State::Running when a
  // desktop frontend starts a game in a detached host process instead of
  // closing the hub.
  void resetLaunchState() {
    if (current == State::Launch)
      current = State::Running;
  }

protected:
  // Optional game-specific presentation. The generic launcher keeps its
  // existing interface unless a derived game explicitly overrides this hook.
  virtual bool drawCustomContents() { return false; }
  virtual std::pair<int, int> preferredWindowSize() const { return {760, 560}; }
  SDL_Window *launcherWindow() const { return window.get(); }
  SDL_Renderer *launcherRenderer() const { return renderer.get(); }
  void resetEngineDefaults() { draft = defaults; }
  virtual void drawGameOptions();
  virtual bool closeSelectedGame() { return false; }
  virtual bool validate(std::string &error);
  // Persists game options; called by launch() after the engine settings.
  virtual void save();
  void setStatus(std::string message, bool error);
  // Native file picker; `done` runs on the launcher thread on selection.
  void browseFile(const FileFilters &filters, const std::string &initial,
                  std::function<void(const std::string &)> done);
  // Native folder picker, same contract as browseFile().
  void browseFolder(const std::string &initial,
                    std::function<void(const std::string &)> done);
  // Reuse the generic engine's existing advanced controls in a game-specific
  // tabbed presentation, without duplicating or weakening their behavior.
  void drawVideo();
  void drawUpscaling();
  // Standalone ports still need this picker; the unified hub hides it because
  // translation there is selected per game.
  bool showTranslationTab = true;
  void drawTranslation();
  void drawAdvanced();
  // General engine font picker restored for upstream Launcher.cpp.
  void drawFontSelector(std::string &fontPath);

private:
  struct Dialog;
  TouchPointer touchPointer;
  GamepadManager gamepadManager;
  bool gamepadInitialized = false;
  static void SDLCALL dialogFinished(void *data, const char *const *files,
                                     int filter);
  std::string title, settingsPath, status;
  bool statusError = false;
  EngineSettings draft, defaults;
  std::vector<std::string> audioChannels;
  WindowPtr window;
  RendererPtr renderer;
  ImGuiContext *context = nullptr;
  bool videoInitialized = false;
  State current = State::Running;
  float contentScale = 0;
  std::shared_ptr<Dialog> dialog;
  std::function<void(const std::string &)> dialogDone;
#if KOTONOHA_ENABLE_UPSCALER
  // The picker is defined only with the upscaling backend enabled.
  std::unique_ptr<ImGuiTheme::ShaderFilePicker> shaderPicker;
#endif

  void draw();
  void closeResources(bool quitSubsystems);

  bool drawing_ = false; // re-entrancy guard for draw() (macOS Cocoa)
  std::string overlayChecked, overlayInfo;
  bool overlayValid = true;
  bool overlayCheckedOnce = false;
  void checkOverlay(bool force = false);
  void selectOverlayFolder(const std::string &path);

  // Path-keyed existence/resolution samples. The launcher's ImGui draw runs
  // every frame; re-stating the same path 60-144 times per second was a
  // measurable main-thread I/O cost (PORT-P0-1).
  std::string translationChecked;
  bool translationExists = false;
  bool translationCheckedOnce = false;
  std::string fontChecked;
  std::filesystem::path fontResolved;
  bool fontExists = false;
  bool fontCheckedOnce = false;
};

} // namespace Kotonoha
