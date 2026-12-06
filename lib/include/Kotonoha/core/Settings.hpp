#pragma once

#include <Kotonoha/core/Config.hpp>
#include <Kotonoha/media/upscaling/Upscaler.hpp>
#include <map>
#include <string>

namespace Kotonoha {

struct EngineSettings {
  int width = 1280, height = 720;
  int display = 0;
  WindowMode mode = defaultWindowMode();
  int fullscreenWidth = 0, fullscreenHeight = 0;
  float refreshRate = 0;
  bool resizable = true;
  bool vsync = true;
  // ImGui launcher only: run the game in this process instead of spawning the
  // detached host. Desktop builds can use detached hosts; mobile/WASM always
  // run in-process regardless of this value.
  bool forceAttachedLaunch = false;
  // Swap the controller face buttons used for confirm/cancel. Shown in the
  // settings UI only while at least one gamepad is connected.
  bool swapControllerAB = false;
  float masterVolume = 1;
  bool masterMuted = false;
  std::map<std::string, float> channelVolumes;
  std::string vnFontPath;
  // Zero preserves the game's own pacing. Positive values override it in
  // characters/second.
  float vnTextSpeed = 0;
  bool vnTextInstant = false;
  bool vnTextColorOverride = false;
  SDL_Color vnTextColor{255, 255, 255, 255};
  SDL_Color vnSpeakerColor{255, 215, 100, 255};
  float debugUIScale = 1;
  // Fraction of the fitted physical Novel viewport used for the intermediate
  // render target. Screen-space UI is always rendered at native output size.
  float renderScale = 1;
  std::string renderer;
  // Apple platforms only: enable Apple's Metal Performance HUD overlay
  // (MTL_HUD_ENABLED=1) when using the Metal renderer.
  bool metalHud = false;
  UpscaleSettings upscaling;
  SDL_LogPriority logPriority = SDL_LOG_PRIORITY_INFO;
  std::string translationPath;
  // Upstream named overlays keep their stored paths, while the L4-compatible
  // assetOverlayPath still describes the active resolved selection.
  std::map<std::string, std::string> assetOverlays;
  std::string assetOverlayName;
  std::string assetOverlayPath;
  std::string fontPath;
  bool enableForcedSubtitles = true;  // Toggle for forced subtitles system
  bool discordRichPresence = true;
  void validate() const;
  static EngineSettings load(const std::string &path);
  static EngineSettings load(const std::string &path,
                             const EngineSettings &defaults);
  // <pref path>/Kotonoha/<identify>/settings.json, as used by the Engine.
  static std::string defaultPath(const std::string &identify = {});
  void save(const std::string &path) const;
  std::string resolvedOverlayPath() const;
};

} // namespace Kotonoha
